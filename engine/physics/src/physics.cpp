// SPDX-License-Identifier: MPL-2.0
#include <type_traits>
#include <Jolt/Jolt.h>
#include <Jolt/RegisterTypes.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Core/JobSystemSingleThreaded.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <nk/core/fixed_step.hpp>
#include <nk/physics/physics.hpp>
#include <algorithm>
#include <cmath>
#include <map>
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
bool unit_interval(double value) { return value >= 0 && value <= 1; }
bool good_pose(const TransformComponent& pose) {
    return world::valid_transform(pose) && finite(pose.position) && pose.scale == Vec3{1, 1, 1};
}
}

struct PhysicsWorld::Impl {
    struct Body { JPH::BodyID handle; Motion motion; TransformComponent previous; };
    std::shared_ptr<Runtime> runtime = acquire_runtime();
    BroadPhase broad;
    BroadFilter broad_filter;
    PairFilter pair_filter;
    JPH::TempAllocatorMalloc scratch;
    JPH::JobSystemSingleThreaded jobs{JPH::cMaxPhysicsJobs};
    JPH::PhysicsSystem system;
    core::FixedStep clock;
    std::map<std::string, Body, std::less<>> bodies;
    bool failed{};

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
        if (impl_->system.Update(tick, 1, &impl_->scratch, &impl_->jobs) != JPH::EPhysicsUpdateError::None) {
            impl_->failed = true;
            return std::unexpected("Jolt contact or pair capacity exhausted");
        }
    }
    return Frame{step->ticks, step->interpolation, step->dropped_seconds};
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
Result<void> PhysicsWorld::move_kinematic(std::string_view id, const TransformComponent& target) {
    const auto it = impl_->bodies.find(id);
    if (it == impl_->bodies.end() || it->second.motion != Motion::kinematic || !good_pose(target))
        return std::unexpected("invalid kinematic target");
    impl_->interface().MoveKinematic(it->second.handle, vector(target.position), rotation(target.rotation), tick);
    return {};
}
Result<std::optional<RayHit>> PhysicsWorld::raycast(Vec3 origin, Vec3 displacement, std::uint8_t mask) const {
    if (!finite(origin) || !finite(displacement) || displacement == Vec3{})
        return std::unexpected("invalid ray");
    JPH::RayCastResult hit;
    if (impl_->system.GetNarrowPhaseQuery().CastRay({vector(origin), vector(displacement)}, hit, {}, RayFilter(mask)))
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
}
