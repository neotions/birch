void check_uplink() {
    const auto check = [](bool value, const char *why) {
        if (!value)
            throw std::runtime_error(why);
    };

    // 1. Birch WeatherProfile validation, west-to-east rain front progression & shelter truth.
    check(uplink::weatherProfile.valid(), "Uplink WeatherProfile invalid");
    const auto phase = [](int second) {
        return uplink::sample_storm((second + int(uplink::weatherProfile.periodSeconds)) * 60 -
                                    uplink::openingWeatherTicks);
    };
    check(uplink::sample_storm(0).rain_at({-46.F, 2.F, -16.F}) > .98F,
          "Uplink should open in driving rain");
    check(uplink::sample_storm(-Match::openingTicks).seconds < uplink::sample_storm(-1).seconds &&
              uplink::storm_tick(-1) + 1 == uplink::storm_tick(0),
          "Uplink weather should advance during flyover and continue into play");
    const auto fair = phase(0);
    const auto westArrival = phase(36);
    const auto peak = phase(58);
    const auto cleared = phase(104);
    check(fair.overcast == 0.F && fair.rain_at({0.F, 0.F, 0.F}) == 0.F, "Uplink fair window");
    check(westArrival.rain_at({-48.F, 1.2F, 0.F}) > westArrival.rain_at({48.F, 1.2F, 0.F}),
          "Uplink rain front must advance west to east");
    check(peak.overcast > .98F && peak.rain_at({0.F, 0.F, 0.F}) > .98F &&
              length(peak.wind_at({0.F, 2.F, -25.F})) > length(fair.wind_at({0.F, 2.F, -25.F})),
          "Uplink peak storm rain and gusts");
    check(cleared.overcast == 0.F && cleared.rain_at({0.F, 0.F, 0.F}) == 0.F,
          "Uplink storm must clear before period wrap");
    check(uplink::sheltered({0.F, 1.5F, 0.F}) && uplink::sheltered({0.F, 4.8F, -9.8F}) &&
              uplink::sheltered({0.F, .5F, 26.5F}) && uplink::sheltered({0.F, 3.2F, -26.5F}) &&
              uplink::sheltered({-42.F, 2.5F, 0.F}) && !uplink::sheltered({0.F, 9.5F, 0.F}) &&
              uplink::sheltered({-20.F, 1.5F, 0.F}) && !uplink::sheltered({-20.F, 1.5F, 6.F}) &&
              uplink::sheltered({0.F, 2.8F, -16.F}) && !uplink::sheltered({5.F, 2.8F, -16.F}) &&
              uplink::surface_at(-12.F, -31.5F).water,
          "Uplink indoor shelter and cooling-pool water queries");

    for (int id : {1, 2}) {
        const float dir = id == 1 ? 1.F : -1.F;
        for (float x : {-22.F, -2.F, 1.F, 16.F, 23.F}) {
            const Vec3 p{dir * x, 3.85F, 0.F};
            check((uplink::route(p, id, 3360).x - p.x) * dir > 0.F,
                  "Uplink bot reversed on upper span");
        }
    }
    // 2. Host, 4v4 Death Match Mini contracts, day/night match lock and wire replication.
    constexpr auto mapId = Match::Map::uplink;
    auto host = std::make_unique<BasinHost>("127.0.0.1", 0, HarborTime::night, true, mapId);
    auto &g = host->game_;
    auto &m = g.match_;
    auto &arena = host->arena_;
    check(arena.uplink() && m.mini_deathmatch() && m.pilot_only() && m.deathmatch &&
              m.mode_name() == "Death Match Mini" && m.score_limit() == uplink::scoreLimit &&
              m.active_seats() == uplink::pilots && g.squad_.size() == uplink::pilots &&
              g.drones_.empty() && host->lobby_.capacity == 1 && g.harborTime == HarborTime::night,
          "Uplink 4v4 pilot-only initialization");
    check(Match::next_map(Match::Map::eden) == Match::Map::downtown &&
              Match::next_map(mapId) == mapId,
          "Uplink playlist isolation");

    // 3. Pilot capsule sweep across all 3 lanes, 6 doorways, cross-plazas and mezzanine ramps.
    const auto &physics = arena.physics();
    // Detail that only the renderer builds must never change where a pilot can land.
    {
        const auto rendered = std::make_unique<Arena>(Arena::Layout::uplink);
        const auto compare_floor = [&](float x, float z) {
            const Vec3 start{x, 28.F, z}, delta{0.F, -38.F, 0.F};
            const auto a = physics.raycast(start, delta);
            const auto b = rendered->physics().raycast(start, delta);
            check(a.has_value() == b.has_value() &&
                      (!a || std::abs(a->position.y - b->position.y) < .01F),
                  "Uplink host and client disagree on collision");
            return a ? a->position.y : -10.F;
        };
        for (int x = -50; x <= 50; x += 2)
            for (int z = -54; z <= 50; z += 2)
                compare_floor(float(x) + .11F, float(z) + .07F);
        for (float x : {-38.3F, 38.3F})
            for (float z : {-14.77F, 14.77F})
                check(compare_floor(x, z) > 4.2F, "Uplink yard equipment missing collision");
    }

    const auto clear = [&](Vec3 a, Vec3 b) {
        const auto &kit = frame(Chassis::pilot);
        for (float y : {kit.radius + .22F, kit.height - kit.radius}) {
            const Vec3 lift{0.F, y, 0.F};
            if (auto hit = physics.sweep_sphere(a + lift, b + lift, kit.radius)) {
                const auto p = hit->position;
                std::cerr << "Uplink obstruction from (" << a.x << "," << a.y << "," << a.z
                          << ") to (" << b.x << "," << b.y << "," << b.z << ") at (" << p.x << ","
                          << p.y << "," << p.z << ")\n";
                throw std::runtime_error("Uplink pilot route obstructed");
            }
        }
    };

    // Spawn blast-wall sightline protection from both ends.
    for (float sign : {-1.F, 1.F})
        check(physics.raycast({46.F * sign, 2.5F, 0.F}, {-92.F * sign, 0.F, 0.F}).has_value(),
              "Uplink spawn exposed across map");

    // The pump housings interrupt the former cross-map firing line. Sweep
    // the actual bend on both approaches, including the inner corner.
    check(physics.raycast({-22.F, 3.5F, -24.2F}, {44.F, 0.F, 0.F}).has_value(),
          "Uplink intake has no cover");
    auto path = [](float x) {
        const float z = uplink::intake_path(std::abs(x));
        return Vec3{x, uplink::ground(x, z) + .05F, z};
    };
    for (int i = -92; i < 92; ++i)
        clear(path(.5F * i), path(.5F * (i + 1)));

    // Every respawn must have space for a pilot and a real floor.
    for (int team = 0; team < 2; ++team)
        for (int k = 0; k < 8; ++k) {
            const auto pad = uplink::spawn_pad(team, k);
            clear(pad, pad + Vec3{0, 0, .12F});
            check(physics.raycast(pad + Vec3{0, .1F, 0}, {0, -.56F, 0}).has_value(),
                  "Uplink unsupported spawn");
        }
    const float deck = uplink::bridgeY + .05F;
    for (float s : {-1.F, 1.F}) {
        clear({s * 34.5F, 1.25F, 0}, {s * 24.F, deck, 0});
        clear({s * 24.F, deck, 0}, {0, deck, 0});
        clear({s * 20.3F, -1.15F, 22.8F}, {s * 6.7F, deck, 22.8F});
        clear({s * 6.7F, deck, 22.8F}, {0, deck, 22.8F});
        for (float u : {-1.F, 1.F})
            check(physics.raycast({s * 3.9F, 2.F, u * 6.5F}, {0, 0, -u * 3.F}).has_value(),
                  "Uplink cryostat is missing collision");
    }
    clear({0, deck, 22.8F}, {0, deck, 0});
    for (Vec3 p : {Vec3{19.F, deck, 0}, Vec3{0, deck, 16.F}, Vec3{-5.F, deck, 23.F}}) {
        check(physics.raycast(p, {0, -.25F, 0}).has_value() && !uplink::sheltered(p) &&
                  uplink::sheltered(p - Vec3{0, 2.F, 0}),
              "Uplink exposed or unsupported upper walk");
    }
    // North pipe-cut trench (z = -15.5) and North hall breach doorway (x = 0, z = -15.5 -> -6.5).
    for (int x = -18; x < 18; ++x)
        clear({float(x), .05F, -15.5F}, {float(x + 1), .05F, -15.5F});
    clear({0.F, .05F, -15.5F}, {0.F, .05F, -5.5F});

    // Center indoor Quantum Compute Hall twin aisles (z = +/-6.5) through West & East doors.
    for (float z : {-6.5F, 6.5F})
        for (int x = -32; x < 32; ++x)
            clear({float(x), uplink::ground(float(x), z) + .05F, z},
                  {float(x + 1), uplink::ground(float(x + 1), z) + .05F, z});

    // South cliffside catwalk (z = 20.0) & South hall doorway ramp (x = 0, z = 6.5 -> 20.0).
    for (int x = -32; x < 32; ++x)
        clear({float(x), uplink::ground(float(x), 20.F) + .05F, 20.F},
              {float(x + 1), uplink::ground(float(x + 1), 20.F) + .05F, 20.F});
    clear({0.F, .05F, 6.5F}, {0.F, .05F, 12.F});
    clear({0.F, .05F, 12.F}, {0.F, -1.15F, 15.6F});
    clear({0.F, -1.15F, 15.6F}, {0.F, -1.15F, 22.5F});

    // Cross-plaza connectors (x = +/-21.5) linking South catwalk, Center plaza and North terrace.
    for (float x : {-21.5F, 21.5F})
        for (int z = -24; z < 20; ++z)
            clear({x, uplink::ground(x, float(z)) + .05F, float(z)},
                  {x, uplink::ground(x, float(z + 1)) + .05F, float(z + 1)});

    // Twin interior mezzanine ramps up to the y = 3.85 m telemetry control bridge.
    clear({-14.4F, .05F, 10.F}, {-5.2F, 3.90F, 10.F});
    clear({14.4F, .05F, 10.F}, {5.2F, 3.90F, 10.F});
    clear({0.F, 3.90F, 9.8F}, {0.F, 3.90F, -9.8F});
    std::cout
        << "PASS Uplink 3-lane clearances, 6 indoor doors, cross-plazas and mezzanine bridge\n";

    // Require both headroom and support along the new routes. A capsule
    // sweep alone would allow the entire deck to be missing.
    const auto supported = [&](Vec3 a, Vec3 b) {
        clear(a + Vec3{0, .06F, 0}, b + Vec3{0, .06F, 0});
        const int steps = 1 + int(length(b - a) * 2);
        // Sample inside the panels, off the exact seam between separate physics meshes. The motor
        // crosses every seam below.
        for (int i = 0; i < steps; ++i) {
            const auto p = birch::lerp(a, b, (float(i) + .5F) / float(steps));
            const auto floor = physics.raycast(p + Vec3{0, .15F, 0}, {0, -.35F, 0});
            if (!floor || std::abs(floor->position.y - p.y) > .08F) {
                std::cerr << "No Uplink floor at " << p.x << "," << p.y << "," << p.z << "\n";
                throw std::runtime_error("Uplink unsupported outer walkway");
            }
        }
    };
    const auto high = uplink::ridgeY, low = uplink::exchangeY, roof = uplink::roofY;
    const auto spur = [](float z) { return Vec3{0, uplink::spillway_y(z), z}; };
    supported(spur(-48.5F), spur(-32.F));
    supported(spur(-32.F), spur(-12.35F));
    supported(spur(-12.35F), spur(-8.F));
    for (float s : {-1.F, 1.F}) {
        const float x = s * uplink::climbX;
        supported({x, uplink::ground(x, -25.5F), -25.5F}, {x, high, -46.5F});
        supported({x, high, -46.5F}, {x, high, -49.7F});
        for (int i = 0; i < 57; ++i) {
            const float u = i * .5F;
            supported({u * s, high, uplink::ridge_path(u)},
                      {(u + .5F) * s, high, uplink::ridge_path(u + .5F)});
        }
        const float a = s * uplink::stairX;
        supported({a, uplink::bridgeY, 0}, {a, uplink::bridgeY, -1.8F});
        supported({a, uplink::bridgeY, -1.8F}, {a, roof, -10.4F});
        supported({a, roof, -10.4F}, {a, roof, -11.5F});
        supported({a, roof, -11.5F}, {0, roof, -11.5F});
        supported({s * 22.F, -1.2F, 20.F}, {s * 22.F, -1.2F, 24.5F});
        supported({s * 22.F, -1.2F, 24.5F}, {s * 22.F, low, 38.F});
        supported({s * 22.F, low, 38.F}, {s * 22.F, low, 41.F});
        supported({s * 22.F, low, 41.F}, {s * 16.F, low, 41.F});
        supported({s * 16.F, low, 41.F}, {s * 10.F, low, 47.F});
        supported({s * 10.F, low, 47.F}, {0, low, 47.F});
        supported({s * 4.1F, low, 47.F}, {s * 4.1F, low, 45.F});
        supported({s * 4.1F, low, 45.F}, {s * 4.1F, -1.2F, 32.F});
        supported({s * 4.1F, -1.2F, 32.F}, {s * 4.1F, -1.2F, 20.F});
    }
    check(uplink::sheltered({0, high + 1.7F, -50.F}) &&
              !uplink::sheltered({0, high + 1.7F, -40.F}) &&
              uplink::sheltered({0, low + 1.7F, 47.F}) &&
              !uplink::sheltered({12, low + 1.7F, 47.F}) &&
              !uplink::sheltered({22.F, low + 1.7F, 39.F}),
          "Uplink rain/shelter on outer decks");
    check(physics.raycast({-26.F, high + 1.6F, -49.7F}, {52.F, 0, 0}).has_value() &&
              physics.raycast({-22.F, low + 1.6F, 41.F}, {44.F, 0, 0}).has_value(),
          "Uplink outer crossings have a full-length firing line");
    std::cout << "PASS Uplink ridge, roof stairs, spillway bridge and under-dish exchange\n";

    // 4. Two-way character-motor wall runs & wall kicks on Uplink shear plates.
    const auto savedTick = g.tick_;
    // Verify the real motor can climb each grade without a jump, including
    // the transition from the sloping approach at the foot of the ridge.
    const auto ascent = [&](Vec3 start, Vec3 end) {
        g.spawn_actor(1, Chassis::pilot, start + Vec3{0, .1F, 0});
        auto &runner = g.squad_.at(1);
        runner.player.yaw = 0.F;
        for (int k = 0; k < 360 && runner.player.feet.z > end.z; ++k, ++g.tick_) {
            g.exchange(runner);
            g.advance_player({.forward = 1.F, .sprint = true});
            g.exchange(runner);
        }
        const auto pos = runner.player.feet;
        if (pos.z > end.z || std::abs(pos.y - end.y) > .25F) {
            std::cerr << "Uplink ascent from " << start.x << "," << start.z << " stopped at "
                      << pos.x << "," << pos.y << "," << pos.z << "\n";
            throw std::runtime_error("Uplink ramp cannot be climbed");
        }
    };
    for (float s : {-1.F, 1.F}) {
        ascent({s * uplink::climbX, 1.55F, -23.F}, {s * uplink::climbX, high, -48.F});
        ascent({s * uplink::stairX, uplink::bridgeY, 0}, {s * uplink::stairX, roof, -11.55F});
        ascent({s * 22.F, low, 40.F}, {s * 22.F, -1.2F, 23.5F});
        ascent({s * 4.1F, low, 47.F}, {s * 4.1F, -1.2F, 31.F});
    }
    ascent({0, roof, -10.F}, {0, high, -45.F});
    std::cout << "PASS Uplink nine no-jump climbs with the pilot motor\n";
    const auto test_wallrun = [&](Vec3 mid, Vec3 normal, float offset) {
        for (float sign : {-1.F, 1.F}) {
            const Vec3 along = cross(Vec3{0.F, 1.F, 0.F}, normal) * sign;
            const Vec3 start = mid - along * offset + normal * .56F;
            g.spawn_actor(1, Chassis::pilot, start);
            auto &runner = g.squad_.at(1);
            runner.player.yaw = std::atan2(along.x, -along.z);
            runner.motor->add_impulse(along * 9.8F);
            int best = 0;
            for (int k = 0; k < 96; ++k, ++g.tick_) {
                const bool kick = runner.player.traversal.wallTicks >= 64;
                g.exchange(runner);
                g.advance_player({.forward = 1.F, .jump = kick || k == 8, .sprint = true});
                g.exchange(runner);
                best = std::max(best, runner.player.traversal.wallTicks);
                if (kick) {
                    check(!runner.player.traversal.wallSide &&
                              dot(runner.player.velocity, normal) > 4.F &&
                              runner.player.velocity.y > 4.F,
                          "Uplink wall kick separation");
                    break;
                }
            }
            check(best >= 64 && dot(runner.player.feet - start, along) >= 12.F,
                  "Uplink wall run interrupted");
        }
    };
    test_wallrun({0.F, .12F, -19.20F}, {0.F, 0.F, 1.F}, 11.F);  // North Pipe-Cut shear plate
    test_wallrun({0.F, 2.12F, -34.73F}, {0.F, 0.F, 1.F}, 13.F); // North Cooling-Pool cliff plate
    test_wallrun({-51.13F, 1.32F, 0.F}, {1.F, 0.F, 0.F}, 13.F); // West Arrival perimeter plate
    test_wallrun({51.13F, 1.32F, 0.F}, {-1.F, 0.F, 0.F}, 13.F); // East Arrival perimeter plate
    std::cout << "PASS Uplink two-way wall runs and kicks\n";

    // 5. Solo join with seven bots, pilot-only Titan/aircraft rejection, and full 4v4 bot match.
    g.tick_ = savedTick;
    g.start_match();
    g.harborTime = HarborTime::night;
    auto client = std::make_unique<BasinClient>(arena, host->invite());
    for (int n = 0; n < 180 && !client->ready(); ++n) {
        host->pump();
        client->poll();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    check(client->ready() && client->view.match().local == 1 &&
              client->view.match().mini_deathmatch() &&
              client->view.harborTime == HarborTime::night,
          "Uplink solo admission and match-locked night replication");
    Input in;
    in.loadout = Loadout{}.packed();
    client->send(in);
    for (int i = 0; i < 800 && !m.live(); ++i) {
        host->pump();
        client->poll();
    }
    check(host->online() == 1 && !host->lobby_.accepts_member() && m.live() && !m.online &&
              m.roster[1].human && std::ranges::count(m.roster, true, &Match::Seat::human) == 1,
          "Uplink solo seat and seven bots");
    client->last_ -= std::chrono::seconds(10);
    client->poll();

    // Verify pilot-only invariant: kill points never charge Titan meter, and forced drop requests
    // fail.
    g.grant_points(1, 2, 5);
    check(m.roster[1].meter == 0 && m.score[0] == 5, "pilot-only kill charged Titan meter");
    m.roster[1].meter = Match::cost;
    g.squad_.at(1).deployment = int(Chassis::medium);
    g.step_control(1);
    check(!m.roster[1].drop && !m.roster[1].owns() && m.roster[1].rejected > 0 &&
              !g.drop_site(Chassis::medium, g.squad_.at(1).player),
          "pilot-only accepted Titan deployment");

    // Verify full 4v4 bot match visits all 3 lanes (North, Indoor Center, South) and finishes
    // cleanly.
    g.start_match();
    check(g.harborTime == HarborTime::day || g.harborTime == HarborTime::night,
          "Uplink random day/night lock");
    for (int id = 1; id <= uplink::pilots; ++id)
        g.replace_seat(id, {});
    m.stage = Match::Stage::live;
    std::array<bool, 3> lanesVisited{};
    std::array<bool, uplink::pilots> galleryVisited{}, ridgeVisited{}, exchangeVisited{},
        roofVisited{};
    while (!m.results() && m.elapsed < uplink::matchDuration + 1800) {
        g.step_domination();
        for (int id = 1; id <= uplink::pilots; ++id) {
            const auto &p = g.squad_.at(id).player;
            check(p.chassis == Chassis::pilot && m.roster[id].meter == 0, "bot left pilot mode");
            if (p.armor > 0)
                check(arena.inside(p.feet, -1.F), "Uplink bot left bounds");
            if (std::abs(p.feet.x) < 15.F && std::abs(p.feet.z) < 1.7F &&
                std::abs(p.feet.y - uplink::bridgeY) < .25F)
                galleryVisited[id - 1] = true;
            if (p.feet.z < -46.5F && p.feet.y >= high - .1F)
                ridgeVisited[id - 1] = true;
            if (p.feet.z > 38.F && p.feet.y < low + .2F)
                exchangeVisited[id - 1] = true;
            if (std::abs(p.feet.x) < 16.F && std::abs(p.feet.z) < 12.F && p.feet.y >= roof - .1F)
                roofVisited[id - 1] = true;
            if (std::abs(p.feet.x) < 14.F)
                lanesVisited[p.feet.z < -13.F ? 0 : p.feet.z > 13.F ? 2 : 1] = true;
        }
    }
    std::cout << "Uplink bots reaching ridge " << std::ranges::count(ridgeVisited, true)
              << ", exchange " << std::ranges::count(exchangeVisited, true) << ", roof "
              << std::ranges::count(roofVisited, true) << "\n";
    std::cout << "Uplink upper gallery reached by " << std::ranges::count(galleryVisited, true)
              << " bots\n";
    std::cout << "Uplink 4v4 " << m.elapsed / 60 << "s " << m.score[0] << "-" << m.score[1] << '\n';
    check(m.results() && m.score[m.winner] >= uplink::scoreLimit && lanesVisited[0] &&
              lanesVisited[1] && lanesVisited[2],
          "Uplink 4v4 bot match failed to traverse all 3 lanes or reach score limit");
    std::cout
        << "PASS Uplink 4v4 Death Match Mini, pilot-only enforcement, weather and bot round\n";
}
