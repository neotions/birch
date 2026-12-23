#include "birch/physics.hpp"
#include "birch/content.hpp"
#include "birch/terrain_collision_stage.hpp"

#include <Jolt/Jolt.h>

#include <Jolt/Core/Factory.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Character/CharacterVirtual.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/CylinderShape.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Collision/ShapeCast.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/RegisterTypes.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <string>
#include <unordered_map>

namespace birch {
namespace {
constexpr JPH::ObjectLayer terrain_layer = 0;
constexpr JPH::ObjectLayer character_layer = 1;
constexpr float position_limit = 100000.0F;

JPH::Vec3 jolt(Vec3 v) {
    return {v.x, v.y, v.z};
}
Vec3 birch_vec(JPH::Vec3Arg v) {
    return {v.GetX(), v.GetY(), v.GetZ()};
}
JPH::RVec3 jolt_position(Vec3 v) {
    return {v.x, v.y, v.z};
}
bool finite3(Vec3 v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}
void check_position(Vec3 v) {
    if (!finite3(v) || std::abs(v.x) > position_limit || std::abs(v.y) > position_limit ||
        std::abs(v.z) > position_limit)
        throw std::invalid_argument(
            "physics position is non-finite or outside the supported local-space range");
}

struct JoltRuntime {
    JoltRuntime() {
        JPH::RegisterDefaultAllocator();
        JPH::Factory::sInstance = new JPH::Factory();
        JPH::RegisterTypes();
    }
    ~JoltRuntime() {
        JPH::UnregisterTypes();
        delete JPH::Factory::sInstance;
        JPH::Factory::sInstance = nullptr;
    }
};
void initialize_jolt() {
    static JoltRuntime runtime;
}

class BroadPhaseLayers final : public JPH::BroadPhaseLayerInterface {
  public:
    JPH::uint GetNumBroadPhaseLayers() const override {
        return 1;
    }
    JPH::BroadPhaseLayer GetBroadPhaseLayer(JPH::ObjectLayer) const override {
        return JPH::BroadPhaseLayer(0);
    }
#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
    const char *GetBroadPhaseLayerName(JPH::BroadPhaseLayer) const override {
        return "Terrain";
    }
#endif
};
class BroadPhaseFilter final : public JPH::ObjectVsBroadPhaseLayerFilter {
  public:
    bool ShouldCollide(JPH::ObjectLayer a, JPH::BroadPhaseLayer) const override {
        return a == character_layer;
    }
};
class LayerFilter final : public JPH::ObjectLayerPairFilter {
  public:
    bool ShouldCollide(JPH::ObjectLayer a, JPH::ObjectLayer b) const override {
        return a == character_layer || b == character_layer;
    }
};

void validate_config(const MotorConfig &c) {
    const float positive[] = {c.radius,  c.standing_height,  c.max_speed, c.ground_acceleration,
                              c.braking, c.air_acceleration, c.gravity,   c.jump_height};
    for (float value : positive)
        if (!std::isfinite(value) || value <= 0.0F || value > 1000.0F)
            throw std::invalid_argument("motor positive parameter is invalid");
    if (c.standing_height <= 2.0F * c.radius || c.radius < 0.05F || c.standing_height > 20.0F)
        throw std::invalid_argument("motor capsule requires height greater than diameter");
    if (!std::isfinite(c.coyote_time) || c.coyote_time < 0.0F || c.coyote_time > 1.0F ||
        !std::isfinite(c.jump_buffer) || c.jump_buffer < 0.0F || c.jump_buffer > 1.0F ||
        !std::isfinite(c.step_height) || c.step_height < 0.0F || c.step_height > 0.5F ||
        !std::isfinite(c.step_forward_min) || c.step_forward_min <= 0.0F ||
        c.step_forward_min > 0.5F || !std::isfinite(c.max_slope_deg) || c.max_slope_deg <= 0.0F ||
        c.max_slope_deg >= 89.0F)
        throw std::invalid_argument("motor grace time, step height or slope limit is invalid");
}
} // namespace

struct PhysicsWorld::Impl {
    struct SectionBody {
        JPH::BodyID body;
        std::uint64_t revision;
        std::size_t bytes;
    };
    BroadPhaseLayers broad_phase_layers;
    BroadPhaseFilter broad_phase_filter;
    LayerFilter layer_filter;
    JPH::PhysicsSystem system;
    JPH::TempAllocatorImpl allocator{16 * 1024 * 1024};
    std::unordered_map<SectionCoord, SectionBody, CellHash> sections;
    std::unordered_multimap<SectionCoord, bool *, CellHash> terrain_watchers;
    std::size_t section_bytes{};

    Impl() {
        system.Init(8192, 0, 8192, 8192, broad_phase_layers, broad_phase_filter, layer_filter);
    }
    ~Impl() {
        auto &bodies = system.GetBodyInterface();
        for (const auto &[key, section] : sections) {
            (void)key;
            bodies.RemoveBody(section.body);
            bodies.DestroyBody(section.body);
        }
    }

    // The aggregate voxel surface is closed even though section surfaces may
    // not be. A global upward ray and oriented first crossing detect a capsule
    // wholly inside solid terrain, which a triangle overlap alone cannot find.
    bool center_inside_terrain(Vec3 point) const {
        const auto hit = [&]() -> std::optional<PhysicsRayHit> {
            JPH::RayCastResult result;
            const JPH::RRayCast ray(jolt_position(point), JPH::Vec3(0, position_limit * 2.0F, 0));
            if (!system.GetNarrowPhaseQuery().CastRay(ray, result))
                return std::nullopt;
            JPH::BodyLockRead lock(system.GetBodyLockInterface(), result.mBodyID);
            if (!lock.Succeeded())
                return std::nullopt;
            const auto normal = lock.GetBody().GetWorldSpaceSurfaceNormal(
                result.mSubShapeID2, ray.GetPointOnRay(result.mFraction));
            return PhysicsRayHit{{}, birch_vec(normal), result.mFraction};
        }();
        return hit && hit->normal.y > 0.0F;
    }
};

#include "terrain_collision_stage.inl"

PhysicsWorld::PhysicsWorld() {
    initialize_jolt();
    impl_ = std::make_unique<Impl>();
}
PhysicsWorld::~PhysicsWorld() = default;

struct SolidBox::Impl {
    JPH::BodyInterface &bodies;
    JPH::BodyID id;

    ~Impl() {
        if (!id.IsInvalid()) {
            bodies.RemoveBody(id);
            bodies.DestroyBody(id);
        }
    }
};

SolidBox::SolidBox(PhysicsWorld &world, Aabb bounds)
    : impl_(new Impl{world.impl_->system.GetBodyInterface(), JPH::BodyID{}}), bounds_(bounds) {
    check_position(bounds.min);
    check_position(bounds.max);
    const auto half = (bounds.max - bounds.min) * .5F;
    if (half.x < .01F || half.y < .01F || half.z < .01F)
        throw std::invalid_argument("Solid box requires positive extents");
    JPH::RefConst<JPH::Shape> shape = new JPH::BoxShape(jolt(half), 0.F);
    JPH::BodyCreationSettings settings(shape.GetPtr(), jolt_position(bounds.min + half),
                                       JPH::Quat::sIdentity(), JPH::EMotionType::Static, terrain_layer);
    settings.mFriction = 0.F;
    auto *body = impl_->bodies.CreateBody(settings);
    if (!body)
        throw std::runtime_error("Jolt solid box capacity exceeded");
    impl_->id = body->GetID();
    impl_->bodies.AddBody(impl_->id, JPH::EActivation::DontActivate);
}

SolidBox::~SolidBox() = default;

bool SolidBox::translate_to(Vec3 minimum, std::span<const Aabb> keepClear) {
    if (minimum == bounds_.min)
        return false;
    const Vec3 size = bounds_.max - bounds_.min;
    const Aabb next{minimum, minimum + size};
    check_position(next.min);
    check_position(next.max);
    const Aabb swept{
        {std::min(bounds_.min.x, next.min.x), std::min(bounds_.min.y, next.min.y), std::min(bounds_.min.z, next.min.z)},
        {std::max(bounds_.max.x, next.max.x), std::max(bounds_.max.y, next.max.y), std::max(bounds_.max.z, next.max.z)}};
    for (const auto &area : keepClear)
        if (!area.valid() ||
            (area.min.x <= swept.max.x && area.max.x >= swept.min.x &&
             area.min.y <= swept.max.y && area.max.y >= swept.min.y &&
             area.min.z <= swept.max.z && area.max.z >= swept.min.z))
            return false;
    impl_->bodies.SetPosition(impl_->id, jolt_position(next.min + size * .5F),
                              JPH::EActivation::DontActivate);
    bounds_ = next;
    return true;
}

bool PhysicsWorld::set_section_mesh(const SectionMesh &mesh) {
    return set_section_mesh(mesh.section, mesh);
}
bool PhysicsWorld::set_section_mesh(const SectionMesh &mesh, std::size_t shape_byte_limit) {
    return set_section_mesh(mesh.section, mesh, shape_byte_limit);
}
bool PhysicsWorld::set_section_mesh(SectionCoord section, const SectionMesh &mesh) {
    return set_section_mesh(section, mesh, std::numeric_limits<std::size_t>::max());
}
bool PhysicsWorld::set_section_mesh(SectionCoord section, const SectionMesh &mesh,
                                    std::size_t shape_byte_limit) {
    const auto previous = impl_->sections.find(section);
    if (previous != impl_->sections.end() && previous->second.revision >= mesh.revision)
        return false;
    auto &bodies = impl_->system.GetBodyInterface();
    const auto [id, shape_bytes] = make_detached_terrain_body(bodies, mesh, shape_byte_limit);
    if (id.IsInvalid()) {
        remove_section(section);
        return true;
    }
    // Allocate the ownership entry before replacing anything. In particular,
    // a host allocation failure must not orphan a body or drop the old collider.
    auto slot = impl_->sections.end();
    bool inserted = false;
    try {
        const auto result =
            impl_->sections.try_emplace(section, Impl::SectionBody{id, mesh.revision, shape_bytes});
        slot = result.first;
        inserted = result.second;
    } catch (...) {
        bodies.DestroyBody(id);
        throw;
    }
    // The scene is main-thread owned. No query can observe this short swap.
    if (!inserted) {
        bodies.RemoveBody(slot->second.body);
        bodies.DestroyBody(slot->second.body);
        impl_->section_bytes -= slot->second.bytes;
    }
    bodies.AddBody(id, JPH::EActivation::DontActivate);
    slot->second = Impl::SectionBody{id, mesh.revision, shape_bytes};
    impl_->section_bytes += shape_bytes;
    notify_terrain_section_change(impl_->terrain_watchers, section);
    return true;
}
void PhysicsWorld::remove_section(SectionCoord section) {
    const auto it = impl_->sections.find(section);
    if (it == impl_->sections.end())
        return;
    auto &bodies = impl_->system.GetBodyInterface();
    bodies.RemoveBody(it->second.body);
    bodies.DestroyBody(it->second.body);
    impl_->section_bytes -= it->second.bytes;
    impl_->sections.erase(it);
    notify_terrain_section_change(impl_->terrain_watchers, section);
}
std::size_t PhysicsWorld::section_count() const {
    return impl_->sections.size();
}
std::size_t PhysicsWorld::section_bytes() const noexcept {
    return impl_->section_bytes;
}

std::optional<PhysicsRayHit> PhysicsWorld::raycast(Vec3 start, Vec3 delta) const {
    check_position(start);
    check_position(start + delta);
    if (!finite3(delta))
        throw std::invalid_argument("ray delta must be finite");
    if (jolt(delta).LengthSq() < 1.0e-12F)
        return std::nullopt;
    const JPH::RRayCast ray(jolt_position(start), jolt(delta));
    JPH::RayCastResult result;
    if (!impl_->system.GetNarrowPhaseQuery().CastRay(ray, result))
        return std::nullopt;
    JPH::BodyLockRead lock(impl_->system.GetBodyLockInterface(), result.mBodyID);
    if (!lock.Succeeded())
        return std::nullopt;
    const auto point = ray.GetPointOnRay(result.mFraction);
    const auto normal = lock.GetBody().GetWorldSpaceSurfaceNormal(result.mSubShapeID2, point);
    return PhysicsRayHit{start + delta * result.mFraction, birch_vec(normal), result.mFraction};
}

std::optional<PhysicsRayHit> PhysicsWorld::sweep_sphere(Vec3 from, Vec3 to, float radius) const {
    check_position(from);
    check_position(to);
    if (!std::isfinite(radius) || radius < .01F || radius > 32.F)
        throw std::invalid_argument("sweep sphere radius must be in [0.01, 32] meters");
    const auto delta = jolt(to - from);
    if (delta.LengthSq() < 1.e-12F)
        return std::nullopt;

    struct BlockingHit final : JPH::ClosestHitCollisionCollector<JPH::CastShapeCollector> {
        explicit BlockingHit(JPH::Vec3 travel) : motion(travel) {}

        void AddHit(const JPH::ShapeCastResult &hit) override {
            // A shallow contact at the start permits sliding or moving away,
            // but still search for a blocking contact farther along the sweep.
            if (hit.mFraction <= 1.e-5F && hit.mPenetrationDepth <= .005F &&
                hit.mPenetrationAxis.Dot(motion) <= 0.F)
                return;
            JPH::ClosestHitCollisionCollector<JPH::CastShapeCollector>::AddHit(hit);
        }

        JPH::Vec3 motion;
    } collector(delta);

    const JPH::SphereShape sphere(radius);
    JPH::ShapeCastSettings settings;
    settings.SetBackFaceMode(JPH::EBackFaceMode::CollideWithBackFaces);
    settings.mReturnDeepestPoint = true;
    // Supply the movement hint so an inactive edge cannot flip a separating
    // contact into an inward one merely because this cast sees a back face.
    settings.mActiveEdgeMovementDirection = delta;
    const auto origin = jolt_position(from);
    const JPH::RShapeCast cast(&sphere, JPH::Vec3::sOne(), JPH::RMat44::sTranslation(origin), delta);
    impl_->system.GetNarrowPhaseQuery().CastShape(
        cast, settings, origin, collector, {}, JPH::SpecifiedObjectLayerFilter(terrain_layer));
    if (!collector.HadHit())
        return std::nullopt;

    const auto &hit = collector.mHit;
    // Jolt returns the axis from the casting shape toward the collider.
    const auto normal = (-hit.mPenetrationAxis).NormalizedOr(-delta.Normalized());
    return PhysicsRayHit{from + birch_vec(hit.mContactPointOn2), birch_vec(normal),
                         std::clamp(hit.mFraction, 0.F, 1.F)};
}

Vec3 PhysicsWorld::camera_sweep(Vec3 pivot, Vec3 desired, float radius) const {
    check_position(pivot);
    check_position(desired);
    if (!std::isfinite(radius) || radius < 0.01F || radius > 2.0F)
        throw std::invalid_argument("camera sphere radius must be in [0.01, 2] meters");
    const Vec3 delta = desired - pivot;
    const float distance = jolt(delta).Length();
    if (distance < 1.0e-6F)
        return pivot;
    JPH::SphereShape sphere(radius);
    JPH::ShapeCastSettings settings;
    settings.SetBackFaceMode(JPH::EBackFaceMode::CollideWithBackFaces);
    settings.mReturnDeepestPoint = true;
    const JPH::RShapeCast cast(&sphere, JPH::Vec3::sOne(),
                               JPH::RMat44::sTranslation(jolt_position(pivot)), jolt(delta));
    JPH::ClosestHitCollisionCollector<JPH::CastShapeCollector> collector;
    impl_->system.GetNarrowPhaseQuery().CastShape(cast, settings, JPH::RVec3::sZero(), collector);
    if (!collector.HadHit())
        return desired;
    const float fraction = std::clamp(collector.mHit.mFraction - 0.025F / distance, 0.0F, 1.0F);
    return pivot + delta * fraction;
}

namespace {
void validate_slide(const SlideConfig &s, const MotorConfig &c) {
    const auto between = [](float x, float lo, float hi) { return x >= lo && x <= hi; };
    if (!(s.height > 2.F * c.radius && s.height < c.standing_height) ||
        !between(s.step_height, 0.F, c.step_height) ||
        !between(s.entry_speed, .05F, 1.F) || !between(s.entry_boost, 1.F, 1.35F) ||
        !between(s.stop_speed, .01F, s.entry_speed) || !between(s.drag, .05F, 100.F) ||
        !between(s.steering, 0.F, 20.F) || !between(s.duration, .03F, 2.F) ||
        !between(s.low_walk_speed, .05F, 1.F))
        throw std::invalid_argument("Invalid motor slide config");
}

JPH::RefConst<JPH::Shape> motor_shape(const MotorConfig &config, float height) {
    JPH::RefConst<JPH::Shape> body;
    if (config.flat_foot)
        body = new JPH::CylinderShape(.5F * height, config.radius, .012F);
    else
        body = new JPH::CapsuleShape(.5F * height - config.radius, config.radius);
    return new JPH::RotatedTranslatedShape(JPH::Vec3(0, .5F * height, 0),
                                          JPH::Quat::sIdentity(), body);
}
} // namespace

struct CharacterMotor::Impl {
    PhysicsWorld::Impl &world;
    const PhysicsWorld &queries;
    MotorConfig config;
    std::optional<SlideConfig> slide;
    JPH::RefConst<JPH::Shape> tall_shape, low_shape;
    JPH::Ref<JPH::CharacterVirtual> character;
    float slide_remaining{};
    bool low{};
    bool slide_armed{true};
    float coyote_remaining{0};
    float buffer_remaining{0};
    bool on_ground{false};

    Impl(PhysicsWorld &w, const MotorConfig &c, Vec3 feet, std::optional<SlideConfig> s)
        : world(*w.impl_), queries(w), config(c), slide(s), tall_shape(motor_shape(c, c.standing_height)) {
        if (slide)
            low_shape = motor_shape(c, slide->height);
        JPH::CharacterVirtualSettings settings;
        settings.mShape = tall_shape;
        settings.mMaxSlopeAngle = JPH::DegreesToRadians(c.max_slope_deg);
        settings.mSupportingVolume = JPH::Plane(JPH::Vec3::sAxisY(), -c.radius);
        settings.mEnhancedInternalEdgeRemoval = true;
        settings.mCharacterPadding = 0.02F;
        settings.mPredictiveContactDistance = 0.05F;
        character = new JPH::CharacterVirtual(&settings, jolt_position(feet),
                                              JPH::Quat::sIdentity(), &world.system);
    }
    void refresh() {
        character->RefreshContacts(world.system.GetDefaultBroadPhaseLayerFilter(character_layer),
                                   world.system.GetDefaultLayerFilter(character_layer), {}, {},
                                   world.allocator);
        on_ground = character->GetGroundState() == JPH::CharacterBase::EGroundState::OnGround;
    }
    bool set_low(bool wanted) {
        if (low == wanted)
            return true;
        const auto *shape = wanted ? low_shape.GetPtr() : tall_shape.GetPtr();
        if (!character->SetShape(shape, .005F, world.system.GetDefaultBroadPhaseLayerFilter(character_layer),
                                 world.system.GetDefaultLayerFilter(character_layer), {}, {}, world.allocator))
            return false;
        low = wanted;
        return true;
    }
    [[nodiscard]] float height() const noexcept { return low ? slide->height : config.standing_height; }
    // The edge filter can discard an outside corner, or report a deep
    // overlap when skimming the seam between coplanar voxel triangles.
    // Only accept level travel after sweeping the whole body and checking
    // the destination. The caller still checks the streaming guard.
    bool try_level_travel(JPH::RVec3Arg start, JPH::Vec3Arg desired) {
        const auto from = birch_vec(JPH::Vec3(start));
        const auto to = from + birch_vec(desired);
        if (desired.LengthSq() >= config.radius * config.radius || !sweep_clear(from, to) ||
            !clearance(to, tall_shape.GetPtr(), height()))
            return false;
        character->SetPosition(jolt_position(to));
        refresh();
        return true;
    }

    // Retrying in the full input direction adds a second stride along a
    // riser and can leave the player below the lip forever. Sweep just
    // the missing displacement across the face.
    void finish_flat_step(JPH::RVec3Arg start, JPH::Vec3Arg horizontal, float dt,
                          float paddedRadius) {
        const auto actual = JPH::Vec3(character->GetPosition() - start);
        const auto desired = horizontal * dt;
        const auto missed = desired - JPH::Vec3(actual.GetX(), 0, actual.GetZ());
        const auto padding = character->GetCharacterPadding();
        if ((missed.LengthSq() > padding * padding || actual.GetY() > padding) &&
            try_level_travel(start, desired))
            return;
        if (missed.LengthSq() <= 1.e-8F || missed.Dot(horizontal) <= 0.F)
            return;

        if (!character->CanWalkStairs(horizontal)) {
            if (actual.Dot(desired) >= .5F * desired.LengthSq() || !character->IsSupported())
                return;
            // Recheck severely restricted travel with all faces available. Keep edge
            // filtering on during travel, especially on the way downhill.
            character->SetEnhancedInternalEdgeRemoval(false);
            refresh();
            character->SetEnhancedInternalEdgeRemoval(true);
            if (!character->CanWalkStairs(horizontal))
                return;
        }
        const auto distance = missed.Length();
        const auto across = missed / distance;
        const float forward =
            std::max(config.step_forward_min, std::min(distance, desired.Length()));
        character->WalkStairs(
            dt, JPH::Vec3(0, config.step_height, 0), across * forward, across * paddedRadius,
            JPH::Vec3::sZero(), world.system.GetDefaultBroadPhaseLayerFilter(character_layer),
            world.system.GetDefaultLayerFilter(character_layer), {}, {}, world.allocator);
    }
    // Only kick up when steering into an actual blocking face. Probe just
    // beyond that face so a diagonal approach works on narrow stairs too.
    // The ordinary motor still resolves every centimetre of the climb.
    float bank_rise(Vec3 feet, JPH::Vec3Arg direction, float reach, MotorMovementGuard guard) const {
        for (const auto &contact : character->GetActiveContacts()) {
            const auto normal = contact.mContactNormal;
            if (!contact.mHadCollision || contact.mWasDiscarded || std::abs(normal.GetY()) > .35F ||
                direction.Dot(normal) >= -.12F)
                continue;
            const float radius = config.radius + character->GetCharacterPadding();
            const Vec3 inward{-normal.GetX(), 0.F, -normal.GetZ()};
            const auto probe = feet + inward * (radius + .12F) + Vec3{0.F, reach, 0.F};
            if (guard.allows && !guard.allows(guard.context, feet, probe, radius))
                continue;
            const auto top = queries.raycast(probe, {0.F, -reach, 0.F});
            if (!top || top->normal.y < std::cos(JPH::DegreesToRadians(config.max_slope_deg)))
                continue;
            const float rise = top->position.y - feet.y;
            if (rise <= .05F || rise > reach)
                continue;
            const auto above = feet + Vec3{0.F, rise + .09F, 0.F};
            // A flat foot can plant its leading edge on a narrow first
            // tread. Walking takes over before the centre crosses the lip.
            const auto landing = above + inward * (config.flat_foot ? .16F : radius + .12F);
            if (sweep_clear(feet, above) && sweep_clear(above, landing) &&
                clearance(landing, tall_shape.GetPtr(), height()))
                return rise;
        }
        return 0.F;
    }
    bool sweep_clear(Vec3 start, Vec3 feet) const {
        const auto delta = jolt(feet - start);
        if (delta.LengthSq() > 1.e-10F) {
            const auto *shape = character->GetShape();
            const auto com = jolt_position(start) + shape->GetCenterOfMass() +
                             JPH::Vec3(0, character->GetCharacterPadding(), 0);
            const JPH::RShapeCast cast(shape, JPH::Vec3::sOne(), JPH::RMat44::sTranslation(com),
                                       delta);
            JPH::ShapeCastSettings settings;
            settings.SetBackFaceMode(JPH::EBackFaceMode::CollideWithBackFaces);
            settings.mReturnDeepestPoint = true;
            JPH::AllHitCollisionCollector<JPH::CastShapeCollector> hits;
            world.system.GetNarrowPhaseQuery().CastShape(cast, settings, jolt_position(start),
                                                         hits);
            for (const auto &hit : hits.mHits) {
                // Jolt reports shape-1 to shape-2 axes. Resting contact at the
                // beginning is harmless if the capsule is not moving into it.
                if (hit.mFraction <= 1.e-5F && hit.mPenetrationDepth <= .005F &&
                    hit.mPenetrationAxis.Dot(delta) <= 0.F)
                    continue;
                return false;
            }
        }
        return true;
    }
    bool clearance(Vec3 feet, const JPH::Shape *shape, float height) const {
        // Capsule geometry is shifted up by CharacterVirtual's padding. Permit
        // tiny contact error at an authored floor; reject real penetration.
        const auto com = JPH::RMat44::sTranslation(
            jolt_position(feet) + shape->GetCenterOfMass() +
            JPH::Vec3(0, character->GetCharacterPadding(), 0));
        JPH::CollideShapeSettings settings;
        settings.mBackFaceMode = JPH::EBackFaceMode::CollideWithBackFaces;
        JPH::AllHitCollisionCollector<JPH::CollideShapeCollector> collector;
        world.system.GetNarrowPhaseQuery().CollideShape(shape, JPH::Vec3::sOne(),
                                                        com, settings, jolt_position(feet),
                                                        collector);
        for (const auto &hit : collector.mHits)
            if (hit.mPenetrationDepth > 0.005F)
                return false;
        return !world.center_inside_terrain(feet + Vec3{0, .5F * height, 0});
    }
};

CharacterMotor::CharacterMotor(PhysicsWorld &world, const MotorConfig &config, Vec3 feet,
                               std::optional<SlideConfig> slide) {
    validate_config(config);
    if (slide)
        validate_slide(*slide, config);
    check_position(feet);
    impl_ = std::make_unique<Impl>(world, config, feet, slide);
    if (!teleport(feet))
        throw std::invalid_argument("motor spawn capsule overlaps solid terrain");
}
CharacterMotor::~CharacterMotor() = default;
Vec3 CharacterMotor::position() const {
    const auto p = impl_->character->GetPosition();
    return {static_cast<float>(p.GetX()), static_cast<float>(p.GetY()),
            static_cast<float>(p.GetZ())};
}
Vec3 CharacterMotor::velocity() const {
    return birch_vec(impl_->character->GetLinearVelocity());
}
bool CharacterMotor::grounded() const {
    return impl_->on_ground;
}
Vec3 CharacterMotor::ground_normal() const {
    return grounded() ? birch_vec(impl_->character->GetGroundNormal()) : Vec3{};
}
bool CharacterMotor::sliding() const noexcept { return impl_->slide_remaining > 0.F; }
bool CharacterMotor::lowered() const noexcept { return impl_->low; }
float CharacterMotor::height() const noexcept { return impl_->height(); }
bool CharacterMotor::teleport(Vec3 feet) {
    check_position(feet);
    auto &m = *impl_;
    if (!m.clearance(feet, m.tall_shape.GetPtr(), m.config.standing_height)) {
        if (!m.low || !m.clearance(feet, m.low_shape.GetPtr(), m.height()))
            return false;
    } else if (m.low) {
        // Refit only after checking the destination. The old pose may be under
        // a low roof, so it cannot authorize a standing transition there.
        m.character->SetShape(m.tall_shape.GetPtr(), std::numeric_limits<float>::max(),
                              m.world.system.GetDefaultBroadPhaseLayerFilter(character_layer),
                              m.world.system.GetDefaultLayerFilter(character_layer), {}, {}, m.world.allocator);
        m.low = false;
    }
    m.slide_remaining = 0.F;
    m.slide_armed = !m.low;
    impl_->character->SetPosition(jolt_position(feet));
    impl_->character->SetLinearVelocity(JPH::Vec3::sZero());
    impl_->buffer_remaining = 0.0F;
    impl_->refresh();
    impl_->coyote_remaining = impl_->on_ground ? impl_->config.coyote_time : 0.0F;
    return true;
}
bool CharacterMotor::carry_to(Vec3 feet) {
    const auto &m = *impl_;
    check_position(feet);
    const auto start = position();
    if (!m.sweep_clear(start, feet))
        return false;
    return teleport(feet);
}
// state()/restore() exist so a *remote view* can predict its own actor: restore an
// authoritative sample, replay the inputs the authority hasn't acknowledged, and
// land where the authority will. They carry only what fixed_step reads or writes,
// so replay is exact. They are a capability, not a rule: the authority never takes
// state from a client, and nothing here knows what game is calling.
MotorState CharacterMotor::state() const {
    const auto &m = *impl_;
    return {position(), velocity(), m.slide_remaining, m.coyote_remaining, m.buffer_remaining,
            m.low, m.slide_armed, m.on_ground};
}
bool CharacterMotor::restore(const MotorState &s) {
    auto &m = *impl_;
    const auto finite = [](float value, float limit) { return std::isfinite(value) && value >= 0.F && value <= limit; };
    const auto inRange = [](Vec3 v) {
        return finite3(v) && std::abs(v.x) <= position_limit && std::abs(v.y) <= position_limit &&
               std::abs(v.z) <= position_limit;
    };
    if (!inRange(s.feet) || !finite3(s.velocity) || jolt(s.velocity).LengthSq() > 10000.0F ||
        !finite(s.slide_remaining, 2.F) || !finite(s.coyote_remaining, 1.F) ||
        !finite(s.buffer_remaining, 1.F) || (s.lowered && !m.slide))
        return false;
    // Check the destination before touching anything: a sample must never be able
    // to place the capsule inside terrain, and a rejected restore leaves the motor
    // exactly as it was.
    const auto *shape = s.lowered ? m.low_shape.GetPtr() : m.tall_shape.GetPtr();
    if (!m.clearance(s.feet, shape, s.lowered ? m.slide->height : m.config.standing_height))
        return false;
    if (m.low != s.lowered) {
        // Clearance was checked above, so the refit cannot authorize penetration.
        m.character->SetShape(shape, std::numeric_limits<float>::max(),
                              m.world.system.GetDefaultBroadPhaseLayerFilter(character_layer),
                              m.world.system.GetDefaultLayerFilter(character_layer), {}, {}, m.world.allocator);
        m.low = s.lowered;
    }
    m.character->SetPosition(jolt_position(s.feet));
    m.character->SetLinearVelocity(jolt(s.velocity));
    m.refresh();
    m.slide_remaining = s.slide_remaining;
    m.coyote_remaining = s.coyote_remaining;
    m.buffer_remaining = s.buffer_remaining;
    m.slide_armed = s.slide_armed;
    m.on_ground = s.grounded;
    return true;
}
void CharacterMotor::add_impulse(Vec3 delta_velocity) {
    if (!finite3(delta_velocity) || jolt(delta_velocity).LengthSq() > 10000.0F)
        throw std::invalid_argument(
            "motor impulse must be finite and at most 100 meters per second");
    impl_->character->SetLinearVelocity(impl_->character->GetLinearVelocity() +
                                        jolt(delta_velocity));
    if (delta_velocity.y > 0.0F) {
        impl_->on_ground = false;
        impl_->coyote_remaining = 0.0F;
    }
}
void CharacterMotor::fixed_step(const MotorInput &input, float dt, MotorMovementGuard guard,
                                MotorMedium medium) {
    if (!std::isfinite(dt) || dt <= 0.0F || dt > 1.0F / 30.0F)
        throw std::invalid_argument("motor tick duration must be finite and in (0, 1/30] seconds");
    if (!finite3(input.direction))
        throw std::invalid_argument("motor direction must be finite");
    if (!(medium.gravity_scale > 0.F && medium.gravity_scale <= 10.F))
        throw std::invalid_argument("Invalid motor gravity scale");
    const float gravity = impl_->config.gravity * medium.gravity_scale;
    if (medium.slide_acceleration && !(std::abs(*medium.slide_acceleration) <= 100.F))
        throw std::invalid_argument("Invalid slide acceleration");
    auto &m = *impl_;
    const auto &c = m.config;
    JPH::Vec3 v = m.character->GetLinearVelocity();
    const bool supported = m.on_ground && v.GetY() <= 0.1F;
    m.coyote_remaining = supported ? c.coyote_time : std::max(0.0F, m.coyote_remaining - dt);
    m.buffer_remaining = std::max(0.0F, m.buffer_remaining - dt);
    const bool swimming = medium.vertical_target.has_value();
    if (swimming) {
        m.coyote_remaining = 0.F;
        m.buffer_remaining = 0.F;
    } else if (input.jump_pressed) {
        m.buffer_remaining = std::max(c.jump_buffer, dt);
    }

    const double input_length =
        std::hypot(static_cast<double>(input.direction.x), static_cast<double>(input.direction.z));
    const double input_scale = input_length > 1.0 ? 1.0 / input_length : 1.0;
    JPH::Vec3 direction(static_cast<float>(input.direction.x * input_scale), 0,
                        static_cast<float>(input.direction.z * input_scale));
    const bool steering = direction.LengthSq() > 1.0e-8F;
    JPH::Vec3 horizontal(v.GetX(), 0, v.GetZ());
    const float pace = medium.speed_scale == 1.F
                           ? (input.sprint ? 1.45F : medium.walk_scale)
                           : medium.speed_scale;
    bool slide_path = false;
    if (m.slide) {
        const auto &s = *m.slide;
        const auto speed = horizontal.Length();
        const float desired = c.max_speed * pace * medium.move_multiplier;
        const bool travel_allowed = medium.slide_allowed && !swimming;
        const bool wants_jump = m.buffer_remaining > 0.F;
        const bool catching = medium.catch_slide && speed >= c.max_speed * s.entry_speed;
        const bool boost = !catching && m.slide_armed && input.sprint && steering &&
            speed >= desired * s.entry_speed && speed <= desired + .08F &&
            direction.Dot(horizontal) > speed * .28F;
        const bool request = travel_allowed && supported && !m.low && input.slide_pressed;
        // A simultaneous catch and jump skips ground braking and the low pose.
        // It still uses the ordinary jump and never grants an extra impulse.
        if (request && catching && wants_jump) {
            slide_path = true;
            m.slide_armed = false;
        }
        const bool entering = request && !wants_jump && (catching || boost) && m.set_low(true);
        if (entering) {
            m.slide_armed = false;
            m.slide_remaining = s.duration;
            if (boost)
                horizontal *= s.entry_boost;
        }
        if (m.slide_remaining > 0.F) {
            // Slide jump inherits the actual flat velocity, not a new sprint
            // target. Once airborne, ordinary input regains steering.
            slide_path = travel_allowed && supported;
            if (!travel_allowed || !supported || speed < c.max_speed * s.stop_speed || wants_jump)
                m.slide_remaining = 0.F;
            else {
                if (!medium.sustain_slide)
                    m.slide_remaining = std::max(0.F, m.slide_remaining - dt);
                if (!entering) {
                    const auto heading = horizontal.NormalizedOr(JPH::Vec3::sZero());
                    const auto blend = steering ? std::min(1.F, s.steering * dt) : 0.F;
                    const auto aim = direction.NormalizedOr(heading);
                    const auto steered = (heading + (aim - heading) * blend).NormalizedOr(heading);
                    const float acceleration = medium.slide_acceleration.value_or(-s.drag);
                    horizontal = steered * std::max(0.F, speed + acceleration * dt);
                }
            }
        }
        if (m.slide_remaining <= 0.F && !entering) {
            const bool crouch = input.crouch_held && supported && !swimming && !wants_jump;
            if (m.low != crouch)
                (void)m.set_low(crouch);
        }
        // Rearm on a real grounded run step within the base sprint envelope;
        // repeatedly tapping the slide key cannot add boosts to surplus speed.
        if (travel_allowed && supported && !m.low && !slide_path && steering &&
            speed <= desired + .08F)
            m.slide_armed = true;
    }
    if (!slide_path && (supported || steering || swimming)) {
        const JPH::Vec3 difference = direction * (c.max_speed * (m.low && !swimming ? m.slide->low_walk_speed : pace) *
                          medium.move_multiplier) - horizontal;
        const float acceleration = swimming    ? 6.F
                                   : supported ? (steering ? c.ground_acceleration : c.braking)
                                               : c.air_acceleration;
        const float speed_delta = acceleration * dt;
        const float distance = difference.Length();
        horizontal += distance <= speed_delta ? difference : difference * (speed_delta / distance);
    }
    const Vec3 start = guard.allows ? position() : Vec3{};
    const float paddedRadius = c.radius + m.character->GetCharacterPadding();
    const Vec3 attempted = birch_vec(horizontal) * dt;
    if (guard.allows && !guard.allows(guard.context, start, start + attempted, paddedRadius)) {
        // Guard momentum as well as input. Preserve a safe component so the
        // player can walk along the loaded side of a column boundary.
        const Vec3 alongX{attempted.x, 0, 0};
        const Vec3 alongZ{0, 0, attempted.z};
        if (attempted.x != 0 && attempted.z != 0 &&
            guard.allows(guard.context, start, start + alongX, paddedRadius))
            horizontal.SetZ(0);
        else if (attempted.x != 0 && attempted.z != 0 &&
                 guard.allows(guard.context, start, start + alongZ, paddedRadius))
            horizontal.SetX(0);
        else
            horizontal = JPH::Vec3::sZero();
    }
    float vertical = supported && !swimming ? 0.0F : v.GetY();
    const bool jumping = m.buffer_remaining > 0.0F && (supported || m.coyote_remaining > 0.0F);
    if (jumping) {
        // Launch speed belongs to the character. Local gravity changes the subsequent arc.
        vertical = std::sqrt(2.0F * c.gravity * c.jump_height * medium.jump_height_multiplier);
        m.buffer_remaining = 0.0F;
        m.coyote_remaining = 0.0F;
    }
    if (swimming) {
        // Both the target speed and the acceleration toward it are bounded.
        // Jolt still resolves the actual movement against the bottom and banks.
        constexpr float maxWaterAcceleration = 12.F;
        // A bank kick starts above the swim speed limit. Use the same
        // gravity on both sides of the surface for its ballistic rise.
        const float braking =
            medium.bank_reach > 0.F && vertical > 1.8F ? gravity : maxWaterAcceleration;
        vertical += std::clamp(*medium.vertical_target - vertical, -braking * dt,
                               maxWaterAcceleration * dt);
    } else {
        vertical -= gravity * dt;
    }
    m.character->SetLinearVelocity(horizontal + JPH::Vec3(0, vertical, 0));
    JPH::CharacterVirtual::ExtendedUpdateSettings settings;
    const float step_height = m.low ? m.slide->step_height : c.step_height;
    settings.mWalkStairsStepUp = JPH::Vec3(0, step_height, 0);
    settings.mWalkStairsMinStepForward = c.step_forward_min;
    // A short step can land on the steep lip. Probe across the capsule for
    // walkable support without advancing the player by that probe distance.
    settings.mWalkStairsStepForwardTest =
        std::max(settings.mWalkStairsStepForwardTest, paddedRadius);
    settings.mStickToFloorStepDown = JPH::Vec3(0, -step_height, 0);
    if (swimming || jumping || vertical > 0.0F)
        settings.mStickToFloorStepDown = JPH::Vec3::sZero();
    const bool groundStep = c.flat_foot && supported && !jumping && !swimming && !m.low &&
                            step_height > 0.F && !horizontal.IsNearZero();
    const auto oldPosition = m.character->GetPosition();
    // Avoid adding a second, instantaneous stair step during a bank exit.
    if (groundStep || (medium.bank_reach > 0.F && vertical > 0.F))
        settings.mWalkStairsStepUp = JPH::Vec3::sZero();
    m.character->ExtendedUpdate(dt, JPH::Vec3(0, -gravity, 0), settings,
                                m.world.system.GetDefaultBroadPhaseLayerFilter(character_layer),
                                m.world.system.GetDefaultLayerFilter(character_layer), {}, {},
                                m.world.allocator);
    if (groundStep)
        m.finish_flat_step(oldPosition, horizontal, dt, paddedRadius);
    if (slide_path && medium.slide_acceleration && !jumping && !m.character->IsSupported()) {
        // At a crest the old normal can still be flat while the new contact
        // is already below the lowered stair probe. Only follow a walkable
        // descending plane that reaches back to the previous footprint.
        const Vec3 feet = position();
        const auto floor = m.queries.raycast(feet + Vec3{0, .025F, 0},
                                             {0, -c.step_height - .025F, 0});
        if (floor && floor->normal.y >= std::cos(JPH::DegreesToRadians(c.max_slope_deg))) {
            const Vec3 old = birch_vec(JPH::Vec3(oldPosition));
            const Vec3 travel{feet.x - old.x, 0.F, feet.z - old.z};
            const float descent = dot(travel, floor->normal);
            const float gap = dot(old - floor->position, floor->normal);
            const float reach = paddedRadius * std::hypot(floor->normal.x, floor->normal.z);
            if (descent > 0.F && gap <= reach + .025F)
                m.character->StickToFloor(JPH::Vec3(0, -c.step_height, 0),
                    m.world.system.GetDefaultBroadPhaseLayerFilter(character_layer),
                    m.world.system.GetDefaultLayerFilter(character_layer), {}, {}, m.world.allocator);
        }
    }
    bool rejected = false;
    if (guard.allows) {
        const Vec3 resolved = position();
        rejected = !guard.allows(guard.context, start, resolved, paddedRadius);
        if (rejected) {
            // Contact recovery and wall sliding may move laterally beyond the
            // requested delta. Roll back only that part and retain vertical motion.
            m.character->SetPosition(jolt_position({start.x, resolved.y, start.z}));
            m.refresh();
        }
    }
    // Jolt resolves displacement and steep-slope steering but leaves vertical
    // velocity ownership to the game. Cancel upward speed at ceilings. Preserve
    // horizontal intent against contacts: stair traversal needs that intent.
    v = m.character->GetLinearVelocity();
    // Keep World stair intent through the steep-contact projection in ExtendedUpdate.
    if (c.flat_foot && !rejected && !slide_path) {
        v.SetX(horizontal.GetX());
        v.SetZ(horizontal.GetZ());
    }
    if (rejected) {
        v.SetX(0);
        v.SetZ(0);
    }
    for (const auto &contact : m.character->GetActiveContacts()) {
        if (!contact.mHadCollision || contact.mWasDiscarded)
            continue;
        const float inward = v.Dot(contact.mContactNormal);
        if (slide_path && inward < 0.F && std::abs(contact.mContactNormal.GetY()) < .45F)
            v -= contact.mContactNormal * inward;
        if (inward < 0.0F && contact.mContactNormal.GetY() < -0.5F)
            v.SetY(0.0F);
    }
    if (medium.bank_reach > 0.F && medium.bank_reach <= 2.F && medium.move_multiplier > 0.F &&
        !rejected && !jumping && !m.low && steering &&
        vertical >= -.5F && vertical <= 1.8F && !horizontal.IsNearZero()) {
        const float rise = m.bank_rise(position(), direction, medium.bank_reach, guard);
        if (rise > 0.F) {
            vertical = std::sqrt(2.F * gravity * (rise + .09F));
            v.SetY(vertical);
            m.buffer_remaining = m.coyote_remaining = 0.F;
        }
    }
    m.on_ground = !jumping && vertical <= 0.1F &&
                  m.character->GetGroundState() == JPH::CharacterBase::EGroundState::OnGround;
    if (m.on_ground && v.GetY() < 0.0F)
        v.SetY(0.0F);
    m.character->SetLinearVelocity(v);
    check_position(position());
}

} // namespace birch
