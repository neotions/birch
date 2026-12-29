// Budget for every controller, parked walker, grunt and drone at once.
// Pilots carry grapple data, aircraft carry three extra flight angles.
namespace {
using Match = DominationMatch;
// Reuse previously invalid anti-Titan values 1..4 for Magnum kits. Both
// current and queued kits still fit in their four-bit equipment fields.
constexpr int secondary_code(const Loadout &kit) {
    if (kit.sidearm == pistolSlot)
        return kit.anti;
    const auto &slots = Loadout::antiSlots;
    return 1 + int(std::ranges::find(slots, kit.anti) - slots.begin());
}
constexpr Loadout roster_kit(int primary, int code, int ordnance) {
    if (code >= 1 && code <= int(Loadout::antiSlots.size()))
        return {primary, Loadout::antiSlots[code - 1], ordnance, Hero::doc, magnumSlot};
    return {primary, code, ordnance};
}
constexpr unsigned domRosterMaxBytes = (1 + maxName) + 4 + 4 + 4 + 1;
constexpr unsigned domPoseMaxBytes = 1 + 6 + 6 + 6 + 2 + 4 + 8 + 3 + 7;
constexpr unsigned doublesBytes = 4 + Match::seats * 12;
// A pending landing (6) replaces a parked walker (18). A mounted vehicle
// adds at most 8 defense bytes and 6 flight bytes but loses the 7-byte hook.
constexpr unsigned domParkedBytes = 4 + 6 + 4 + 4; // stationary, preserves both aim angles
static_assert(publicGrunts <= Match::gruntCount && Drone::downtownCount <= 64);
constexpr unsigned domHeaderBytes = 144;
static_assert(domHeaderBytes + Match::seats * (domRosterMaxBytes + 6 + 1 + maxName + 4) <=
              payloadLimit);
static_assert(domHeaderBytes + doublesBytes + Match::seats * domRosterMaxBytes +
                  (Match::seats - 1) * domPoseMaxBytes + Match::seats * domParkedBytes +
                  publicGrunts * gruntBytes <=
              payloadLimit);

// Only open maps have grunts and drones. 15/14/15 signed bits preserve
// 1/16 m positions over +/-1024 m horizontally and +/-512 m vertically.
using Packed = std::uint64_t;
Packed crowd_point(Vec3 p) {
    const auto quantize = [](float v, int bias) {
        return Packed(std::clamp(int(std::lround(v * 16.F)), -bias, bias - 1) + bias);
    };
    return quantize(p.x, 16384) | quantize(p.y, 8192) << 15 | quantize(p.z, 16384) << 29;
}
Vec3 crowd_point(Packed bits) {
    return {float(int(bits & 32767) - 16384) / 16, float(int((bits >> 15) & 16383) - 8192) / 16,
            float(int((bits >> 29) & 32767) - 16384) / 16};
}
void write_crowd(Writer &w, Packed bits) {
    w.word(unsigned(bits));
    w.word(unsigned(bits >> 32));
}
Packed read_crowd(Reader &r) {
    const Packed low = r.word();
    return low | (Packed(r.word()) << 32);
}
// The host registry has 4096 slots. Keep all 32 generation bits and
// quantize presentation velocity at half m/s, including a Harpoon dive.
void write_match_drone(Writer &w, const Drone &d) {
    Reader::require(d.id.index < 4096 && d.slot >= 0 && d.slot < Drone::downtownCount);
    const auto hp = Packed(std::clamp(int(std::lround(d.health * 2)), 1, 511));
    write_crowd(w, crowd_point(d.position) | hp << 44 | Packed(d.slot) << 53 |
                       Packed(d.diving) << 59 | Packed(d.id.index & 15) << 60);
    w.byte(d.id.index >> 4);
    w.word(d.id.generation);
    for (float v : {d.velocity.x, d.velocity.y, d.velocity.z})
        w.byte(unsigned(std::clamp(int(std::lround(v * 2)), -128, 127) + 128));
}
void read_match_drone(Reader &r, Drone &d) {
    const auto bits = read_crowd(r);
    d.position = crowd_point(bits);
    d.health = float((bits >> 44) & 511) * .5F;
    d.assign(int((bits >> 53) & 63), Drone::standard);
    d.diving = (bits >> 59) & 1;
    d.id = {unsigned(bits >> 60) | r.byte() << 4, r.word()};
    auto speed = [&] { return float(int(r.byte()) - 128) * .5F; };
    d.velocity = {speed(), speed(), speed()};
}

void write_dom_pose(Writer &w, const Player &p) {
    w.byte(static_cast<unsigned>(p.chassis));
    // Pack these into spare bits of the travel and motion words. A separate
    // word per remote player would overflow a fully occupied public packet.
    const unsigned combat = equipment_pose(p) |
                            unsigned(p.lastStand) << 11 | unsigned(p.meleePose) << 12 |
                            unsigned(p.meleeKick) << 18 | unsigned(p.crunch) << 19;
    w.point(p.feet);
    w.compact(p.velocity);
    w.angle(p.yaw);
    w.angle(p.pitch);
    w.angle(p.hullYaw);
    if (is_aircraft(p.chassis)) {
        w.angle(p.flight.heading);
        w.angle(p.flight.pitch);
        w.angle(p.flight.bank);
    }
    w.hp(p.armor);
    if (p.chassis != Chassis::pilot)
        w.hp(p.shields.charge);
    w.scalar(p.stride);
    w.word(unsigned(p.flight.grounded) | unsigned(p.jetFuel) << 1 | unsigned(p.jetTicks) << 8 |
           unsigned(p.lurch.active) << 12 | unsigned(p.flareTicks) << 19 | combat << 25);
    w.word(unsigned(p.airborne) | unsigned(p.traversal.sliding) << 1 |
           unsigned(p.traversal.low) << 2 | unsigned(p.leftBarrel) << 3 |
           unsigned(p.muzzleFlash) << 4 | unsigned(p.orbit) << 7 | unsigned(p.orbitSide < 0) << 8 |
           unsigned(p.beamCharge) << 9 | (combat >> 7) << 16);
    if (p.chassis != Chassis::pilot) {
        w.protections(p);
        w.half(static_cast<unsigned>(std::clamp(p.shieldTicks, 0, int(timerLimit))));
    }
    w.half(static_cast<unsigned>(std::clamp(p.cloakTicks, 0, int(timerLimit))));
    w.byte(static_cast<unsigned>(std::clamp(p.markedTicks, 0, 255)));
    if (p.chassis == Chassis::pilot) {
        w.byte(static_cast<unsigned>(std::clamp(p.hook.active, 0, Hook::maxTicks)));
        if (p.hook.active)
            w.point(p.hook.anchor);
    }
}

void read_dom_pose(Reader &r, Player &p, int ticks) {
    const auto previousFeet = p.feet;
    const auto chassis = static_cast<Chassis>(r.byte(deploymentCount - 1));
    const auto feet = r.point();
    if (chassis != p.chassis || lengthSquared(p.feet - feet) > 100)
        p = Player{};
    p.chassis = chassis;
    p.feet = feet;
    p.velocity = r.compact();
    p.yaw = r.angle();
    p.pitch = r.angle(2.F);
    p.hullYaw = r.angle();
    p.flight.position = p.feet + Vec3{0, 1.1F, 0};
    p.flight.velocity = p.velocity;
    if (is_aircraft(chassis)) {
        p.flight.heading = r.angle();
        p.flight.pitch = r.angle(2.F);
        p.flight.bank = r.angle(2.F);
    }
    const float maximum = frame(chassis).armor;
    const float capacity = frame(chassis).shield;
    p.armor = r.hp(maximum);
    p.shields.charge = chassis == Chassis::pilot ? 0.F : std::min(p.armor, r.hp(capacity));
    Reader::require(p.shields.charge >= 0.F &&
                    p.armor - p.shields.charge <= maximum - capacity + .13F);
    p.stride = r.scalar(1.e8F);
    const auto travel = r.word();
    p.flight.grounded = travel & 1;
    p.jetFuel = (travel >> 1) & 127;
    p.jetTicks = (travel >> 8) & 15;
    p.lurch.active = (travel >> 12) & 127;
    p.flareTicks = (travel >> 19) & 63;
    Reader::require(p.jetFuel <= Player::jetCapacity && p.jetTicks <= 13 &&
                    p.lurch.active <= (chassis == Chassis::aircraft ? Lurch::boomTicks
                                      : chassis == Chassis::pilot  ? 0 : Lurch::dashTicks) &&
                    p.flareTicks <= (is_aircraft(chassis) ? Player::flareDuration : 0));
    const auto motion = r.word();
    const auto combat = (travel >> 25) | (motion >> 16) << 7;
    Reader::equipment_pose(p, combat);
    p.lastStand = (combat >> 11) & 1;
    p.meleePose = (combat >> 12) & 63;
    p.meleeKick = (combat >> 18) & 1;
    p.crunch = combat >> 19;
    const auto movement = motion & 65535;
    Reader::require(movement < (chargeTicks << 9));
    p.beamCharge = movement >> 9;
    Reader::require(!p.beamCharge || chassis == Chassis::pilot);
    p.muzzleFlash = (movement >> 4) & 7;
    p.orbit = movement & 128;
    p.orbitSide = (movement & 256) ? -1.F : 1.F;
    Reader::require(p.muzzleFlash <= 6 && (!p.orbit || chassis == Chassis::goliath));
    p.leftBarrel = movement & 8;
    if (chassis != Chassis::pilot) {
        r.protections(p);
        p.shieldTicks = r.half(timerLimit);
    } else
        p.shieldTicks = p.barrierTicks = p.conversionTicks = 0;
    p.cloakTicks = r.half(timerLimit);
    p.markedTicks = r.byte(255);
    const bool airborne = movement & 1;
    p.traversal.sliding = movement & 2;
    p.traversal.low = movement & 4;
    p.traversal.stance = p.traversal.low ? 1.F : 0.F;
    if (airborne || p.airborne)
        p.gait = {};
    p.airborne = airborne;
    p.hook.active = chassis == Chassis::pilot ? r.byte(Hook::maxTicks) : 0;
    if (p.hook.active)
        p.hook.anchor = r.point();
    const auto &kit = frame(chassis);
    const bool walker = chassis != Chassis::pilot && !is_aircraft(chassis);
    // A remote walker may have crossed several metres of ramp since the last
    // snapshot. Keep footfall time in simulation ticks, and plant again after
    // a long gap or a dash that carries a hip out of reach of its support foot.
    if (walker && p.gait.initialized) {
        if (ticks > 12 || ticks <= 0)
            p.gait = {};
        else
            for (int i = 1; i < ticks; ++i)
                p.gait.advance(birch::lerp(previousFeet, feet, float(i) / ticks), p.hullYaw,
                               kit.height, p.velocity, chassis == Chassis::heavy, kit.speed);
        const int legs = chassis == Chassis::heavy ? 4 : 2;
        const float reach = kit.height * .76F;
        for (int i = 0; i < legs && p.gait.initialized; ++i)
            if (lengthSquared(p.gait.sole[i] - feet) > reach * reach)
                p.gait = {};
    }
    p.gait.advance(feet, p.hullYaw, kit.height, p.velocity, chassis == Chassis::heavy, kit.speed);
    if (is_aircraft(chassis)) {
        p.thrust.retarget(!p.flight.grounded);
        p.thrust.advance(stepSeconds);
    }
}

void write_match(Writer &w, Writer &own, const Match &m, int local,
                 const std::map<std::uint64_t, SquadMember> &actors) {
    if (m.map == Match::Map::olympus)
        w.datum = olympus::wireDatum;
    w.word(local);
    w.word(m.elapsed);
    w.word(m.round);
    w.word(unsigned(m.stage) | unsigned(m.online) << 3 | unsigned(m.remaining) << 4);
    // Bits 4 and 5 already carry playlist flags. Keep the original four map IDs
    // byte-compatible and put the high map bit above them.
    const auto map = unsigned(m.map);
    w.word(unsigned(m.winner + 1) | ((map & 3u) << 2) | (unsigned(m.featured) << 4) |
           (unsigned(m.deathmatch) << 5) | ((map & 4u) << 4));
    for (auto score : m.score)
        w.word(score);
    for (auto &f : m.flags) {
        w.word(f.progress + Match::full);
        w.word(f.owner + 1 + 4 * int(f.contested) + 8 * (f.airLead + 1) + 32 * (f.boost + 1));
    }
    for (auto &event : m.feed) {
        w.word(unsigned(event.source) | unsigned(event.victim) << 8 | unsigned(event.value) << 16 |
               unsigned(event.weapon) << 24);
        w.word(event.tick);
    }
    for (int id = 1; id <= m.active_seats(); ++id) {
        const auto &s = m.roster[id];
        const auto &p = actors.at(id).player;
        w.short_name(s.name);
        w.word(s.meter | int(s.vehicle) << 5 | s.human << 9 | s.ready << 10 |
               s.current.primary << 11 | secondary_code(s.current) << 15 | s.next.primary << 19 |
               secondary_code(s.next) << 23 | s.disconnected << 27 | s.participated << 28 |
               s.current.ordnance << 29 | (unsigned(s.current.hero) & 1u) << 31);
        w.word(unsigned(std::clamp(s.kills, 0, 1023)) |
               unsigned(std::clamp(s.deaths, 0, 1023)) << 10 |
               unsigned(std::clamp(s.captures, 0, 1023)) << 20 |
               (unsigned(s.current.hero) >> 1) << 30);
        w.word(s.respawn | s.drop << 10 | s.board << 18 | int(s.rejected > 0) << 25 |
               s.next.ordnance << 26 | unsigned(s.next.hero) << 28);
        w.byte(static_cast<unsigned>(std::clamp(p.critical, 0, 180)));
        if (s.drop)
            w.point(s.landing);
        if (m.results()) {
            const auto &row = m.standings[id];
            w.short_name(row.name);
            w.word(unsigned(std::clamp(row.kills, 0, 1023)) |
                   unsigned(std::clamp(row.deaths, 0, 1023)) << 10 |
                   unsigned(std::clamp(row.captures, 0, 1023)) << 20);
        } else if (id != local)
            write_dom_pose(w, p);
    }
    if (m.results())
        return;
    w.word(static_cast<unsigned>(actors.size() - m.active_seats() - m.grunts()));
    for (const auto &[id, slot] : actors)
        if (Match::parked(int(id))) {
            const auto &p = slot.player;
            // Parked walkers retain active defenses. Preserve pitch as well
            // as yaw so a Sledge's barrier still matches the host hitbox.
            const unsigned defense =
                p.dome ? 4096u + unsigned(p.dome)
                : p.chassis == Chassis::ares
                    ? unsigned(std::ceil(p.ares.overshield)) | (unsigned(p.ares.deployed) << 11)
                : p.chassis == Chassis::ion
                    ? unsigned(std::clamp(p.ion.energy, 0, IonKit::maxEnergy))
                    : unsigned(p.conversionTicks + p.barrierTicks);
            w.word(unsigned(id) | unsigned(p.chassis) << 8 | unsigned(p.muzzleFlash) << 12 |
                   unsigned(p.leftBarrel) << 15 | defense << 16 | unsigned(p.lastStand) << 29 |
                   unsigned(p.crunch > 0) << 30);
            w.point(p.feet);
            w.angle(p.yaw);
            w.angle(p.pitch);
            w.hp(p.armor);
            w.hp(p.shields.charge);
        }
    for (int id = Match::parkedLast + 1; id <= Match::parkedLast + m.grunts(); ++id) {
        const auto &p = actors.at(id).player;
        auto &out = id <= Match::parkedLast + publicGrunts ? w : own;
        const auto yaw = Packed(int(std::lround(flight::wrap(p.yaw) * 20.371833F)) & 127);
        const auto hp = Packed(std::clamp(int(std::lround(p.armor)), p.armor > 0 ? 1 : 0, 80));
        write_crowd(out, crowd_point(p.feet) | yaw << 44 | hp << 51 | Packed(p.muzzleFlash) << 58 |
                             Packed(actors.at(id).entity.generation & 7u) << 61);
    }
}

int read_match(Reader &r, Reader &own, Match &m, std::map<std::uint64_t, Player> &actors,
               const std::map<std::uint64_t, Player> &previous, int ticks) {
    const auto previousMap = m.map;
    const auto previousRound = m.round;
    m.local = r.word(Match::seats);
    Reader::require(m.local > 0);
    m.elapsed = r.word(INT_MAX);
    const auto round = r.word();
    Reader::require(round && round >= m.round);
    m.round = round;
    const auto clock = r.word((Match::lobbyTicks << 4) | 15);
    Reader::require((clock & 7) <= unsigned(Match::Stage::results));
    m.stage = Match::Stage(clock & 7);
    m.online = clock & 8;
    m.remaining = clock >> 4;
    if (m.opening())
        Reader::require(m.remaining && m.remaining <= Match::openingTicks);
    else if (m.stage == Match::Stage::lobby)
        Reader::require(m.remaining && m.online);
    else
        Reader::require(!m.remaining || (m.results() && m.online));
    const unsigned matchState = r.word(127u);
    const int winnerCode = int(matchState & 3u);
    Reader::require(winnerCode <= 2);
    m.winner = winnerCode - 1;
    Reader::require(m.results() == (m.winner >= 0));
    const unsigned mapIndex = ((matchState >> 2) & 3u) | ((matchState >> 4) & 4u);
    m.featured = (matchState & 16) != 0;
    m.deathmatch = (matchState & 32) != 0;
    const bool dedicatedTdm =
        mapIndex == unsigned(Match::Map::heavenfall) || mapIndex == unsigned(Match::Map::uplink);
    Reader::require((!m.featured || !dedicatedTdm) &&
                    (dedicatedTdm ? m.deathmatch : !m.deathmatch || m.featured));
    Reader::require(mapIndex < Match::mapCount);
    m.map = static_cast<Match::Map>(mapIndex);
    Reader::require(!m.mini_deathmatch() || !m.online);
    if (m.map == Match::Map::olympus)
        r.datum = olympus::wireDatum;
    Reader::require(m.local <= m.active_seats());
    for (auto &score : m.score)
        score = r.word(INT_MAX);
    for (auto &f : m.flags) {
        f.progress = int(r.word(2 * Match::full)) - Match::full;
        const int flags = r.word(86);
        f.airLead = ((flags >> 3) & 3) - 1;
        f.boost = (flags >> 5) - 1;
        Reader::require(f.airLead <= 1 && (f.boost < 0 || f.boost == f.airLead));
        f.owner = (flags & 3) - 1;
        Reader::require(f.owner <= 1);
        f.contested = flags & 4;
    }
    for (auto &e : m.feed) {
        const auto bits = r.word();
        const unsigned weapon = bits >> 24;
        Reader::require(weapon < weaponCount);
        e = {int(bits & 255), int((bits >> 8) & 255), int((bits >> 16) & 255),
             int(r.word(INT_MAX)), static_cast<WeaponId>(weapon)};
        Reader::require(e.source <= Match::lastActor && e.victim <= Match::pistonKill &&
                        e.value <= 10 &&
                        (e.source ? e.victim > 0 : !e.victim && !e.value && !e.tick && !weapon));
    }
    int critical = 0;
    for (int id = 1; id <= m.active_seats(); ++id) {
        auto &s = m.roster[id];
        s.name = r.short_name();
        const unsigned equipment = r.word();
        const int a = int(equipment & 0x7fffffff);
        s.disconnected = a & (1 << 27);
        s.participated = a & (1 << 28);
        s.meter = a & 31;
        s.vehicle = Chassis((a >> 5) & 15);
        s.human = a & 512;
        s.ready = a & 1024;
        s.current = roster_kit((a >> 11) & 15, (a >> 15) & 15, (a >> 29) & 3);
        s.next = roster_kit((a >> 19) & 15, (a >> 23) & 15, Loadout::fragSlot);
        Reader::require(s.current.valid() && s.next.valid() && s.meter <= Match::cost &&
                        int(s.vehicle) < deploymentCount &&
                        (!m.ground_only() || !is_aircraft(s.vehicle)));
        const unsigned tally = r.word();
        s.current.hero = Hero((equipment >> 31) | (tally >> 30) << 1);
        Reader::require(s.current.valid());
        s.kills = int(tally & 1023);
        s.deaths = int((tally >> 10) & 1023);
        s.captures = int((tally >> 20) & 1023);
        const int times = int(r.word(0x7fffffffu));
        s.next.ordnance = (times >> 26) & 3;
        s.next.hero = Hero(times >> 28);
        Reader::require(s.next.valid());
        s.respawn = times & 1023;
        s.drop = (times >> 10) & 255;
        s.board = (times >> 18) & 127;
        s.rejected = (times >> 25) & 1;
        const int burn = int(r.byte(180));
        s.landing = s.drop ? r.point() : Vec3{};
        if (id == m.local)
            critical = burn;
        if (m.results()) {
            auto &row = m.standings[id];
            row.name = r.short_name();
            const unsigned finalStats = r.word((1u << 30) - 1);
            row.kills = finalStats & 1023;
            row.deaths = (finalStats >> 10) & 1023;
            row.captures = finalStats >> 20;
        } else if (id != m.local) {
            auto &p = actors[id];
            if (previous.contains(id))
                p = previous.at(id);
            read_dom_pose(r, p, ticks);
            p.actor = id;
            p.critical = burn;
            p.callsign = s.name;
        }
    }
    if (m.results())
        return critical;
    for (auto count = r.word(m.active_seats()); count; --count) {
        const auto bits = r.word((1u << 31) - 1);
        const int id = bits & 255;
        Reader::require(Match::parked(id) && Match::owner(id) <= m.active_seats() &&
                        !actors.contains(id) && ((bits >> 8) & 15) < deploymentCount);
        auto &p = actors[id];
        if (previous.contains(id))
            p = previous.at(id);
        p.actor = id;
        p.chassis = Chassis((bits >> 8) & 15);
        p.muzzleFlash = (bits >> 12) & 7;
        p.leftBarrel = bits & (1u << 15);
        const auto packedDefense = (bits >> 16) & 8191;
        p.dome = packedDefense >= 4096 ? packedDefense - 4096 : 0;
        Reader::require(p.dome <= 600);
        p.lastStand = (bits >> 29) & 1;
        p.crunch = (bits >> 30) ? 12 : 0;
        p.parked = true;
        const auto defense = p.dome ? 0u : packedDefense;
        p.ares = {};
        p.ion = {};
        if (p.chassis == Chassis::ares) {
            p.ares.overshield = float(defense & 2047);
            p.ares.deployed = defense & 2048;
            Reader::require(p.ares.overshield <= AresKit::capacity);
        } else if (p.chassis == Chassis::ion) {
            p.ion.energy = int(defense);
            Reader::require(p.ion.energy <= IonKit::maxEnergy);
        } else
            Reader::require(defense <= (p.chassis == Chassis::light   ? 240U
                                        : p.chassis == Chassis::heavy ? 420U
                                                                      : 0U));
        p.conversionTicks = p.chassis == Chassis::light ? defense : 0;
        p.barrierTicks = p.chassis == Chassis::heavy ? defense : 0;
        p.feet = r.point();
        p.velocity = {};
        p.yaw = p.hullYaw = r.angle();
        p.pitch = r.angle(2.F);
        const auto &spec = frame(p.chassis);
        p.armor = r.hp(spec.armor);
        p.shields.charge = std::min(p.armor, r.hp(spec.shield));
        Reader::require(p.shields.charge >= 0.F &&
                        p.armor - p.shields.charge <= spec.armor - spec.shield + .13F);
        p.stride = 0.F;
        p.callsign = "Parked";
        p.gait.advance(p.feet, p.hullYaw, spec.height, p.velocity, p.chassis == Chassis::heavy,
                       spec.speed);
    }
    for (int id = Match::parkedLast + 1; id <= Match::parkedLast + m.grunts(); ++id) {
        auto &p = actors[id];
        const auto bits = read_crowd(id <= Match::parkedLast + publicGrunts ? r : own);
        const auto feet = crowd_point(bits);
        const float yaw = flight::wrap(float((bits >> 44) & 127) * .049087385F);
        const float hp = float((bits >> 51) & 127);
        const auto life = unsigned(bits >> 61);
        Reader::require(hp <= 80.F && ((bits >> 58) & 7) <= 6);
        // Keep independent footfalls even on the first snapshot of a group.
        p.stride = float((id * 17 + life * 13) % 31) * .072F;
        const auto last = previous.find(id);
        if (previousMap == m.map && ticks > 0 && ticks <= 12 && hp > 0 && last != previous.end() &&
            last->second.armor > 0 && last->second.gruntLife == life) {
            auto delta = feet - last->second.feet;
            delta.y = 0;
            const auto velocity = delta * (60.F / float(ticks));
            if (lengthSquared(velocity) < 18.F * 18.F &&
                std::abs(feet.y - last->second.feet.y) < 1.F) {
                p.velocity = velocity;
                p.stride = last->second.stride + length(delta);
                p.gait = last->second.gait;
            }
        }
        // The fixed grunt slots omit the chassis byte. They always represent infantry.
        p.chassis = Chassis::pilot;
        p.gruntLife = life;
        p.actor = id;
        p.callsign = "Grunt";
        p.feet = feet;
        p.yaw = p.hullYaw = yaw;
        p.armor = hp;
        p.muzzleFlash = int((bits >> 58) & 7);
        const auto &spec = frame(p.chassis);
        p.gait.advance(feet, yaw, spec.height, p.velocity, false, spec.speed);
    }
    // Use the same replicated muzzle flashes as remote gun audio. Only a new
    // flash moves the contact. Respawns and round changes discard old pings.
    for (auto &[id, p] : actors) {
        p.radarTicks = 0;
        if (p.armor <= 0 || p.parked)
            continue;
        const auto it = previous.find(id);
        if (previousRound == m.round && previousMap == m.map && it != previous.end()) {
            const auto &old = it->second;
            if (old.armor > 0 && old.chassis == p.chassis && old.gruntLife == p.gruntLife &&
                old.callsign == p.callsign) {
                p.radarTicks = std::max(0, old.radarTicks - ticks);
                p.radarOrigin = old.radarOrigin;
                if (p.muzzleFlash <= old.muzzleFlash - ticks)
                    continue;
            }
        }
        if (p.muzzleFlash) {
            p.radarTicks = Player::radarLifetime;
            p.radarOrigin = p.feet;
        }
    }
    return critical;
}
void write_doubles(Writer &w, const Game &game) {
    if (game.match().results()) {
        w.word(0);
        return;
    }
    unsigned mask = 0;
    for (const auto &[id, copy] : game.doubles())
        mask |= 1u << (id - Game::doubleBase - 1);
    w.word(mask);
    for (const auto &[id, copy] : game.doubles()) {
        const auto &p = copy.body;
        const unsigned age = unsigned(game.tick() - copy.born);
        Reader::require(age < 720);
        w.point(p.feet);
        w.byte(unsigned(int(std::lround(flight::wrap(p.yaw) * 40.743665F))) & 255);
        w.byte(unsigned(std::clamp(int(std::lround(p.pitch * 64)) + 128, 0, 255)));
        w.word(age | (unsigned(copy.generation) & 16383u) << 10 | unsigned(p.selected) << 24 |
               unsigned(copy.moving) << 28 | unsigned(p.airborne) << 29 |
               unsigned(p.traversal.low) << 30 | unsigned(p.traversal.sliding) << 31);
    }
}

void read_doubles(Reader &r, const Match &m, int tick, std::map<int, PilotDouble> &copies) {
    copies.clear();
    const auto mask = r.word(m.active_seats() == 32 ? ~0u : (1u << m.active_seats()) - 1);
    for (int owner = 1; owner <= m.active_seats(); ++owner) {
        if (!(mask & (1u << (owner - 1))))
            continue;
        const int actor = Game::doubleBase + owner;
        auto &copy = copies[actor];
        auto &p = copy.body;
        p.actor = actor;
        p.callsign = m.roster[owner].name;
        p.chassis = Chassis::pilot;
        p.armor = frame(p.chassis).armor;
        p.feet = r.point();
        p.yaw = p.hullYaw = float(r.byte()) / 40.743665F;
        p.pitch = float(int(r.byte()) - 128) / 64.F;
        const auto bits = r.word();
        const int age = int(bits & 1023);
        copy.born = tick - age;
        copy.generation = (bits >> 10) & 16383;
        p.selected = (bits >> 24) & 15;
        Reader::require(age < 720 && copy.born >= 0 && p.selected < pilotSlots);
        copy.moving = (bits >> 28) & 1;
        p.airborne = (bits >> 29) & 1;
        p.traversal.low = (bits >> 30) & 1;
        p.traversal.sliding = (bits >> 31) & 1;
        p.traversal.stance = p.traversal.low ? 1.F : 0.F;
        p.stride = float(age) * .12F;
        if (copy.moving)
            p.velocity = Vec3{std::sin(p.yaw), 0, -std::cos(p.yaw)} * 7.2F;
    }
}
} // namespace
