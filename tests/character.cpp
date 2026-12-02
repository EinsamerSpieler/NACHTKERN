// SPDX-License-Identifier: MPL-2.0
#include <nk/physics/physics.hpp>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <iostream>

using namespace nk::physics;
namespace {
void require(bool ok, const char* message) {
    if (!ok) { std::cerr << message << '\n'; std::exit(1); }
}
std::string block(PhysicsWorld& world, unsigned number, Vec3 position, Vec3 dimensions,
    double angle = 0, bool dynamic = false) {
    char id[37];
    std::snprintf(id, sizeof id, "00000000-0000-4000-8000-%012x", number);
    BodySettings settings;
    settings.pose.position = position;
    settings.pose.rotation = {std::sin(angle/2), 0, 0, std::cos(angle/2)};
    settings.dimensions = dimensions;
    if (dynamic) settings.motion = BodySettings::Motion::dynamic;
    require(world.add(id, settings).has_value(), "body creation");
    return id;
}
std::unique_ptr<PhysicsWorld> scene() {
    auto made = PhysicsWorld::create();
    require(made.has_value(), "world creation");
    auto world = std::move(*made);
    block(*world, 1, {0, -0.5, 0}, {20, 0.5, 20});
    return world;
}
void spawn(PhysicsWorld& world) {
    require(world.create_character({{0, 1.67, 0}, {0, 0, -1}, {0, 1, 0}}).has_value(), "character spawn");
}
std::vector<CharacterState> run(PhysicsWorld& world, std::vector<CharacterInput> input, unsigned hz = 60) {
    auto result = replay(world, input, hz);
    require(result.has_value(), "tick replay");
    return std::move(*result);
}
std::vector<CharacterState> wall(unsigned hz) {
    auto world = scene();
    block(*world, 2, {0, 1.3, -3}, {3, 1.3, 0.1});
    spawn(*world);
    std::vector<CharacterInput> input(120, {.forward=1});
    input[15].jump = true;
    const auto trace = run(*world, input, hz);
    require(trace[28].feet[1] > 0.5 && !trace[28].grounded, "jump leaves ground");
    require(trace.back().grounded && trace.back().feet[2] > -2.63 && trace.back().feet[2] < -2.45, "wall stops character");
    return trace;
}
}
int main() {
    const auto slow = wall(30);
    const auto fast = wall(144);
    require(slow.size() == fast.size(), "equal replay lengths");
    for (std::size_t i = 0; i < slow.size(); ++i)
        require(slow[i].feet == fast[i].feet && slow[i].grounded == fast[i].grounded, "cross-frame-rate replay");

    auto stairs = scene();
    block(*stairs, 2, {0, 0.09, -1.5}, {2, 0.09, 0.4});
    block(*stairs, 3, {0, 0.18, -2.3}, {2, 0.18, 0.4});
    block(*stairs, 4, {0, 0.27, -3.1}, {2, 0.27, 0.4});
    spawn(*stairs);
    const auto steps = run(*stairs, std::vector<CharacterInput>(67, {.forward=1}));
    require(steps.back().feet[1] > 0.45 && steps.back().feet[2] < -2.7, "climb stairs");

    auto ramp = scene();
    block(*ramp, 2, {0, 0.48, -3}, {2, 0.10, 2}, 0.28);
    spawn(*ramp);
    const auto slope = run(*ramp, std::vector<CharacterInput>(76, {.forward=1}));
    require(slope.back().feet[1] > 0.6 && slope.back().grounded, "walk on ramp");

    auto ceiling = scene();
    block(*ceiling, 2, {0, 1.4, -2}, {2, 0.2, 0.8});
    spawn(*ceiling);
    std::vector<CharacterInput> crawl(120, {.forward=1, .crouch=true});
    for (std::size_t i = 85; i < crawl.size(); ++i) crawl[i] = {};
    auto low = run(*ceiling, crawl);
    require(low.back().crouched && low.back().feet[2] < -1.4 && low.back().feet[2] > -2.75, "ceiling blocks standing");
    const auto clear = run(*ceiling, std::vector<CharacterInput>(65, {.forward=1}));
    require(!clear.back().crouched && clear.back().feet[2] < -3, "stand after clearing ceiling");

    auto straight = scene();
    auto diagonal = scene();
    spawn(*straight);
    spawn(*diagonal);
    const auto a = run(*straight, std::vector<CharacterInput>(60, {.forward=1})).back().feet;
    const auto b = run(*diagonal, std::vector<CharacterInput>(60, {.forward=1, .right=1})).back().feet;
    require(std::abs(std::hypot(b[0], b[2]) - std::abs(a[2])) < 0.01, "diagonal input normalized");

    auto crate = scene();
    auto box = block(*crate, 2, {0, 0.26, -1.8}, {0.25, 0.25, 0.25}, 0, true);
    spawn(*crate);
    run(*crate, std::vector<CharacterInput>(90, {.forward=1}));
    require(crate->pose(box)->position[2] < -2.3, "character pushes dynamic object");
}
