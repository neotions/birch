#pragma once

#include "knockwater_enemy_data.hpp"

#include <cmath>

namespace dangerous_cavern::knockwater {

// Local +X is forward. The same pose drives the rendered body, aim regions,
// and physical reach of the Hart's charge and sweep.
struct HartPose {
    static constexpr Vec3 torsoSize{2.05F, .89F, .89F}, hindSize{.81F, 1.11F, .96F},
        chestSize{.86F, 1.18F, 1.04F}, ridgeSize{1.55F, .14F, .72F}, headSize{.66F, .69F, .61F},
        muzzleSize{.42F, .34F, .41F}, noseSize{.115F, .19F, .35F};
    static constexpr Vec3 muzzleOffset{.40F, -.14F, 0.F}, noseOffset{.62F, -.13F, 0.F};
    float lowered{}, back{};
    Vec3 head{};

    HartPose(unsigned action, float progress, float step, float time) {
        const float load =
            action == loadRush || action == loadSweep || action == loadBolt ? progress : 0.F;
        const float swing = action == sweep ? std::sin(progress * 3.14159F) : 0.F;
        lowered = action == loadRush  ? load
                  : action == rush    ? 1.F
                  : action == sweep   ? .85F * swing
                  : action == recover ? 1.F - progress * progress
                                      : 0.F;
        const float lift = .08F * std::abs(step) + .044F * std::sin(time * 2.7F);
        back = 1.7F + lift - .15F * lowered;
        head = {1.27F + .39F * lowered, 2.79F + lift - 1.53F * lowered, load * .23F - swing * .63F};
    }

    static HartPose sample(unsigned action, float progress, float time) {
        const float stride = action == rush     ? time * 16.F
                             : action == pursue ? time * 11.F
                                                : time * 5.5F;
        const float motion = action == rush || action == pursue ? 1.F : action == prowl ? .4F : 0.F;
        return {action, progress, std::sin(stride) * motion, time};
    }

    Vec3 antler(float x, float y, float z) const noexcept {
        const auto angle = -lowered * 1.08F;
        return head + Vec3{x * std::cos(angle) - y * std::sin(angle),
                           x * std::sin(angle) + y * std::cos(angle), z};
    }

    struct AntlerLink {
        Vec3 from, to;
        float width;
    };
    std::array<AntlerLink, 4> antlers(float side) const noexcept {
        const auto stem = antler(-.05F, .18F, .13F * side);
        const auto fork = antler(-.13F, .57F, .40F * side);
        const auto beam = antler(-.16F, .83F, .86F * side);
        return {{
            {stem, fork, .165F},
            {fork, beam, .15F},
            {beam, antler(-.17F, 1.17F, .91F * side), .115F},
            {fork, antler(.11F, .99F, .54F * side), .10F},
        }};
    }

    std::array<Vec3, 4> leg(float x, float side, float step, float stride,
                            float motion) const noexcept {
        const float gait = x * side < 0.F ? 1.F : -1.F;
        const float walk = gait * step;
        const float rise = std::max(0.F, gait * std::cos(stride)) * motion;
        return {{
            {x, back - .03F, side * .29F},
            {x + (x < 0.F ? .24F : -.14F) + walk * .24F, .97F + rise * .2F, side * .32F},
            {x + (x < 0.F ? -.19F : .01F) + walk * .4F, .47F + rise * .29F, side * .33F},
            {x + walk * .57F, .1F + rise * .4F, side * .33F},
        }};
    }
};

inline bool hart_overlaps_player(Vec3 center, Vec3 half, Vec3 feet) noexcept {
    if (center.y + half.y < feet.y || center.y - half.y > feet.y + 1.74F)
        return false;
    const float x = std::max(0.F, std::abs(center.x - feet.x) - half.x);
    const float z = std::max(0.F, std::abs(center.z - feet.z) - half.z);
    return x * x + z * z <= .32F * .32F;
}

inline std::optional<Vec3> hart_contact(const HartPose &pose, bool charging, Vec3 feet) {
    const auto head = pose.head;
    if (hart_overlaps_player(head + pose.muzzleOffset, pose.muzzleSize * .5F, feet))
        return head + pose.muzzleOffset;
    if (!charging)
        return {};
    if (hart_overlaps_player(head, pose.headSize * .5F, feet))
        return head;
    // A raised branch passes over the capsule. Check the lowered beams
    // independently, including the space between them as a possible miss.
    for (const float side : {-1.F, 1.F}) {
        for (const auto &link : pose.antlers(side)) {
            const auto segment = link.to - link.from;
            const auto middle = feet + Vec3{0.F, .87F, 0.F};
            const float along =
                std::clamp(dot(middle - link.from, segment) / lengthSquared(segment), 0.F, 1.F);
            const auto at = link.from + segment * along;
            const float radius = link.width * .55F;
            if (hart_overlaps_player(at, {radius, radius, radius}, feet))
                return at;
        }
    }
    return {};
}

} // namespace dangerous_cavern::knockwater
