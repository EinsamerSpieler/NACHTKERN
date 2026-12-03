// SPDX-License-Identifier: MPL-2.0
#include <nk/world/world.hpp>

#include <entt/entity/registry.hpp>

#include <algorithm>
#include <cmath>
#include <exception>
#include <map>

namespace nk::world {

struct World::Storage {
    struct Metadata {
        std::string name;
        std::optional<std::string> asset;
        std::optional<Camera> camera;
    };

    struct Parent {
        entt::entity handle{entt::null};
        std::optional<std::string> id;
    };

    entt::registry registry;
    std::map<std::string, entt::entity, std::less<>> entries;

    [[nodiscard]] entt::entity lookup(std::string_view id) const noexcept {
        const auto entry = entries.find(id);
        return entry == entries.end() ? entt::null : entry->second;
    }
};

World::World() : data_(std::make_unique<Storage>()) {}
World::~World() = default;
World::World(World&&) noexcept = default;
World& World::operator=(World&&) noexcept = default;

bool valid_uuid(std::string_view id) noexcept {
    if (id.size() != 36 || id == "00000000-0000-0000-0000-000000000000") return false;
    for (std::size_t i = 0; i < id.size(); ++i) {
        const auto c = id[i];
        if (i == 8 || i == 13 || i == 18 || i == 23) {
            if (c != '-') return false;
        } else if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) {
            return false;
        }
    }
    return true;
}

bool valid_transform(const TransformComponent& value) noexcept {
    const auto bounded = [](double x) { return std::isfinite(x) && std::abs(x) <= 1e6; };
    if (!std::ranges::all_of(value.position, bounded) ||
        !std::ranges::all_of(value.scale, [](double x) { return std::isfinite(x) && std::abs(x) >= 1e-4 && std::abs(x) <= 1e4; })) {
        return false;
    }
    double norm = 0;
    for (double x : value.rotation) norm += x * x;
    return std::isfinite(norm) && std::abs(norm - 1) <= 1e-5;
}

bool valid_camera(const Camera& value) noexcept {
    return (value.projection == Camera::Projection::perspective || value.projection == Camera::Projection::orthographic) &&
        value.fov_degrees >= 1 && value.fov_degrees <= 175 &&
        value.ortho_height >= 0.01 && value.ortho_height <= 1e5 &&
        value.near_plane >= 0.001 && value.far_plane > value.near_plane && value.far_plane <= 1e6 &&
        (!value.exposure || (value.exposure->aperture >= 0.5 && value.exposure->aperture <= 64 &&
            value.exposure->shutter_seconds >= 1.0/25000 && value.exposure->shutter_seconds <= 60 &&
            value.exposure->iso >= 10 && value.exposure->iso <= 204800));
}

Matrix local_matrix(const TransformComponent& value) noexcept {
    const auto [x, y, z, w] = value.rotation;
    const auto [a, b, c] = value.scale;
    return {
        a*(1-2*(y*y+z*z)), a*2*(x*y+w*z), a*2*(x*z-w*y), 0,
        b*2*(x*y-w*z), b*(1-2*(x*x+z*z)), b*2*(y*z+w*x), 0,
        c*2*(x*z+w*y), c*2*(y*z-w*x), c*(1-2*(x*x+y*y)), 0,
        value.position[0], value.position[1], value.position[2], 1,
    };
}

static Matrix multiply(const Matrix& left, const Matrix& right) noexcept {
    Matrix result{};
    for (std::size_t col = 0; col < 4; ++col)
        for (std::size_t row = 0; row < 4; ++row)
            for (std::size_t i = 0; i < 4; ++i)
                result[col*4 + row] += left[i*4 + row] * right[col*4 + i];
    return result;
}

std::optional<Entity> World::find(std::string_view id) const {
    const auto handle = data_->lookup(id);
    if (handle == entt::null) return std::nullopt;
    const auto& meta = data_->registry.get<Storage::Metadata>(handle);
    return Entity{std::string(id), meta.name, data_->registry.get<TransformComponent>(handle),
        data_->registry.get<Storage::Parent>(handle).id, meta.asset, meta.camera,
        data_->registry.try_get<PhysicsComponent>(handle) ?
            std::optional(*data_->registry.try_get<PhysicsComponent>(handle)) : std::nullopt,
        data_->registry.try_get<InteractableComponent>(handle) ?
            std::optional(*data_->registry.try_get<InteractableComponent>(handle)) : std::nullopt,
        data_->registry.try_get<TriggerComponent>(handle) ?
            std::optional(*data_->registry.try_get<TriggerComponent>(handle)) : std::nullopt,
        data_->registry.try_get<AudioSourceComponent>(handle) ?
            std::optional(*data_->registry.try_get<AudioSourceComponent>(handle)) : std::nullopt,
        data_->registry.all_of<AudioListenerComponent>(handle) ?
            std::optional(AudioListenerComponent{}) : std::nullopt,
        data_->registry.try_get<AcousticMaterial>(handle) ?
            std::optional(*data_->registry.try_get<AcousticMaterial>(handle)) : std::nullopt};
}

std::vector<std::string> World::ids() const {
    std::vector<std::string> result;
    result.reserve(data_->entries.size());
    for (const auto& entry : data_->entries) result.push_back(entry.first);
    return result;
}

Result<void> World::create(Entity entity) try {
    if (!valid_uuid(entity.id) || data_->lookup(entity.id) != entt::null) return std::unexpected("invalid or duplicate entity UUID: " + entity.id);
    if (!valid_transform(entity.transform)) return std::unexpected("invalid transform: " + entity.id);
    if (entity.camera && !valid_camera(*entity.camera)) return std::unexpected("invalid camera: " + entity.id);
    if (entity.interactable && (entity.interactable->prompt.empty() || entity.interactable->prompt.size() > 96 ||
        static_cast<unsigned>(entity.interactable->kind) > static_cast<unsigned>(InteractableComponent::Kind::switch_control) ||
        !std::isfinite(entity.interactable->lift) || entity.interactable->lift < 0.1 || entity.interactable->lift > 10 ||
        !std::isfinite(entity.interactable->travel) || entity.interactable->travel < 0.1 || entity.interactable->travel > 10 ||
        ((entity.interactable->kind == InteractableComponent::Kind::switch_control) != entity.interactable->target.has_value()) ||
        (entity.interactable->kind == InteractableComponent::Kind::door && (!entity.physics ||
            entity.physics->motion != PhysicsComponent::Motion::kinematic))))
        return std::unexpected("invalid interactable component: " + entity.id);
    if (entity.trigger && (!entity.physics || !entity.physics->sensor ||
        entity.physics->motion != PhysicsComponent::Motion::fixed ||
        entity.physics->shape == PhysicsComponent::Shape::mesh || entity.trigger->events.size() > 3 ||
        std::ranges::any_of(entity.trigger->events,
            [](const auto& event) { return event.empty() || event.size() > 96; })))
        return std::unexpected("trigger requires a sensor collider: " + entity.id);
    if (entity.interactable && entity.interactable->target && !valid_uuid(*entity.interactable->target))
        return std::unexpected("invalid interactable target UUID: " + entity.id);
    if (entity.physics && (entity.parent || entity.transform.scale != Vec3{1, 1, 1}))
        return std::unexpected("physics entities require a root and unit scale");
    const entt::entity parent = entity.parent ? data_->lookup(*entity.parent) : entt::null;
    if (entity.parent && parent == entt::null) return std::unexpected("missing parent: " + *entity.parent);
    auto entry = data_->entries.emplace(entity.id, entt::null).first;
    try {
        entry->second = data_->registry.create();
        data_->registry.emplace<TransformComponent>(entry->second, entity.transform);
        data_->registry.emplace<Storage::Metadata>(entry->second,
            Storage::Metadata{std::move(entity.name), std::move(entity.asset), entity.camera});
        if (entity.physics) data_->registry.emplace<PhysicsComponent>(entry->second, std::move(*entity.physics));
        if (entity.interactable) data_->registry.emplace<InteractableComponent>(entry->second, std::move(*entity.interactable));
        if (entity.trigger) data_->registry.emplace<TriggerComponent>(entry->second, std::move(*entity.trigger));
        if (entity.audio_source) data_->registry.emplace<AudioSourceComponent>(entry->second, std::move(*entity.audio_source));
        if (entity.audio_listener) data_->registry.emplace<AudioListenerComponent>(entry->second);
        if (entity.acoustic_material) data_->registry.emplace<AcousticMaterial>(entry->second, *entity.acoustic_material);
        data_->registry.emplace<Storage::Parent>(entry->second, Storage::Parent{parent, std::move(entity.parent)});
    } catch (...) {
        if (entry->second != entt::null) data_->registry.destroy(entry->second);
        data_->entries.erase(entry);
        throw;
    }
    return {};
} catch (const std::exception& error) {
    return std::unexpected(error.what());
}

Result<void> World::reparent(std::string_view id, std::optional<std::string> parent) {
    const auto handle = data_->lookup(id);
    if (handle == entt::null) return std::unexpected("entity does not exist");
    if (parent && data_->registry.all_of<PhysicsComponent>(handle)) return std::unexpected("cannot parent a physics body");
    const entt::entity next = parent ? data_->lookup(*parent) : entt::null;
    if (parent && next == entt::null) return std::unexpected("parent does not exist");
    for (auto ancestor = next; ancestor != entt::null; ancestor = data_->registry.get<Storage::Parent>(ancestor).handle) {
        if (ancestor == handle) return std::unexpected("parent cycle");
    }
    data_->registry.get<Storage::Parent>(handle) = {next, std::move(parent)};
    return {};
}

Result<void> World::set_trigger(std::string_view id, TriggerComponent trigger) {
    const auto entry = data_->entries.find(id);
    if (entry == data_->entries.end()) return std::unexpected("entity does not exist");
    if (trigger.events.size() > 3 || std::ranges::any_of(trigger.events,
        [](const auto& event) { return event.empty() || event.size() > 96; }) ||
        !data_->registry.all_of<PhysicsComponent>(entry->second) ||
        !data_->registry.get<PhysicsComponent>(entry->second).sensor ||
        data_->registry.get<PhysicsComponent>(entry->second).motion != PhysicsComponent::Motion::fixed ||
        data_->registry.get<PhysicsComponent>(entry->second).shape == PhysicsComponent::Shape::mesh)
        return std::unexpected("invalid trigger component");
    data_->registry.emplace_or_replace<TriggerComponent>(entry->second, std::move(trigger));
    return {};
}

Result<void> World::set_interactable(std::string_view id, InteractableComponent item) {
    const auto entry = data_->entries.find(id);
    if (entry == data_->entries.end()) return std::unexpected("entity does not exist");
    if (item.prompt.empty() || item.prompt.size() > 96 ||
        static_cast<unsigned>(item.kind) > static_cast<unsigned>(InteractableComponent::Kind::switch_control) ||
        !std::isfinite(item.lift) || item.lift < 0.1 || item.lift > 10 ||
        !std::isfinite(item.travel) || item.travel < 0.1 || item.travel > 10 ||
        ((item.kind == InteractableComponent::Kind::switch_control) != item.target.has_value()) ||
        (item.target && !valid_uuid(*item.target)) ||
        (item.kind == InteractableComponent::Kind::door &&
            (!data_->registry.all_of<PhysicsComponent>(entry->second) ||
             data_->registry.get<PhysicsComponent>(entry->second).motion != PhysicsComponent::Motion::kinematic)))
        return std::unexpected("invalid interactable component");
    data_->registry.emplace_or_replace<InteractableComponent>(entry->second, std::move(item));
    return {};
}

Result<void> World::set_transform(std::string_view id, TransformComponent value) {
    const auto entry = data_->entries.find(id);
    if (entry == data_->entries.end()) return std::unexpected("entity does not exist");
    if (!valid_transform(value)) return std::unexpected("invalid transform");
    if (value.scale != Vec3{1, 1, 1} && data_->registry.all_of<PhysicsComponent>(entry->second))
        return std::unexpected("physics entities require unit scale");
    data_->registry.get<TransformComponent>(entry->second) = value;
    return {};
}

Result<void> World::erase(std::string_view id) try {
    const auto handle = data_->lookup(id);
    if (handle == entt::null) return std::unexpected("entity does not exist");
    std::vector<decltype(data_->entries)::iterator> subtree;
    for (auto entry = data_->entries.begin(); entry != data_->entries.end(); ++entry) {
        for (auto ancestor = entry->second; ancestor != entt::null;
                ancestor = data_->registry.get<Storage::Parent>(ancestor).handle) {
            if (ancestor == handle) {
                subtree.push_back(entry);
                break;
            }
        }
    }
    for (const auto entry : subtree) {
        data_->registry.destroy(entry->second);
        data_->entries.erase(entry);
    }
    return {};
} catch (const std::exception& error) {
    return std::unexpected(error.what());
}

Result<Matrix> World::world_matrix(std::string_view id) const {
    auto handle = data_->lookup(id);
    if (handle == entt::null) return std::unexpected("entity does not exist");
    auto result = local_matrix(data_->registry.get<TransformComponent>(handle));
    while ((handle = data_->registry.get<Storage::Parent>(handle).handle) != entt::null) {
        result = multiply(local_matrix(data_->registry.get<TransformComponent>(handle)), result);
    }
    if (!std::ranges::all_of(result, [](double x) { return std::isfinite(x) && std::abs(x) <= 1e9; })) {
        return std::unexpected("world transform outside supported range");
    }
    return result;
}

}
