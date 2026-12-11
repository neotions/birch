#pragma once

#include "disciplines.hpp"
#include "dungeon_rewards.hpp"

namespace dangerous_cavern {

inline constexpr std::string_view frozenLabel = "Frozen";
inline constexpr std::uint32_t freezeTicks = 2U * second;

[[nodiscard]] inline bool has_cavern_freeze(const birch::EntityRegistry &entities,
    birch::EntityHandle target, birch::GrowthTick now) {
    return std::ranges::any_of(entities.effects(target, now),
        [](const birch::EffectStatus &effect) { return effect.name == frozenLabel; });
}

[[nodiscard]] inline bool frozen(const birch::WorldPlay &play, birch::EntityHandle target) {
    return has_cavern_freeze(play.entities(), target, play.time());
}

inline void ice_wand_impact(birch::EntityRegistry &entities, birch::EntityHandle target,
                           birch::GrowthTick tick, std::uint64_t hitSerial) {
    // Dedicated stream: a changed hit-feedback roll cannot shift the
    // freeze result. One roll for the confirmed hit, none on a miss.
    std::uint64_t bits = (hitSerial + std::uint64_t{0x9e3779b97f4a7c15} + tick) ^
        ((static_cast<std::uint64_t>(target.generation) << 32U) | target.index);
    bits = (bits ^ (bits >> 30U)) * std::uint64_t{0xbf58476d1ce4e5b9};
    bits = (bits ^ (bits >> 27U)) * std::uint64_t{0x94d049bb133111eb};
    bits ^= bits >> 31U;
    if ((bits & 3U) || has_cavern_freeze(entities, target, tick))
        return;
    if (!entities.attribute(target, birch::Attribute::move, tick))
        (void)entities.attachAttribute(target, birch::Attribute::move, {0.F, 1.F, 1.F});
    (void)entities.applyEffect(target, {"cavern:frozen", std::string(frozenLabel),
        birch::Attribute::move, .25F, freezeTicks}, tick);
}

inline constexpr std::array dungeonWeaponVariants{
    birch_demo::DangerousWeaponVariant{birch_demo::DangerousItem::wand, 0, dungeonWeaponIds[0],
        "Ember Wand", "Ember Bolt", {1.F,.42F,.22F,1.F}, 1.25F, birch::PointLight{{},4.1F,{2.6F,.67F,.24F}}, nullptr, 1.F, 1.F, birch::SoundCue::gameAction3},
    birch_demo::DangerousWeaponVariant{birch_demo::DangerousItem::sword, 1, dungeonWeaponIds[1],
        "Gate Cleaver", "Cleaver Swing", {.94F,.71F,.36F,1.F}, 1.15F, {}, nullptr, 1.F, 1.12F},
    birch_demo::DangerousWeaponVariant{birch_demo::DangerousItem::bow, 8, dungeonWeaponIds[2],
        "Ravine Longbow", "Draw Longbow", {.69F,.80F,.42F,1.F}, 1.10F, {}, nullptr, 1.24F, 1.30F},
    birch_demo::DangerousWeaponVariant{birch_demo::DangerousItem::wand, 9, dungeonWeaponIds[3],
        "Ice Wand", "Ice Bolt", {.29F,.69F,1.F,1.F}, 1.F,
        birch::PointLight{{},4.1F,{.35F,1.16F,2.6F}}, ice_wand_impact, 1.F, 1.F, birch::SoundCue::gameAction2}
};

inline constexpr std::array devAbilityIds{
    std::string_view{"cavern:test_flaming_arrow"}, std::string_view{"cavern:test_flux_ward"},
    std::string_view{"cavern:test_keen_strike"}
};
inline constexpr std::array devAbilityNames{
    std::string_view{"Flaming Arrow Kit"}, std::string_view{"Flux Ward Kit"},
    std::string_view{"Keen Strike Kit"}
};

// Definitions are registered into either travel target. Only test mode
// grants kits, and each item use goes through the regular WorldPlay gate.
inline void install_dev_ability_items(birch::WorldPlay &play, DisciplineActions &actions) {
    const auto schema = birch::ItemAttributeSchema::create({
        birch::ItemAttributeSpec::boolean({0}, "cavern:dev_item", true)
    });
    for (std::size_t i = 0; i < devAbilityIds.size(); ++i) {
        birch::WorldItemDefinition item{.id=std::string(devAbilityIds[i]), .name=std::string(devAbilityNames[i]),
            .schema=schema, .emitter={}, .pickupColor=disciplineSpecs[i].resourceInk};
        item.action = [](birch::ItemInstanceAttributes &, birch::WorldItemAction action) noexcept {
            return action == birch::WorldItemAction::primary;
        };
        if (!play.register_world_item(std::move(item)))
            throw std::logic_error("Could not install Cavern test kit");
    }
    actions.enable_dev_items(devAbilityIds);
}

} // namespace dangerous_cavern
