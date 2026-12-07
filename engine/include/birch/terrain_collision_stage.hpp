#pragma once

#include "birch/physics.hpp"

namespace birch {

// Owner-thread transaction over exact terrain colliders. The PhysicsWorld must outlive
// the stage. Prepared shapes own Jolt body slots, but are absent from collision queries.
// A failed/cancelled batch never removes the previous supporting surface.
class TerrainCollisionStage {
  public:
    TerrainCollisionStage(PhysicsWorld &world, std::size_t stagedShapeByteLimit,
                          std::size_t maxSections = 128);
    ~TerrainCollisionStage();
    TerrainCollisionStage(const TerrainCollisionStage &) = delete;
    TerrainCollisionStage &operator=(const TerrainCollisionStage &) = delete;

    // Empty triangle lists explicitly remove a section. Stale revisions return false;
    // invalid meshes, duplicate sections and capacity failures throw. Either poisons
    // the whole stage. Budget covers staged shape payload, not old live shapes or
    // Jolt's transient triangle-builder scratch (bounded independently per mesh).
    bool prepare(const SectionMesh &mesh);
    bool prepare(SectionCoord section, const SectionMesh &mesh);
    bool remove(SectionCoord section, std::uint64_t newRevision);
    [[nodiscard]] std::size_t staged_bytes() const noexcept;

    // Call between simulation ticks, AFTER rechecking mount, exact terrain/halo stamps
    // and live actor occupancy. This stage guards collider replacements, not gameplay
    // occupancy. No callback, draw, physics step or yielding is allowed within adopt.
    // A touched collider changed since prepare: false, and no part was adopted.
    bool adopt();

  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace birch