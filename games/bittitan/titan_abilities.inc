// Included by game.cpp. Charge, cooldowns and enhancements belong to this
// deployment even when the controlling pilot leaves the vehicle.
namespace {
std::int64_t orion_rate(const Player &p) {
    return 115 + 5LL * p.orionKills;
}
} // namespace
int Player::magazine() const {
    if (chassis == Chassis::pilot)
        return pilot_gun(selected).magazine;
    const auto base = frame(chassis).magazine;
    if (!escalated)
        return base;
    return int(std::min<std::int64_t>(INT_MAX, (base * orion_rate(*this) + 50) / 100));
}
int Player::primary_cycle() const {
    if (coreTicks)
        return 1;
    return escalated ? int((599 + orion_rate(*this)) / orion_rate(*this))
                     : frame(chassis).weapons[0].cooldownTicks;
}

void Game::credit_titan() {
    auto &p = player_;
    if (firing_range() || p.critical || p.armor <= 0 || frame(p.chassis).coreName.empty() ||
        (domination() && p.actor > DominationMatch::seats))
        return;
    if (p.escalated) {
        if (p.orionKills < INT_MAX)
            ++p.orionKills;
    } else
        p.coreCharge = std::min(Player::coreCapacity, p.coreCharge + Player::killCharge);
}

void Game::restore_shield(float amount) {
    auto &p = player_;
    const float gain = std::min(frame(p.chassis).shield - p.shields.charge, amount);
    if (p.critical || p.armor <= 0 || gain <= 0)
        return;
    const float hull = p.armor - p.shields.charge;
    entities_.changeHealth(pilot_, gain);
    p.armor = *entities_.attribute(pilot_, birch::Attribute::health);
    p.shields.charge = std::min(frame(p.chassis).shield, p.armor - hull);
}

void Game::tick_abilities(Player &p) {
    for (int &time : p.cooldown)
        time = decay(time);
    p.coreTicks = decay(p.coreTicks);
    if (p.ares.overTicks && !--p.ares.overTicks)
        p.ares.overshield = 0;
    if (p.ares.transition && !--p.ares.transition)
        p.ares.deployed = !p.ares.deployed;
    p.dashBoostTicks = decay(p.dashBoostTicks);
    p.conversionTicks = decay(p.conversionTicks);
    p.barrierTicks = decay(p.barrierTicks);
    p.cloakTicks = decay(p.cloakTicks);
    p.scanTicks = decay(p.scanTicks);
    p.salvoTicks = decay(p.salvoTicks);
    p.shieldTicks = decay(p.shieldTicks);
    if (p.thermalTicks) {
        if (!--p.thermalTicks)
            p.thermalCooldown = 25 * 60;
    } else {
        p.thermalCooldown = decay(p.thermalCooldown);
    }
    p.flareTicks = decay(p.flareTicks);
    p.flareLock = decay(p.flareLock);
    p.flareDebt = decay(p.flareDebt);
    if (p.escalated && p.rateRemainder < 0) {
        // Retain fractional progress; idle time cannot bank additional rounds.
        p.rateRemainder = int(std::min<std::int64_t>(INT_MAX, p.rateRemainder + orion_rate(p)));
        p.cooldown[0] =
            p.rateRemainder < 0 ? int((orion_rate(p) - 1 - p.rateRemainder) / orion_rate(p)) : 0;
    }
}

std::array<float, 4> Game::strike_bounds() const {
    if (!open_airspace()) {
        const float gate = sector_ >= 2 || arena_.gate_height(sector_) >= 10.F
                               ? (sector_ >= 1 ? -137.9F : Arena::checkpoints[1] + .5F)
                               : Arena::checkpoints[sector_] + .5F;
        return {-22.9F, 22.9F, gate, 27.9F};
    }
    const float edge = arena_.downtown() || firing_range() ? Arena::downtownExtent : Arena::extent;
    return {-edge, edge, -edge, edge};
}
std::optional<Vec3> Game::strike_site(float x, float z) const {
    const auto [left, right, nearZ, farZ] = strike_bounds();
    if (!std::isfinite(x) || !std::isfinite(z) || x < left || x > right || z < nearZ || z > farZ)
        return {};
    const auto hit = arena_.physics().raycast({x, 550, z}, {0, -600, 0});
    if (!hit || hit->normal.y < .5F)
        return {};
    return raised(hit->position, .08F);
}
void Game::core_input(const Input &in) {
    auto &p = player_;
    if (!p.core_ready())
        return;
    if (p.targeting) {
        p.actionLockTick = tick_;
        if (in.cancelStrike) {
            p.targeting = false;
            return;
        }
        const auto [minX, maxX, minZ, maxZ] = strike_bounds();
        p.strikePoint.x = std::clamp(p.strikePoint.x - in.yawDelta * (maxX - minX), minX, maxX);
        p.strikePoint.z = std::clamp(p.strikePoint.z - in.pitchDelta * (maxZ - minZ), minZ, maxZ);
        if (!in.confirmStrike || effects_.size() + fieldReservations_ >= FieldEffect::capacity)
            return;
        const auto site = strike_site(in.strikeX, in.strikeZ);
        if (!site)
            return;
        add_field(p.chassis == Chassis::heavy ? FieldKind::fallout : FieldKind::barrage, *site);
        p.targeting = false;
        p.cloakTicks = 0;
    } else if (in.core) {
        switch (p.chassis) {
        case Chassis::ares:
            p.coreTicks = AresKit::coreDuration;
            p.reloadTicks = 0;
            p.cooldown[0] = 0;
            break;
        case Chassis::light:
            p.coreTicks = 900;
            p.cooldown[0] = std::min(p.cooldown[0], 1);
            break;
        case Chassis::medium:
            p.escalated = true;
            p.rateRemainder = -100 * p.cooldown[0];
            break;
        case Chassis::lynx:
        case Chassis::heavy: {
            p.targeting = true;
            p.actionLockTick = tick_;
            const auto [minX, maxX, minZ, maxZ] = strike_bounds();
            const Vec3 ahead = p.feet + look(p.yaw) * 85.F;
            p.strikePoint = {std::clamp(ahead.x, minX, maxX), 0, std::clamp(ahead.z, minZ, maxZ)};
            if (!strike_site(p.strikePoint.x, p.strikePoint.z))
                p.strikePoint = p.feet;
            return;
        }
        case Chassis::goliath:
            if (effects_.size() + fieldReservations_ >= FieldEffect::capacity)
                return;
            add_field(FieldKind::emp, p.flight.position);
            for (auto &d : drones_)
                if (d.health > 0 && lengthSquared(d.position - p.flight.position) <= 200.F * 200.F)
                    damage(d, d.health);
            break;
        default:
            return;
        }
    } else
        return;
    p.coreCharge = 0;
    sounds_.ability = true;
}

void Game::update_kit(const Input &in) {
    auto &p = player_;
    if (!p.escalated && !frame(p.chassis).coreName.empty())
        p.coreCharge = std::min(p.coreCharge + 1, Player::coreCapacity);
    if (p.chassis == Chassis::ares) {
        if (in.ability[1] && !p.ares.transition && (p.ares.deployed || motor_->grounded())) {
            if (!p.ares.deployed)
                p.ares.anchor = p.yaw;
            p.ares.transition = AresKit::transitionDuration;
            p.jumpPrep = p.jetTicks = p.lurch.active = 0;
            motor_->add_impulse(-motor_->velocity());
            sounds_.ability = true;
        }
        if (p.ares.transition) {
            p.actionLockTick = tick_;
            return;
        }
    }
    core_input(in);
    if (p.actionLockTick == tick_)
        return;
    if (in.flare && is_aircraft(p.chassis) && !p.flareLock) {
        const bool ship = p.chassis == Chassis::goliath;
        if (ship ? Player::Flares::spend(p.flareDebt) : !p.flareDebt) {
            if (!ship)
                p.flareDebt = 600;
            p.flareTicks = Player::flareDuration;
            p.flareLock = 60;
            sounds_.ability = true;
        }
    }
    // Interception and concealment are active before any actor fires this tick.
    if (in.ability[2] && p.chassis != Chassis::medium)
        fire(3);
    if (in.ability[1] && p.chassis != Chassis::ares)
        fire(2); // A simultaneous Napalm Bomb still breaks Cloak.
}

void Game::critical_input(SquadMember &slot) {
    exchange(slot);
    auto &p = player_;
    const auto &in = slot.input;
    tick_abilities(p);
    p.muzzleFlash = decay(p.muzzleFlash);
    core_input(in);
    if (p.coreTicks || p.escalated) {
        p.yaw = flight::walker_yaw(p, in.yawDelta);
        p.pitch = flight::ground_pitch(p.pitch, in.pitchDelta);
        if (p.reloadTicks && !--p.reloadTicks)
            p.ammo = magazine();
        if (in.reload && !p.infinite_belt())
            reload();
    }
    exchange(slot);
}

void Game::launch_salvo() {
    const auto &w = frame(Chassis::medium).weapons[1];
    const auto view = camera();
    const auto start = muzzle();
    const auto crosshair =
        trace(view.eye, view.eye + normalized(view.target - view.eye) * 480.F).point;
    const auto axis = normalized(crosshair - start);
    const int life = basin() ? 205 + int(49.F * std::max(0.F, axis.y)) : 80;
    const auto id = entities_.spawn({start});
    projectiles_.push_back({id,
                            ProjectileKind::rocket,
                            start,
                            axis * 123.F,
                            w.color,
                            w.damage,
                            w.radius,
                            .44F,
                            life,
                            pilot_,
                            {},
                            rocket,
                            w.id});
    sounds_.ability = true;
}

void Game::emp_impact(Vec3 point, const Weapon &weapon, birch::EntityHandle direct) {
    burst(point, weapon.color, weapon.radius * .68F);
    sounds_.blast = true;
    const auto inside = [&](birch::EntityHandle id, Vec3 center, float radius) {
        if (id == direct)
            return true;
        const auto delta = center - point;
        return length(delta) <= weapon.radius + radius && !arena_.physics().raycast(point, delta) &&
               !blocked_by_barrier(point, center, pilot_);
    };
    for (auto &[actor, slot] : squad_) {
        auto &target = slot.player;
        const auto &spec = frame(target.chassis);
        if (slot.entity == pilot_ || target.armor <= 0 || player_.friendly(target) ||
            target.chassis == Chassis::pilot || target.shieldTicks ||
            !inside(slot.entity, raised(target.feet, spec.height * .5F), spec.radius))
            continue;
        if (!is_aircraft(target.chassis))
            target.empSlow = 180;
        // No damage passes through to the hull, even when only one shield point remains.
        const float amount = std::min(weapon.damage, target.shields.charge + target.ares.overshield);
        if (amount > 0)
            hit_player(slot, amount, impactEmp, false, 0, point - target.feet, weapon.id);
    }
    for (auto &unit : defenders_) {
        if (unit.health <= 0 || unit.unit == Unit::rifleman ||
            !inside(unit.id, center(unit), unit.radius))
            continue;
        unit.empSlow = 180;
        if (unit.shields.charge > 0)
            damage(unit, std::min(weapon.damage, unit.shields.charge));
    }
}

void Game::shield_lance(const Weapon &weapon) {
    const auto view = camera();
    const auto start = muzzle();
    const auto aim = trace(view.eye, view.eye + normalized(view.target - view.eye) * 200.F);
    const auto hit = trace(start, start + normalized(aim.point - start) * 200.F, false, 0, pilot_);
    Tracer beam(start, hit.point, weapon.color, 0, .2F);
    beam.trail = Trail::beam;
    beam.life = Tracer::beamTicks;
    beam.payload = weapon;
    tracers_.push_back(beam);
    if (!hit.entity)
        return;
    for (auto &[actor, slot] : squad_)
        if (slot.entity == *hit.entity) {
            const auto lost =
                hit_player(slot, weapon.damage, drain, true, 0, start - hit.point, weapon.id);
            if (slot.player.chassis != Chassis::pilot)
                restore_shield(lost);
            return;
        }
    for (auto &unit : defenders_)
        if (unit.id == *hit.entity) {
            const float previous = unit.health;
            damage(unit, weapon.damage);
            if (unit.unit != Unit::rifleman)
                restore_shield(previous - unit.health);
            return;
        }
    for (auto &d : drones_)
        if (d.id == *hit.entity)
            damage(d, weapon.damage);
}

// A single oriented plane acts as the weapon shield for both casts and blast paths.
Vec3 barrier_normal(const Player &p) {
    return look(p.yaw, p.pitch);
}
Vec3 barrier_center(const Player &p) {
    return raised(p.feet, 5.F) + screen_right(p.yaw) * 1.26F + barrier_normal(p) * 4.3F;
}
bool Game::blocked_by_barrier(Vec3 from, Vec3 to, birch::EntityHandle shooter, float padding,
                              birch::PointHit *contact) const {
    bool blocked = false;
    auto check = [&](const Player &p, birch::EntityHandle id) {
        if (!p.barrierTicks || p.armor <= 0 || id == shooter)
            return;
        const auto normal = barrier_normal(p);
        const float along = dot(to - from, normal);
        if (along >= -.00001F)
            return;
        const float fraction = (dot(barrier_center(p) - from, normal) + padding) / along;
        if (fraction < 0 || fraction > 1 || (contact && fraction > contact->fraction))
            return;
        const auto point = from + (to - from) * fraction;
        const auto offset = point - barrier_center(p);
        const auto side = screen_right(p.yaw);
        if (std::abs(dot(offset, side)) > 3.5F + padding ||
            std::abs(dot(offset, cross(side, normal))) > 3.5F + padding)
            return;
        blocked = true;
        if (contact)
            *contact = {birch::HitStatus::blocked, fraction, point, {}, 0, {}};
    };
    check(player_, pilot_);
    for (const auto &[actor, slot] : squad_)
        check(slot.player, slot.entity);
    return blocked;
}

// Short-range fragments fall off from the nearest part of the target, so a
// ground strike at the feet of a tall walker can actually reach it.
void Game::secondary_splash(Vec3 point, const Weapon &w, birch::EntityHandle direct) {
    const auto fragments = [&](Vec3 feet, float radius, float height) {
        const Vec3 low = raised(feet, std::clamp(point.y - feet.y, .35F, height));
        const Vec3 toward = low - point;
        const float distance = std::max(0.F, length(toward) - radius);
        if (distance >= w.radius || arena_.physics().raycast(point, toward) ||
            blocked_by_barrier(point, low, pilot_))
            return 0.F;
        return blast_damage(w) * (1.F - distance / w.radius);
    };
    for (auto &[id, slot] : squad_) {
        const auto &p = slot.player;
        if (slot.entity == direct || p.armor <= 0 || player_.friendly(p))
            continue;
        const auto &spec = frame(p.chassis);
        if (auto n =
                fragments(p.feet, p.chassis == Chassis::pilot ? 0.F : spec.radius, spec.height);
            n > 0)
            hit_player(slot, n, w.kind, false, 0, point - p.feet, w.id);
    }
    for (auto &u : defenders_)
        if (u.id != direct && u.health > 0)
            if (auto n = fragments(u.feet, u.unit == Unit::rifleman ? 0.F : u.radius, u.height);
                n > 0)
                damage(u, n);
    for (auto &d : drones_)
        if (d.id != direct && d.health > 0)
            if (auto n = fragments(raised(d.position, -.35F), d.radius(), .35F); n > 0)
                damage(d, n);
}
