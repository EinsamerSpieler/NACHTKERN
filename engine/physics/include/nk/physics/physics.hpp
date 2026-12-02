// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <nk/world/scene.hpp>
#include <cstdint>
#include <span>

namespace nk::physics {

using world::Vec3;
using world::Result;
using world::TransformComponent;

struct BodySettings : world::PhysicsComponent {
    TransformComponent pose{};
};

struct DebugBounds { Vec3 min; Vec3 max; };
struct RayHit { std::string id; double fraction; };
struct Frame { unsigned ticks; double alpha; double dropped_seconds; };

class PhysicsWorld final {
public:
    static Result<std::unique_ptr<PhysicsWorld>> create(Vec3 gravity = {0, -9.81, 0}, unsigned capacity = 4096);
    static Result<std::unique_ptr<PhysicsWorld>> from_scene(const world::Scene&);
    ~PhysicsWorld();
    PhysicsWorld(const PhysicsWorld&) = delete;
    PhysicsWorld& operator=(const PhysicsWorld&) = delete;
    Result<void> add(std::string id, const BodySettings&, std::span<const Vec3> triangles = {});
    Result<void> erase(std::string_view id);
    Result<Frame> advance(double elapsed);
    Result<TransformComponent> pose(std::string_view id, double alpha = 1) const;
    Result<void> set_velocity(std::string_view id, Vec3 velocity);
    Result<Vec3> velocity(std::string_view id) const;
    Result<void> impulse(std::string_view id, Vec3 value);
    Result<void> force(std::string_view id, Vec3 value);
    Result<void> activate(std::string_view id);
    Result<bool> active(std::string_view id) const;
    Result<void> move_kinematic(std::string_view id, const TransformComponent& target);
    Result<std::optional<RayHit>> raycast(Vec3 origin, Vec3 displacement, std::uint8_t mask = 255) const;
    std::vector<DebugBounds> debug_bounds() const;
    Result<void> sync_transforms(world::World&, double alpha) const;

private:
    struct Impl;
    explicit PhysicsWorld(std::unique_ptr<Impl>);
    std::unique_ptr<Impl> impl_;
};
}
