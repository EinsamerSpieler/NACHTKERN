// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <nk/world/world.hpp>

#include <filesystem>

namespace nk::world {

enum class SaveMode { replace, create };

struct Scene {
    World world;
    std::filesystem::path root;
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
