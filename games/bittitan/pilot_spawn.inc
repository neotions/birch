// Host only. A flag's own floor matters on stacked objectives and under gantries.
// The exterior terrain height can be on a different storey.
std::optional<Vec3> Game::pilot_pad(int id, int location) const {
    const auto &spawn = match_.roster[id].spawn;
    const bool home = location == Match::home;
    const auto center = home ? home_pad(id) : match_.flag_pos(location);
    const auto &spec = frame(Chassis::pilot);
    birch::MotorConfig config;
    config.radius = spec.radius;
    config.standing_height = spec.height;
    birch::CharacterMotor probe(arena_->physics(), config, home_pad(id));
    const auto clear = [&](Vec3 feet) {
        for (const auto &[actor, slot] : squad_) {
            const auto &p = slot.player;
            if (actor == unsigned(id) || p.armor <= 0)
                continue;
            const float gap = frame(p.chassis).radius + spec.radius + .4F;
            if (lengthSquared(horizontal(feet - p.feet)) < gap * gap &&
                feet.y < p.feet.y + frame(p.chassis).height && p.feet.y < feet.y + spec.height)
                return false;
        }
        for (const auto &seat : match_.roster)
            if (seat.drop && lengthSquared(feet - seat.landing) < 49.F)
                return false;
        return probe.teleport(feet);
    };
    // Keep the location shown in the descent unless another actor reached it first.
    if (spawn.descent && clear(spawn.feet))
        return spawn.feet;
    if (home && clear(center))
        return center;
    for (float radius : {3.F, 5.F, 8.F, 10.F}) {
        for (int i = 0; i < 16; ++i) {
            const float angle = float((id * 5 + i) % 16) * (flight::halfPi / 4.F);
            auto at = center + Vec3{radius * std::cos(angle), 0, radius * std::sin(angle)};
            if (!arena_->inside(at, 1.F))
                continue;
            if (arena_->mountain())
                at.y = arena_->ground(at.x, at.z);
            const auto hit = arena_->physics().raycast(raised(at, 2.F), {0, -4.F, 0});
            if (!hit || hit->normal.y < .8F)
                continue;
            const auto feet = raised(hit->position, .12F);
            if (clear(feet))
                return feet;
        }
    }
    return {};
}

// Commit after capture_flags so a same-tick neutralization or air tie wins.
// A waiting human is never an active pilot with their controls disabled.
void Game::advance_spawns() {
    for (int id = 1; id <= match_.active_seats(); ++id) {
        auto &seat = match_.roster[id];
        auto &spawn = seat.spawn;
        if (!spawn.pending() || spawn.location < 0)
            continue;
        if (seat.disconnected || !match_.can_spawn(id, spawn.location)) {
            spawn.cancel();
            continue;
        }
        if (!spawn.joining() && seat.respawn > Match::descentTicks)
            continue;
        if (!spawn.descent) {
            if (const auto pad = pilot_pad(id, spawn.location)) {
                spawn.feet = *pad;
                spawn.descent = Match::descentTicks;
            } else
                spawn.cancel();
            continue;
        }
        if (spawn.descent > 1) {
            --spawn.descent;
            continue;
        }
        const auto pad = pilot_pad(id, spawn.location);
        if (!pad) {
            spawn.cancel();
            continue;
        }
        if (spawn.joining()) {
            replace_seat(id, seat.name, seat.next, pad);
        } else {
            spawn = {};
            spawn_actor(id, Chassis::pilot, *pad);
        }
    }
}
