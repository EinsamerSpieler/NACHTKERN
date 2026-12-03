// SPDX-License-Identifier: MPL-2.0
#include <nk/audio/audio.hpp>
#include <cmath>
#include <iostream>

int main(int argc, char** argv) {
    using namespace nk;
    if (argc != 2) return 2;
    auto scene = world::load_scene(argv[1]);
    if (!scene || !scene->audio) return 3;
    auto mixer = audio::Mixer::create(*scene->audio);
    if (!mixer || !audio::load_scene(**mixer, *scene)) return 4;
    const auto authored_sources = (*mixer)->source_count();
    audio::EventSystem events(**mixer, *scene);
    constexpr double dt = 1.0 / 60;
    world::Vec3 position{};
    for (std::uint64_t tick=1; tick<=120; ++tick) {
        position[0] += 2.5 * dt;
        if (auto result = events.update_player(dt, tick, position, {2.5,0,0}, true, audio::Movement::walk, "concrete"); !result) return 5;
        std::array<float, 512> pcm{};
        if (!(*mixer)->render(pcm)) return 6;
    }
    const auto walk_count = events.records().size();
    if (walk_count != 3) { std::cerr << "walk steps=" << walk_count << '\n'; return 7; }
    for (std::uint64_t tick=121; tick<=240; ++tick) {
        position[0] += 3.0 * dt;
        if (!events.update_player(dt, tick, position, {3.0,0,0}, true, audio::Movement::sprint, "metal")) return 8;
        std::array<float, 512> pcm{};
        if (!(*mixer)->render(pcm)) return 9;
    }
    const auto sprint_count = events.records().size() - walk_count;
    if (sprint_count != 3 || events.records().back().event != "footstep.metal.sprint") return 10;
    if (!events.update_player(dt, 241, position, {0,-3,0}, false, audio::Movement::idle, "metal") ||
        !events.update_player(dt, 242, position, {0,-3,0}, true, audio::Movement::idle, "metal")) return 11;
    if (events.records().back().event != "land.metal") return 12;
    if (!events.update_zones(0.01, {-4.3,0,-2}) || !events.update_zones(0.01, {20,0,20})) return 13;
    for (unsigned block=0; block<400; ++block) {
        std::array<float, 512> pcm{};
        if (!(*mixer)->render(pcm)) return 14;
    }
    if ((*mixer)->source_count() != authored_sources) {
        std::cerr << "one-shot resource cleanup mismatch: " << (*mixer)->source_count() << " vs " << authored_sources << '\n';
        return 15;
    }
    std::cout << "walk_steps=" << walk_count << " sprint_steps=" << sprint_count
              << " landing=" << events.records().back().event << '\n';
    return 0;
}
