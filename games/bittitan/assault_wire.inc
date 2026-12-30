// Assault owns its objective stream. Only the pilot and NPC records are shared.
namespace {
void write_assault(Writer &w, const Game &game, int local) {
    const auto &m = game.match();
    const auto &a = *game.assault_state();
    w.byte(local);
    w.word(m.round);
    w.byte(unsigned(game.phase()));
    w.word(a.brains[local].death);
    w.byte(a.stage);
    w.byte(a.line);
    w.word(a.stageStart);
    w.word(a.time);
    w.byte(unsigned(a.open) | unsigned(a.lower) << 1 | unsigned(a.upper) << 2);
    w.byte(a.dock + 1);
    for (float progress : a.progress)
        w.scalar(progress);
    for (const auto &device : a.devices) {
        w.point(device.pos);
        w.word(device.until);
    }
    for (const auto &target : a.targets) {
        w.point(target.pos);
        w.point(target.aim);
        w.scalar(std::max(0.F, target.hp));
        w.word(target.volleys);
        w.word(target.lastVolley + 100);
        w.word(target.lastCannon + assault::cannonReload);
    }
    for (const auto &tank : a.tanks)
        w.scalar(std::max(0.F, tank.hp));
    const auto shots = std::min<size_t>(a.shots.size(), 16);
    w.byte(unsigned(shots));
    for (size_t i = a.shots.size() - shots; i < a.shots.size(); ++i) {
        const auto &s = a.shots[i];
        w.point(s.from);
        w.point(s.to);
        w.byte(unsigned(s.team) | unsigned(s.cannon) << 1);
        w.word(s.tick);
    }
}

Phase read_assault(Reader &r, Match &m, assault::MatchState &a, int tick,
                   birch::PhysicsWorld &physics) {
    m.local = int(r.byte(assault::MatchState::pilots));
    const auto round = r.word();
    Reader::require(m.local && round && round >= m.round);
    m.round = round;
    m.online = true;
    m.elapsed = tick;
    const auto phase = Phase(r.byte(unsigned(Phase::defeat)));
    a.brains[m.local].death = int(r.word(tick));
    a.stage = int(r.byte(6));
    a.line = int(r.byte(assault::MatchState::approaches[a.stage]));
    a.stageStart = int(r.word(tick));
    a.time = int(r.word(INT_MAX));
    const auto flags = r.byte(7);
    a.open = flags & 1;
    a.lower = flags & 2;
    a.upper = flags & 4;
    a.dock = int(r.byte(4)) - 1;
    for (auto &progress : a.progress) {
        progress = r.scalar(1);
        Reader::require(progress >= 0);
    }
    for (auto &device : a.devices) {
        device.pos = r.point();
        device.until = int(r.word(INT_MAX));
        if (device.solid)
            (void)device.solid->translate_to(device.pos - device.size * .5F);
    }
    for (auto &target : a.targets) {
        target.pos = r.point();
        target.aim = r.point();
        target.hp = r.scalar();
        target.volleys = int(r.word(INT_MAX));
        target.lastVolley = int(r.word(INT_MAX)) - 100;
        target.lastCannon = int(r.word(INT_MAX)) - assault::cannonReload;
    }
    for (auto &tank : a.tanks) {
        tank.hp = r.scalar(assault::Tank::health);
        if (!tank.hp)
            tank.solid.reset();
        else if (!tank.solid) {
            const Vec3 hull{4.1F, 6.5F, 4.1F};
            const auto center = tank.site.pos - Vec3{0, .5F, 0};
            tank.solid = std::make_unique<birch::SolidBox>(
                physics, birch::Aabb{center - hull, center + hull});
        }
    }
    a.shots.resize(r.byte(16));
    for (auto &s : a.shots) {
        s.from = r.point();
        s.to = r.point();
        const auto bits = r.byte(3);
        s.team = int(bits & 1);
        s.cannon = bits & 2;
        s.tick = int(r.word(tick));
    }
    if (phase != Phase::active && Match::team(m.local))
        return phase == Phase::victory ? Phase::defeat : Phase::victory;
    return phase;
}
} // namespace
