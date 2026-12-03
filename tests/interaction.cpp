// SPDX-License-Identifier: MPL-2.0
#include <nk/interaction/interaction.hpp>
#include <cstdlib>
#include <algorithm>
#include <iostream>
#include <vector>

using namespace nk;
namespace {
void require(bool ok, const char* message) {
    if (!ok) { std::cerr << message << '\n'; std::exit(1); }
}
world::Entity make_entity(std::string id, std::string name, world::Vec3 p,
        world::PhysicsComponent::Motion motion, world::PhysicsComponent::Shape shape,
        world::Vec3 dimensions, bool sensor = false) {
    world::Entity e;
    e.id = std::move(id); e.name = std::move(name); e.transform.position = p;
    e.physics = world::PhysicsComponent{};
    e.physics->motion = motion; e.physics->shape = shape; e.physics->dimensions = dimensions;
    e.physics->sensor = sensor;
    return e;
}
}
int main(int argc, char** argv) {
    require(argc == 2, "scene argument");
    auto loaded = world::load_scene(argv[1]);
    require(loaded.has_value(), "interaction scene loads and components validate");
    auto serialized = world::serialize_scene(*loaded);
    require(serialized && serialized->find("\"interactable\"") != std::string::npos, "interaction serialization");
    require(serialized->find("\"trigger\"") != std::string::npos, "trigger serialization");
    auto again = world::serialize_scene(*loaded);
    require(again && *again == *serialized, "scene serialization is deterministic");
    auto bodies = physics::PhysicsWorld::create({0,0,0});
    require(bodies.has_value(), "physics world");
    world::Scene scene;
    auto target = make_entity("15150000-0000-4000-8000-000000000010", "switch",
        {0,0,-2}, world::PhysicsComponent::Motion::fixed, world::PhysicsComponent::Shape::box, {0.25,0.25,0.25});
    target.interactable = world::InteractableComponent{};
    target.interactable->prompt = "Toggle test light";
    require(scene.world.create(target).has_value(), "create interactable");
    physics::BodySettings target_body;
    static_cast<world::PhysicsComponent&>(target_body) = *target.physics;
    target_body.pose = target.transform;
    require((*bodies)->add(target.id,target_body).has_value(), "add target collider");
    auto wall = make_entity("15150000-0000-4000-8000-000000000011", "occluding wall",
        {0,0,-1}, world::PhysicsComponent::Motion::fixed, world::PhysicsComponent::Shape::box, {1,1,0.1});
    require(scene.world.create(wall).has_value(), "create occluding wall");
    physics::BodySettings wall_body;
    static_cast<world::PhysicsComponent&>(wall_body) = *wall.physics;
    wall_body.pose = wall.transform;
    require((*bodies)->add(wall.id,wall_body).has_value(), "add wall collider");
    auto door = make_entity("15150000-0000-4000-8000-000000000012", "locked door",
        {3,0,-3}, world::PhysicsComponent::Motion::kinematic, world::PhysicsComponent::Shape::box, {0.5,0.8,0.1});
    door.interactable = world::InteractableComponent{};
    door.interactable->kind = world::InteractableComponent::Kind::door;
    door.interactable->prompt = "Open secured door";
    door.interactable->locked = true;
    door.interactable->travel = 0.1;
    door.interactable->lift = 2.42;
    require(scene.world.create(door).has_value(), "create locked door");
    physics::BodySettings door_body;
    static_cast<world::PhysicsComponent&>(door_body) = *door.physics;
    door_body.pose = door.transform;
    require((*bodies)->add(door.id,door_body).has_value(), "add kinematic door");
    auto lever = make_entity("15150000-0000-4000-8000-000000000013", "door switch",
        {3,0,-1}, world::PhysicsComponent::Motion::fixed, world::PhysicsComponent::Shape::box, {0.2,0.2,0.2});
    lever.interactable = world::InteractableComponent{};
    lever.interactable->kind = world::InteractableComponent::Kind::switch_control;
    lever.interactable->prompt = "Unlock door";
    lever.interactable->target = door.id;
    require(scene.world.create(lever).has_value(), "create door switch");
    physics::BodySettings lever_body;
    static_cast<world::PhysicsComponent&>(lever_body) = *lever.physics;
    lever_body.pose = lever.transform;
    require((*bodies)->add(lever.id,lever_body).has_value(), "add switch collider");
    auto overhead = make_entity("15150000-0000-4000-8000-000000000015", "door obstruction",
        {3,1.6,-3}, world::PhysicsComponent::Motion::fixed, world::PhysicsComponent::Shape::box, {0.5,0.2,0.2});
    require(scene.world.create(overhead).has_value(), "create door obstruction");
    physics::BodySettings overhead_body;
    static_cast<world::PhysicsComponent&>(overhead_body) = *overhead.physics;
    overhead_body.pose = overhead.transform;
    require((*bodies)->add(overhead.id,overhead_body).has_value(), "add door obstruction collider");
    std::vector<interaction::Event> events;
    interaction::System system(scene, **bodies, [&](const auto& event) { events.push_back(event); });
    const world::CameraPose view{{0,0,0},{0,0,-1},{0,1,0}};
    auto hidden = system.interact(view, 3);
    require(hidden && !hidden->target && events.empty(), "wall blocks interaction and emits no activation");
    require(scene.world.erase(wall.id).has_value() && (*bodies)->erase(wall.id).has_value(), "remove occluder");
    auto focused = system.focus(view,3);
    require(focused && focused->target == target.id && focused->prompt == "Toggle test light" && events.empty(),
        "focus resolves prompt without firing activation events");
    auto visible = system.interact(view, 3);
    require(visible && visible->target == target.id && visible->prompt == "Toggle test light" && visible->changed,
        "visible target activates and exposes contextual prompt");
    require(events.size() == 2 && events[0].type == interaction::EventType::hover &&
        events[1].type == interaction::EventType::activated, "ordered hover and activation events");
    auto distant = system.interact(view,0.5);
    require(distant && distant->outcome == interaction::Outcome::rejected && distant->feedback == "Nothing in reach",
        "out-of-range target is a nonfatal rejection");
    require(!system.interact(view,-1), "invalid range rejected");
    require(!system.interact({view.eye,{0,0,0},view.up},2), "invalid direction rejected");
    auto empty_drop = system.drop();
    require(empty_drop && !empty_drop->accepted && empty_drop->feedback == "Hands are empty", "empty-hand drop is nonfatal");
    require(!scene.world.set_interactable("15150000-0000-4000-8000-000000000099",{}), "invalid entity rejected");
    auto orphan = make_entity("15150000-0000-4000-8000-000000000016", "orphan switch",
        {0,0,-1}, world::PhysicsComponent::Motion::fixed, world::PhysicsComponent::Shape::box, {0.2,0.2,0.2});
    orphan.interactable = world::InteractableComponent{};
    orphan.interactable->kind = world::InteractableComponent::Kind::switch_control;
    orphan.interactable->target = "15150000-0000-4000-8000-000000000099";
    require(scene.world.create(orphan).has_value(), "create switch with removed target");
    physics::BodySettings orphan_body;
    static_cast<world::PhysicsComponent&>(orphan_body) = *orphan.physics;
    orphan_body.pose = orphan.transform;
    require((*bodies)->add(orphan.id,orphan_body).has_value(), "add orphan switch collider");
    auto orphan_result = system.interact(view,3);
    require(orphan_result && orphan_result->outcome == interaction::Outcome::rejected &&
        orphan_result->feedback == "Switch target unavailable", "invalid switch target is reported without fatal error");
    require(scene.world.erase(orphan.id).has_value() && (*bodies)->erase(orphan.id).has_value(), "remove invalid target test entity");
    require(scene.world.erase(target.id).has_value(), "entity cleanup");
    require((*bodies)->erase(target.id).has_value(), "entity collider cleanup");
    auto removed = system.interact(view,3);
    require(removed && !removed->target, "deleted interactable safely disappears");
    require(events.size() == 3, "expected orphan-switch rejection adds only one hover event");
    auto locked = system.interact({{3,0,-2},{0,0,-1},{0,1,0}},3);
    require(locked && locked->locked && !locked->changed && locked->outcome == interaction::Outcome::rejected &&
        locked->feedback == "Locked", "locked door is a nonfatal rejected action");
    auto unlock = system.interact({{3,0,0},{0,0,-1},{0,1,0}},2);
    require(unlock && unlock->target == lever.id && unlock->changed, "switch target activates");
    require(scene.world.find(door.id)->interactable && !scene.world.find(door.id)->interactable->locked,
        "switch changes stable target lock state");
    require(scene.world.erase(lever.id).has_value() && (*bodies)->erase(lever.id).has_value(), "remove switch collider");
    auto opened = system.interact({{3,0,-2},{0,0,-1},{0,1,0}},3);
    require(opened && opened->target == door.id && opened->changed, "unlocked door opens");
    for (unsigned i = 0; i < 12; ++i) require(system.update(1.0/60, i+1).has_value(), "door animation tick");
    require(scene.world.find(door.id)->transform.position[1] > 0.3 &&
        scene.world.find(door.id)->transform.position[1] < 0.8, "collision blocks the kinematic door");
    require(std::any_of(events.begin(), events.end(), [](const auto& event) { return event.type == interaction::EventType::blocked; }),
        "blocked door emits a repeatable event");
    require(scene.world.erase(overhead.id).has_value() && (*bodies)->erase(overhead.id).has_value(),
        "remove gate obstruction");
    for (unsigned i = 0; i < 12; ++i) require(system.update(1.0/60, i+13).has_value(), "resumed gate tick");
    require(std::abs(scene.world.find(door.id)->transform.position[1] - door.interactable->lift) < 0.001,
        "an unobstructed door reaches its configured lift");
    auto crate = make_entity("15150000-0000-4000-8000-000000000014", "carry crate",
        {0,0,-2}, world::PhysicsComponent::Motion::dynamic, world::PhysicsComponent::Shape::box, {0.2,0.2,0.2});
    crate.interactable = world::InteractableComponent{};
    crate.interactable->prompt = "Pick up crate";
    require(scene.world.create(crate).has_value(), "create carryable object");
    physics::BodySettings crate_body;
    static_cast<world::PhysicsComponent&>(crate_body) = *crate.physics;
    crate_body.pose = crate.transform;
    require((*bodies)->add(crate.id,crate_body).has_value(), "add carryable body");
    auto pickup = system.interact(view,3);
    require(pickup && pickup->changed && pickup->outcome == interaction::Outcome::accepted && system.held() == crate.id,
        "E picks up dynamic rigid body");
    const auto repeated = system.interact(view,3);
    require(repeated && repeated->outcome == interaction::Outcome::rejected &&
        repeated->feedback == "Hands occupied — press G to drop" && system.held() == crate.id,
        "repeated E reports occupied hands without losing the held entity");
    auto carry_tick = system.update(1.0/60,25,view);
    if (!carry_tick) std::cerr << carry_tick.error() << '\n';
    require(carry_tick.has_value(), "carry tick");
    auto carried = (*bodies)->pose(crate.id);
    require(carried && carried->position[2] > -1.3, "carried body follows camera");
    const auto dropped = system.drop();
    require(dropped && dropped->accepted && !system.held(), "drop carried object");
    const world::CameraPose repick_view{{0,-0.1,0},{0,0,-1},{0,1,0}};
    const auto repick = system.interact(repick_view,3);
    require(repick && repick->outcome == interaction::Outcome::accepted && system.held() == crate.id,
        "pickup works again after dropping");
    require(system.drop()->accepted && !system.held(), "second drop cleans held state");

    world::Scene trigger_scene;
    auto trigger = make_entity("15150000-0000-4000-8000-000000000020", "entry sensor",
        {0,0.5,0}, world::PhysicsComponent::Motion::fixed, world::PhysicsComponent::Shape::box, {0.5,0.5,0.5}, true);
    trigger.trigger = world::TriggerComponent{{"entered", "stayed", "exited"}};
    require(trigger_scene.world.create(trigger).has_value(), "create trigger volume");
    auto floor = make_entity("15150000-0000-4000-8000-000000000021", "trigger floor",
        {0,-0.1,0}, world::PhysicsComponent::Motion::fixed, world::PhysicsComponent::Shape::box, {4,0.1,4});
    require(trigger_scene.world.create(floor).has_value(), "create trigger floor");
    auto trigger_physics = physics::PhysicsWorld::create();
    require(trigger_physics.has_value(), "create trigger physics world");
    for (const auto* entity : {&trigger,&floor}) {
        physics::BodySettings body;
        static_cast<world::PhysicsComponent&>(body) = *entity->physics;
        body.pose = entity->transform;
        require((*trigger_physics)->add(entity->id,body).has_value(), "add trigger test body");
    }
    const world::CameraPose spawn{{0,1.65,0},{0,0,-1},{0,1,0}};
    require((*trigger_physics)->create_character(spawn).has_value(), "create trigger test character");
    std::vector<interaction::Event> trigger_events;
    interaction::System trigger_system(trigger_scene, **trigger_physics,
        [&](const auto& event) { trigger_events.push_back(event); });
    for (unsigned i = 0; i < 2; ++i) {
        require((*trigger_physics)->advance(1.0/60).has_value(), "advance trigger character");
        require(trigger_system.update(1.0/60,i+1).has_value(), "update trigger events");
    }
    require(trigger_events.size() >= 2 && trigger_events[0].type == interaction::EventType::trigger_enter &&
        trigger_events[1].type == interaction::EventType::trigger_stay && trigger_events[0].name == "entered" &&
        trigger_events[1].name == "stayed",
        "trigger enter and stay sequence");
    require((*trigger_physics)->character_input({0,1,0,0,false,false,false}).has_value(), "move out of trigger");
    for (unsigned i = 0; i < 90; ++i) {
        require((*trigger_physics)->advance(1.0/60).has_value(), "advance character through trigger exit");
        require(trigger_system.update(1.0/60,i+3).has_value(), "update trigger exit");
    }
    require(trigger_events.back().type == interaction::EventType::trigger_exit && trigger_events.back().name == "exited",
        "trigger exit event");
}
