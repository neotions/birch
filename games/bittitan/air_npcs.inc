// Host-owned air traffic. The flocks have stable member slots
// for formation offsets, but each member has its own live Birch entity.
namespace {
constexpr std::array<Vec3, 4> hornetRoutes{
    {{-144, 289, -80}, {362, 257, 75}, {-438, 272, -96}, {102, 303, -305}}};
constexpr std::array<Vec3, Drone::swarms> locustRoutes{
    {{-Arena::spacing, 9, 0}, {380, 10, 76}, {0, 12, 2 * Arena::spacing}, {-423, 12, 0}}};
constexpr float hornetPatrol = 10.F, hornetPursuit = 14.F, locustSpeed = 10.F;
constexpr int hornetPeriod = 72 * 60, locustPeriod = 40 * 60, scanPeriod = 20 * 60;

int flock_begin(const Drone &d) {
    if (d.team >= 0)
        return Drone::combatCount + d.team * Drone::scoutsPerSide;
    return Drone::hornets + (d.slot - Drone::hornets) / Drone::swarmSize * Drone::swarmSize;
}

int swarm_phase(int flock, int tick, int period) {
    return (tick % period + flock * period / Drone::swarms) % period;
}

// Keep the outer wing's route within patrol speed so the formation can keep up.
Vec3 hornet_route(int slot, int tick, bool roam = false) {
    const int group = slot / 3;
    const float wing = float(slot % 3 - 1);
    const float angle =
        float(tick % hornetPeriod) * (2.F * std::numbers::pi_v<float> / hornetPeriod) +
        float(group) * 1.5F - std::abs(wing) * .19F;
    const float r = 100.F + wing * 13.F;
    auto origin = hornetRoutes[group];
    if (roam) {
        origin.x *= .42F;
        origin.z *= .46F;
    }
    return origin + Vec3{r * std::cos(angle), 9 * std::sin(2 * angle), r * std::sin(angle)};
}

// Each arena's route is still subject to collision.
Vec3 locust_route(int slot, int tick, bool scattering, const Arena &arena) {
    const int first = arena.domination() ? Drone::combatCount : Drone::hornets;
    const int size = arena.domination() ? Drone::scoutsPerSide : Drone::swarmSize;
    const int flock = (slot - first) / size;
    const int member = (slot - first) % size;
    const float offset = float(member) * (2.F * std::numbers::pi_v<float> / float(size));
    if (arena.eden()) {
        const float a = 2 * std::numbers::pi_v<float> *
                        (float(flock) / (arena.domination() ? 2 : 4) + float(tick % 4800) / 4800);
        const float r = 83.F + std::cos(offset) * (scattering ? 8.F : 4.F);
        return {r * std::cos(a), 24.F + std::sin(offset + a) * 2, r * std::sin(a)};
    }
    if (arena.domination()) {
        // Mirror the two flocks along the open central approaches between each
        // staging depot and the flank objectives, following local terrain grade.
        const float side = flock ? 1.F : -1.F;
        constexpr int period = 120 * 60;
        const float t = (tick % period) * (2.F * std::numbers::pi_v<float> / period);
        const float spread = scattering ? 11.F : 5.F;
        const float rx = side * ((arena.mountain() ? 198.F : 180.F) * std::cos(t + .35F) +
                                 spread * std::cos(offset + t * 3));
        const float rz = side * (4.F * std::sin(t * 4) + spread * std::sin(offset + t * 3));
        return {rx, arena.ground(rx, rz) + 13.5F + 2.2F * std::sin(offset * 2 + t * 5), rz};
    }
    if (arena.roam()) {
        // Each neutral swarm follows an open east-west lane in Downtown.
        const float t =
            2 * std::numbers::pi_v<float> * swarm_phase(flock, tick, locustPeriod) / locustPeriod;
        const float x = (flock % 2 ? 115.F : -115.F) + 42.F * std::sin(t) + 5.F * std::cos(offset);
        const float z = (flock < 2 ? -1.F : 1.F) * city_layout::spacing +
                        (scattering ? 6.F : 3.F) * std::sin(offset + t);
        return {x, arena.ground(x, z) + 16.F + 2.2F * std::sin(offset + t), z};
    }
    // Harbor has a travelling ribbon, a warning ring and a short perch at Metro.
    const int phase = swarm_phase(flock, tick, locustPeriod);
    const float angle = float(phase) * (2.F * std::numbers::pi_v<float> / locustPeriod);
    const float travel = std::sin(angle);
    const float spread = scattering ? 14.F : 3.F + 4.F * std::max(0.F, std::cos(2 * angle));
    const float width = flock == 1 ? 30.F : 53.F;
    auto center = locustRoutes[flock];
    center.x += width * travel;
    if (flock == 0) {
        center.y += 19.F * std::clamp(1.45F - 1.7F * std::abs(travel), 0.F, 1.F);
        if (!scattering && phase < 130)
            return {-Arena::spacing + (member < 6 ? 7.6F : -7.6F), 20.6F,
                    (float(member % 6) - 2.5F) * 3};
    }
    const float twist = offset + 3 * angle;
    return center + Vec3{std::cos(twist) * spread, std::sin(offset * 2 + angle) * 2.1F,
                         std::sin(twist) * spread};
}

void spawn_drone(Drone &d, birch::EntityRegistry &entities) {
    d.position = d.home;
    d.id = entities.spawn({d.position});
    d.health = d.max_health();
    entities.attachAttribute(d.id, birch::Attribute::health, {0.F, d.health, d.health});
    d.attackTicks = 90 + (d.team < 0 ? d.slot : d.slot % 12) * 7;
    d.diving = false;
    d.velocity = d.steering = {};
    d.egressUntil = d.scatterTicks = 0;
    d.objective = -1;
    d.scatterTicks = d.respawnTick = 0;
}
} // namespace

#include "domination_air.inc"

void Game::populate_drones() {
    const bool dom = domination();
    const int count = dom ? Drone::downtownCount : Drone::capacity;
    drones_.resize(count);
    for (int slot = 0; slot < count; ++slot) {
        auto &d = drones_[slot];
        d.assign(slot, dom);
        d.home = !d.hornet ? locust_route(slot, 0, false, *arena_)
                 : dom     ? launch_pad(d, 0)
                           : hornet_route(slot, 0, arena_->roam());
        // Check from open sky so a new city building cannot enclose a spawn.
        const auto clear = [&](Vec3 home) {
            const Vec3 sky{home.x, flight::gunshipEntry, home.z};
            if (const auto hit = arena_->physics().sweep_sphere(sky, home, d.radius()))
                home.y = std::lerp(sky.y, home.y, hit->fraction) + .25F;
            return home;
        };
        d.home = clear(d.home);
        const float maxHeight =
            !d.hornet && arena_->mountain()
                ? std::max(d.ceiling(), arena_->ground(d.home.x, d.home.z) + 45.F)
                : d.ceiling();
        if (arena_->roam() && d.home.y > maxHeight) {
            for (int attempt = 1; attempt <= 48 && d.home.y > maxHeight; ++attempt)
                d.home = clear(locust_route(slot, attempt * 50, false, *arena_));
        }
        if (!dom && !arena_->roam() && d.home.y > maxHeight)
            d.home = clear(d.hornet ? hornetRoutes[slot / 3]
                                    : locustRoutes[(slot - Drone::hornets) / Drone::swarmSize]);
        if (d.home.y > maxHeight)
            throw std::runtime_error("No clear drone spawn below route ceiling");
        spawn_drone(d, entities_);
    }
    relay_ = {};
}

bool Game::sheltered(Vec3 feet) const {
    const auto delta = feet - AirRelay::location;
    return relay_.active() && delta.y < AirRelay::height &&
           lengthSquared(horizontal(delta)) <= AirRelay::radius * AirRelay::radius;
}

void Game::damage(Drone &d, float amount) {
    drone_hit(d, amount, pilot_, player_.actor);
}

void Game::drone_hit(Drone &d, float amount, birch::EntityHandle source, int actor) {
    if (d.health <= 0 || d.friendly(actor) || amount <= 0 ||
        !entities_.applyHit(source, d.id, birch::Attribute::health, -amount))
        return;
    d.health = *entities_.attribute(d.id, birch::Attribute::health);
    if (!domination() || (actor && actor == player_.actor)) {
        player_.hits.confirm(tick_, HitKind::normal, amount);
        sounds_.hit = true;
    }
    if (d.diving && (d.suppression += amount) >= d.max_health() * .25F)
        end_pass(d);
    if (!d.hornet) {
        const int first = flock_begin(d);
        for (int i = first; i < first + (d.team < 0 ? Drone::swarmSize : Drone::scoutsPerSide); ++i)
            drones_[i].scatterTicks = 85;
    }
    if (d.health > 0)
        return;
    burst(d.position, d.hornet ? ember : gold, d.hornet ? 3.3F : .85F);
    sounds_.blast |= d.hornet;
    if (!domination()) {
        award(d.hornet ? 5 : 1);
        ++kills_;
    } else if (actor > 0 && actor <= DominationMatch::parkedLast) {
        grant_points(actor, d.hornet ? DominationMatch::hornetKill : DominationMatch::locustKill,
                     d.hornet ? 2 : 1);
    }
    d.diving = false;
    entities_.destroy(d.id);
    d.respawnTick = tick_ + (d.team < 0 ? 90 : d.hornet ? 8 : 20) * 60;
}

void Game::update_drones() {
    const auto &physics = arena_->physics();
    const bool dom = domination();
    const int patrolTick = dom ? match_.elapsed : tick_;
    // A single pressure plate can be claimed by any living ground player.
    // Resolve before scanning, so slot order cannot affect who gets covered.
    if (!dom) {
        relay_.remaining = decay(relay_.remaining);
        for (auto &[actor, slot] : squad_) {
            const auto &p = slot.player;
            if (!relay_.remaining && p.armor > 0 && !is_aircraft(p.chassis) &&
                lengthSquared(p.feet - AirRelay::location) <=
                    AirRelay::triggerRadius * AirRelay::triggerRadius)
                relay_.remaining = AirRelay::cycle;
        }
    }
    for (auto &[actor, slot] : squad_) {
        auto &p = slot.player;
        if (p.armor <= 0 || is_aircraft(p.chassis) || p.cloakTicks || sheltered(p.feet)) {
            p.markedTicks = 0;
            continue;
        }
        p.markedTicks = decay(p.markedTicks);
        const Vec3 center =
            raised(p.feet, (slot.motor ? slot.motor->height() : frame(p.chassis).height) * .65F);
        // Exposure ends immediately under a roof or when the last observer dies.
        bool observed = false;
        for (const auto &d : drones_) {
            if (d.hornet || d.health <= 0 || d.scatterTicks || d.friendly(int(actor)) ||
                lengthSquared(center - d.position) > 42.F * 42.F)
                continue;
            // The two Downtown approaches have matching scan windows.
            const int flock = (d.slot - Drone::hornets) / Drone::swarmSize;
            const int phase = swarm_phase(dom ? 0 : flock, patrolTick, scanPeriod);
            const bool scanning = phase >= 610 && phase < 680;
            if ((p.markedTicks || scanning) && !physics.raycast(d.position, center - d.position)) {
                observed = true;
                if (scanning)
                    p.markedTicks = 90;
                break;
            }
        }
        if (!observed)
            p.markedTicks = 0;
    }

    if (dom && patrolTick % 480 == 0) {
        for (int team = 0; team < 2; ++team) {
            std::array<Drone *, Drone::combatCount / 2> queue{};
            int waiting = 0;
            for (auto &d : drones_)
                if (d.team == team && d.hornet && d.health <= 0 && tick_ >= d.respawnTick)
                    queue[waiting++] = &d;
            std::sort(queue.begin(), queue.begin() + waiting,
                      [](auto a, auto b) { return a->respawnTick < b->respawnTick; });
            int launched = 0;
            for (int j = 0; j < waiting && launched < 3; ++j) {
                auto &d = *queue[j];
                for (int attempt = 0; attempt < 4; ++attempt) {
                    const auto pos = launch_pad(d, attempt);
                    if (physics.sweep_sphere(pos, raised(pos, 3.F), d.radius()) ||
                        std::ranges::any_of(squad_, [&](const auto &entry) {
                            return entry.second.player.armor > 0 &&
                                   lengthSquared(entry.second.player.feet - pos) < 15.F * 15.F;
                        }))
                        continue;
                    d.home = pos;
                    spawn_drone(d, entities_);
                    ++launched;
                    break;
                }
            }
        }
    }
    for (auto &d : drones_) {
        if (d.health <= 0) {
            if (dom && d.hornet)
                continue;
            if (tick_ >= d.respawnTick && std::ranges::none_of(squad_, [&](const auto &member) {
                    const auto &p = member.second.player;
                    return p.armor > 0 && lengthSquared(p.feet - d.home) < 45.F * 45.F;
                }))
                spawn_drone(d, entities_);
            continue;
        }

        d.attackTicks = decay(d.attackTicks);
        d.scatterTicks = decay(d.scatterTicks);
        // Stagger steering decisions at 10 Hz. Movement and all hit volumes
        // continue to advance on every 60 Hz world tick.
        if ((tick_ + d.slot) % 6 == 0) {
            if (dom && d.hornet) {
                steer_fighter(d);
            } else if (d.hornet) {
                auto goal = hornet_route(d.slot, patrolTick + 27, arena_->roam());
                float nearest = 255.F * 255.F;
                const Player *target = nullptr;
                for (const auto &[actor, slot] : squad_) {
                    const auto &p = slot.player;
                    const auto delta = p.flight.position - d.position;
                    // Hornets contest fighters. Gunships are hunted by player aircraft.
                    if (p.armor <= 0 || p.cloakTicks || p.chassis != Chassis::aircraft || p.flight.grounded ||
                        p.flight.position.y < 18.F || lengthSquared(delta) >= nearest ||
                        physics.raycast(d.position, delta))
                        continue;
                    target = &p;
                    nearest = lengthSquared(delta);
                }
                if (target) {
                    const auto delta = target->flight.position - d.position;
                    const auto axis = normalized(delta);
                    // Peel away at close range, then return for another pass.
                    goal = nearest < 36.F * 36.F
                               ? d.position + normalized(cross(axis, Vec3{0, 1, 0})) * 48.F
                               : target->flight.position;
                    if (!d.attackTicks && nearest < 150.F * 150.F &&
                        dot(normalized(d.velocity), axis) > .55F) {
                        const auto pulse = entities_.spawn({d.position});
                        projectiles_.push_back({pulse, ProjectileKind::pulse, d.position,
                                                axis * 118.F, violet, 28.F, 0.F, .38F, 90, d.id});
                        d.attackTicks = 75;
                        sounds_.incoming = true;
                        sounds_.hostilePort = d.position;
                    }
                }
                goal.y = std::clamp(goal.y, 20.F, d.ceiling());
                const auto travel = goal - d.position;
                const float speed = target ? hornetPursuit : hornetPatrol;
                d.steering = normalized(travel) * std::min(speed, length(travel) * 3.F);
            } else {
                for (const auto &[actor, slot] : squad_) {
                    const auto &p = slot.player;
                    if (!d.friendly(int(actor)) && p.armor > 0 && p.chassis != Chassis::pilot &&
                        !is_aircraft(p.chassis) &&
                        lengthSquared(raised(p.feet, 5.F) - d.position) < 9.F * 9.F)
                        d.scatterTicks = 70;
                }
                auto goal = locust_route(d.slot, patrolTick + 14, d.scatterTicks > 0, *arena_);
                // Keep local separation bounded to a single formation, even
                // when two swarms overlap or a few members are on cooldown.
                const int first = flock_begin(d);
                for (int i = first;
                     i < first + (d.team < 0 ? Drone::swarmSize : Drone::scoutsPerSide); ++i) {
                    if (i == d.slot || drones_[i].health <= 0)
                        continue;
                    const auto diff = d.position - drones_[i].position;
                    const float near = lengthSquared(diff);
                    if (near < 4.F)
                        goal += diff * (4.F - near);
                }
                const auto travel = goal - d.position;
                d.steering = normalized(travel) * std::min(locustSpeed, length(travel) * 3.F);
            }
            // Steer away before contact. The shorter sweep below remains
            // authoritative, including between consecutive steering updates.
            const auto ahead = d.position + d.steering * .45F;
            if (physics.sweep_sphere(d.position, ahead, d.radius())) {
                d.steering =
                    d.steering * .18F + Vec3{0, (d.hornet ? hornetPatrol : locustSpeed) * .8F, 0};
            }
        }
        d.velocity = lerp(d.velocity, d.steering, d.hornet ? .077F : .17F);
        auto next = d.position + d.velocity * stepSeconds;
        const float maxHeight =
            !d.hornet && arena_->mountain()
                ? std::max(d.ceiling(), arena_->ground(next.x, next.z) + 45.F)
                : d.ceiling();
        const float minHeight = arena_->mountain() ? arena_->ground(next.x, next.z) + 1.F : 1.F;
        next.y = std::clamp(next.y, minHeight, maxHeight);
        if (!arena_->inside(next, 4.F) || physics.sweep_sphere(d.position, next, d.radius())) {
            d.velocity = -d.velocity * .45F;
            d.steering = normalized(d.home - d.position) * (d.hornet ? hornetPatrol : locustSpeed);
            continue;
        }
        d.position = next;
        entities_.setPosition(d.id, d.position);
    }
}
