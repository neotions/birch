#pragma once

// Included by game.hpp in namespace bittitan. The first fields describe one
// visible actor. Formation and patrol decisions never come from the client.
struct Drone {
    static constexpr int hornets = 12, swarms = 4, swarmSize = 12;
    static constexpr int capacity = hornets + swarms * swarmSize;
    static constexpr int combatCount = 24, scoutsPerSide = 6;
    static constexpr int downtownCount = combatCount + 2 * scoutsPerSide;
    int team{-1};
    void assign(int index, bool dom) {
        slot = index;
        hornet = index < (dom ? combatCount : hornets);
        team = !dom     ? -1
               : hornet ? index / (combatCount / 2)
                        : (index - combatCount) / scoutsPerSide;
    }
    bool friendly(int actor) const {
        return team >= 0 && actor > 0 && team == ((actor - 1) & 1);
    }
    // Replicate the dive cue with the slot. All remaining flight state is host-only.
    bool diving{};
    int objective{-1}, diveActor{}, diveStart{}, shots{}, egressUntil{}, lastAirFight{};
    float suppression{};
    birch::EntityHandle diveTarget{};
    Vec3 escape{};

    birch::EntityHandle id{};
    Vec3 position{}, velocity{};
    float health{};
    bool hornet{};
    int slot{};
    float ceiling() const {
        return hornet ? fighterCeiling : 45.F;
    }
    float radius() const {
        return hornet ? 1.65F : .44F;
    }
    float max_health() const {
        return hornet ? 210.F : 12.F;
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
