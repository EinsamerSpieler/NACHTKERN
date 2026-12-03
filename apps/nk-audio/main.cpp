// SPDX-License-Identifier: MPL-2.0
#include <nk/audio/audio.hpp>
#include <nk/world/scene_edit.hpp>
#include <nlohmann/json.hpp>
#ifdef NK_PHYSICS
#include <nk/audio/physics_trace.hpp>
#include <nk/physics/physics.hpp>
#endif

#include <charconv>
#include <chrono>
#include <cmath>
#include <ranges>
#include <iostream>
#include <fstream>
#include <sstream>
#include <thread>

namespace {
int fail(std::string_view reason) {
    std::cerr << reason << '\n';
    return 1;
}
}

int main(int argc, char** argv) {
    using namespace nk;
    const auto usage = [] {
        std::cerr << "Usage: nk-audio devices [backend] | render SCENE WAV SECONDS | play SCENE SECONDS [backend [device]] | replay SCENE EVENTS.csv WAV SECONDS | physics-demo SCENE WAV TICKS | set-bus SCENE BUS GAIN\n";
        return 2;
    };
    if (argc < 2) return usage();
    const std::string_view command = argv[1];
    if (command == "devices") {
        if (argc > 3) return usage();
        auto devices = audio::Mixer::devices(argc == 3 ? argv[2] : "");
        if (!devices) return fail(devices.error());
        for (const auto& name : *devices) std::cout << name << '\n';
        return 0;
    }
    if (command == "set-bus") {
        if (argc != 5) return usage();
        auto scene = world::load_scene(argv[2]);
        if (!scene) return fail(scene.error());
        const auto bus = std::ranges::find(world::audio_bus_names, std::string_view(argv[3]));
        if (bus == world::audio_bus_names.end()) return fail("unknown audio bus");
        double gain{};
        const std::string_view text = argv[4];
        const auto [end, error] = std::from_chars(text.data(), text.data()+text.size(), gain);
        if (error != std::errc{} || end != text.data()+text.size() || !std::isfinite(gain) || gain < 0 || gain > 4)
            return fail("bus gain must be between 0 and 4");
        auto edit = world::SceneEdit::begin(std::move(*scene));
        if (!edit) return fail(edit.error());
        const auto result = edit->apply(nlohmann::json::array({{{"op", "bus-gain"}, {"bus", *bus}, {"value", gain}}}));
        if (!result) return fail(result.error());
        if (auto saved = edit->save(argv[2]); !saved) return fail(saved.error());
        return 0;
    }
    if (command == "physics-demo") {
#ifndef NK_PHYSICS
        return fail("physics-replay requires an NK_PHYSICS build");
#else
        if (argc != 5) return usage();
        const std::string_view tick_text = argv[4];
        unsigned ticks{};
        const auto [tick_end, tick_error] = std::from_chars(tick_text.data(), tick_text.data()+tick_text.size(), ticks);
        if (tick_error != std::errc{} || tick_end != tick_text.data()+tick_text.size() || !ticks || ticks > 36000)
            return usage();
        auto scene = world::load_scene(argv[2]);
        if (!scene) return fail(scene.error());
        auto simulation = physics::PhysicsWorld::from_scene(*scene);
        if (!simulation) return fail(simulation.error());
        (*simulation)->set_collision_events_enabled(true);
        physics::BodySettings drop;
        drop.motion = world::PhysicsComponent::Motion::dynamic;
        drop.shape = world::PhysicsComponent::Shape::sphere;
        drop.dimensions = {0.24,0.24,0.24};
        drop.mass = 0.7;
        drop.pose.position = {0,2,2};
        constexpr std::string_view drop_id = "85000000-0000-4000-8000-000000000001";
        if (auto result = (*simulation)->add(std::string(drop_id), drop); !result) return fail(result.error());
        std::vector<audio::ReplayEvent> events;
        struct TimedCollision { unsigned tick; physics::CollisionEvent event; };
        std::vector<TimedCollision> collision_trace;
        world::CameraPose listener{{}, {0,0,-1}, {0,1,0}};
        for (const auto& id : scene->world.ids()) if (scene->world.find(id)->audio_listener) {
            const auto matrix = scene->world.world_matrix(id);
            if (!matrix) return fail(matrix.error());
            listener = world::camera_pose(*matrix);
            break;
        }
        for (unsigned tick=1; tick<=ticks; ++tick) {
            const auto step = (*simulation)->advance(1.0/60);
            if (!step) return fail(step.error());
            auto collisions = (*simulation)->drain_collision_events();
            if (!collisions) return fail(collisions.error());
            for (const auto& collision : *collisions) {
                collision_trace.push_back({tick, collision});
                const auto a = scene->world.find(collision.body_a);
                const auto b = scene->world.find(collision.body_b);
                const auto surface = a && a->physics && a->physics->motion == world::PhysicsComponent::Motion::dynamic && a->acoustic_material ?
                    a->acoustic_material->surface : b && b->acoustic_material ? b->acoustic_material->surface : std::string("concrete");
                audio::ReplayEvent event;
                event.time_seconds = static_cast<double>(tick) / 60;
                event.tick = tick;
                event.event = "impact";
                event.surface = surface;
                event.position = collision.position;
                event.listener_position = listener.eye;
                event.intensity = collision.intensity;
                events.push_back(std::move(event));
            }
        }
        if (events.empty()) return fail("physics replay produced no collision events");
        auto mixer = audio::Mixer::create(scene->audio.value_or(world::AudioSettings{}));
        if (!mixer) return fail(mixer.error());
        if (auto result = audio::load_scene(**mixer, *scene); !result) return fail(result.error());
        const auto trace = audio::physics_trace(*scene, **simulation);
        (*mixer)->update_acoustics(*scene, listener, trace);
        audio::EventSystem system(**mixer, *scene, trace);
        system.update_listener(listener, trace);
        if (auto result = audio::write_event_replay(**mixer, system, events, argv[3], ticks * (audio::sample_rate/60) + 1); !result)
            return fail(result.error());
        std::ofstream record(std::string(argv[3]) + ".events.csv");
        if (!record) return fail("could not write collision replay record");
        record << "tick,event,surface,asset,source_x,source_y,source_z\n";
        for (const auto& event : system.records()) record << event.tick << ',' << event.event << ',' << event.surface << ',' << event.asset << ','
            << event.position[0] << ',' << event.position[1] << ',' << event.position[2] << '\n';
        std::ofstream physics_record(std::string(argv[3]) + ".physics.csv");
        if (!physics_record) return fail("could not write Jolt collision trace");
        physics_record << "tick,body_a,body_b,x,y,z,impulse,intensity\n";
        for (const auto& collision : collision_trace) physics_record << collision.tick << ',' << collision.event.body_a << ','
            << collision.event.body_b << ',' << collision.event.position[0] << ',' << collision.event.position[1] << ','
            << collision.event.position[2] << ',' << collision.event.impulse << ',' << collision.event.intensity << '\n';
        std::cout << "collision_events=" << system.records().size() << " output=" << argv[3] << '\n';
        return 0;
#endif
    }
    const bool render = command == "render";
    const bool replay = command == "replay";
    if ((render && argc != 5) || (replay && argc != 6) || (!render && !replay && (command != "play" || argc < 4 || argc > 6))) return usage();
    const std::string_view duration = argv[render ? 4 : replay ? 5 : 3];
    unsigned seconds{};
    const auto [end, error] = std::from_chars(duration.data(), duration.data() + duration.size(), seconds);
    if (error != std::errc{} || end != duration.data() + duration.size() || !seconds || seconds > 600) return usage();
    auto scene = world::load_scene(argv[2]);
    if (!scene) return fail(scene.error());
    auto mixer = audio::Mixer::create(scene->audio.value_or(world::AudioSettings{}));
    if (!mixer) return fail(mixer.error());
    if (auto result = audio::load_scene(**mixer, *scene); !result) return fail(result.error());
    if (replay) {
#ifdef NK_PHYSICS
        std::unique_ptr<physics::PhysicsWorld> replay_physics;
        audio::AcousticTrace replay_trace;
        world::CameraPose replay_listener{{}, {0, 0, -1}, {0, 1, 0}};
        if ((*mixer)->quality() != world::AudioQuality::stereo) {
            auto simulation = physics::PhysicsWorld::from_scene(*scene);
            if (!simulation) return fail(simulation.error());
            replay_physics = std::move(*simulation);
            for (const auto& id : scene->world.ids()) if (scene->world.find(id)->audio_listener) {
                const auto matrix = scene->world.world_matrix(id);
                if (!matrix) return fail(matrix.error());
                replay_listener = world::camera_pose(*matrix);
                break;
            }
            replay_trace = audio::physics_trace(*scene, *replay_physics);
            (*mixer)->update_acoustics(*scene, replay_listener, replay_trace);
        }
#endif
        std::ifstream input(argv[3]);
        if (!input) return fail("could not read event replay CSV");
        std::vector<audio::ReplayEvent> events;
        std::string line;
        while (std::getline(input, line)) {
            if (line.empty() || line[0] == '#') continue;
            std::istringstream row(line);
            std::array<std::string, 10> field;
            for (auto& value : field) if (!std::getline(row, value, ',')) return fail("event replay rows require time,event,surface,source_xyz,listener_xyz,tick");
            std::string extra;
            if (std::getline(row, extra, ',')) return fail("event replay row has extra columns");
            try {
                audio::ReplayEvent event;
                event.time_seconds = std::stod(field[0]); event.event = field[1]; event.surface = field[2];
                event.position = {std::stod(field[3]), std::stod(field[4]), std::stod(field[5])};
                event.listener_position = {std::stod(field[6]), std::stod(field[7]), std::stod(field[8])};
                event.tick = std::stoull(field[9]);
                events.push_back(std::move(event));
            } catch (...) { return fail("invalid numeric value in event replay CSV"); }
        }
        audio::EventSystem system(**mixer, *scene
#ifdef NK_PHYSICS
            , replay_trace
#endif
        );
#ifdef NK_PHYSICS
        system.update_listener(replay_listener, replay_trace);
#endif
        if (auto result = audio::write_event_replay(**mixer, system, events, argv[4], seconds * audio::sample_rate); !result)
            return fail(result.error());
        std::ofstream record(std::string(argv[4]) + ".events.csv");
        if (!record) return fail("could not write event replay evidence");
        record << "tick,event,surface,asset,source_x,source_y,source_z\n";
        for (const auto& event : system.records())
            record << event.tick << ',' << event.event << ',' << event.surface << ',' << event.asset << ','
                << event.position[0] << ',' << event.position[1] << ',' << event.position[2] << '\n';
        std::cout << "events=" << system.records().size() << " output=" << argv[4] << '\n';
        return 0;
    }
#ifdef NK_PHYSICS
    if ((*mixer)->quality() != world::AudioQuality::stereo) {
        auto simulation = physics::PhysicsWorld::from_scene(*scene);
        if (!simulation) return fail(simulation.error());
        world::CameraPose listener{{}, {0, 0, -1}, {0, 1, 0}};
        for (const auto& id : scene->world.ids()) if (scene->world.find(id)->audio_listener) {
            const auto matrix = scene->world.world_matrix(id);
            if (!matrix) return fail(matrix.error());
            listener = world::camera_pose(*matrix);
            break;
        }
        (*mixer)->update_acoustics(*scene, listener, audio::physics_trace(*scene, **simulation));
    }
#endif
    const auto selected_quality = (*mixer)->quality();
    if (scene->audio && selected_quality != scene->audio->quality)
        std::cerr << "Requested Steam Audio profile unavailable. Using stereo panning.\n";
    if (render) {
        if (auto result = audio::write_wav(**mixer, argv[3], seconds * audio::sample_rate); !result)
            return fail(result.error());
        return 0;
    }
    if (auto result = (*mixer)->start_device(argc >= 5 ? argv[4] : "", argc >= 6 ? argv[5] : ""); !result)
        return fail(result.error());
    std::this_thread::sleep_for(std::chrono::seconds(seconds));
    auto report = (*mixer)->device_report();
    std::cout << report.backend << " period_frames=" << report.period_frames << " ring_frames=" << report.buffer_frames
        << " callbacks=" << report.callbacks << " underrun_frames=" << report.underrun_frames
        << " max_callback_ns=" << report.max_callback_ns << '\n';
}
