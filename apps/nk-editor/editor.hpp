// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <nk/render/editor_surface.hpp>
#include <nk/world/scene_edit.hpp>
#include "appearance.hpp"

#include <SDL3/SDL.h>
#include <imgui.h>
#include <nlohmann/json.hpp>

#include <array>
#include <filesystem>
#include <optional>
#include <utility>

namespace nk::editor {

class Editor final {
public:
    Editor(SDL_Window* window, render::EditorSurface& surface, ImTextureID brand_image,
        AppearanceSettings appearance, std::filesystem::path preferences_path);
    bool open(const std::filesystem::path& path);
    void event(const SDL_Event& event);
    void frame(float seconds);
    [[nodiscard]] bool running() const { return running_; }
    void load_layout(const std::filesystem::path& path);
    void save_layout(const std::filesystem::path& path) const;
    void append_engine_logs(std::vector<std::string> messages);
    [[nodiscard]] const AppearanceSettings& appearance() const { return appearance_; }
    [[nodiscard]] bool consume_appearance_changed() { return std::exchange(appearance_changed_, false); }

    // Native smoke drives the same selection and transform entry points as the UI.
    [[nodiscard]] bool smoke(unsigned frame);
    [[nodiscard]] bool take_play_request();
    [[nodiscard]] bool play(platform::Window& window, filament::View& interface,
        const std::function<bool(float)>& play_ui = {},
        const std::function<void(const SDL_Event&)>& event_handler = {},
        render::PlayProbe probe = render::PlayProbe::none);
    [[nodiscard]] bool play_smoke(platform::Window& window, unsigned cycle, filament::View& interface);

private:
    enum class FileAction { none, new_scene, open, save_as, quit };
    enum class Tool { move, rotate, scale };
    struct Drag {
        int axis{};
        ImVec2 origin{}, direction{};
        world::TransformComponent original{}, preview{};
    };
    struct Asset {
        std::string path;
        std::string kind;
        std::uintmax_t bytes{};
    };

    bool replace(world::Scene scene, std::filesystem::path path);
    const world::Scene& scene() const { return edit_->scene(); }
    void refresh(bool reload = true);
    void scan_assets();
    bool apply(nlohmann::json group, bool reload = true);
    bool field(std::string_view key, nlohmann::json value, bool reload = true);
    void history(bool redo);
    void select(std::string id);
    void add_entity(std::optional<std::string> asset = {});
    void duplicate();
    void erase();
    void request(FileAction action, std::filesystem::path path = {});
    void file_dialogs();
    bool save(std::filesystem::path path);
    void menu();
    void preferences();
    void apply_appearance(AppearanceSettings settings);
    void toolbar();
    void panel_header(std::string_view title, std::string_view detail = {});
    void hierarchy();
    void inspector();
    void asset_browser();
    void console();
    void viewport(float seconds);
    void focus();
    std::optional<ImVec2> project(world::Vec3 point, ImVec2 origin, ImVec2 size) const;
    void overlays(ImVec2 origin, ImVec2 size);
    bool transform(const world::TransformComponent& value);
    void log(std::string message);

    SDL_Window* window_;
    render::EditorSurface& surface_;
    ImTextureRef brand_image_;
    AppearanceSettings appearance_;
    std::filesystem::path preferences_path_;
    std::optional<world::SceneEdit> edit_;
    nlohmann::json document_;
    nlohmann::json draft_;
    nlohmann::json scene_draft_;
    std::filesystem::path path_;
    std::vector<Asset> files_;
    std::vector<std::string> logs_;
    std::string selected_, hierarchy_filter_, asset_filter_, asset_kind_;
    std::string path_text_, debug_view_{"lit"};
    std::string pending_path_, status_;
    FileAction pending_{}, dialog_{};
    bool confirm_{}, running_{true}, play_requested_{};
    bool preferences_open_{}, appearance_changed_{};
    bool loaded_{}, captured_{}, local_{}, grid_{true}, snap_{}, debug_shapes_{true};
    float left_{320}, right_{392}, bottom_{214}, spacing_{1}, snap_step_{0.25f};
    float mouse_x_{}, mouse_y_{};
    int fps_limit_{60};
    Tool tool_{Tool::move};
    world::Camera camera_settings_{};
    world::FirstPerson camera_{{{0, 1.65, 4}, {0, 0, -1}, {0, 1, 0}}};
    std::optional<Drag> drag_;
    unsigned last_viewport_width_{}, last_viewport_height_{};
};

}
