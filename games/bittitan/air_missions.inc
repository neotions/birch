// Mission anchors change much less frequently than individual steering.
// The same formation can defend a fixed point, a moving front or a fight.
void Game::assign_flights() {
    if (assault_) {
        auto &front = *assault_;
        const auto center = front.goal(front.stage);
        const auto earth = front.base(std::min(5, front.stage), 0);
        const auto mars = front.base(std::min(5, front.stage), 1);
        const auto axis = normalized(horizontal(mars - earth));
        // A capture point can be right against a cliff. Span the open sky
        // from the middle of the corridor so both flanks have room to turn.
        auto mid = center;
        mid.x = (Arena::assault_east(center.z) - 85.F) * .5F;
        const Vec3 flank{-axis.z * 113.F, 0, axis.x * 113.F};
        patrolCenters_ = {earth, mid + flank, center, mid - flank, mars};
        return;
    }

    std::array<int, DominationMatch::flagCount> activity{};
    for (int k = 0; k < DominationMatch::flagCount; ++k)
        patrolCenters_[k] = match_.flag_pos(k);
    if (match_.deathmatch) {
        // The flags are just spatial seeds here. Bias patrols toward clusters
        // of living ground units, without awarding control or enabling spawns.
        std::array<Vec3, DominationMatch::flagCount> sums{};
        for (const auto &[id, member] : squad_) {
            const auto &p = member.player;
            if (p.armor <= 0 || p.parked || is_aircraft(p.chassis))
                continue;
            int nearest = 0;
            for (int k = 1; k < DominationMatch::flagCount; ++k)
                if (lengthSquared(p.feet - patrolCenters_[k]) <
                    lengthSquared(p.feet - patrolCenters_[nearest]))
                    nearest = k;
            sums[nearest] += p.feet;
            ++activity[nearest];
        }
        for (int k = 0; k < DominationMatch::flagCount; ++k)
            if (activity[k])
                patrolCenters_[k] = sums[k] * (1.F / activity[k]);
    }
    for (int team : {0, 1}) {
        const int home = team * 4;
        std::array goals{home, 2, 1, 3};
        const auto pressure = [&](int k) {
            if (match_.deathmatch)
                return activity[k];
            const auto &flag = match_.flags[k];
            return (flag.contested ? 4 : 0) + (flag.airLead == 1 - team ? 3 : 0) +
                   (flag.owner != team ? 1 : 0) + (k == home && !flag.secure(team) ? 6 : 0);
        };
        std::stable_sort(goals.begin(), goals.end(),
                         [&](int a, int b) { return pressure(a) > pressure(b); });
        for (auto &d : drones_)
            if (d.hornet() && d.team == team && d.flight() >= 6 && !d.diving)
                d.objective = goals[d.flight() - 6];
    }
}

Vec3 Game::fighter_center(const Drone &d) const {
    if (!assault_)
        return patrolCenters_[d.objective];
    // Stagger opposing patrols along each shoulder. Keep one low flight
    // over the objective and high cover on separate approach routes.
    const auto home = patrolCenters_[4 * d.team];
    const auto away = patrolCenters_[4 * (1 - d.team)];
    const auto rear = normalized(horizontal(home - away));
    switch (d.flight()) {
    case 0:
        return patrolCenters_[1] + rear * 65.F;
    case 2:
        return patrolCenters_[3] + rear * 65.F;
    case 3:
        return home;
    case 4:
        return lerp(patrolCenters_[2], away, .8F);
    case 5:
        return lerp(home, patrolCenters_[3], .5F);
    case 6:
        return patrolCenters_[1] - rear * 112.F;
    case 7:
        return patrolCenters_[3] - rear * 112.F;
    default:
        return air_center(air_objective(d));
    }
}

Vec3 Game::air_patrol_point(Vec3 goal) const {
    // Reserve space for a banked turn, including the narrow approach to Olympus.
    constexpr float margin = 44.F;
    if (assault_) {
        goal.z = std::clamp(goal.z, -1255.F + margin, 1005.F - margin);
        goal.x = std::clamp(goal.x, -85.F + margin, Arena::assault_east(goal.z) - margin);
        const float ground = assault::surface(goal.x, goal.z);
        goal.y = std::clamp(goal.y, ground + 40.F, air_rules::assaultCeiling - 10.F);
    } else if (arena_->fissure()) {
        goal.x = std::clamp(goal.x, margin - fissure::flightHalfX, fissure::flightHalfX - margin);
        goal.z = std::clamp(goal.z, fissure::flightMinZ + margin, fissure::flightMaxZ - margin);
        goal.y = std::clamp(goal.y, 20.F, fissure::fighterCeiling - 10.F);
    } else {
        const float edge = (arena_->eden()       ? eden::flightLimit
                            : arena_->downtown() ? Arena::downtownExtent
                                                 : Arena::extent) -
                           margin;
        goal.x = std::clamp(goal.x, -edge, edge);
        goal.z = std::clamp(goal.z, -edge, edge);
        const float floor = arena_->mountain() ? arena_->ground(goal.x, goal.z) + 24.F : 20.F;
        goal.y = std::clamp(goal.y, std::min(floor, fighterCeiling - 10.F), fighterCeiling - 10.F);
    }
    return goal;
}
