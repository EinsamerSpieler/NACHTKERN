// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <nk/world/camera.hpp>
#include <nk/world/scene.hpp>

#include <functional>
#include <SDL3/SDL_events.h>

struct SDL_Window;
namespace filament {
class Engine;
class Texture;
class View;
}

namespace nk::platform { class Window; }

namespace nk::render {

enum class PlayProbe { none, movement, interaction };

// A sampled scene view and native presentation, owned by the existing renderer.
class EditorSurface final {
public:
    EditorSurface();
    ~EditorSurface();
    EditorSurface(const EditorSurface&) = delete;
    EditorSurface& operator=(const EditorSurface&) = delete;

    [[nodiscard]] world::Result<void> open(SDL_Window* window);
    [[nodiscard]] world::Result<void> load(const world::Scene& scene, std::string_view debug_view);
    [[nodiscard]] world::Result<std::string> inspect_model(const std::filesystem::path& root, std::string_view path) const;
    [[nodiscard]] world::Result<void> update(const world::Scene& scene);
    [[nodiscard]] world::Result<void> preview_transform(const world::World& world, std::string_view id,
        const world::TransformComponent& value);
    [[nodiscard]] world::Result<void> update_lights(const world::Scene& scene);
    [[nodiscard]] world::Result<std::string> play(platform::Window& window, const world::Scene& source,
        std::string_view camera_id, std::string_view editor_debug_view, filament::View& interface,
        const std::function<bool(float)>& play_ui,
        const std::function<void(const SDL_Event&)>& event_handler, PlayProbe probe = PlayProbe::none);
    [[nodiscard]] bool resize(std::uint32_t width, std::uint32_t height);
    void camera(const world::Camera& settings, const world::CameraPose& pose);
    void pick(std::uint32_t x, std::uint32_t y);
    [[nodiscard]] std::optional<std::string> take_pick();
    [[nodiscard]] bool present(filament::View& interface);
    [[nodiscard]] bool wait();
    [[nodiscard]] filament::Engine& engine();
    [[nodiscard]] filament::Texture* texture() const;
    [[nodiscard]] unsigned presented_frames() const;
    [[nodiscard]] std::size_t unique_assets() const;
    [[nodiscard]] std::string device_report() const;

private:
    struct State;
    std::unique_ptr<State> state_;
};

}
