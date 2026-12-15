#pragma once

#include "level_combat.hpp"
#include "provisions.hpp"
#include "birch/ui_components.hpp"

#include <cstdio>

namespace dangerous_cavern {

struct HeldItemStats {
    std::string_view name;
    std::array<birch::ui::HeldItemStat, 3> rows{};
    std::size_t count{};

    [[nodiscard]] std::span<const birch::ui::HeldItemStat> view() const noexcept {
        return std::span{rows}.first(count);
    }
};

// One stat formatter for the equipped item's live or replicated attributes.
[[nodiscard]] inline std::optional<HeldItemStats>
held_item_stats(std::string_view name, birch_demo::DangerousItem kind,
                const birch_demo::DangerousWeaponVariant *variant, float levelScale, bool boosted,
                bool feasting, float swordDamageScale, float bowDamageScale, bool flame,
                std::optional<birch::ui::HeldItemRange> servings) {
    using namespace birch_demo;
    using namespace birch_demo::dangerous_item_detail;
    HeldItemStats stats{name};
    const auto add = [&](std::string_view label, std::string value,
                         std::optional<birch::ui::HeldItemRange> range = {}) {
        stats.rows.at(stats.count++) = {label, std::move(value), range};
    };
    const auto number = [&add](std::string_view label, double value, const char *unit, int decimals = 0) {
        char out[32]{};
        std::snprintf(out, sizeof(out), "%.*f%s", decimals, value, unit);
        add(label, out);
    };
    const auto damage = [&](float base) {
        const auto value = base * levelScale * (variant ? variant->damageScale : 1.F) *
            (boosted ? damageBoostMultiplier : 1.F) *
            (feasting ? Rewards::supperDamage : 1.F);
        number("Damage", value, "", std::abs(value - std::round(value)) < .001F ? 0 : 1);
    };
    const auto cast = [&](std::string_view label, birch::GrowthTick ticks) {
        number(label, 1000.0 * static_cast<double>(ticks) / birch::kWorldTicksPerSecond, " ms");
    };
    switch (kind) {
    case DangerousItem::wand:
        damage(wandBaseDamage);
        cast("Cast time", wandCastTicks);
        if (variant && variant->onDamage)
            add("On hit", "25% freeze / 2 s");
        else
            number("Range", wandBoltRange * (variant ? variant->rangeScale : 1.F), " m");
        break;
    case DangerousItem::bow:
        damage(bowBaseDamage * bowDamageScale);
        cast("Draw time", variant ? variant->bowDrawTicks : bowDrawTicks);
        if (variant)
            number("Range", wandBoltRange * variant->rangeScale, " m");
        break;
    case DangerousItem::sword:
        damage(swordBaseDamage * swordDamageScale);
        number("Reach", swordReach * (variant ? variant->rangeScale : 1.F), " m", 2);
        cast("Swing cycle", variant && variant->sweepingSlash ? scimitarCycleTicks : swordCycleTicks);
        break;
    case DangerousItem::torch:
        add("Flame", flame ? "Lit" : "Unlit");
        number("Light radius", torchRadius, " m");
        break;
    case DangerousItem::healingPotion:
    case DangerousItem::damagePotion:
        if (kind == DangerousItem::healingPotion) {
            number("Restores", potionHealing, " HP");
        } else {
            number("Damage bonus", 100.0 * (damageBoostMultiplier - 1.0), "%");
            number("Duration", static_cast<double>(damageBoostSeconds), " s");
        }
        if (servings) {
            add("Servings", std::to_string(static_cast<int>(servings->current)) + " / " +
                            std::to_string(static_cast<int>(servings->maximum)), servings);
        }
        break;
    }
    return stats;
}

[[nodiscard]] inline std::optional<HeldItemStats>
held_item_stats(const birch::WorldPlay &play, const birch_demo::DangerousItems &items,
                std::size_t selectedSlot, float swordDamageScale = 1.F, bool feasting = false,
                float bowDamageScale = 1.F) {
    using namespace birch_demo::dangerous_item_detail;
    const auto kind = items.slot_kind(selectedSlot);
    const auto owned = items.request_for_slot(play, selectedSlot);
    if (!kind || !owned || play.player_dead() || owned->item != play.equipped_world_item())
        return {};
    const auto *attributes = play.world_item_attributes(owned->item);
    if (!attributes)
        return {};
    std::optional<birch::ui::HeldItemRange> servings;
    if (const auto scalar = attributes->scalar_range(serving))
        servings = birch::ui::HeldItemRange{static_cast<float>(scalar->current),
            static_cast<float>(scalar->minimum), static_cast<float>(scalar->maximum)};
    return held_item_stats(items.slot_name(selectedSlot), *kind, items.slot_variant(selectedSlot), combat_scale(play),
        items.damage_boost_seconds(play) > 0.F, feasting, swordDamageScale, bowDamageScale,
        attributes->effective<bool>(lit).value_or(false), servings);
}

} // namespace dangerous_cavern
