#pragma once

#include "disciplines.hpp"
#include "shield.hpp"

namespace dangerous_cavern {

// Bow aim is presentation only. A warrior's sword routes this input to an
// equipped shield, while other sword users retain the ordinary heavy attack.
struct SecondaryAction {
    bool handled{};
    std::optional<birch::ItemUseRequest> item;
};

inline SecondaryAction secondary_action(const birch::WorldPlay &world, birch::EntityHandle actor,
    const birch_demo::DangerousItems &items, const StarterShield *shield, std::size_t slot,
    std::optional<Discipline> discipline, birch::Vec3 aim) {
    using enum birch_demo::DangerousItem;
    const auto kind = items.slot_kind(slot);
    auto request = items.request_for_slot(world, actor, slot);
    if (!request || !kind) return {};
    if (*kind == sword && shield && shield->equipped(world, actor))
        return {true, shield->request(world, actor)};
    if (*kind == bow || (*kind == sword && discipline == Discipline::melee))
        return {true, {}};
    if (*kind != sword && *kind != wand) return {};
    request->action = birch::WorldItemAction::secondary;
    request->aim = aim;
    return {true, request};
}

} // namespace dangerous_cavern
