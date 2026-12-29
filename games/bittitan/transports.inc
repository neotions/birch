namespace {
constexpr float carrierTravel = 18.F, carrierRadius = 16.F, emergencyDescent = 6.F;

// Olympus's reinforcement pads move with the front and can sit inside the mountain.
// Choose the current pad at dispatch. An inbound carrier finishes its original sortie.
bool assault_carrier_route(const Arena &arena, const assault::MatchState &front, Transport &t) {
    const auto &world = arena.physics();
    const auto pad = front.base(std::min(front.stage, 5), t.team); // Core uses the final pads.
    const float direction = t.team ? -1.F : 1.F;
    const Vec3 travel{direction * carrierTravel, 0, 0};
    for (int i = 0; i < 48; ++i) {
        const float angle = i * 2.399963F, r = 12.F + i * .68F;
        auto at = pad + Vec3{r * std::cos(angle), 85.F, r * std::sin(angle)};
        if (!arena.inside(at, 24.F) || !arena.inside(at + travel, 24.F))
            continue;

        // A wider vertical sweep covers both the descent and the climb from the
        // far end of the unloading run, even if an EMP drops the ship six metres.
        constexpr float clearance = carrierRadius + carrierTravel * .5F;
        auto low = raised(at + travel * .5F, -emergencyDescent);
        const Vec3 sky{low.x, air_rules::assaultCeiling, low.z};
        if (const auto hit = world.sweep_sphere(sky, low, clearance)) {
            low.y = std::lerp(sky.y, low.y, hit->fraction) + 1.F;
            at.y = low.y + emergencyDescent;
        }
        if (!front.clear_drop(raised(low, -clearance), clearance))
            continue;

        // Enter from outside even the 510 m wide upper station. The return
        // crosses the same ridges, starting beyond the inbound turn.
        constexpr float approachLength = 512.F;
        for (float y = at.y + 45.F; y <= air_rules::assaultCeiling; y += 60.F) {
            const Vec3 entry{at.x - direction * approachLength, y, at.z};
            const Vec3 end{at.x + travel.x, y, at.z};
            constexpr float halfSink = emergencyDescent * .5F;
            if (world.sweep_sphere(raised(entry, -halfSink), raised(end, -halfSink),
                                   carrierRadius + halfSink))
                continue;
            t.hover = at;
            t.entry = entry;
            return true;
        }
    }
    return false;
}
} // namespace

// Host flight paths use a high horizontal leg and a swept vertical corridor.
// Both legs reserve clearance for the full engine-out descent.
bool Game::transport_route(Transport &t) {
    if (assault_)
        return t.carrier && assault_carrier_route(*arena_, *assault_, t);
    const auto &world = arena_->physics();
    const float sign = t.team ? 1.F : -1.F;
    const auto base = home_pad(Match::parkedLast + 1 + t.team);
    birch::MotorConfig cfg;
    cfg.radius = frame(Chassis::pilot).radius;
    cfg.standing_height = frame(Chassis::pilot).height;
    birch::CharacterMotor probe(arena_->physics(), cfg, base);
    auto try_site = [&](Vec3 center) {
        for (int i = 0; i < 48; ++i) {
            float angle = float(i) * 2.399963F, r = 12.F + float(i) * .68F;
            Vec3 at = center + Vec3{r * std::cos(angle), 0, r * std::sin(angle)};
            if (!arena_->inside(at, t.carrier ? 24.F : 5.F))
                continue;
            if (!t.carrier) {
                bool clear = true;
                for (int j = 0; j < 2; ++j) {
                    const auto top = Vec3{at.x, 460.F, at.z + (j ? 1.65F : -1.65F)};
                    auto h = world.raycast(top, {0, -520, 0});
                    if (!h || h->normal.y < .85F || std::abs(h->position.y - center.y) > 8.F) {
                        clear = false;
                        break;
                    }
                    auto pad = raised(h->position, .12F);
                    if (world.sweep_sphere(raised(pad, 30), raised(pad, .55F), .43F) ||
                        !probe.teleport(pad)) {
                        clear = false;
                        break;
                    }
                    t.feet[j] = pad;
                }
                if (!clear)
                    continue;
                at.y = std::max(t.feet[0].y, t.feet[1].y) + 28;
            } else {
                at.y = std::max(138.F, center.y + 85.F);
                for (float offset : {-12.F, 0.F, 12.F}) {
                    auto h = world.raycast({at.x, 460, at.z + offset}, {0, -520, 0});
                    if (h)
                        at.y = std::max(at.y, h->position.y + 42);
                }
            }
            const float radius = t.carrier ? carrierRadius : 11.F;
            Vec3 high{at.x,
                      std::max(at.y, arena_->fissure() ? 315.F : 245.F) + (t.carrier ? 45.F : 0.F),
                      at.z};
            if (world.sweep_sphere(high, raised(at, -emergencyDescent), radius))
                continue;
            const float limit = arena_->fissure()    ? fissure::flightHalfX
                                : arena_->eden()     ? eden::flightLimit
                                : arena_->downtown() ? Arena::downtownExtent
                                                     : Arena::extent;
            auto entry = Vec3{sign * (limit + radius), high.y, at.z};
            if (world.sweep_sphere(raised(entry, -emergencyDescent),
                                   raised(high, -emergencyDescent), radius))
                continue;
            if (t.carrier) {
                const Vec3 end = at + Vec3{-sign * carrierTravel, 0, 0};
                const auto low = raised(end, -emergencyDescent);
                if (world.sweep_sphere(raised(at, -emergencyDescent), low, radius) ||
                    world.sweep_sphere(low, Vec3{end.x, high.y, end.z}, radius))
                    continue;
            }
            t.hover = at;
            t.entry = entry;
            return true;
        }
        return false;
    };
    if (!match_.deathmatch)
        for (int k : {2, 1, 3, 0, 4})
            if (match_.flags[k].secure(t.team)) {
                auto center = match_.flag_pos(k);
                if (t.carrier)
                    center = center * .65F + base * .35F;
                if (try_site(center))
                    return true;
            }
    if (t.carrier && try_site(base * .78F))
        return true;
    return try_site(base);
}

void Game::hit_transport(Transport &t, float amount, bool emp) {
    const int actor = player_.actor;
    if (!t.active() || actor <= 0 || actor > Match::lastActor || Match::team(actor) == t.team)
        return;
    if (emp) {
        t.stall = 300;
        amount = t.shield;
    }
    damage_transport(t, amount, actor);
}

void Game::damage_transport(Transport &t, float amount, int actor) {
    if (amount <= 0)
        return;
    const float absorbed = std::min(t.shield, amount);
    t.shield -= absorbed;
    const float applied = std::min(t.hull, amount - absorbed);
    t.hull -= applied;
    if (actor) {
        player_.hits.confirm(tick_, applied > 0 ? HitKind::titan : HitKind::shield, applied + absorbed);
        sounds_.hit = true;
    }
    const int killer = !actor || Match::grunt(actor) ? 0 : Match::owner(actor);
    if (killer)
        t.damage[killer] += applied + absorbed;
    if (t.hull > 0)
        return;
    t.phase = Transport::wreck;
    t.age = 0;
    t.available = tick_ + 1800;
    entities_.destroy(t.id);
    burst(t.position, ember, 14.F, Contact::debris);
    sounds_.blast = true;
    for (int i = t.released; i < t.count; ++i)
        t.waiting[t.manifest[i]] = tick_ + 1;
    for (int i = 0; i < 2; ++i)
        if (auto &r = t.riders[i]; r.actor)
            r.fall = r.height - t.feet[i].y;
    if (actor)
        transport_rewards(t, actor, killer);
}

void Game::transport_rewards(const Transport &t, int actor, int killer) {
    if (match_.deathmatch)
        match_.score[Match::team(actor)] += 10;
    for (int i = 1; i <= Match::seats; ++i) {
        int points = (i == killer ? 10 : 0) + (t.damage[i] >= 500 ? 5 : 0);
        if (!points)
            continue;
        auto &seat = match_.roster[i];
        seat.points += points;
        record_award(seat.awards, {points, tick_, 0, 0,
                                   i == killer ? AwardSource::transport : AwardSource::assist});
        if (!seat.owns())
            seat.meter = std::min(Match::cost, seat.meter + points);
    }
}

void Game::step_transports() {
    for (int index = 0; index < 4; ++index) {
        auto &t = transports_[index];
        t.team = index / 2;
        t.carrier = index % 2 != 0;
        // Assault infantry respawn at their own pads and use a smaller roster.
        if (assault_ && !t.carrier)
            continue;
        const int capacity = t.carrier ? 8 : 10;
        std::array<int, Match::lastActor + 1> pending{};
        int n = 0;
        auto request = [&](int slot, bool dead) {
            auto &stamp = t.waiting[slot];
            if (!dead)
                stamp = 0;
            else if (stamp >= 0) {
                if (!stamp)
                    stamp = tick_ + 1;
                pending[n++] = slot;
            }
        };
        if (t.carrier) {
            for (auto &d : drones_)
                if (d.team == t.team)
                    request(d.slot, d.health <= 0);
        } else {
            for (int id = Match::parkedLast + 1 + t.team; id <= Match::lastActor; id += 2)
                request(id, squad_.at(id).player.armor <= 0);
        }
        for (int j = 0; j < 2; ++j) {
            auto &r = t.riders[j];
            if (!r.actor)
                continue;
            if (t.phase == Transport::wreck)
                r.speed += 9.81F / 60;
            r.height -= r.speed / 60;
            if (r.height > t.feet[j].y)
                continue;
            const float injury = std::max(0.F, r.fall - 4.F) * 5.F;
            if (injury < 80) {
                spawn_actor(r.actor, Chassis::pilot, t.feet[j]);
                auto &member = squad_.at(r.actor);
                member.player.armor -= injury;
                entities_.changeHealth(member.entity, -injury);
            }
            t.waiting[r.actor] = 0;
            r = {};
        }
        if (!t.active()) {
            if (t.phase == Transport::wreck && ++t.age >= 180)
                t.phase = Transport::idle;
            if (!n || tick_ < t.available)
                continue;
            std::stable_sort(pending.begin(), pending.begin() + n,
                             [&](int a, int b) { return t.waiting[a] < t.waiting[b]; });
            if (n < capacity / 2 && tick_ + 1 - t.waiting[pending.front()] < 1800)
                continue;
            if (!transport_route(t)) {
                t.available = tick_ + 60;
                continue;
            }
            t.phase = Transport::inbound;
            t.age = t.stall = t.released = t.doors = t.next = 0;
            t.count = std::min(n, capacity);
            t.damage = {};
            t.hull = 3000;
            t.shield = 500;
            t.sink = 0;
            for (int j = 0; j < t.count; ++j) {
                t.manifest[j] = pending[j];
                t.waiting[pending[j]] = -1;
            }
            t.position = t.entry;
            t.id = entities_.spawn({t.position});
            continue;
        }
        if (t.stall) {
            --t.stall;
            if (t.next > t.age)
                --t.next;
            float descent = std::min(.02F, emergencyDescent - t.sink);
            t.position.y -= descent;
            t.sink += descent;
            entities_.setPosition(t.id, t.position);
            continue;
        }
        t.sink = std::max(0.F, t.sink - .10F);
        ++t.age;
        if (t.phase == Transport::returning && t.age >= 720) {
            t.phase = Transport::idle;
            t.available = tick_ + 900;
            entities_.destroy(t.id);
            continue;
        }
        if (t.phase == Transport::inbound && t.age >= 1200) {
            t.phase = Transport::unloading;
            t.age = 0;
        }
        const float progress = t.phase == Transport::inbound     ? float(t.age) / 1200
                               : t.phase == Transport::returning ? 1.F - float(t.age) / 720
                                                                 : 1.F;
        const float x = std::min(1.F, progress / .70F), y = std::max(0.F, (progress - .70F) / .30F);
        t.position = {std::lerp(t.entry.x, t.hover.x, x * (2 - x)),
                      std::lerp(t.entry.y, t.hover.y, y * y * (3 - 2 * y)) - t.sink, t.hover.z};
        if (t.carrier && t.phase == Transport::unloading) {
            t.position.x += t.direction() * carrierTravel * float(t.age) / (36 * t.count);
        }
        entities_.setPosition(t.id, t.position);
        t.doors = std::clamp(t.phase == Transport::inbound     ? t.age - 1155
                             : t.phase == Transport::returning ? 45 - t.age
                                                               : 45,
                             0, 45);
        if (t.phase != Transport::unloading || t.age < t.next || t.riders[0].actor ||
            t.riders[1].actor)
            continue;
        if (t.released == t.count) {
            t.hover.x = t.position.x;
            t.phase = Transport::returning;
            t.age = 0;
            continue;
        }
        if (t.carrier) {
            float side = t.released % 2 ? 1.F : -1.F;
            auto &d = drones_[t.manifest[t.released++]];
            t.waiting[d.slot] = 0;
            const auto home = d.home;
            d.home = t.position + Vec3{0, 0, side * 7.F};
            spawn_drone(d, entities_);
            if (!assault_)
                d.home = home;
            d.velocity = d.steering = {t.direction() * 9.F, 0, side * 22.F};
            t.next = t.age + 36;
        } else {
            for (int j = 0; j < 2 && t.released < t.count; ++j)
                t.riders[j] = {t.manifest[t.released++], t.position.y - 3, 12.F};
            t.next = t.age + 145;
        }
    }
}
