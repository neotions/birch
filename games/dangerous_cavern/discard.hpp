#pragma once

#include "../shared/dangerous/dangerous_items.hpp"
#include "brook_skills.hpp"

namespace dangerous_cavern {

// The original supply indices are also used by the campaign protocol. Append
// only items the game permits deleting, independent of hotbar assignments.
struct DiscardGear {
    birch_demo::DangerousItem kind;
    unsigned keep;
};
inline constexpr std::array discardGear{
    DiscardGear{birch_demo::DangerousItem::healingPotion, 0},
    DiscardGear{birch_demo::DangerousItem::damagePotion, 0},
    DiscardGear{birch_demo::DangerousItem::torch, 1},
};
static_assert(discardCount == brook::supplyCount + discardGear.size());

[[nodiscard]] inline bool discard_one(birch::WorldPlay &world, birch::EntityHandle actor,
                                      Provisions &p, unsigned index) {
    if (index >= discardCount || !world.ready() || world.entity_dead(actor))
        return false;
    if (index < brook::supplyCount)
        return brook::discard(world, actor, p, index);

    const auto rule = discardGear[index - brook::supplyCount];
    const auto &spec = birch_demo::dangerous_item_spec(rule.kind);
    const auto held = world.equipped_world_item(actor, birch::EquipmentSlot::main_hand);
    // A potion or torch is an individual entity. Prefer a spare so that a
    // lit torch or a potion already in hand stays equipped.
    std::optional<birch::EntityHandle> remove;
    unsigned copies{};
    for (const auto &item : world.owned_world_items(actor)) {
        if (item.id != spec.id)
            continue;
        ++copies;
        if (!remove || item.handle != held)
            remove = item.handle;
    }
    if (!remove || copies <= rule.keep || !world.destroy_world_item(*remove))
        return false;
    p.tell("Discarded one " + std::string(spec.name) + ".");
    return true;
}
} // namespace dangerous_cavern
