// Snapshot maxima: 20 score rows, 19 other controllers, 20 parked
// walkers and 20 grunts. Compact fixed-point poses keep 10v10 within 4,096 B.
namespace {
using Match = DominationMatch;
constexpr unsigned domRosterMaxBytes = (1 + maxName) + 4 + 4 + 4 + 1 + 6;
constexpr unsigned domPoseMaxBytes = 1 + 6 + 6 + 12 + 4 + 4 + 12 + 6 + 6;
constexpr unsigned domExtraMaxBytes = 4 + 6 + 6 + 4 + 4 + 4;
static_assert(140 + Match::seats * domRosterMaxBytes + (Match::seats - 1) * domPoseMaxBytes +
                  (Match::lastActor - Match::seats) * domExtraMaxBytes +
                  Drone::downtownCount * droneBytes <=
              payloadLimit);

void write_dom_pose(Writer &w, const Player &p) {
    w.byte(static_cast<unsigned>(p.chassis));
    w.compact(p.feet);
    w.compact(p.velocity);
    w.angle(p.yaw);
    w.angle(p.pitch);
    w.angle(p.hullYaw);
    w.angle(p.flight.heading);
    w.angle(p.flight.pitch);
    w.angle(p.flight.bank);
    w.hp(p.armor);
    w.hp(p.shields.charge);
    w.scalar(p.stride);
    w.word(unsigned(p.flight.grounded) | unsigned(p.jetFuel) << 1 | unsigned(p.jetTicks) << 8 |
           unsigned(p.lurch.active) << 12 | unsigned(p.flareTicks) << 19);
    w.word(unsigned(p.airborne) | unsigned(p.traversal.sliding) << 1 |
           unsigned(p.traversal.low) << 2 | unsigned(p.leftBarrel) << 3 |
           unsigned(p.muzzleFlash) << 4 | unsigned(p.orbit) << 7 |
           unsigned(p.orbitSide < 0) << 8 | unsigned(p.beamCharge) << 9);
    w.protections(p);
    w.half(static_cast<unsigned>(std::clamp(p.shieldTicks, 0, int(timerLimit))));
    w.half(static_cast<unsigned>(std::clamp(p.cloakTicks, 0, int(timerLimit))));
    w.byte(static_cast<unsigned>(std::clamp(p.markedTicks, 0, 255)));
    w.byte(static_cast<unsigned>(std::clamp(p.hook.active, 0, Hook::maxTicks)));
    if (p.hook.active)
        w.compact(p.hook.anchor);
}

void read_dom_pose(Reader &r, Player &p) {
    const auto chassis = static_cast<Chassis>(r.byte(deploymentCount - 1));
    const auto feet = r.compact();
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
    p.flight.heading = r.angle();
    p.flight.pitch = r.angle(2.F);
    p.flight.bank = r.angle(2.F);
    const float maximum = frame(chassis).armor;
    const float capacity = frame(chassis).shield;
    p.armor = r.hp(maximum);
    p.shields.charge = std::min(p.armor, r.hp(capacity));
    Reader::require(p.shields.charge >= 0.F &&
                    p.armor - p.shields.charge <= maximum - capacity + .13F);
    p.stride = r.scalar(1.e8F);
    const auto travel = r.word((1u << 25) - 1);
    p.flight.grounded = travel & 1;
    p.jetFuel = (travel >> 1) & 127;
    p.jetTicks = (travel >> 8) & 15;
    p.lurch.active = (travel >> 12) & 127;
    p.flareTicks = travel >> 19;
    Reader::require(p.jetFuel <= Player::jetCapacity && p.jetTicks <= 13 &&
                    p.lurch.active <= (chassis == Chassis::aircraft ? Lurch::boomTicks
                                      : chassis == Chassis::pilot  ? 0 : Lurch::dashTicks) &&
                    p.flareTicks <= (is_aircraft(chassis) ? Player::flareDuration : 0));
    const auto movement = r.word((chargeTicks << 9) - 1);
    p.beamCharge = movement >> 9;
    Reader::require(!p.beamCharge || chassis == Chassis::pilot);
    p.muzzleFlash = (movement >> 4) & 7;
    p.orbit = movement & 128;
    p.orbitSide = (movement & 256) ? -1.F : 1.F;
    Reader::require(p.muzzleFlash <= 6 && (!p.orbit || chassis == Chassis::goliath));
    p.leftBarrel = movement & 8;
    r.protections(p);
    p.shieldTicks = r.half(timerLimit);
    p.cloakTicks = r.half(timerLimit);
    p.markedTicks = r.byte(255);
    const bool airborne = movement & 1;
    p.traversal.sliding = movement & 2;
    p.traversal.low = movement & 4;
    p.traversal.stance = p.traversal.low ? 1.F : 0.F;
    if (airborne || p.airborne)
        p.gait = {};
    p.airborne = airborne;
    p.hook.active = r.byte(Hook::maxTicks);
    if (p.hook.active)
        p.hook.anchor = r.compact();
    p.gait.advance(p.feet, p.hullYaw, frame(chassis).height, p.velocity,
                   chassis == Chassis::heavy, frame(chassis).speed);
    if (is_aircraft(chassis)) {
        p.thrust.retarget(!p.flight.grounded);
        p.thrust.advance(stepSeconds);
    }
}

void write_match(Writer &w, const Match &m, int local,
                 const std::map<std::uint64_t, SquadMember> &actors) {
    w.word(local);
    w.word(m.elapsed);
    w.word(m.intermission);
    w.word(m.winner + 1);
    for (auto score : m.score)
        w.word(score);
    for (auto &f : m.flags) {
        w.word(f.progress + Match::full);
        w.word(f.owner + 1 + 4 * int(f.contested));
    }
    for (auto &event : m.feed) {
        w.word(unsigned(event.source) | unsigned(event.victim) << 8 | unsigned(event.value) << 16 |
               unsigned(event.weapon) << 24);
        w.word(event.tick);
    }
    for (int id = 1; id <= Match::seats; ++id) {
        const auto &s = m.roster[id];
        const auto &p = actors.at(id).player;
        w.short_name(s.name);
        w.word(s.meter | int(s.vehicle) << 5 | s.human << 8 | s.ready << 9 |
               s.current.primary << 10 | s.current.anti << 14 | s.next.primary << 18 |
               s.next.anti << 22);
        w.word(unsigned(std::clamp(s.kills, 0, 1023)) |
               unsigned(std::clamp(s.deaths, 0, 1023)) << 10 |
               unsigned(std::clamp(s.captures, 0, 1023)) << 20);
        w.word(s.respawn | s.drop << 10 | s.board << 18 | int(s.rejected > 0) << 25);
        w.byte(static_cast<unsigned>(std::clamp(p.critical, 0, 180)));
        w.compact(s.landing);
        if (id != local)
            write_dom_pose(w, p);
    }
    w.word(static_cast<unsigned>(actors.size() - Match::seats));
    for (const auto &[id, slot] : actors)
        if (id > Match::seats) {
            const auto &p = slot.player;
            // Parked walkers retain active defenses. Preserve pitch as well
            // as yaw so a Sledge's barrier still matches the host hitbox.
            const unsigned defense = p.chassis == Chassis::ares
                                         ? unsigned(std::ceil(p.ares.overshield)) |
                                               (unsigned(p.ares.deployed) << 11)
                                         : unsigned(p.conversionTicks + p.barrierTicks);
            w.word(unsigned(id) | unsigned(p.chassis) << 8 | unsigned(p.muzzleFlash) << 12 |
                   unsigned(p.leftBarrel) << 15 | defense << 16);
            w.compact(p.feet);
            w.compact(p.velocity);
            w.angle(p.yaw);
            if (Match::parked(int(id)))
                w.angle(p.pitch);
            w.hp(p.armor);
            w.hp(p.shields.charge);
            w.scalar(p.stride);
        }
}

int read_match(Reader &r, Match &m, std::map<std::uint64_t, Player> &actors,
               const std::map<std::uint64_t, Player> &previous) {
    m.local = r.word(Match::seats);
    Reader::require(m.local > 0);
    m.elapsed = r.word(INT_MAX);
    m.intermission = r.word(600);
    m.winner = int(r.word(2)) - 1;
    for (auto &score : m.score)
        score = r.word(INT_MAX);
    for (auto &f : m.flags) {
        f.progress = int(r.word(2 * Match::full)) - Match::full;
        const int flags = r.word(6);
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
        Reader::require(e.source <= Match::lastActor && e.victim <= Match::lastActor &&
                        e.value <= 10 &&
                        (e.source ? e.victim > 0 : !e.victim && !e.value && !e.tick && !weapon));
    }
    int critical = 0;
    for (int id = 1; id <= Match::seats; ++id) {
        auto &s = m.roster[id];
        s.name = r.short_name();
        const int a = r.word((1 << 26) - 1);
        s.meter = a & 31;
        s.vehicle = Chassis((a >> 5) & 7);
        s.human = a & 256;
        s.ready = a & 512;
        s.current = {(a >> 10) & 15, (a >> 14) & 15};
        s.next = {(a >> 18) & 15, (a >> 22) & 15};
        Reader::require(s.current.valid() && s.next.valid() && s.meter <= Match::cost &&
                        int(s.vehicle) < deploymentCount);
        const unsigned tally = r.word((1u << 30) - 1);
        s.kills = int(tally & 1023);
        s.deaths = int((tally >> 10) & 1023);
        s.captures = int((tally >> 20) & 1023);
        const int times = r.word((1 << 26) - 1);
        s.respawn = times & 1023;
        s.drop = (times >> 10) & 255;
        s.board = (times >> 18) & 127;
        s.rejected = times >> 25;
        const int burn = int(r.byte(180));
        s.landing = r.compact();
        if (id == m.local)
            critical = burn;
        else {
            auto &p = actors[id];
            if (previous.contains(id))
                p = previous.at(id);
            read_dom_pose(r, p);
            p.actor = id;
            p.critical = burn;
            p.callsign = s.name;
        }
    }
    for (auto count = r.word(Match::lastActor - Match::seats); count; --count) {
        const auto bits = r.word((1u << 28) - 1);
        const int id = bits & 255;
        Reader::require(id > Match::seats && id <= Match::lastActor && !actors.contains(id) &&
                        ((bits >> 8) & 15) < deploymentCount);
        auto &p = actors[id];
        if (previous.contains(id))
            p = previous.at(id);
        p.actor = id;
        p.chassis = Chassis((bits >> 8) & 15);
        p.muzzleFlash = (bits >> 12) & 7;
        p.leftBarrel = bits & (1u << 15);
        const auto defense = bits >> 16;
        p.ares = {};
        if (p.chassis == Chassis::ares) {
            p.ares.overshield = float(defense & 2047);
            p.ares.deployed = defense & 2048;
            Reader::require(p.ares.overshield <= AresKit::capacity);
        } else
            Reader::require(defense <= (p.chassis == Chassis::light   ? 240U
                                    : p.chassis == Chassis::heavy ? 420U
                                                                  : 0U));
        p.conversionTicks = p.chassis == Chassis::light ? defense : 0;
        p.barrierTicks = p.chassis == Chassis::heavy ? defense : 0;
        p.feet = r.compact();
        p.velocity = r.compact();
        p.yaw = p.hullYaw = r.angle();
        p.pitch = Match::parked(id) ? r.angle(2.F) : 0.F;
        const auto &spec = frame(p.chassis);
        p.armor = r.hp(spec.armor);
        p.shields.charge = std::min(p.armor, r.hp(spec.shield));
        Reader::require(p.shields.charge >= 0.F &&
                        p.armor - p.shields.charge <= spec.armor - spec.shield + .13F);
        p.stride = r.scalar(1.e8F);
        p.callsign = Match::parked(id) ? "Parked" : "Grunt";
        p.gait.advance(p.feet, p.hullYaw, spec.height, p.velocity, p.chassis == Chassis::heavy,
                       spec.speed);
    }
    return critical;
}
} // namespace
