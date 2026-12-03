// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <nk/world/scene.hpp>

#include <filesystem>
#include <functional>
#include <nk/world/camera.hpp>
#include <memory>
#include <span>

namespace nk::audio {

inline constexpr unsigned sample_rate = 48000;

enum class Transport { play, pause, stop };

struct DeviceReport {
    std::string backend;
    std::string name;
    unsigned period_frames{};
    unsigned buffer_frames{};
    unsigned callbacks{};
    unsigned underrun_frames{};
    unsigned max_callback_ns{};
};

struct AcousticHit {
    double fraction{};
    world::AcousticMaterial material;
};
using AcousticTrace = std::function<std::optional<AcousticHit>(world::Vec3, world::Vec3)>;

class Mixer final {
public:
    static world::Result<std::unique_ptr<Mixer>> create(const world::AudioSettings& settings);
    ~Mixer();

    world::Result<void> add(std::string id, const std::filesystem::path&, const world::AudioSourceComponent&);
    world::Result<void> remove(std::string_view id);
    world::Result<void> transport(std::string_view id, Transport);
    world::Result<void> set_source(std::string_view id, world::Vec3 position, float volume, float pitch);
    [[nodiscard]] world::AudioQuality quality() const noexcept;
    void update_acoustics(const world::Scene&, const world::CameraPose&, const AcousticTrace& trace = {});
    void set_listener(world::Vec3 position, world::Vec3 forward, world::Vec3 up);
    world::Result<void> set_bus(world::AudioBus, float gain);

    // Offline reads are exclusive with the live producer. Stereo, interleaved float PCM.
    world::Result<void> render(std::span<float> output);
    world::Result<void> start_device(std::string_view backend = {}, std::string_view device = {});
    void stop_device();
    [[nodiscard]] DeviceReport device_report() const;
    static world::Result<std::vector<std::string>> devices(std::string_view backend);

private:
    struct State;
    explicit Mixer(std::unique_ptr<State>);
    std::unique_ptr<State> state_;
};

world::Result<void> load_scene(Mixer&, const world::Scene&);
world::Result<void> write_wav(Mixer&, const std::filesystem::path&, unsigned frames);

}
