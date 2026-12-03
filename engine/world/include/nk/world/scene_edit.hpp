// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <nk/world/scene.hpp>

#include <deque>
#include <nlohmann/json_fwd.hpp>

namespace nk::world {

// A group is validated as a whole. A failed operation leaves the scene and history intact.
class SceneEdit final {
public:
    [[nodiscard]] static Result<SceneEdit> begin(Scene scene);
    [[nodiscard]] const Scene& scene() const noexcept { return scene_; }
    [[nodiscard]] bool dirty() const noexcept { return current_ != saved_; }
    [[nodiscard]] bool can_undo() const noexcept { return !undo_.empty(); }
    [[nodiscard]] bool can_redo() const noexcept { return !redo_.empty(); }
    [[nodiscard]] Result<void> apply(const nlohmann::json& group);
    [[nodiscard]] Result<void> apply_file(const std::filesystem::path& file);
    [[nodiscard]] Result<void> undo();
    [[nodiscard]] Result<void> redo();
    [[nodiscard]] Result<void> save(const std::filesystem::path& file, SaveMode mode = SaveMode::replace);

private:
    SceneEdit(Scene scene, std::string bytes);
    [[nodiscard]] Result<void> restore(std::deque<std::string>& from, std::deque<std::string>& to);

    Scene scene_;
    std::string current_;
    std::string saved_;
    std::deque<std::string> undo_;
    std::deque<std::string> redo_;
};

}
