// SPDX-License-Identifier: MPL-2.0
#include "editor.hpp"

#include <nk/platform/window.hpp>

#include <backends/imgui_impl_sdl3.h>
#include <filagui/ImGuiHelper.h>
#include <filament/Engine.h>
#include <filament/View.h>
#include <utils/Log.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <iostream>

namespace {
class FilamentLog final {
public:
    FilamentLog() {
        for (auto* stream : streams()) stream->setConsumer(consume, this);
    }
    ~FilamentLog() {
        for (auto* stream : streams()) stream->setConsumer(nullptr, nullptr);
    }
    std::vector<std::string> take() {
        std::lock_guard lock(mutex_);
        return std::exchange(messages_, {});
    }

private:
    static auto streams() -> std::array<utils::io::ostream*, 5> {
        return {&utils::slog.d, &utils::slog.e, &utils::slog.w, &utils::slog.i, &utils::slog.v};
    }
    static void consume(void* user, const char* message) noexcept {
        std::fputs(message, stderr);
        auto& self = *static_cast<FilamentLog*>(user);
        try {
            std::lock_guard lock(self.mutex_);
            if (self.messages_.size() < 128) self.messages_.emplace_back(message);
        } catch (const std::exception&) {
            // Diagnostics must stay safe inside Filament's logging callback.
        }
    }

    std::mutex mutex_;
    std::vector<std::string> messages_;
};

void style(SDL_Window* window) {
    auto& style = ImGui::GetStyle();
    ImGui::StyleColorsDark();
    style.WindowRounding = 0;
    style.ChildRounding = 3;
    style.FrameRounding = 3;
    style.ScrollbarRounding = 3;
    style.FontSizeBase = 15.0f;
    const auto scale = SDL_GetWindowDisplayScale(window);
    style.FontScaleDpi = std::isfinite(scale) && scale > 0.0f ? scale : 1.0f;
    auto& colors = style.Colors;
    colors[ImGuiCol_Text] = {0.91f,0.89f,0.90f,1};
    colors[ImGuiCol_TextDisabled] = {0.62f,0.60f,0.61f,1};
    colors[ImGuiCol_WindowBg] = {0.055f,0.047f,0.049f,1};
    colors[ImGuiCol_ChildBg] = {0.081f,0.071f,0.075f,1};
    colors[ImGuiCol_MenuBarBg] = {0.13f,0.080f,0.089f,1};
    colors[ImGuiCol_Border] = {0.25f,0.18f,0.19f,0.65f};
    colors[ImGuiCol_FrameBg] = {0.13f,0.12f,0.12f,1};
    colors[ImGuiCol_FrameBgHovered] = {0.26f,0.13f,0.16f,1};
    colors[ImGuiCol_Button] = {0.22f,0.13f,0.15f,1};
    colors[ImGuiCol_ButtonHovered] = {0.35f,0.16f,0.19f,1};
    colors[ImGuiCol_ButtonActive] = {0.47f,0.20f,0.24f,1};
    colors[ImGuiCol_Header] = {0.28f,0.13f,0.16f,1};
    colors[ImGuiCol_HeaderHovered] = {0.39f,0.18f,0.22f,1};
    colors[ImGuiCol_HeaderActive] = {0.48f,0.21f,0.24f,1};
    colors[ImGuiCol_Tab] = {0.18f,0.12f,0.14f,1};
    colors[ImGuiCol_TabSelected] = {0.31f,0.14f,0.17f,1};
    colors[ImGuiCol_TabHovered] = {0.40f,0.18f,0.22f,1};
    colors[ImGuiCol_CheckMark] = {0.87f,0.45f,0.48f,1};
    colors[ImGuiCol_Separator] = {0.27f,0.15f,0.17f,1};
    // Filagui passes vertex colors as linear values to the sRGB swapchain.
    const auto linear = [](float channel) {
        return channel <= 0.04045f ? channel / 12.92f : std::pow((channel + 0.055f) / 1.055f, 2.4f);
    };
    for (auto& color : colors) {
        color.x = linear(color.x);
        color.y = linear(color.y);
        color.z = linear(color.z);
    }
}

int run(const std::filesystem::path& path, bool smoke, bool measure, bool play_smoke) {
    nk::platform::Window window;
    if (!window.open("NACHTKERN Editor") || !window.resize(1440,900)) return 1;
    auto* native = window.native_window();
    SDL_SetWindowMinimumSize(native, 800, 530);
    FilamentLog logs;
    nk::render::EditorSurface surface;
    if (const auto result = surface.open(native); !result) {
        std::cerr << result.error() << '\n';
        return 1;
    }
    auto& engine = surface.engine();
    const auto destroy_view = [&](filament::View* view) { engine.destroy(view); };
    const std::unique_ptr<filament::View, decltype(destroy_view)> overlay(engine.createView(), destroy_view);
    const char* font = std::getenv("NK_EDITOR_FONT");
    if (!font) font = "/usr/share/fonts/noto/NotoSans-Regular.ttf";
    filagui::ImGuiHelper gui(&engine, overlay.get(), utils::Path(font));
    if (!ImGui_ImplSDL3_InitForVulkan(native)) return 1;
    struct Backend {
        filament::View& view;
        SDL_Window* window;
        ~Backend() {
            SDL_SetWindowRelativeMouseMode(window, false);
            ImGui_ImplSDL3_Shutdown();
            view.setCamera(nullptr);
            view.setScene(nullptr);
        }
    } backend{*overlay,native};
    style(native);
    nk::editor::Editor editor(native, surface);
    if (!editor.open(path)) return 1;
    std::filesystem::path layout;
    if (const char* configured = std::getenv("NK_EDITOR_LAYOUT")) {
        layout = configured;
        if (!smoke && !play_smoke) editor.load_layout(layout);
    }
    std::cout << "SDL " << SDL_GetVersion() << " video=" << SDL_GetCurrentVideoDriver()
        << " ImGui " << ImGui::GetVersion() << '\n';
    unsigned frames = 0;
    while (editor.running()) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            ImGui_ImplSDL3_ProcessEvent(&event);
            editor.event(event);
            if (event.type == SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED) style(native);
        }
        ImGui_ImplSDL3_NewFrame();
        const auto& io = ImGui::GetIO();
        if (io.DisplaySize.x <= 0 || io.DisplaySize.y <= 0) { SDL_Delay(24); continue; }
        gui.setDisplaySize(static_cast<int>(io.DisplaySize.x), static_cast<int>(io.DisplaySize.y),
            io.DisplayFramebufferScale.x, io.DisplayFramebufferScale.y);
        if (frames == 0) {
            int pixel_width{}, pixel_height{};
            SDL_GetWindowSize(native, &pixel_width, &pixel_height);
            int drawable_width{}, drawable_height{};
            SDL_GetWindowSizeInPixels(native, &drawable_width, &drawable_height);
            std::cout << "editor_surface logical=" << pixel_width << 'x' << pixel_height
                << " framebuffer=" << drawable_width << 'x' << drawable_height
                << " imgui=" << io.DisplaySize.x << 'x' << io.DisplaySize.y
                << " scale=" << io.DisplayFramebufferScale.x << 'x' << io.DisplayFramebufferScale.y
                << " dpi=" << SDL_GetWindowDisplayScale(native) << '\n';
        }
        editor.append_engine_logs(logs.take());
        gui.render(io.DeltaTime, [&](auto*, auto*) { editor.frame(io.DeltaTime); });
        if (surface.texture() && !surface.present(*overlay)) return 1;
        const auto play_ui = [&](float delta) {
            int logical_width{}, logical_height{}, pixel_width{}, pixel_height{};
            SDL_GetWindowSize(native, &logical_width, &logical_height);
            SDL_GetWindowSizeInPixels(native, &pixel_width, &pixel_height);
            if (logical_width <= 0 || logical_height <= 0 || pixel_width <= 0 || pixel_height <= 0) return false;
            const float scale_x = static_cast<float>(pixel_width) / static_cast<float>(logical_width);
            const float scale_y = static_cast<float>(pixel_height) / static_cast<float>(logical_height);
            gui.setDisplaySize(logical_width, logical_height, scale_x, scale_y);
            bool stop = false;
            gui.render(delta, [&](auto*, auto*) {
                ImGui::SetNextWindowPos({static_cast<float>(logical_width)-116.0f, 10.0f}, ImGuiCond_Always);
                ImGui::SetNextWindowBgAlpha(0.92f);
                if (ImGui::Begin("Play Controls", nullptr, ImGuiWindowFlags_NoDecoration |
                    ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoMove)) {
                    ImGui::TextUnformatted("Playing");
                    ImGui::SameLine();
                    stop = ImGui::Button("Stop");
                }
                ImGui::End();
            });
            return stop;
        };
        const auto play_event = [](const SDL_Event& event) { ImGui_ImplSDL3_ProcessEvent(&event); };
        if (editor.take_play_request()) (void)editor.play(window, *overlay, play_ui, play_event);
        ++frames;
        if (play_smoke && (frames == 5 || frames == 10)) {
            if (!editor.play_smoke(window, frames == 5 ? 0U : 1U, *overlay)) return 1;
        }
        if (play_smoke && frames == 16) break;
        if (smoke && (!editor.smoke(frames) || frames == 40)) {
            if (frames != 40) return 1;
            break;
        }
        if (measure && frames == 240) break;
    }
    if (!surface.wait()) return 1;
    if (!smoke && !play_smoke && !layout.empty()) editor.save_layout(layout);
    std::cout << "presented_frames=" << surface.presented_frames() << " gpu=" << surface.device_report() << '\n';
    return surface.presented_frames() > 0 ? 0 : 1;
}
}

int main(int argc, char** argv) try {
    std::cout << std::unitbuf;
    if (argc == 2 && std::string_view(argv[1]) == "--help") {
        std::cout << "Usage: nk-editor [scene.json] [--smoke | --play-smoke | --measure]\n";
        return 0;
    }
    std::filesystem::path path;
    bool smoke = false;
    bool measure = false;
    bool play_smoke = false;
    for (int i = 1; i < argc; ++i) {
        const std::string_view option = argv[i];
        if (option == "--smoke") smoke = true;
        else if (option == "--measure") measure = true;
        else if (option == "--play-smoke") play_smoke = true;
        else if (!path.empty() || option.starts_with('-')) return 2;
        else path = argv[i];
    }
    if ((smoke || play_smoke) && (path.empty() || measure || (smoke && play_smoke))) return 2;
    for (unsigned cycle = 0, cycles = smoke ? 3 : 1; cycle < cycles; ++cycle)
        if (const auto result = run(path, smoke, measure, play_smoke); result != 0) return result;
    return 0;
} catch (const std::exception& error) {
    std::cerr << "nk-editor: " << error.what() << '\n';
    return 1;
}
