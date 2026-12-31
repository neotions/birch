#pragma once

#include "breakers.hpp"

#include <algorithm>
#include <array>

namespace bittitan::breakers {
inline constexpr int pilots = 12;
inline constexpr int roundTicks = 150 * 60, bonusTicks = 120 * 60, overtimeTicks = 120 * 60;
inline constexpr int plantTicks = 5 * 60, defuseTicks = 5 * 60, fuseTicks = 45 * 60;
inline constexpr int intermissionTicks = 4 * 60;
inline constexpr float useRadius = 2.5F;

// One cadence for the controller animation, keypad clicks and fuse lamps.
inline constexpr int raiseTicks = 16;
constexpr float key_strokes(int ticks, int duration) {
    return std::clamp(float(ticks - raiseTicks) / float(duration - raiseTicks), 0.F, 1.F) * 6.F;
}
constexpr int beep_interval(int fuse) {
    return fuse > 300 ? 60 : fuse > 120 ? 30 : 12;
}

struct Site {
    // Only one pilot can operate a station. A replacement starts a fresh hold.
    int user{}, hold{}, team{-1}, fuse{};
    bool destroyed{};
    void release() { user = hold = 0; }
};

struct Round {
    std::array<Site, 3> sites{};
    int attacker{}, remaining{roundTicks}, intermission{}, roundWinner{-1};

    bool overtime() const { return attacker < 0; }
    bool active(int i) const { return overtime() == (i == 2); }
    bool armed() const { return sites[0].fuse || sites[1].fuse || sites[2].fuse; }
    bool can_use(int i, int team) const {
        const auto &s = sites[i];
        if (!active(i) || s.destroyed || roundWinner >= 0)
            return false;
        return s.fuse ? team != s.team : overtime() || attacker == team;
    }
};
} // namespace bittitan::breakers
