// Adjacent actor IDs alternate teams. A pack owns five consecutive ranks
// on its side, including the vacancies left by fallen soldiers.
namespace {
constexpr int pack_size = 5;
constexpr int pack_actor(int pack, int member) {
    return Match::parkedLast + 1 + pack % 2 + (pack / 2 * pack_size + member) * 2;
}
constexpr int pack_index(int id) {
    return ((id - Match::parkedLast - 1) / (2 * pack_size)) * 2 + Match::team(id);
}
constexpr int formation_slot(int id) {
    return ((id - Match::parkedLast - 1) / 2) % pack_size;
}
// Keep the starting pads within the bridge width. Each new squad has its own
// spacing and depth, independent of the order in which it leaves the pads.
Vec3 staging_offset(int id, float side) {
    const float depth = float((id * 13 + pack_index(id) * 7) % 29) * .105F;
    const float lateral = float(formation_slot(id) - 2) * 1.93F + float((id * 17) % 11 - 5) * .08F;
    return {side * depth, 0, lateral};
}

// Defend different sectors of the ring. Only shift within a sector so the
// squad does not continually cross the centre as a unit.
Vec3 grunt_post(int id, int flag, int tick) {
    const int watch = (tick + id * 137) / (260 + id * 13 % 169);
    const float angle = formation_slot(id) * 1.256637F + pack_index(id) * 2.4F + flag * .7F +
                        float((watch * 7 + id) % 11 - 5) * .075F;
    const float distance = 4.F + .5F * float((id * 17 + watch * 3) % 10);
    return {std::cos(angle) * distance, 0, std::sin(angle) * distance};
}
} // namespace

Vec3 Game::steer_grunt(int id, Vec3 drive, bool holding, bool liftLane, bool fighting) {
    // Boarding and leaving the lift require the full width of five narrow lanes.
    if (liftLane)
        return drive * .55F;
    const auto &p = squad_.at(id).player;
    const auto &pack = packs_[pack_index(id)];
    auto &motion = gruntMoves_[id - Match::parkedLast - 1];
    if (!fighting && tick_ < motion.depart)
        return {};
    const Vec3 group = horizontal(pack.rally - p.feet);
    const float gap = length(group);
    const bool sameFloor = std::abs(pack.rally.y - p.feet.y) < 6.F;
    const bool trailing = sameFloor && dot(group, drive) > 4.F;
    const bool leading = sameFloor && dot(group, drive) < -5.F;
    if (tick_ >= motion.nextMove) {
        // Pick a short run, a side of the approach and a moment to cover
        // teammates. Decisions are independent but repeatable in replays.
        std::minstd_rand rng(unsigned(id) * 7919u + unsigned(tick_) * 3637u);
        motion.nextMove = tick_ + 122 + int(rng() % 123);
        motion.pace = .58F + float(rng() % 23) * .01F;
        motion.flank = float(int(rng() % 17) - 8);
        if (!trailing && (leading || rng() % 3 == 0))
            motion.coverUntil = tick_ + 26 + int(rng() % 40);
    }

    // Predict close passes independently of the squad order. Refresh ten
    // times per second per soldier, distributed across simulation ticks.
    if ((tick_ + id / 2) % 6 == 0) {
        motion.avoid = {};
        for (const auto &[otherId, other] : squad_) {
            const auto &q = other.player;
            if (int(otherId) == id || q.armor <= 0 || is_aircraft(q.chassis) ||
                std::abs(q.feet.y - p.feet.y) > 2.3F)
                continue;
            Vec3 away = horizontal(p.feet - q.feet);
            if (lengthSquared(away) > 36.F)
                continue;
            const auto closing = horizontal(p.velocity - q.velocity);
            const float t =
                std::clamp(-dot(away, closing) / std::max(.1F, lengthSquared(closing)), 0.F, .36F);
            const Vec3 clearance = away + closing * t;
            const float space = frame(q.chassis).radius + (holding ? 1.8F : 2.55F);
            const float dist = length(clearance);
            if (dist >= space)
                continue;
            if (dist > .28F)
                away = clearance / dist;
            else
                away = lengthSquared(away) > .01F ? normalized(away)
                                                  : Vec3{id < int(otherId) ? -1.F : 1.F, 0, 0};
            motion.avoid += away * ((space - dist) / space);
        }
    }
    if (fighting) {
        motion.coverUntil = 0;
        drive *= .88F;
    } else if (holding || pack.regroup) {
        drive *= .48F;
    } else if (!trailing && tick_ < motion.coverUntil) {
        drive = {};
    } else if (lengthSquared(drive) > .01F) {
        const auto side = Vec3{-drive.z, 0, drive.x};
        const float lateral = sameFloor ? dot(group, side) : 0.F;
        const float range = length(horizontal(match_.flag_pos(pack.goal) - p.feet));
        // Spread out on open approaches, then converge on individual posts.
        if (range > 22.F && sameFloor && gap < 26.F) {
            const float offset = std::clamp((lateral + motion.flank) * .105F, -.68F, .68F);
            const auto route = normalized(drive + side * offset);
            if (!arena_->physics().raycast(raised(p.feet, 1.F), route * 3.2F))
                drive = route;
        }
        drive *= trailing ? .98F : leading ? .44F : motion.pace;
    }
    const Vec3 result = drive + motion.avoid * .9F;
    return lengthSquared(result) > 1.F ? normalized(result) : result;
}

void Game::direct_packs() {
    for (int team = 0; team < 2; ++team) {
        const int home = team * 4;
        std::array<int, Match::flagCount> pressure{};
        for (int k = 0; k < Match::flagCount; ++k) {
            const auto &flag = match_.flags[k];
            pressure[k] = (flag.contested ? 12 : 0) + (flag.owner != team ? 5 : 0) +
                          (flag.airLead == 1 - team ? 2 : 0) +
                          (k == home && (flag.owner == 1 - team || flag.contested) ? 6 : 0);
        }
        for (int role = 0; role < 6; ++role) {
            const int index = role * 2 + team;
            auto &pack = packs_[index];
            Vec3 center{};
            int living = 0;
            for (int j = 0; j < pack_size; ++j) {
                const auto &p = squad_.at(pack_actor(index, j)).player;
                if (p.armor > 0) {
                    center += p.feet;
                    ++living;
                }
            }
            pack.regroup = living > 0 && living < 4;
            if (living > 0)
                pack.rally = center * (1.F / float(living));
            if (role < 4) {
                pack.goal = role == 0 ? home : role;
                if (role != 0)
                    pressure[role] += (pack_size - living) * 2;
            } else if (match_.elapsed <= 1 || match_.elapsed % 300 == 0) {
                // Hold the order for at least five seconds so a flickering
                // contest cannot make reinforcements reverse every frame.
                int best = -100;
                for (int k : {2, 1, 3, home, 4 - home}) {
                    const int priority = pressure[k] + (match_.elapsed > 1 && k == pack.goal ? 1 : 0) -
                                         (k == 4 - home && !match_.flags[2].secure(team) ? 15 : 0);
                    if (priority > best) {
                        best = priority;
                        pack.goal = k;
                    }
                }
                pressure[pack.goal] -= 10;
            }
            if (pack.elevator == 0 || std::abs(pack.rally.x) > 36.F)
                pack.elevator = pack.rally.x < 0 ? -1 : 1;
        }
    }
}

void Game::reinforce_packs() {
    const auto &physics = arena_->physics();
    for (int index = 0; index < int(packs_.size()); ++index) {
        const int team = index % 2;
        const float side = team ? 1.F : -1.F;
        const auto &pack = packs_[index];
        std::array<int, pack_size> missing{};
        int count = 0;
        for (int j = 0; j < pack_size; ++j) {
            const int id = pack_actor(index, j);
            if (squad_.at(id).player.armor <= 0)
                missing[count++] = id;
        }
        if (!count)
            continue;
        const auto target = count < pack_size ? pack.rally : match_.flag_pos(pack.goal);
        std::array<Vec3, pack_size> pads{};
        float best = 1.e9F;
        const auto safe = [&](Vec3 &at) {
            if (!arena_->inside(at, 2.F))
                return false;
            at.y = arena_->ground(at.x, at.z);
            const auto floor = physics.raycast(raised(at, 2.5F), {0, -4, 0});
            if (!floor || floor->normal.y < .8F || std::abs(floor->position.y - at.y) > 1.F)
                return false;
            at = raised(floor->position, .12F);
            if (physics.sweep_sphere(raised(at, .47F), raised(at, 1.55F), .43F))
                return false;
            for (const auto &field : effects_)
                if (lengthSquared(field.point - at) < 50.F * 50.F)
                    return false;
            for (const auto &seat : match_.roster)
                if (seat.drop && lengthSquared(seat.landing - at) < 49.F)
                    return false;
            for (const auto &[id, slot] : squad_) {
                const auto &p = slot.player;
                if (p.armor <= 0)
                    continue;
                const auto delta = p.feet - at;
                const float gap = frame(p.chassis).radius + 1.F;
                if (lengthSquared(delta) < gap * gap)
                    return false;
                if (team == Match::team(int(id)) || lengthSquared(delta) > 60.F * 60.F)
                    continue;
                const auto eye = raised(p.feet, frame(p.chassis).height * .65F);
                if (lengthSquared(delta) < 12.F * 12.F ||
                    !physics.raycast(eye, raised(at, 1.F) - eye))
                    return false;
            }
            return true;
        };
        for (int k = 0; k < Match::flagCount; ++k) {
            if (!match_.flags[k].secure(team))
                continue;
            const auto flag = match_.flag_pos(k);
            const bool tower = arena_->downtown() && k == 3;
            for (int lane = 0; lane < 6; ++lane) {
                const float direction = lane % 2 ? -side : side;
                // West of E the landing struts sit on an otherwise clear deck.
                // Stage incoming squads in the open terminal aisle instead.
                if (arena_->eden() && k == 4 && direction < 0)
                    continue;
                Vec3 origin = flag + Vec3{direction * (tower ? 36.F : 18.F + 8.F * (lane / 2)), 0,
                                          tower ? direction * 7.F : 0.F};
                if (tower) {
                    origin.y = city_layout::lobby;
                    origin.z += float(lane / 2 - 1) * 4.F;
                }
                const float cost = length(horizontal(origin - target)) +
                                   (direction != side ? 6.F : 0.F) +
                                   (tower && target.y > 150.F ? 30.F : 0.F);
                if (cost >= best)
                    continue;
                std::array<Vec3, pack_size> group{};
                int j = 0;
                for (; j < count; ++j) {
                    group[j] = origin + staging_offset(missing[j], direction);
                    if (!safe(group[j]))
                        break;
                }
                if (j == count) {
                    pads = group;
                    best = cost;
                }
            }
        }
        for (int j = 0; j < count; ++j) {
            const auto id = missing[j];
            spawn_actor(id, Chassis::pilot, best < 1.e9F ? pads[j] : home_pad(id));
        }
    }
    direct_packs();
}
