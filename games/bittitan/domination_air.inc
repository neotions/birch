Vec3 Game::air_center(int index) const {
    return assault_ ? assault_->goal(assault_->stage + index) : match_.flag_pos(index);
}

int Game::air_objective(const Drone &d) const {
    if (!assault_)
        return d.objective;
    if (!assault_->paired())
        return 0;
    if (assault_->lower || assault_->upper)
        return assault_->lower ? 1 : 0;
    return d.flight() % 2;
}

// Air control belongs to the flag. Drone slots and seats survive a respawn,
// so qualification must also match the lifetime of the aircraft.
void Game::count_air() {
    using Rules = DominationMatch;
    std::array<int, Rules::flagCount> lead{};
    const int zones = assault_ ? (assault_->paired() ? 2 : 1) : Rules::flagCount;
    std::array<Vec3, Rules::flagCount> centers{};
    for (int k = 0; k < zones; ++k)
        centers[k] = air_center(k);
    const auto count = [&](int slot, birch::EntityHandle life, Vec3 pos, int team, int weight) {
        auto &a = airPresence_[slot];
        if (a.life != life || !weight)
            a = {};
        if (!weight)
            return;
        // Clip each Voronoi cell to the local air column. Measure from the
        // volume centroid so overlapping decks separate vertically as well.
        int nearest = -1;
        float best = std::numeric_limits<float>::max();
        for (int k = 0; k < zones; ++k) {
            if (assault_ && !assault_->active(assault_->stage + k))
                continue;
            auto delta = pos - centers[k];
            const bool held = a.flag == k && a.ticks == air_rules::qualifyTicks;
            const float radius = held ? air_rules::exit : air_rules::control;
            if (delta.y < air_rules::low || delta.y > air_rules::high ||
                lengthSquared(horizontal(delta)) > radius * radius)
                continue;
            delta.y -= (air_rules::low + air_rules::high) * .5F;
            const float dist = lengthSquared(delta);
            if (dist < best || (dist == best && k == a.flag)) {
                best = dist;
                nearest = k;
            }
        }
        if (nearest < 0) {
            a = {};
            return;
        }
        a = {nearest, a.flag == nearest ? std::min(air_rules::qualifyTicks, a.ticks + 1) : 1, life};
        if (a.ticks == air_rules::qualifyTicks)
            lead[nearest] += team ? -weight : weight;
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
        if (d.hornet())
            count(Rules::seats + d.slot, d.id, d.position, d.team, d.health > 0 ? 1 : 0);
    for (int k = 0; k < Rules::flagCount; ++k)
        match_.flags[k].airLead = lead[k] > 0 ? 0 : lead[k] < 0 ? 1 : -1;
}

namespace {
// Four low patrols cover B, C, D and home. Two high flights guard the flanks,
// leaving two reserves to answer separate calls for help.
int patrol_flag(const Drone &d) {
    constexpr int routes[]{1, 2, 3, 0, 1, 3, 2, 0};
    static_assert(std::size(routes) == Drone::flightsPerSide);
    const int route = routes[d.flight()];
    return route ? route : d.team * 4;
}
} // namespace

Vec3 Game::launch_pad(const Drone &d, int attempt) const {
    if (assault_) {
        // Three low flights span the valley. The escort starts high behind them.
        const auto front = assault_->goal(assault_->stage);
        const float side = d.team ? 1.F : -1.F;
        const float wing = d.wing();
        const float rank = d.flight() >= 4 ? 142.F : 48.F;
        const float z = front.z + side * (rank + 22.F * wing);
        const float lane = (d.flight() % 4 + .5F) / 3.F;
        const float x = std::lerp(-85.F, Arena::assault_east(z), lane) + 28.F * wing;
        const float height = (d.flight() >= 4 ? 182.F : 95.F) + 13.F * wing;
        return {x, assault::surface(x, z) + height, z};
    }
    const int goal = patrol_flag(d);
    const auto origin = match_.flag_pos(goal);
    const float side = d.team ? 1.F : -1.F;
    const float wing = d.wing();
    const bool high = d.flight() >= 4;
    const float lane = ((match_.elapsed / 480 + attempt + int(high)) % 2 ? 1.F : -1.F);
    return origin + Vec3{side * (78.F + 16.F * std::abs(wing)),
                         (high ? 148.F : 93.F) + wing * 12.F + float(attempt) * 6.F,
                         lane * (48.F + 31.F * wing)};
}

void Game::end_pass(Drone &d) {
    d.diving = false;
    d.egressUntil = tick_ + 120;
    d.steering = normalized(d.escape - d.position) * air_rules::patrolSpeed;
}

void Game::steer_fighter(Drone &d) {
    using air_rules::combatSpeed;
    using air_rules::detection;
    using air_rules::engagement;
    using air_rules::groundPass;
    using air_rules::patrolSpeed;
    using air_rules::pursuitSpeed;
    const auto &physics = arena_->physics();
    const int flightId = d.flight();
    const float wing = d.wing();
    if (d.objective < 0)
        d.objective = patrol_flag(d);
    const auto &carrier = transports_[2 * d.team + 1];
    const bool escort = flightId == 5 && carrier.active();
    const auto center = escort ? carrier.position : fighter_center(d);
    const bool high = flightId >= 4;
    // A moving formation reference survives a lost leader. Alternate V, echelon and
    // trail by flight, with high cover sweeping opposite to the low patrols.
    const float turn = high != bool(d.team) ? -1.F : 1.F;
    const int period = escort ? 600 : high ? 1200 : 900;
    const float angle =
        float(match_.elapsed % period) * (2.F * std::numbers::pi_v<float> / period) * turn +
        flightId * .97F + d.team * 2.7F;
    const Vec3 radial{std::cos(angle), 0, std::sin(angle)};
    const Vec3 tangent = Vec3{-radial.z, 0, radial.x} * turn;
    const float radius = (escort ? 45.F : high ? 94.F : 70.F) + 9.F * std::sin(angle * 2.F);
    const float altitude = (escort ? 28.F
                            : high ? 185.F
                                   : 104.F) +
                           (flightId % 4 - 1.5F) * 21.F + wing * 10.F +
                           12.F * std::sin(angle + flightId);
    const float lateral = flightId % 3 == 2 ? 0.F : 32.F * wing;
    const float trailing = flightId % 3 == 0 ? 26.F * std::abs(wing) : 38.F * wing;
    const auto station =
        raised(center, altitude) + radial * (radius + lateral) - tangent * trailing;
    // Look through the moving slot, never command a stop on reaching it.
    Vec3 goal = station + tangent * 24.F;
    const float lag = std::clamp((length(station - d.position) - 20.F) / 52.F, 0.F, 1.F);
    float speed = std::lerp(patrolSpeed, combatSpeed, lag);

    // Break off a long pursuit or a chase away from the assigned region. A
    // carrier changing course or a moving front can also recall an entire flight.
    const float leash = escort ? 160.F : high ? 205.F : 172.F;
    const bool far = lengthSquared(horizontal(d.position - center)) > leash * leash;
    const auto regroup = [&] {
        d.interceptTarget = {};
        d.regroupUntil = tick_ + 3 * 60;
    };
    if (d.interceptTarget.generation && (far || tick_ - d.interceptStart >= 10 * 60))
        regroup();

    birch::EntityHandle enemyLife{};
    float bestScore = std::numeric_limits<float>::max();
    Vec3 target{}, velocity{};
    std::array<birch::EntityHandle, Drone::hornets> assigned{};
    auto last = assigned.begin();
    for (const auto &other : drones_)
        if (other.team == d.team && other.health > 0 && other.slot != d.slot && other.hornet() &&
            other.interceptTarget.generation)
            *last++ = other.interceptTarget;
    const auto consider = [&](birch::EntityHandle life, Vec3 at, Vec3 v, bool dart) {
        const auto delta = at - d.position;
        const float distance2 = lengthSquared(delta);
        if (distance2 > detection * detection)
            return;
        // Share visible targets between flights. Retain a valid lock through
        // crossings and prefer enemies approaching our patrol or carrier.
        const bool held = life == d.interceptTarget;
        const int attackers = int(std::count(assigned.begin(), last, life));
        if (attackers >= (dart ? 3 : 1))
            return;
        const float score = std::sqrt(distance2) * (held ? .55F : 1.F) + 55.F * attackers +
                            .3F * length(horizontal(at + v - center)) - (dart ? 35.F : 0.F);
        if (score >= bestScore || physics.raycast(d.position, delta))
            return;
        bestScore = score;
        enemyLife = life;
        target = at;
        velocity = v;
    };
    if (!far && tick_ >= d.regroupUntil) {
        for (const auto &foe : drones_)
            if (foe.team != d.team && !foe.locust() && foe.health > 0)
                consider(foe.id, foe.position, foe.velocity, false);
        for (const auto &[id, member] : squad_) {
            const auto &p = member.player;
            if (p.chassis == Chassis::aircraft && !d.friendly(int(id)) && !p.flight.grounded &&
                !p.cloakTicks && p.armor > 0)
                consider(member.entity, p.flight.position, p.flight.velocity, true);
        }
    }
    constexpr float pulseSpeed = 118.F;
    const auto pulse = [&](Vec3 aim, float power) {
        const auto port = d.position + normalized(aim - d.position) * 1.8F;
        if (physics.raycast(d.position, port - d.position))
            return;
        const auto bolt = entities_.spawn({port});
        const int life = d.diving ? 90 : 1 + int(engagement * 60.F / pulseSpeed);
        projectiles_.push_back({bolt, ProjectileKind::pulse, port,
                                normalized(aim - port) * pulseSpeed, d.team ? ember : ice, power,
                                0.F, .38F, life, d.id});
        projectiles_.back().droneTeam = d.team;
    };
    const bool threat = enemyLife.generation != 0;
    if (threat) {
        if (!d.interceptTarget.generation)
            d.interceptStart = tick_;
        d.interceptTarget = enemyLife;
        d.lastAirFight = tick_;
        if (d.diving)
            end_pass(d);
        const auto delta = target - d.position;
        const float distance = length(delta);
        // Solve |delta + v*t| = pulseSpeed*t. A target outrunning the pulse
        // still warrants pursuit, but firing out of reach wastes the salvo.
        const float a = pulseSpeed * pulseSpeed - lengthSquared(velocity);
        const float b = dot(delta, velocity);
        const float discriminant = b * b + a * distance * distance;
        const float closing = discriminant > 0 ? std::sqrt(discriminant) - b : 0.F;
        const float lead = closing > .001F ? distance * distance / closing : 10.F;
        if (!d.attackTicks && distance <= engagement && lead * pulseSpeed <= engagement) {
            const auto aim = target + velocity * lead;
            if (lengthSquared(d.velocity) < 1.F ||
                dot(normalized(d.velocity), normalized(aim - d.position)) > .5F) {
                pulse(aim, 28.F);
                d.attackTicks = 64 + d.slot % 3 * 6;
            }
        }
        // Aim at the intercept, but fly a passing lane beside it. Stay
        // near the assigned sector instead of chasing through another flight.
        const auto axis = normalized(horizontal(delta));
        const auto pass = Vec3{-axis.z, 0, axis.x} * (d.slot % 2 ? 60.F : -60.F);
        const auto intercept = target + velocity * std::min(lead, 1.2F) + pass;
        goal = lerp(intercept, goal, .35F);
        goal.y = std::lerp(intercept.y, station.y, .58F);
        speed = distance > engagement ? pursuitSpeed : combatSpeed;
        if (distance < 35.F) {
            // Carry momentum through the merge, splitting left and right
            // before rejoining the moving formation.
            const auto heading = lengthSquared(horizontal(d.velocity)) > 1.F
                                     ? normalized(horizontal(d.velocity))
                                     : tangent;
            d.escape = d.position + heading * 72.F +
                       Vec3{-heading.z, .5F, heading.x} * (d.slot % 2 ? 48.F : -48.F);
            d.egressUntil = tick_ + 60;
            regroup();
        }
    } else if (d.interceptTarget.generation) {
        regroup();
    }
    const int objective = air_objective(d);
    const auto front = air_center(objective);
    auto &flag = match_.flags[objective];
    if (!escort && !threat && !d.diving && tick_ >= d.regroupUntil && flag.airLead == d.team &&
        tick_ >= flag.nextPass && tick_ >= d.egressUntil && tick_ - d.lastAirFight >= 60 &&
        lengthSquared(horizontal(d.position - front)) <= air_rules::control * air_rules::control) {
        float best = 150.F * 150.F;
        for (const auto &[id, member] : squad_) {
            const auto &p = member.player;
            if (p.armor <= 0 || p.cloakTicks || p.critical || d.friendly(int(id)) ||
                is_aircraft(p.chassis) || DominationMatch::parked(int(id)) ||
                lengthSquared(horizontal(p.feet - front)) > groundPass * groundPass)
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
        if (escort || it == squad_.end() || it->second.entity != d.diveTarget ||
            flag.airLead != d.team)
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
                    pulse(mark + p.velocity * (length(mark - d.position) / pulseSpeed), 18.F);
                    if (++d.shots == 3)
                        end_pass(d);
                }
            }
        }
    }
    if (tick_ < d.egressUntil) {
        goal = d.escape;
        speed = combatSpeed;
    }
    if (!d.diving)
        goal = air_patrol_point(goal);
    Vec3 desired = goal - d.position;
    if (lengthSquared(desired) < 1.F)
        desired = tangent;
    d.steering = normalized(desired) * speed;
    for (const auto &other : drones_) {
        if (other.slot == d.slot || other.health <= 0)
            continue;
        const auto away = d.position - other.position;
        if (lengthSquared(away) > 96.F * 96.F)
            continue;
        const auto relative = d.velocity - other.velocity;
        const float closest =
            std::clamp(-dot(away, relative) / std::max(1.F, lengthSquared(relative)), 0.F, .65F);
        const auto offset = away + relative * closest;
        const bool wingman = other.team == d.team && other.hornet() && other.flight() == flightId;
        const float spacing = !other.hornet() || d.diving ? 14.F : wingman ? 34.F : 52.F;
        if (lengthSquared(offset) < spacing * spacing) {
            const auto avoidance = lengthSquared(offset) < 1.F ? away : offset;
            d.steering += normalized(avoidance) * (spacing - length(offset)) * 2.F;
        }
    }
    d.steering = normalized(lengthSquared(d.steering) > 1.F ? d.steering : tangent) * speed;
}
