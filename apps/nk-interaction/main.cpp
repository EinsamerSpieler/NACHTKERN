// SPDX-License-Identifier: MPL-2.0
#include <nk/interaction/interaction.hpp>
#include <charconv>
#include <sstream>
#include <iostream>
#include <array>
#include <string_view>

namespace {
bool number(std::string_view text, double& value) {
    const auto parsed = std::from_chars(text.data(), text.data()+text.size(), value);
    return parsed.ec == std::errc{} && parsed.ptr == text.data()+text.size();
}
const char* name(nk::interaction::EventType type) {
    using E = nk::interaction::EventType;
    switch (type) {
    case E::hover: return "hover"; case E::blocked: return "blocked";
    case E::activated: return "activated"; case E::locked: return "locked";
    case E::door_opened: return "door_opened"; case E::door_closed: return "door_closed";
    case E::switch_changed: return "switch_changed"; case E::item_picked: return "item_picked";
    case E::item_dropped: return "item_dropped"; case E::trigger_enter: return "trigger_enter";
    case E::trigger_stay: return "trigger_stay"; case E::trigger_exit: return "trigger_exit";
    }
    return "unknown";
}
}

int main(int argc, char** argv) {
    if (argc != 5 || std::string_view(argv[1]) != "replay") {
        std::cerr << "Usage: nk-interaction replay <scene.json> <input.csv> <range-m>\n";
        return 2;
    }
    double range{};
    const std::string_view text(argv[4]);
    const auto parsed = std::from_chars(text.data(), text.data() + text.size(), range);
    if (parsed.ec != std::errc{} || !(range > 0 && range <= 100)) return 2;
    auto scene = nk::world::load_scene(argv[2]);
    if (!scene) { std::cerr << scene.error() << '\n'; return 1; }
    auto physics = nk::physics::PhysicsWorld::from_scene(*scene);
    if (!physics) { std::cerr << physics.error() << '\n'; return 1; }
    std::uint64_t tick{};
    nk::interaction::System system(*scene, **physics, [&](const auto& event) {
        std::cout << event.tick << ',' << event.entity << ',' << (event.name.empty() ? name(event.type) : event.name)
                  << ',' << event.state << '\n';
    });
    auto bytes = nk::world::read_file(argv[3], 4*1024*1024);
    if (!bytes) { std::cerr << bytes.error() << '\n'; return 1; }
    std::istringstream input(*bytes);
    std::string line;
    while (std::getline(input, line)) {
        if (line.empty() || line[0] == '#') continue;
        std::array<std::string_view,7> column{};
        std::string_view text(line);
        for (std::size_t i = 0; i < 6; ++i) {
            const auto comma = text.find(',');
            if (comma == std::string_view::npos) return 2;
            column[i] = text.substr(0,comma); text.remove_prefix(comma+1);
        }
        column[6] = text;
        double x{},y{},z{},fx{},fy{},fz{};
        if (!number(column[0],x) || !number(column[1],y) || !number(column[2],z) ||
            !number(column[3],fx) || !number(column[4],fy) || !number(column[5],fz) ||
            (!column[6].empty() && column[6] != "E" && column[6] != "G")) return 2;
        nk::world::CameraPose camera{{x,y,z},{fx,fy,fz},{0,1,0}};
        auto updated = system.update(1.0/60, ++tick, camera);
        if (!updated) { std::cerr << updated.error() << '\n'; return 1; }
        if (column[6] == "E") {
            auto result = system.interact(camera, range);
            if (!result) { std::cerr << result.error() << '\n'; return 1; }
            if (result->outcome == nk::interaction::Outcome::rejected)
                std::cout << "tick " << tick << ": " << result->feedback << '\n';
        } else if (column[6] == "G") {
            auto result = system.drop();
            if (!result) { std::cerr << result.error() << '\n'; return 1; }
            if (!result->accepted) std::cout << "tick " << tick << ": " << result->feedback << '\n';
        }
    }
}
