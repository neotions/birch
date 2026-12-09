#pragma once

#include "birch/item_attributes.hpp"
#include "birch/light_emitters.hpp"
#include "birch/sound_events.hpp"

#include <memory>
#include <string>

namespace birch {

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
};

} // namespace birch
