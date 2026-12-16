#pragma once

#include "combat_target.hpp"
#include "creelback_pose.hpp"
#include "hart_pose.hpp"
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
                               Vec3 feet, Vec3 facing, std::uint8_t action, float progress, float time = 0.F) {
    const auto up = [](float y) { return Vec3{0,y,0}; };
    const Vec3 right{-facing.z, 0, facing.x};
    const auto zone = [&](unsigned region, Vec3 offset, Vec3 half,
                          bool blocker = false) {
        const auto p = feet + offset;
        boxes.push_back(combat_target({actor, region, {p - half, p + half}, {}, blocker}));
    };
    switch (kind) {
    case Species::shade:
        boxes.push_back(combat_target(birch_demo::shade_hit_box(actor, feet)));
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
            boxes.push_back(combat_target({actor, region, {p - half, p + half}, {}, armor, yaw}));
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
        const auto pose = HartPose::sample(action, progress, time);
        const float yaw = std::atan2(facing.z, facing.x);
        const auto part = [&](unsigned region, Vec3 local, Vec3 size, bool armor = false) {
            const auto p = feet + facing * local.x + up(local.y) + right * local.z;
            const auto half = size * .5F;
            boxes.push_back(combat_target({actor, region, {p - half, p + half}, {}, armor, yaw}));
        };
        // Subdivide diagonal links so an empty gap between them remains a miss.
        const auto link = [&](unsigned region, Vec3 from, Vec3 to, float width, bool armor) {
            const auto delta = to - from;
            const auto segments = static_cast<unsigned>(std::ceil(length(delta) / .19F));
            const auto size = Vec3{width, width, width} +
                Vec3{std::abs(delta.x), std::abs(delta.y), std::abs(delta.z)} / static_cast<float>(segments);
            for (unsigned i = 0; i < segments; ++i)
                part(region, from + delta * ((static_cast<float>(i) + .5F) / segments), size, armor);
        };
        part(0, up(pose.back), pose.torsoSize);
        part(0, {-.78F, pose.back, 0.F}, pose.hindSize);
        part(0, {.79F, pose.back + .07F, 0.F}, pose.chestSize);
        part(0, {.02F, pose.back + .47F, 0.F}, pose.ridgeSize);
        link(0, {.84F, pose.back + .29F, 0.F}, pose.head, .59F, false);
        part(3, pose.head, pose.headSize);
        part(3, pose.head + pose.muzzleOffset, pose.muzzleSize);
        part(3, pose.head + pose.noseOffset, pose.noseSize);
        const float stride = action == rush ? time * 16.F : action == pursue ? time * 11.F : time * 5.5F;
        const float motion = action == rush || action == pursue ? 1.F : action == prowl ? .4F : 0.F;
        for (float side : {-1.F, 1.F}) {
            for (const auto &branch : pose.antlers(side))
                link(2, branch.from, branch.to, branch.width, true);
            for (float x : {-.78F, .78F}) {
                const auto [shoulder, knee, hock, foot] = pose.leg(x, side, std::sin(stride) * motion, stride, motion);
                link(1, shoulder, knee, .32F, false);
                link(1, knee, hock, .195F, false);
                link(1, hock, foot, .14F, false);
                part(1, foot, {.23F, .16F, .21F});
            }
        }
        const auto beam = pose.antlers(1.F)[1].to;
        const auto crown = pose.antler(-.14F, 1.17F, 1.32F);
        const auto trunk = pose.antler(-.06F, 1.52F, 1.37F);
        link(2, beam, crown, .165F, true);
        link(2, crown, trunk, .145F, true);
        for (const float twig : {-1.F, 0.F, 1.F}) {
            const auto base = pose.antler(-.16F - twig * .31F, 1.79F - .13F * twig * twig, 1.35F + twig * .57F);
            const auto top = pose.antler(-.16F - twig * .31F, 2.06F - .13F * twig * twig, 1.35F + twig * .70F);
            link(2, trunk, base, .103F, true);
            link(2, base, top, .092F, true);
        }
        break;
    }
    case Species::echo:
        break;
    }
}

} // namespace dangerous_cavern::knockwater
