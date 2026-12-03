// SPDX-License-Identifier: MPL-2.0
#include <nk/audio/audio.hpp>
#ifdef NK_PHYSICS
#include <nk/audio/physics_trace.hpp>
#endif

#include <charconv>
#include <chrono>
#include <iostream>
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
        std::cerr << "Usage: nk-audio devices [backend] | render SCENE WAV SECONDS | play SCENE SECONDS [backend [device]]\n";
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
    const bool render = command == "render";
    if ((render && argc != 5) || (!render && (command != "play" || argc < 4 || argc > 6))) return usage();
    const std::string_view duration = argv[render ? 4 : 3];
    unsigned seconds{};
    const auto [end, error] = std::from_chars(duration.data(), duration.data() + duration.size(), seconds);
    if (error != std::errc{} || end != duration.data() + duration.size() || !seconds || seconds > 600) return usage();
    auto scene = world::load_scene(argv[2]);
    if (!scene) return fail(scene.error());
    auto mixer = audio::Mixer::create(scene->audio.value_or(world::AudioSettings{}));
    if (!mixer) return fail(mixer.error());
    if (auto result = audio::load_scene(**mixer, *scene); !result) return fail(result.error());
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
