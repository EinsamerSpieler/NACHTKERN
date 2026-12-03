// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <nk/world/scene.hpp>

#include <filesystem>
#include <functional>
#include <nk/world/camera.hpp>
#include <memory>
#include <optional>
#include <span>
#include <map>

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
    world::Result<void> trigger(std::string id, const std::filesystem::path&, const world::AudioSourceComponent&, world::Vec3 position);
    world::Result<void> set_event_position(std::string_view id, world::Vec3 position,
        const world::CameraPose&, const std::optional<AcousticHit>&);

    // Offline reads are exclusive with the live producer. Stereo, interleaved float PCM.
    world::Result<void> render(std::span<float> output);
    world::Result<void> start_device(std::string_view backend = {}, std::string_view device = {});
    void stop_device();
    [[nodiscard]] DeviceReport device_report() const;
    [[nodiscard]] std::size_t source_count() const;
    static world::Result<std::vector<std::string>> devices(std::string_view backend);

private:
    struct State;
    explicit Mixer(std::unique_ptr<State>);
    std::unique_ptr<State> state_;
};

enum class Movement { idle, walk, sprint, crouch };
struct EventRecord { std::uint64_t tick{}; std::string event; std::string surface; std::string asset; world::Vec3 position{}; float intensity{1}; };
struct ReplayEvent { double time_seconds{}; std::uint64_t tick{}; std::string event; std::string surface;
    world::Vec3 position{}; world::Vec3 listener_position{}; float intensity{1}; };

// Deterministic gameplay-to-audio router. Calls are made on the game/replay thread.
class EventSystem final {
public:
    EventSystem(Mixer&, const world::Scene&, AcousticTrace trace = {});
    world::Result<void> emit(std::string_view event, std::string_view surface, world::Vec3 position,
        std::uint64_t tick, float intensity = 1);
    world::Result<void> update_player(double dt, std::uint64_t tick, world::Vec3 position,
        world::Vec3 velocity, bool grounded, Movement movement, std::string_view surface, double landing_speed = 0);
    world::Result<void> update_zones(double dt, world::Vec3 listener);
    void update_listener(const world::CameraPose& pose, AcousticTrace trace = {});
    void update_listener_position(world::Vec3 position);
    [[nodiscard]] const std::vector<EventRecord>& records() const noexcept { return records_; }
private:
    Mixer& mixer_;
    const world::Scene& scene_;
    std::uint64_t random_{};
    std::uint64_t serial_{};
    double step_distance_{};
    Movement previous_movement_{Movement::idle};
    std::string previous_surface_;
    std::array<double, 6> zone_gain_{};
    std::vector<EventRecord> records_;
    world::CameraPose listener_{};
    AcousticTrace trace_;
    world::Result<void> emit_named(std::string_view, std::string_view, world::Vec3, std::uint64_t, float);
};

world::Result<void> load_scene(Mixer&, const world::Scene&);
world::Result<void> write_wav(Mixer&, const std::filesystem::path&, unsigned frames);
world::Result<void> write_event_replay(Mixer&, EventSystem&, const std::vector<ReplayEvent>&,
    const std::filesystem::path&, unsigned frames);

}
