// Host-owned air traffic. The flocks have stable member slots
// for formation offsets, but each member has its own live Birch entity.
namespace {
constexpr std::array<Vec3, 4> hornetRoutes{
    {{-144, 289, -80}, {362, 257, 75}, {-438, 272, -96}, {102, 303, -305}}};
constexpr std::array<Vec3, Drone::swarms> locustRoutes{
    {{-Arena::spacing, 9, 0}, {380, 10, 76}, {0, 12, 2 * Arena::spacing}, {-423, 12, 0}}};
constexpr float hornetPatrol = 12.F, hornetPursuit = 16.F, locustSpeed = 10.F;
constexpr int hornetPeriod = 60 * 60, locustPeriod = 40 * 60;

int flock_index(const Drone &d) {
    return d.team >= 0 ? d.team : (d.slot - Drone::neutralScouts) / Drone::swarmSize;
}

int flock_begin(const Drone &d, Drone::Roster roster) {
    return roster.first_scout() + flock_index(d) * roster.flockSize;
}

int swarm_phase(int flock, int tick, int period) {
    return (tick % period + flock * period / Drone::swarms) % period;
}

// Keep the outer wing's route within patrol speed so the formation can keep up.
Vec3 hornet_route(int slot, int tick, bool roam = false) {
    constexpr int lanes = int(hornetRoutes.size());
    static_assert(Drone::flightsPerSide == lanes * 2);
    const int flight = slot / Drone::flightSize;
    const int group = flight % lanes;
    const float wing = float(slot % Drone::flightSize - 1);
    const bool second = flight >= lanes;
    const float angle =
        float(tick % hornetPeriod) * (2.F * std::numbers::pi_v<float> / hornetPeriod) +
        float(group) * 1.5F - std::abs(wing) * .36F + (second ? std::numbers::pi_v<float> : 0.F);
    const float r = 95.F + wing * 19.F;
    auto origin = hornetRoutes[group];
    origin.y += wing * 10.F;
    if (second)
        origin.y -= 32.F;
    if (roam) {
        origin.x *= .42F;
        origin.z *= .46F;
    }
    return origin + Vec3{r * std::cos(angle), 9 * std::sin(2 * angle), r * std::sin(angle)};
}

Vec3 harpoon_route(const Drone &d, int tick, const DominationMatch &match) {
    const float lane = d.slot % Drone::harpoons ? 1.F : -1.F;
    const float t = float(tick % 5400) * (2.F * std::numbers::pi_v<float> / 5400);
    if (d.team < 0)
        return {lane * 154.F * std::cos(t), 85.F + 12.F * std::sin(t * 2),
                lane * 118.F * std::sin(t)};
    const float side = d.team ? 1.F : -1.F;
    const auto flank = match.flag_pos(lane < 0 ? 1 : 3);
    const auto center = match.flag_pos(2);
    if (match.map == DominationMatch::Map::fissure) {
        return {side * (85.F + 48.F * std::cos(t)), 162.F + 58.F * std::sin(t),
                42.F + 64.F * std::abs(std::sin(t * .5F)) + lane * 24.F};
    }
    return lerp(center, flank, .5F - .42F * std::cos(t)) +
           Vec3{side * (58.F + 35.F * std::sin(t)), 72.F, lane * 14.F};
}

// Each arena's route is still subject to collision.
Vec3 locust_route(int slot, int tick, bool scattering, const Arena &arena) {
    const int first = arena.domination() ? Drone::matchScouts : Drone::neutralScouts;
    const int size = arena.domination() ? Drone::scoutsPerSide : Drone::swarmSize;
    const int flock = (slot - first) / size;
    const int member = (slot - first) % size;
    const float offset = float(member) * (2.F * std::numbers::pi_v<float> / float(size));
    if (arena.fissure()) {
        const float side = flock ? 1.F : -1.F;
        constexpr int period = 100 * 60;
        const float t = float(tick % period) * (2.F * std::numbers::pi_v<float> / period);
        const float spread = scattering ? 10.F : 4.5F;
        const float rx = side * (95.F * std::cos(t) + spread * std::cos(offset + t * 2));
        const float rz = (flock ? 115.F : 36.F) + 20.F * std::sin(t) + spread * std::sin(offset);
        const float ry = (flock ? 26.F : 132.F) + 2.5F * std::sin(offset * 2 + t * 4);
        return {rx, ry, rz};
    }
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
    const int formationSlot = d.flight() * Drone::flightSize + d.slot % Drone::flightSize;
    d.attackTicks = d.harpoon() ? 300 : 90 + formationSlot * 7;
    d.diving = false;
    d.velocity = d.steering = {};
    d.bank = 0;
    d.interceptTarget = {};
    d.interceptStart = d.regroupUntil = 0;
    d.egressUntil = d.lastAirFight = 0;
    d.diveTarget = {};
    d.diveActor = 0;
    d.objective = -1;
    d.scatterTicks = d.respawnTick = 0;
}
} // namespace

#include "air_missions.inc"
#include "domination_air.inc"

static Vec3 assault_patrol(const assault::MatchState &front, const Drone &d, int tick) {
    const float angle = tick * (d.locust() ? .0032F : .0028F) + d.slot * 2.4F;
    const float radius = d.locust() ? 42.F : 78.F;
    const float height = d.locust() ? 20.F : 84.F;
    const bool upper = front.paired() && (front.lower || (!front.upper && d.slot % 2));
    auto at = front.goal(front.stage + int(upper)) +
              Vec3{radius * std::cos(angle), height, radius * std::sin(angle)};
    at.z = std::clamp(at.z, -1240.F, 990.F);
    at.x = std::clamp(at.x, -70.F, Arena::assault_east(at.z) - 15.F);
    at.y = std::max(at.y, assault::surface(at.x, at.z) + height);
    return at;
}

void Game::populate_drones() {
    hunts_ = {};
    const bool dom = team_match();
    const auto roster = drone_roster();
    const int count = roster.count();
    drones_.resize(count);
    for (int slot = 0; slot < count; ++slot) {
        auto &d = drones_[slot];
        d.assign(slot, roster);
        // Retain both flanks, the objective and the high carrier escort.
        if (assault_ && d.hornet() && d.patrol == 3)
            d.patrol = 5;
        d.home = dom && d.hornet() ? launch_pad(d, 0)
                 : assault_        ? assault_patrol(*assault_, d, 0)
                 : d.locust()      ? locust_route(slot, 0, false, *arena_)
                 : d.harpoon()     ? harpoon_route(d, 0, match_)
                                   : hornet_route(slot, 0, arena_->roam());
        // Check from open sky so a new city building cannot enclose a spawn.
        const auto clear = [&](Vec3 home) {
            const Vec3 sky{home.x, assault_ ? air_rules::assaultCeiling
                                            : arena_->fissure() ? 440.F : flight::gunshipEntry, home.z};
            if (const auto hit = arena_->physics().sweep_sphere(sky, home, d.radius()))
                home.y = std::lerp(sky.y, home.y, hit->fraction) + .25F;
            return home;
        };
        d.home = clear(d.home);
        const float baseCap =
            assault_ ? air_rules::assaultCeiling
                     : arena_->fissure() ? (d.locust() ? 160.F : fissure::fighterCeiling) : d.ceiling();
        const float maxHeight =
            d.locust() && arena_->mountain()
                ? std::max(baseCap, arena_->ground(d.home.x, d.home.z) + 45.F)
                : baseCap;
        if (arena_->roam() && d.locust() && d.home.y > maxHeight) {
            for (int attempt = 1; attempt <= 48 && d.home.y > maxHeight; ++attempt)
                d.home = clear(locust_route(slot, attempt * 50, false, *arena_));
        }
        if (!dom && !arena_->roam() && !d.harpoon() && d.home.y > maxHeight)
            d.home =
                clear(d.hornet() ? hornetRoutes[d.flight() % hornetRoutes.size()]
                                 : locustRoutes[(slot - Drone::neutralScouts) / Drone::swarmSize]);
        if (d.home.y > maxHeight)
            throw std::runtime_error("No clear drone spawn below route ceiling");
        spawn_drone(d, entities_);
    }
    if (dom)
        assign_flights();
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
    if (d.team < 0 || (actor && actor == player_.actor)) {
        player_.hits.confirm(tick_, HitKind::normal, amount);
        sounds_.hit = true;
    }
    if (d.hornet() && d.diving && (d.suppression += amount) >= d.max_health() * .25F)
        end_pass(d);
    if (d.locust()) {
        const auto roster = drone_roster();
        const int first = flock_begin(d, roster);
        for (int i = first; i < first + roster.flockSize; ++i) {
            drones_[i].scatterTicks = 85;
            drones_[i].escape = d.position;
        }
    }
    if (d.health > 0)
        return;
    if (d.team < 0) {
        award(d.locust() ? 1 : 5, AwardSource::drone);
        ++kills_;
    } else if (actor > 0 && actor <= DominationMatch::parkedLast) {
        const int victim = d.locust()    ? DominationMatch::locustKill
                           : d.harpoon() ? DominationMatch::harpoonKill
                                         : DominationMatch::hornetKill;
        grant_points(actor, victim, d.locust() ? 1 : 2);
    }
    retire_drone(d);
}

void Game::retire_drone(Drone &d) {
    burst(d.position, d.locust() ? gold : ember, d.locust() ? .85F : 3.3F);
    sounds_.blast |= !d.locust();
    d.health = 0;
    d.diving = false;
    entities_.destroy(d.id);
    d.respawnTick = tick_ + (d.team < 0 ? 90 : d.hornet() ? 8 : d.harpoon() ? 30 : 20) * 60;
}

void Game::steer_harpoon(Drone &d) {
    constexpr float cruise = 14.F;
    const auto tangent = [&](Vec3 toward) {
        if (lengthSquared(horizontal(toward)) < 1.F)
            return lengthSquared(horizontal(d.velocity)) > 1.F ? normalized(horizontal(d.velocity))
                                                               : Vec3{1, 0, 0};
        return normalized(Vec3{-toward.z, 0, toward.x}) * (d.slot % 2 ? 1.F : -1.F);
    };
    const auto center = [](const Player &p) {
        return raised(p.feet, frame(p.chassis).height * .55F);
    };
    const auto exposed = [&](const SquadMember &member) {
        const auto &p = member.player;
        if (p.parked || p.chassis == Chassis::pilot || is_aircraft(p.chassis) || p.armor <= 0 ||
            p.critical || p.cloakTicks || p.dome || sheltered(p.feet))
            return false;
        const auto target = center(p);
        return !arena_->physics().raycast(d.position, target - d.position) &&
               !blocked_by_barrier(d.position, target, d.id, d.radius());
    };
    if (!d.diving && !d.attackTicks) {
        float best = air_rules::harpoonRange * air_rules::harpoonRange;
        for (const auto &[id, member] : squad_) {
            if (id >= parkedBase ||
                (d.team >= 0 && (id > DominationMatch::seats || d.friendly(int(id)))))
                continue;
            const auto delta = center(member.player) - d.position;
            const float distance = lengthSquared(delta);
            if (delta.y > -24.F || distance >= best || !exposed(member))
                continue;
            // A walker only needs to counter one dive at a time.
            if (std::ranges::any_of(drones_, [&](const Drone &other) {
                    return other.harpoon() && other.diving && other.diveTarget == member.entity;
                }))
                continue;
            d.diveActor = id;
            d.diveTarget = member.entity;
            d.diveStart = tick_;
            d.diving = true;
            best = distance;
        }
    }
    if (d.diving) {
        const auto it = squad_.find(d.diveActor);
        const int elapsed = tick_ - d.diveStart;
        if (it == squad_.end() || it->second.entity != d.diveTarget || elapsed >= 8 * 60 ||
            !exposed(it->second)) {
            d.diving = false;
            d.attackTicks = 6 * 60;
        } else if (elapsed < air_rules::harpoonWarning) {
            // Keep crossing the target's sky without descending during the warning.
            auto direction = tangent(center(it->second.player) - d.position);
            if (dot(direction, d.velocity) < 0)
                direction = -direction;
            d.steering = direction * cruise;
            return;
        } else {
            const auto delta = center(it->second.player) - d.position;
            if (lengthSquared(delta) <= 3.5F * 3.5F) {
                hurt_member(it->second, d.id, 450.F, 0, -delta);
                retire_drone(d);
            } else {
                // End the next steering sweep at the walker to avoid hitting the floor behind it.
                const float speed =
                    std::min(air_rules::harpoonDive, length(delta) / (6 * stepSeconds));
                d.steering = normalized(delta) * speed;
            }
            return;
        }
    }
    const int patrolTick = team_match() ? match_.elapsed : tick_;
    const auto goal = assault_ ? assault_patrol(*assault_, d, patrolTick + 60)
                               : harpoon_route(d, patrolTick + 60, match_);
    auto travel = goal - d.position;
    // Bank around a moving waypoint instead of braking to a hover when it catches up.
    const float distance = length(horizontal(travel));
    const auto turn = tangent(travel) * std::max(0.F, 36.F - distance);
    if (distance >= 1.F)
        travel -= normalized(horizontal(travel)) * 18.F;
    d.steering = normalized(travel + turn) * cruise;
}

void Game::update_locusts() {
    constexpr int duration = 3 * 60, warning = 60, interval = 18, shots = 4;
    constexpr float range = air_rules::locustRange, pulseSpeed = 80.F;
    // Include travel time to the edge of the scan plus margin for a moving target.
    constexpr int pulseTicks = int(range / (pulseSpeed * stepSeconds)) + 12;
    const auto roster = drone_roster();
    const int first = roster.first_scout();
    const int size = roster.flockSize;
    for (auto &[id, member] : squad_)
        member.player.markedTicks = 0;

    for (int base = first; base + size <= int(drones_.size()); base += size) {
        const auto flock = std::span{drones_}.subspan(base, size);
        auto &hunt = hunts_[flock_index(flock.front())];
        hunt.cooldown = decay(hunt.cooldown);
        if (hunt.cooldown)
            continue;
        const auto exposed = [&](std::uint64_t id, const Player &p) {
            return id < parkedBase && !flock.front().friendly(int(id)) && !p.parked &&
                   p.armor > 0 && !p.critical && !is_aircraft(p.chassis) && !p.cloakTicks &&
                   !p.dome && !sheltered(p.feet);
        };
        const auto center = [](const SquadMember &member) {
            const auto &p = member.player;
            const float h = member.motor ? member.motor->height() : frame(p.chassis).height;
            return raised(p.feet, h * .5F);
        };
        const auto sees = [&](const Drone &d, Vec3 at, float limitSquared) {
            const auto delta = at - d.position;
            return d.health > 0 && !d.scatterTicks && lengthSquared(delta) < limitSquared &&
                   !arena_->physics().raycast(d.position, delta) &&
                   !blocked_by_barrier(d.position, at, d.id, 0.F);
        };
        if (!hunt.target.generation) {
            // Scan at steering frequency. Keep separate flocks off the same pilot.
            if (tick_ % 6)
                continue;
            float best = range * range;
            for (const auto &[id, member] : squad_) {
                if (!exposed(id, member.player) ||
                    std::ranges::any_of(hunts_, [&](const LocustHunt &other) {
                        return other.target == member.entity;
                    }))
                    continue;
                const auto at = center(member);
                for (const auto &d : flock) {
                    if (!sees(d, at, best))
                        continue;
                    best = lengthSquared(at - d.position);
                    hunt.target = member.entity;
                    hunt.actor = id;
                }
            }
            if (!hunt.target.generation)
                continue;
        }

        // Recheck the life and line of sight every tick, including on release.
        // Take turns firing, skipping dead, scattered or obstructed scouts.
        const auto it = squad_.find(hunt.actor);
        int observer = -1;
        if (hunt.age < duration && it != squad_.end() && it->second.entity == hunt.target &&
            exposed(hunt.actor, it->second.player)) {
            hunt.center = center(it->second);
            for (int i = 0; i < size; ++i) {
                const int index = (hunt.nextShooter + i) % size;
                if (sees(flock[index], hunt.center, range * range)) {
                    observer = index;
                    break;
                }
            }
        }
        if (observer < 0) {
            hunt = {};
            hunt.cooldown = 5 * 60;
            continue;
        }
        auto &p = it->second.player;
        p.markedTicks = duration - hunt.age;
        const int elapsed = hunt.age++ - warning;
        if (elapsed < 0 || elapsed >= shots * interval || elapsed % interval)
            continue;
        const auto &d = flock[observer];
        const auto delta = hunt.center - d.position;
        const auto aim = delta + p.velocity * (length(delta) / pulseSpeed);
        const auto bolt = entities_.spawn({d.position});
        const auto color = d.team < 0 ? gold : d.team ? ember : ice;
        projectiles_.push_back({bolt, ProjectileKind::pulse, d.position,
                                normalized(aim) * pulseSpeed, color, 8.F, 0.F, .22F, pulseTicks, d.id});
        projectiles_.back().droneTeam = d.team;
        hunt.nextShooter = (observer + 1) % size;
    }
}

// Rotate along the shortest arc and accelerate separately. Interpolating
// opposite velocities would brake to zero halfway through a reversal.
static Vec3 fighter_velocity(const Drone &d) {
    const float speed = length(d.velocity);
    const float requested = length(d.steering);
    if (requested < .01F)
        return d.velocity;
    const auto desired = d.steering / requested;
    if (speed < 1.F)
        return desired * std::min(requested, 12.F);
    const auto forward = d.velocity / speed;
    const float turn = (speed > 40.F ? 2.2F : 1.85F) * stepSeconds;
    const float cosine = dot(forward, desired);
    Vec3 heading = desired;
    if (cosine < std::cos(turn)) {
        auto side = desired - forward * cosine;
        if (lengthSquared(side) < .00001F)
            side = cross(forward, std::abs(forward.y) < .95F ? Vec3{0, 1, 0} : Vec3{1, 0, 0});
        heading = forward * std::cos(turn) + normalized(side) * std::sin(turn);
    }
    const float change = std::clamp(requested - speed, -26.F * stepSeconds, 18.F * stepSeconds);
    return normalized(heading) * std::min(speed + change, air_rules::pursuitSpeed);
}

void Game::update_drones() {
    const auto &physics = arena_->physics();
    const bool dom = team_match();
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
    update_locusts();

    if (dom && !assault_ && patrolTick % 240 == 0)
        assign_flights();
    for (auto &d : drones_) {
        if (d.health <= 0) {
            if (dom && d.team >= 0)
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
            if (d.harpoon()) {
                steer_harpoon(d);
                if (d.health <= 0)
                    continue;
            } else if (dom && d.hornet()) {
                steer_fighter(d);
            } else if (d.hornet()) {
                auto goal = hornet_route(d.slot, patrolTick + 27, arena_->roam());
                float nearest = 255.F * 255.F;
                const Player *target = nullptr;
                for (const auto &[actor, slot] : squad_) {
                    const auto &p = slot.player;
                    const auto delta = p.flight.position - d.position;
                    // Hornets contest fighters. Gunships are hunted by player aircraft.
                    if (p.armor <= 0 || p.cloakTicks || p.chassis != Chassis::aircraft ||
                        p.flight.grounded || p.flight.position.y < 18.F ||
                        lengthSquared(delta) >= nearest || physics.raycast(d.position, delta))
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
                d.steering = normalized(travel) * speed;
            } else {
                for (const auto &[actor, slot] : squad_) {
                    const auto &p = slot.player;
                    if (!d.friendly(int(actor)) && p.armor > 0 && p.chassis != Chassis::pilot &&
                        !is_aircraft(p.chassis) &&
                        lengthSquared(raised(p.feet, 5.F) - d.position) < 9.F * 9.F) {
                        d.scatterTicks = 70;
                        d.escape = raised(p.feet, 5.F);
                    }
                }
                const auto roster = drone_roster();
                const int first = flock_begin(d, roster);
                const int size = roster.flockSize;
                const auto &hunt = hunts_[flock_index(d)];
                Vec3 goal;
                if (hunt.target.generation && !d.scatterTicks) {
                    // Circle above the mark in alternating high and low slots.
                    const float offset =
                        (d.slot - first) * (2.F * std::numbers::pi_v<float> / size);
                    const float angle = offset + hunt.age * .014F;
                    goal = hunt.center + Vec3{9.F * std::cos(angle), d.slot % 2 ? 12.F : 9.F,
                                              9.F * std::sin(angle)};
                } else
                    goal = assault_ ? assault_patrol(*assault_, d, tick_ + 14)
                                    : locust_route(d.slot, patrolTick + 14, d.scatterTicks > 0, *arena_);
                // Match nearby flockmates. On a hit, split away from the
                // impact, then fade the turn out and rejoin the moving flock.
                Vec3 center{}, flow{}, separation{};
                int neighbors = 0;
                for (int i = first; i < first + size; ++i) {
                    if (i == d.slot || drones_[i].health <= 0)
                        continue;
                    const auto diff = d.position - drones_[i].position;
                    const float near = lengthSquared(diff);
                    if (near < 12.F * 12.F) {
                        center += drones_[i].position;
                        flow += drones_[i].velocity;
                        ++neighbors;
                    }
                    if (near < 3.F * 3.F)
                        separation += diff * (1.F - near / 9.F);
                }
                auto desired = (goal - d.position) * 2.F;
                if (neighbors) {
                    const float share = 1.F / float(neighbors);
                    desired += flow * share * .55F + (center * share - d.position) * .38F;
                }
                if (d.scatterTicks) {
                    const auto away = normalized(horizontal(d.position - d.escape));
                    const auto split = Vec3{-away.z, 0, away.x} * (d.slot % 2 ? 5.F : -5.F);
                    const float panic = std::min(1.F, float(d.scatterTicks) / 45.F);
                    desired = lerp(desired, away * 12.F + split + Vec3{0, 3, 0}, panic);
                }
                desired += separation * 3.F;
                d.steering = normalized(desired) * std::min(locustSpeed, length(desired));
            }
            // Steer away before contact. The shorter sweep below remains
            // authoritative, including between consecutive steering updates.
            // During a dive only look to the next steering tick. Extrapolating
            // through a short walker into the pavement would cancel every hit.
            if (d.hornet()) {
                // Test actual velocity: a new heading can't instantly clear a wall.
                const auto ahead = d.position + d.velocity * .95F;
                const float cruise = dom ? air_rules::patrolSpeed : hornetPatrol;
                if (!arena_->inside(ahead, 8.F)) {
                    const auto inward = horizontal(air_patrol_point(ahead) - ahead);
                    d.steering = normalized(inward) * cruise;
                } else if (auto hit = physics.sweep_sphere(d.position, ahead, d.radius() + .4F)) {
                    const auto lateral = d.velocity - hit->normal * dot(d.velocity, hit->normal);
                    const float climb = hit->normal.y < -.3F ? -.6F : .75F;
                    d.steering = normalized(lateral + hit->normal * (cruise * .45F) +
                                            Vec3{0, cruise * climb, 0}) * cruise;
                }
            } else {
                const float aheadTime = d.harpoon() && d.diving ? 6 * stepSeconds : .45F;
                const auto ahead = d.position + d.steering * aheadTime;
                if (physics.sweep_sphere(d.position, ahead, d.radius()))
                    d.steering = d.steering * .18F + Vec3{0, locustSpeed * .8F, 0};
            }
        }
        const auto previous = d.velocity;
        d.velocity = d.hornet() ? fighter_velocity(d)
                                : lerp(d.velocity, d.steering, d.diving ? .17F : .095F);
        auto next = d.position + d.velocity * stepSeconds;
        const float baseCap =
            assault_ ? air_rules::assaultCeiling
                     : arena_->fissure() ? (d.locust() ? 160.F : fissure::fighterCeiling) : d.ceiling();
        const float maxHeight = d.locust() && arena_->mountain()
                                    ? std::max(baseCap, arena_->ground(next.x, next.z) + 45.F)
                                    : baseCap;
        const float minHeight = arena_->mountain() ? arena_->ground(next.x, next.z) + 1.F : 1.F;
        // A carrier may release scouts above their ordinary patrol ceiling.
        // Descend at flight speed instead of teleporting through rooftops.
        const float ceiling = dom && d.position.y > maxHeight
            ? std::max(maxHeight, d.position.y - 18.F * stepSeconds) : maxHeight;
        if (d.hornet() && (next.y > ceiling || next.y < minHeight)) {
            // Roll out along the ceiling instead of spending thrust on a
            // vertical component that the altitude clamp would discard.
            auto along = horizontal(d.velocity);
            if (lengthSquared(along) < 1.F)
                along = {d.slot % 2 ? 1.F : -1.F, 0, 0};
            d.velocity = normalized(along) * length(d.velocity);
            next = d.position + d.velocity * stepSeconds;
        }
        next.y = std::clamp(next.y, std::min(minHeight, ceiling), ceiling);
        const auto obstacle = physics.sweep_sphere(d.position, next, d.radius());
        if (!arena_->inside(next, 4.F) || obstacle) {
            if (d.hornet()) {
                auto normal = obstacle ? obstacle->normal
                                       : normalized(horizontal(air_patrol_point(next) - next));
                auto along = d.velocity - normal * dot(d.velocity, normal);
                if (lengthSquared(along) < 1.F)
                    along = std::abs(normal.y) > .9F ? Vec3{1, 0, 0} : cross(normal, Vec3{0, 1, 0});
                const auto speed = dom ? air_rules::patrolSpeed : hornetPatrol;
                d.velocity = normalized(normalized(along) + normal * .55F) * speed;
                d.steering = d.velocity;
            } else {
                d.velocity = -d.velocity * .45F;
                d.steering = normalized(d.home - d.position) * locustSpeed;
            }
            continue;
        }
        d.update_bank(previous, 1);
        d.position = next;
        entities_.setPosition(d.id, d.position);
    }
}
