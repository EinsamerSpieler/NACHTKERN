// SPDX-License-Identifier: MPL-2.0
#include <type_traits>
#include <Jolt/Jolt.h>
#include <Jolt/RegisterTypes.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Core/JobSystemSingleThreaded.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/Physics/Character/CharacterVirtual.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/CollideShape.h>
#include <Jolt/Physics/Collision/ContactListener.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Body/BodyFilter.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <nk/core/fixed_step.hpp>
#include <nk/physics/physics.hpp>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <map>
#include <mutex>
#include <tuple>
#include <utility>
#include <Jolt/Physics/Body/BodyLock.h>

namespace nk::physics {
namespace {
using Motion = BodySettings::Motion;
using Shape = BodySettings::Shape;
constexpr float tick = static_cast<float>(core::FixedStep::step_seconds);

struct Runtime {
    Runtime() {
        JPH::RegisterDefaultAllocator();
        factory = std::make_unique<JPH::Factory>();
        JPH::Factory::sInstance = factory.get();
        JPH::RegisterTypes();
    }
    ~Runtime() {
        JPH::UnregisterTypes();
        JPH::Factory::sInstance = nullptr;
    }
    std::unique_ptr<JPH::Factory> factory;
};
std::shared_ptr<Runtime> acquire_runtime() {
    // Keep global Jolt registration stable for concurrent world lifetimes.
    static const auto runtime = std::make_shared<Runtime>();
    return runtime;
}

bool finite(Vec3 v, double limit = 100000) {
    return std::ranges::all_of(v, [=](double x) { return std::isfinite(x) && std::abs(x) <= limit; });
}
JPH::Vec3 vector(Vec3 v) {
    return {static_cast<float>(v[0]), static_cast<float>(v[1]), static_cast<float>(v[2])};
}
JPH::Quat rotation(world::Quaternion q) {
    return JPH::Quat(static_cast<float>(q[0]), static_cast<float>(q[1]),
        static_cast<float>(q[2]), static_cast<float>(q[3])).Normalized();
}
JPH::ObjectLayer encode(const BodySettings& s) {
    return static_cast<JPH::ObjectLayer>((s.motion == Motion::fixed ? 0u : 2048u)
        | (static_cast<unsigned>(s.mask) << 3) | s.layer);
}
struct BroadPhase final : JPH::BroadPhaseLayerInterface {
    JPH::uint GetNumBroadPhaseLayers() const override { return 2; }
    JPH::BroadPhaseLayer GetBroadPhaseLayer(JPH::ObjectLayer layer) const override {
        return JPH::BroadPhaseLayer(static_cast<JPH::uint8>(layer >> 11));
    }
#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
    const char* GetBroadPhaseLayerName(JPH::BroadPhaseLayer layer) const override {
        return layer.GetValue() ? "Moving" : "Fixed";
    }
#endif
};
struct BroadFilter final : JPH::ObjectVsBroadPhaseLayerFilter {
    bool ShouldCollide(JPH::ObjectLayer a, JPH::BroadPhaseLayer b) const override {
        return (a >> 11) || b.GetValue();
    }
};
struct PairFilter final : JPH::ObjectLayerPairFilter {
    bool ShouldCollide(JPH::ObjectLayer a, JPH::ObjectLayer b) const override {
        return ((a | b) >> 11) && ((a >> 3) & (1u << (b & 7u))) &&
            ((b >> 3) & (1u << (a & 7u)));
    }
};
struct RayFilter final : JPH::ObjectLayerFilter {
    explicit RayFilter(unsigned value) : mask(value) {}
    bool ShouldCollide(JPH::ObjectLayer layer) const override { return mask & (1u << (layer & 7u)); }
    unsigned mask;
};
struct SolidRayFilter final : JPH::BodyFilter {
    explicit SolidRayFilter(bool include) : include_sensors(include) {}
    bool ShouldCollideLocked(const JPH::Body& body) const override {
        return include_sensors || !body.IsSensor();
    }
    bool include_sensors;
};
struct MovingBodyFilter final : JPH::BodyFilter {
    explicit MovingBodyFilter(JPH::BodyID id) : moving(id) {}
    bool ShouldCollide(const JPH::BodyID& id) const override { return id != moving; }
    bool ShouldCollideLocked(const JPH::Body& body) const override { return !body.IsSensor(); }
    JPH::BodyID moving;
};
struct CharacterFilter final : JPH::ObjectLayerFilter {
    bool ShouldCollide(JPH::ObjectLayer layer) const override {
        return (layer & (1u << 3)) != 0; // Virtual player occupies object layer zero.
    }
};
bool unit_interval(double value) { return value >= 0 && value <= 1; }
bool good_pose(const TransformComponent& pose) {
    return world::valid_transform(pose) && finite(pose.position) && pose.scale == Vec3{1, 1, 1};
}

struct ContactCapture final : JPH::ContactListener {
    struct Raw { std::uint32_t a{}, b{}; Vec3 position{}; float impulse{}, intensity{}; };
    std::array<Raw, 512> events{};
    std::size_t count{};
    bool overflow{};
    std::atomic_bool enabled{};
    std::mutex mutex;

    void OnContactAdded(const JPH::Body& a, const JPH::Body& b, const JPH::ContactManifold& manifold,
        JPH::ContactSettings& settings) override {
        if (!enabled.load(std::memory_order_relaxed) || settings.mIsSensor) return;
        if (manifold.mRelativeContactPointsOn1.empty()) return;
        const auto relative = a.GetLinearVelocity() - b.GetLinearVelocity();
        const float speed = relative.Dot(manifold.mWorldSpaceNormal);
        // Admit approaching predictive contacts that can reach the surface this tick.
        if (speed < 0.25f || manifold.mPenetrationDepth + speed / 60.0f < 0) return;
        const auto* motion_a = a.GetMotionPropertiesUnchecked();
        const auto* motion_b = b.GetMotionPropertiesUnchecked();
        const float inverse_mass = (motion_a ? motion_a->GetInverseMass() : 0.0f) +
            (motion_b ? motion_b->GetInverseMass() : 0.0f);
        if (inverse_mass <= 0) return;
        const float impulse = speed / inverse_mass;
        const auto point = manifold.GetWorldSpaceContactPointOn1(0);
        Raw raw{a.GetID().GetIndexAndSequenceNumber(), b.GetID().GetIndexAndSequenceNumber(),
            {point.GetX(), point.GetY(), point.GetZ()}, impulse, std::clamp(std::sqrt(impulse), 0.0f, 4.0f)};
        std::lock_guard lock(mutex);
        if (count < events.size()) events[count++] = raw;
        else overflow = true;
    }
};
}

struct PhysicsWorld::Impl {
    struct Body { JPH::BodyID handle; Motion motion; TransformComponent previous; };
    std::shared_ptr<Runtime> runtime = acquire_runtime();
    BroadPhase broad;
    BroadFilter broad_filter;
    PairFilter pair_filter;
    ContactCapture contacts;
    JPH::TempAllocatorMalloc scratch;
    JPH::JobSystemSingleThreaded jobs{JPH::cMaxPhysicsJobs};
    JPH::PhysicsSystem system;
    core::FixedStep clock;
    std::map<std::string, Body, std::less<>> bodies;
    bool failed{};
    struct Character {
        JPH::RefConst<JPH::Shape> standing, crouching;
        JPH::Ref<JPH::CharacterVirtual> body;
        CharacterSettings settings;
        CharacterInput input;
        JPH::Vec3 horizontal = JPH::Vec3::sZero();
        JPH::RVec3 previous;
        double yaw{}, pitch{}, bob_phase{};
        bool crouched{}, jump_pending{};
        bool grounded{};
        bool jumping{};
        double landing_speed{};
    };
    std::optional<Character> character;

    void step_character() {
        auto& c = *character;
        auto& body = *c.body;
        c.previous = body.GetPosition();
        const auto gravity = system.GetGravity();
        const auto& in = c.input;
        if (in.crouch != c.crouched && body.SetShape(in.crouch ? c.crouching.GetPtr() : c.standing.GetPtr(),
                0.015f, {}, CharacterFilter{}, {}, {}, scratch)) c.crouched = in.crouch;
        const double speed = c.crouched ? c.settings.crouch_speed :
            in.sprint ? c.settings.sprint_speed : c.settings.walk_speed;
        const double input_length = std::max(1.0, std::hypot(in.forward, in.right));
        auto wanted = vector({std::sin(c.yaw)*in.forward + std::cos(c.yaw)*in.right, 0,
            -std::cos(c.yaw)*in.forward + std::sin(c.yaw)*in.right}) * static_cast<float>(speed / input_length);
        const auto change = wanted - c.horizontal;
        const auto max_change = static_cast<float>(wanted.IsNearZero() ? c.settings.braking : c.settings.acceleration) * tick;
        c.horizontal += change.LengthSq() > max_change * max_change ? change.Normalized() * max_change : change;
        const auto current = body.GetLinearVelocity();
        body.UpdateGroundVelocity();
        const auto support = body.GetGroundVelocity();
        const double current_vertical = static_cast<double>(current.GetY() - support.GetY());
        const bool grounded_before = c.grounded &&
            body.GetGroundState() == JPH::CharacterBase::EGroundState::OnGround &&
            current_vertical < 0.1;
        auto velocity = grounded_before ? support : JPH::Vec3(0, current.GetY(), 0);
        const bool takeoff = grounded_before && c.jump_pending && !c.crouched;
        if (takeoff) {
            c.jumping = true;
            velocity += JPH::Vec3(0, static_cast<float>(c.settings.jump_speed), 0);
        }
        if (takeoff) c.jump_pending = false;
        body.SetLinearVelocity(velocity + gravity * tick + c.horizontal);
        body.ExtendedUpdate(tick, gravity, {}, {}, CharacterFilter{}, {}, {}, scratch);
        body.UpdateGroundVelocity();
        const auto after_velocity = body.GetLinearVelocity();
        const auto after_support = body.GetGroundVelocity();
        const bool grounded_after = body.GetGroundState() == JPH::CharacterBase::EGroundState::OnGround &&
            after_velocity.GetY() - after_support.GetY() < 0.1f;
        const double incoming_vertical = static_cast<double>(velocity.GetY() + gravity.GetY() * tick - support.GetY());
        if (!c.grounded && !takeoff && grounded_after && incoming_vertical < -0.25) {
            // `incoming_vertical` is only the one-tick gravity increment when Jolt
            // first resolves a contact. Preserve the pre-collision fall speed too.
            c.landing_speed = std::max(c.landing_speed, std::max(-incoming_vertical, -current_vertical));
            c.jumping = false;
        }
        c.grounded = grounded_after && !c.jumping;
        if (c.settings.head_bob && grounded_after) {
            const auto displacement = body.GetPosition() - c.previous;
            c.bob_phase += std::hypot(displacement.GetX(), displacement.GetZ()) * 12;
        }
    }


    TransformComponent read(JPH::BodyID id) const {
        JPH::RVec3 p;
        JPH::Quat q;
        system.GetBodyInterface().GetPositionAndRotation(id, p, q);
        return {{p.GetX(), p.GetY(), p.GetZ()}, {q.GetX(), q.GetY(), q.GetZ(), q.GetW()}};
    }
    auto& interface() { return system.GetBodyInterface(); }
};

PhysicsWorld::PhysicsWorld(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}
PhysicsWorld::~PhysicsWorld() {
    for (const auto& [id, body] : impl_->bodies) {
        impl_->interface().RemoveBody(body.handle);
        impl_->interface().DestroyBody(body.handle);
    }
}
Result<std::unique_ptr<PhysicsWorld>> PhysicsWorld::create(Vec3 gravity, unsigned capacity) try {
    if (!finite(gravity) || capacity < 1 || capacity > 65536) return std::unexpected("invalid physics world limits");
    auto impl = std::make_unique<Impl>();
    impl->system.Init(capacity, 0, capacity * 8, capacity * 4, impl->broad, impl->broad_filter, impl->pair_filter);
    impl->system.SetContactListener(&impl->contacts);
    impl->system.SetGravity(vector(gravity));
    return std::unique_ptr<PhysicsWorld>(new PhysicsWorld(std::move(impl)));
} catch (const std::exception& e) { return std::unexpected(e.what()); }

Result<std::unique_ptr<PhysicsWorld>> PhysicsWorld::from_scene(const world::Scene& scene) try {
    const auto ids = scene.world.ids();
    auto simulation = create(scene.gravity.value_or(Vec3{0, -9.81, 0}),
        std::max(64u, static_cast<unsigned>(ids.size())));
    if (!simulation) return simulation;
    for (const auto& id : ids) {
        const auto entity = scene.world.find(id);
        if (!entity->physics) continue;
        BodySettings settings;
        static_cast<world::PhysicsComponent&>(settings) = *entity->physics;
        settings.pose = entity->transform;
        auto result = (*simulation)->add(id, settings, settings.triangles);
        if (!result) return std::unexpected(id + ": " + result.error());
    }
    (*simulation)->impl_->system.OptimizeBroadPhase();
    return simulation;
} catch (const std::exception& e) { return std::unexpected(e.what()); }

std::vector<DebugBounds> PhysicsWorld::debug_bounds() const {
    std::vector<DebugBounds> result;
    result.reserve(impl_->bodies.size());
    for (const auto& [id, body] : impl_->bodies) {
        const JPH::BodyLockRead lock(impl_->system.GetBodyLockInterface(), body.handle);
        if (!lock.Succeeded()) continue;
        const auto& bounds = lock.GetBody().GetWorldSpaceBounds();
        result.push_back({{bounds.mMin.GetX(), bounds.mMin.GetY(), bounds.mMin.GetZ()},
            {bounds.mMax.GetX(), bounds.mMax.GetY(), bounds.mMax.GetZ()}});
    }
    return result;
}

Result<void> PhysicsWorld::create_character(const world::CameraPose& initial, const CharacterSettings& settings) try {
    const auto gravity = impl_->system.GetGravity();
    if (impl_->character || !finite(initial.eye) || !finite(initial.forward, 1.01) ||
        std::hypot(initial.forward[0], initial.forward[2]) < 0.0001 ||
        gravity.GetX() != 0 || gravity.GetZ() != 0 || gravity.GetY() >= 0)
        return std::unexpected("invalid character spawn or non-downward gravity");
    for (double x : {settings.walk_speed, settings.sprint_speed, settings.crouch_speed,
            settings.acceleration, settings.braking, settings.jump_speed})
        if (!(x > 0 && x <= 100)) return std::unexpected("invalid character movement settings");
    if (!(settings.max_slope_degrees > 0 && settings.max_slope_degrees < 90) ||
        !(settings.sensitivity > 0 && settings.sensitivity <= 1))
        return std::unexpected("invalid character look or slope settings");
    const auto make_shape = [](float half_height) -> JPH::RefConst<JPH::Shape> {
        constexpr float radius = 0.3f;
        JPH::RefConst<JPH::Shape> capsule = new JPH::CapsuleShape(half_height, radius);
        return new JPH::RotatedTranslatedShape(JPH::Vec3(0, half_height + radius, 0),
            JPH::Quat::sIdentity(), capsule.GetPtr());
    };
    Impl::Character character;
    character.standing = make_shape(0.6f);
    character.crouching = make_shape(0.25f);
    character.settings = settings;
    character.yaw = std::atan2(initial.forward[0], -initial.forward[2]);
    character.pitch = std::asin(std::clamp(initial.forward[1], -1.0, 1.0));
    auto feet = initial.eye;
    feet[1] -= 1.65;
    character.previous = vector(feet);
    JPH::CharacterVirtualSettings config;
    config.mShape = character.standing;
    config.mSupportingVolume = JPH::Plane(JPH::Vec3::sAxisY(), -0.3f);
    config.mMaxSlopeAngle = JPH::DegreesToRadians(static_cast<float>(settings.max_slope_degrees));
    config.mMaxStrength = 500;
    character.body = new JPH::CharacterVirtual(&config, character.previous, JPH::Quat::sIdentity(), 0, &impl_->system);
    character.body->RefreshContacts({}, CharacterFilter{}, {}, {}, impl_->scratch);
    impl_->character = std::move(character);
    return {};
} catch (const std::exception& e) { return std::unexpected(e.what()); }

Result<void> PhysicsWorld::character_input(const CharacterInput& input) {
    if (!impl_->character || !finite({input.forward, input.right, 0}, 1) ||
        !finite({input.mouse_x, input.mouse_y, 0}))
        return std::unexpected("invalid character input");
    auto& c = *impl_->character;
    c.input = input;
    c.jump_pending |= input.jump;
    c.yaw = std::remainder(c.yaw + input.mouse_x * c.settings.sensitivity, 6.283185307179586);
    c.pitch = std::clamp(c.pitch - input.mouse_y * c.settings.sensitivity, -1.55, 1.55);
    return {};
}
Result<CharacterState> PhysicsWorld::character_state() const {
    if (!impl_->character) return std::unexpected("character missing");
    const auto& c = *impl_->character;
    const auto p = c.body->GetPosition();
    const auto velocity = c.body->GetLinearVelocity();
    return CharacterState{{p.GetX(), p.GetY(), p.GetZ()}, c.grounded, c.crouched,
        {velocity.GetX(),velocity.GetY(),velocity.GetZ()},c.jumping};
}
Result<double> PhysicsWorld::consume_character_landing_speed() {
    if (!impl_->character) return std::unexpected("character missing");
    auto& speed = impl_->character->landing_speed;
    const double result = speed;
    speed = 0;
    return result;
}
Result<world::CameraPose> PhysicsWorld::character_camera(double alpha) const {
    if (!impl_->character || !unit_interval(alpha)) return std::unexpected("character missing or invalid interpolation");
    const auto& c = *impl_->character;
    const auto now = c.body->GetPosition();
    const auto p = c.previous + (now - c.previous) * static_cast<float>(alpha);
    const double bob = c.settings.head_bob && c.horizontal.LengthSq() > 0.01f
        && c.body->GetGroundState() == JPH::CharacterBase::EGroundState::OnGround
        ? 0.025 * std::sin(c.bob_phase) : 0;
    return world::CameraPose{{p.GetX(), p.GetY() + (c.crouched ? 0.95 : 1.65) + bob, p.GetZ()},
        {std::sin(c.yaw)*std::cos(c.pitch), std::sin(c.pitch), -std::cos(c.yaw)*std::cos(c.pitch)},
        {-std::sin(c.yaw)*std::sin(c.pitch), std::cos(c.pitch), std::cos(c.yaw)*std::sin(c.pitch)}};
}

Result<void> PhysicsWorld::add(std::string id, const BodySettings& s, std::span<const Vec3> triangles) try {
    if (!world::valid_uuid(id) || impl_->bodies.contains(id) || !good_pose(s.pose) ||
        !finite(s.dimensions, 1000) || std::ranges::any_of(s.dimensions, [](double d) { return d < 0.001; }) ||
        !(s.mass >= 0.001 && s.mass <= 100000) || !unit_interval(s.friction) ||
        !unit_interval(s.restitution) || !unit_interval(s.damping) || s.layer > 7 ||
        s.motion > Motion::kinematic || s.shape > Shape::mesh ||
        (s.shape == Shape::mesh && s.motion != Motion::fixed))
        return std::unexpected("invalid rigid body settings");
    JPH::Shape::ShapeResult shape;
    switch (s.shape) {
        case Shape::box: shape = JPH::BoxShapeSettings(vector(s.dimensions), 0).Create(); break;
        case Shape::sphere: shape = JPH::SphereShapeSettings(static_cast<float>(s.dimensions[0])).Create(); break;
        case Shape::capsule: shape = JPH::CapsuleShapeSettings(static_cast<float>(s.dimensions[1]),
            static_cast<float>(s.dimensions[0])).Create(); break;
        case Shape::mesh: {
            if (triangles.empty() || triangles.size() % 3 || triangles.size() > 300000)
                return std::unexpected("mesh requires a bounded triangle list");
            JPH::TriangleList list;
            list.reserve(triangles.size() / 3);
            for (std::size_t i = 0; i < triangles.size(); i += 3) {
                if (!finite(triangles[i]) || !finite(triangles[i+1]) || !finite(triangles[i+2]))
                    return std::unexpected("invalid mesh coordinate");
                list.emplace_back(vector(triangles[i]), vector(triangles[i+1]), vector(triangles[i+2]));
            }
            shape = JPH::MeshShapeSettings(list).Create();
            break;
        }
    }
    if (!shape.IsValid()) return std::unexpected(std::string(shape.GetError().c_str()));
    const auto motion = s.motion == Motion::fixed ? JPH::EMotionType::Static :
        s.motion == Motion::dynamic ? JPH::EMotionType::Dynamic : JPH::EMotionType::Kinematic;
    JPH::BodyCreationSettings settings(shape.Get().GetPtr(), vector(s.pose.position), rotation(s.pose.rotation),
        motion, encode(s));
    settings.mIsSensor = s.sensor;
    settings.mFriction = static_cast<float>(s.friction);
    settings.mRestitution = static_cast<float>(s.restitution);
    settings.mLinearDamping = settings.mAngularDamping = static_cast<float>(s.damping);
    settings.mAllowSleeping = s.allow_sleep;
    if (s.motion == Motion::dynamic) {
        settings.mMotionQuality = s.continuous ? JPH::EMotionQuality::LinearCast : JPH::EMotionQuality::Discrete;
        settings.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
        settings.mMassPropertiesOverride.mMass = static_cast<float>(s.mass);
    }
    auto entry = impl_->bodies.emplace(std::move(id), Impl::Body{{}, s.motion, s.pose}).first;
    const auto handle = impl_->interface().CreateAndAddBody(settings,
        s.motion == Motion::dynamic ? JPH::EActivation::Activate : JPH::EActivation::DontActivate);
    if (handle.IsInvalid()) {
        impl_->bodies.erase(entry);
        return std::unexpected("body capacity exhausted");
    }
    entry->second.handle = handle;

    return {};
} catch (const std::exception& e) { return std::unexpected(e.what()); }

Result<void> PhysicsWorld::erase(std::string_view id) {
    const auto it = impl_->bodies.find(id);
    if (it == impl_->bodies.end()) return std::unexpected("unknown body");
    impl_->interface().RemoveBody(it->second.handle);
    impl_->interface().DestroyBody(it->second.handle);
    impl_->bodies.erase(it);
    return {};
}
Result<Frame> PhysicsWorld::advance(double elapsed) {
    if (impl_->failed) return std::unexpected("physics world exceeded its simulation limits");
    const auto step = impl_->clock.advance(elapsed);
    if (!step) return std::unexpected("invalid elapsed time");
    for (unsigned i = 0; i < step->ticks; ++i) {
        for (auto& [id, body] : impl_->bodies)
            if (body.motion != Motion::fixed) body.previous = impl_->read(body.handle);
        if (impl_->character) impl_->step_character();
        if (impl_->system.Update(tick, 1, &impl_->scratch, &impl_->jobs) != JPH::EPhysicsUpdateError::None) {
            impl_->failed = true;
            return std::unexpected("Jolt contact or pair capacity exhausted");
        }
    }
    return Frame{step->ticks, step->interpolation, step->dropped_seconds};
}
void PhysicsWorld::set_collision_events_enabled(bool enabled) noexcept {
    impl_->contacts.enabled.store(enabled, std::memory_order_relaxed);
}
Result<std::vector<CollisionEvent>> PhysicsWorld::drain_collision_events() {
    std::array<ContactCapture::Raw, 512> raw{};
    std::size_t count{};
    bool overflow{};
    {
        std::lock_guard lock(impl_->contacts.mutex);
        count = impl_->contacts.count;
        std::copy_n(impl_->contacts.events.begin(), count, raw.begin());
        impl_->contacts.count = 0;
        overflow = std::exchange(impl_->contacts.overflow, false);
    }
    if (overflow) return std::unexpected("Jolt collision audio event buffer overflowed (512 contacts)");
    std::vector<CollisionEvent> result;
    result.reserve(count);
    for (std::size_t i=0; i<count; ++i) {
        const auto find_id = [&](std::uint32_t key) -> std::string {
            const auto body = std::ranges::find_if(impl_->bodies, [key](const auto& entry) {
                return entry.second.handle.GetIndexAndSequenceNumber() == key;
            });
            return body == impl_->bodies.end() ? std::string{} : body->first;
        };
        auto a = find_id(raw[i].a), b = find_id(raw[i].b);
        if (a.empty() || b.empty()) continue;
        result.push_back({std::move(a), std::move(b), raw[i].position, raw[i].impulse, raw[i].intensity});
    }
    std::ranges::sort(result, [](const auto& a, const auto& b) {
        return std::tie(a.body_a, a.body_b, a.position) < std::tie(b.body_a, b.body_b, b.position);
    });
    return result;
}
Result<TransformComponent> PhysicsWorld::pose(std::string_view id, double alpha) const {
    const auto it = impl_->bodies.find(id);
    if (it == impl_->bodies.end() || !unit_interval(alpha)) return std::unexpected("invalid body or interpolation");
    auto now = impl_->read(it->second.handle);
    const auto& before = it->second.previous;
    for (std::size_t i = 0; i < 3; ++i)
        now.position[i] = std::lerp(before.position[i], now.position[i], alpha);
    const auto q = rotation(before.rotation).SLERP(rotation(now.rotation), static_cast<float>(alpha));
    now.rotation = {q.GetX(), q.GetY(), q.GetZ(), q.GetW()};
    return now;
}
Result<void> PhysicsWorld::set_velocity(std::string_view id, Vec3 value) {
    const auto it = impl_->bodies.find(id);
    if (it == impl_->bodies.end() || it->second.motion == Motion::fixed || !finite(value))
        return std::unexpected("invalid velocity or fixed/unknown body");
    impl_->interface().SetLinearVelocity(it->second.handle, vector(value));
    return {};
}
Result<Vec3> PhysicsWorld::velocity(std::string_view id) const {
    const auto it = impl_->bodies.find(id);
    if (it == impl_->bodies.end()) return std::unexpected("unknown body");
    const auto v = impl_->interface().GetLinearVelocity(it->second.handle);
    return Vec3{v.GetX(), v.GetY(), v.GetZ()};
}
Result<void> PhysicsWorld::impulse(std::string_view id, Vec3 value) {
    const auto it = impl_->bodies.find(id);
    if (it == impl_->bodies.end() || it->second.motion != Motion::dynamic || !finite(value))
        return std::unexpected("invalid impulse or non-dynamic body");
    impl_->interface().AddImpulse(it->second.handle, vector(value));
    return {};
}
Result<void> PhysicsWorld::force(std::string_view id, Vec3 value) {
    const auto it = impl_->bodies.find(id);
    if (it == impl_->bodies.end() || it->second.motion != Motion::dynamic || !finite(value))
        return std::unexpected("invalid force or non-dynamic body");
    impl_->interface().AddForce(it->second.handle, vector(value));
    return {};
}
Result<void> PhysicsWorld::activate(std::string_view id) {
    const auto it = impl_->bodies.find(id);
    if (it == impl_->bodies.end() || it->second.motion == Motion::fixed)
        return std::unexpected("cannot activate fixed or unknown body");
    impl_->interface().ActivateBody(it->second.handle);
    return {};
}
Result<bool> PhysicsWorld::active(std::string_view id) const {
    const auto it = impl_->bodies.find(id);
    if (it == impl_->bodies.end()) return std::unexpected("unknown body");
    return impl_->interface().IsActive(it->second.handle);
}
Result<void> PhysicsWorld::set_position(std::string_view id, Vec3 position) {
    const auto it = impl_->bodies.find(id);
    if (it == impl_->bodies.end() || it->second.motion == Motion::fixed || !finite(position))
        return std::unexpected("invalid pose target");
    const auto current = impl_->interface().GetRotation(it->second.handle);
    impl_->interface().SetPositionAndRotation(it->second.handle, vector(position), current, JPH::EActivation::Activate);
    it->second.previous = impl_->read(it->second.handle);
    return {};
}
Result<void> PhysicsWorld::move_kinematic(std::string_view id, const TransformComponent& target) {
    const auto it = impl_->bodies.find(id);
    if (it == impl_->bodies.end() || it->second.motion != Motion::kinematic || !good_pose(target))
        return std::unexpected("invalid kinematic target");
    impl_->interface().MoveKinematic(it->second.handle, vector(target.position), rotation(target.rotation), tick);
    return {};
}
Result<bool> PhysicsWorld::can_move_body(std::string_view id, const TransformComponent& target) const {
    const auto it = impl_->bodies.find(id);
    if (it == impl_->bodies.end() || it->second.motion == Motion::fixed || !good_pose(target))
        return std::unexpected("invalid moving-body collision query");
    JPH::RefConst<JPH::Shape> shape;
    {
        const JPH::BodyLockRead lock(impl_->system.GetBodyLockInterface(), it->second.handle);
        if (!lock.Succeeded()) return std::unexpected("could not lock moving body");
        const auto& body = lock.GetBody();
        shape = body.GetShape();
    }
    const auto transform = JPH::RMat44::sRotationTranslation(rotation(target.rotation), vector(target.position));
    JPH::CollideShapeSettings settings;
    JPH::AnyHitCollisionCollector<JPH::CollideShapeCollector> collector;
    const MovingBodyFilter ignore(it->second.handle);
    impl_->system.GetNarrowPhaseQuery().CollideShape(shape, JPH::Vec3::sOne(), transform,
        settings, vector(target.position), collector, {}, {}, ignore);
    return !collector.HadHit();
}
Result<std::optional<RayHit>> PhysicsWorld::raycast(Vec3 origin, Vec3 displacement, std::uint8_t mask, bool include_sensors) const {
    if (!finite(origin) || !finite(displacement) || displacement == Vec3{})
        return std::unexpected("invalid ray");
    JPH::RayCastResult hit;
    if (impl_->system.GetNarrowPhaseQuery().CastRay({vector(origin), vector(displacement)}, hit, {}, RayFilter(mask), SolidRayFilter(include_sensors)))
        for (const auto& [id, body] : impl_->bodies)
            if (body.handle == hit.mBodyID) return std::optional(RayHit{id, hit.mFraction});
    return std::optional<RayHit>{};
}
Result<void> PhysicsWorld::sync_transforms(world::World& world, double alpha) const {
    if (!unit_interval(alpha)) return std::unexpected("invalid interpolation");
    for (const auto& [id, body] : impl_->bodies) {
        const auto entity = world.find(id);
        if (!entity || entity->parent) return std::unexpected("physics body must reference a root entity: " + id);
    }
    for (const auto& [id, body] : impl_->bodies) {
        if (body.motion == Motion::fixed) continue;
        auto result = world.set_transform(id, *pose(id, alpha));
        if (!result) return result;
    }
    return {};
}
Result<std::vector<CharacterState>> replay(PhysicsWorld& simulation, std::span<const CharacterInput> inputs,
    unsigned frame_hz) try {
    if (frame_hz < 8 || frame_hz > 1000 || inputs.size() > 36000)
        return std::unexpected("invalid replay limits");
    core::FixedStep presentation_clock;
    std::vector<CharacterState> trace;
    trace.reserve(inputs.size());
    while (trace.size() < inputs.size()) {
        const auto frame = *presentation_clock.advance(1.0 / frame_hz);
        for (unsigned i = 0; i < frame.ticks && trace.size() < inputs.size(); ++i) {
            auto applied = simulation.character_input(inputs[trace.size()]);
            if (!applied) return std::unexpected(applied.error());
            auto step = simulation.advance(core::FixedStep::step_seconds);
            if (!step || step->ticks != 1) return std::unexpected("replay could not advance one tick");
            trace.push_back(*simulation.character_state());
        }
    }
    return trace;
} catch (const std::exception& e) { return std::unexpected(e.what()); }

}
