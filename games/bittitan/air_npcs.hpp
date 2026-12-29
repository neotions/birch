#pragma once

namespace air_rules {
inline constexpr float control = 120.F, exit = 145.F, low = 20.F, high = 300.F;
inline constexpr int qualifyTicks = 2 * 60;
inline constexpr float detection = 350.F, engagement = 250.F, groundPass = 100.F;
// Half-metre velocity samples on the wire have a positive limit of 63.5 m/s.
inline constexpr float patrolSpeed = 35.F, combatSpeed = 55.F, pursuitSpeed = 63.F;
inline constexpr float assaultCeiling = 1600.F;
inline constexpr float harpoonRange = 220.F, harpoonDive = 55.F, locustRange = 65.F;
inline constexpr int harpoonWarning = 2 * 60;
} // namespace air_rules

// Included by game.hpp in namespace bittitan. The first fields describe one
// visible actor. Formation and patrol decisions never come from the client.
struct Drone {
    static constexpr int flightSize = 3, flightsPerSide = 8;
    static constexpr int hornets = flightsPerSide * flightSize, swarms = 4, swarmSize = 12;
    static constexpr int harpoons = 2;
    static constexpr int combatCount = 2 * hornets, scoutsPerSide = 6;
    static constexpr int neutralScouts = hornets + harpoons,
                         matchScouts = combatCount + 2 * harpoons;
    static constexpr int capacity = neutralScouts + swarms * swarmSize;
    static constexpr int downtownCount = matchScouts + 2 * scoutsPerSide;
    static_assert(capacity >= downtownCount);
    // Keep slots contiguous for carrier manifests, then group the scouts by flock.
    struct Roster {
        bool sided;
        int fighters, strikes, flockSize;
        constexpr int first_strike() const { return sided ? 2 * fighters : fighters; }
        constexpr int first_scout() const { return first_strike() + (sided ? 2 * strikes : strikes); }
        constexpr int count() const { return first_scout() + (sided ? 2 : swarms) * flockSize; }
    };
    static constexpr Roster neutral{false, hornets, harpoons, swarmSize};
    static constexpr Roster standard{true, hornets, harpoons, scoutsPerSide};
    static constexpr Roster assault{true, hornets / 2, harpoons / 2, scoutsPerSide / 2};
    enum class Kind { hornet, harpoon, locust };
    Kind kind{Kind::locust};
    bool hornet() const {
        return kind == Kind::hornet;
    }
    bool harpoon() const {
        return kind == Kind::harpoon;
    }
    bool locust() const {
        return kind == Kind::locust;
    }
    int team{-1};
    int patrol{};
    void assign(int index, Roster roster) {
        slot = index;
        kind = index < roster.first_strike() ? Kind::hornet
               : index < roster.first_scout() ? Kind::harpoon
                                               : Kind::locust;
        team = !roster.sided ? -1
               : hornet()    ? index / roster.fighters
               : harpoon()   ? (index - roster.first_strike()) / roster.strikes
                             : (index - roster.first_scout()) / roster.flockSize;
        patrol = index % roster.fighters / flightSize;
    }
    int flight() const {
        return patrol;
    }
    float wing() const {
        return float(slot % flightSize - 1);
    }
    bool friendly(int actor) const {
        return team >= 0 && actor > 0 && team == ((actor - 1) & 1);
    }
    // Replicate the dive cue with the slot. All remaining flight state is host-only.
    bool diving{};
    int objective{-1}, diveStart{}, shots{}, egressUntil{}, lastAirFight{};
    int interceptStart{}, regroupUntil{};
    birch::EntityHandle interceptTarget{};
    std::uint64_t diveActor{};
    float suppression{};
    birch::EntityHandle diveTarget{};
    Vec3 escape{};

    birch::EntityHandle id{};
    Vec3 position{}, velocity{};
    float bank{};
    // Presentation only. Use the same signed change of course on the host
    // and between received snapshots, without spending another wire field.
    void update_bank(Vec3 previous, int ticks) {
        if (ticks <= 0)
            return;
        const float speed2 = previous.x * previous.x + previous.z * previous.z;
        const float turn = previous.x * velocity.z - previous.z * velocity.x;
        const float rate = speed2 > 9.F ? turn * 60.F / (speed2 * float(ticks)) : 0.F;
        bank = std::lerp(bank, std::clamp(rate * .76F, -1.05F, 1.05F),
                         1.F - std::exp(-float(ticks) / 9.F));
    }
    float health{};
    int slot{};
    float ceiling() const {
        return locust() ? 45.F : fighterCeiling;
    }
    float radius() const {
        return hornet() ? 1.65F : harpoon() ? 1.18F : .44F;
    }
    float max_health() const {
        return hornet() ? 210.F : harpoon() ? 90.F : 12.F;
    }

    // Slots are stable within the server's route table, while the actual ID
    // changes on respawn. Never retain a slot as a target across lives.
    Vec3 home{}, steering{};
    int respawnTick{}, scatterTicks{}, attackTicks{}, lastRadiation{-60};
};

struct AirRelay {
    static constexpr Vec3 location{-142.F, .06F, 0.F};
    static constexpr float triggerRadius = 3.F, radius = 24.F, height = 11.F;
    static constexpr int cooldown = 30 * 60, duration = 8 * 60, cycle = duration + cooldown;
    int remaining{};

    int active_ticks() const {
        return std::max(0, remaining - cooldown);
    }
    bool active() const {
        return active_ticks() > 0;
    }
};
