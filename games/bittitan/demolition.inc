// Breakers uses the pilot combat simulation directly. No lobby, network snapshots or XP.
void Game::start_breakers(bool nextRound) {
    const auto previous = std::move(match_);
    match_ = {};
    match_.map = Match::Map::breakers;
    match_.local = 1;
    match_.deathmatch = true; // Automatic respawns, no deploy screen or flag capture.
    match_.stage = Match::Stage::live;
    match_.round = nextRound ? previous.round + 1 : 1;
    if (nextRound)
        match_.score = previous.score;
    auto &d = match_.bombs;
    if (match_.round == 3) {
        d.attacker = -1;
        d.remaining = breakers::overtimeTicks;
    } else {
        d.attacker = int(match_.round) - 1;
    }
    harborTime = HarborTime::day;
    passengers_ = {};
    transports_ = {};
    bots_.clear();
    player_ = {};
    pilot_ = {};
    for (int id = 1; id <= match_.active_seats(); ++id) {
        const auto &old = previous.roster[id];
        if (id == match_.local)
            replace_seat(id, "Pilot", old.next);
        else
            replace_seat(id, {});
        auto &seat = match_.roster[id];
        if (nextRound) {
            seat.points = old.points;
            seat.kills = old.kills;
            seat.deaths = old.deaths;
            seat.captures = old.captures;
        }
        if (id != match_.local)
            allies_[id] = squad_.at(id).player;
    }
    player_ = squad_.at(match_.local).player;
    match_.localEquipTicks = Match::equipWindow;
}

void Game::step_breakers(const Input &input, int deployment) {
    auto &d = match_.bombs;
    if (match_.results()) {
        sounds_ = {};
        if (input.loadout >= 0) {
            const auto kit = Loadout::unpack(input.loadout);
            if (kit.valid())
                match_.roster[match_.local].next = kit;
        }
        if (input.restart)
            restart(Chassis::pilot);
        return;
    }
    if (d.intermission) {
        ++tick_;
        sounds_ = {};
        age_effects();
        if (!--d.intermission) {
            match_.score_tick();
            if (!match_.results())
                restart(Chassis::pilot);
        }
        return;
    }
    // The displayed pilot is a copy. Simulate only the bodies in squad_.
    player_ = {};
    pilot_ = {};
    auto &local = squad_.at(match_.local);
    local.input = input;
    local.deployment = input.callDrop ? deployment : -1;
    local.idle = 0;
    step_domination();
    const bool blast = sounds_.blast, advance = sounds_.advance;
    sounds_ = local.cues;
    sounds_.blast |= blast;
    sounds_.advance |= advance;
    std::erase_if(allies_, [this](const auto &ally) { return !squad_.contains(ally.first); });
    for (auto &[id, slot] : squad_) {
        if (!Match::parked(int(id))) {
            auto &seat = match_.roster[id];
            // Also clear late projectile credit while the pilot waits to respawn.
            if (slot.player.armor <= 0)
                seat.meter = 0;
            slot.player.points = seat.points;
            slot.player.awards = seat.awards;
        }
        if (id != unsigned(match_.local))
            allies_[id] = slot.player;
    }
    player_ = local.player;
    kills_ = match_.roster[match_.local].kills;
    match_.localEquipTicks = equip_window_ticks(match_.local);
}

void Game::use_station(int id) {
    auto &slot = squad_.at(id);
    auto &p = slot.player;
    auto &in = slot.input;
    auto &d = match_.bombs;
    for (int i = 0; i < 3; ++i) {
        auto &s = d.sites[i];
        if ((s.user && s.user != id) || !d.can_use(i, Match::team(id)))
            continue;
        if (!in.interact || p.chassis != Chassis::pilot || p.armor <= 0 || p.throwTicks ||
            p.meleePose || match_.roster[id].board ||
            match_.roster[id].releaseInteract ||
            lengthSquared(p.feet - breakers::sites[i]) > breakers::useRadius * breakers::useRadius) {
            if (s.user == id)
                s.release();
            continue;
        }
        s.user = id;
        // Allow looking around, but using the controller takes both hands.
        in.fire = in.focus = in.melee = in.grenade = in.smoke = in.grapple = in.reload = false;
        in.forward = in.right = 0;
        in.jump = in.lurch = in.slide = false;
        in.weapon = -1;
        in.ability = {};
        p.queuedShotTick = -1;
        p.burstRemaining = p.beamCharge = 0;
        return;
    }
}

void Game::update_bombs() {
    auto &d = match_.bombs;
    const bool paused = d.armed();
    for (int i = 0; i < 3; ++i) {
        auto &s = d.sites[i];
        if (!d.active(i) || s.destroyed)
            continue;
        // Either armed site stops the same clock. Fuses run independently, and
        // a defuse must finish before the detonation tick.
        if (s.fuse && !--s.fuse) {
            s.release();
            s.destroyed = true;
            const auto origin = raised(breakers::sites[i], .85F);
            const auto charge = entities_.spawn({origin});
            pressure_wave(charge, origin, campus::BombDrill::radius, 360.F);
            entities_.destroy(charge);
            burst(origin, ember, campus::BombDrill::radius, Contact::standard, 3.F);
            sounds_.blast = true;
            if (d.overtime() || d.sites[1 - i].destroyed)
                d.roundWinner = s.team;
            else
                d.remaining += breakers::bonusTicks;
            continue;
        }
        if (!s.user)
            continue;
        // A lethal hit or displacement on the last tick cancels the action.
        const auto &p = squad_.at(s.user).player;
        if (p.chassis != Chassis::pilot || p.armor <= 0 ||
            lengthSquared(p.feet - breakers::sites[i]) > breakers::useRadius * breakers::useRadius) {
            s.release();
            continue;
        }
        if (++s.hold < (s.fuse ? breakers::defuseTicks : breakers::plantTicks))
            continue;
        const int id = s.user;
        match_.roster[id].releaseInteract = true;
        grant_points(id, 0, 5);
        if (s.fuse) {
            sounds_.advance = true;
            s = {};
        } else {
            s.team = Match::team(id);
            s.fuse = breakers::fuseTicks;
            s.release();
        }
    }
    if (!paused && !d.armed() && !--d.remaining) {
        if (d.overtime()) {
            match_.finish_match(-1);
            return;
        }
        d.roundWinner = 1 - d.attacker;
    }
    if (d.roundWinner >= 0) {
        ++match_.score[d.roundWinner];
        d.intermission = breakers::intermissionTicks;
        for (auto &s : d.sites)
            s.release();
    }
}

// Keep a runner and escorts on each side until the first demolition.
// On a rotation, route from the pilot's current road, not their original spawn.
Vec3 Game::breakers_goal(int id, Input &input, bool engaged) {
    const auto &d = match_.bombs;
    const auto &p = squad_.at(id).player;
    const int team = Match::team(id), rank = (id - 1) / 2;
    int index = rank < 3 ? 0 : 1;
    if (d.overtime())
        index = 2;
    else if (d.sites[index].destroyed)
        index = 1 - index;
    const auto &s = d.sites[index];
    const auto target = breakers::sites[index];
    const bool walker = p.chassis != Chassis::pilot;
    const bool work = !walker && d.can_use(index, team) && (!s.user || s.user == id);
    const auto delta = target - p.feet;
    const bool runner = rank % 3 == 1;
    if (work && lengthSquared(delta) < 2.F * 2.F &&
        (!engaged || runner || s.user == id || (s.fuse && s.fuse < breakers::defuseTicks + 120))) {
        input.interact = true;
        return p.feet;
    }

    auto &bot = bots_[id];
    const auto &world = arena_->physics();
    if (bot.routeSite != index || tick_ >= bot.routeTick ||
        (lengthSquared(horizontal(bot.waypoint - p.feet)) < .64F &&
         lengthSquared(horizontal(delta)) > 8.F * 8.F)) {
        bot.routeSite = index;
        bot.routeTick = tick_ + 8 + id % 5;
        if (lengthSquared(horizontal(delta)) < 8.F * 8.F) {
            // Spread across the open road on either side of the operator.
            using Routes = breakers::Routes;
            const auto feet = Routes::road_point(p.feet);
            const float end = rank % 3 == 0 ? 0.F : rank % 3 == 1 ? 1.F : -1.F;
            const float edge = index == 1 ? -1.F : 1.F;
            const float offset = rank < 3 ? 3.5F : 5.F;
            const auto post = Routes::road_point(
                target + Vec3{edge * (end == 0.F ? offset : 1.F), 0, end * offset});
            if (!work && Routes::clear(world, feet, post, walker)) {
                bot.waypoint = post;
                return bot.waypoint;
            }
            if (Routes::clear(world, feet, target, walker)) {
                bot.waypoint = target;
                return bot.waypoint;
            }
        }
        bot.waypoint = breakersRoutes_[walker].steer(world, p.feet, index, walker);
    }
    return bot.waypoint;
}
