// Included by game.cpp. Match players are exchanged into player_ for their
// movement and attack phases. Range play uses the same functions with seat 0.
void Game::clear_hero(int id) {
    abilities_[id] = {};
    doubles_.erase(doubleBase + (id ? id : 1));
    scans_[id].clear();
    for (auto &list : scans_)
        std::erase_if(list, [id](const HeroScan &s) {
            return s.source == id || s.target == id || s.target == doubleBase + id;
        });
}

void Game::practice_hero(Hero choice) {
    if (!firing_range() || choice < Hero::doc || choice >= Hero::count)
        return;
    rangeHero_ = choice;
    clear_hero(0);
    revealedUntil_.fill(0);
    player_.cloakTicks = 0;
    if (choice == Hero::doc && player_.chassis == Chassis::pilot && player_.armor > 50.F) {
        entities_.changeHealth(pilot_, 50.F - player_.armor);
        player_.armor = 50.F;
    }
}

const Player *Game::contact(int actor, birch::EntityHandle life) const {
    if (actor > doubleBase && actor <= lastDouble) {
        const auto it = doubles_.find(actor);
        return it != doubles_.end() && unsigned(it->second.born + 1) == life.generation
                   ? &it->second.body
                   : nullptr;
    }
    const auto it = squad_.find(actor);
    return it != squad_.end() && it->second.entity == life && it->second.player.armor > 0
               ? &it->second.player
               : nullptr;
}

int Game::reveal_time(int viewer, int actor) const {
    if (viewer > Match::seats || scans_[viewer].empty())
        return 0;
    const auto &p = viewer ? squad_.at(viewer).player : player_;
    if (p.jamUntil > tick_)
        return 0;
    int remaining = 0;
    for (const auto &s : scans_[viewer]) {
        if (s.target != actor || s.until <= tick_ + remaining)
            continue;
        if (contact(actor, s.subject))
            remaining = s.until - tick_;
    }
    return remaining;
}

void Game::use_hero(const Input &in) {
    auto &p = player_;
    const int id = p.actor;
    auto &state = abilities_[id];
    const Hero choice = hero(id);
    const auto &spec = heroes[int(choice)];
    if (p.armor <= 0 || p.ridingLift)
        return;
    const auto heal = [&] {
        // Integer installments give exactly 50 HP even after 180 simulation ticks.
        const int age = tick_ + spec.duration - state.activeUntil;
        const int hp = (age + 1) * 50 / spec.duration - age * 50 / spec.duration;
        if (hp)
            repair_player(float(hp));
    };
    if (choice == Hero::doc && state.activeUntil > tick_)
        heal();
    if (!in.ability[0] || tick_ < state.readyAt || p.throwTicks ||
        (p.jamUntil > tick_ && spec.electronic) ||
        (choice == Hero::doc && p.armor >= frame(Chassis::pilot).armor))
        return;
    if (id) {
        const auto &seat = match_.roster[id];
        if (!match_.live() || seat.disconnected || seat.awaitingMap || seat.spawn.pending() ||
            (seat.human && !seat.ready) || seat.board)
            return;
        pilotSpawns_[id].fired = true;
    }
    state = {tick_ + spec.cooldown, spec.cooldown, tick_ + spec.duration};
    sounds_.ability = true;
    switch (choice) {
    case Hero::doc:
        heal();
        break;
    case Hero::ghost:
        p.cloakTicks = spec.duration;
        p.markedTicks = 0;
        break;
    case Hero::echo: {
        const auto scan = [&](int viewer) {
            const auto remember = [&](const Player &enemy, birch::EntityHandle life) {
                if (enemy.armor <= 0 || p.friendly(enemy) ||
                    lengthSquared(enemy.feet - p.feet) > 35 * 35)
                    return;
                scans_[viewer].push_back({id, enemy.actor, state.activeUntil, life});
                if (!viewer || (assault_ && viewer == match_.local))
                    revealedUntil_.at(enemy.actor) = state.activeUntil;
            };
            for (const auto &[key, slot] : squad_)
                if (key != unsigned(id))
                    remember(slot.player, slot.entity);
            for (const auto &[key, copy] : doubles_)
                remember(copy.body, {unsigned(key), unsigned(copy.born + 1)});
        };
        scan(id);
        if (id)
            for (int n = 1; n <= match_.active_seats(); ++n) {
                if (n == id || Match::team(n) != Match::team(id) || !squad_.contains(n))
                    continue;
                const auto &ally = squad_.at(n).player;
                if (ally.armor > 0 && lengthSquared(ally.feet - p.feet) <= 35 * 35)
                    scan(n);
            }
        break;
    }
    case Hero::pixel: {
        const int key = doubleBase + (id ? id : 1);
        auto &copy = doubles_[key];
        copy = {p, tick_, seatGeneration_[id], true};
        copy.body.actor = key;
        copy.body.hook = {};
        copy.body.muzzleFlash = 0;
        copy.body.yaw += id % 2 ? .38F : -.38F;
        break;
    }
    case Hero::pyro:
        p.beamCharge = p.burstRemaining = 0;
        p.queuedShotTick = -1;
        break;
    case Hero::dexter:
        for (auto &[key, slot] : squad_) {
            auto &e = slot.player;
            if (key == unsigned(id) || e.armor <= 0 || p.friendly(e) ||
                lengthSquared(e.feet - p.feet) > 100.F)
                continue;
            e.jamUntil = state.activeUntil;
            e.lockTicks = e.lockGrace = e.scanTicks = e.thermalTicks = 0;
            e.targetCount = e.tracking = 0;
            e.lockTarget = {};
            if (e.chassis == Chassis::pilot)
                e.cloakTicks = 0;
        }
        break;
    default:
        break;
    }
}

void Game::step_heroes() {
    for (auto &list : scans_)
        std::erase_if(list, [&](const HeroScan &s) { return s.until <= tick_; });
    for (auto it = doubles_.begin(); it != doubles_.end();) {
        auto &copy = it->second;
        const int age = tick_ - copy.born;
        if (age >= heroes[int(Hero::pixel)].duration) {
            it = doubles_.erase(it);
            continue;
        }
        // A copy has no collision body. Sweep its next short path against the
        // map once, then advance at 60 Hz. Offset the probes by actor so a
        // simultaneous Split does not schedule 32 casts every sixth tick.
        auto &p = copy.body;
        constexpr int strideTicks = 6;
        const int phase = (age + p.actor) % strideTicks;
        if (age == 1 || phase == 0) {
            if ((age + p.actor) % 90 == 0)
                p.yaw += (age + p.actor) % 180 ? .46F : -.46F;
            const int ticks = strideTicks - phase;
            const Vec3 step = look(p.yaw) * (.12F * ticks);
            const auto chest = raised(p.feet, .92F);
            const auto floor = arena_->physics().raycast(chest + step, {0, -1.65F, 0});
            copy.moving = false;
            p.velocity = {};
            if (floor && floor->normal.y > .6F) {
                const auto path = raised(floor->position, .12F) - p.feet;
                if (!arena_->physics().sweep_sphere(chest, chest + path, .34F)) {
                    p.velocity = path * (60.F / ticks);
                    p.airborne = false;
                    copy.moving = true;
                }
            }
            if (!copy.moving) {
                if (!floor && p.airborne)
                    p.velocity.y = -7.2F;
                else
                    p.yaw += 1.25F;
            }
        }
        p.feet += p.velocity * (1.F / 60.F);
        if (copy.moving)
            p.stride += .12F;
        p.hullYaw = p.yaw;
        ++it;
    }
    for (auto &[key, slot] : squad_) {
        auto &p = slot.player;
        if (p.armor <= 0 || p.chassis != Chassis::pilot || p.burnUntil < tick_ ||
            (p.burnUntil - tick_) % 6)
            continue;
        const int id = p.burnSource;
        if (id && seatGeneration_[id] != p.burnGeneration) {
            p.burnUntil = 0;
            continue;
        }
        if (id)
            exchange(squad_.at(id));
        hit_player(slot, 1.F, ShotKind::napalm);
        if (id)
            exchange(squad_.at(id));
    }
}

void Game::fire_flame() {
    const auto cameraView = camera();
    const auto origin = cameraView.eye;
    const auto forward = normalized(cameraView.target - origin);
    player_.muzzleFlash = 2;
    for (auto &[key, slot] : squad_) {
        auto &victim = slot.player;
        if (key == unsigned(player_.actor) || victim.armor <= 0 || player_.friendly(victim) ||
            victim.dome)
            continue;
        const auto &shape = frame(victim.chassis);
        const auto point = raised(victim.feet, shape.height * .52F);
        const auto delta = point - origin;
        const auto distance = length(delta);
        if (distance > 12.F || dot(forward, delta) < .955F * distance ||
            arena_->physics().raycast(origin, delta) || blocked_by_barrier(origin, point, pilot_) ||
            (arena_->eden() && eden::curtain(origin, point) <= 1.F))
            continue;
        const bool infantry = victim.chassis == Chassis::pilot;
        const int rate = infantry ? 160 : 40;
        const int phase = tick_ % 60;
        const float damage = float((phase + 1) * rate / 60 - phase * rate / 60);
        if (hit_player(slot, damage, ShotKind::napalm, true, 0, origin - point) > 0 && infantry &&
            victim.armor > 0) {
            victim.burnUntil = tick_ + 120;
            victim.burnSource = player_.actor;
            victim.burnGeneration = seatGeneration_[player_.actor];
        }
    }
}

void Game::bot_hero(Input &in, const Player &pilot, const Player *enemy, bool underFire) const {
    const auto id = pilot.actor;
    const auto &state = abilities_[id];
    const auto choice = hero(id);
    const float distance = enemy ? lengthSquared(enemy->feet - pilot.feet) : 1.e9F;
    if (state.activeUntil > tick_ && choice == Hero::pyro) {
        in.fire = distance <= 144.F;
        return;
    }
    if (tick_ < state.readyAt || (pilot.jamUntil > tick_ && heroes[int(choice)].electronic))
        return;
    switch (choice) {
    case Hero::doc:
        in.ability[0] = pilot.armor <= 60.F;
        break;
    case Hero::ghost:
        in.ability[0] = !in.fire && (underFire || (in.sprint && distance < 1600.F));
        break;
    case Hero::echo:
        in.ability[0] = distance <= 1225.F || underFire || bots_[id].target.searching;
        break;
    case Hero::pixel:
        in.ability[0] = underFire || distance <= 900.F;
        break;
    case Hero::pyro:
        in.ability[0] = distance <= 144.F && in.fire;
        break;
    case Hero::dexter:
        in.ability[0] = distance <= 100.F && enemy->jamUntil <= tick_;
        break;
    default:
        break;
    }
}
