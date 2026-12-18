#pragma once
// Included after the BitTitan chassis and weapon definitions.
struct Loadout {
    int primary{}, anti{5};
    constexpr bool valid() const {
        return ((primary >= 0 && primary < 5) || primary == heavyARSlot) &&
               (anti == 5 || anti == 6 || anti == chargeRifleSlot);
    }
};
struct DominationMatch {
    static constexpr int seats = 12, lastActor = 40, target = 200, cost = 20, full = 6 * 60 * 5;
    static constexpr float spacing = 4096.F / 27.F;
    static constexpr Vec3 flag(int index) {
        return {(index - 1) * spacing, 0, 0};
    }
    static constexpr int team(int actor) {
        return (actor - 1) & 1;
    }
    static constexpr int owner(int actor) {
        return (actor - 1) % seats + 1;
    }
    static constexpr bool grunt(int actor) {
        return actor > 24;
    }
    struct Flag {
        int owner{-1}, progress{};
        bool contested{};
        // Five integer units per pilot. Neutralization always commits first.
        bool step(int blue, int red) {
            contested = blue && red;
            const int pressure = blue - red;
            if (!pressure)
                return false;
            progress = std::clamp(progress + pressure, -full, full);
            if ((owner == 0 && progress <= 0) || (owner == 1 && progress >= 0)) {
                progress = 0;
                owner = -1;
            }
            if (owner < 0 && std::abs(progress) == full) {
                owner = progress > 0 ? 0 : 1;
                return true;
            }
            return false;
        }
    };
    struct Seat {
        bool human{}, ready{}, releaseInteract{};
        Loadout current{}, next{};
        int meter{}, kills{}, captures{}, deaths{}, respawn{}, drop{}, board{}, rejected{};
        int points{};
        std::array<Award, 3> awards{};
        Chassis vehicle{Chassis::pilot};
        Vec3 landing{};
        std::string name;
        bool owns() const {
            return vehicle != Chassis::pilot;
        }
        bool can_call() const {
            return ready && !owns() && meter == cost;
        }
    };
    struct Kill {
        int source{}, victim{}, value{}, tick{};
        WeaponId weapon{WeaponId::none};
    };
    std::array<Kill, 4> feed{};
    std::array<Seat, seats + 1> roster{};
    std::array<Flag, 3> flags{};
    std::array<int, 2> score{};
    int local{}, elapsed{}, winner{-1}, intermission{};
    bool available(int teamId) const {
        for (int id = 1; id <= seats; ++id)
            if (team(id) == teamId && roster[id].vehicle == Chassis::goliath)
                return false;
        return true;
    }
    void score_tick() {
        for (auto &f : flags)
            if (f.owner >= 0)
                ++score[f.owner];
        if (std::max(score[0], score[1]) >= target && score[0] != score[1]) {
            winner = score[0] > score[1] ? 0 : 1;
            intermission = 600;
        }
    }
};
