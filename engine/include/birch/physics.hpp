#pragma once

#include "birch/math.hpp"
#include "birch/world.hpp"

#include <cstddef>
#include <memory>
#include <optional>
#include <span>

namespace birch {

struct MotorConfig;

struct PhysicsRayHit {
    Vec3 position{};
    Vec3 normal{};
    float fraction{1.0F};
};

// Main-thread owned, bounded local-space collision scene. The world must outlive
// its motors. Mesh replacement and queries happen between fixed simulation ticks.
// No Jolt types or handles cross this boundary.
class PhysicsWorld {
  public:
    PhysicsWorld();
    ~PhysicsWorld();
    PhysicsWorld(const PhysicsWorld &) = delete;
    PhysicsWorld &operator=(const PhysicsWorld &) = delete;

    // Builds a replacement before removing the previous collider. An older or
    // identical revision is ignored; a failed build leaves the old collider live.
    bool set_section_mesh(const SectionMesh &mesh);
    bool set_section_mesh(const SectionMesh &mesh, std::size_t shape_byte_limit);
    bool set_section_mesh(SectionCoord section, const SectionMesh &mesh);
    void remove_section(SectionCoord section);
    [[nodiscard]] std::size_t section_count() const;
    [[nodiscard]] std::size_t section_bytes() const noexcept;
    [[nodiscard]] std::optional<PhysicsRayHit> raycast(Vec3 start, Vec3 delta) const;
    // Closest blocking contact with a loaded solid collider. The result gives
    // the surface point, outward normal, and fraction of the center's travel.
    // Radius is in [0.01, 32] m. This checks surfaces, not streaming readiness
    // or whether a starting sphere is entirely inside a solid voxel volume.
    [[nodiscard]] std::optional<PhysicsRayHit> sweep_sphere(Vec3 from, Vec3 to, float radius) const;
    // Sphere sweep includes camera clearance; desired/pivot are world positions.
    [[nodiscard]] Vec3 camera_sweep(Vec3 pivot, Vec3 desired, float radius = 0.22F) const;

  private:
    bool set_section_mesh(SectionCoord section, const SectionMesh &mesh,
                          std::size_t shape_byte_limit);
    struct Impl;
    std::unique_ptr<Impl> impl_;
    friend class CharacterMotor;
    friend class SolidBox;
    friend class TerrainCollisionStage;
};

// A session-owned solid box for moving authored geometry between fixed steps.
// Its PhysicsWorld must outlive it. The box keeps the same shape and orientation.
class SolidBox {
  public:
    SolidBox(PhysicsWorld &world, Aabb bounds);
    ~SolidBox();
    SolidBox(const SolidBox &) = delete;
    SolidBox &operator=(const SolidBox &) = delete;

    [[nodiscard]] Aabb bounds() const noexcept { return bounds_; }
    // Returns false without moving if the swept volume intersects protected bounds.
    [[nodiscard]] bool translate_to(Vec3 minimum, std::span<const Aabb> keepClear = {});

  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    Aabb bounds_;
};

struct MotorInput {
    Vec3 direction{};         // World-space X/Z intent; length is clamped to one.
    bool jump_pressed{false}; // An edge, consumed once by the calling fixed loop.
    bool sprint{};
    float swim_axis{}; // Held vertical input: +1 ascends and -1 dives.
    float swim_look{}; // Vertical component of forward/back stroke.
    bool slide_pressed{}; // A fresh edge, not a repeat while the key is held.
    bool crouch_held{};   // Request the low shape without starting a slide.
};

struct MotorMovementGuard {
    void *context{};
    bool (*allows)(void *context, Vec3 current, Vec3 destination, float capsule_radius){};
};

struct MotorMedium {
    float speed_scale{1.F};
    std::optional<float> vertical_target;
    float walk_scale{1.F};
    float move_multiplier{1.F};
    float jump_height_multiplier{1.F};
    bool slide_allowed{true}; // False for a restricted medium or movement mode.
    float bank_reach{}; // Maximum climb from feet to a walkable lip, in metres. Zero disables it.
    // One supported step can catch existing momentum without granting a sprint boost.
    bool catch_slide{};
    bool sustain_slide{}; // Pause the slide timer while supported on a sustained descent.
    std::optional<float> slide_acceleration{}; // Signed m/s² replacing drag on an active slide.
    float gravity_scale{1.F}; // Local acceleration for this movement step.
};

// Optional ground slide. Speeds are relative to ordinary sprint except drag
// (m/s²), and the lowered body height and stair height are in metres.
struct SlideConfig {
    float height = 1.05F;
    float step_height = .15F;
    float entry_speed = .75F;
    float entry_boost = 1.12F;
    float stop_speed = .48F;
    float drag = 11.F;
    float steering = 2.5F; // Fraction of heading blended per second.
    float duration = .60F;
    float low_walk_speed = .64F; // Multiplier on normal walking.
};

// The complete state that fixed_step reads and writes. Restoring a sample and
// replaying the same inputs on the same collision reproduces the same result,
// which lets a remote view predict its own actor and correct it from an
// authoritative sample.
struct MotorState {
    Vec3 feet{}, velocity{};
    float slide_remaining{}, coyote_remaining{}, buffer_remaining{};
    bool lowered{}, slide_armed{true}, grounded{};
};

class CharacterMotor {
  public:
    // Position is at the capsule's feet. Throws for invalid config/blocked spawn.
    CharacterMotor(PhysicsWorld &world, const MotorConfig &config, Vec3 feet,
                   std::optional<SlideConfig> slide = {});
    ~CharacterMotor();
    CharacterMotor(const CharacterMotor &) = delete;
    CharacterMotor &operator=(const CharacterMotor &) = delete;

    void fixed_step(const MotorInput &input, float dt = 1.0F / 120.0F,
                    MotorMovementGuard guard = {}, MotorMedium medium = {});
    // Collision-safe reset: leaves all state unchanged if destination is blocked.
    [[nodiscard]] bool teleport(Vec3 feet);
    // Move the character shape directly, without gravity or input. Rejects
    // a blocked sweep and preserves the starting pose on failure.
    [[nodiscard]] bool carry_to(Vec3 feet);
    void add_impulse(Vec3 delta_velocity);
    [[nodiscard]] MotorState state() const;
    // Collision-checked restore of a sampled state. Leaves the motor unchanged
    // and returns false for invalid values, a lowered pose without a slide
    // config, or a pose blocked by loaded collision.
    [[nodiscard]] bool restore(const MotorState &state);
    [[nodiscard]] Vec3 position() const;
    [[nodiscard]] Vec3 velocity() const;
    [[nodiscard]] bool grounded() const;
    // Walkable contact from the last resolved step, or zero when unsupported.
    [[nodiscard]] Vec3 ground_normal() const;
    [[nodiscard]] bool sliding() const noexcept;
    [[nodiscard]] bool lowered() const noexcept;
    [[nodiscard]] float height() const noexcept;

  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace birch
