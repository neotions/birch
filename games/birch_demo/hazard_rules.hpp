#pragma once
#include "hazardous_realm.hpp"
#include "birch/world_play.hpp"
#include <algorithm>

namespace birch_demo {

// Demo-owned gameplay; the engine applies the opted-in status and authoritative ticks.
struct HazardRules {
    void update(birch::WorldPlay &play) {
        if (!play.ready() || play.player_dead()) {
            inside_ = false;
            return;
        }
        const auto p = play.position();
        const bool inside = std::ranges::any_of(hazardous_exposures(), [&](const auto &box) {
            return p.x >= box.min.x && p.x <= box.max.x && p.y >= box.min.y &&
                   p.y <= box.max.y && p.z >= box.min.z && p.z <= box.max.z;
        });
        if (inside && !inside_)
            play.apply_player_effect(kStingEffectId);
        inside_ = inside;
    }
  private:
    bool inside_{};
};

} // namespace birch_demo
