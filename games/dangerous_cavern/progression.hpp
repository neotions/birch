#pragma once

#include "birch/player_content.hpp"
#include "birch/ui_components.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace dangerous_cavern {
// Total earned XP remains the saved value. The curve is game data and never
// changes the meaning of an existing character payload.
// Levels 2 through 10 cost 166, 236, 340, 480, 660, 860, 1060, 1260 and
// 1460 XP respectively. The cumulative thresholds below are inclusive.
inline constexpr birch::AttributeRange experienceRange{0.F,10000000.F,0.F};
inline constexpr std::array levelThresholds{
    0.F,166.F,402.F,742.F,1222.F,1882.F,2742.F,3802.F,5062.F,6522.F
};
inline constexpr float levelTwoXp=levelThresholds[1];
static_assert(std::ranges::is_sorted(levelThresholds));

[[nodiscard]] inline birch::ui::ExperienceBarView progression(float xp) noexcept {
    xp=std::isfinite(xp) ? std::clamp(xp,experienceRange.minimum,experienceRange.maximum) : 0.F;
    const auto threshold=std::upper_bound(levelThresholds.begin(),levelThresholds.end(),xp);
    const auto level=static_cast<unsigned>(threshold-levelThresholds.begin());
    if (threshold==levelThresholds.end())
        return {levelThresholds.back(),levelThresholds[level-2U],levelThresholds.back(),level};
    return {xp,levelThresholds[level-1U],*threshold,level};
}

[[nodiscard]] inline constexpr float level_scale(unsigned level) noexcept {
    const auto bounded = std::clamp(level, 1U, static_cast<unsigned>(levelThresholds.size()));
    return static_cast<float>(100U + 10U * (bounded - 1U)) / 100.F;
}

[[nodiscard]] inline constexpr float level_maximum_health(birch::AttributeRange base, unsigned level) noexcept {
    return base.minimum + (base.maximum - base.minimum) * level_scale(level);
}

} // namespace dangerous_cavern
