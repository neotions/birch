#pragma once

#include "knockwater_enemy_data.hpp"

#include <algorithm>
#include <cmath>
#include <optional>

namespace dangerous_cavern::knockwater {

// Shared local coordinates, with +X facing forward. The fixed-tick director
// and interpolated rig both derive positions from the same action progress.
struct CreelbackPose {
    static constexpr unsigned sweepTicks = 28;
    static constexpr float height = .45F;
    static constexpr Vec3 shellSize{1.28F, .54F, 1.18F};
    static constexpr Vec3 basketSize{.83F, .78F, .99F};
    static constexpr Vec3 clawSize{.47F, .38F, .32F};
    static constexpr Vec3 tipSize{.36F, .14F, .16F};
    static constexpr Vec3 tip{.28F, .18F, 0};
    float reach{}, load{}, basketX{};

    CreelbackPose(unsigned action, float progress)
        : reach(action == sweep ? std::sin(progress * 3.14159265F) : 0.F),
          load(action == loadSweep ? progress
               : action == sweep   ? std::max(0.F, 1.F - progress * 4.F)
                                   : 0.F),
          basketX(action == recover ? -.46F : .40F) {}

    Vec3 claw(float sign) const {
        return {.96F + 1.2F * reach, height + .94F * load + .12F,
                sign * (.85F + .32F * load - .66F * reach)};
    }
    static Vec3 socket(float sign) {
        return {.41F, height, sign * .44F};
    }
    static Vec3 shell() {
        return {0, height, 0};
    }
    Vec3 basket() const {
        return {basketX, height + .53F, 0};
    }
    Vec3 rim() const {
        return {basketX, height + .97F, 0};
    }
};

// Sweep both parts of each pincer and the short forearms over the tick.
// Restrict contact to player height, then test the rounded player footprint.
// Return the contact point so the director can check for intervening rock.
inline std::optional<Vec3> creelback_contact(Vec3 victim, float previous, float progress) {
    const CreelbackPose before{sweep, previous}, now{sweep, progress};
    const auto touches = [victim](Vec3 p, Vec3 q, Vec3 size) -> std::optional<Vec3> {
        const Vec3 d = q - p;
        const float t =
            std::clamp(dot(victim - p, d) / std::max(.000001F, lengthSquared(d)), 0.F, 1.F);
        const Vec3 center = p + d * t;
        const Vec3 half = size * .5F;
        if (center.y + half.y < victim.y || center.y - half.y > victim.y + 1.74F)
            return {};
        const auto delta = victim - center;
        const float dx = std::max(0.F, std::abs(delta.x) - half.x);
        const float dz = std::max(0.F, std::abs(delta.z) - half.z);
        if (dx * dx + dz * dz > .32F * .32F)
            return {};
        return center;
    };
    for (const float side : {-1.F, 1.F}) {
        const auto a = before.claw(side), b = now.claw(side);
        if (const auto tip = touches(a + before.tip, b + now.tip, now.tipSize))
            return tip;
        if (const auto palm = touches(a, b, now.clawSize))
            return palm;
        for (const float f : {0.F, .25F, .5F, .75F}) {
            const auto root = now.socket(side);
            if (const auto arm = touches(lerp(root, a, f), lerp(root, b, f), {.24F, .24F, .24F}))
                return arm;
        }
    }
    return {};
}
} // namespace dangerous_cavern::knockwater
