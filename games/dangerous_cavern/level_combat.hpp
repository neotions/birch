#pragma once

#include "progression.hpp"
#include "../shared/dangerous/dangerous_items.hpp"

namespace dangerous_cavern {

[[nodiscard]] inline unsigned combat_level(const birch::WorldPlay &play) noexcept {
    const auto xp = play.entities().attribute(play.player_handle(), birch::Attribute::experience,
                                              play.time()).value_or(0.F);
    return progression(xp).level;
}

[[nodiscard]] inline float combat_scale(const birch::WorldPlay &play) noexcept {
    return level_scale(combat_level(play));
}

[[nodiscard]] inline bool sync_level_health(birch::WorldPlay &play, birch::AttributeRange classBaseline) {
    const auto maximum = level_maximum_health(classBaseline, combat_level(play));
    return maximum == play.maximum_health() || play.set_player_maximum_health(maximum);
}

// Direct weapon damage samples the level at action commit. Periodic status
// damage keeps its authored amount so refreshes retain the existing pulse
// phase and always use the same non-stacking effect definition.
[[nodiscard]] inline birch_demo::DangerousItems::AttackModifier
scale_weapon_attack(const birch::WorldPlay &play, birch_demo::DangerousItem kind,
                    birch_demo::DangerousItems::AttackModifier attack = {}) {
    using birch_demo::DangerousItem;
    if (kind != DangerousItem::wand && kind != DangerousItem::bow && kind != DangerousItem::sword)
        return attack;
    const auto scale = combat_scale(play);
    attack.damageScale *= scale;
    return attack;
}

} // namespace dangerous_cavern
