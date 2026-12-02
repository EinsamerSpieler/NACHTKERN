// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <nk/world/world.hpp>

#include <filesystem>

namespace nk::world {

enum class SaveMode { replace, create };

struct RenderingSettings {
    enum class ToneMapping { aces, neutral };
    ToneMapping tone_mapping{ToneMapping::aces};
    std::optional<std::string> environment;
    double environment_intensity{4400};
    double sun_intensity{23500};
    bool shadows{true};
    bool ssao{false};
};

struct Scene {
    World world;
    std::filesystem::path root;
    std::optional<RenderingSettings> rendering{};
};

[[nodiscard]] bool safe_relative_path(std::string_view path) noexcept;
[[nodiscard]] Result<std::filesystem::path> resolve_asset(const std::filesystem::path& root, std::string_view path);
[[nodiscard]] Result<Scene> load_scene(const std::filesystem::path& file);
[[nodiscard]] Result<void> validate_scene_assets(const Scene& scene);
[[nodiscard]] Result<std::string> serialize_scene(const Scene& scene);
[[nodiscard]] Result<void> save_scene(const Scene& scene, const std::filesystem::path& file,
    SaveMode mode = SaveMode::replace);
[[nodiscard]] Result<Scene> edit_scene(const Scene& scene, const std::filesystem::path& patch);
[[nodiscard]] Result<std::string> read_file(const std::filesystem::path& file, std::size_t limit);

}
