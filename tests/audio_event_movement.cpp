// SPDX-License-Identifier: MPL-2.0
#include <nk/audio/audio.hpp>
#ifdef NK_PHYSICS
#include <nk/physics/physics.hpp>
#endif
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <optional>
#include <string>
#include <vector>

namespace {
using namespace nk;
constexpr double dt = 1.0 / 60.0;
void require(bool ok, const char* message) {
    if (!ok) { std::cerr << message << '\n'; std::exit(1); }
}
void u16(std::ostream& out, std::uint16_t v) { out.put(static_cast<char>(v)); out.put(static_cast<char>(v >> 8)); }
void u32(std::ostream& out, std::uint32_t v) {
    for (unsigned i=0;i<4;++i) out.put(static_cast<char>(v >> (8*i)));
}
void write_wav(const std::string& path, const std::vector<float>& pcm) {
    require(pcm.size() % 2 == 0 && pcm.size() < UINT32_MAX-44, "valid captured mixer PCM");
    std::ofstream out(path, std::ios::binary);
    require(out.good(), "open mixer WAV output");
    const auto bytes = static_cast<std::uint32_t>(pcm.size() * sizeof(float));
    out.write("RIFF",4); u32(out, bytes+36); out.write("WAVEfmt ",8); u32(out,16);
    u16(out,3); u16(out,2); u32(out,48000); u32(out,384000); u16(out,8); u16(out,32);
    out.write("data",4); u32(out,bytes);
    for (float sample : pcm) {
        const auto bits = std::bit_cast<std::uint32_t>(sample);
        u32(out,bits);
    }
    require(out.good(), "write captured mixer WAV");
}
#ifdef NK_PHYSICS
world::Scene* scene_for_material{};
std::optional<world::Vec3> previous_feet;
world::Scene physics_scene(bool wall, bool stairs, double spawn_height = 1.65, double floor_size = 20) {
    world::Scene scene;
    auto add = [&](std::string id, world::Vec3 p, world::Vec3 dimensions, std::string surface) {
        world::Entity entity; entity.id = std::move(id); entity.name = surface;
        entity.transform.position = p; entity.physics = world::PhysicsComponent{};
        entity.physics->dimensions = dimensions; entity.acoustic_material = world::AcousticMaterial{};
        entity.acoustic_material->surface = std::move(surface);
        require(scene.world.create(entity).has_value(), "create test collision material");
    };
    add("25000000-0000-4000-8000-000000000001", {0,-0.5,0}, {floor_size,0.5,floor_size}, "concrete");
    if (wall) add("25000000-0000-4000-8000-000000000002", {0,1.3,-1.5}, {3,1.3,0.1}, "metal");
    if (stairs) {
        add("25000000-0000-4000-8000-000000000003", {0,0.09,-1.5}, {2,0.09,0.4}, "metal");
        add("25000000-0000-4000-8000-000000000004", {0,0.18,-2.3}, {2,0.18,0.4}, "metal");
        add("25000000-0000-4000-8000-000000000005", {0,0.27,-3.1}, {2,0.27,0.4}, "metal");
    }
    (void)spawn_height;
    return scene;
}
std::unique_ptr<physics::PhysicsWorld> create_physics(world::Scene& scene, double eye_y=1.65) {
    auto made = physics::PhysicsWorld::from_scene(scene);
    require(made.has_value(), "create Jolt scene");
    require((*made)->create_character({{0,eye_y,0},{0,0,-1},{0,1,0}}).has_value(), "spawn Jolt character");
    return std::move(*made);
}
}

int main(int argc, char** argv) {
    using namespace nk;
    if (argc != 3) return 2;
    auto scene = world::load_scene(argv[1]);
    if (!scene || !scene->audio) return 3;
    auto mixer = audio::Mixer::create(*scene->audio);
    if (!mixer || !audio::load_scene(**mixer, *scene)) return 4;
    audio::EventSystem events(**mixer, *scene);
    std::vector<float> captured;
    std::array<float,512> block{};
    std::uint64_t tick{};
    const auto initial_sources = (*mixer)->source_count();
    auto drive = [&](physics::PhysicsWorld& simulation, physics::CharacterInput input, audio::Movement gait,
        std::string_view fallback_surface="concrete") {
        require(simulation.character_input(input).has_value(), "set Jolt character input");
        require(simulation.advance(dt).has_value(), "advance Jolt character");
        const auto state = simulation.character_state();
        require(state.has_value(), "read Jolt grounded state");
        world::Vec3 velocity{};
        if (previous_feet && dt > 0) for (unsigned axis=0;axis<3;++axis)
            velocity[axis] = (state->feet[axis] - (*previous_feet)[axis]) / dt;
        previous_feet = state->feet;
        std::string surface(fallback_surface);
        const auto hit = simulation.raycast({state->feet[0],state->feet[1]+0.1,state->feet[2]}, {0,-0.7,0},255,false);
        if (hit && *hit) if (const auto entity = scene_for_material->world.find((**hit).id);
                entity && entity->acoustic_material) surface=entity->acoustic_material->surface;
        const auto impact = simulation.consume_character_landing_speed();
        require(impact.has_value(), "consume Jolt landing impulse");
        const auto before = events.records().size();
        require(events.update_player(dt,++tick,state->feet,velocity,state->grounded && !state->jumping,gait,surface,*impact).has_value(),
            "route grounded audio events");
        for (std::size_t i=before;i<events.records().size();++i) {
            const auto& record=events.records()[i];
            if (record.event.starts_with("footstep."))
                require(state->grounded && !state->jumping && std::hypot(velocity[0],velocity[2]) >= 0.15,
                    "footstep requires grounded physical movement");
            if (record.event.starts_with("land."))
                require(*impact > 0.5, "landing event uses a Jolt impact transition");
            if (record.event.starts_with("land."))
                require(record.asset.starts_with("impact-"), "landing cue must use a distinct impact sample, not the footstep sample");
        }
        require((*mixer)->render(block).has_value(), "render engine mixer block");
        captured.insert(captured.end(),block.begin(),block.end());
        return *state;
    };
    // The test uses the same scene object for audio event definitions and physical surface lookup.
    auto concrete_scene = physics_scene(false,false);
    scene_for_material = &concrete_scene;
    auto grounded = create_physics(concrete_scene);
    previous_feet.reset();
    for (int i=0;i<30;++i) drive(*grounded,{},audio::Movement::idle);
    const auto idle_count=events.records().size();
    require(idle_count==0,"idle grounded character emits no steps");
    for (int i=0;i<120;++i) drive(*grounded,{.forward=1},audio::Movement::walk);
    const auto walk_count=events.records().size();
    require(walk_count>0 && events.records().front().event.ends_with(".walk"),"walking emits gait-specific steps");
    for (int i=0;i<75;++i) drive(*grounded,{.forward=1,.sprint=true},audio::Movement::sprint);
    const auto sprint_end=events.records().size();
    require(sprint_end>walk_count && events.records()[walk_count].event.ends_with(".sprint"),"sprinting emits gait-specific steps");
    for (int i=0;i<75;++i) drive(*grounded,{.forward=1,.crouch=true},audio::Movement::crouch);
    const auto crouch_end=events.records().size();
    require(crouch_end>sprint_end && events.records()[sprint_end].event.ends_with(".crouch"),"ducking emits gait-specific steps");
    const auto land_before=std::count_if(events.records().begin(),events.records().end(),[](const auto& r){return r.event.starts_with("land.");});
    bool airborne_seen=false;
    for (int i=0;i<90;++i) {
        const auto state=drive(*grounded,{.forward=1,.jump=i==0},audio::Movement::walk);
        if (!state.grounded) airborne_seen=true;
    }
    const auto land_after=std::count_if(events.records().begin(),events.records().end(),[](const auto& r){return r.event.starts_with("land.");});
    require(airborne_seen && land_after==land_before+1,"jump has no airborne steps and exactly one landing event");
    const auto jump_landing=events.records().back();
    require(jump_landing.event=="land.concrete" && jump_landing.intensity>0,"landing uses contact surface and measured fall speed");

    auto repeated_scene = physics_scene(false,false,1.65,100);
    auto repeated = create_physics(repeated_scene);
    scene_for_material = &repeated_scene;
    previous_feet.reset();
    auto repeated_jumps = [&](bool sprint) {
        const auto first = events.records().size();
        const auto initial_lands = std::count_if(events.records().begin(),events.records().end(),
            [](const auto& event) { return event.event.starts_with("land."); });
        unsigned landings{};
        bool jump_next = true;
        for (unsigned frame=0; frame<900 && landings<3; ++frame) {
            (void)drive(*repeated,{.forward=1,.jump=jump_next,.sprint=sprint},
                sprint ? audio::Movement::sprint : audio::Movement::walk);
            jump_next = false;
            const auto recorded_lands = std::count_if(events.records().begin(),events.records().end(),
                [](const auto& event) { return event.event.starts_with("land."); });
            if (recorded_lands > initial_lands + static_cast<std::ptrdiff_t>(landings)) {
                ++landings;
                jump_next = landings < 3;
            }
        }
        require(landings == 3, sprint ? "three consecutive sprint jumps complete" : "three consecutive walking jumps complete");
        const auto& records = events.records();
        const auto recorded = std::count_if(records.begin()+static_cast<std::ptrdiff_t>(first),records.end(),
            [](const auto& event) { return event.event.starts_with("land."); });
        require(recorded == 3, sprint ? "sprint jumps emit exactly three landing events" : "walking jumps emit exactly three landing events");
        for (auto event=records.begin()+static_cast<std::ptrdiff_t>(first); event!=records.end(); ++event)
            if (event->event.starts_with("land."))
                require(event->asset.starts_with("impact-"), "repeated jump landing is not rendered with a footstep recording");
    };
    repeated_jumps(false);
    repeated_jumps(true);

    auto high_rate_scene = physics_scene(false,false,1.65,100);
    auto high_rate = create_physics(high_rate_scene);
    scene_for_material = &high_rate_scene;
    previous_feet.reset();
    const auto high_rate_first = events.records().size();
    for (unsigned render=0; render<240; ++render) {
        require(high_rate->character_input({.forward=1}).has_value(), "set 120 Hz render input");
        const auto frame = high_rate->advance(1.0/120.0);
        require(frame.has_value(), "advance 120 Hz rendered Jolt frame");
        if (frame->ticks == 0) continue;
        const double elapsed = static_cast<double>(frame->ticks)/60.0;
        const auto state = high_rate->character_state();
        require(state.has_value(), "read 120 Hz character state");
        world::Vec3 velocity=state->velocity;
        if (previous_feet) for (unsigned axis=0;axis<3;++axis)
            velocity[axis]=(state->feet[axis]-(*previous_feet)[axis])/elapsed;
        previous_feet=state->feet;
        const auto impact=high_rate->consume_character_landing_speed();
        require(impact.has_value(), "consume 120 Hz landing transition");
        const auto before=events.records().size();
        require(events.update_player(elapsed,++tick,state->feet,velocity,state->grounded && !state->jumping,
            audio::Movement::walk,"concrete",*impact).has_value(), "route audio on actual 60 Hz Jolt ticks");
        for (std::size_t i=before;i<events.records().size();++i)
            if (events.records()[i].event.starts_with("footstep."))
                require(state->grounded && !state->jumping, "120 Hz rendering never routes airborne footsteps");
    }
    require(std::any_of(events.records().begin()+static_cast<std::ptrdiff_t>(high_rate_first),events.records().end(),
        [](const auto& event) { return event.event=="footstep.concrete.walk"; }),
        "120 Hz render updates preserve grounded step accumulation across zero-tick frames");

    // Free fall with input held is silent until Jolt reports grounded contact.
    auto falling_scene=physics_scene(false,false);
    auto falling=create_physics(falling_scene,12.0);
    scene_for_material=&falling_scene; previous_feet.reset();
    const auto fall_before=events.records().size();
    for (int i=0;i<50;++i) drive(*falling,{.forward=1},audio::Movement::walk);
    require(std::none_of(events.records().begin()+static_cast<std::ptrdiff_t>(fall_before),events.records().end(),
        [](const auto& r){return r.event.starts_with("footstep.") || r.event.starts_with("land.");}),
        "free fall emits neither footsteps nor a landing before contact");

    auto wall_scene=physics_scene(true,false);
    auto blocked=create_physics(wall_scene);
    scene_for_material=&wall_scene; previous_feet.reset();
    for (int i=0;i<20;++i) drive(*blocked,{},audio::Movement::idle);
    for (int i=0;i<150;++i) drive(*blocked,{.forward=1},audio::Movement::walk);
    const auto final_state=blocked->character_state();
    require(final_state && final_state->grounded && final_state->feet[2]>-1.3,"Jolt wall contact blocks movement");
    for (int i=0;i<30;++i) drive(*blocked,{.forward=1},audio::Movement::walk);
    const auto wall_final_start=events.records().size();
    for (int i=0;i<30;++i) drive(*blocked,{.forward=1},audio::Movement::walk);
    require(std::none_of(events.records().begin()+static_cast<std::ptrdiff_t>(wall_final_start),events.records().end(),
        [](const auto& r){return r.event.starts_with("footstep.");}),"stationary wall contact does not accumulate or flush steps");

    auto stair_scene=physics_scene(false,true);
    auto stairs=create_physics(stair_scene);
    scene_for_material=&stair_scene; previous_feet.reset();
    bool stair_grounded=true;
    for (int i=0;i<100;++i) stair_grounded &= drive(*stairs,{.forward=1},audio::Movement::walk).grounded;
    const auto stair_state=stairs->character_state();
    require(stair_state && stair_state->feet[2]<-2.5 && stair_grounded,"stair traversal stays supported and step-capable");
    require(std::any_of(events.records().begin(),events.records().end(),[](const auto& r){return r.event=="footstep.metal.walk";}),
        "stair surface is resolved from the actual Jolt ray hit");

    auto drop_scene=physics_scene(false,false);
    auto drop=create_physics(drop_scene,7.65);
    scene_for_material=&drop_scene; previous_feet.reset();
    const auto drop_before=events.records().size();
    bool landed=false;
    for (int i=0;i<100;++i) {
        const auto state=drive(*drop,{},audio::Movement::idle);
        if (state.grounded) { landed=true; break; }
    }
    require(landed,"falling character lands on the Jolt floor");
    const auto drop_lands=std::vector<audio::EventRecord>(events.records().begin()+static_cast<std::ptrdiff_t>(drop_before),events.records().end());
    require(drop_lands.size()==1 && drop_lands[0].event=="land.concrete" &&
        drop_lands[0].intensity>=jump_landing.intensity,"harder fall produces one louder material landing");

    for (int i=0;i<400;++i) {
        require((*mixer)->render(block).has_value(),"finish real one-shot mixer voices");
        captured.insert(captured.end(),block.begin(),block.end());
    }
    require((*mixer)->source_count()==initial_sources,"event voices release deterministically");
    write_wav(argv[2],captured);
    std::ofstream trace(std::string(argv[2])+".events.csv");
    require(trace.good(),"open physical audio event trace");
    trace << "tick,event,surface,asset,intensity\n";
    for (const auto& event : events.records())
        trace << event.tick << ',' << event.event << ',' << event.surface << ',' << event.asset << ',' << event.intensity << '\n';
    require(trace.good(),"write physical audio event trace");
    std::cout << "events=" << events.records().size() << " walk=" << walk_count << " sprint="
        << sprint_end-walk_count << " crouch=" << crouch_end-sprint_end << " grounded_jump_lands=1"
        << " fall_landing_intensity=" << drop_lands[0].intensity << " pcm_frames=" << captured.size()/2 << '\n';
    return 0;
}
#else
int main(int argc, char** argv) {
    using namespace nk;
    if (argc != 3) return 2;
    auto scene=world::load_scene(argv[1]);
    if (!scene || !scene->audio) return 3;
    auto mixer=audio::Mixer::create(*scene->audio);
    if (!mixer || !audio::load_scene(**mixer,*scene)) return 4;
    audio::EventSystem events(**mixer,*scene);
    std::vector<float> captured;
    std::array<float,512> block{};
    world::Vec3 position{};
    for (std::uint64_t t=1;t<=120;++t) {
        position[0]+=2.5*dt;
        if (!events.update_player(dt,t,position,{2.5,0,0},true,audio::Movement::walk,"concrete")) return 5;
        if (!(*mixer)->render(block)) return 6;
        captured.insert(captured.end(),block.begin(),block.end());
    }
    const auto walk=events.records().size();
    for (std::uint64_t t=121;t<=240;++t) {
        position[0]+=3.0*dt;
        if (!events.update_player(dt,t,position,{3,0,0},true,audio::Movement::sprint,"metal")) return 7;
        if (!(*mixer)->render(block)) return 8;
        captured.insert(captured.end(),block.begin(),block.end());
    }
    if (walk==0 || events.records().size()==walk) return 9;
    for (std::uint64_t t=241;t<=300;++t) {
        if (!events.update_player(dt,t,position,{0,-3,0},false,audio::Movement::walk,"metal")) return 10;
        if (!(*mixer)->render(block)) return 11;
        captured.insert(captured.end(),block.begin(),block.end());
    }
    const auto before=events.records().size();
    if (!events.update_player(dt,301,position,{},true,audio::Movement::idle,"metal",5.0)) return 12;
    if (events.records().size()!=before+1 || events.records().back().event!="land.metal") return 13;
    if (!(*mixer)->render(block)) return 14;
    captured.insert(captured.end(),block.begin(),block.end());
    for (unsigned i=0;i<400;++i) {
        if (!(*mixer)->render(block)) return 15;
        captured.insert(captured.end(),block.begin(),block.end());
    }
    write_wav(argv[2],captured);
    std::cout << "non-physics audio event smoke events=" << events.records().size() << '\n';
    return 0;
}
#endif
