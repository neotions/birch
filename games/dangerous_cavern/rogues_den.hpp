#pragma once

#include "world.hpp"
#include "birch/content.hpp"
#include "birch/world_play.hpp"

namespace dangerous_cavern::den_combat {
inline bool inside(birch::Vec3 feet) {
    const auto delta = feet - den_waypoints().back();
    constexpr float radius = 23.F * birch::kWorldVoxelSize;
    return delta.y >= -.2F && delta.y <= 2.F &&
           delta.x * delta.x + delta.z * delta.z < radius * radius;
}

inline auto participant(const birch::WorldPlay &world, birch::EntityHandle actor) {
    auto pose = world.actor_motion(actor);
    if (pose && (world.entity_dead(actor) || !inside(pose->motor.feet))) pose.reset();
    return pose;
}

inline void append_opponents(const birch::WorldPlay &world, birch::EntityHandle attacker,
                             std::span<const birch::EntityHandle> active, std::vector<birch::HitBox> &boxes) {
    if (std::find(active.begin(), active.end(), attacker) == active.end() ||
        !participant(world, attacker)) return;
    for (const auto other : active) {
        if (other == attacker) continue;
        const auto pose = participant(world, other);
        if (!pose) continue;
        const auto feet = pose->motor.feet;
        constexpr birch::MotorConfig body{};
        const float height = pose->motor.lowered ? birch::SlideConfig{}.height : body.standing_height;
        boxes.push_back({other, 0, {feet - birch::Vec3{body.radius, 0, body.radius},
                                    feet + birch::Vec3{body.radius, height, body.radius}}});
    }
}
} // namespace dangerous_cavern::den_combat
