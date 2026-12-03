// SPDX-License-Identifier: MPL-2.0
#include <nk/audio/physics_trace.hpp>

#include <cmath>
#include <iostream>

int main(int argc, char** argv) {
    using namespace nk;
    if (argc != 2) return 2;
    constexpr auto door = "85000000-0000-4000-8000-000000000001";
    constexpr auto emitter = "85000000-0000-4000-8000-000000000002";
    const auto wav = std::filesystem::path(argv[1]);
    world::Scene scene{world::World{}, wav.parent_path()};
    world::Entity slab{door, "Door", {}, {}, {}, {}};
    slab.transform.position = {0, 0, -1};
    slab.physics.emplace();
    slab.physics->motion = world::PhysicsComponent::Motion::kinematic;
    slab.physics->dimensions = {1, 1, 0.1};
    slab.acoustic_material = world::AcousticMaterial{{0.1, 0.2, 0.3}, {0.12, 0.04, 0.01}};
    auto target = slab.transform;
    if (!scene.world.create(std::move(slab))) return 3;
    world::Entity tone{emitter, "Tone", {}, {}, {}, {}};
    tone.transform.position = {0, 0, -2};
    tone.audio_source.emplace();
    tone.audio_source->asset = wav.filename().string();
    tone.audio_source->loop = true;
    if (!scene.world.create(std::move(tone))) return 4;
    auto physics = physics::PhysicsWorld::from_scene(scene);
    world::AudioSettings profile;
    profile.quality = world::AudioQuality::binaural;
    auto mix = audio::Mixer::create(profile);
    if (!physics || !mix || (*mix)->quality() != profile.quality || !audio::load_scene(**mix, scene)) return 5;
    const auto trace = audio::physics_trace(scene, **physics);
    constexpr world::CameraPose camera{{}, {0, 0, -1}, {0, 1, 0}};
    std::array<float, 8192> samples{};
    const auto rms = [&] {
        (*mix)->update_acoustics(scene, camera, trace);
        if (!(*mix)->render(samples) || !(*mix)->render(samples)) return -1.0;
        double square = 0;
        for (auto sample : samples) square += sample * sample;
        return std::sqrt(square / samples.size());
    };
    const auto closed = rms();
    target.position[1] = 3;
    if (!(*physics)->move_kinematic(door, target) || !(*physics)->advance(1.0 / 60)) return 6;
    const auto open = rms();
    target.position[1] = 0;
    if (!(*physics)->move_kinematic(door, target) || !(*physics)->advance(1.0 / 60)) return 7;
    const auto reclosed = rms();
    std::cout << "Door RMS closed=" << closed << " open=" << open << " reclosed=" << reclosed << '\n';
    return !(closed >= 0 && reclosed >= 0 && open > 0.03 &&
        closed < 0.4 * open && reclosed < 0.4 * open);
}
