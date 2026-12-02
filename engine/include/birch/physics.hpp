#pragma once

#include "birch/math.hpp"
#include "birch/world.hpp"

#include <cstddef>
#include <memory>
#include <optional>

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
    bool set_section_mesh(SectionCoord section, const SectionMesh &mesh);
    void remove_section(SectionCoord section);
    [[nodiscard]] std::size_t section_count() const;
    [[nodiscard]] std::optional<PhysicsRayHit> raycast(Vec3 start, Vec3 delta) const;
    // Sphere sweep includes camera clearance; desired/pivot are world positions.
    [[nodiscard]] Vec3 camera_sweep(Vec3 pivot, Vec3 desired, float radius = 0.22F) const;

  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    friend class CharacterMotor;
};

struct MotorInput {
    Vec3 direction{};         // World-space X/Z intent; length is clamped to one.
    bool jump_pressed{false}; // An edge, consumed once by the calling fixed loop.
};

class CharacterMotor {
  public:
    // Position is at the capsule's feet. Throws for invalid config/blocked spawn.
    CharacterMotor(PhysicsWorld &world, const MotorConfig &config, Vec3 feet);
    ~CharacterMotor();
    CharacterMotor(const CharacterMotor &) = delete;
    CharacterMotor &operator=(const CharacterMotor &) = delete;

    void fixed_step(const MotorInput &input, float dt = 1.0F / 120.0F);
    // Collision-safe reset: leaves all state unchanged if destination is blocked.
    [[nodiscard]] bool teleport(Vec3 feet);
    void add_impulse(Vec3 delta_velocity);
    [[nodiscard]] Vec3 position() const;
    [[nodiscard]] Vec3 velocity() const;
    [[nodiscard]] bool grounded() const;

  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace birch
