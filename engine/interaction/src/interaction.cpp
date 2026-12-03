// SPDX-License-Identifier: MPL-2.0
#include <nk/interaction/interaction.hpp>
#include <algorithm>
#include <cmath>

namespace nk::interaction {
namespace {
double length(world::Vec3 p) { return std::sqrt(p[0]*p[0] + p[1]*p[1] + p[2]*p[2]); }
}
System::System(world::Scene& scene, physics::PhysicsWorld& physics, EventSink sink)
    : scene_(scene), physics_(physics), emit_(std::move(sink)) {
    if (!emit_) throw std::invalid_argument("interaction event sink is required");
    for (const auto& id : scene_.world.ids()) {
        const auto entity = scene_.world.find(id);
        if (entity->interactable && entity->interactable->kind == world::InteractableComponent::Kind::door &&
            entity->physics && entity->physics->motion == world::PhysicsComponent::Motion::kinematic) {
            doors_.emplace(id, 0);
            door_open_.emplace(id, false);
        }
    }
}
void System::send(std::string id, EventType type, bool state, std::string name) {
    emit_({tick_, std::move(id), type, state, std::move(name)});
}
world::Result<std::optional<physics::RayHit>> System::query(const world::CameraPose& camera, double range) const {
    if (!(range > 0 && range <= 100) || !std::isfinite(range))
        return std::unexpected("interaction range must be in (0, 100]");
    auto direction = camera.forward;
    const auto magnitude = length(direction);
    if (!std::isfinite(magnitude) || magnitude < 0.999 || magnitude > 1.001)
        return std::unexpected("invalid camera direction");
    for (auto& x : direction) x /= magnitude;
    auto hit = physics_.raycast(camera.eye, {direction[0]*range, direction[1]*range, direction[2]*range}, 255, false);
    if (!hit || !*hit) return hit;
    const auto target = scene_.world.find((**hit).id);
    if (!target) {
        (void)physics_.erase((**hit).id);
        return std::optional<physics::RayHit>{};
    }
    if (!target->interactable && !target->trigger) return std::optional<physics::RayHit>{};
    return hit;
}
world::Result<ResultState> System::focus(const world::CameraPose& camera, double range) {
    auto hit = query(camera, range);
    if (!hit) return std::unexpected(hit.error());
    if (!*hit) { target_.reset(); return ResultState{}; }
    const auto id = (**hit).id;
    const auto entity = scene_.world.find(id);
    if (!entity || !entity->interactable) { target_.reset(); return ResultState{}; }
    target_ = id;
    const auto& item = *entity->interactable;
    return ResultState{id, item.prompt, item.locked, false};
}
world::Result<ResultState> System::interact(const world::CameraPose& camera, double range) {
    if (held_) return ResultState{held_, {}, false, false, Outcome::rejected,
        "Hands occupied — press G to drop"};
    auto hit = query(camera, range);
    if (!hit) return std::unexpected(hit.error());
    if (!*hit) { target_.reset(); return ResultState{{}, {}, false, false, Outcome::rejected, "Nothing in reach"}; }
    const auto id = (**hit).id;
    const auto entity = scene_.world.find(id);
    if (!entity || !entity->interactable)
        return ResultState{{}, {}, false, false, Outcome::rejected, "Nothing in reach"};
    target_ = id;
    const auto component = *entity->interactable;
    send(id, EventType::hover);
    if (!component.enabled) return ResultState{id, component.prompt, component.locked, false, Outcome::rejected, "Unavailable"};
    if (component.locked) { send(id, EventType::locked); return ResultState{id, component.prompt, true, false, Outcome::rejected, "Locked"}; }
    if (component.kind == world::InteractableComponent::Kind::door) {
        const auto door = doors_.find(id);
        if (door == doors_.end()) return ResultState{id, component.prompt, false, false, Outcome::rejected, "Door unavailable"};
        door_open_[id] = !door_open_[id];
    } else if (component.kind == world::InteractableComponent::Kind::switch_control) {
        if (!component.target) return ResultState{id, component.prompt, false, false, Outcome::rejected, "Switch has no target"};
        const auto target = scene_.world.find(*component.target);
        if (!target || !target->interactable) return ResultState{id, component.prompt, false, false, Outcome::rejected, "Switch target unavailable"};
        auto state = *target->interactable;
        if (state.kind == world::InteractableComponent::Kind::door) state.locked = !state.locked;
        else state.enabled = !state.enabled;
        if (!scene_.world.set_interactable(*component.target, state))
            return std::unexpected("could not update switch target");
        send(id, EventType::switch_changed, state.kind == world::InteractableComponent::Kind::door ?
            !state.locked : state.enabled);
    } else if (entity->physics && entity->physics->motion == world::PhysicsComponent::Motion::dynamic) {
        auto result = pickup(camera, range);
        if (!result) return std::unexpected(result.error());
        return ResultState{id, component.prompt, false, result->accepted,
            result->accepted ? Outcome::accepted : Outcome::rejected, result->feedback};
    }
    send(id, EventType::activated);
    return ResultState{id, component.prompt, false, true, Outcome::accepted, {}};
}
world::Result<ResultState> System::update(double seconds, std::uint64_t tick,
        const std::optional<world::CameraPose>& camera) {
    if (!(seconds > 0 && seconds <= 0.1) || !std::isfinite(seconds))
        return std::unexpected("invalid interaction tick duration");
    tick_ = tick;
    bool changed = false;
    if (held_ && camera) {
        const auto item = scene_.world.find(*held_);
        if (!item || !item->physics) {
            if (auto result = physics_.erase(*held_); !result) return std::unexpected(result.error());
            held_.reset();
        }
        else {
            auto position = camera->eye;
            for (std::size_t i = 0; i < 3; ++i) position[i] += camera->forward[i] * 1.15;
            position[1] -= 0.22;
            auto target = item->transform;
            target.position = position;
            auto clear = physics_.can_move_body(*held_, target);
            if (!clear) return std::unexpected(clear.error());
            if (*clear) {
                if (auto result = physics_.set_position(*held_, position); !result) return std::unexpected(result.error());
                if (auto result = physics_.set_velocity(*held_, {0,0,0}); !result) return std::unexpected(result.error());
            }
        }
    }
    for (auto& [id, progress] : doors_) {
        const auto entity = scene_.world.find(id);
        if (!entity || !entity->interactable) return std::unexpected("door entity was removed");
        if (entity->interactable->locked) continue;
        const double destination = door_open_.at(id) ? 1 : 0;
        const double requested = destination;
        const double old = progress;
        progress += std::clamp(requested - progress, -seconds / entity->interactable->travel,
            seconds / entity->interactable->travel);
        if (progress != old) {
            auto position = entity->transform.position;
            position[1] += (progress - old) * entity->interactable->lift;
            auto target = entity->transform;
            target.position = position;
            auto clear = physics_.can_move_body(id, target);
            if (!clear) return std::unexpected(clear.error());
            if (!*clear) { progress = old; send(id, EventType::blocked); continue; }
            auto moved = physics_.move_kinematic(id, target);
            if (!moved) return std::unexpected(moved.error());
            auto synced = scene_.world.set_transform(id, target);
            if (!synced) return std::unexpected(synced.error());
            changed = true;
            if ((old < 1 && progress == 1) || (old > 0 && progress == 0))
                send(id, progress == 1 ? EventType::door_opened : EventType::door_closed, progress == 1);
        }
    }
    const auto character = physics_.character_state();
    if (character) {
        std::set<std::string> now;
        for (const auto& id : scene_.world.ids()) {
            const auto entity = scene_.world.find(id);
            if (!entity->trigger) continue;
            const auto body = physics_.pose(id);
            if (!body) continue;
            const auto& d = entity->physics->dimensions;
            const auto& p = entity->transform.position;
            const auto& c = character->feet;
            if (std::abs(c[0]-p[0]) < d[0]+0.3 && std::abs(c[2]-p[2]) < d[2]+0.3 &&
                c[1] >= p[1]-d[1]-0.02 && c[1] <= p[1]+d[1]+1.8) now.insert(id);
        }
        for (const auto& id : now) {
            const auto trigger = scene_.world.find(id)->trigger;
            const bool entered = !overlaps_.contains(id);
            send(id, entered ? EventType::trigger_enter : EventType::trigger_stay, false,
                trigger && (entered ? !trigger->events.empty() : trigger->events.size() > 2)
                    ? trigger->events[entered ? 0 : 1] : std::string{});
        }
        for (const auto& id : overlaps_) if (!now.contains(id)) {
            const auto entity = scene_.world.find(id);
            send(id, EventType::trigger_exit, false,
                entity && entity->trigger && entity->trigger->events.size() > 1 ? entity->trigger->events.back() : std::string{});
        }
        overlaps_ = std::move(now);
    }
    return ResultState{target_, {}, false, changed};
}
world::Result<ActionResult> System::pickup(const world::CameraPose& camera, double range) {
    if (held_) return ActionResult{false, "Hands occupied — press G to drop"};
    auto hit = query(camera, range);
    if (!hit) return std::unexpected(hit.error());
    if (!*hit) return ActionResult{false, "No pickup target in reach"};
    const auto id = (**hit).id;
    const auto entity = scene_.world.find(id);
    if (!entity || !entity->physics || entity->physics->motion != world::PhysicsComponent::Motion::dynamic ||
        !entity->interactable || !entity->interactable->enabled || entity->interactable->locked)
        return ActionResult{false, "Target cannot be picked up"};
    held_ = id;
    send(id, EventType::item_picked);
    return ActionResult{true, {}};
}
world::Result<ActionResult> System::drop() {
    if (!held_) return ActionResult{false, "Hands are empty"};
    send(*held_, EventType::item_dropped);
    held_.reset();
    return ActionResult{true, {}};
}
}
