namespace {
void write_match(Writer &w, const Match &m, int local) {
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
    // Split the points byte between the award and the chassis at impact.
    static_assert(deploymentCount <= 16);
    for (auto &event : m.feed) {
        w.word(unsigned(event.source) | unsigned(event.victim) << 8 | unsigned(event.value) << 16 |
               unsigned(event.destroyed) << 20 | unsigned(event.weapon) << 24);
        w.word(event.tick);
    }
}
void read_match(Reader &r, Match &m) {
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
        const unsigned chassis = (bits >> 20) & 15;
        Reader::require(weapon < weaponCount && chassis < deploymentCount);
        e = {int(bits & 255), int((bits >> 8) & 255), int((bits >> 16) & 15),
             int(r.word(INT_MAX)), static_cast<WeaponId>(weapon), static_cast<Chassis>(chassis)};
        Reader::require(e.source <= Match::lastActor && e.victim <= Match::pistonKill &&
                        !Match::grunt(e.victim) && e.value <= 10 &&
                        (e.value == 10 || e.destroyed == Chassis::pilot) &&
                        (e.source ? e.victim > 0 : !e.victim && !e.value && !e.tick && !weapon));
    }
}
} // namespace
