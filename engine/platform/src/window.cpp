// SPDX-License-Identifier: MPL-2.0
#include <nk/platform/window.hpp>

#include <SDL3/SDL.h>
#include <cstdio>
#include <string_view>

namespace nk::platform {

Window::~Window() {
    if (window_) SDL_DestroyWindow(window_);
    if (video_initialized_) SDL_QuitSubSystem(SDL_INIT_VIDEO);
}

bool Window::open(const char* title) {
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "wayland");
    if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) {
        std::fprintf(stderr, "SDL video initialization failed: %s\n", SDL_GetError());
        return false;
    }
    video_initialized_ = true;
    const char* driver = SDL_GetCurrentVideoDriver();
    if (!driver || std::string_view{driver} != "wayland") {
        std::fprintf(stderr, "Native Wayland required, SDL selected %s\n", driver ? driver : "no video driver");
        return false;
    }
    window_ = SDL_CreateWindow(title, 640, 480,
        SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    if (!window_) {
        std::fprintf(stderr, "SDL window creation failed: %s\n", SDL_GetError());
        return false;
    }
    return true;
}

bool Window::poll(const std::function<void(const SDL_Event&)>& event_handler) {
    SDL_Event event{};
    mouse_x_ = mouse_y_ = 0;
    flashlight_toggle_ = jump_ = interact_ = drop_ = false;
    const auto id = SDL_GetWindowID(window_);
    constexpr std::array keys{SDL_SCANCODE_W, SDL_SCANCODE_S, SDL_SCANCODE_D, SDL_SCANCODE_A,
        SDL_SCANCODE_LSHIFT, SDL_SCANCODE_RSHIFT, SDL_SCANCODE_LCTRL, SDL_SCANCODE_RCTRL};
    while (SDL_PollEvent(&event)) {
        if (event_handler) event_handler(event);
        if (event.type == SDL_EVENT_QUIT ||
            (event.type == SDL_EVENT_KEY_DOWN && event.key.key == SDLK_ESCAPE &&
                event.key.windowID == id) ||
            (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED &&
                event.window.windowID == id)) {
            return false;
        }
        if ((event.type == SDL_EVENT_KEY_DOWN || event.type == SDL_EVENT_KEY_UP) && event.key.windowID == id) {
            if (event.type == SDL_EVENT_KEY_DOWN && event.key.scancode == SDL_SCANCODE_F && !event.key.repeat)
                flashlight_toggle_ = !flashlight_toggle_;
            if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat) {
                if (event.key.scancode == SDL_SCANCODE_SPACE) jump_ = true;
                if (event.key.scancode == SDL_SCANCODE_E) interact_ = true;
                if (event.key.scancode == SDL_SCANCODE_G) drop_ = true;
            }
            for (std::size_t i = 0; i < keys.size(); ++i) {
                if (keys[i] == event.key.scancode) movement_[i] = event.type == SDL_EVENT_KEY_DOWN;
            }
        } else if (event.type == SDL_EVENT_MOUSE_MOTION && event.motion.windowID == id) {
            mouse_x_ += event.motion.xrel;
            mouse_y_ += event.motion.yrel;
        } else if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST && event.window.windowID == id) {
            movement_.fill(false);
            jump_ = false;
            mouse_x_ = mouse_y_ = 0;
        }
    }
    return true;
}

bool Window::capture_mouse() {
    if (SDL_SetWindowRelativeMouseMode(window_, true)) return true;
    std::fprintf(stderr, "SDL relative mouse mode failed: %s\n", SDL_GetError());
    return false;
}

void Window::release_mouse() {
    SDL_SetWindowRelativeMouseMode(window_, false);
    movement_.fill(false);
    mouse_x_ = mouse_y_ = 0;
    jump_ = interact_ = drop_ = flashlight_toggle_ = false;
}

FirstPersonInput Window::first_person_input() const {
    return {static_cast<double>(movement_[0]) - movement_[1],
        static_cast<double>(movement_[2]) - movement_[3], mouse_x_, mouse_y_, flashlight_toggle_, jump_,
        movement_[4] || movement_[5], movement_[6] || movement_[7], interact_, drop_};
}

bool Window::request_input_probe(bool flashlight) const {
    SDL_Event key{};
    key.type = SDL_EVENT_KEY_DOWN;
    key.key.windowID = SDL_GetWindowID(window_);
    key.key.scancode = SDL_SCANCODE_W;
    SDL_Event mouse{};
    mouse.type = SDL_EVENT_MOUSE_MOTION;
    mouse.motion.windowID = key.key.windowID;
    mouse.motion.xrel = 40;
    mouse.motion.yrel = -20;
    if (!SDL_PushEvent(&key) || !SDL_PushEvent(&mouse)) return false;
    key.key.scancode = SDL_SCANCODE_F;
    return !flashlight || SDL_PushEvent(&key);
}

bool Window::request_interaction_probe(bool interact) const {
    SDL_Event key{};
    key.type = SDL_EVENT_KEY_DOWN;
    key.key.windowID = SDL_GetWindowID(window_);
    key.key.scancode = interact ? SDL_SCANCODE_E : SDL_SCANCODE_G;
    return SDL_PushEvent(&key);
}

bool Window::request_forward_probe() const {
    SDL_Event key{};
    key.type = SDL_EVENT_KEY_DOWN;
    key.key.windowID = SDL_GetWindowID(window_);
    key.key.scancode = SDL_SCANCODE_W;
    return SDL_PushEvent(&key);
}

bool Window::request_jump_probe(bool sprint) const {
    SDL_Event move{};
    move.type = SDL_EVENT_KEY_DOWN;
    move.key.windowID = SDL_GetWindowID(window_);
    move.key.scancode = SDL_SCANCODE_W;
    SDL_Event jump{};
    jump.type = SDL_EVENT_KEY_DOWN;
    jump.key.windowID = move.key.windowID;
    jump.key.scancode = SDL_SCANCODE_SPACE;
    if (!SDL_PushEvent(&move)) return false;
    if (sprint) {
        SDL_Event fast{};
        fast.type = SDL_EVENT_KEY_DOWN;
        fast.key.windowID = move.key.windowID;
        fast.key.scancode = SDL_SCANCODE_LSHIFT;
        if (!SDL_PushEvent(&fast)) return false;
    }
    return SDL_PushEvent(&jump);
}

bool Window::request_jump_pulse() const {
    SDL_Event key{};
    key.type = SDL_EVENT_KEY_UP;
    key.key.windowID = SDL_GetWindowID(window_);
    key.key.scancode = SDL_SCANCODE_SPACE;
    if (!SDL_PushEvent(&key)) return false;
    key.type = SDL_EVENT_KEY_DOWN;
    return SDL_PushEvent(&key);
}

bool Window::request_jump_release(bool sprint) const {
    SDL_Event key{};
    key.type = SDL_EVENT_KEY_UP;
    key.key.windowID = SDL_GetWindowID(window_);
    key.key.scancode = SDL_SCANCODE_W;
    if (!SDL_PushEvent(&key)) return false;
    if (sprint) {
        key.key.scancode = SDL_SCANCODE_LSHIFT;
        return SDL_PushEvent(&key);
    }
    return true;
}

bool Window::pixel_extent(Extent& extent) const {
    int width{};
    int height{};
    if (!SDL_GetWindowSizeInPixels(window_, &width, &height)) {
        std::fprintf(stderr, "SDL pixel size query failed: %s\n", SDL_GetError());
        return false;
    }
    extent = (SDL_GetWindowFlags(window_) & (SDL_WINDOW_MINIMIZED | SDL_WINDOW_HIDDEN))
        ? Extent{} : Extent{static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(height)};
    return true;
}

bool Window::resize(int width, int height) const {
    if (SDL_SetWindowSize(window_, width, height)) return true;
    std::fprintf(stderr, "SDL resize request failed: %s\n", SDL_GetError());
    return false;
}

bool Window::request_close() const {
    SDL_Event event{};
    event.type = SDL_EVENT_WINDOW_CLOSE_REQUESTED;
    event.window.windowID = SDL_GetWindowID(window_);
    if (SDL_PushEvent(&event)) return true;
    std::fprintf(stderr, "SDL close request failed: %s\n", SDL_GetError());
    return false;
}

bool Window::request_escape() const {
    SDL_Event event{};
    event.type = SDL_EVENT_KEY_DOWN;
    event.key.windowID = SDL_GetWindowID(window_);
    event.key.scancode = SDL_SCANCODE_ESCAPE;
    event.key.key = SDLK_ESCAPE;
    return SDL_PushEvent(&event);
}

}
