// Included by game.cpp. Charge, cooldowns and enhancements belong to this
// deployment even when the controlling pilot leaves the vehicle.
namespace {
std::int64_t orion_rate(const Player &p) {
    return 115 + 5LL * p.orionKills;
}
void spin_minigun(Player &p, const Input &in) {
    // The owner's rotary spin counter is already replicated in the instrument snapshot.
    p.spin = in.focus || in.fire ? std::min(p.spin + 1, AresKit::spoolTicks) : decay(p.spin);
}
} // namespace
int Player::magazine() const {
    if (chassis == Chassis::pilot)
        return infantry_gun().magazine;
    const auto base = frame(chassis).magazine;
    if (!escalated)
        return base;
    return int(std::min<std::int64_t>(INT_MAX, (base * orion_rate(*this) + 50) / 100));
}
int Player::primary_cycle() const {
    if (coreTicks && (chassis == Chassis::light || chassis == Chassis::ares))
        return 1;
    return escalated ? int((599 + orion_rate(*this)) / orion_rate(*this))
                     : frame(chassis).weapons[0].cooldownTicks;
}

void Game::settle_disable(const Player &victim, bool occupied) {
    if (!victim.disabledBy.generation)
        return;
    for (auto &[id, slot] : squad_)
        if (slot.entity == victim.disabledBy) {
            if (team_match()) {
                grant_points(int(id), victim.actor, 10, victim.disablingWeapon, victim.chassis);
                if (occupied)
                    grant_points(int(id), victim.actor, 5, victim.disablingWeapon);
            }
            exchange(slot);
            if (!team_match())
                award(occupied ? 15 : 10, AwardSource::titan);
            credit_titan(Player::killCharge + (occupied ? Player::pilotCharge : 0), victim.disablingWeapon);
            exchange(slot);
            return;
        }
}

void Game::credit_titan(int charge, WeaponId weapon) {
    // Delayed strikes and disables can settle long after Core activation.
    if (weapon == WeaponId::tacticalNuke || weapon == WeaponId::mortar ||
        weapon == WeaponId::skyfall || weapon == WeaponId::laserCore)
        return;
    auto &p = player_;
    if (firing_range() || p.critical || p.armor <= 0 || frame(p.chassis).coreName.empty() ||
        (team_match() && p.actor > DominationMatch::seats && !p.dome))
        return;
    if (p.escalated) {
        if (charge >= Player::killCharge && p.orionKills < INT_MAX)
            ++p.orionKills;
    } else
        p.coreCharge = std::min(Player::coreCapacity, p.coreCharge + charge);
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
    if (p.chassis == Chassis::ion) {
        if (p.ion.vortex)
            p.ion.energy = std::max(0, p.ion.energy - IonKit::vortexDrain);
        else if (!p.ion_core_active())
            p.ion.energy = std::min(IonKit::maxEnergy, p.ion.energy + 1);
    }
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
    if (!open_airspace())
        return {-22.9F, 22.9F, -30.5F, 27.9F};
    if (assault_)
        return {-85.F, 425.F, -1255.F, 1005.F};
    if (arena_->breakers())
        return {-breakers::halfWidth, breakers::halfWidth, -breakers::halfLength, breakers::halfLength};
    if (arena_->olympus())
        return {-30.F, 240.F, -212.F, 440.F};
    if (arena_->fissure())
        return {-fissure::groundHalfX, fissure::groundHalfX, fissure::groundMinZ,
                fissure::groundMaxZ};
    if (arena_->heavenfall())
        return {-orbital::halfLength, orbital::halfLength, -orbital::halfWidth, orbital::halfWidth};
    const float edge = arena_->eden()       ? eden::groundLimit
                       : arena_->downtown() ? Arena::downtownExtent
                       : firing_range()     ? Arena::rangeExtent
                                            : Arena::extent;
    return {-edge, edge, -edge, edge};
}
std::optional<Vec3> Game::strike_site(float x,float z,const Player* caller) const {
    const auto [left, right, nearZ, farZ] = strike_bounds();
    if (!std::isfinite(x) || !std::isfinite(z) || x < left || x > right || z < nearZ || z > farZ)
        return {};
    const auto &source = caller ? *caller : player_;
    if (arena_->eden() && source.chassis == Chassis::heavy && eden::garden(source.feet) &&
        eden::radial({x, 0, z}) < 1.F)
        return Vec3{x, .08F, z};
    if ((assault_ || arena_->breakers()) && !arena_->inside({x, 0, z}, 0))
        return {};
    const float sky = arena_->olympus() || assault_ ? 1350.F : 550.F;
    const auto hit = arena_->physics().raycast({x, sky, z}, {0, -sky - 50.F, 0});
    if (!hit || hit->normal.y < .5F || (arena_->fissure() && hit->position.y < 2.5F))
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
        case Chassis::viper:
            if (p.jamUntil > tick_ || p.coreTicks)
                return;
            launch_skyfall();
            break;
        case Chassis::ares:
            p.coreTicks = AresKit::coreDuration;
            p.reloadTicks = 0;
            p.cooldown[0] = 0;
            break;
        case Chassis::ion:
            if (p.ion.vortex)
                release_vortex();
            p.coreTicks = IonKit::coreTotal;
            p.reloadTicks = 0;
            p.lurch.active = 0;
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
            for (auto &c : convoys_)
                if (c.mule.active() && (!team_match() || DominationMatch::team(p.actor) != c.mule.team) &&
                    lengthSquared(c.mule.position - p.flight.position) <= 200.F * 200.F)
                    c.mule.stall = 300;
            for (auto &t : transports_)
                if (t.active() && lengthSquared(t.position - p.flight.position) <= 200.F * 200.F)
                    hit_transport(t,0,true);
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
            p.spin = 0;
            p.actionLockTick = tick_;
            return;
        }
        spin_minigun(p, in);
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
    if (p.chassis == Chassis::ion) {
        if (p.ion.vortex && p.ion.energy <= 0)
            release_vortex();
        if (in.ability[2] && !p.ion_core_active()) {
            if (p.ion.vortex)
                release_vortex();
            else if (!p.cooldown[3] && p.ion.energy >= IonKit::vortexMinEnergy) {
                p.ion.vortex = true;
                p.ion.vortexCount = 0;
                p.ion.vortexDamage = 0.F;
                sounds_.ability = true;
            }
        }
    }
    // Interception and concealment are active before any actor fires this tick.
    if (in.ability[2] && p.chassis != Chassis::medium && p.chassis != Chassis::ion)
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
        if (p.chassis == Chassis::ares)
            spin_minigun(p, in);
        p.yaw = flight::walker_yaw(p, in.yawDelta);
        p.pitch = flight::ground_pitch(p.pitch, in.pitchDelta);
        if (p.reloadTicks && !--p.reloadTicks)
            p.ammo = magazine();
        if (in.reload && !p.infinite_belt() && !p.ion_core_active())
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
    const bool pilotPulse = weapon.kind == pilotEmp;
    if (pilotPulse)
        burst(point, weapon.color, weapon.radius, Contact::empPulse);
    else {
        burst(point, weapon.color, weapon.radius * .68F);
        sounds_.blast = true;
    }
    const auto inside = [&](birch::EntityHandle id, Vec3 center, float radius) {
        if (id == direct)
            return true;
        const auto delta = center - point;
        if (pilotPulse)
            return lengthSquared(delta) <= weapon.radius * weapon.radius;
        return length(delta) <= weapon.radius + radius && !arena_->physics().raycast(point, delta) &&
               !blocked_by_barrier(point, center, pilot_);
    };
    for (auto &[actor, slot] : squad_) {
        auto &target = slot.player;
        const auto &spec = frame(target.chassis);
        if (slot.entity == pilot_ || target.armor <= 0 || player_.friendly(target) ||
            target.chassis == Chassis::pilot || target.shieldTicks ||
            !inside(slot.entity, raised(target.feet, spec.height * .5F), spec.radius))
            continue;
        if (pilotPulse || !is_aircraft(target.chassis))
            target.empSlow = empDisruptionTicks;
        // No damage passes through to the hull, even when only one shield point remains.
        const float amount = std::min(weapon.damage, target.shields.charge + target.ares.overshield);
        if (amount > 0)
            hit_player(slot, amount, weapon.kind, false, 0, point - target.feet, weapon.id);
    }
    for (auto &unit : defenders_) {
        if (unit.health <= 0 || unit.unit == Unit::rifleman ||
            !inside(unit.id, center(unit), unit.radius))
            continue;
        unit.empSlow = empDisruptionTicks;
        if (unit.shields.charge > 0)
            damage(unit, std::min(weapon.damage, unit.shields.charge), 0, pilotPulse);
    }
    if (!pilotPulse)
        return;
    for (auto &drone : drones_)
        if (drone.health > 0 && inside(drone.id, drone.position, 0.F))
            damage(drone, drone.health);
    for (auto &c : convoys_)
        if (c.mule.active() && (!team_match() || DominationMatch::team(player_.actor) != c.mule.team) &&
            inside(c.mule.id, c.mule.position, 0.F))
            c.mule.stall = 300;
    for (auto &ship : transports_)
        if (ship.active() && player_.actor > 0 && DominationMatch::team(player_.actor) != ship.team &&
            inside(ship.id, ship.position, 0.F)) {
            ship.stall = std::max(ship.stall, empDisruptionTicks);
            hit_transport(ship, std::min(ship.shield, weapon.damage));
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
    if (!tanks().empty())
        damage_tanks(*hit.entity, weapon.damage, hit.point);
    for (auto &[actor, slot] : squad_)
        if (slot.entity == *hit.entity) {
            const auto lost =
                hit_player(slot, weapon.damage, drain, true, hit.region == headRegion ? hit.region : 0,
                           start - hit.point, weapon.id);
            if (slot.player.chassis != Chassis::pilot)
                restore_shield(lost);
            return;
        }
    for (auto &unit : defenders_)
        if (unit.id == *hit.entity) {
            const float previous = unit.health;
            damage(unit, weapon.damage, hit.region == headRegion ? hit.region : 0);
            if (unit.unit != Unit::rifleman)
                restore_shield(previous - unit.health);
            return;
        }
    for (auto &d : drones_)
        if (d.id == *hit.entity)
            damage(d, weapon.damage);
}

Vec3 vortex_normal(const Player &p) {
    return look(p.yaw, p.pitch);
}
Vec3 vortex_center(const Player &p) {
    return raised(p.feet, 4.85F) - screen_right(p.yaw) * .95F + vortex_normal(p) * 3.4F;
}

bool Game::intercept_vortex(Vec3 from, Vec3 to, birch::EntityHandle shooter, float amount,
                            Color tint, Vec3 *contact) {
    Player *bestPlayer = nullptr;
    TickSounds *bestCues = nullptr;
    float bestFraction = 2.F;
    Vec3 bestPoint{};
    const Player *shooterPlayer = nullptr;
    if (team_match() && shooter.generation) {
        for (const auto &[actor, slot] : squad_)
            if (slot.entity == shooter) {
                shooterPlayer = &slot.player;
                break;
            }
    }
    auto check = [&](Player &p, birch::EntityHandle id, TickSounds *cues) {
        if (p.chassis != Chassis::ion || !p.ion.vortex || p.armor <= 0 || id == shooter)
            return;
        if (shooterPlayer && p.friendly(*shooterPlayer))
            return;
        const auto normal = vortex_normal(p);
        const float along = dot(to - from, normal);
        if (along >= -.00001F)
            return;
        const auto center = vortex_center(p);
        const float fraction = dot(center - from, normal) / along;
        if (fraction < 0.F || fraction > 1.F || fraction >= bestFraction)
            return;
        const auto point = from + (to - from) * fraction;
        const auto offset = point - center;
        const auto side = screen_right(p.yaw);
        if (std::abs(dot(offset, side)) > 2.85F ||
            std::abs(dot(offset, cross(side, normal))) > 2.85F)
            return;
        bestFraction = fraction;
        bestPoint = point;
        bestPlayer = &p;
        bestCues = cues;
    };
    check(player_, pilot_, &sounds_);
    for (auto &[actor, slot] : squad_)
        check(slot.player, slot.entity, &slot.cues);
    if (!bestPlayer)
        return false;
    bestPlayer->ion.vortexCount = std::min(IonKit::maxCaught, bestPlayer->ion.vortexCount + 1);
    bestPlayer->ion.vortexDamage =
        std::min(IonKit::maxCaughtDamage, bestPlayer->ion.vortexDamage + std::max(0.F, amount));
    if (bestCues)
        bestCues->ability = true;
    burst(bestPoint, tint, .58F, Contact::sparks);
    if (contact)
        *contact = bestPoint;
    return true;
}

void Game::release_vortex() {
    auto &kit = player_.ion;
    if (!kit.vortex)
        return;
    kit.vortex = false;
    player_.cooldown[3] = frame(Chassis::ion).weapons[3].cooldownTicks;
    if (kit.vortexCount > 0 && kit.vortexDamage > 0.F) {
        const auto view = camera();
        const Vec3 origin = raised(player_.feet, 4.85F);
        const Vec3 start = firing_origin(origin, vortex_center(player_), .2F);
        const Vec3 aim =
            trace(view.eye, view.eye + normalized(view.target - view.eye) * 320.F).point;
        const Vec3 axis = normalized(aim - start);
        const Vec3 side = normalized(cross(axis, {0, 1, 0}));
        const Vec3 up = cross(side, axis);
        const int bolts = std::clamp(kit.vortexCount, 1, 12);
        const float perBolt = kit.vortexDamage * IonKit::vortexReturnScale / float(bolts);
        const Color glow{.26F, .82F, 1.F, 1.F};
        const Weapon payload{"Vortex Shield", vortexReturn, glow, 0, perBolt, 0,
                             WeaponId::vortexShield};
        for (int i = 0; i < bolts; ++i) {
            const float angle = float(i) * 2.39996323F;
            const Vec3 spread =
                i ? (std::cos(angle) * side + std::sin(angle) * up) *
                        (.032F * std::sqrt(float(i) / float(std::max(1, bolts - 1))))
                  : Vec3{};
            const Vec3 dir = normalized(axis + spread);
            tracers_.push_back({start, start + dir * 320.F, glow, 7, .085F, 6.F});
            auto &round = tracers_.back();
            round.source = pilot_;
            round.payload = payload;
            round.trail = Trail::orion;
            round.drag = .012F;
            round.drop = .000012F;
            round.life = round.flight_ticks(320.F);
            round.lead = i == 0;
        }
        burst(start, glow, 1.65F, Contact::sparks);
        sounds_.ability = true;
    }
    kit.vortexCount = 0;
    kit.vortexDamage = 0.F;
}

void Game::fire_laser_shot(const Weapon &weapon) {
    constexpr float range = 300.F;
    const auto view = camera();
    const Vec3 pivot = raised(player_.feet, frame(Chassis::ion).height * .78F);
    const Vec3 desired = pivot + screen_right(player_.yaw) * 1.15F +
                         look(player_.yaw, player_.pitch) * 1.25F;
    const Vec3 start = firing_origin(pivot, desired, .14F);
    const auto aim = trace(view.eye, view.eye + normalized(view.target - view.eye) * range);
    const Vec3 end = start + normalized(aim.point - start) * range;
    const auto hit = trace(start, end, false, 0.F, pilot_);
    Tracer beam(start, hit.point, weapon.color, 0, .22F);
    beam.source = pilot_;
    beam.payload = weapon;
    beam.trail = Trail::beam;
    beam.localLaunch = !basin();
    beam.life = Tracer::beamTicks;
    beam.previous = hit.point;
    beam.tail = start;
    if (hit.status != birch::HitStatus::clear)
        impact(beam, hit);
    tracers_.push_back(beam);
}

void Game::fire_laser_core() {
    constexpr float range = 300.F;
    const auto view = camera();
    const Vec3 pivot = raised(player_.feet, frame(Chassis::ion).height * .66F);
    const Vec3 start = firing_origin(pivot, pivot + look(player_.yaw, player_.pitch) * 1.45F, .18F);
    const auto aim = trace(view.eye, view.eye + normalized(view.target - view.eye) * range);
    const Vec3 end = start + normalized(aim.point - start) * range;
    const Color coreTint{.16F, .60F, 1.F, 1.F};
    const Weapon weapon{"Laser Core", laserCore, coreTint, 0, 20.F, 0, WeaponId::laserCore};
    const bool applyDamage = (player_.coreTicks % 2) == 0;
    Tracer beam(start, end, coreTint, 0, .48F);
    beam.source = pilot_;
    beam.payload = weapon;
    beam.trail = Trail::beam;
    beam.localLaunch = !basin();
    beam.life = 2;
    std::array<birch::EntityHandle, 4> pierced{};
    for (size_t i = 0; i < pierced.size(); ++i) {
        const auto hit = trace(start, end, false, 0.F, pilot_, std::span{pierced}.first(i));
        beam.to = beam.previous = hit.point;
        if (hit.status == birch::HitStatus::clear)
            break;
        if (applyDamage) {
            if (hit.entity) {
                if (!tanks().empty())
                    damage_tanks(*hit.entity, weapon.damage, hit.point);
                for (auto &[actor, slot] : squad_)
                    if (slot.entity == *hit.entity) {
                        hit_player(slot, weapon.damage, laserCore, true,
                                   hit.region == headRegion ? hit.region : 0, start - hit.point, weapon.id);
                        break;
                    }
                for (auto &d : drones_)
                    if (d.id == *hit.entity) {
                        damage(d, weapon.damage);
                        break;
                    }
                for (auto &u : defenders_)
                    if (u.id == *hit.entity) {
                        damage(u, weapon.damage, hit.region == headRegion ? hit.region : 0, false, weapon.id);
                        break;
                    }
            }
            if ((player_.coreTicks % 4) == 0)
                burst(hit.point - normalized(end - start) * .12F, coreTint, 2.2F,
                      hit.entity ? Contact::spall : Contact::fracture);
        }
        if (!hit.entity)
            break;
        pierced[i] = *hit.entity;
        if (!i) {
            tracers_.push_back(beam);
            beam.from = hit.point;
            beam.localLaunch = false;
            beam.source = {};
        }
    }
    tracers_.push_back(beam);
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
    if (arena_->eden()) {
        const float t = eden::curtain(from, to, padding);
        if (t <= 1.F && (!contact || t <= contact->fraction)) {
            blocked = true;
            if (contact)
                *contact = {
                    birch::HitStatus::blocked, t, from + (to - from) * t, {}, fieldContact, {}};
        }
    }
    auto check = [&](const Player &p, birch::EntityHandle id) {
        if (p.dome && p.armor > 0) {
            const auto d = to - from, rel = from - dome_center(p);
            const float r = dome_radius(p) + padding, a = dot(d, d), b = dot(rel, d),
                        c = dot(rel, rel) - r * r;
            const float disc = b * b - a * c;
            if (disc >= 0 && a > .000001F) {
                const float t = (-b + (c < 0 ? 1.F : -1.F) * std::sqrt(disc)) / a;
                if (t >= 0 && t <= 1 && (!contact || t <= contact->fraction)) {
                    blocked = true;
                    if (contact)
                        *contact = {birch::HitStatus::blocked, t, from + d * t, {}, 0, {}};
                }
            }
        }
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
        if (distance >= w.radius || arena_->physics().raycast(point, toward) ||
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
