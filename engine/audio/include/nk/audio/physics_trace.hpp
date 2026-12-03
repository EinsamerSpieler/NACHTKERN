// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <nk/audio/audio.hpp>
#include <nk/physics/physics.hpp>

namespace nk::audio {
inline AcousticTrace physics_trace(const world::Scene& scene, const physics::PhysicsWorld& simulation) {
    return [&scene, &simulation](world::Vec3 origin, world::Vec3 ray) -> std::optional<AcousticHit> {
        const auto hit = simulation.raycast(origin, ray, 255, false);
        if (!hit || !*hit) return std::nullopt;
        const auto entity = scene.world.find((*hit)->id);
        return AcousticHit{(*hit)->fraction,
            entity ? entity->acoustic_material.value_or(world::AcousticMaterial{}) : world::AcousticMaterial{}};
    };
}
}
