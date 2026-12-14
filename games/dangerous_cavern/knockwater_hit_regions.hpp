#pragma once

#include "creelback_pose.hpp"
#include "../shared/dangerous/dangerous_encounters.hpp"

namespace dangerous_cavern::knockwater {

// Birch's terrain ray accepts up to 32 metres. A longbow can cross 39 m
// in short projectile steps, so an alerted hunter needs both halves of
// that sightline. Report a hit or missing cell from the original origin.
inline birch::RayQuery sightline(const birch::ColumnRuntime &terrain, Vec3 from, Vec3 to) {
    const auto delta = to - from;
    const float distance = length(delta);
    if (distance < .001F)
        return {};
    const auto heading = delta / distance;
    if (distance <= 32.F)
        return terrain.solid_ray(from, heading, distance);
    const float half = distance * .5F;
    const auto firstLeg = terrain.solid_ray(from, heading, half);
    if (firstLeg.status != birch::QueryStatus::complete || firstLeg.hit || firstLeg.outsideWorld)
        return firstLeg;
    auto lastLeg = terrain.solid_ray(from + heading * half, heading, half);
    if (lastLeg.hit)
        lastLeg.hit->distance += half;
    if (lastLeg.firstUnproved)
        *lastLeg.firstUnproved += half;
    return lastLeg;
}

// Both the authoritative simulation and the client reticle use the animated rig.
inline void append_hit_regions(std::vector<birch::HitBox> &boxes, EntityHandle actor, Species kind,
                               Vec3 feet, Vec3 facing, std::uint8_t action, float progress) {
    const auto up = [](float y) { return Vec3{0,y,0}; };
    const Vec3 right{-facing.z, 0, facing.x};
    const auto zone = [&](unsigned region, Vec3 offset, Vec3 half,
                          bool blocker = false) {
        const auto p = feet + offset;
        boxes.push_back({actor, region, {p - half, p + half}, {}, blocker});
    };
    switch (kind) {
    case Species::shade:
        boxes.push_back(birch_demo::shade_hit_box(actor, feet));
        break;
    case Species::skipper:
        zone(0, up(.48F), {.47F, .43F, .47F});
        zone(1, facing * .56F + up(.57F), {.29F, .25F, .29F});
        break;
    case Species::creelback: {
        const CreelbackPose pose{action, progress};
        const float yaw = std::atan2(facing.z, facing.x);
        const auto part = [&](unsigned region, Vec3 local, Vec3 size, bool armor) {
            const auto p =
                feet + facing * local.x + right * local.z + up(local.y);
            const auto half = size * .5F;
            boxes.push_back({actor, region, {p - half, p + half}, {}, armor, yaw});
        };
        part(0, pose.shell(), pose.shellSize, false);
        part(1, pose.basket(), pose.basketSize, true);
        part(1, pose.rim(), {1.F, .11F, 1.15F}, true);
        for (const float sign : {-1.F, 1.F}) {
            part(2, pose.claw(sign), pose.clawSize, false);
            part(2, pose.claw(sign) + pose.tip, pose.tipSize, false);
            part(3, {.61F, .69F, sign * .51F}, {.14F, .18F, .14F}, false);
        }
        break;
    }
    case Species::knock:
        zone(0, up(.77F), {1.24F, .73F, 1.24F});
        zone(1, facing * 1.19F + up(.85F), {.66F, .51F, .66F});
        if (action != recover && action != loadBolt)
            zone(2, facing * 1.31F + up(1.27F), {.76F, .43F, .76F}, true);
        break;
    case Species::hart: {
        const bool down =
            action == rush || action == recover || action == loadRush;
        zone(0, up(1.64F), {.91F, .65F, .91F});
        for (float sign : {-1.F, 1.F}) {
            zone(1, facing * (sign * .79F) + up(.69F), {.38F, .69F, .43F});
            zone(2,
                 facing * 1.55F + right * (.53F * sign) +
                     up(down ? 1.82F : 3.47F),
                 {.30F, .42F, .37F}, true);
        }
        zone(3, facing * 1.35F + up(down ? 1.15F : 2.77F), {.52F, .45F, .52F});
        break;
    }
    case Species::echo:
        break;
    }
}

} // namespace dangerous_cavern::knockwater
