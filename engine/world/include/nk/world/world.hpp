// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <array>
#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace nk::world {

using Vec3 = std::array<double, 3>;
using Quaternion = std::array<double, 4>;
using Matrix = std::array<double, 16>; // Column-major.

template<class T>
using Result = std::expected<T, std::string>;

struct TransformComponent {
    Vec3 position{};
    Quaternion rotation{0, 0, 0, 1};
    Vec3 scale{1, 1, 1};
    bool operator==(const TransformComponent&) const = default;
};

struct Exposure {
    double aperture{8};
    double shutter_seconds{1.0 / 125};
    double iso{100};
};

struct Camera {
    enum class Projection { perspective, orthographic };
    Projection projection{Projection::perspective};
    double fov_degrees{60};
    double ortho_height{8};
    double near_plane{0.05};
    double far_plane{100};
    std::optional<Exposure> exposure{};
};

struct PhysicsComponent {
    enum class Motion { fixed, dynamic, kinematic };
    enum class Shape { box, sphere, capsule, mesh };
    Motion motion{};
    Shape shape{};
    // Box half extents, sphere radius in X, capsule radius in X and cylinder half-height in Y.
    Vec3 dimensions{0.5, 0.5, 0.5};
    double mass{1};
    double friction{0.2};
    double restitution{};
    double damping{0.05};
    std::uint8_t layer{};
    std::uint8_t mask{255};
    bool continuous{};
    bool allow_sleep{true};
    bool sensor{};
    std::vector<Vec3> triangles;
};

struct InteractableComponent {
    enum class Kind { generic, door, switch_control };
    Kind kind{Kind::generic};
    std::string prompt{"Interact"};
    std::optional<std::string> target;
    double travel{1.2};
    double lift{1.0};
    bool locked{};
    bool enabled{true};
};

struct TriggerComponent {
    std::vector<std::string> events;
};

enum class AudioBus : unsigned { master, music, sfx, ambience, voice, ui, count };

inline constexpr std::array<std::string_view, 6> audio_bus_names{
    "master", "music", "sfx", "ambience", "voice", "ui"
};

struct AudioSourceComponent {
    std::string asset;
    AudioBus bus{AudioBus::sfx};
    double volume{1};
    double pitch{1};
    unsigned priority{128};
    bool spatial{true};
    bool stream{};
    bool loop{};
    bool autoplay{true};
    double directivity{};
};

struct AudioListenerComponent {};

struct AcousticMaterial {
    Vec3 absorption{0.12, 0.2, 0.3};
    Vec3 transmission{0.16, 0.06, 0.02};
    std::string surface{"concrete"};
};

struct Entity {
    std::string id;
    std::string name;
    TransformComponent transform;
    std::optional<std::string> parent;
    std::optional<std::string> asset;
    std::optional<Camera> camera;
    std::optional<PhysicsComponent> physics{};
    std::optional<InteractableComponent> interactable{};
    std::optional<TriggerComponent> trigger{};
    std::optional<AudioSourceComponent> audio_source{};
    std::optional<AudioListenerComponent> audio_listener{};
    std::optional<AcousticMaterial> acoustic_material{};
};

[[nodiscard]] bool valid_uuid(std::string_view id) noexcept;
[[nodiscard]] bool valid_transform(const TransformComponent& value) noexcept;
[[nodiscard]] bool valid_camera(const Camera& value) noexcept;
[[nodiscard]] Matrix local_matrix(const TransformComponent& value) noexcept;

class World final {
public:
    World();
    ~World();
    World(World&&) noexcept;
    World& operator=(World&&) noexcept;
    World(const World&) = delete;
    World& operator=(const World&) = delete;

    [[nodiscard]] Result<void> create(Entity entity);
    [[nodiscard]] Result<void> erase(std::string_view id);
    [[nodiscard]] Result<void> reparent(std::string_view id, std::optional<std::string> parent);
    [[nodiscard]] Result<void> set_trigger(std::string_view id, TriggerComponent);
    [[nodiscard]] Result<void> set_interactable(std::string_view id, InteractableComponent);
    [[nodiscard]] Result<void> set_transform(std::string_view id, TransformComponent value);
    [[nodiscard]] std::optional<Entity> find(std::string_view id) const;
    [[nodiscard]] std::vector<std::string> ids() const;
    [[nodiscard]] Result<Matrix> world_matrix(std::string_view id) const;

private:
    struct Storage;
    std::unique_ptr<Storage> data_;
};

}
