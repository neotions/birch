#include "birch/physics.hpp"
#include "birch/content.hpp"

#include <Jolt/Jolt.h>

#include <Jolt/Core/Factory.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Character/CharacterVirtual.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Collision/RayCast.h>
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

PhysicsWorld::PhysicsWorld() {
    initialize_jolt();
    impl_ = std::make_unique<Impl>();
}
PhysicsWorld::~PhysicsWorld() = default;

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
    check_position(mesh.origin);
    if (mesh.collisionIndices.size() % 3 != 0 || mesh.collisionIndices.size() > 3000000)
        throw std::invalid_argument("collision section has an invalid triangle count");
    if (mesh.collisionIndices.empty()) {
        remove_section(section);
        return true;
    }
    JPH::TriangleList triangles;
    triangles.reserve(mesh.collisionIndices.size() / 3);
    for (std::size_t i = 0; i < mesh.collisionIndices.size(); i += 3) {
        Vec3 p[3];
        for (std::size_t j = 0; j < 3; ++j) {
            const auto index = mesh.collisionIndices[i + j];
            if (index >= mesh.collisionVertices.size())
                throw std::invalid_argument("collision mesh index is out of range");
            p[j] = mesh.collisionVertices[index];
            check_position(p[j]);
            check_position(p[j] + mesh.origin);
        }
        triangles.emplace_back(jolt(p[0]), jolt(p[1]), jolt(p[2]));
    }
    JPH::MeshShapeSettings settings(triangles);
    const auto shape = settings.Create();
    if (shape.HasError())
        throw std::runtime_error("Jolt collision mesh build failed: " +
                                 std::string(shape.GetError().c_str()));
    const auto shape_bytes = shape.Get()->GetStats().mSizeBytes;
    if (shape_bytes > shape_byte_limit)
        throw std::length_error("World collider exceeds resident byte budget");
    JPH::BodyCreationSettings body_settings(shape.Get(), jolt_position(mesh.origin),
                                            JPH::Quat::sIdentity(), JPH::EMotionType::Static,
                                            terrain_layer);
    body_settings.mFriction = 0.0F;
    body_settings.mEnhancedInternalEdgeRemoval = true;
    auto &bodies = impl_->system.GetBodyInterface();
    JPH::Body *body = bodies.CreateBody(body_settings);
    if (body == nullptr)
        throw std::runtime_error("Jolt collision section capacity exceeded");
    const JPH::BodyID id = body->GetID();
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

struct CharacterMotor::Impl {
    PhysicsWorld::Impl &world;
    MotorConfig config;
    JPH::Ref<JPH::CharacterVirtual> character;
    float coyote_remaining{0};
    float buffer_remaining{0};
    bool on_ground{false};

    Impl(PhysicsWorld::Impl &w, const MotorConfig &c, Vec3 feet) : world(w), config(c) {
        JPH::RefConst<JPH::Shape> body;
        if (c.flat_foot)
            body = new JPH::CylinderShape(.5F * c.standing_height, c.radius, .012F);
        else
            body = new JPH::CapsuleShape(0.5F * c.standing_height - c.radius, c.radius);
        JPH::RefConst<JPH::Shape> shape = new JPH::RotatedTranslatedShape(
            JPH::Vec3(0, 0.5F * c.standing_height, 0), JPH::Quat::sIdentity(), body);
        JPH::CharacterVirtualSettings settings;
        settings.mShape = shape;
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
    bool clearance(Vec3 feet) const {
        // Capsule geometry is shifted up by CharacterVirtual's padding. Permit
        // tiny contact error at an authored floor; reject real penetration.
        const auto com = JPH::RMat44::sTranslation(
            jolt_position(feet) + character->GetShape()->GetCenterOfMass() +
            JPH::Vec3(0, character->GetCharacterPadding(), 0));
        JPH::CollideShapeSettings settings;
        settings.mBackFaceMode = JPH::EBackFaceMode::CollideWithBackFaces;
        JPH::AllHitCollisionCollector<JPH::CollideShapeCollector> collector;
        world.system.GetNarrowPhaseQuery().CollideShape(character->GetShape(), JPH::Vec3::sOne(),
                                                        com, settings, jolt_position(feet),
                                                        collector);
        for (const auto &hit : collector.mHits)
            if (hit.mPenetrationDepth > 0.005F)
                return false;
        return !world.center_inside_terrain(feet + Vec3{0, 0.5F * config.standing_height, 0});
    }
};

CharacterMotor::CharacterMotor(PhysicsWorld &world, const MotorConfig &config, Vec3 feet) {
    validate_config(config);
    check_position(feet);
    impl_ = std::make_unique<Impl>(*world.impl_, config, feet);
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
bool CharacterMotor::teleport(Vec3 feet) {
    check_position(feet);
    if (!impl_->clearance(feet))
        return false;
    impl_->character->SetPosition(jolt_position(feet));
    impl_->character->SetLinearVelocity(JPH::Vec3::sZero());
    impl_->buffer_remaining = 0.0F;
    impl_->refresh();
    impl_->coyote_remaining = impl_->on_ground ? impl_->config.coyote_time : 0.0F;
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
void CharacterMotor::fixed_step(const MotorInput &input, float dt, MotorMovementGuard guard) {
    if (!std::isfinite(dt) || dt <= 0.0F || dt > 1.0F / 30.0F)
        throw std::invalid_argument("motor tick duration must be finite and in (0, 1/30] seconds");
    if (!finite3(input.direction))
        throw std::invalid_argument("motor direction must be finite");
    auto &m = *impl_;
    const auto &c = m.config;
    JPH::Vec3 v = m.character->GetLinearVelocity();
    const bool supported = m.on_ground && v.GetY() <= 0.1F;
    m.coyote_remaining = supported ? c.coyote_time : std::max(0.0F, m.coyote_remaining - dt);
    m.buffer_remaining = std::max(0.0F, m.buffer_remaining - dt);
    if (input.jump_pressed)
        m.buffer_remaining = std::max(c.jump_buffer, dt);

    const double input_length =
        std::hypot(static_cast<double>(input.direction.x), static_cast<double>(input.direction.z));
    const double input_scale = input_length > 1.0 ? 1.0 / input_length : 1.0;
    JPH::Vec3 direction(static_cast<float>(input.direction.x * input_scale), 0,
                        static_cast<float>(input.direction.z * input_scale));
    const bool steering = direction.LengthSq() > 1.0e-8F;
    JPH::Vec3 horizontal(v.GetX(), 0, v.GetZ());
    if (supported || steering) {
        const JPH::Vec3 difference =
            direction * (input.sprint ? 1.45F * c.max_speed : c.max_speed) - horizontal;
        const float speed_delta =
            (supported ? (steering ? c.ground_acceleration : c.braking) : c.air_acceleration) * dt;
        const float distance = difference.Length();
        horizontal += distance <= speed_delta ? difference : difference * (speed_delta / distance);
    }
    const Vec3 start = guard.allows ? position() : Vec3{};
    const float paddedRadius = c.radius + m.character->GetCharacterPadding();
    const Vec3 attempted = birch_vec(horizontal) * dt;
    if (guard.allows && !guard.allows(guard.context, start, start + attempted, paddedRadius)) {
        // Guard momentum as well as input. Preserve a safe component so the
        // player can walk along an unloaded edge or follow the pond shoreline.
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
    float vertical = supported ? 0.0F : v.GetY();
    const bool jumping = m.buffer_remaining > 0.0F && (supported || m.coyote_remaining > 0.0F);
    if (jumping) {
        vertical = std::sqrt(2.0F * c.gravity * c.jump_height);
        m.buffer_remaining = 0.0F;
        m.coyote_remaining = 0.0F;
    }
    vertical -= c.gravity * dt;
    m.character->SetLinearVelocity(horizontal + JPH::Vec3(0, vertical, 0));
    JPH::CharacterVirtual::ExtendedUpdateSettings settings;
    settings.mWalkStairsStepUp = JPH::Vec3(0, c.step_height, 0);
    settings.mWalkStairsMinStepForward = c.step_forward_min;
    // A short step can land on the steep lip. Probe across the capsule for
    // walkable support without advancing the player by that probe distance.
    settings.mWalkStairsStepForwardTest =
        std::max(settings.mWalkStairsStepForwardTest, paddedRadius);
    settings.mStickToFloorStepDown = JPH::Vec3(0, -c.step_height, 0);
    if (jumping || vertical > 0.0F)
        settings.mStickToFloorStepDown = JPH::Vec3::sZero();
    m.character->ExtendedUpdate(dt, JPH::Vec3(0, -c.gravity, 0), settings,
                                m.world.system.GetDefaultBroadPhaseLayerFilter(character_layer),
                                m.world.system.GetDefaultLayerFilter(character_layer), {}, {},
                                m.world.allocator);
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
    if (c.flat_foot && !rejected) {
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
        if (inward < 0.0F && contact.mContactNormal.GetY() < -0.5F)
            v.SetY(0.0F);
    }
    m.on_ground = !jumping && vertical <= 0.1F &&
                  m.character->GetGroundState() == JPH::CharacterBase::EGroundState::OnGround;
    if (m.on_ground && v.GetY() < 0.0F)
        v.SetY(0.0F);
    m.character->SetLinearVelocity(v);
    check_position(position());
}

} // namespace birch
