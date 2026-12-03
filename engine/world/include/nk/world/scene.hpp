// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <nk/world/world.hpp>

#include <filesystem>
#include <vector>

namespace nk::world {

enum class SaveMode { replace, create };

struct SceneLight {
    std::string name;
    enum class Type { directional, point, spot };
    Type type{Type::spot};
    Vec3 color{1, 1, 1};
    Vec3 position{};
    Vec3 direction{0, 0, -1};
    double intensity{1500};
    double range{12};
    double inner_degrees{14};
    double outer_degrees{24};
    double pulse_hz{};
    bool shadows{};
    std::optional<std::string> control_entity;
};

struct RenderingSettings {
    enum class ToneMapping { aces, neutral };
    ToneMapping tone_mapping{ToneMapping::aces};
    std::optional<std::string> environment;
    double environment_intensity{4400};
    double sun_intensity{23500};
    bool shadows{true};
    bool ssao{false};
    double ao_radius{0.3};
    double ao_intensity{1};
    double bloom_strength{};
    std::string preset{"custom"};
    std::string aa{"fxaa"};
    std::string debug_view{"lit"};
    unsigned shadow_size{1024};
    std::optional<std::vector<SceneLight>> lights;
    std::optional<SceneLight> flashlight;
};

enum class AudioQuality { stereo, binaural, room };

struct AudioEventVariant {
    std::string asset;
    double volume{1};
    double pitch{1};
};

struct AudioEventDefinition {
    std::string name;
    AudioBus bus{AudioBus::sfx};
    std::vector<AudioEventVariant> variants;
    double volume{1};
    double pitch{1};
};

struct AudioZone {
    std::string name;
    Vec3 center{};
    Vec3 half_extents{1,1,1};
    AudioBus bus{AudioBus::ambience};
    double gain{1};
    double fade_distance{2};
};

struct AudioSettings {
    unsigned max_voices{32};
    AudioQuality quality{AudioQuality::stereo};
    std::array<double, 6> gains{1, 1, 1, 1, 1, 1};
    std::uint64_t event_seed{1};
    double zone_fade_seconds{0.5};
    std::vector<AudioEventDefinition> events;
    std::vector<AudioZone> zones;
};

struct Scene {
    World world;
    std::filesystem::path root;
    std::optional<RenderingSettings> rendering{};
    std::optional<Vec3> gravity{};
    std::optional<AudioSettings> audio{};
};

[[nodiscard]] bool safe_relative_path(std::string_view path) noexcept;
[[nodiscard]] Result<std::filesystem::path> resolve_asset(const std::filesystem::path& root, std::string_view path);
[[nodiscard]] Result<Scene> clone_scene(const Scene& scene);
[[nodiscard]] Result<Scene> load_scene(const std::filesystem::path& file);
[[nodiscard]] Result<void> validate_scene_assets(const Scene& scene);
[[nodiscard]] Result<std::string> serialize_scene(const Scene& scene);
[[nodiscard]] Result<void> save_scene(const Scene& scene, const std::filesystem::path& file,
    SaveMode mode = SaveMode::replace);
[[nodiscard]] Result<Scene> edit_scene(const Scene& scene, const std::filesystem::path& patch);
[[nodiscard]] Result<std::string> read_file(const std::filesystem::path& file, std::size_t limit);

}
