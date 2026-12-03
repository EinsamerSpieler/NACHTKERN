// SPDX-License-Identifier: MPL-2.0
#include <nk/physics/physics.hpp>
#include <charconv>
#include <chrono>
#include <fstream>
#include <iostream>
#include <sstream>
#include <iomanip>

namespace {
int replay(int argc, char** argv) {
    if (argc != 6) return 2;
    const std::string_view rate(argv[5]);
    unsigned hz{};
    const auto parsed = std::from_chars(rate.data(), rate.data() + rate.size(), hz);
    if (parsed.ec != std::errc{} || parsed.ptr != rate.data() + rate.size()) return 2;
    auto scene = nk::world::load_scene(argv[2]);
    if (!scene) { std::cerr << scene.error() << '\n'; return 1; }
    const auto camera = scene->world.find(argv[3]);
    const auto matrix = scene->world.world_matrix(argv[3]);
    if (!camera || !camera->camera || !matrix) { std::cerr << "invalid replay camera\n"; return 1; }
    auto simulation = nk::physics::PhysicsWorld::from_scene(*scene);
    if (!simulation) { std::cerr << simulation.error() << '\n'; return 1; }
    auto created = (*simulation)->create_character(nk::world::camera_pose(*matrix));
    if (!created) { std::cerr << created.error() << '\n'; return 1; }
    auto file = nk::world::read_file(argv[4], 4 * 1024 * 1024);
    if (!file) { std::cerr << file.error() << '\n'; return 1; }
    std::istringstream input(*file);
    std::vector<nk::physics::CharacterInput> records;
    std::string line;
    while (std::getline(input, line)) {
        if (line.empty() || line[0] == '#') continue;
        std::istringstream row(line);
        nk::physics::CharacterInput state;
        unsigned repeat{};
        if (!(row >> repeat >> state.forward >> state.right >> state.mouse_x >> state.mouse_y
            >> state.jump >> state.sprint >> state.crouch) || !(row >> std::ws).eof()
            || repeat == 0 || repeat > 36000 - records.size()) {
            std::cerr << "invalid replay record\n";
            return 2;
        }
        records.push_back(state);
        state.jump = false;
        state.mouse_x = state.mouse_y = 0;
        records.insert(records.end(), repeat - 1, state);
    }
    if (records.empty()) return 2;
    auto trace = nk::physics::replay(**simulation, records, hz);
    if (!trace) { std::cerr << trace.error() << '\n'; return 1; }
    std::cout << "tick,x,y,z,grounded,crouched\n" << std::setprecision(9);
    for (std::size_t tick = 0; tick < trace->size(); ++tick) {
        const auto& state = (*trace)[tick];
        std::cout << tick + 1 << ',' << state.feet[0] << ',' << state.feet[1] << ',' << state.feet[2]
            << ',' << state.grounded << ',' << state.crouched << '\n';
    }
    return 0;
}
}

int main(int argc, char** argv) {
    if (argc > 1 && std::string_view(argv[1]) == "replay") return replay(argc, argv);
    if (argc != 3 && argc != 4) {
        std::cerr << "Usage: nk-physics <scene.json> <ticks> [debug.svg]\n"
            << "       nk-physics replay <scene.json> <camera-uuid> <input.txt> <frame-hz>\n";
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
