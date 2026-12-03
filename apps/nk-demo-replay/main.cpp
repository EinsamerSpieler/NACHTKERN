// SPDX-License-Identifier: MPL-2.0
#include <nk/audio/physics_trace.hpp>
#include <nk/interaction/interaction.hpp>

#include <chrono>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>

namespace {
template<class T> T checked(nk::world::Result<T> result) {
    if (!result) throw std::runtime_error(result.error());
    if constexpr (!std::is_void_v<T>) return std::move(*result);
}
}

int main(int argc, char** argv) try {
    using namespace nk;
    using Clock = std::chrono::steady_clock;
    if (argc != 4) {
        std::cerr << "Usage: nk-demo-replay SCENE CAMERA INPUT\n";
        return 2;
    }
    auto scene = checked(world::load_scene(argv[1]));
    const auto spawn = world::camera_pose(checked(scene.world.world_matrix(argv[2])));
    auto physics = checked(physics::PhysicsWorld::from_scene(scene));
    checked(physics->create_character(spawn));
    physics->set_collision_events_enabled(true);
    auto mixer = checked(audio::Mixer::create(scene.audio.value_or(world::AudioSettings{})));
    checked(audio::load_scene(*mixer, scene));
    const auto trace = audio::physics_trace(scene, *physics);
    audio::EventSystem sounds(*mixer, scene, trace);
    std::vector<interaction::Event> events;
    interaction::System interaction(scene, *physics, [&](const auto& event) { events.push_back(event); });
    std::ifstream input(argv[3]);
    if (!input) throw std::runtime_error("cannot open input");
    std::string line;
    unsigned tick = 0;
    constexpr double dt = 1.0/60;
    double phys_ms = 0, audio_ms = 0, energy = 0;
    std::array<float, 1600> pcm{};
    std::cout << std::fixed << std::setprecision(5);
    while (std::getline(input, line)) {
        if (line.empty() || line[0] == '#') continue;
        unsigned count{};
        physics::CharacterInput keys;
        std::string label, action, extra;
        std::istringstream row(line);
        if (!(row >> label >> count >> keys.forward >> keys.right >> keys.mouse_x >> keys.mouse_y >> action)
            || row >> extra || count == 0 || count > 3600 || tick + count > 18000
            || (action != "-" && action != "E" && action != "G"))
            throw std::runtime_error("invalid input segment: " + line);
        for (unsigned i = 0; i < count; ++i) {
            ++tick;
            const auto begin = Clock::now();
            const auto previous = checked(physics->character_state());
            checked(physics->character_input(keys));
            keys.mouse_x = keys.mouse_y = 0;
            checked(physics->advance(dt));
            const auto pose = checked(physics->character_camera(1));
            const auto player = checked(physics->character_state());
            if (!i && action == "E") {
                const auto result = checked(interaction.interact(pose, 2.5));
                std::cout << "use " << tick << ' ' << result.target.value_or("none") << ' '
                          << result.locked << ' ' << result.changed << '\n';
            }
            if (!i && action == "G") {
                const auto dropped = checked(interaction.drop());
                if (!dropped.accepted) throw std::runtime_error(dropped.feedback);
            }
            checked(interaction.update(dt, tick, pose));
            const auto contacts = checked(physics->drain_collision_events());
            const auto sound_start = Clock::now();
            phys_ms += std::chrono::duration<double, std::milli>(sound_start - begin).count();
            sounds.update_listener(pose, trace);
            if (tick % 3 == 1) mixer->update_acoustics(scene, pose, trace);
            for (const auto& event : events) {
                std::cout << "event " << event.tick << ' ' << event.entity << ' '
                          << static_cast<int>(event.type) << ' ' << event.state << ' ' << event.name << '\n';
                const auto name = event.type == interaction::EventType::switch_changed ? "switch" :
                    event.type == interaction::EventType::door_opened ? "door" : "";
                if (*name) {
                    const auto e = scene.world.find(event.entity);
                    checked(sounds.emit(name, "metal", e->transform.position, tick));
                }
            }
            events.clear();
            for (const auto& contact : contacts) {
                std::string material = "concrete";
                for (const auto& id : {contact.body_a, contact.body_b}) {
                    const auto e = scene.world.find(id);
                    if (e && e->acoustic_material && e->physics->motion == world::PhysicsComponent::Motion::dynamic)
                        material = e->acoustic_material->surface;
                }
                checked(sounds.emit("impact", material, contact.position, tick, contact.intensity));
            }
            const auto& feet = player.feet;
            world::Vec3 velocity{};
            for (unsigned axis=0; axis<3; ++axis) velocity[axis] = (feet[axis]-previous.feet[axis])/dt;
            std::string surface = "concrete";
            const auto floor = checked(physics->raycast({feet[0],feet[1]+.1,feet[2]}, {0,-.5,0}, 255, false));
            if (floor) {
                const auto e = scene.world.find(floor->id);
                if (e && e->acoustic_material) surface = e->acoustic_material->surface;
            }
            const auto landing_speed = checked(physics->consume_character_landing_speed());
            checked(sounds.update_player(dt, tick, feet, velocity, player.grounded && !player.jumping,
                (std::abs(keys.forward) > 0.001 || std::abs(keys.right) > 0.001) ?
                    audio::Movement::walk : audio::Movement::idle, surface, landing_speed));
            checked(sounds.update_zones(dt, pose.eye));
            checked(mixer->render(pcm));
            for (const auto sample : pcm) energy += sample*sample;
            audio_ms += std::chrono::duration<double,std::milli>(Clock::now()-sound_start).count();
        }
        const auto player = checked(physics->character_state());
        std::cout << "position " << label << ' ' << tick << ' ' << player.feet[0] << ' '
                  << player.feet[1] << ' ' << player.feet[2] << '\n';
    }
    for (const auto& id : scene.world.ids()) {
        const auto e = scene.world.find(id);
        if (e->interactable)
            std::cout << "state " << id << ' ' << e->interactable->locked << ' '
                      << e->interactable->enabled << ' ' << e->transform.position[1] << '\n';
    }
    for (const auto& e : sounds.records())
        std::cout << "sound " << e.tick << ' ' << e.event << ' ' << e.asset << '\n';
    std::cout << "pcm " << tick*800 << ' ' << energy << '\n';
    std::cerr << "ticks=" << tick << " physics_and_interaction_ms=" << phys_ms
              << " audio_and_trace_ms=" << audio_ms << '\n';
    return tick && energy > 0 ? 0 : 1;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
