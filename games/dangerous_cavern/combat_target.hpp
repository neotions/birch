#pragma once

#include "birch/hit_query.hpp"

namespace dangerous_cavern {

// Apply once to enemy scoring regions shared by player attacks and aim
// feedback. Keep the rig's pivot, motion and armor at their authored values.
[[nodiscard]] inline birch::HitBox combat_target(birch::HitBox box) noexcept {
    if (!box.blocker) {
        constexpr float scale = 1.25F;
        const auto padding = (box.start.max - box.start.min) * ((scale - 1.F) * .5F);
        box.start.min = box.start.min - padding;
        box.start.max = box.start.max + padding;
    }
    return box;
}

} // namespace dangerous_cavern
