// SPDX-License-Identifier: MPL-2.0
#pragma once
#include <nk/physics/physics.hpp>
#include <map>
#include <set>
#include <functional>

namespace nk::interaction {

enum class EventType { hover, blocked, activated, locked, door_opened, door_closed,
    switch_changed, item_picked, item_dropped, trigger_enter, trigger_stay, trigger_exit };
struct Event { std::uint64_t tick; std::string entity; EventType type; bool state{}; std::string name; };
using EventSink = std::function<void(const Event&)>;
enum class Outcome { none, accepted, rejected };
struct ResultState {
    std::optional<std::string> target;
    std::string prompt;
    bool locked{};
    bool changed{};
    Outcome outcome{Outcome::none};
    std::string feedback;
};
struct ActionResult { bool accepted{}; std::string feedback; };
class System final {
public:
    System(world::Scene&, physics::PhysicsWorld&, EventSink);
    world::Result<ResultState> focus(const world::CameraPose&, double range);
    world::Result<ResultState> interact(const world::CameraPose&, double range);
    world::Result<ResultState> update(double tick_seconds, std::uint64_t tick,
        const std::optional<world::CameraPose>& camera = std::nullopt);
    world::Result<ActionResult> pickup(const world::CameraPose&, double range);
    world::Result<ActionResult> drop();
    [[nodiscard]] std::optional<std::string> held() const { return held_; }
    [[nodiscard]] const std::set<std::string>& overlaps() const { return overlaps_; }
private:
    world::Scene& scene_;
    physics::PhysicsWorld& physics_;
    EventSink emit_;
    std::map<std::string, double, std::less<>> doors_;
    std::map<std::string, bool, std::less<>> door_open_;
    std::set<std::string> overlaps_;
    std::optional<std::string> held_, target_;
    std::uint64_t tick_{};
    world::Result<std::optional<physics::RayHit>> query(const world::CameraPose&, double) const;
    void send(std::string, EventType, bool = false, std::string = {});
};
}
