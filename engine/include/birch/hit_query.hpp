#pragma once
#include "birch/entities.hpp"
#include "birch/world.hpp"

#include <span>

namespace birch {

enum class HitStatus { clear, target, blocked, unavailable, outside, invalid };
enum class HitTime { snapshot, interval };

struct HitBox {
    EntityHandle entity;
    unsigned region{};
    Aabb start;
    Vec3 translation{};
    bool blocker{};
    // Optional fixed yaw about the centre of start, in radians (+X toward +Z).
    // Translation remains in world space for interval queries.
    float yaw{};
};

struct PointHit {
    HitStatus status{HitStatus::clear};
    float fraction{1.F};
    Vec3 point{};
    std::optional<EntityHandle> entity;
    unsigned region{};
    std::optional<RayHit> voxel;
};

// 'terrain' describes the same segment, measured along its length in metres.
// Eligible proxies are supplied by the mounted world; neither rendering bounds
// nor the locomotion collider implicitly register as a scoring region.
[[nodiscard]] PointHit cast_point(Vec3 start, Vec3 end, HitTime time, const RayQuery &terrain,
                                  std::span<const HitBox> boxes,
                                  std::span<const EntityHandle> exclude = {}) noexcept;

} // namespace birch
