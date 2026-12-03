// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <array>
#include <cstdint>
#include <functional>

#include <SDL3/SDL_events.h>

struct SDL_Window;

namespace nk::platform {

struct Extent {
    std::uint32_t width{};
    std::uint32_t height{};

    bool operator==(const Extent&) const = default;
};

struct FirstPersonInput {
    double forward{};
    double right{};
    double mouse_x{};
    double mouse_y{};
    bool flashlight_toggle{};
    bool jump{}, sprint{}, crouch{}, interact{}, drop{};
};

class Window final {
public:
    Window() = default;
    ~Window();
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    [[nodiscard]] bool open(const char* title = "NACHTKERN — Debug Triangle");
    [[nodiscard]] bool poll(const std::function<void(const SDL_Event&)>& event_handler = {});
    [[nodiscard]] bool capture_mouse();
    void release_mouse();
    [[nodiscard]] FirstPersonInput first_person_input() const;
    [[nodiscard]] bool request_input_probe(bool flashlight = false) const;
    [[nodiscard]] bool request_interaction_probe(bool interact) const;
    [[nodiscard]] bool request_forward_probe() const;
    [[nodiscard]] bool request_jump_probe(bool sprint = false) const;
    [[nodiscard]] bool request_jump_pulse() const;
    [[nodiscard]] bool request_jump_release(bool sprint = false) const;
    [[nodiscard]] bool pixel_extent(Extent& extent) const;
    [[nodiscard]] bool resize(int width, int height) const;
    [[nodiscard]] bool request_close() const;
    [[nodiscard]] bool request_escape() const;

    [[nodiscard]] SDL_Window* native_window() const { return window_; }

private:
    bool video_initialized_{};
    SDL_Window* window_{};
    std::array<bool, 8> movement_{};
    double mouse_x_{};
    double mouse_y_{};
    bool flashlight_toggle_{};
    bool jump_{}, interact_{}, drop_{};
};

}
