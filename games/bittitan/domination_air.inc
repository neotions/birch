// Air control belongs to the flag. Drone slots and seats survive a respawn,
// so qualification must also match the lifetime of the aircraft.
void Game::count_air() {
    using Rules = DominationMatch;
    std::array<int, Rules::flagCount> lead{};
    const auto count = [&](int slot, birch::EntityHandle life, Vec3 pos, int team, int weight) {
        auto &a = airPresence_[slot];
        if (a.life != life || !weight)
            a = {};
        if (!weight)
            return;
        for (int k = 0; k < Rules::flagCount; ++k) {
            const Vec3 delta = pos - match_.flag_pos(k);
            const float radius = a.flag == k && a.ticks == 60 ? 45.F : 35.F;
            if (delta.y < 15.F || delta.y > 200.F ||
                lengthSquared(horizontal(delta)) > radius * radius)
                continue;
            a = {k, a.flag == k ? std::min(60, a.ticks + 1) : 1, life};
            if (a.ticks == 60)
                lead[k] += team ? -weight : weight;
            return;
        }
        a = {};
    };
    for (int id = 1; id <= Rules::seats; ++id) {
        if (!squad_.contains(id)) {
            airPresence_[id - 1] = {};
            continue;
        }
        const auto &seat = squad_.at(id);
        const auto &p = seat.player;
        const bool dart = p.chassis == Chassis::aircraft && !p.flight.grounded && p.armor > 0 &&
                          !p.critical && !p.cloakTicks;
        count(id - 1, seat.entity, p.flight.position, Rules::team(id), dart ? 3 : 0);
    }
    for (const auto &d : drones_)
        if (d.hornet)
            count(Rules::seats + d.slot, d.id, d.position, d.team, d.health > 0 ? 1 : 0);
    for (int k = 0; k < Rules::flagCount; ++k)
        match_.flags[k].airLead = lead[k] > 0 ? 0 : lead[k] < 0 ? 1 : -1;
}

Vec3 Game::launch_pad(const Drone &d, int attempt) const {
    const int flightId = d.slot % 12 / 3;
    const int goal = flightId < 3 ? flightId + 1 : d.team * 4;
    const auto origin = match_.flag_pos(goal);
    const float side = d.team ? 1.F : -1.F;
    const float wing = float(d.slot % 3 - 1);
    const float lane = ((match_.elapsed / 480 + attempt) % 2 ? 1.F : -1.F);
    return origin + Vec3{side * (60.F + 7.F * std::abs(wing)),
                         108.F + wing * 7.F + float(attempt) * 10.F, lane * (17.F + 8.F * wing)};
}

void Game::end_pass(Drone &d) {
    d.diving = false;
    d.egressUntil = tick_ + 120;
    d.steering = normalized(d.escape - d.position) * 24.F;
}

void Game::steer_fighter(Drone &d) {
    const auto &physics = arena_->physics();
    const int flightId = d.slot % 12 / 3;
    const float wing = float(d.slot % 3 - 1);
    const float side = d.team ? 1.F : -1.F;
    // Three standing patrols and a reserve. Decide together every four seconds.
    if (!d.diving && tick_ >= d.egressUntil &&
        (d.objective < 0 || (match_.elapsed % 240 < 6 && flightId == 3))) {
        d.objective = flightId + 1;
        if (flightId == 3) {
            const int home = d.team * 4;
            d.objective = home;
            int best = -1;
            for (int k : {home, 2, 1, 3}) {
                const auto &flag = match_.flags[k];
                const int need = (flag.contested ? 4 : 0) + (flag.airLead == 1 - d.team ? 3 : 0) +
                                 (flag.owner != d.team ? 1 : 0) +
                                 (k == home && !flag.secure(d.team) ? 6 : 0);
                if (need > best) {
                    best = need;
                    d.objective = k;
                }
            }
        }
    }
    const auto center = match_.flag_pos(d.objective);
    auto &flag = match_.flags[d.objective];
    const float angle = float(match_.elapsed % 840) * (.0074799825F) + wing * .63F +
                        float(flightId) * .9F + (d.team ? 3.14159F : 0.F);
    const float radius = 23.F + 4.F * wing;
    Vec3 goal = center + Vec3{radius * std::cos(angle),
                              104.F + 9.F * wing + side * 8.F + 12.F * std::sin(2.F * angle),
                              radius * std::sin(angle)};
    float speed = 18.F;

    // Keep escorts near their objective. Lead moving targets with real, interceptable pulses.
    float nearest = 150.F * 150.F;
    Vec3 target{}, velocity{};
    bool threat = false;
    const auto consider = [&](Vec3 at, Vec3 v) {
        const auto delta = at - d.position;
        const float distance = lengthSquared(delta);
        if (distance >= nearest || physics.raycast(d.position, delta))
            return;
        nearest = distance;
        target = at;
        velocity = v;
        threat = true;
    };
    for (const auto &foe : drones_)
        if (foe.team != d.team && foe.hornet && foe.health > 0)
            consider(foe.position, foe.velocity);
    for (const auto &[id, member] : squad_) {
        const auto &p = member.player;
        if (p.chassis == Chassis::aircraft && !d.friendly(int(id)) && !p.flight.grounded &&
            !p.cloakTicks && p.armor > 0)
            consider(p.flight.position, p.flight.velocity);
    }
    const auto pulse = [&](Vec3 aim, float power) {
        const auto port = d.position + normalized(aim - d.position) * 1.8F;
        if (physics.raycast(d.position, port - d.position))
            return;
        const auto bolt = entities_.spawn({port});
        projectiles_.push_back({bolt, ProjectileKind::pulse, port, normalized(aim - port) * 118.F,
                                d.team ? ember : ice, power, 0.F, .38F, 90, d.id});
        projectiles_.back().droneTeam = d.team;
    };
    if (threat) {
        d.lastAirFight = tick_;
        if (d.diving)
            end_pass(d);
        if (!d.attackTicks) {
            pulse(target + velocity * (std::sqrt(nearest) / 118.F), 28.F);
            d.attackTicks = 64 + d.slot % 3 * 6;
        }
        // Bank across the enemy line without chasing a flyby across the map.
        goal += normalized(horizontal(target - d.position)) * (nearest > 900 ? 12.F : -9.F);
        speed = 24.F;
    }
    if (!threat && !d.diving && flag.airLead == d.team && tick_ >= flag.nextPass &&
        tick_ >= d.egressUntil && tick_ - d.lastAirFight >= 60 &&
        lengthSquared(horizontal(d.position - center)) <= 35.F * 35.F) {
        float best = 150.F * 150.F;
        for (const auto &[id, member] : squad_) {
            const auto &p = member.player;
            if (p.armor <= 0 || p.cloakTicks || p.critical || d.friendly(int(id)) ||
                is_aircraft(p.chassis) || DominationMatch::parked(int(id)) ||
                lengthSquared(horizontal(p.feet - center)) > 48.F * 48.F)
                continue;
            const auto mark = raised(p.feet, frame(p.chassis).height * .55F);
            const auto delta = mark - d.position;
            if (delta.y > -48.F || lengthSquared(delta) >= best ||
                physics.raycast(d.position, delta))
                continue;
            const auto bottom = d.position + normalized(delta) * 38.F;
            const auto exit = bottom + normalized(horizontal(delta)) * 24.F + Vec3{0, 49, 0};
            if (!arena_->inside(exit, 5.F) ||
                physics.sweep_sphere(d.position, bottom, d.radius()) ||
                physics.sweep_sphere(bottom, exit, d.radius()))
                continue;
            best = lengthSquared(delta);
            d.escape = exit;
            d.diveTarget = member.entity;
            d.diveActor = int(id);
            d.diving = true;
        }
        if (d.diving) {
            d.diveStart = tick_;
            d.shots = 0;
            d.suppression = 0;
            flag.nextPass = tick_ + 20 * 60;
        }
    }
    if (d.diving) {
        const auto it = squad_.find(d.diveActor);
        if (it == squad_.end() || it->second.entity != d.diveTarget || flag.airLead != d.team)
            end_pass(d);
        else {
            const auto &p = it->second.player;
            const Vec3 mark = raised(p.feet, frame(p.chassis).height * .55F);
            if (p.armor <= 0 || p.cloakTicks || is_aircraft(p.chassis) ||
                physics.raycast(d.position, mark - d.position)) {
                end_pass(d);
            } else {
                goal = mark;
                speed = 16.F;
                if (tick_ - d.diveStart >= 120 + d.shots * 12) {
                    pulse(mark + p.velocity * (length(mark - d.position) / 118.F), 18.F);
                    if (++d.shots == 3)
                        end_pass(d);
                }
            }
        }
    }
    if (tick_ < d.egressUntil) {
        goal = d.escape;
        speed = 24.F;
    }
    d.steering = normalized(goal - d.position) * std::min(speed, length(goal - d.position) * 3.F);
    for (const auto &other : drones_) {
        if (other.slot == d.slot || other.health <= 0)
            continue;
        const auto away = d.position - other.position;
        if (lengthSquared(away) < 7.F * 7.F)
            d.steering += normalized(away) * (7.F - length(away)) * 2.F;
    }
}
