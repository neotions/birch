#pragma once

#include "birch/world_play.hpp"
#include "provisions.hpp"

#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <vector>

namespace dangerous_cavern::knockwater {
using birch::EntityHandle;
using birch::Vec3;
using PlayerId = std::uint64_t;
using Identify = std::function<PlayerId(EntityHandle)>;
using Roster = std::function<std::span<const EntityHandle>()>;
using Avoided = std::function<void(EntityHandle)>;
enum class Species : std::uint8_t { shade, skipper, creelback, knock, hart, echo };
struct Enemy {
    std::uint32_t id{}, serial{}, phaseTick{};
    Species species{};
    Vec3 feet{}, locked{};
    float yaw{}, health{}, maximum{}, progress{};
    std::uint8_t action{}, phase{};
    bool frozen{};
};
struct ExpeditionView {
    std::vector<Enemy> enemies;
    Vec3 cage{};
    std::uint32_t generation{1}, attempt{}, revision{};
    std::uint8_t openings{}, fishery{}, snags{}, rig{}, phase{};
    bool cleared{}, complete{}, charge{}, riding{};
    std::uint16_t berries{}, reveal{};
};
struct Personal {
    std::uint8_t checkpoint{};
    bool potion{}, supperTaken{}, wand{}, eligible{}, ready{}, entered{};
};
struct ExpeditionState {
    ExpeditionView view;
    std::map<PlayerId, Personal> players;
    bool breakRoots{};
    bool savePending{};
    std::map<PlayerId, Provisions> supplies;
    std::map<PlayerId, trail::Rolls> rolls;
    bool purseError{};
    bool trueTrack{};
    std::uint32_t shoal{};
    bool showScenes{};
    std::map<PlayerId,bool> skipped;
    // Resolve the locked roster before clearing it. A downed entrant still
    // owns their drop. Replays cannot create duplicates or reset the clock.
    void finish_hunt(bool won) {
        for (auto &[id, player] : players) {
            if (won && player.entered) {
                player.eligible = true;
                auto &bag = supplies[id];
                if (!(bag.saved.unlocks & Rewards::strangeMatter)) {
                    bag.saved.unlocks |= Rewards::strangeMatter;
                    bag.tell("Strange Matter  /  A piece of the Upfall stirs in your Bag.");
                }
            }
            player.entered = false;
        }
        if (won) view.cleared = view.complete = true;
        view.phase = won ? 4 : 0;
    }
    void reveal_tick() {
        if(!view.reveal) return;
        --view.reveal;
        if(view.phase!=1 || std::ranges::all_of(players,[&](const auto &entry){
            return !entry.second.entered || (skipped.contains(entry.first) && skipped.at(entry.first));
        })) view.reveal=0;
    }
};
} // namespace dangerous_cavern::knockwater
