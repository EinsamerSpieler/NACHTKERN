// SPDX-License-Identifier: MPL-2.0
#include <nk/physics/physics.hpp>
#include <cmath>
#include <cstdlib>
#include <iostream>

using namespace nk::physics;
namespace {
void require(bool condition, const char* description) {
    if (!condition) { std::cerr << description << '\n'; std::exit(1); }
}
constexpr auto ground = "00000000-0000-4000-8000-000000000001";
constexpr auto ball = "00000000-0000-4000-8000-000000000002";
double run(unsigned hz) {
    auto made = PhysicsWorld::create();
    require(made.has_value(), "create");
    auto& physics = **made;
    BodySettings floor;
    floor.pose.position = {0, -0.5, 0};
    floor.dimensions = {10, 0.5, 10};
    require(physics.add(ground, floor).has_value(), "floor");
    BodySettings sphere;
    sphere.motion = BodySettings::Motion::dynamic;
    sphere.shape = BodySettings::Shape::sphere;
    sphere.pose.position = {0, 3, 0};
    sphere.damping = 0;
    require(physics.add(ball, sphere).has_value(), "sphere");
    for (unsigned i = 0; i < hz / 2; ++i) require(physics.advance(1.0 / hz).has_value(), "step");
    require(std::abs(physics.velocity(ball)->at(1) + 4.905) < 0.001, "fall acceleration");
    const double height = physics.pose(ball)->position[1];
    require(physics.pose(ball, 0)->position[1] > height, "render interpolation");
    for (unsigned i = 0; i < hz * 4; ++i) require(physics.advance(1.0 / hz).has_value(), "settle");
    require(std::abs(physics.pose(ball)->position[1] - 0.5) < 0.03, "resting contact");
    require(!physics.active(ball).value(), "sleep");
    auto ray = physics.raycast({0, 4, 0}, {0, -6, 0});
    require(ray && *ray && (*ray)->id == ball, "nearest ray hit");
    require(physics.raycast({0, 4, 0}, {0, -6, 0}, 0)->has_value() == false, "ray mask");
    require(physics.impulse(ball, {0, 2, 0}).has_value(), "impulse");
    require(physics.active(ball).value() && physics.velocity(ball)->at(1) > 1.99, "wake and velocity");
    require(physics.erase(ball).has_value() && !physics.pose(ball), "erase");
    require(physics.add(ball, sphere).has_value(), "recreate");
    return height;
}
}
void collision_modes() {
    auto made = PhysicsWorld::create({0, 0, 0}, 3);
    require(made.has_value(), "zero gravity world");
    auto& physics = **made;
    BodySettings wall;
    wall.dimensions = {0.05, 2, 2};
    wall.layer = 1;
    require(physics.add(ground, wall).has_value(), "thin wall");
    BodySettings projectile;
    projectile.motion = BodySettings::Motion::dynamic;
    projectile.shape = BodySettings::Shape::sphere;
    projectile.dimensions = {0.1, 0.1, 0.1};
    projectile.pose.position = {-2, 0, 0};
    projectile.continuous = true;
    projectile.damping = 0;
    require(physics.add(ball, projectile).has_value(), "CCD projectile");
    require(physics.set_velocity(ball, {250, 0, 0}).has_value(), "fast velocity");
    require(physics.advance(1.0/60).has_value(), "CCD tick");
    require(physics.pose(ball)->position[0] < -0.1, "CCD prevents wall tunneling");
    require(physics.erase(ball).has_value(), "remove projectile");
    projectile.mask = 1;
    require(physics.add(ball, projectile).has_value(), "filtered projectile");
    require(physics.set_velocity(ball, {250, 0, 0}).has_value(), "filtered velocity");
    require(physics.advance(1.0/60).has_value(), "filtered tick");
    require(physics.pose(ball)->position[0] > 1, "mutual collision filter");
    require(physics.erase(ball).has_value(), "remove filtered projectile");

    BodySettings platform;
    platform.motion = BodySettings::Motion::kinematic;
    platform.shape = BodySettings::Shape::capsule;
    platform.pose.position = {5, 0, 0};
    auto target = platform.pose;
    target.position[0] += 0.2;
    require(physics.add(ball, platform).has_value(), "kinematic capsule");
    require(physics.move_kinematic(ball, target).has_value(), "kinematic target");
    require(physics.advance(1.0/60).has_value(), "kinematic tick");
    require(std::abs(physics.pose(ball)->position[0] - 5.2) < 0.001, "kinematic motion");

    BodySettings mesh;
    mesh.shape = BodySettings::Shape::mesh;
    mesh.pose.position = {0, 0, 10};
    const std::array<Vec3, 3> face{{{-2, 0, -2}, {0, 0, 2}, {2, 0, -2}}};
    constexpr auto triangle = "00000000-0000-4000-8000-000000000003";
    require(physics.add(triangle, mesh, face).has_value(), "static triangle");
    const auto hit = physics.raycast({0, 2, 10}, {0, -4, 0});
    require(hit && *hit && (*hit)->id == triangle, "mesh ray");
    require(!physics.add("00000000-0000-4000-8000-000000000004", wall), "bounded body capacity");
    require(physics.debug_bounds().size() == 3, "debug bounds for all bodies");
}
void collision_audio_events() {
    auto made = PhysicsWorld::create({0, 0, 0}, 4);
    require(made.has_value(), "impact world");
    auto& physics = **made;
    BodySettings wall;
    wall.dimensions = {0.5, 2, 2};
    constexpr auto wall_id = "00000000-0000-4000-8000-000000000011";
    constexpr auto ball_id = "00000000-0000-4000-8000-000000000012";
    require(physics.add(wall_id, wall).has_value(), "impact wall");
    BodySettings ball_settings;
    ball_settings.motion = BodySettings::Motion::dynamic;
    ball_settings.shape = BodySettings::Shape::sphere;
    ball_settings.dimensions = {0.5,0.5,0.5};
    ball_settings.pose.position = {-1.1,0,0};
    ball_settings.damping = 0;
    require(physics.add(ball_id, ball_settings).has_value(), "impact ball");
    physics.set_collision_events_enabled(true);
    require(physics.set_velocity(ball_id, {20,0,0}).has_value(), "impact speed");
    for (unsigned tick=0; tick<8; ++tick) require(physics.advance(1.0/60).has_value(), "impact simulation");
    const auto events = physics.drain_collision_events();
    require(events && !events->empty(), "Jolt contact emits an impact event");
    require((*events)[0].intensity > 0.25f && (*events)[0].intensity <= 4.0f, "impact intensity is bounded and velocity dependent");
    require(((*events)[0].body_a == wall_id && (*events)[0].body_b == ball_id) ||
        ((*events)[0].body_b == wall_id && (*events)[0].body_a == ball_id), "impact keeps stable entity IDs");
    require(physics.drain_collision_events()->empty(), "collision events drain once");
}

int main(int argc, char** argv) {
    require(argc == 2, "fixture argument");
    const auto scene = nk::world::load_scene(argv[1]);
    require(scene.has_value(), "physics scene loads");
    const auto serialized = nk::world::serialize_scene(*scene);
    require(serialized && serialized->find("\"gravity\"") != std::string::npos, "serialized gravity");
    require(serialized->find("\"physics\"") != std::string::npos, "serialized bodies");
    auto fixture = PhysicsWorld::from_scene(*scene);
    require(fixture.has_value(), "fixture body creation");
    for (unsigned i = 0; i < 600; ++i) require((*fixture)->advance(1.0/60).has_value(), "fixture tick");
    const auto top = (*fixture)->pose("13130000-0000-4000-8000-000000000009");
    require(top && std::abs(top->position[1] - 4.5) < 0.1, "stable five-box stack");
    auto mutable_scene = nk::world::load_scene(argv[1]);
    require(mutable_scene && (*fixture)->sync_transforms(mutable_scene->world, 1).has_value(), "ECS pose sync");
    require(mutable_scene->world.find("13130000-0000-4000-8000-000000000009")->transform == *top,
        "ECS matches authoritative pose");
    collision_modes();
    collision_audio_events();
    require(std::abs(run(30) - run(144)) < 0.000001, "render rate independence");
}
