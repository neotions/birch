#pragma once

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
    void assign(int index, bool dom) {
        slot = index;
        kind = index < (dom ? combatCount : hornets)         ? Kind::hornet
               : index < (dom ? matchScouts : neutralScouts) ? Kind::harpoon
                                                             : Kind::locust;
        team = !dom        ? -1
               : hornet()  ? index / hornets
               : harpoon() ? (index - combatCount) / harpoons
                           : (index - matchScouts) / scoutsPerSide;
    }
    int flight() const {
        return slot % hornets / flightSize;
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
    std::uint64_t diveActor{};
    float suppression{};
    birch::EntityHandle diveTarget{};
    Vec3 escape{};

    birch::EntityHandle id{};
    Vec3 position{}, velocity{};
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
