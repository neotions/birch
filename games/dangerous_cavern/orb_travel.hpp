#pragma once

#include "knockwater_layout.hpp"
#include "knockwater_state.hpp"
#include "../shared/dangerous/dangerous_items.hpp"

#include <cmath>

namespace dangerous_cavern::orbs {

enum class Kind : std::uint8_t { home, matter };
inline constexpr unsigned gatherTicks = birch::kWorldTicksPerSecond;
inline constexpr std::uint64_t cooldown = 20 * 60;

// This is a personal destination on the dry approach. There is never a
// client-supplied position, gate edit or change to anyone's hunt progress.
inline birch::Vec3 ledge(std::size_t slot = 0) {
    constexpr std::array<float, 5> offsets{0.F, 1.F, -1.F, 2.F, -2.F};
    return knockwater::portalShortcut + birch::Vec3{offsets.at(slot), 0, 0};
}

inline float portal_yaw(birch::Vec3 feet) {
    const auto to = knockwater::portal + birch::Vec3{2.49F, 0, 0} - feet;
    return std::atan2(to.x, to.z);
}
inline constexpr float portalPitch = -.21F;

inline bool permits(Kind kind, Provisions &bag, bool fighting, bool busy, std::uint64_t now) {
    if (kind == Kind::matter && !(bag.saved.unlocks & Rewards::strangeMatter))
        bag.tell("The Hollow Hart still holds Strange Matter.");
    else if (bag.work.lockout || fighting)
        bag.tell("You cannot travel in combat.");
    else if (busy || bag.work.mode != Work::idle)
        bag.tell("Finish what you're doing before travelling.");
    else if ((kind == Kind::matter ? bag.saved.matterUntil : bag.saved.returnUntil) > now)
        bag.tell(kind == Kind::matter ? "Strange Matter is recharging." : "The Orb is recharging.");
    else
        return true;
    return false;
}

inline bool check(Kind kind, knockwater::ExpeditionState &state, knockwater::PlayerId id,
                  birch::WorldPlay &world, birch::EntityHandle actor,
                  const birch_demo::DangerousItems &items, bool underground) {
    bool fighting = false;
    if (underground) {
        const auto &view = state.view;
        const auto feet = world.entities().get(actor)->position;
        fighting = state.players.at(id).entered || std::ranges::any_of(view.enemies, [&](const auto &enemy) {
            return enemy.health > 0 && enemy.species != knockwater::Species::echo &&
                   lengthSquared(enemy.feet - feet) < 12.F * 12.F;
        });
    }
    using Item = birch_demo::DangerousItem;
    if (const auto use = items.last_use(actor); use && world.time() < use->tick + 6 * gatherTicks)
        fighting |= use->kind == Item::bow || use->kind == Item::sword || use->kind == Item::wand;
    return permits(kind, state.supplies.at(id), fighting,
                   world.entity_dead(actor) || world.mounted_on(actor) || world.item_cast(actor), reward_time());
}

inline void arrived(Kind kind, Provisions &bag, std::uint64_t now) {
    auto &until = kind == Kind::matter ? bag.saved.matterUntil : bag.saved.returnUntil;
    until = now + cooldown;
    bag.tell(kind == Kind::matter ? "The Upfall  /  The water falls upwards." : "Birch Brook  /  Welcome home.");
}

// A single byte is enough to show the gather on nearby clients. No private
// ownership, cooldown or destination coordinates appear in the public view.
static_assert(gatherTicks < 128);
inline std::uint8_t effect(Kind kind, std::uint64_t age) {
    return static_cast<std::uint8_t>((kind == Kind::matter ? 128U : 0U) |
        std::clamp<std::uint64_t>(age, 1, gatherTicks));
}
} // namespace dangerous_cavern::orbs
