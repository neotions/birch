#pragma once

#include "class_equipment_specs.hpp"
#include "item_portraits.hpp"
#include "progression.hpp"
#include "provisions.hpp"

#include <cstdio>

namespace dangerous_cavern {

// One presentation snapshot for a local character or the private owner view.
// Absence of a potion timer means the host did not report it.
struct FieldStats {
    float xp{}, health{}, maximum{};
    std::optional<birch::AbilityResource> resource;
    AbilityView ability{};
    std::uint64_t equipmentCooldown{}, serverSeconds{};
    std::string_view abilityKey{"R"};
    std::optional<unsigned> heldSlot;
    std::optional<float> boostSeconds;

    [[nodiscard]] static std::optional<unsigned> slot(std::string_view id) {
        if (id==magicWand.id) return 0U;
        for (const auto &w:dungeonWeaponVariants)
            if (id==w.id) return static_cast<unsigned>(w.slot);
        for (unsigned i=0;i<birch_demo::dangerousItemSpecs.size();++i)
            if (id==birch_demo::dangerousItemSpecs[i].id) return i+2U;
        return {};
    }
    [[nodiscard]] std::uint64_t now() const { return serverSeconds ? serverSeconds : reward_time(); }
    [[nodiscard]] static std::string number(float value) {
        char out[32]{};
        std::snprintf(out,sizeof(out),std::abs(value-std::round(value))<.001F ? "%.0f" : "%.1f",
                      static_cast<double>(value));
        return out;
    }
    [[nodiscard]] static std::string clock(std::uint64_t seconds) {
        return std::to_string(seconds/60)+(seconds%60<10?":0":":")+std::to_string(seconds%60);
    }
    [[nodiscard]] static std::string cooldown(std::uint64_t ticks) {
        return ticks ? std::to_string((ticks+second-1)/second)+" s" : "Ready";
    }
    [[nodiscard]] std::string ability_status(Discipline discipline) const {
        const auto &spec=discipline_spec(discipline);
        if (ability_armed(ability)) return "Armed";
        if (ability.cooldownRemaining) return cooldown(ability.cooldownRemaining);
        if (resource && resource->current < spec.cost)
            return "Need "+std::to_string(spec.cost)+" "+std::string(spec.resourceName);
        return "Ready";
    }
    [[nodiscard]] std::string damage(unsigned slotId, const Rewards &saved, bool magic) const {
        using namespace birch_demo::dangerous_item_detail;
        if (slotId==0 && magic) return "Teleport";
        const auto variant=std::ranges::find(dungeonWeaponVariants,slotId,&birch_demo::DangerousWeaponVariant::slot);
        const auto kind=variant==dungeonWeaponVariants.end()?static_cast<birch_demo::DangerousItem>(slotId-2):variant->base;
        const auto base=kind==birch_demo::DangerousItem::wand?wandBaseDamage:
            kind==birch_demo::DangerousItem::sword?swordBaseDamage:kind==birch_demo::DangerousItem::bow?bowBaseDamage:0.F;
        if (!base) return {};
        const auto weapon=base*(variant==dungeonWeaponVariants.end()?1.F:variant->damageScale);
        const auto total=weapon*level_scale(progression(xp).level)*(saved.feasting(now())?Rewards::supperDamage:1.F)*
            (boostSeconds.value_or(0)>0?damageBoostMultiplier:1.F);
        return number(weapon)+" base   /   "+number(total)+(boostSeconds?" damage":" before potions");
    }
};
} // namespace dangerous_cavern
