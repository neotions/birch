#pragma once

#include "birch/world_play.hpp"

namespace birch_demo {

inline constexpr std::string_view flashlightId = "flashlight";
inline constexpr std::string_view labFlashlightId = "lab_flashlight";
inline constexpr birch::Vec3 labFlashlightPickup{34.55F, 4.98F, 47.93F};
inline constexpr birch::ItemAttributeId flashlightCharge{0}, flashlightRate{1},
    flashlightEnabled{2}, flashlightTint{3};

inline birch::WorldItemDefinition flashlight_definition(std::string_view id) {
    using namespace birch;
    using Spec = ItemAttributeSpec;
    static const auto schema = ItemAttributeSchema::create({
        Spec::scalar(flashlightCharge, "birch_demo:charge", {0, 20000, 20000}, 3, true),
        Spec::scalar(flashlightRate, "birch_demo:drain_rate", {0, 10000, 100}, 3),
        Spec::boolean(flashlightEnabled, "birch_demo:enabled", false),
        Spec::vector(flashlightTint, "birch_demo:beam_tint", {1.50F, 1.43F, 1.25F}),
    });
    return {
        .id = std::string(id), .name = "Flashlight", .schema = schema,
        .action = [](ItemInstanceAttributes &values, WorldItemAction) noexcept {
            const bool enabled = values.base<bool>(flashlightEnabled).value_or(false);
            if (!enabled && values.base<ItemScalar>(flashlightCharge).value_or(ItemScalar{}).raw <= 0)
                return false;
            return values.set(flashlightEnabled, !enabled);
        },
        .tick = [](ItemInstanceAttributes &values, ItemDrainAccumulator &drain) noexcept
            -> std::optional<ItemAttributeId> {
            if (values.effective<bool>(flashlightEnabled).value_or(false) &&
                values.drain(flashlightCharge, flashlightRate, drain) == ItemDrainResult::depleted) {
                (void)values.set(flashlightEnabled, false);
                return flashlightCharge;
            }
            return {};
        },
        .stow = [](ItemInstanceAttributes &values) noexcept {
            (void)values.set(flashlightEnabled, false);
        },
        .emitter = SpotEmitter{.radius = 15.F, .color = {1.50F, 1.43F, 1.25F},
                               .outerCos = .947F, .innerCos = .982F, .priority = 10},
        .light = [](const ItemInstanceAttributes &values, SpotEmitter emitter) noexcept {
            emitter.enabled = values.effective<bool>(flashlightEnabled).value_or(false) &&
                values.base<ItemScalar>(flashlightCharge).value_or(ItemScalar{}).raw > 0;
            emitter.color = values.effective<Vec3>(flashlightTint).value_or(emitter.color);
            return emitter;
        },
        .heldOriginOffset = {0.F, -.10F, 0.F},
        .pickupColor = {.77F, .57F, .21F, 1.F},
    };
}

inline std::optional<birch::EntityHandle> place_flashlight(birch::WorldPlay &play, birch::Vec3 position,
                                                          std::string_view id = flashlightId) {
    (void)play.register_world_item(flashlight_definition(id));
    return play.spawn_world_item(id, position);
}

inline std::optional<birch::ItemUseRequest> flashlight_use(const birch::WorldPlay &play) noexcept {
    if (auto req = play.world_item_request(labFlashlightId))
        return req;
    return play.world_item_request(flashlightId);
}

inline bool flashlight_on(const birch::WorldPlay &play) noexcept {
    const auto use = flashlight_use(play);
    const auto *state = use ? play.world_item_attributes(use->item) : nullptr;
    return state && state->effective<bool>(flashlightEnabled).value_or(false) &&
           state->base<birch::ItemScalar>(flashlightCharge).value_or(birch::ItemScalar{}).raw > 0;
}

} // namespace birch_demo
