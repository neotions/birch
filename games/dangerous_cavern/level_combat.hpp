#pragma once

#include "progression.hpp"
#include "../shared/dangerous/dangerous_items.hpp"

namespace dangerous_cavern {

[[nodiscard]] inline unsigned combat_level(const birch::WorldPlay &play, birch::EntityHandle actor) noexcept {
    const auto xp = play.entities().attribute(actor, birch::Attribute::experience,
                                              play.time()).value_or(0.F);
    return progression(xp).level;
}

[[nodiscard]] inline unsigned combat_level(const birch::WorldPlay &play) noexcept {
    return combat_level(play, play.player_handle());
}

[[nodiscard]] inline float combat_scale(const birch::WorldPlay &play) noexcept {
    return level_scale(combat_level(play));
}

[[nodiscard]] inline bool sync_level_health(birch::WorldPlay &play, birch::EntityHandle actor,
                                            birch::AttributeRange classBaseline) {
    const auto maximum = level_maximum_health(classBaseline, combat_level(play, actor));
    const auto range = play.entities().attributeRange(actor, birch::Attribute::health);
    return range && (maximum == range->maximum || play.set_actor_maximum_health(actor, maximum));
}

[[nodiscard]] inline bool sync_level_health(birch::WorldPlay &play, birch::AttributeRange classBaseline) {
    return sync_level_health(play, play.player_handle(), classBaseline);
}

// Direct weapon damage samples the level at action commit. Periodic status
// damage keeps its authored amount so refreshes retain the existing pulse
// phase and always use the same non-stacking effect definition.
[[nodiscard]] inline birch_demo::DangerousItems::AttackModifier
scale_weapon_attack(const birch::WorldPlay &play, birch::EntityHandle actor, birch_demo::DangerousItem kind,
                    birch_demo::DangerousItems::AttackModifier attack = {}) {
    using birch_demo::DangerousItem;
    if (kind != DangerousItem::wand && kind != DangerousItem::bow && kind != DangerousItem::sword)
        return attack;
    const auto scale = level_scale(combat_level(play, actor));
    attack.damageScale *= scale;
    return attack;
}

[[nodiscard]] inline birch_demo::DangerousItems::AttackModifier
scale_weapon_attack(const birch::WorldPlay &play, birch_demo::DangerousItem kind,
                    birch_demo::DangerousItems::AttackModifier attack = {}) {
    return scale_weapon_attack(play, play.player_handle(), kind, std::move(attack));
}

} // namespace dangerous_cavern
