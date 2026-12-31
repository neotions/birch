#pragma once
// Included after the BitTitan chassis and weapon definitions.
enum class Hero { doc, ghost, echo, pixel, pyro, dexter, count };
struct HeroSpec {
    std::string_view name, ability, description;
    int duration, cooldown; // simulation ticks
    bool electronic;
};
inline constexpr std::array<HeroSpec, int(Hero::count)> heroes{{
    {"Doc", "Stim", "Restore up to 50 HP.", 180, 1200, false},
    {"Ghost", "Cloak", "Fade from sight until you fire.", 480, 1500, true},
    {"Echo", "Echolocation", "Reveal enemies within 35 m to nearby allies.", 240, 1500, true},
    {"Pixel", "Split", "Send out a moving double that draws fire.", 720, 1500, true},
    {"Pyro", "Flamethrower", "Hold fire to burn enemies within 12 m.", 300, 1800, false},
    {"Dexter", "Jammer", "Disable enemy electronics within 10 m.", 300, 1800, true},
}};
struct PilotClass {
    static constexpr std::array primarySlots{0, 1, 2, 3, 4, heavyARSlot, lightARSlot, xm64Slot,
                                             model2097Slot, f303bSlot};
    static constexpr std::array antiSlots{5, chargeRifleSlot, 6, sideWinderSlot};
    static constexpr std::array sidearmSlots{pistolSlot, magnumSlot};
    static constexpr int fragSlot = 0, smokeSlot = 1, empSlot = 2, stickySlot = 3;
    static constexpr std::array ordnanceSlots{fragSlot, smokeSlot, empSlot, stickySlot};
    static constexpr int ordnanceStride = 160;
    // Append sticky classes after the existing six heroes' saved codes.
    static constexpr int heroStride = 3 * ordnanceStride;
    static constexpr int stickyBase = heroStride * int(Hero::count);
    // Keep every existing Pistol preset at its original code.
    static constexpr int sidearmStride = stickyBase + ordnanceStride * int(Hero::count);
    static constexpr int limit = sidearmStride * int(sidearmSlots.size());
    int primary{}, anti{5}, ordnance{fragSlot};
    Hero hero{Hero::doc};
    int sidearm{pistolSlot};
    constexpr std::array<int, 3> weapons() const {
        return {primary, sidearm, anti};
    }
    constexpr bool contains(int weapon) const {
        return weapon == primary || weapon == sidearm || weapon == anti;
    }
    constexpr int slot_for(int weapon) const {
        return weapon == primary ? 0 : weapon == sidearm ? 1 : 2;
    }
    // Reserve unused anti code 9 so older slot identifiers keep their original values.
    constexpr int packed() const {
        const int base = ordnance == stickySlot ? stickyBase + int(hero) * ordnanceStride
                                                : int(hero) * heroStride + ordnance * ordnanceStride;
        return (sidearm == magnumSlot ? sidearmStride : 0) + base + primary * 10 +
               (anti == sideWinderSlot ? 9 : anti);
    }
    static constexpr PilotClass unpack(int n) {
        if (n < 0 || n >= limit)
            return {.primary = -1};
        const int sidearm = sidearmSlots[n / sidearmStride];
        n %= sidearmStride;
        const bool sticky = n >= stickyBase;
        return {(n % ordnanceStride) / 10, n % 10 == 9 ? sideWinderSlot : n % 10,
                sticky ? stickySlot : (n % heroStride) / ordnanceStride,
                Hero(sticky ? (n - stickyBase) / ordnanceStride : n / heroStride), sidearm};
    }
    constexpr bool valid() const {
        return hero >= Hero::doc && hero < Hero::count &&
               std::ranges::find(primarySlots, primary) != primarySlots.end() &&
               std::ranges::find(sidearmSlots, sidearm) != sidearmSlots.end() &&
               std::ranges::find(antiSlots, anti) != antiSlots.end() &&
               std::ranges::find(ordnanceSlots, ordnance) != ordnanceSlots.end();
    }
};
using Loadout = PilotClass;

struct TitanClass {
    Chassis chassis;
    static constexpr auto vehicles = std::span{deploymentOrder}.first<deploymentCount - 1>();
    static constexpr int walkers = int(std::ranges::find_if(vehicles, is_aircraft) - vehicles.begin());
    constexpr bool valid() const {
        return std::ranges::find(vehicles, chassis) != vehicles.end();
    }
    const Frame &kit() const {
        return frame(chassis);
    }
    // Preserve the existing bot rotation. The shared Goliath is reserved for players.
    static constexpr std::array botChoices{Chassis::medium, Chassis::light,    Chassis::heavy,
                                           Chassis::lynx,   Chassis::aircraft, Chassis::ares,
                                           Chassis::ion, Chassis::viper};
};
struct DominationMatch {
    static constexpr int seats = 32, parkedLast = 2 * seats;
    static constexpr int packSize = 5, packsPerTeam = 12, gruntCount = 2 * packsPerTeam * packSize;
    static_assert(seats == 2 * olympus::orders.size());
    static constexpr int lastActor = parkedLast + gruntCount;
    static constexpr int hornetKill = lastActor + 1, locustKill = lastActor + 2;
    static constexpr int harpoonKill = lastActor + 3, pistonKill = lastActor + 4;
    static_assert(pistonKill <= 255);
    static constexpr int flagCount = 5, target = 600, cost = 20, full = 6 * 60 * 5;
    static constexpr float spacing = city_layout::spacing;
    enum class Map : unsigned {
        downtown = 0,
        mountain = 1,
        eden = 2,
        heavenfall = 3,
        fissure = 4,
        olympus = 5,
        uplink = 6,
        breakers = 7 // Standalone only. Excluded from the network map table.
    };
    static constexpr unsigned mapCount = 7;
    static constexpr std::array rotation{Map::downtown, Map::eden};
    static constexpr int capacity(Map map) {
        return map == Map::breakers     ? breakers::pilots
               : map == Map::uplink     ? uplink::pilots
               : map == Map::heavenfall ? orbital::pilots
                                        : seats;
    }
    static constexpr int stationDuration = 12 * 60 * 60;
    bool station() const {
        return map == Map::heavenfall;
    }
    bool mini_deathmatch() const {
        return map == Map::uplink;
    }
    bool demolition() const { return map == Map::breakers; }
    bool pilot_only() const {
        return mini_deathmatch();
    }
    bool timed_match() const {
        return station() || mini_deathmatch();
    }
    int match_duration() const {
        return mini_deathmatch() ? uplink::matchDuration : stationDuration;
    }
    bool ground_only() const {
        return station() || map == Map::olympus || pilot_only() || demolition();
    }
    int active_seats() const {
        return capacity(map);
    }
    int grunts() const {
        return ground_only() ? 0 : gruntCount;
    }
    int score_limit() const {
        return demolition() ? 2 : mini_deathmatch() ? uplink::scoreLimit : station() ? 400 : target;
    }
    static constexpr Map next_map(Map current) {
        if (current == Map::heavenfall || current == Map::uplink || current == Map::breakers)
            return current;
        for (size_t i = 0; i < rotation.size(); ++i)
            if (rotation[i] == current)
                return rotation[(i + 1) % rotation.size()];
        // A manually selected Fissure or Cinder Basin still leads into New Eden.
        return Map::eden;
    }
    static constexpr std::string_view map_name(Map current) {
        return current == Map::breakers     ? "Breakers"
               : current == Map::uplink     ? "Uplink"
               : current == Map::olympus    ? "Olympus"
               : current == Map::heavenfall ? "Heavenfall"
               : current == Map::fissure    ? "Fissure"
               : current == Map::eden       ? "New Eden"
               : current == Map::mountain   ? "Cinder Basin"
                                            : "Downtown";
    }
    static constexpr Vec3 flag(int index, Map map = Map::downtown) {
        if (map == Map::breakers)
            return breakers::sites[index < 2 ? index : 2];
        if (map == Map::uplink)
            return uplink::objectives[index];
        if (map == Map::olympus)
            return olympus::objectives[index];
        if (map == Map::heavenfall)
            return orbital::posts[index];
        if (map == Map::fissure)
            return fissure::objectives[index];
        if (map == Map::eden)
            return eden::objectives[index];
        if (map == Map::mountain) {
            switch (index) {
            case 0:
                return {-185.F, -2.5F, 0.F};
            case 1:
                return {0.F, 152.F, -294.F};
            case 2:
                return {0.F, 0.F, 16.F};
            case 3:
                return {0.F, 10.5F, 285.F};
            default:
                return {185.F, -1.F, 0.F};
            }
        }
        switch (index) {
        case 0:
            return {-175.F * city_layout::scale, 4.F, 0.F};
        case 1:
            return {0.F, 20.F, -2.F * spacing};
        case 2:
            return {0.F, 6.F, 0.F};
        case 3:
            return {0.F, city_layout::deck, city_layout::canalZ};
        default:
            return {175.F * city_layout::scale, 4.F, 0.F};
        }
    }
    static constexpr int team(int actor) {
        return (actor - 1) & 1;
    }
    static constexpr int owner(int actor) {
        return (actor - 1) % seats + 1;
    }
    static constexpr bool parked(int actor) {
        return actor > seats && actor <= parkedLast;
    }
    static constexpr bool grunt(int actor) {
        return actor > parkedLast && actor <= lastActor;
    }
    struct Flag {
        int owner{-1}, progress{};
        bool contested{};
        int airLead{-1}, boost{-1}, fraction{}, nextPass{};
        bool secure(int team) const {
            return owner == team && !contested && std::abs(progress) == full;
        }
        // Five integer units per pilot. Neutralization always commits first.
        bool step(int blue, int red) {
            contested = blue && red;
            int pressure = blue - red;
            const int leader = pressure > 0 ? 0 : pressure < 0 ? 1 : -1;
            const bool settled = leader == owner && std::abs(progress) == full;
            const int bonus = leader == airLead && !settled ? leader : -1;
            if (boost != bonus)
                fraction = 0;
            boost = bonus;
            if (boost >= 0) {
                fraction += std::abs(pressure) * 33;
                pressure += (boost == 0 ? 1 : -1) * (fraction / 100);
                fraction %= 100;
            }
            if (!pressure)
                return false;
            progress = std::clamp(progress + pressure, -full, full);
            if ((owner == 0 && progress <= 0) || (owner == 1 && progress >= 0)) {
                progress = fraction = 0;
                owner = -1;
            }
            if (owner < 0 && std::abs(progress) == full) {
                fraction = 0;
                owner = progress > 0 ? 0 : 1;
                return true;
            }
            return false;
        }
    };
    static constexpr int home = flagCount;
    static constexpr int respawnTicks = 5 * 60, deathViewTicks = 90, descentTicks = 90;
    struct Spawn {
        // The bot can still be alive while a new human is choosing a location.
        enum class Kind { none, respawn, joining };
        Kind kind{};
        int location{-1}, descent{};
        Vec3 feet{};
        bool joining() const { return kind == Kind::joining; }
        bool pending() const { return kind != Kind::none; }
        void cancel() {
            location = -1;
            descent = 0;
        }
    };
    struct Seat {
        Spawn spawn{};
        bool human{}, ready{}, releaseInteract{};
        bool disconnected{}, participated{}, awaitingMap{};
        Loadout current{}, next{};
        int meter{}, kills{}, captures{}, deaths{}, respawn{}, drop{}, board{}, rejected{};
        int points{};
        AwardHistory awards{};
        KillChain chain{};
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
        Chassis destroyed{Chassis::pilot};
    };
    std::array<Kill, 4> feed{};
    std::array<Seat, seats + 1> roster{};
    int localEquipTicks{}; // Owner snapshot only. The host rechecks at confirmation.
    std::array<Flag, flagCount> flags{};
    std::array<int, 2> score{};
    breakers::Round bombs{};
    // One room can host many rounds. Only the simulation advances this clock.
    enum class Stage : unsigned { waiting, lobby, opening, live, results };
    static constexpr int equipWindow = 15 * 60;
    static constexpr int lobbyTicks = 15 * 60, flyoverTicks = 2 * 60, openingTicks = 5 * 60;
    struct Standing {
        std::string name;
        int kills{}, deaths{}, captures{};
    };
    std::array<Standing, seats + 1> standings{};
    unsigned round{};
    Stage stage{Stage::waiting};
    int remaining{};
    bool online{};
    bool results() const {
        return stage == Stage::results;
    }
    bool live() const {
        return stage == Stage::live;
    }
    int opposite_seat(int id) const {
        if (id < 1 || id > active_seats())
            return 0;
        for (int seat = 2 - team(id); seat <= active_seats(); seat += 2)
            if (!roster[seat].human)
                return seat;
        return 0;
    }
    bool opening() const {
        return stage == Stage::opening;
    }
    int local{}, elapsed{}, winner{-1};
    Map map{Map::downtown};
    bool featured{}, deathmatch{};
    Map upcoming_map() const {
        return featured ? map : next_map(map);
    }
    std::string_view mode_name(bool next = false) const {
        if (demolition())
            return "Demolition";
        if (mini_deathmatch())
            return "Death Match Mini";
        return (deathmatch != (next && featured)) ? "Team Deathmatch" : "Domination";
    }
    constexpr Vec3 flag_pos(int index) const {
        return flag(index, map);
    }
    bool can_spawn(int id, int location) const {
        if (!live() || deathmatch || id < 1 || id > active_seats())
            return false;
        if (location == home)
            return true;
        return location >= 0 && location < flagCount && flags[location].owner == team(id) &&
               (map == Map::olympus || flags[location].airLead == team(id));
    }
    bool choosing_spawn() const {
        const auto &s = roster[local];
        return live() && !deathmatch && s.ready && s.spawn.pending();
    }
    bool goliath_available() const {
        for (int id = 1; id <= active_seats(); ++id)
            if (roster[id].vehicle == Chassis::goliath)
                return false;
        return true;
    }
    void score_tick() {
        if (results())
            return;
        if (!deathmatch)
            for (auto &f : flags)
                if (f.owner >= 0)
                    ++score[f.owner];
        const bool timeout = timed_match() && elapsed >= match_duration();
        if ((timeout || std::max(score[0], score[1]) >= score_limit()) && score[0] != score[1])
            finish_match(score[0] > score[1] ? 0 : 1);
    }
    void finish_match(int winningTeam) {
        winner = winningTeam;
        stage = Stage::results;
        remaining = online ? lobbyTicks : 0;
        for (int id = 1; id <= active_seats(); ++id) {
            auto &s = roster[id];
            s.participated = s.human && s.ready && !s.spawn.joining();
            standings[id] = {s.name, s.kills, s.deaths, s.captures};
        }
    }
};
