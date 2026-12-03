// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <nk/world/scene.hpp>
#include <nk/world/camera.hpp>
#include <cstdint>
#include <atomic>
#include <span>

namespace nk::physics {

using world::Vec3;
using world::Result;
using world::TransformComponent;

struct BodySettings : world::PhysicsComponent {
    TransformComponent pose{};
};

struct DebugBounds { Vec3 min; Vec3 max; };
struct CollisionEvent { std::string body_a, body_b; Vec3 position{}; float impulse{}, intensity{}; };
struct RayHit { std::string id; double fraction; };
struct Frame { unsigned ticks; double alpha; double dropped_seconds; };

struct CharacterSettings {
    double walk_speed{3.5}, sprint_speed{6}, crouch_speed{1.7};
    double acceleration{28}, braking{32}, jump_speed{4.8};
    double max_slope_degrees{45}, sensitivity{0.0025};
    bool head_bob{};
};
struct CharacterInput {
    double forward{}, right{}, mouse_x{}, mouse_y{};
    bool jump{}, sprint{}, crouch{};
};
struct CharacterState { Vec3 feet; bool grounded; bool crouched; Vec3 velocity{}; bool jumping{}; };
class PhysicsWorld final {
public:
    static Result<std::unique_ptr<PhysicsWorld>> create(Vec3 gravity = {0, -9.81, 0}, unsigned capacity = 4096);
    static Result<std::unique_ptr<PhysicsWorld>> from_scene(const world::Scene&);
    ~PhysicsWorld();
    PhysicsWorld(const PhysicsWorld&) = delete;
    PhysicsWorld& operator=(const PhysicsWorld&) = delete;
    Result<void> create_character(const world::CameraPose&, const CharacterSettings& = {});
    Result<void> character_input(const CharacterInput&);
    Result<CharacterState> character_state() const;
    // Returns the strongest unconsumed vertical impact from the most recent landing.
    Result<double> consume_character_landing_speed();
    Result<world::CameraPose> character_camera(double alpha) const;
    Result<void> add(std::string id, const BodySettings&, std::span<const Vec3> triangles = {});
    Result<void> erase(std::string_view id);
    Result<Frame> advance(double elapsed);
    void set_collision_events_enabled(bool enabled) noexcept;
    Result<std::vector<CollisionEvent>> drain_collision_events();
    Result<TransformComponent> pose(std::string_view id, double alpha = 1) const;
    Result<void> set_velocity(std::string_view id, Vec3 velocity);
    Result<Vec3> velocity(std::string_view id) const;
    Result<void> impulse(std::string_view id, Vec3 value);
    Result<void> force(std::string_view id, Vec3 value);
    Result<void> activate(std::string_view id);
    Result<bool> active(std::string_view id) const;
    Result<void> set_position(std::string_view id, Vec3 position);
    Result<void> move_kinematic(std::string_view id, const TransformComponent& target);
    Result<bool> can_move_body(std::string_view id, const TransformComponent& target) const;
    Result<std::optional<RayHit>> raycast(Vec3 origin, Vec3 displacement, std::uint8_t mask = 255, bool include_sensors = true) const;
    std::vector<DebugBounds> debug_bounds() const;
    Result<void> sync_transforms(world::World&, double alpha) const;

private:
    struct Impl;
    explicit PhysicsWorld(std::unique_ptr<Impl>);
    std::unique_ptr<Impl> impl_;
};
// Each record is consumed exactly once, in simulation tick order.
Result<std::vector<CharacterState>> replay(PhysicsWorld&, std::span<const CharacterInput>, unsigned frame_hz);

}
