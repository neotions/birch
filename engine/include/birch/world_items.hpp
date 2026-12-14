#pragma once

#include "birch/item_attributes.hpp"
#include "birch/light_emitters.hpp"
#include "birch/sound_events.hpp"

#include <cstdint>
#include <memory>
#include <string>

namespace birch {

// Main hand is the selected hotbar item. The remaining slots hold worn or
// off-hand instances without taking over main-hand input or casting.
enum class EquipmentSlot : std::uint8_t { main_hand, off_hand, head, torso, legs, feet, accessory, count };
using EquipmentSlotMask = std::uint16_t;
[[nodiscard]] constexpr EquipmentSlotMask equipment_slot_bit(EquipmentSlot slot) noexcept {
    const auto index = static_cast<unsigned>(slot);
    return index < static_cast<unsigned>(EquipmentSlot::count)
        ? static_cast<EquipmentSlotMask>(1U << index) : EquipmentSlotMask{};
}

struct ItemSecondaryAction {
    std::string label;
    GrowthTick castTicks{};
    bool requiresAim{};
};

// Gameplay authoring contract: the engine validates requests and owns instance
// state, while game rules decide which actions and attribute writes make sense.
struct WorldItemDefinition {
    using ActionRule = bool (*)(ItemInstanceAttributes &, WorldItemAction) noexcept;
    using LightRule = SpotEmitter (*)(const ItemInstanceAttributes &, SpotEmitter) noexcept;
    using TickRule = std::optional<ItemAttributeId> (*)(ItemInstanceAttributes &, ItemDrainAccumulator &) noexcept;
    using StowRule = void (*)(ItemInstanceAttributes &) noexcept;

    std::string id, name;
    std::shared_ptr<const ItemAttributeSchema> schema;
    ActionRule action{};
    TickRule tick{};
    StowRule stow{};
    std::optional<SpotEmitter> emitter;
    LightRule light{};
    Vec3 heldOriginOffset{};
    Vec3 pickupHalf{.15F, .085F, .23F};
    Color pickupColor{.60F, .55F, .40F, 1.F};
    bool requiresAim{}; // Reject missing/invalid aim before the item action mutates state.
    std::string castLabel{}; // Optional display name; falls back to the item name.
    GrowthTick castTicks{}; // Windup ticks. A timed cast is interrupted by stowing or death.
    SoundCue primaryUseSound = SoundCue::none; // Cue on a successful primary commit, not on input.
    bool releasePrimary{}; // Primary: press starts, release at/after castTicks commits; early release cancels.
    bool repeatPrimary{}; // Opt in only when action rules already enforce a cadence.
    EquipmentSlotMask equipmentSlots = equipment_slot_bit(EquipmentSlot::main_hand);
    // Absent preserves the item-wide aim and windup used by older definitions.
    // Secondary never inherits primary release or repeat input.
    std::optional<ItemSecondaryAction> secondaryAction{};
    // Values above one opt into a counted, inventory-only item. A stack has
    // one owned entity, no per-unit state, no world pickup and no equipment slot.
    std::uint8_t stackLimit{1};
};

} // namespace birch
