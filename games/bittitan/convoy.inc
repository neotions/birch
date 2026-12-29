// The Mule reverses along a straight, surveyed corridor. Its departure
// retraces that corridor. Both tracks and the full ramp share the same grade.
bool Game::launch_convoy(int team) {
    auto &c = convoys_[team];
    auto &m = c.mule;
    if (m.active())
        return false;
    int count = 0;
    for (int j = 0; j < 2; ++j)
        if (c.units[j].hull <= 0)
            m.manifest[count++] = j;
    if (!count)
        return false;
    const float side = team ? 1.F : -1.F;
    Vec3 axis{-side, 0, 0};
    Vec3 stop{side * 89, 0, 0};
    if (assault_) {
        stop = assault_->base(assault_->pad(team, 1), team);
        axis = {0, 0, -side};
    } else if (gauntlet_)
        stop = course::point(13, 13.75F, -70);
    else if (firing_range()) {
        stop = {9, 0, -32};
        axis = {0, 0, 1};
    } else if (arena_->olympus())
        stop = {104 + side * 37, 560, -143};
    else if (arena_->heavenfall())
        stop = {side * 94, -9, 58};
    else if (arena_->fissure())
        stop = {side * 166, fissure::midY, 0};
    else if (arena_->mountain()) {
        stop = {side * 27, 0, -6};
        axis = {0, 0, 1};
    } else if (arena_->eden())
        stop = {side * 275, 28, 0};
    if (superflat()) {
        axis = -look(player_.yaw);
        stop = horizontal(player_.feet) - axis * 38;
        if (!arena_->inside(stop, 24.F)) {
            axis = normalized(horizontal(player_.feet));
            stop = horizontal(player_.feet) - axis * 38;
        }
    }
    const Vec3 lateral{-axis.z, 0, axis.x};
    const auto &world = arena_->physics();
    const auto clear = [&](Vec3 at) {
        for (float width : {0.F, -1.2F, 1.2F}) {
            const auto path = at + lateral * width;
            for (int i = -23; i <= 23; i += 2) {
                const Vec3 here = path + axis * float(i);
                const auto hit = world.raycast(raised(here, 1), {0, -2, 0});
                if (!hit || hit->normal.y < .9F || std::abs(hit->position.y - at.y) > .32F)
                    return false;
            }
            for (float h : {.88F, 2.18F})
                if (world.sweep_sphere(raised(path - axis * 23, h), raised(path + axis * 8, h), .49F))
                    return false;
            if (world.sweep_sphere(raised(path + axis * 8, 1), raised(path + axis * 23, 1), .5F))
                return false;
        }
        return true;
    };
    for (float shift : {0.F, -8.F, 8.F, -16.F, 16.F, 32.F, -32.F}) {
        for (float offset : {0.F, 4.F, -4.F, 8.F, -8.F, 12.F, -12.F, 16.F, -16.F, 20.F, -20.F}) {
            auto at = stop + lateral * offset + axis * shift;
            if (basin() && !arena_->olympus() && !assault_)
                at.y = arena_->ground(at.x, at.z);
            if (!clear(at))
                continue;
            c.forward = axis;
            c.blocked = 0;
            m.phase = Transport::inbound;
            m.team = team;
            m.age = m.stall = m.released = m.doors = 0;
            m.count = count;
            m.hull = Convoy::armor;
            m.damage = {};
            m.hover = at;
            m.entry = m.position = at - axis * 18;
            m.id = entities_.spawn({m.position});
            c.nextLaunch = match_.elapsed + 90 * 60;
            return true;
        }
    }
    return false;
}

void Game::toggle_convoy() {
    if (drill_) {
        auto &c = convoys_[1];
        if (c.mule.active())
            entities_.destroy(c.mule.id);
        for (auto &p : c.units)
            if (p.hull > 0)
                entities_.destroy(p.id);
        c = {};
        drill_ = false;
        if (gauntlet_)
            restart(Chassis::pilot);
        return;
    }
    drill_ = launch_convoy(1);
    if (gauntlet_ && drill_) {
        entities_.destroy(pilot_);
        reset_player(Chassis::pilot, course::point(-28, 13.87F, -70));
        player_.yaw = player_.hullYaw = flight::halfPi;
    }
}

bool Game::hit_convoy(birch::EntityHandle id, float damage, WeaponId weapon, bool radiator) {
    const int actor = player_.actor;
    for (auto &c : convoys_) {
        auto &m = c.mule;
        if (team_match() && (!actor || Match::team(actor) == m.team))
            continue;
        const int owner = team_match() && !Match::grunt(actor) ? Match::owner(actor) : 0;
        if (m.active() && id == m.id) {
            const float applied = std::min(m.hull, damage);
            m.hull -= applied;
            if (owner)
                m.damage[owner] += applied;
            player_.hits.confirm(tick_, HitKind::titan, applied);
            sounds_.hit = true;
            if (m.hull <= 0) {
                entities_.destroy(m.id);
                burst(raised(m.position, 1), ember, 7.F, Contact::debris);
                sounds_.blast = true;
                m.phase = Transport::idle;
                m.count = m.released = 0;
                c.nextLaunch = std::max(c.nextLaunch, match_.elapsed + 30 * 60);
                if (team_match())
                    transport_rewards(m, actor, owner);
                else
                    award(10, AwardSource::transport);
            }
            return true;
        }
        for (auto &p : c.units) {
            if (p.hull <= 0 || p.id != id)
                continue;
            const auto applied = std::min(p.hull, damage * (radiator ? 2.F : 1.F));
            p.hull -= applied;
            player_.hits.confirm(tick_, radiator ? HitKind::titanCritical : HitKind::titan, applied);
            sounds_.hit = true;
            if (p.hull <= 0) {
                burst(raised(p.feet, 1), ember, 3.5F, Contact::debris);
                sounds_.blast = true;
                entities_.destroy(p.id);
                if (owner)
                    grant_points(actor, Match::pistonKill, 4, weapon);
                else if (!team_match())
                    award(4, AwardSource::piston);
            }
            return true;
        }
    }
    return false;
}

void Game::step_piston(Convoy &c, Piston &p) {
    const Vec3 gun = raised(p.feet, 1.46F);
    const auto exposed = [&](const Player &q) {
        if (q.armor <= 0 || q.critical || q.shieldTicks || q.dome || q.cloakTicks ||
            is_aircraft(q.chassis))
            return false;
        if (assault_ && Match::team(q.actor) == c.mule.team) return false;
        if (domination() && (Match::team(q.actor) == c.mule.team ||
            (q.actor <= Match::seats && equip_window_ticks(q.actor))))
            return false;
        return true;
    };
    const auto center = [](const Player &q) {
        return raised(q.feet, frame(q.chassis).height * (q.traversal.low ? .35F : .55F));
    };
    const bool solo = !basin();
    float best = Piston::range * Piston::range;
    Vec3 aim{};
    birch::EntityHandle target{};
    const auto consider = [&](const Player &q, birch::EntityHandle id) {
        const auto delta = center(q) - gun;
        const float dist = lengthSquared(delta);
        if (dist > best || !exposed(q) || smoke_obscures(gun, delta) ||
            arena_->physics().raycast(gun, delta) || blocked_by_barrier(gun, gun + delta, p.id))
            return;
        best = dist;
        target = id;
        aim = delta;
    };
    if (solo)
        consider(player_, pilot_);
    else
        for (const auto &[key, slot] : squad_)
            consider(slot.player, slot.entity);
    if (target.generation)
        p.camera = std::atan2(aim.x, -aim.z);
    if (p.reload)
        --p.reload;
    if (p.remaining > 6.F || !target.generation || p.reload) {
        p.settle = 0;
        if (p.remaining > 0) {
            const float step = std::min(Piston::speed * stepSeconds, p.remaining);
            // A single replacement can arrive behind either surviving gun.
            const auto next = p.feet + c.forward * step;
            for (const auto &other : c.units)
                if (&other != &p && other.hull > 0 && lengthSquared(next - other.feet) < 16.F)
                    return;
            p.feet = next;
            p.remaining -= step;
            entities_.setPosition(p.id, p.feet);
        }
        return;
    }
    if (p.settle < 30) {
        if (p.target != target)
            p.settle = 0;
        p.target = target;
        constexpr float turn = 35.F * .017453293F * stepSeconds;
        const float offset = flight::wrap(p.camera - p.yaw);
        p.yaw = flight::wrap(p.yaw + std::clamp(offset, -turn, turn));
        p.pitch = std::atan2(aim.y, std::hypot(aim.x, aim.z));
        if (std::abs(offset) > turn) {
            p.settle = 0;
            return;
        }
    }
    if (++p.settle < 60)
        return;
    p.settle = 0;
    p.reload = 180;
    const Vec3 end = gun + look(p.yaw, p.pitch) * Piston::range;
    const auto hit = trace(gun, end, solo, 0, p.id);
    const auto at = hit.status == birch::HitStatus::clear ? end : hit.point;
    tracers_.emplace_back(gun, at, gold, 7, .12F);
    burst(gun + look(p.yaw, p.pitch) * 2.45F, gold, 1.4F);
    burst(at, ember, .8F, Contact::sparks);
    if (!hit.entity || smoke_obscures(gun, at - gun))
        return;
    auto damage = [](const Player &q) { return q.chassis == Chassis::pilot ? 75.F : 350.F; };
    if (solo && *hit.entity == pilot_ && exposed(player_))
        hurt(p.id, damage(player_), 0, gun - at);
    if (!solo)
        for (auto &[key, slot] : squad_)
            if (slot.entity == *hit.entity && exposed(slot.player)) {
                hurt_member(slot, p.id, damage(slot.player), 0, gun - at);
                break;
            }
}

void Game::step_convoys() {
    for (int team : {0, 1}) {
        auto &c = convoys_[team];
        auto &m = c.mule;
        for (auto &p : c.units)
            if (p.hull > 0)
                step_piston(c, p);
        if (!m.active()) {
            if ((domination() || assault_) && match_.live() && match_.elapsed >= c.nextLaunch &&
                !launch_convoy(team))
                c.nextLaunch = match_.elapsed + 60;
            continue;
        }
        if (m.stall) {
            --m.stall;
            continue;
        }
        ++m.age;
        if (m.phase == Transport::unloading) {
            m.doors = std::min(Convoy::ramp, m.age);
            const auto landing = m.position + c.forward * 10.5F;
            const auto blocking = [&](Vec3 feet, float width) {
                return std::abs(feet.y - landing.y) < 3 &&
                       lengthSquared(horizontal(feet - landing)) < width * width;
            };
            bool blocked = !basin() && blocking(player_.feet, frame(player_.chassis).radius + 2);
            for (const auto &[id, slot] : squad_)
                blocked |= slot.player.armor > 0 &&
                           blocking(slot.player.feet, frame(slot.player.chassis).radius + 2);
            for (const auto &p : c.units)
                blocked |= p.hull > 0 && blocking(p.feet, 3.4F);
            // The second load may move along the bed while the first drives off.
            if (blocked && c.roll(m.released) > .45F) {
                --m.age;
                if (++c.blocked < 300)
                    continue;
            } else {
                c.blocked = 0;
                if (m.age < Convoy::ramp + Convoy::deploy * (m.released + 1))
                    continue;
                auto &p = c.units[m.manifest[m.released++]];
                p = {};
                p.feet = landing;
                p.id = entities_.spawn({p.feet});
                p.hull = Piston::armor;
                p.yaw = p.camera = c.heading();
                p.remaining = m.released == 1 ? 10.F : 5.F;
                if (m.released < m.count)
                    continue;
            }
            m.phase = Transport::returning;
            m.age = 0;
            continue;
        }
        const bool returning = m.phase == Transport::returning;
        if (returning && m.doors) {
            --m.doors;
            m.age = 0;
            continue;
        }
        const float t = float(m.age) / Convoy::approach;
        m.position = birch::lerp(m.entry, m.hover, returning ? 1.F - t : t);
        entities_.setPosition(m.id, m.position);
        if (m.age == Convoy::approach) {
            m.age = 0;
            m.phase = returning ? Transport::idle : Transport::unloading;
            if (returning)
                entities_.destroy(m.id);
        }
    }
}
