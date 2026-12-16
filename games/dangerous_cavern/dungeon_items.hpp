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

inline bool actions_inhibited(const birch::WorldPlay &play, birch::EntityHandle target) {
    return std::ranges::any_of(play.entities().effects(target, play.time()), [](const auto &effect) {
        return effect.name == frozenLabel || effect.name == wardStunLabel;
    });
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

inline constexpr std::array strangeSet{
    birch_demo::HeldAppearance{birch_demo::DangerousItem::sword, "Strange Sword", birch_demo::HeldSilhouette::splitStone},
    birch_demo::HeldAppearance{birch_demo::DangerousItem::bow, "Strange Bow", birch_demo::HeldSilhouette::splitStone},
    birch_demo::HeldAppearance{birch_demo::DangerousItem::wand, "Strange Wand", birch_demo::HeldSilhouette::splitStone}
};
inline constexpr const birch_demo::HeldAppearance *strange_look(std::size_t slot) {
    for (const auto &look : strangeSet)
        if (slot == birch_demo::firstDangerousItemSlot + static_cast<std::size_t>(look.item))
            return &look;
    return nullptr;
}

inline constexpr std::array dungeonWeaponVariants{
    birch_demo::DangerousWeaponVariant{birch_demo::DangerousItem::wand, 0, dungeonWeaponIds[0],
        "Ember Wand", "Ember Bolt", {1.F,.42F,.22F,1.F}, 1.25F, birch::PointLight{{},4.1F,{2.6F,.67F,.24F}}, nullptr, 1.F, 1.F, birch::SoundCue::gameAction3},
    birch_demo::DangerousWeaponVariant{
        .base = birch_demo::DangerousItem::sword, .slot = 1, .id = dungeonWeaponIds[1],
        .name = "Scimitar", .castLabel = "Scimitar Slash", .accent = {.94F,.71F,.36F,1.F},
        .damageScale = 1.15F, .rangeScale = 1.12F,
        .silhouette = birch_demo::HeldSilhouette::scimitar, .sweepingSlash = true},
    birch_demo::DangerousWeaponVariant{
        .base = birch_demo::DangerousItem::bow, .slot = 8, .id = dungeonWeaponIds[2],
        .name = "Longbow", .castLabel = "Draw Longbow", .accent = {.69F,.80F,.42F,1.F},
        .damageScale = 1.5F, .speedScale = 1.5F, .rangeScale = 1.30F,
        .silhouette = birch_demo::HeldSilhouette::longbow, .bowDrawTicks = 72},
    birch_demo::DangerousWeaponVariant{birch_demo::DangerousItem::wand, 9, dungeonWeaponIds[3],
        "Ice Wand", "Ice Bolt", {.29F,.69F,1.F,1.F}, 1.F,
        birch::PointLight{{},4.1F,{.35F,1.16F,2.6F}}, ice_wand_impact, 1.F, 1.F, birch::SoundCue::gameAction2}
};

// Slot zero is reserved for the test kit in solo and the private utility
// item in account play. Neither enters the loot or saved weapon bitset.
inline constexpr birch_demo::DangerousWeaponVariant magicWand{
    birch_demo::DangerousItem::wand, 0, "cavern:magic_wand", "Magic Wand", "Blink",
    {.52F,.42F,1.F,1.F}, 0.F, birch::PointLight{{},4.1F,{1.35F,.93F,2.5F}}, nullptr, 1.F, 1.F,
    birch::SoundCue::gameAction1, birch_demo::HeldSilhouette::prismatic, 0x4d57U, true};
inline constexpr auto campaignWeaponVariants = [] {
    auto variants = dungeonWeaponVariants;
    variants[0] = magicWand;
    return variants;
}();

inline constexpr std::array devAbilityIds{
    std::string_view{"cavern:test_bullseye"}, std::string_view{"cavern:test_flux_ward"},
    std::string_view{"cavern:test_keen_strike"}
};
inline constexpr std::array devAbilityNames{
    std::string_view{"Bullseye Kit"}, std::string_view{"Flux Stun Kit"},
    std::string_view{"Special Attack Kit"}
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
