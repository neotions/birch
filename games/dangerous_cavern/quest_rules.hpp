#pragma once

#include "trail_rewards.hpp"

namespace dangerous_cavern {

// The same authority handles a local reply and an owner's command. The
// player may read for as long as they like. Recheck the original offer and
// the world ray at confirmation rather than trusting a client-supplied NPC.
inline bool reply(birch::WorldPlay &world, birch::EntityHandle actor, knockwater::ExpeditionState &state,
                  knockwater::PlayerId id, Reply choice, std::uint32_t serial) {
    const auto found = state.supplies.find(id);
    if (!id || found == state.supplies.end()) return false;
    auto &bag = found->second;
    if (!serial || serial != bag.talkSerial || bag.talk == Talk::none || bag.talkActor != actor) return false;
    if (choice == Reply::leave) {
        bag.end_talk();
        return true;
    }
    const auto eye = world.actor_eye(actor);
    if (bag.work.lockout || choice != bag.offeredReply || !eye || world.entity_dead(actor) || world.mounted_on(actor))
        return false;
    const auto reachable = [&](birch::Vec3 target, std::string_view name) {
        const auto hit = world.hover(*eye, target - *eye);
        return hit && hit->interactable && hit->name == name;
    };
    if (bag.talk == Talk::nell) {
        if (choice != bag.nell_offer() ||
            !reachable(trail::counter_at(0) + birch::Vec3{0, 1.05F, 0}, trail::wares[0]))
            return false;
        if (choice == Reply::manifest) {
            bag.saved.unlocks |= Rewards::discount;
            bag.highWater = 2;
        } else {
            bag.highWater = 1;
        }
    } else if (bag.talk == Talk::ned) {
        const auto player = state.players.find(id);
        if (player == state.players.end() ||
            choice != bag.ned_offer(state.view.fishery, player->second.supperTaken))
            return false;
        constexpr auto ned = *std::ranges::find(knockwater::stations, knockwater::Use::supper,
                                                &knockwater::Station::use);
        if (!reachable(ned.feet + birch::Vec3{0, .95F, 0}, ned.name)) return false;
        if (choice == Reply::supper) {
            bag.supper(reward_time());
            player->second.supperTaken = true;
        } else {
            bag.fisheryAccepted = true;
        }
    } else {
        return false;
    }
    bag.end_talk();
    return true;
}

} // namespace dangerous_cavern
