// Snapshot maxima: 12 score rows, 11 other controllers, 12 parked
// walkers and 16 grunts. Reuse full poses only for active controllers.
namespace {
using Match = DominationMatch;
static_assert(192 + 12 * (4 + maxName + 40) + 11 * maxPoseBytes + 28 * 36 +
                  Drone::downtownCount * droneBytes <=
              payloadLimit);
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
    for (int id = 1; id <= 12; ++id) {
        const auto &s = m.roster[id];
        const auto &p = actors.at(id).player;
        w.name(s.name);
        w.word(s.meter | int(s.vehicle) << 5 | s.human << 8 | s.ready << 9 |
               s.current.primary << 10 | s.current.anti << 14 | s.next.primary << 18 |
               s.next.anti << 22);
        w.word(s.kills);
        w.word(s.deaths);
        w.word(s.captures);
        w.word(s.respawn | s.drop << 10 | s.board << 18 | int(s.rejected > 0) << 25);
        w.word(p.critical);
        w.compact(s.landing);
        if (id != local)
            w.pose(p);
    }
    w.word(static_cast<unsigned>(actors.size() - 12));
    for (const auto &[id, slot] : actors)
        if (id > 12) {
            const auto &p = slot.player;
            // Parked walkers retain active defenses. Preserve pitch as well
            // as yaw so a Sledge's barrier still matches the host hitbox.
            w.word(unsigned(id) | unsigned(p.chassis) << 8 | unsigned(p.muzzleFlash) << 12 |
                   unsigned(p.leftBarrel) << 15 | unsigned(p.conversionTicks + p.barrierTicks) << 16);
            w.compact(p.feet);
            w.compact(p.velocity);
            w.scalar(p.yaw);
            if (id <= 24)
                w.scalar(p.pitch);
            w.scalar(p.armor);
            w.scalar(p.shields.charge);
            w.scalar(p.stride);
        }
}
int read_match(Reader &r, Match &m, std::map<std::uint64_t, Player> &actors,
               const std::map<std::uint64_t, Player> &previous) {
    m.local = r.word(12);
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
        Reader::require(e.source <= 40 && e.victim <= 40 && e.value <= 10 &&
                        (e.source ? e.victim > 0 : !e.victim && !e.value && !e.tick && !weapon));
    }
    int critical = 0;
    for (int id = 1; id <= 12; ++id) {
        auto &s = m.roster[id];
        s.name = r.name();
        const int a = r.word((1 << 26) - 1);
        s.meter = a & 31;
        s.vehicle = Chassis((a >> 5) & 7);
        s.human = a & 256;
        s.ready = a & 512;
        s.current = {(a >> 10) & 15, (a >> 14) & 15};
        s.next = {(a >> 18) & 15, (a >> 22) & 15};
        Reader::require(s.current.valid() && s.next.valid() && s.meter <= 20 &&
                        int(s.vehicle) < deploymentCount);
        s.kills = r.word(INT_MAX);
        s.deaths = r.word(INT_MAX);
        s.captures = r.word(INT_MAX);
        const int times = r.word((1 << 26) - 1);
        s.respawn = times & 1023;
        s.drop = (times >> 10) & 255;
        s.board = (times >> 18) & 127;
        s.rejected = times >> 25;
        const int burn = r.word(180);
        s.landing = r.compact();
        if (id == m.local)
            critical = burn;
        else {
            auto &p = actors[id];
            if (previous.contains(id))
                p = previous.at(id);
            r.pose(p);
            p.actor = id;
            p.critical = burn;
            p.callsign = s.name;
        }
    }
    for (auto count = r.word(28); count; --count) {
        const auto bits = r.word((1u << 25) - 1);
        const int id = bits & 255;
        Reader::require(id > 12 && id <= 40 && !actors.contains(id) &&
                        ((bits >> 8) & 15) < deploymentCount);
        auto &p = actors[id];
        if (previous.contains(id))
            p = previous.at(id);
        p.actor = id;
        p.chassis = Chassis((bits >> 8) & 15);
        p.muzzleFlash = (bits >> 12) & 7;
        p.leftBarrel = bits & (1u << 15);
        const auto defense = bits >> 16;
        Reader::require(defense <= (p.chassis == Chassis::light   ? 240U
                                    : p.chassis == Chassis::heavy ? 420U
                                                                  : 0U));
        p.conversionTicks = p.chassis == Chassis::light ? defense : 0;
        p.barrierTicks = p.chassis == Chassis::heavy ? defense : 0;
        p.feet = r.compact();
        p.velocity = r.compact();
        p.yaw = p.hullYaw = r.scalar();
        p.pitch = id <= 24 ? r.scalar(2.F) : 0.F;
        const auto &spec = frame(p.chassis);
        p.armor = r.scalar(spec.armor);
        p.shields.charge = r.scalar(spec.shield);
        Reader::require(p.shields.charge >= 0.F && p.shields.charge <= p.armor &&
                        p.armor - p.shields.charge <= spec.armor - spec.shield + .01F);
        p.stride = r.scalar(1.e8F);
        p.callsign = id <= 24 ? "Parked" : "Grunt";
        p.gait.advance(p.feet, p.hullYaw, spec.height, p.velocity, p.chassis == Chassis::heavy,
                       spec.speed);
    }
    return critical;
}
} // namespace
