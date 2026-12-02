// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <array>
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

struct Entity {
    std::string id;
    std::string name;
    TransformComponent transform;
    std::optional<std::string> parent;
    std::optional<std::string> asset;
    std::optional<Camera> camera;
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
    [[nodiscard]] Result<void> set_transform(std::string_view id, TransformComponent value);
    [[nodiscard]] std::optional<Entity> find(std::string_view id) const;
    [[nodiscard]] std::vector<std::string> ids() const;
    [[nodiscard]] Result<Matrix> world_matrix(std::string_view id) const;

private:
    struct Storage;
    std::unique_ptr<Storage> data_;
};

}
