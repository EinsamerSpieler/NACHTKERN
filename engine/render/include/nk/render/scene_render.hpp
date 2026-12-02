// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <nk/world/scene.hpp>

#include <cstdint>

namespace nk::render {

enum class SceneAction { render, play, benchmark, inspect };

struct SceneRequest {
    SceneAction action{};
    std::string camera;
    std::filesystem::path output;
    std::uint32_t width{640};
    std::uint32_t height{480};
    std::uint32_t warmup{30};
    std::uint32_t frames{120};
    std::optional<double> fov_degrees;
    bool smoke{};
    bool descent{};
    bool flashlight{};
    double light_time{};
    std::optional<std::string> debug_view;
};

// Uses one immutable world snapshot per run. Successful reports are JSON.
[[nodiscard]] world::Result<std::string> run_scene(const world::Scene& scene, const SceneRequest& request);

}
