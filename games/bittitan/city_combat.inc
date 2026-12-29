// Shared fixed-step combat for controlled walkers, drops and infantry.
// A free roam player retains their network seat when boarding. Parked vehicles
// use a separate key range and never consume a guest slot.
void Game::retire_roam(std::uint64_t id) {
    auto &slot = squad_.at(id);
    auto &seat = match_.roster[slot.pad + 1];
    seat = {};
    auto it = squad_.find(parkedBase + slot.pad);
    if (it != squad_.end()) {
        if (entities_.alive(it->second.entity))
            entities_.destroy(it->second.entity);
        squad_.erase(it);
    }
}

void Game::roam_control(std::uint64_t id) {
    auto &slot = squad_.at(id);
    auto &p = slot.player;
    auto &in = slot.input;
    const auto pad = slot.pad;
    auto &seat = match_.roster[pad + 1];
    const auto key = parkedBase + pad;
    if (slot.deployment >= 0) {
        auto selected = Chassis(slot.deployment);
        bool call = in.callDrop;
        in = {};
        if (call && (p.chassis != Chassis::pilot || p.armor <= 0 || selected == Chassis::pilot)) {
            slot.deployment = -1;
            return;
        }
        if (call && !is_aircraft(selected)) {
            slot.deployment = -1;
            if (auto at = drop_site(selected, p)) {
                retire_roam(id);
                seat.vehicle = selected;
                seat.landing = *at;
                seat.drop = 150;
            }
        } else {
            retire_roam(id);
            add_member(id);
        }
        return;
    }
    if (seat.drop && --seat.drop == 0) {
        auto &walker = squad_[key];
        exchange(walker);
        reset_player(seat.vehicle, seat.landing);
        player_.parked = true;
        player_.harborOwner = id;
        player_.callsign = p.callsign;
        player_.dome = 600;
        exchange(walker);
        burst(seat.landing, gold, 7, Contact::debris);
        sounds_.blast = true;
    }
    auto it = squad_.find(key);
    if (it != squad_.end()) {
        auto &walker = it->second;
        auto &w = walker.player;
        if (w.armor <= 0) {
            retire_roam(id);
            return;
        }
        if (!in.interact)
            seat.releaseInteract = false;
        tick_abilities(w);
        recharge(walker.entity, w.shields, w.armor, frame(w.chassis).armor, false,
                 frame(w.chassis).shield);
        if (w.reloadTicks && !--w.reloadTicks)
            w.ammo = w.magazine();
        if (p.armor <= 0)
            w.reset_core();
        if (p.armor > 0 && in.interact && !seat.releaseInteract &&
            lengthSquared(w.feet - p.feet) < 36 &&
            !arena_->physics().raycast(raised(p.feet, 1.F), w.feet - p.feet)) {
            if (++seat.board >= 48) {
                entities_.destroy(slot.entity);
                w.points = p.points;
                w.awards = p.awards;
                w.chain = p.chain;
                slot = std::move(walker);
                slot.pad = pad;
                squad_.erase(it);
                p.parked = false;
                p.dome = 0;
                seat.board = 0;
                seat.releaseInteract = true;
            }
        } else
            seat.board = 0;
        return;
    }
    if (p.armor <= 0 || p.chassis == Chassis::pilot)
        return;
    const bool eject = (p.critical || p.lastStand) && in.eject;
    if (p.critical && !eject) {
        if (!--p.critical) {
            settle_disable(p, true);
            exchange(slot);
            entities_.changeHealth(pilot_, -player_.armor);
            resolve_damage(false, true);
            exchange(slot);
        } else
            in = {};
        return;
    }
    if (!in.interact) {
        seat.releaseInteract = false;
        seat.board = 0;
    }
    if (!eject &&
        (is_aircraft(p.chassis) || seat.releaseInteract || !in.interact || ++seat.board < 48))
        return;
    const auto &spec = frame(p.chassis);
    SquadMember pilot;
    bool ready = false;
    for (int k = eject ? 0 : 1; k < 9 && !ready; ++k) {
        Vec3 exit = k ? raised(p.feet, .3F) + look(p.yaw + k * .78539816F) * (spec.radius + 1.65F)
                      : raised(p.feet, spec.height + 1.F);
        if (arena_->eden())
            exit = eden::landing(exit);
        if (!arena_->inside(exit, .5F) ||
            arena_->physics().sweep_sphere(raised(p.feet, 1.F), raised(exit, 1.F), .45F) ||
            arena_->physics().sweep_sphere(exit, raised(exit, 1.5F), .48F))
            continue;
        exchange(pilot);
        try {
            reset_player(Chassis::pilot, exit);
            ready = true;
        } catch (const std::invalid_argument &) {
        }
        exchange(pilot);
    }
    if (!ready) {
        seat.board = 0;
        return;
    }
    pilot.pad = pad;
    pilot.player.harborOwner = id;
    pilot.player.callsign = p.callsign;
    pilot.player.points = p.points;
    pilot.player.awards = p.awards;
    pilot.player.chain = p.chain;
    pilot.player.yaw = p.yaw;
    if (eject) {
        settle_disable(p, false);
        titan_death(p.feet, p.yaw, p.chassis, false, slot.entity);
        entities_.destroy(slot.entity);
        pilot.motor->add_impulse({0, 23, 0});
    } else {
        p.parked = true;
        p.velocity = {};
        slot.input = {};
        squad_[key] = std::move(slot);
    }
    slot = std::move(pilot);
    seat.releaseInteract = true;
    seat.board = 0;
}

// Bypass defenses only for a confirmed execution, landing or crush.
void Game::crush_damage(SquadMember &v, WeaponId cause) {
    if (v.player.armor <= 0 || v.entity == pilot_ || player_.friendly(v.player))
        return;
    v.player.shieldTicks = v.player.conversionTicks = 0;
    v.player.ares.overshield = 0;
    v.player.ares.deployed = false;
    v.player.dome = 0;
    v.player.critical = 0;
    if (v.player.chassis != Chassis::pilot)
        v.player.lastStand = true;
    hit_player(v, 100000.F, ray, true, 0, player_.feet - v.player.feet, cause);
}

void Game::crush(bool landing) {
    auto &p = player_;
    if (p.chassis == Chassis::pilot || is_aircraft(p.chassis) || p.armor <= 0)
        return;
    if (!landing && (p.airborne || lengthSquared(horizontal(p.velocity)) < .25F))
        return;
    const auto &spec = frame(p.chassis);
    const auto travel = landing ? Vec3{} : horizontal(p.velocity) * stepSeconds;
    const auto right = screen_right(p.hullYaw);
    const auto ahead = look(p.hullYaw);
    auto touches = [&](Vec3 feet, float radius) {
        if (std::abs(feet.y - p.feet.y) >= 1.5F)
            return false;
        // Sweep each footprint from the previous step, including diagonal dashes.
        for (float side : {-1.F, 1.F}) {
            const auto delta = horizontal(feet - p.feet) - right * (side * spec.radius * .52F);
            float enter = 0, leave = 1;
            const auto overlaps = [&](Vec3 axis, float extent) {
                const float at = dot(delta, axis), speed = dot(travel, axis);
                if (std::abs(speed) < .00001F)
                    return std::abs(at) < extent;
                const float a = (-extent - at) / speed, b = (extent - at) / speed;
                enter = std::max(enter, std::min(a, b));
                leave = std::min(leave, std::max(a, b));
                return enter < leave;
            };
            if (overlaps(right, spec.radius * .5F + radius) &&
                overlaps(ahead, spec.radius * .64F + radius))
                return true;
        }
        return false;
    };
    for (auto &[k, v] : squad_)
        if (v.player.chassis == Chassis::pilot && v.player.armor > 0 && !p.friendly(v.player) &&
            (!p.harborOwner || p.harborOwner != v.player.harborOwner) &&
            touches(v.player.feet, .4F)) {
            crush_damage(v, WeaponId::crush);
            p.crunch = 12;
        }
    for (auto &u : defenders_)
        if (u.health > 0 && u.unit == Unit::rifleman && touches(u.feet, u.radius)) {
            damage(u, 10000.F);
            p.crunch = 12;
        }
}

void Game::update_domes() {
    for (auto &[key, walker] : squad_) {
        auto &w = walker.player;
        if (!w.dome || w.armor <= 0)
            continue;
        const auto center = dome_center(w);
        const float radius = dome_radius(w) * dome_growth(w);
        const bool expanding = w.dome >= 592;
        exchange(walker);
        auto &p = player_;
        p.crunch = decay(p.crunch);
        if (p.dome == 600)
            crush(true);
        auto inside = [&](Vec3 pos, float h, float r) {
            Vec3 nearest = raised(pos, std::clamp(center.y - pos.y, 0.F, h));
            return length(center - nearest) < radius + r;
        };
        for (auto &[id, v] : squad_) {
            auto &e = v.player;
            if (id == key || e.armor <= 0 || p.friendly(e) ||
                (p.harborOwner && p.harborOwner == e.harborOwner))
                continue;
            const auto &other = frame(e.chassis);
            if (!inside(e.feet, other.height, other.radius))
                continue;
            if (e.chassis == Chassis::pilot) {
                hit_player(v, 50.F / 60, ray, true, 0, center - e.feet, WeaponId::dropShield);
            } else if (expanding)
                crush_damage(v, WeaponId::dropShield);
            else if (v.motor) {
                auto away = horizontal(e.feet - center);
                if (lengthSquared(away) < .0001F)
                    away = {1, 0, 0};
                auto exit = p.feet + normalized(away) * (radius + other.radius + .01F);
                exit.y = e.feet.y;
                if (v.motor->teleport(exit))
                    e.feet = exit;
            } else if (is_aircraft(e.chassis)) {
                auto away = e.flight.position - center;
                if (lengthSquared(away) > .001F) {
                    e.flight.position = center + normalized(away) * (radius + other.radius);
                    e.feet = e.flight.position - Vec3{0, 1.1F, 0};
                }
            }
        }
        for (auto &d : defenders_)
            if (d.health > 0 && inside(d.feet, d.height, d.radius)) {
                if (d.unit == Unit::rifleman)
                    damage(d, 50.F / 60);
                else if (expanding)
                    damage(d, 100000.F);
                else if (auto delta = horizontal(d.feet - center); lengthSquared(delta) > .001F)
                    d.feet = p.feet + normalized(delta) * (radius + d.radius);
            }
        if (!team_match() && squad_.contains(p.harborOwner)) {
            auto &owner = squad_.at(p.harborOwner).player;
            owner.points += std::exchange(p.points, 0);
        }
        exchange(walker);
    }
}

bool Game::damage_mine(birch::EntityHandle target, float amount) {
    if (!target.generation)
        return false;
    for (auto &e : effects_)
        if (e.kind == FieldKind::mine && e.entity == target && e.durability > 0) {
            e.durability = std::max(0.F, e.durability - amount);
            burst(e.point, gold, e.durability > 0 ? .25F : 1.2F, Contact::debris);
            sounds_.hit = true;
            return true;
        }
    return false;
}

void Game::close_combat(const Input &in) {
    auto &p = player_;
    if (p.critical || is_aircraft(p.chassis) || p.armor <= 0)
        return;
    crush(false);
    if (!in.melee || p.meleeCooldown || p.parked)
        return;
    const bool pilot = p.chassis == Chassis::pilot;
    p.meleeCooldown = pilot ? 60 : 90;
    p.meleePose = 22;
    p.meleeKick = pilot && !p.meleeKick;
    const auto &body = frame(p.chassis);
    const float assist = pilot ? 1.F : 5.F, strikeRange = pilot ? .85F : 2.F;
    const auto eye = raised(p.feet, body.height * .7F);
    SquadMember *member = nullptr;
    Defender *defender = nullptr;
    float best = 100.F, gap = 0;
    Vec3 forward{};
    auto consider = [&](Vec3 feet, float height, float radius, SquadMember *v, Defender *d) {
        auto delta = horizontal(feet - p.feet);
        float distance = length(delta);
        float surface = distance - body.radius - radius;
        if (surface > assist + strikeRange || distance < .001F || feet.y - eye.y > strikeRange ||
            eye.y - feet.y > height + strikeRange + (pilot ? 0.F : 3.F))
            return;
        auto heading = delta * (1.F / distance);
        float align = dot(heading, look(p.yaw));
        float score = distance + 6.F * (1.F - align);
        auto to = raised(feet, std::clamp(eye.y - feet.y, .2F, height * .92F));
        if (align < .78F || score >= best || arena_->physics().raycast(eye, to - eye) ||
            blocked_by_barrier(eye, to, pilot_))
            return;
        member = v;
        defender = d;
        best = score;
        gap = surface;
        forward = heading;
    };
    for (auto &[key, v] : squad_) {
        auto &e = v.player;
        if (!v.entity.generation || v.entity == pilot_ || e.armor <= 0 || e.dome || e.critical ||
            p.friendly(e) || (p.harborOwner && p.harborOwner == e.harborOwner) ||
            (pilot && e.chassis != Chassis::pilot))
            continue;
        const auto &other = frame(e.chassis);
        consider(e.feet, other.height, other.radius, &v, nullptr);
    }
    for (auto &e : defenders_)
        if (e.health > 0 && (!pilot || e.unit == Unit::rifleman))
            consider(e.feet, e.height, e.radius, nullptr, &e);
    if (!member && !defender)
        return;
    // Sweep each displacement against terrain, stopping on the near side of cover.
    auto shift = [&](Vec3 from, float radius, float distance) {
        Vec3 start = raised(from, radius + .2F), delta = forward * distance;
        if (auto hit = arena_->physics().sweep_sphere(start, start + delta, radius))
            delta *= std::max(0.F, hit->fraction - .01F);
        return from + delta;
    };
    if (gap > .1F && motor_) {
        auto dest = shift(p.feet, body.radius, std::min(assist, gap - .1F));
        if (arena_->inside(dest, body.radius) && motor_->teleport(dest)) {
            gap -= length(dest - p.feet);
            p.feet = dest;
            entities_.setPosition(pilot_, dest);
        }
    }
    if (gap > strikeRange + .01F)
        return;
    const float points = pilot ? 100.F : float(250 + 100 * weight_class(p.chassis));
    const float distance = pilot ? 0.F : float(5 + 5 * weight_class(p.chassis));
    if (member) {
        auto &e = member->player;
        if (!pilot && e.lastStand) {
            crush_damage(*member, WeaponId::melee);
            return;
        }
        hit_player(*member, points, ray, true, 0, p.feet - e.feet, WeaponId::melee);
        if (distance && e.armor > 0 && member->motor && !e.shieldTicks) {
            const float radius = frame(e.chassis).radius;
            auto dest = shift(e.feet, radius, distance);
            if (arena_->inside(dest, radius) && member->motor->teleport(dest)) {
                e.feet = dest;
                entities_.setPosition(member->entity, dest);
            }
        }
    } else {
        damage(*defender, points);
        if (distance && defender->health > 0) {
            auto dest = shift(defender->feet, defender->radius, distance);
            if (arena_->inside(dest, defender->radius)) {
                defender->feet = dest;
                entities_.setPosition(defender->id, dest);
            }
        }
    }
}
