// SPDX-License-Identifier: MPL-2.0
#include <nk/physics/physics.hpp>
#include <charconv>
#include <chrono>
#include <fstream>
#include <iostream>

int main(int argc, char** argv) {
    if (argc != 3 && argc != 4) {
        std::cerr << "Usage: nk-physics <scene.json> <ticks> [debug.svg]\n";
        return 2;
    }
    unsigned ticks{};
    const std::string_view input(argv[2]);
    const auto parsed = std::from_chars(input.data(), input.data() + input.size(), ticks);
    if (parsed.ec != std::errc{} || parsed.ptr != input.data() + input.size() || ticks > 36000) return 2;
    auto scene = nk::world::load_scene(argv[1]);
    if (!scene) { std::cerr << scene.error() << '\n'; return 1; }
    auto physics = nk::physics::PhysicsWorld::from_scene(*scene);
    if (!physics) { std::cerr << physics.error() << '\n'; return 1; }
    const auto start = std::chrono::steady_clock::now();
    for (unsigned i = 0; i < ticks; ++i) {
        auto frame = (*physics)->advance(1.0 / 60.0);
        if (!frame) { std::cerr << frame.error() << '\n'; return 1; }
    }
    const auto ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    auto sync = (*physics)->sync_transforms(scene->world, 1);
    if (!sync) { std::cerr << sync.error() << '\n'; return 1; }
    const auto boxes = (*physics)->debug_bounds();
    std::cout << "bodies=" << boxes.size() << " ticks=" << ticks << " total_step_ms=" << ms << '\n';
    if (argc == 4) {
        std::ofstream out(argv[3]);
        out << "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"-13 -13 26 26\">\n"
            << "<title>Physics collider AABBs (XY projection)</title>\n"
            << "<rect x=\"-13\" y=\"-13\" width=\"26\" height=\"26\" fill=\"#16181d\"/>\n";
        for (const auto& [low, high] : boxes)
            out << "<rect fill=\"none\" stroke=\"#70e1d1\" stroke-width=\".035\" x=\"" << low[0]
                << "\" y=\"" << -high[1] << "\" width=\"" << high[0] - low[0]
                << "\" height=\"" << high[1] - low[1] << "\"/>\n";
        out << "</svg>\n";
        out.close();
        if (!out) { std::cerr << "could not write debug SVG\n"; return 1; }
    }
}
