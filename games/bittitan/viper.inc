// Included by game.cpp. The host selects live contacts again at launch. Never
// let a radar echo, dead drone slot or recycled deployment authorize a shot.
template <class Visit> void Game::air_contacts(const Player &p, Visit visit, bool guided) const {
    for (const auto &[actor, slot] : squad_) {
        const auto &e = slot.player;
        if (is_aircraft(e.chassis) && e.armor > 0 && !p.friendly(e) && !e.flight.grounded &&
            (!guided || (!e.cloakTicks && !e.flareTicks)))
            visit(slot.entity, e.flight.position, e.flight.velocity);
    }
    for (const auto &d : drones_)
        if (d.health > 0 && !d.friendly(p.actor))
            visit(d.id, d.position, d.velocity);
    for (const auto &t : transports_)
        if (t.active() && t.team != DominationMatch::team(p.actor))
            visit(t.id, t.position, Vec3{});
}

bool Game::launch_hydra() {
    auto &p = player_;
    if (p.jamUntil > tick_)
        return false;
    const auto view = camera();
    const auto axis = normalized(view.target - view.eye);
    const auto origin = raised(p.feet, frame(p.chassis).height * .82F);
    struct Target {
        birch::EntityHandle id;
        Vec3 position;
        float score;
    };
    constexpr int limit = 4;
    std::array<Target, limit> targets{};
    int count = 0;
    air_contacts(p, [&](birch::EntityHandle id, Vec3 position, Vec3) {
        const auto delta = position - origin;
        const float distance = length(delta);
        if (distance > ViperKit::range || distance < .1F)
            return;
        const float alignment = dot(axis, delta / distance);
        if (alignment < (p.scanTicks ? .50F : .90F))
            return;
        const float score = (p.lockTicks == Player::lockTime && id == p.lockTarget ? 2.F : 0.F) +
                            alignment - distance / ViperKit::range;
        if ((count == limit && score <= targets[limit - 1].score) ||
            arena_->physics().raycast(origin, delta))
            return;
        int at = count;
        while (at && score > targets[at - 1].score)
            --at;
        if (at == limit)
            return;
        count = std::min(count + 1, limit);
        for (int k = count - 1; k > at; --k)
            targets[k] = targets[k - 1];
        targets[at] = {id, position, score};
    });
    if (!count)
        return false;
    const auto &gun = frame(p.chassis).weapons[1];
    for (int i = 0; i < count; ++i) {
        const auto &target = targets[i];
        const auto side = screen_right(p.yaw) * (i % 2 ? 1.F : -1.F);
        const auto start = firing_origin(origin, origin + side * 1.45F, .2F);
        const auto direction = normalized(target.position - start);
        const auto id = entities_.spawn({start});
        projectiles_.push_back({id, ProjectileKind::rocket, start, direction * 195.F, gun.color,
                                gun.damage, gun.radius, .38F, 165, pilot_, target.id, seeker,
                                gun.id});
    }
    p.lockTicks = p.lockGrace = 0;
    p.lockTarget = {};
    return true;
}

// Skyfall uses the short-lived ordnance registry. It never consumes ambient
// drone slots, qualifies for a flag or respawns with a carrier.
void Game::launch_skyfall() {
    auto &p = player_;
    p.coreTicks = ViperKit::swarmTicks;
    const auto center = raised(p.feet, frame(p.chassis).height * .86F);
    const auto forward = look(p.yaw), right = screen_right(p.yaw);
    for (int i = 0; i < ViperKit::swarmSize; ++i) {
        const float side = i % 2 ? 1.F : -1.F;
        const int row = i / 2;
        const auto offset = right * (side * (2.1F + .55F * (row % 2))) +
                            Vec3{0, .63F * (row / 2), 0} + forward * .8F;
        const auto start = firing_origin(center, center + offset, .22F);
        const auto launch = forward * (46.F - 9.F * row) + right * (side * (9.F + 8.F * row)) +
                            Vec3{0, 20.F + row * 10.F, 0};
        const auto id = entities_.spawn({start});
        projectiles_.push_back({id,
                                ProjectileKind::pulse,
                                start,
                                launch,
                                {.56F, 1.F, .25F, 1.F},
                                32.F,
                                0.F,
                                .32F,
                                ViperKit::swarmTicks,
                                pilot_,
                                {},
                                interceptor,
                                WeaponId::skyfall});
        projectiles_.back().interceptorSlot = i;
    }
    burst(center, ice, 2.4F);
}

void Game::advance_interceptor(Projectile &drone) {
    // Keep kill credit tied to the original deployment, including on a host
    // where player_ is exchanged with a seat only during its combat stage.
    SquadMember *owner = nullptr;
    if (basin())
        for (auto &[id, seat] : squad_)
            if (seat.entity == drone.source) {
                owner = &seat;
                break;
            }
    const auto &pilot = owner ? owner->player : player_;
    const int age = ViperKit::swarmTicks - drone.life;
    if ((basin() ? !owner : pilot_ != drone.source) || pilot.armor <= 0 ||
        pilot.chassis != Chassis::viper || --drone.life <= 0) {
        drone.life = 0;
        entities_.destroy(drone.id);
        return;
    }

    const int slot = drone.interceptorSlot;
    const int phase = age + slot * 3;
    const Vec3 at = drone.position;
    const auto &world = arena_->physics();
    // Stagger searches and gunfire. Of equally close contacts each wing
    // prefers a different bearing and keeps its mark through crossings.
    if (age >= 18 && phase % 6 == 0) {
        const float angle = slot * 2.399963F;
        const auto bearing = look(angle);
        birch::EntityHandle target{};
        Vec3 mark{}, movement{};
        float best = 1.e6F;
        const auto home = raised(pilot.feet, 6.F);
        if (pilot.jamUntil <= tick_)
            air_contacts(pilot, [&](birch::EntityHandle id, Vec3 pos, Vec3 velocity) {
                if (lengthSquared(pos - home) > ViperKit::range * ViperKit::range)
                    return;
                const auto delta = pos - at;
                const float score = length(delta) - 58.F * dot(normalized(delta), bearing) -
                                    (id == drone.target ? 42.F : 0.F);
                if (score >= best || world.raycast(at, delta))
                    return;
                target = id;
                mark = pos;
                movement = velocity;
                best = score;
            });
        drone.target = target;
        const float orbit = angle + age * (slot % 2 ? .014F : -.014F);
        const auto arc = look(orbit);
        Vec3 goal = home + arc * (ViperKit::patrolRadius + 12.F * (slot % 3)) +
                    Vec3{0, 49.F + 10.F * slot, 0};
        if (target.generation) {
            const float distance = length(mark - at);
            goal = mark + movement * std::min(.8F, distance / 120.F) + arc * (26.F + 4.F * slot) +
                   Vec3{0, 16.F + 6.F * (slot % 4), 0};
            if (phase % 24 == 0 && distance <= ViperKit::gunRange) {
                const auto hit = trace(at, mark, false, 0, drone.source);
                const auto end = hit.entity ? hit.point : mark;
                tracers_.push_back({at, end, drone.color, 4, .09F});
                tracers_.back().life = 5;
                if (hit.entity == target) {
                    if (owner)
                        exchange(*owner);
                    air_burst(end,
                              {"Skyfall", interceptor, drone.color, 0, drone.damage, 0,
                               WeaponId::skyfall},
                              target);
                    if (owner)
                        exchange(*owner);
                }
            }
        }
        const Vec3 course = goal - at;
        const auto desired =
            normalized(course) * (lengthSquared(course) > 85.F * 85.F ? 108.F : 68.F);
        drone.velocity = lerp(drone.velocity, desired, .39F);
    }
    // Deflect along facades, climbing past the roof before resuming pursuit.
    const Vec3 next = at + drone.velocity * stepSeconds;
    if (const auto hit = world.sweep_sphere(at, next, .26F)) {
        const auto n = hit->normal;
        drone.velocity = drone.velocity - n * std::min(0.F, dot(n, drone.velocity)) + n * 9.F;
        if (std::abs(n.y) < .5F)
            drone.velocity.y = std::max(48.F, drone.velocity.y);
    } else {
        drone.position = next;
        entities_.setPosition(drone.id, next);
    }
}

// Missiles stop on terrain without using the ground splash path. Flak that
// does not encounter an aircraft continues through ordinary direct-hit logic.
bool Game::air_burst(Vec3 point, const Weapon &weapon, birch::EntityHandle direct) {
    const bool flak = weapon.id == WeaponId::flak;
    // Only a physical air contact arms the fragments. Flares can break a
    // missile lock but cannot stop a shell from bursting on the airframe.
    if (flak) {
        bool armed = false;
        air_contacts(player_, [&](birch::EntityHandle id, Vec3, Vec3) { armed |= id == direct; },
                     false);
        if (!armed)
            return false;
    }
    const float radius = flak ? ViperKit::fragmentRange : weapon.radius;
    const auto amount = [&](birch::EntityHandle id) {
        return flak ? ViperKit::flakDamage * (id == direct ? 1.F : .5F) : weapon.damage;
    };
    const auto exposed = [&](birch::EntityHandle id, Vec3 center) {
        if (id != direct && lengthSquared(center - point) > radius * radius)
            return false;
        return !arena_->physics().raycast(point, center - point) &&
               !blocked_by_barrier(point, center, pilot_);
    };
    for (auto &[actor, slot] : squad_) {
        const auto &e = slot.player;
        if (is_aircraft(e.chassis) && !e.flight.grounded && e.armor > 0 && !player_.friendly(e) &&
            exposed(slot.entity, e.flight.position))
            hit_player(slot, amount(slot.entity), weapon.kind, true, 0, point - e.flight.position,
                       weapon.id);
    }
    for (auto &t : transports_)
        if (t.active() && t.team != DominationMatch::team(player_.actor) &&
            exposed(t.id, t.position))
            hit_transport(t, amount(t.id));
    for (auto &d : drones_)
        if (d.health > 0 && !d.friendly(player_.actor) && exposed(d.id, d.position))
            damage(d, amount(d.id));
    burst(point, weapon.color, flak ? 5.F : 4.F, flak ? Contact::flakBurst : Contact::standard);
    return true;
}

void Game::jam_airspace() {
    const auto center = raised(player_.feet, 5.F);
    const auto nearby = [&](Vec3 at) {
        return lengthSquared(at - center) <= ViperKit::jammer * ViperKit::jammer;
    };
    for (auto &d : drones_) {
        if (d.health <= 0 || d.friendly(player_.actor) || !nearby(d.position))
            continue;
        burst(d.position, violet, d.locust() ? 1.5F : 3.F, Contact::jamHit);
        if (d.locust()) {
            auto &hunt = hunts_[flock_index(d)];
            hunt = {.cooldown = std::max(hunt.cooldown, ViperKit::jamTicks)};
            continue;
        }
        if (d.hornet()) {
            if (d.diving)
                end_pass(d);
            d.egressUntil = std::max(d.egressUntil, tick_ + ViperKit::jamTicks);
            d.interceptTarget = {};
        }
        d.diving = false;
        d.diveTarget = {};
        d.attackTicks = std::max(d.attackTicks, ViperKit::jamTicks);
    }
    for (auto &[actor, slot] : squad_) {
        auto &e = slot.player;
        if (!is_aircraft(e.chassis) || e.armor <= 0 || player_.friendly(e))
            continue;
        if (nearby(e.flight.position)) {
            burst(e.flight.position, violet, 5.F, Contact::jamHit);
            e.jamUntil = std::max(e.jamUntil, tick_ + ViperKit::jamTicks);
            e.lockTicks = e.lockGrace = 0;
            e.lockTarget = {};
        }
        for (auto &shot : projectiles_)
            if (shot.source == slot.entity && shot.target.generation && nearby(shot.position))
                shot.target = {};
    }
    burst(center, violet, ViperKit::jammer, Contact::jamWave);
}

void Game::viper_aim(Input &in, const Player &p) const {
    if (p.critical)
        return;
    const auto eye = raised(p.feet, frame(p.chassis).height * .72F);
    float best = ViperKit::range;
    Vec3 aim{};
    air_contacts(p, [&](birch::EntityHandle, Vec3 position, Vec3 velocity) {
        const auto delta = position - eye;
        const float distance = length(delta);
        if (distance >= best || arena_->physics().raycast(eye, delta))
            return;
        best = distance;
        aim = delta + velocity * (std::max(0.F, distance - Tracer::instantRange) /
                                  (ViperKit::flakSpeed * 60.F));
    });
    if (best == ViperKit::range)
        return;
    const float yaw = flight::wrap(p.yaw - std::atan2(aim.x, -aim.z));
    const float pitch = std::atan2(aim.y, length(horizontal(aim))) - p.pitch;
    const float heading = p.yaw - in.yawDelta;
    const auto move = look(heading) * in.forward + screen_right(heading) * in.right;
    in.yawDelta = std::clamp(yaw, -.09F, .09F);
    in.pitchDelta = std::clamp(pitch, -.08F, .08F);
    in.forward = dot(move, look(p.yaw - in.yawDelta));
    in.right = dot(move, screen_right(p.yaw - in.yawDelta));
    in.sprint = false;
    in.fire = std::abs(yaw) < .045F && std::abs(pitch) < .045F;
    in.core = p.core_ready();
    in.ability[0] = !in.core && in.fire && !p.cooldown[1];
    in.ability[1] = !p.scanTicks && !p.cooldown[2];
    in.ability[2] = best < ViperKit::jammer && !p.cooldown[3];
}
