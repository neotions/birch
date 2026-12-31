// A committed field outlives its firing deployment. The field entity is the
// source of damage, while kill credit retains the original seat generation.
FieldEffect Game::field_source(FieldKind kind, Vec3 point) const {
    FieldEffect e{};
    e.kind = kind;
    e.point = point;
    e.start = tick_;
    e.source = pilot_;
    e.actor = player_.actor;
    e.owner = player_.harborOwner;
    e.callsign = player_.callsign;
    if (team_match() && !DominationMatch::grunt(e.actor))
        e.generation = seatGeneration_[DominationMatch::owner(e.actor)];
    e.seed = unsigned(tick_) * 2246822519U ^ pilot_.index * 2654435761U ^ pilot_.generation;
    return e;
}
void Game::add_field(FieldKind kind, Vec3 point) {
    auto field = field_source(kind, point);
    field.entity = entities_.spawn({point});
    effects_.push_back(std::move(field));
}

Vec3 field_impact(const FieldEffect &e, int index) {
    // A shuffled radial sequence keeps a barrage spread over the whole disk.
    const bool small = e.kind == FieldKind::cluster;
    const float angle = float(e.seed % 6283) * .001F + 2.39996323F * index;
    const float r =
        small ? 4.F + 1.8F * index
              : 30.F * std::sqrt((float((unsigned(index) * 47 + e.seed % 90) % 90) + .5F) / 90.F);
    return e.point + Vec3{std::sin(angle) * r, 0, std::cos(angle) * r};
}

std::optional<Vec3> Game::field_site(const FieldEffect &e, int index) const {
    const bool small = e.kind == FieldKind::cluster;
    const auto target = field_impact(e, index);
    const float high = small ? e.point.y + 5.F : arena_->olympus() || assault_ ? 1350.F : 550.F;
    const auto hit = arena_->physics().raycast({target.x, high, target.z}, {0, -high - 50.F, 0});
    if (!hit)
        return {};
    const Vec3 point = raised(hit->position, .08F);
    if (small && (arena_->physics().raycast(e.point, point - e.point) ||
                  (arena_->eden() && eden::curtain(e.point, point) <= 1)))
        return {};
    return point;
}

bool Game::drop_mines() {
    std::array<Vec3, 2> sites;
    for (int i = 0; i < 2; ++i) {
        const auto origin = raised(player_.feet, 1.5F);
        const auto site =
            origin - look(player_.yaw) * 3.F + screen_right(player_.yaw) * (i ? 2.5F : -2.5F);
        if ((!open_airspace() && !Arena::on_deck(site, .4F)) ||
            (open_airspace() && !arena_->inside(site, .4F)) ||
            arena_->physics().sweep_sphere(origin, site, .25F))
            return false;
        const auto hit = arena_->physics().raycast(site, {0, -6, 0});
        if (!hit || hit->normal.y < .65F)
            return false;
        sites[i] = raised(hit->position, .15F);
    }
    const auto own = [&](const FieldEffect &e) {
        return e.kind == FieldKind::mine &&
               (team_match() ? e.actor == player_.actor &&
                                   e.generation == seatGeneration_[DominationMatch::owner(e.actor)]
                             : e.owner == player_.harborOwner);
    };
    const auto count = std::ranges::count_if(effects_, own);
    const int retire = count > 2 ? 2 : 0;
    if (effects_.size() + fieldReservations_ + 2 - retire > FieldEffect::capacity)
        return false;
    for (int i = 0; i < retire; ++i) {
        auto it = std::ranges::find_if(effects_, own);
        entities_.destroy(it->entity);
        effects_.erase(it);
    }
    for (Vec3 point : sites)
        add_field(FieldKind::mine, point);
    return true;
}

std::array<Vec3, 3> Game::tripwire_pylons(const FieldEffect &e) const {
    const float yaw = float(e.seed % 62832u) * .0001F - std::numbers::pi_v<float>;
    const Vec3 right = screen_right(yaw);
    std::array<Vec3, 3> pylons{e.point, e.point, e.point};
    for (int i : {0, 2}) {
        const float offset = i == 0 ? -3.5F : 3.5F;
        const Vec3 probeStart = raised(e.point, .8F);
        const Vec3 desired = probeStart + right * offset;
        const Vec3 clamped = arena_->physics().camera_sweep(probeStart, desired, .22F);
        if (const auto hit = arena_->physics().raycast(raised(clamped, 1.8F), {0, -5.5F, 0});
            hit && hit->normal.y >= .55F)
            pylons[i] = raised(hit->position, .12F);
        else
            pylons[i] = {clamped.x, e.point.y, clamped.z};
    }
    return pylons;
}

bool Game::drop_tripwire() {
    const Vec3 origin = raised(player_.feet, 2.4F);
    const Vec3 forward = look(player_.yaw);
    const Vec3 probe = arena_->physics().camera_sweep(origin, origin + forward * 6.5F, .3F);
    if ((!open_airspace() && !Arena::on_deck(probe, .5F)) ||
        (open_airspace() && !arena_->inside(probe, .5F)))
        return false;
    const auto hit = arena_->physics().raycast(probe, {0, -8.F, 0});
    if (!hit || hit->normal.y < .65F)
        return false;
    const Vec3 center = raised(hit->position, .12F);
    const auto own = [&](const FieldEffect &e) {
        return e.kind == FieldKind::tripwire &&
               (team_match() ? e.actor == player_.actor &&
                                   e.generation == seatGeneration_[DominationMatch::owner(e.actor)]
                             : e.owner == player_.harborOwner);
    };
    const bool hasOld = std::ranges::any_of(effects_, own);
    if (effects_.size() + fieldReservations_ + (hasOld ? 0 : 1) > FieldEffect::capacity)
        return false;
    if (hasOld) {
        auto it = std::ranges::find_if(effects_, own);
        entities_.destroy(it->entity);
        effects_.erase(it);
    }
    auto field = field_source(FieldKind::tripwire, center);
    const float wrapped = flight::wrap(player_.yaw);
    field.seed = static_cast<unsigned>(
        std::clamp<long>(std::lround((wrapped + std::numbers::pi_v<float>) * 10000.F), 0, 62831));
    field.entity = entities_.spawn({center});
    effects_.push_back(std::move(field));
    return true;
}

namespace {
bool field_enemy(const FieldEffect &e, const Player &p, bool match, bool fallout) {
    if (match) {
        if (DominationMatch::team(e.actor) != DominationMatch::team(p.actor))
            return true;
        return fallout && !DominationMatch::grunt(p.actor) &&
               DominationMatch::owner(p.actor) == e.actor;
    }
    return fallout || p.harborOwner != e.owner || p.actor >= 100;
}
float distance_to_body(Vec3 point, Vec3 feet, float radius, float height) {
    const float dy = point.y - std::clamp(point.y, feet.y, feet.y + height);
    const float dxz = std::max(0.F, length(horizontal(point - feet)) - radius);
    return std::hypot(dxz, dy);
}
} // namespace

void Game::apply_field(const FieldEffect &e, Vec3 point, float radius, float amount,
                       WeaponId weapon) {
    const bool fallout = e.kind == FieldKind::fallout;
    const bool fatal = fallout && tick_ - e.start == 480;
    const bool fire = e.kind == FieldKind::napalm && tick_ != e.start;
    const bool mines = e.kind == FieldKind::mine;
    const bool wire = e.kind == FieldKind::tripwire;
    const bool sameSeat = team_match() && !DominationMatch::grunt(e.actor) &&
                          e.generation == seatGeneration_[DominationMatch::owner(e.actor)];
    const auto eligible = [&](Vec3 feet, float width, float height) -> float {
        if (fallout) {
            if (arena_->eden() && eden::garden(point) != eden::garden(feet))
                return 0.F;
            const auto delta = feet - point;
            if (fatal)
                return lengthSquared(delta) <= radius * radius ? 1.F : 0.F;
            return lengthSquared(horizontal(delta)) <= radius * radius && delta.y >= -.5F &&
                           delta.y <= 12.F
                       ? 1.F
                       : 0.F;
        }
        const float d = distance_to_body(point, feet, width, height);
        if (d > radius || (fire && std::abs(feet.y - point.y) > 3.F))
            return 0;
        const auto target = raised(feet, height * .5F);
        if (arena_->physics().raycast(point, target - point) ||
            blocked_by_barrier(point, target, e.source))
            return 0;
        return fire || mines || wire ? 1.F : 1.F - .45F * d / radius;
    };
    // Overlapping zones share a single radiation dose per second per life.
    const auto exposed = [&](auto &target) {
        if (!fallout || fatal)
            return true;
        if (tick_ - target.lastRadiation < 60)
            return false;
        target.lastRadiation = tick_;
        return true;
    };
    // A delayed strike can score for its seat, but only its original deployment
    // receives hit confirmations, counterfire credit and Core charge.
    SquadMember *owner = nullptr;
    if (basin())
        for (auto &[id, slot] : squad_)
            if (slot.entity == e.source) {
                owner = &slot;
                break;
            }
    // Apply to one victim at a time without depending on a live shooter.
    auto victim = [&](SquadMember *source = nullptr) {
        auto &p = player_;
        if (p.armor <= 0 || !field_enemy(e, p, team_match(), fallout) ||
            (mines && p.chassis == Chassis::pilot))
            return false;
        const auto &spec = frame(p.chassis);
        if (e.kind == FieldKind::napalm && !is_aircraft(p.chassis) && sheltered(p.feet))
            return false;
        const Vec3 feet = fallout && is_aircraft(p.chassis) ? p.flight.position : p.feet;
        const float scale = eligible(feet, spec.radius, spec.height);
        if (scale <= 0 || !exposed(p))
            return false;
        if (p.dome)
            return false;
        const bool disabled = p.critical || p.lastStand;
        const float effective = std::min(p.armor, fatal ? p.armor : amount * scale);
        const auto kind = p.shields.charge >= effective ? HitKind::shield
                          : p.chassis == Chassis::pilot ? HitKind::normal
                                                        : HitKind::titan;
        if (fallout) {
            if (!entities_.applyHit(e.entity, pilot_, birch::Attribute::health,
                                    fatal ? -p.armor : -amount))
                return false;
            resolve_damage(false, fatal);
        } else if (!hurt(e.entity, amount * scale, 0, point - p.feet))
            return false;
        if (source && source->entity == e.source && source->player.armor > 0 &&
            !source->player.friendly(p)) {
            source->player.hits.confirm(tick_, kind, effective);
            source->cues.hit = true;
            if (domination() && p.chassis == Chassis::goliath) {
                p.lastAttacker = e.source;
                p.attackedAt = tick_;
                p.lastAttackWeapon = weapon;
            }
        }
        if (!disabled && (p.critical || p.lastStand)) {
            p.disabledBy = e.source;
            p.disablingWeapon = weapon;
        }
        if (p.armor > 0)
            return false;
        p.killer = e.source;
        p.killerName = e.callsign;
        p.killCamTarget = point;
        p.killWeapon = weapon;
        if (p.armor <= 0)
            p.killCamTicks = p.wreckTicks ? 210 - Player::wreckDuration : 210;
        return true;
    };

    if (!basin() && fallout)
        victim();
    int vehicleKills = 0, harborPoints = 0, infantryCharge = 0;
    for (auto &[id, slot] : squad_) {
        if (slot.player.armor <= 0)
            continue;
        if (team_match() && !sameSeat &&
            DominationMatch::team(slot.player.actor) == DominationMatch::team(e.actor))
            continue;
        exchange(slot);
        // In the range the active player just moved into the target slot.
        const bool killed = victim(firing_range() ? &slot : owner);
        exchange(slot);
        if (!killed || slot.entity == e.source)
            continue;
        const auto &target = slot.player;
        if (team_match()) {
            if (!sameSeat || DominationMatch::team(target.actor) == DominationMatch::team(e.actor))
                continue;
            grant_points(e.actor, target.actor,
                         DominationMatch::grunt(target.actor) ? 1
                         : target.chassis == Chassis::pilot   ? 5
                                                              : 10,
                         weapon, target.chassis);
        } else if (id != e.owner)
            harborPoints += 5;
        else
            continue;
        if (target.chassis != Chassis::pilot) {
            ++vehicleKills;
            if (team_match() ? target.actor <= DominationMatch::seats : !target.parked) {
                infantryCharge += Player::pilotCharge;
                if (team_match())
                    grant_points(e.actor, target.actor, 5, weapon);
            }
        } else
            infantryCharge +=
                DominationMatch::grunt(target.actor) ? Player::gruntCharge : Player::pilotCharge;
    }
    // NPC damage uses the same registry and guard path as direct attacks.
    if (owner)
        exchange(*owner);
    const auto saved = pilot_;
    pilot_ = e.entity;
    for (auto &u : defenders_) {
        if (u.health <= 0 || (mines && u.unit == Unit::rifleman))
            continue;
        const auto scale = eligible(u.feet, u.radius, u.height);
        if (scale <= 0 || !exposed(u))
            continue;
        if (fallout)
            u.shield = false;
        damage(u, fatal ? u.health : amount * scale, 0, false, weapon);
    }
    if (!mines)
        for (auto &d : drones_) {
            if (d.health <= 0 || d.friendly(e.actor) || (team_match() && !sameSeat))
                continue;
            const float scale = eligible(d.position, d.radius(), d.radius());
            if (scale > 0 && exposed(d))
                drone_hit(d, fatal ? d.health : amount * scale, e.entity, e.actor);
        }
    pilot_ = saved;
    if (!basin() || owner) {
        if (harborPoints)
            award(harborPoints, AwardSource::strike);
        if (infantryCharge && !player_.escalated)
            credit_titan(infantryCharge, weapon);
        for (int i = 0; i < vehicleKills; ++i)
            credit_titan(Player::killCharge, weapon);
    }
    if (owner)
        exchange(*owner);
}

void Game::update_fields() {
    std::erase_if(effects_, [&](const FieldEffect &e) {
        const int age = tick_ - e.start;
        bool done = false;
        switch (e.kind) {
        case FieldKind::smoke:
            done = age >= smokeDuration;
            break;
        case FieldKind::emp:
            done = age >= 60;
            break;
        case FieldKind::tripwire: {
            const auto pylons = tripwire_pylons(e);
            const auto near_wire = [&](Vec3 feet, float width, float height) {
                for (int seg = 0; seg < 2; ++seg) {
                    const Vec3 a = raised(pylons[seg], .6F), b = raised(pylons[seg + 1], .6F);
                    const Vec3 ab = b - a;
                    const float lenSq = lengthSquared(ab);
                    const Vec3 target = raised(feet, std::clamp(a.y - feet.y, .35F, height));
                    const float u =
                        lenSq > 1.e-5F ? std::clamp(dot(target - a, ab) / lenSq, 0.F, 1.F) : 0.F;
                    const Vec3 closest = a + ab * u;
                    if (distance_to_body(closest, feet, width, height) <= 1.8F)
                        return true;
                }
                return false;
            };
            const auto trigger = [&](const auto &item) {
                const auto &p = item.second.player;
                const auto &spec = frame(p.chassis);
                return p.armor > 0 && !is_aircraft(p.chassis) &&
                       field_enemy(e, p, team_match(), false) &&
                       near_wire(p.feet, spec.radius, spec.height);
            };
            if (age >= 30 && (std::ranges::any_of(squad_, trigger) ||
                              std::ranges::any_of(defenders_, [&](const Defender &u) {
                                  return u.health > 0 && near_wire(u.feet, u.radius, u.height);
                              }))) {
                apply_field(e, e.point, 5.5F, 400.F, WeaponId::tripwire);
                for (const Vec3 &pylon : pylons)
                    burst(pylon, {.20F, .68F, 1.F, 1.F}, 3.6F);
                sounds_.blast = true;
                done = true;
            }
            done |= age >= 720;
            break;
        }
        case FieldKind::mine: {
            if (e.durability <= 0) {
                done = true;
                break;
            }
            const auto close = [&](Vec3 feet, float width, float height) {
                return distance_to_body(e.point, feet, width, height) <= 3.F;
            };
            const auto trigger = [&](const auto &item) {
                const auto &p = item.second.player;
                const auto &spec = frame(p.chassis);
                return p.armor > 0 && p.chassis != Chassis::pilot &&
                       field_enemy(e, p, team_match(), false) &&
                       close(p.feet, spec.radius, spec.height);
            };
            if (age >= 60 && (std::ranges::any_of(squad_, trigger) ||
                              std::ranges::any_of(defenders_, [&](const Defender &u) {
                                  return u.health > 0 && u.unit != Unit::rifleman &&
                                         close(u.feet, u.radius, u.height);
                              }))) {
                apply_field(e, e.point, 5, 500, WeaponId::mine);
                burst(e.point, ember, 4);
                sounds_.blast = true;
                done = true;
            }
            done |= age >= 2700;
            break;
        }
        case FieldKind::napalm:
            if (age > 0 && age % 60 == 0)
                apply_field(e, e.point, 15, 40, WeaponId::napalm);
            done = age >= 600;
            break;
        case FieldKind::fallout:
            if (age == 480) {
                apply_field(e, e.point, 50, 0, WeaponId::tacticalNuke);
                burst(e.point, gold, 38);
                sounds_.blast = true;
            } else if (age > 480 && age % 60 == 0)
                apply_field(e, e.point, 50, 5, WeaponId::tacticalNuke);
            done = age >= 7680;
            break;
        case FieldKind::cluster:
        case FieldKind::barrage: {
            const bool small = e.kind == FieldKind::cluster;
            const int offset = age - (small ? 15 : 180);
            const int interval = small ? 15 : 30;
            done = age >= (small ? 90 : 2880);
            if (offset < 0 || offset % interval || offset / interval >= (small ? 6 : 90))
                break;
            if (const auto site = field_site(e, offset / interval)) {
                const Vec3 point = *site;
                apply_field(e, point, small ? 5.F : 7.F, small ? 100.F : 180.F,
                            small ? WeaponId::cluster : WeaponId::mortar);
                burst(point, small ? gold : ember, small ? 3.F : 5.F);
                sounds_.blast = true;
            }
            break;
        }
        }
        if (done)
            entities_.destroy(e.entity);
        return done;
    });
}
