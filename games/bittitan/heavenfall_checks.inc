void check_heavenfall() {
    const auto check = [](bool value, const char *why) {
        if (!value)
            throw std::runtime_error(why);
    };
    constexpr auto station = Match::Map::heavenfall;
    auto host = std::make_unique<BasinHost>("127.0.0.1", 0, HarborTime::day, true, station);
    auto &g = host->game_;
    auto &m = g.match_;
    auto &arena = host->arena_;
    check(arena.heavenfall() && m.station() && m.deathmatch &&
              m.active_seats() == orbital::pilots && g.squad_.size() == orbital::pilots &&
              g.drones_.empty() && host->lobby_.capacity == orbital::pilots,
          "Heavenfall population");
    check(Match::next_map(Match::Map::eden) == Match::Map::downtown &&
              Match::capacity(Match::Map::eden) == 32 && m.upcoming_map() == station,
          "playlist isolation");

    const auto &physics = arena.physics();
    // Trace a capsule's foot and head clearance along each flank with the largest walker.
    const auto clear = [&](Vec3 a, Vec3 b, Chassis c = Chassis::heavy) {
        const auto &kit = frame(c);
        for (float y : {kit.radius + .12F, kit.height - kit.radius}) {
            const Vec3 lift{0, y, 0};
            if (auto obstruction = physics.sweep_sphere(a + lift, b + lift, kit.radius)) {
                auto p = obstruction->position;
                std::cerr << "Obstruction at " << p.x << "," << p.y << "," << p.z << "\n";
                throw std::runtime_error("route blocked");
            }
        }
    };
    for (float lane : orbital::laneZ) {
        for (float sign : {-1.F, 1.F}) {
            // Sample the actual rising and bending streets. The hull and the cut
            // both cross other playable surfaces at different heights.
            const auto foot = [&](float x) {
                const auto z = orbital::street(x, lane, sign);
                return Vec3{x, orbital::ground(x, z) + .05F, z};
            };
            for (int i = -116; i < 116; ++i)
                clear(foot(float(i)), foot(float(i + 1)));
            const auto y = orbital::grade(lane);
            check(physics.raycast({139 * sign, y + 2, lane}, {-278 * sign, 0, 0}).has_value(),
                  "exposed spawn");
            for (float f : {-1.F, 1.F}) {
                clear({139 * sign, y, lane + 4 * f}, {139 * sign, y, lane + 13 * f});
                clear({139 * sign, y, lane + 13 * f}, {116 * sign, y, lane + 13 * f});
            }
        }
    }
    for (float x : {-70.F, 70.F}) {
        Vec3 from{x, 9.05F, -53};
        for (float z : {-47.F, -22.F, 22.F, 47.F, 53.F}) {
            const Vec3 to{x, orbital::grade(z) + .05F, z};
            clear(from, to);
            from = to;
        }
    }
    clear({0, -8, 1}, {0, -8, -9}, Chassis::pilot);
    clear({2, -7.86F, -22}, {2, 9.14F, -47}, Chassis::pilot);
    const Vec3 hinge{-2, 2.1F, -.44F};
    for (Vec3 end : {Vec3{-26, -7.82F, -4.85F}, Vec3{23, 10.15F, .58F}})
        clear(hinge, hinge + normalized(end - hinge) * 25.9F, Chassis::pilot);
    std::cout << "PASS raised aqueduct, lower gardens, cut, viaduct, dock and hull\n";
    // Exercise the normal pilot motor in both directions. Start each approach
    // a short sprint from the wall and use the same jump / kick as a player.
    const auto startTick = g.tick_;
    const auto run = [&](Vec3 mid, Vec3 normal, float offset, bool airborne = false) {
        for (float sign : {-1.F, 1.F}) {
            const Vec3 along = cross(Vec3{0, 1, 0}, normal) * sign;
            const Vec3 start = mid - along * offset + normal * .56F;
            g.spawn_actor(1, Chassis::pilot, start);
            auto &runner = g.squad_.at(1);
            runner.player.yaw = std::atan2(along.x, -along.z);
            runner.motor->add_impulse(along * 9.8F + Vec3{0, airborne ? .4F : 0.F, 0});
            int best = 0;
            for (int k = 0; k < 99; ++k, ++g.tick_) {
                const bool kick = runner.player.traversal.wallTicks >= 72;
                g.exchange(runner);
                g.advance_player(
                    {.forward = 1, .jump = kick || (!airborne && k == 8), .sprint = true});
                g.exchange(runner);
                auto &p = runner.player;
                best = std::max(best, p.traversal.wallTicks);
                if (kick) {
                    if (p.traversal.wallSide || dot(p.velocity, normal) <= 4 || p.velocity.y <= 4) {
                        std::cerr << "Wall kick from " << start.x << "," << start.y << ","
                                  << start.z << " at " << p.feet.x << "," << p.feet.y << ","
                                  << p.feet.z << " outward " << dot(p.velocity, normal) << " up "
                                  << p.velocity.y << " side " << p.traversal.wallSide << "\n";
                        throw std::runtime_error("wall kick lost separation");
                    }
                    break;
                }
            }
            const auto &p = runner.player;
            const float distance = dot(p.feet - start, along);
            if (best < 72 || distance < 14 || dot(p.velocity, along) < 13) {
                std::cerr << "Wall from " << start.x << "," << start.y << "," << start.z << " to "
                          << p.feet.x << "," << p.feet.y << "," << p.feet.z << " for " << best
                          << " ticks, distance " << distance << "\n";
                throw std::runtime_error("interrupted Heavenfall wall run");
            }
        }
    };
    for (float x : {-43.5F, 34.5F})
        run({x, 9.12F, -75.07F}, {0, 0, 1}, 12);
    run({-20, -7.88F, 4.29F}, {0, 0, -1}, 10);
    // Kick off the east plate before the rising track meets the pilot's feet.
    run({15.4F, -7.88F, 4.29F}, {0, 0, -1}, 9.1F);
    run({-35.78F, 15.57F, 0}, {1, 0, 0}, 12, true);
    for (float x : {-45.F, 25.F})
        run({x, -4.5F, 47.36F}, {0, 0, 1}, 11, true);
    run({-4, -2.68F, 90.94F}, {0, 0, -1}, 12);
    run({-99, 3.48F, -21.63F}, {0, 0, 1}, 13, true);
    run({101, 3.48F, 21.63F}, {0, 0, -1}, 13, true);
    std::cout << "PASS ten two-way wall runs and kicks across all three lanes\n";
    g.tick_ = startTick;
    g.start_match();
    std::vector<std::unique_ptr<BasinClient>> clients;
    for (int i = 0; i < orbital::pilots; ++i) {
        clients.emplace_back(std::make_unique<BasinClient>(arena, host->invite()));
        for (int n = 0; n < 180 && !clients.back()->ready(); ++n) {
            host->pump();
            for (auto &c : clients)
                c->poll();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        check(clients.back()->ready() && clients.back()->view.match().local == i + 1 &&
                  clients.back()->view.match().station(),
              "Heavenfall join");
        Input in;
        in.loadout = Loadout{}.packed();
        clients.back()->send(in);
    }
    for (int i = 0; i < 800 && !m.live(); ++i) {
        host->pump();
        for (auto &c : clients)
            c->poll();
    }
    check(host->online() == orbital::pilots && !host->lobby_.accepts_member() && m.live(),
          "Heavenfall lobby");
    auto &intruder = g.squad_.at(2).player;
    const auto saved = intruder.feet;
    intruder.feet = orbital::spawn(1) + Vec3{2, 0, 0};
    check(std::abs(g.home_pad(1).z) > 40, "respawn under fire");
    intruder.feet = saved;
    // Aim under the low hotel service corridor, with no room for the release sweep.
    auto under = g.squad_.at(1).player;
    under.feet = {-104, 2.64F, -29};
    under.yaw = 1.5707963F;
    under.pitch = -.31F;
    check(!g.drop_site(Chassis::heavy, under), "drop through hotel roof");
    for (int id = 1; id <= orbital::pilots; ++id) {
        check(m.roster[id].ready && m.roster[id].human, "kit");
        auto &slot = g.squad_.at(id);
        auto &seat = m.roster[id];
        seat.meter = 20;
        slot.deployment = int(Chassis::aircraft);
        g.step_control(id);
        check(seat.meter == 20 && !seat.owns(), "aircraft accepted");
        const auto pad = orbital::spawn(id);
        const float sign = pad.x < 0 ? -1.F : 1.F;
        const auto landingZ = id <= 12 ? (pad.z < -33  ? (pad.z < -68 ? -81.F : -55.F)
                                          : pad.z > 33 ? (pad.z < 68 ? 55.F : 81.F)
                                                       : pad.z)
                                       : (pad.z < 0 ? -13.F : 13.F);
        const float x = sign * (id > 12 ? 111.F : landingZ > 74 ? 98.F : 75.F);
        g.spawn_actor(id, Chassis::pilot, {x, orbital::ground(x, landingZ) + .12F, landingZ});
        slot.player.pitch = -.32F;
        slot.deployment = int(TitanClass::vehicles[((id - 1) / 2) % TitanClass::walkers]);
        g.step_control(id);
        if (!seat.drop)
            std::cerr << "Rejected drop for " << id << " at " << slot.player.feet.x << ","
                      << landingZ << std::endl;
        check(seat.drop == 150 && !seat.meter, "drop rejected");
    }
    for (int i = 0; i < 150; ++i)
        g.step_domination();
    check(g.squad_.size() == 2 * orbital::pilots, "sixteen parked walkers");
    clients.front()->apply(host->snapshot(clients.front()->grant_->session));
    check(clients.front()->view.allies().size() == 2 * orbital::pilots - 1, "parked snapshot");
    // On freight the placement search offsets a few walkers around the stacks.
    // Approach the final landing point before holding the normal board input.
    for (int tick = 0; tick < 22; ++tick) {
        for (int id = 1; id <= orbital::pilots; ++id) {
            auto &slot = g.squad_.at(id);
            const auto delta = m.roster[id].landing - slot.player.feet;
            slot.input.forward = length(delta) > 5.F ? 1.F : 0.F;
        }
        g.step_domination();
    }
    for (int tick = 0; tick < 48; ++tick) {
        for (int id = 1; id <= orbital::pilots; ++id)
            g.squad_.at(id).input.interact = true;
        g.step_domination();
    }
    for (int id = 1; id <= orbital::pilots; ++id) {
        const auto &seat = m.roster[id];
        const auto &pilot = g.squad_.at(id).player;
        if (pilot.chassis == Chassis::pilot) {
            std::cerr << "Unboarded seat " << id << " at " << pilot.feet.x << "," << pilot.feet.y
                      << "," << pilot.feet.z << " landing " << seat.landing.x << ","
                      << seat.landing.y << "," << seat.landing.z << " distance "
                      << length(seat.landing - pilot.feet) << " held " << seat.board << "\n";
        }
    }
    check(g.squad_.size() == orbital::pilots, "boarding");
    for (auto &c : clients) {
        c->apply(host->snapshot(c->grant_->session));
        check(c->view.allies().size() == orbital::pilots - 1 &&
                  c->view.player().chassis != Chassis::pilot,
              "mounted snapshot");
    }
    std::cout
        << "PASS 16 loopback clients, all six chassis deployed on each side, parked and mounted\n";
    m.score = {400, 400};
    m.score_tick();
    check(m.live(), "tied round");
    g.grant_points(1, 2, 5);
    m.score_tick();
    check(m.results() && m.winner == 0, "score cap");
    g.squad_.at(1).input.restart = true;
    g.step_domination();
    check(m.station() && m.opening() && !m.elapsed && !m.score[0] && m.deathmatch,
          "private replay");
    m.stage = Match::Stage::live;
    m.elapsed = 43200;
    m.score = {5, 10};
    m.score_tick();
    check(m.results() && m.winner == 1, "timer");
    g.start_match();
    for (int id = 1; id <= orbital::pilots; ++id)
        g.replace_seat(id, {});
    m.stage = Match::Stage::live;
    int peak = 0;
    std::array<bool, 3> reached{};
    while (!m.results() && m.elapsed < 45000) {
        g.step_domination();
        int mounted = 0;
        for (int id = 1; id <= orbital::pilots; ++id) {
            const auto &p = g.squad_.at(id).player;
            check(arena.inside(p.feet, 0) && p.feet.y > -12, "bot went outside");
            if (p.chassis != Chassis::pilot)
                ++mounted;
            if (std::abs(p.feet.x) < 35)
                reached[p.feet.z < -42 ? 1 : p.feet.z > 42 ? 2 : 0] = true;
        }
        peak = std::max(peak, mounted);
    }
    std::cout << "Heavenfall " << m.elapsed / 60 << "s " << m.score[0] << "-" << m.score[1]
              << " peak mounted " << peak << std::endl;
    check(m.results() && m.score[m.winner] >= m.score_limit() && peak > 0 && reached[0] &&
              reached[1] && reached[2],
          "bot round stalled");
    std::cout << "PASS 8v8 Team Deathmatch, replay, timeout and full bot match\n";
}
