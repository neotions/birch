// Included in game.cpp alongside the other fixed-step game systems.
const Weapon &gunship_gun(int slot) {
    static const std::array<Weapon, 3> guns{{
        frame(Chassis::goliath).weapons[0],
        {"Hammer", hammer, ember, 20, 65.F, 4.5F, WeaponId::hammer},
        {"Colossus", colossus, gold, Player::colossusCycle, 360.F, 14.F, WeaponId::colossus},
    }};
    return guns.at(slot);
}

namespace {
constexpr int rattlerSignature = 6;
constexpr float hammerSpeed = 270.F, cannonStep = 8.F;
constexpr float downtownTurn = flight::goliath.throttle * stepSeconds / flight::orbitRadius;

// Both teams use the round clock so even a late deployment faces its opponent.
float downtown_heading(int actor, int elapsed) {
    const float angle = flight::wrap(float(elapsed) * downtownTurn);
    return DominationMatch::team(actor) ? flight::wrap(angle + 2 * flight::halfPi) : angle;
}

Vec3 downtown_position(float heading, Vec3 center) {
    return {center.x - flight::orbitRadius * std::cos(heading), flight::gunshipEntry,
            center.z - flight::orbitRadius * std::sin(heading)};
}

// Lead the sight only. Rounds still fly straight and must hit the moving hull.
Vec3 downtown_intercept(const Player &target, Vec3 origin, int gun) {
    if (target.critical)
        return target.flight.position;
    const float distance = length(target.flight.position - origin);
    const float ticks = gun == 0 ? std::max(0.F, distance - Tracer::instantRange) /
                                       Tracer::speed_for(rattlerSignature)
                        : gun == 1 ? distance / (hammerSpeed * stepSeconds)
                                   : distance / cannonStep;
    return downtown_position(target.flight.heading + ticks * downtownTurn, target.orbitCenter);
}
} // namespace

void Game::update_systems(const Input &input) {
    auto &p = player_;

    if (p.warningTicks && !--p.warningTicks)
        p.warning = 0;
    if (p.chassis != Chassis::goliath)
        return;

    if (input.nightVision)
        p.nightVision = !p.nightVision;
    if (p.hammerReload && !--p.hammerReload)
        p.hammerAmmo = 12;
    p.hammerDelay = decay(p.hammerDelay);
    p.colossusCooldown = decay(p.colossusCooldown);
    if (p.selected == 0 && input.fire && p.cooldown[0] <= 6)
        p.spin = std::min(12, p.spin + 1);
    else {
        p.spin = 0;
        p.heat = std::max(0, p.heat - 2);
    }
    if (p.orbit && p.jamUntil <= tick_)
        gunship_camera(input);
    else
        p.targetCount = p.tracking = 0;
}

// The camera may remember three visible entities. Revalidate each lifetime and
// occlusion from the moving side mount before passing a point to the camera.
void Game::gunship_camera(const Input &input) {
    auto &p = player_;
    const auto origin = flight::side_mount(p);
    const auto forward = look(p.yaw, p.pitch);
    const float range = p.selected == 2 ? flight::colossusOrbitRange : 510.F;
    const auto visible = [&](Vec3 point) {
        const auto delta = point - origin;
        const float pitch = std::atan2(delta.y, std::hypot(delta.x, delta.z));
        return pitch >= flight::orbitPitchMin && pitch <= flight::orbitPitchMax &&
               lengthSquared(delta) < range * range && !arena_->physics().raycast(origin, delta);
    };
    if (input.track && p.tracking) {
        p.tracking = p.targetCount = 0;
        return;
    }
    const bool acquire = input.track || (input.cycleTarget && !p.targetCount);
    if (acquire) {
        p.targetCount = 0;
        p.tracking = 0;
    }
    std::array<float, 3> scores{};
    const auto consider = [&](birch::EntityHandle id, Vec3 point) {
        if (!acquire)
            return;
        const float score = dot(normalized(point - origin), forward);
        if (score < .955F || score <= scores.back() || !visible(point))
            return;
        int i = std::min(2, p.targetCount);
        while (i && score > scores[i - 1]) {
            scores[i] = scores[i - 1];
            p.tracked[i] = p.tracked[i - 1];
            --i;
        }
        scores[i] = score;
        p.tracked[i] = id;
        p.targetCount = std::min(3, p.targetCount + 1);
    };
    if (acquire) {
        for (auto &[actor, slot] : squad_) {
            const auto &other = slot.player;
            if (!p.friendly(other) && other.armor > 0 && other.chassis != Chassis::pilot &&
                !other.cloakTicks)
                consider(slot.entity, raised(other.feet, frame(other.chassis).height * .5F));
        }
        for (const auto &d : defenders_)
            if (d.unit != Unit::rifleman && d.health > 0)
                consider(d.id, center(d));
        for (const auto &d : drones_)
            if (!d.locust() && d.health > 0 && !d.friendly(p.actor))
                consider(d.id, d.position);
        for (const auto &t : transports_)
            if (t.active() && t.team != DominationMatch::team(p.actor))
                consider(t.id, t.position);
        if (p.targetCount)
            p.tracking = 2;
        else if (input.track) {
            if (auto result = arena_->physics().raycast(origin, forward * range)) {
                p.lockPoint = result->position;
                p.tracking = 1;
            }
        }
    } else if (input.cycleTarget && p.targetCount) {
        std::rotate(p.tracked.begin(), p.tracked.begin() + 1, p.tracked.begin() + p.targetCount);
        p.tracking = 2;
    }
    if (p.tracking == 1) {
        if (!visible(p.lockPoint - normalized(p.lockPoint - origin) * .15F))
            p.tracking = 0;
        return;
    }
    const Player *trackedShip = nullptr;
    const auto find = [&](birch::EntityHandle id) -> std::optional<Vec3> {
        for (const auto &[actor, slot] : squad_)
            if (slot.entity == id && slot.player.armor > 0 && !slot.player.cloakTicks) {
                if (domination() && id == p.tracked.front() && slot.player.orbit)
                    trackedShip = &slot.player;
                return raised(slot.player.feet, frame(slot.player.chassis).height * .5F);
            }
        for (const auto &d : defenders_)
            if (d.id == id && d.health > 0)
                return center(d);
        for (const auto &t : transports_)
            if (t.active() && t.id == id)
                return t.position;
        for (const auto &d : drones_)
            if (d.id == id && d.health > 0)
                return d.position;
        return {};
    };
    int kept = 0;
    for (int i = 0; i < p.targetCount; ++i) {
        auto point = find(p.tracked[i]);
        if (!point || !visible(*point)) {
            if (i == 0)
                p.tracking = 0;
            continue;
        }
        p.tracked[kept] = p.tracked[i];
        p.targets[kept++] = *point;
    }
    p.targetCount = kept;
    if (p.tracking == 2)
        p.lockPoint =
            trackedShip ? downtown_intercept(*trackedShip, origin, p.selected) : p.targets.front();
}

void Game::use_gunship(unsigned slot) {
    auto &p = player_;
    if (slot) {
        if (slot == 1)
            p.selected = (p.selected + 1) % 3;
        else if (slot == 2 && p.jamUntil <= tick_ && !p.thermalTicks && !p.thermalCooldown)
            p.thermalTicks = 10 * 60;
        else if (slot == 3 && !p.cooldown[3]) {
            p.shieldTicks = 180;
            p.cooldown[3] = frame(p.chassis).weapons[3].cooldownTicks;
        } else
            return;
        sounds_.ability = true;
        return;
    }
    const auto &gun = gunship_gun(p.selected);
    if (gun.kind == rattler) {
        if (p.cooldown[0] || p.spin < 12)
            return;
        // Alternate two and three ticks between shots. Only the rotary gun
        // uses this cooldown, so changing guns during overheat is legal.
        p.cooldown[0] = (p.heat % 12 == 4 || p.heat % 12 == 9) ? 3 : 2;
        p.heat = std::min(240, p.heat + p.cooldown[0]);
        if (p.heat == 240)
            p.cooldown[0] = 120;
    } else if (gun.kind == hammer) {
        if (p.hammerReload || p.hammerDelay)
            return;
        p.hammerDelay = gun.cooldownTicks;
        if (!--p.hammerAmmo)
            p.hammerReload = 120;
    } else {
        if (p.colossusCooldown)
            return;
        p.colossusCooldown = gun.cooldownTicks;
    }
    sounds_.primary = true;
    p.muzzleFlash = gun.kind == rattler ? 2 : 6;
    const auto view = camera();
    const auto start = muzzle();
    const auto axis =
        p.orbit ? normalized(view.target - view.eye) : birch::flight_frame(p.flight).forward;
    if (gun.kind == rattler) {
        constexpr float rattlerRange = 700.F;
        tracers_.emplace_back(start, start + axis * rattlerRange, gun.color, rattlerSignature,
                              .12F, 7.F);
        auto &round = tracers_.back();
        round.payload = gun;
        round.source = pilot_;
        round.drag = round.drop = 0.F;
        round.life = round.flight_ticks(rattlerRange);
        round.lead = true;
        return;
    }
    // Keep the same travel speed and allow for the longer, oblique orbit view.
    const bool big = gun.kind == colossus;
    const float cannonRange = p.orbit ? flight::colossusOrbitRange : 504.F;
    const auto id = entities_.spawn({start});
    projectiles_.push_back({id,
                            big ? ProjectileKind::heavyRound : ProjectileKind::rocket,
                            start,
                            axis * (big ? cannonStep / stepSeconds : hammerSpeed),
                            gun.color,
                            gun.damage,
                            gun.radius,
                            big ? 1.45F : .56F,
                            big ? static_cast<int>(cannonRange / cannonStep) : 112,
                            pilot_,
                            {},
                            gun.kind,
                            gun.id});
}

void Game::update_locks(const Input &input) {
    auto &p = player_;
    const bool dart = p.chassis == Chassis::aircraft;
    const bool sparrow = p.chassis == Chassis::pilot && p.selected == 6;
    const bool eligible = dart || p.chassis == Chassis::lynx || p.chassis == Chassis::viper || sparrow;
    const auto clear = [&] {
        p.lockTicks = p.lockGrace = 0;
        p.lockTarget = {};
    };
    if (p.jamUntil > tick_ || !eligible || !input.focus || p.freeLook || p.equipTicks || p.reloadTicks) {
        clear();
        return;
    }
    const auto view = camera();
    const auto axis =
        dart ? birch::flight_frame(p.flight).forward : normalized(view.target - view.eye);
    const auto origin = dart ? p.flight.position : view.eye;
    birch::EntityHandle candidate;
    Vec3 point{};
    float best = .978F;
    const auto consider = [&](birch::EntityHandle id, Vec3 pos, float maxRange) {
        if (p.chassis == Chassis::viper)
            maxRange = ViperKit::range;
        // Hold the current selection through crossings. No silent transfer
        // of progress to an adjacent actor, or to a recycled entity ID.
        if (p.lockTarget.generation && p.lockTarget != id)
            return;
        const auto delta = pos - origin;
        const float score = dot(axis, normalized(delta));
        if (score > best && lengthSquared(delta) < maxRange * maxRange &&
            !arena_->physics().raycast(origin, delta)) {
            candidate = id;
            point = pos;
            best = score;
        }
    };
    for (auto &[actor, slot] : squad_) {
        const auto &other = slot.player;
        if (!p.friendly(other) && other.armor > 0 && is_aircraft(other.chassis) &&
            !other.flareTicks && !other.cloakTicks && !other.flight.grounded)
            consider(slot.entity, other.flight.position,
                     sparrow && other.chassis == Chassis::goliath ? 720.F : 465.F);
    }
    for (const auto &d : drones_)
        if (!d.locust() && d.health > 0 && !d.friendly(p.actor))
            consider(d.id, d.position, 465.F);
    for (const auto &t : transports_)
        if (t.active() && t.team != DominationMatch::team(p.actor))
            consider(t.id,t.position,sparrow?720.F:465.F);
    if (!candidate.generation) {
        const bool hidden = std::ranges::any_of(squad_, [&](const auto &entry) {
            return entry.second.entity == p.lockTarget && entry.second.player.cloakTicks;
        });
        if (p.lockGrace && !hidden) {
            --p.lockGrace;
            p.lockTicks = std::min(p.lockTicks, Player::lockTime - 1);
        } else
            clear();
        return;
    }
    p.lockPoint = point;
    p.lockTarget = candidate;
    p.lockGrace = 9;
    p.lockTicks = std::min(p.lockTicks + 1, Player::lockTime);
    for (auto &[actor, slot] : squad_)
        if (slot.entity == candidate && slot.player.warning < 2) {
            slot.player.warning = 1;
            slot.player.warningTicks = 6;
            slot.player.warningPoint = p.feet;
        }
}

void Game::guide(Projectile &shot) {
    // A single arcade pass. A missed shot coasts and cannot select another actor.
    Player *other = nullptr;
    std::optional<Vec3> destination;
    for (auto &[actor, slot] : squad_)
        if (slot.entity == shot.target && slot.player.armor > 0 && !slot.player.flareTicks) {
            destination = slot.player.flight.position;
            other = &slot.player;
        }
    for (const auto &d : drones_)
        if (d.id == shot.target && d.health > 0)
            destination = d.position;
    for(const auto &t:transports_)
        if(t.active() && t.id==shot.target) destination=t.position;
    if (!destination || dot(*destination - shot.position, shot.velocity) < 0.F) {
        shot.target = {};
        return;
    }
    if (other) {
        other->warning = 2;
        other->warningTicks = 5;
        other->warningPoint = shot.position;
    }
    const auto direction = normalized(*destination - shot.position);
    shot.velocity =
        normalized(lerp(normalized(shot.velocity), direction, .15F)) * length(shot.velocity);
}
