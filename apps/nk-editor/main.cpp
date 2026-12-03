// SPDX-License-Identifier: MPL-2.0
#include "editor.hpp"

#include <nk/platform/window.hpp>

#include <backends/imgui_impl_sdl3.h>
#include <imgui_internal.h>
#include <filagui/ImGuiHelper.h>
#include <filament/Engine.h>
#include <filament/Texture.h>
#include <filament/View.h>
#include <utils/Log.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <iostream>
#include <utility>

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

ImVec4 color(unsigned rgb, float alpha = 1.0f) {
    constexpr float scale = 1.0f / 255.0f;
    return {static_cast<float>((rgb >> 16) & 0xffU) * scale,
        static_cast<float>((rgb >> 8) & 0xffU) * scale,
        static_cast<float>(rgb & 0xffU) * scale, alpha};
}

void style(const nk::editor::AppearanceSettings& appearance) {
    auto& style = ImGui::GetStyle();
    ImGui::StyleColorsDark();
    const float ui_scale = static_cast<float>(appearance.ui_scale_percent) / 100.0f;
    style.WindowRounding = 0;
    style.ChildRounding = 0;
    style.PopupRounding = 2;
    style.FrameRounding = 2;
    style.ScrollbarRounding = 1;
    style.GrabRounding = 1;
    style.TabRounding = 0;
    style.WindowBorderSize = 0;
    style.ChildBorderSize = 0;
    style.PopupBorderSize = 1;
    style.FrameBorderSize = 0;
    style.WindowPadding = {0, 0};
    style.FramePadding = {8, 4};
    style.ItemSpacing = {7, 5};
    style.ItemInnerSpacing = {6, 4};
    style.IndentSpacing = 14;
    style.ScrollbarSize = 10;
    style.GrabMinSize = 10;
    style.FontSizeBase = appearance.font_size_px;
    style.FontScaleMain = ui_scale;
    // Framebuffer density is applied to ImGui's rasterizer separately each frame.
    // Applying monitor scale here too would scale logical layout twice on Wayland.
    style.FontScaleDpi = 1.0f;
    style.ScaleAllSizes(ui_scale);
    auto& colors = style.Colors;
    colors[ImGuiCol_Text] = color(0xf0f0f0);
    colors[ImGuiCol_TextDisabled] = color(0x909090);
    colors[ImGuiCol_WindowBg] = color(0x000000);
    colors[ImGuiCol_ChildBg] = color(0x090909);
    colors[ImGuiCol_PopupBg] = color(0x121212);
    colors[ImGuiCol_Border] = color(0x242424);
    colors[ImGuiCol_BorderShadow] = color(0x000000, 0);
    colors[ImGuiCol_FrameBg] = color(0x121212);
    colors[ImGuiCol_FrameBgHovered] = color(0x1a1a1a);
    colors[ImGuiCol_FrameBgActive] = color(0x24070c);
    colors[ImGuiCol_TitleBg] = color(0x090909);
    colors[ImGuiCol_TitleBgActive] = color(0x090909);
    colors[ImGuiCol_MenuBarBg] = color(0x090909);
    colors[ImGuiCol_ScrollbarBg] = color(0x090909);
    colors[ImGuiCol_ScrollbarGrab] = color(0x242424);
    colors[ImGuiCol_ScrollbarGrabHovered] = color(0x383838);
    colors[ImGuiCol_ScrollbarGrabActive] = color(0x505050);
    colors[ImGuiCol_CheckMark] = color(0xb00019);
    colors[ImGuiCol_SliderGrab] = color(0xb00019);
    colors[ImGuiCol_SliderGrabActive] = color(0xb00019);
    colors[ImGuiCol_Button] = color(0x121212);
    colors[ImGuiCol_ButtonHovered] = color(0x1a1a1a);
    colors[ImGuiCol_ButtonActive] = color(0x24070c);
    colors[ImGuiCol_Header] = color(0x24070c);
    colors[ImGuiCol_HeaderHovered] = color(0x1a1a1a);
    colors[ImGuiCol_HeaderActive] = color(0x24070c);
    colors[ImGuiCol_Separator] = color(0x242424);
    colors[ImGuiCol_SeparatorHovered] = color(0x505050);
    colors[ImGuiCol_SeparatorActive] = color(0xb00019);
    colors[ImGuiCol_ResizeGrip] = color(0xb00019, 0.12f);
    colors[ImGuiCol_ResizeGripHovered] = color(0xb00019, 0.42f);
    colors[ImGuiCol_ResizeGripActive] = color(0xb00019, 0.72f);
    colors[ImGuiCol_Tab] = color(0x090909);
    colors[ImGuiCol_TabSelected] = color(0x121212);
    colors[ImGuiCol_TabHovered] = color(0x1a1a1a);
    colors[ImGuiCol_TabUnfocused] = color(0x090909);
    colors[ImGuiCol_TabUnfocusedActive] = color(0x121212);
    colors[ImGuiCol_TableHeaderBg] = color(0x121212);
    colors[ImGuiCol_TableBorderStrong] = color(0x242424);
    colors[ImGuiCol_TableBorderLight] = color(0x242424, 0.55f);
    colors[ImGuiCol_TableRowBg] = color(0x090909);
    colors[ImGuiCol_TableRowBgAlt] = color(0x121212, 0.48f);
    colors[ImGuiCol_DragDropTarget] = color(0xb00019);
    colors[ImGuiCol_NavHighlight] = color(0xb00019);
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

struct BrandTexture final {
    filament::Engine* engine{};
    filament::Texture* texture{};
    explicit BrandTexture(filament::Engine& owner) : engine(&owner) {}
    BrandTexture(const BrandTexture&) = delete;
    BrandTexture& operator=(const BrandTexture&) = delete;
    BrandTexture(BrandTexture&& other) noexcept
        : engine(other.engine), texture(std::exchange(other.texture, nullptr)) {}
    BrandTexture& operator=(BrandTexture&&) = delete;
    ~BrandTexture() { if (texture) engine->destroy(texture); }
};

void release_surface(void*, std::size_t, void* user) {
    SDL_DestroySurface(static_cast<SDL_Surface*>(user));
}

BrandTexture load_brand(SDL_Window* window, filament::Engine& engine) {
    BrandTexture brand{engine};
    auto* source = SDL_LoadPNG(NK_EDITOR_LOGO_PATH);
    if (!source) {
        std::cerr << "nk-editor: logo unavailable: " << SDL_GetError() << '\n';
        return brand;
    }
    if (!SDL_SetWindowIcon(window, source))
        std::cerr << "nk-editor: window icon unavailable: " << SDL_GetError() << '\n';
    auto* rgba = SDL_ConvertSurface(source, SDL_PIXELFORMAT_RGBA32);
    SDL_DestroySurface(source);
    if (!rgba) {
        std::cerr << "nk-editor: logo conversion failed: " << SDL_GetError() << '\n';
        return brand;
    }
    auto* texture = filament::Texture::Builder()
        .width(static_cast<std::uint32_t>(rgba->w))
        .height(static_cast<std::uint32_t>(rgba->h))
        .levels(1)
        .format(filament::Texture::InternalFormat::RGBA8)
        .sampler(filament::Texture::Sampler::SAMPLER_2D)
        .build(engine);
    if (!texture) {
        SDL_DestroySurface(rgba);
        std::cerr << "nk-editor: logo texture allocation failed\n";
        return brand;
    }
    const auto bytes = static_cast<std::size_t>(rgba->pitch) * static_cast<std::size_t>(rgba->h);
    texture->setImage(engine, 0, filament::Texture::PixelBufferDescriptor(rgba->pixels, bytes,
        filament::Texture::Format::RGBA, filament::Texture::Type::UBYTE, 1, 0, 0,
        static_cast<std::uint32_t>(rgba->pitch / 4), release_surface, rgba));
    brand.texture = texture;
    return brand;
}

int run(const std::filesystem::path& path, bool smoke, bool measure, bool play_smoke,
    const nk::editor::AppearanceSettings& appearance, const std::filesystem::path& preferences_path) {
    nk::platform::Window window;
    if (!window.open("NACHTKERN Editor")) return 1;
    auto* native = window.native_window();
    const char* maximize = std::getenv("NK_EDITOR_MAXIMIZED");
    if (maximize && std::string_view(maximize) == "1") SDL_MaximizeWindow(native);
    else if (!window.resize(1440,900)) return 1;
    SDL_SetWindowMinimumSize(native, 800, 530);
    FilamentLog logs;
    nk::render::EditorSurface surface;
    if (const auto result = surface.open(native); !result) {
        std::cerr << result.error() << '\n';
        return 1;
    }
    auto& engine = surface.engine();
    auto brand = load_brand(native, engine);
    const auto destroy_view = [&](filament::View* view) { engine.destroy(view); };
    const std::unique_ptr<filament::View, decltype(destroy_view)> overlay(engine.createView(), destroy_view);
    const char* font = std::getenv("NK_EDITOR_FONT");
    if (!font) font = NK_EDITOR_FONT_PATH;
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
    style(appearance);
    nk::editor::Editor editor(native, surface,
        static_cast<ImTextureID>(reinterpret_cast<std::uintptr_t>(brand.texture)), appearance, preferences_path);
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
            if (event.type == SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED) style(editor.appearance());
        }
        ImGui_ImplSDL3_NewFrame();
        const auto& io = ImGui::GetIO();
        if (io.DisplaySize.x <= 0 || io.DisplaySize.y <= 0) { SDL_Delay(24); continue; }
        ImGui::SetFontRasterizerDensity(std::max(io.DisplayFramebufferScale.x, 0.01f));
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
        if (frames == 0) {
            const auto* atlas = io.Fonts->TexData;
            std::cout << "font_metrics size_logical=" << ImGui::GetStyle().FontSizeBase *
                ImGui::GetStyle().FontScaleMain << "px density=" << io.DisplayFramebufferScale.x
                << " atlas=" << (atlas ? atlas->Width : 0) << 'x' << (atlas ? atlas->Height : 0)
                << " framebuffer=" << io.DisplaySize.x * io.DisplayFramebufferScale.x << 'x'
                << io.DisplaySize.y * io.DisplayFramebufferScale.y << '\n';
        }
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
        if (editor.consume_appearance_changed()) style(editor.appearance());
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
    std::filesystem::path preferences_path;
    if (const char* override_path = std::getenv("NK_EDITOR_PREFERENCES")) {
        preferences_path = override_path;
    } else {
        char* directory = SDL_GetPrefPath("NACHTKERN", "Editor");
        if (directory) {
            preferences_path = std::filesystem::path(directory) / "appearance.json";
            SDL_free(directory);
        } else {
            preferences_path = std::filesystem::current_path() / "artifacts/editor/appearance.json";
        }
    }
    std::string preferences_error;
    const auto appearance = nk::editor::load_appearance(preferences_path, &preferences_error);
    if (!preferences_error.empty()) std::cerr << "nk-editor: " << preferences_error << "; using defaults\n";
    for (unsigned cycle = 0, cycles = smoke ? 3 : 1; cycle < cycles; ++cycle)
        if (const auto result = run(path, smoke, measure, play_smoke, appearance, preferences_path); result != 0) return result;
    return 0;
} catch (const std::exception& error) {
    std::cerr << "nk-editor: " << error.what() << '\n';
    return 1;
}
