void check_fissure() {
    const auto check = [](bool value, const char *why) {
        if (!value)
            throw std::runtime_error(std::string("Fissure check failed: ") + why);
    };

    // 0. Exhaustive mesh integrity, full 6-lift pad-grid ride matrix, upward-ray trap & late-board
    // checks.
    {
        Arena local(Arena::Layout::fissure);
        Game sim(local);
        sim.match_.stage = Match::Stage::live;
        const auto &phys = local.physics();

        const auto &verts = local.geometry().vertices;
        int splitQuads = 0, degenTris = 0, nanVerts = 0;
        for (size_t i = 0; i + 2 < verts.size();) {
            // Check quad pairs emitted by Block::quad (a,b,c, a,c,d) regardless of alignment.
            if (i + 5 < verts.size() &&
                lengthSquared(verts[i].position - verts[i + 3].position) < 1e-6F &&
                lengthSquared(verts[i + 2].position - verts[i + 4].position) < 1e-6F) {
                const float l0 = length(verts[i].normal);
                const float l1 = length(verts[i + 3].normal);
                if (std::abs(l0 - l1) > 0.5F)
                    ++splitQuads;
                i += 6;
            } else {
                i += 3;
            }
        }
        for (size_t i = 0; i + 2 < verts.size(); i += 3) {
            const auto &a = verts[i].position, &b = verts[i + 1].position,
                       &c = verts[i + 2].position;
            if (!birch::finite(a) || !birch::finite(b) || !birch::finite(c)) {
                ++nanVerts;
                continue;
            }
            if (length(cross(b - a, c - a)) < 1e-5F)
                ++degenTris;
        }
        check(splitQuads == 0 && degenTris == 0 && nanVerts == 0,
              "Fissure mesh has split voxel quads or degenerate/NaN triangles");

        const int departElapsed = (fissure::Incline::cycle - fissure::Incline::phaseOffset +
                                   fissure::Incline::dwell - 1) %
                                  fissure::Incline::cycle;
        for (Chassis ch : {Chassis::pilot, Chassis::heavy}) {
            const char *cname = ch == Chassis::pilot ? "Pilot" : "Sledge";
            // Inclines 0..3
            for (int car = 0; car < 4; ++car) {
                for (int legIdx = 0; legIdx < 2; ++legIdx) {
                    const int startTick = departElapsed + legIdx * fissure::Incline::leg;
                    const Vec3 startPos = fissure::Incline(startTick, car).position();
                    int total = 0, spawnFail = 0, boardFail = 0, rideFail = 0, exitBad = 0;
                    std::string firstErr;
                    for (float dx : {-6.5F, -4.5F, -2.8F, 0.F, 2.8F, 4.5F, 6.5F}) {
                        for (float dz : {-6.5F, -4.5F, -2.8F, 0.F, 2.8F, 4.5F, 6.5F}) {
                            ++total;
                            const Vec3 p0 = startPos + Vec3{dx, .12F, dz};
                            sim.match_.elapsed = startTick;
                            try {
                                sim.reset_player(ch, p0);
                            } catch (const std::exception &) {
                                ++spawnFail;
                                if (firstErr.empty())
                                    firstErr = "spawnFail at d=(" + std::to_string(dx) + "," +
                                               std::to_string(dz) + ")";
                                continue;
                            }
                            bool ok = true;
                            for (int t = 0; t <= fissure::Incline::travel; ++t) {
                                sim.match_.elapsed = startTick + t;
                                sim.advance_player({});
                                if (t == 0 && !sim.player_.ridingLift) {
                                    ++boardFail;
                                    if (firstErr.empty())
                                        firstErr = "boardFail at d=(" + std::to_string(dx) + "," +
                                                   std::to_string(dz) + ")";
                                    ok = false;
                                    break;
                                }
                                if (t > 0 && t <= fissure::Incline::travel &&
                                    !sim.player_.ridingLift) {
                                    ++rideFail;
                                    const auto exp =
                                        fissure::Incline(sim.match_.elapsed, car).position();
                                    if (firstErr.empty())
                                        firstErr = "rideFail t=" + std::to_string(t) + " d=(" +
                                                   std::to_string(dx) + "," + std::to_string(dz) +
                                                   ") feet=(" + std::to_string(sim.player_.feet.x) +
                                                   "," + std::to_string(sim.player_.feet.y) + "," +
                                                   std::to_string(sim.player_.feet.z) + ") car=(" +
                                                   std::to_string(exp.x) + "," +
                                                   std::to_string(exp.y) + "," +
                                                   std::to_string(exp.z) + ")";
                                    ok = false;
                                    break;
                                }
                            }
                            if (!ok)
                                continue;
                            // Arrival + exit tick
                            sim.match_.elapsed = startTick + fissure::Incline::travel + 1;
                            sim.advance_player({});
                            const Vec3 endFeet = sim.player_.feet;
                            const auto floor =
                                phys.raycast(endFeet + Vec3{0, .5F, 0}, {0, -1.5F, 0});
                            const Vec3 destPos =
                                fissure::Incline(sim.match_.elapsed, car).position();
                            if (sim.player_.ridingLift || !floor ||
                                std::abs(floor->position.y - destPos.y) > .5F) {
                                ++exitBad;
                                if (firstErr.empty())
                                    firstErr = "exitBad d=(" + std::to_string(dx) + "," +
                                               std::to_string(dz) + ") end=(" +
                                               std::to_string(endFeet.x) + "," +
                                               std::to_string(endFeet.y) + "," +
                                               std::to_string(endFeet.z) + ") floor=" +
                                               (floor ? std::to_string(floor->position.y) : "NONE");
                            }
                        }
                    }
                    if (spawnFail || boardFail || rideFail || exitBad) {
                        std::cout << "  Incline " << car << " leg " << legIdx << " [" << cname
                                  << "]: total=" << total << " spawnFail=" << spawnFail
                                  << " boardFail=" << boardFail << " rideFail=" << rideFail
                                  << " exitBad=" << exitBad << " | " << firstErr << "\n";
                    }
                    check(spawnFail == 0 && boardFail == 0 && rideFail == 0 && exitBad == 0,
                          "Fissure incline pad-grid ride check failed");
                }
            }
            // Cages 0..1
            for (int cIdx = 0; cIdx < 2; ++cIdx) {
                for (int legIdx = 0; legIdx < fissure::Cage::legs; ++legIdx) {
                    const int startTick = fissure::Cage::dwell - 1 + legIdx * fissure::Cage::leg;
                    const Vec3 startPos = fissure::Cage(startTick, cIdx).position();
                    int total = 0, spawnFail = 0, boardFail = 0, rideFail = 0, exitBad = 0;
                    std::string firstErr;
                    for (float dx : {-4.5F, -2.4F, 0.F, 2.4F, 4.5F}) {
                        for (float dz : {-4.5F, -2.4F, 0.F, 2.4F, 4.5F}) {
                            ++total;
                            const Vec3 p0 = startPos + Vec3{dx, .12F, dz};
                            sim.match_.elapsed = startTick;
                            try {
                                sim.reset_player(ch, p0);
                            } catch (const std::exception &) {
                                ++spawnFail;
                                if (firstErr.empty())
                                    firstErr = "spawnFail at d=(" + std::to_string(dx) + "," +
                                               std::to_string(dz) + ")";
                                continue;
                            }
                            bool ok = true;
                            for (int t = 0; t <= fissure::Cage::travel; ++t) {
                                sim.match_.elapsed = startTick + t;
                                sim.advance_player({});
                                if (t == 0 && !sim.player_.ridingLift) {
                                    ++boardFail;
                                    if (firstErr.empty())
                                        firstErr = "boardFail at d=(" + std::to_string(dx) + "," +
                                                   std::to_string(dz) + ")";
                                    ok = false;
                                    break;
                                }
                                if (t > 0 && t <= fissure::Cage::travel &&
                                    !sim.player_.ridingLift) {
                                    ++rideFail;
                                    const auto exp =
                                        fissure::Cage(sim.match_.elapsed, cIdx).position();
                                    if (firstErr.empty())
                                        firstErr = "rideFail t=" + std::to_string(t) + " d=(" +
                                                   std::to_string(dx) + "," + std::to_string(dz) +
                                                   ") feet=(" + std::to_string(sim.player_.feet.x) +
                                                   "," + std::to_string(sim.player_.feet.y) + "," +
                                                   std::to_string(sim.player_.feet.z) + ") car=(" +
                                                   std::to_string(exp.x) + "," +
                                                   std::to_string(exp.y) + "," +
                                                   std::to_string(exp.z) + ")";
                                    ok = false;
                                    break;
                                }
                            }
                            if (!ok)
                                continue;
                            sim.match_.elapsed = startTick + fissure::Cage::travel + 1;
                            sim.advance_player({});
                            const Vec3 endFeet = sim.player_.feet;
                            const auto floor =
                                phys.raycast(endFeet + Vec3{0, .5F, 0}, {0, -1.5F, 0});
                            const Vec3 destPos = fissure::Cage(sim.match_.elapsed, cIdx).position();
                            if (sim.player_.ridingLift || !floor ||
                                std::abs(floor->position.y - destPos.y) > .5F) {
                                ++exitBad;
                                if (firstErr.empty())
                                    firstErr = "exitBad d=(" + std::to_string(dx) + "," +
                                               std::to_string(dz) + ") end=(" +
                                               std::to_string(endFeet.x) + "," +
                                               std::to_string(endFeet.y) + "," +
                                               std::to_string(endFeet.z) + ") floor=" +
                                               (floor ? std::to_string(floor->position.y) : "NONE");
                            }
                        }
                    }
                    if (spawnFail || boardFail || rideFail || exitBad) {
                        std::cout << "  Cage " << cIdx << " leg " << legIdx << " ("
                                  << fissure::Cage(startTick, cIdx).current_stop() << "->"
                                  << fissure::Cage(startTick, cIdx).next_stop() << ") [" << cname
                                  << "]: total=" << total << " spawnFail=" << spawnFail
                                  << " boardFail=" << boardFail << " rideFail=" << rideFail
                                  << " exitBad=" << exitBad << " | " << firstErr << "\n";
                    }
                    check(spawnFail == 0 && boardFail == 0 && rideFail == 0 && exitBad == 0,
                          "Fissure vertical cage pad-grid ride check failed");
                }
            }
        }

        for (int car = 0; car < 4; ++car) {
            int trapTicks = 0;
            for (int t = 0; t <= fissure::Incline::travel; t += 5) {
                const auto p = fissure::Incline(departElapsed + t, car).position();
                for (float dx : {-2.8F, 0.F, 2.8F})
                    for (float dz : {-2.8F, 0.F, 2.8F}) {
                        const auto hit = phys.raycast(p + Vec3{dx, 1.F, dz}, {0, 400.F, 0});
                        if (hit && hit->normal.y > 0.F) {
                            if (trapTicks < 5)
                                std::cout << "  TRAP Incline " << car << " t=" << t << " at ("
                                          << p.x + dx << "," << p.y + 1.F << "," << p.z + dz
                                          << ") hit y=" << hit->position.y
                                          << " ny=" << hit->normal.y << "\n";
                            ++trapTicks;
                        }
                    }
            }
            if (trapTicks)
                std::cout << "  Incline " << car << " total upward-ray traps=" << trapTicks << "\n";
            check(trapTicks == 0, "Fissure incline upward-ray terrain trap detected");
        }
        for (int cIdx = 0; cIdx < 2; ++cIdx) {
            int trapTicks = 0;
            for (int leg = 0; leg < 4; ++leg) {
                for (int t = 0; t <= fissure::Cage::travel; t += 5) {
                    const auto p =
                        fissure::Cage(fissure::Cage::dwell + leg * fissure::Cage::leg + t, cIdx)
                            .position();
                    for (float dx : {-2.4F, 0.F, 2.4F})
                        for (float dz : {-2.4F, 0.F, 2.4F}) {
                            const auto hit = phys.raycast(p + Vec3{dx, 1.F, dz}, {0, 400.F, 0});
                            if (hit && hit->normal.y > 0.F) {
                                if (trapTicks < 5)
                                    std::cout << "  TRAP Cage " << cIdx << " leg=" << leg
                                              << " t=" << t << " at (" << p.x + dx << ","
                                              << p.y + 1.F << "," << p.z + dz
                                              << ") hit y=" << hit->position.y
                                              << " ny=" << hit->normal.y << "\n";
                                ++trapTicks;
                            }
                        }
                }
            }
            if (trapTicks)
                std::cout << "  Cage " << cIdx << " total upward-ray traps=" << trapTicks << "\n";
            check(trapTicks == 0, "Fissure cage upward-ray terrain trap detected");
        }
        // Verify forgiving boarding: stepping on 10 ticks after departure or mid-hop still rides.
        {
            const int lateTick = departElapsed + 10;
            const Vec3 carPos = fissure::Incline(lateTick, 0).position();
            sim.match_.elapsed = lateTick;
            sim.reset_player(Chassis::pilot, carPos + Vec3{2.F, 1.0F, 1.F});
            sim.advance_player({});
            check(sim.player_.ridingLift && sim.player_.liftCar == 0,
                  "Fissure incline late/mid-hop boarding failed");
            for (int t = 1; t <= fissure::Incline::travel - 9; ++t) {
                sim.match_.elapsed = lateTick + t;
                sim.advance_player({});
            }
            check(!sim.player_.ridingLift && std::abs(sim.player_.feet.y - fissure::crownY) < .5F,
                  "Fissure incline late-boarded rider did not arrive at Crown");

            const int lateCageTick = fissure::Cage::dwell + 10;
            const Vec3 cagePos = fissure::Cage(lateCageTick, 0).position();
            sim.match_.elapsed = lateCageTick;
            sim.reset_player(Chassis::pilot, cagePos + Vec3{1.F, 1.0F, 1.F});
            sim.advance_player({});
            check(sim.player_.ridingLift && sim.player_.liftCar == 4,
                  "Fissure cage late/mid-hop boarding failed");
            for (int t = 1; t <= fissure::Cage::travel - 9; ++t) {
                sim.match_.elapsed = lateCageTick + t;
                sim.advance_player({});
            }
            check(!sim.player_.ridingLift && std::abs(sim.player_.feet.y - fissure::fallsY) < .5F,
                  "Fissure cage late-boarded rider did not arrive at Falls");
        }
        std::cout << "PASS Fissure full 6-lift pad-grid, zero-trap, late-board and mesh integrity "
                     "audit\n";
    }

    // 1. Rotation, snowstorm weather envelope, shelter volumes & playlist contracts.
    check(Match::rotation.size() == 3 && Match::mapCount == 6, "rotation counts");
    check(
        fissure::storm_intensity(0) == 0.F && fissure::storm_intensity(30 * 60) == 0.F &&
            fissure::storm_intensity(46 * 60) > .3F && fissure::storm_intensity(46 * 60) < .7F &&
            fissure::storm_intensity(75 * 60) > .99F && fissure::storm_intensity(116 * 60) > .3F &&
            fissure::storm_intensity(116 * 60) < .7F && fissure::storm_intensity(140 * 60) == 0.F &&
            fissure::storm_intensity(225 * 60) > .99F,
        "Fissure mountain snowstorm timing envelope");
    check(fissure::sheltered({0.F, fissure::shipY + 1.F, fissure::shipZ}) &&
              fissure::sheltered({0.F, fissure::undertrussY + 1.F, -9.F}) &&
              fissure::sheltered({-36.F, fissure::dockY + 2.F, 76.F}) &&
              fissure::sheltered({188.F, fissure::midY + 2.F, 0.F}) &&
              fissure::sheltered({50.F, fissure::crownY + 2.F, -82.F}) &&
              !fissure::sheltered({0.F, fissure::crownY + 2.F, -82.F}) &&
              !fissure::sheltered({0.F, fissure::midY + 2.F, 0.F}) &&
              !fissure::sheltered({0.F, fissure::dockY + 2.F, 40.F}) &&
              !fissure::sheltered({-110.F, 7.F, 125.F}),
          "Fissure snowstorm interior shelter volumes");
    check(Match::next_map(Match::Map::fissure) == Match::Map::eden &&
              Match::next_map(Match::Map::eden) == Match::Map::olympus &&
              Match::next_map(Match::Map::olympus) == Match::Map::downtown &&
              Match::next_map(Match::Map::heavenfall) == Match::Map::heavenfall,
          "Domination rotation cycle");

    auto host =
        std::make_unique<BasinHost>("127.0.0.1", 0, HarborTime::day, true, Match::Map::fissure);
    auto &g = host->game_;
    auto &m = g.match_;
    auto &arena = host->arena_;
    const auto &physics = arena.physics();
    check(arena.fissure() && arena.domination() && m.map == Match::Map::fissure && !m.station() &&
              !m.deathmatch && m.active_seats() == Match::seats &&
              g.squad_.size() == Match::lastActor - Match::seats &&
              g.drones_.size() == Drone::downtownCount,
          "Fissure host initialization");

    // Loopback client admission and wire roundtrip for Map::fissure (index 4).
    BasinClient client(arena, host->invite());
    for (int n = 0; n < 240 && !client.ready(); ++n) {
        host->pump();
        client.poll();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    check(client.ready() && client.view.match().map == Match::Map::fissure &&
              Match::map_name(client.view.match().map) == "Fissure",
          "Fissure client snapshot replication");
    std::cout << "PASS Fissure rotation, host init, drone population and wire replication\n";

    // 2. Protected spawn sightlines & heavy Sledge walker clearance across A, B, C, D, E.
    check(physics.raycast({-270.F, fissure::midY + 2.F, 0.F}, {540.F, 0.F, 0.F}).has_value(),
          "cross-map spawn sightline exposed");
    const auto clear = [&](Vec3 a, Vec3 b, Chassis c = Chassis::heavy) {
        const auto &kit = frame(c);
        for (float y : {kit.radius + .15F, kit.height - kit.radius}) {
            const Vec3 lift{0.F, y, 0.F};
            if (auto hit = physics.sweep_sphere(a + lift, b + lift, kit.radius)) {
                std::cerr << "Fissure obstruction at " << hit->position.x << "," << hit->position.y
                          << "," << hit->position.z << "\n";
                throw std::runtime_error("Fissure heavy walker route blocked");
            }
        }
    };
    // A collision shell can surround a spawn without obstructing a lane.
    // Check every pilot and grunt pad for headroom and floor support.
    for (int id = 1; id <= Match::lastActor; ++id) {
        if (id > Match::seats && !Match::grunt(id))
            continue;
        const auto pad = g.home_pad(id);
        const auto &pilot = frame(Chassis::pilot);
        const auto floor = physics.raycast(pad, {0, -.35F, 0});
        check(floor && std::abs(floor->position.y - fissure::midY) < .02F, "unsupported spawn");
        if (physics.sweep_sphere(pad + Vec3{0, pilot.radius, 0},
                                 pad + Vec3{0, pilot.height - pilot.radius, 0}, pilot.radius)) {
            std::cerr << "Obstructed spawn " << id << " at " << pad.x << ", " << pad.z << "\n";
            throw std::runtime_error("obstructed Fissure spawn");
        }
    }
    // Crosshead bridge S-bends around both offset winch housings.
    clear({-110.F, fissure::midY, 9.F}, {-10.F, fissure::midY, 9.F});
    clear({-10.F, fissure::midY, 9.F}, {10.F, fissure::midY, -9.F});
    clear({10.F, fissure::midY, -9.F}, {110.F, fissure::midY, -9.F});
    // Crown summit & Tide Dock piers.
    clear({-76.F, fissure::crownY, -82.F}, {-34.F, fissure::crownY, -82.F});
    clear({34.F, fissure::crownY, -82.F}, {76.F, fissure::crownY, -82.F});
    clear({-76.F, fissure::dockY, 76.F}, {-12.F, fissure::dockY, 76.F});
    clear({12.F, fissure::dockY, 76.F}, {76.F, fissure::dockY, 76.F});
    // Petrel interior corridor and Falls Gallery for pilots.
    clear({-58.F, fissure::shipY, fissure::shipZ}, {58.F, fissure::shipY, fissure::shipZ},
          Chassis::pilot);
    clear({-88.F, fissure::fallsY, fissure::fallsZ}, {88.F, fissure::fallsY, fissure::fallsZ},
          Chassis::pilot);
    std::cout << "PASS Fissure Sledge lanes, Petrel interior and Falls Gallery\n";

    // Verify both representations. A headless server used to have plain
    // boxes behind the sculpted cliff and missing ship, gate and prop faces.
    {
        Arena local(Arena::Layout::fissure);
        check(!local.geometry().vertices.empty() && arena.geometry().vertices.empty(),
              "host should construct only the collision mesh");
        const auto wall = [&](Vec3 origin, Vec3 delta, const char *what) {
            const auto hit = physics.raycast(origin, delta);
            const auto localHit = local.physics().raycast(origin, delta);
            check(hit && localHit && length(hit->position - localHit->position) < .01F &&
                      physics.sweep_sphere(origin, origin + delta, .36F).has_value() &&
                      local.physics().sweep_sphere(origin, origin + delta, .36F).has_value(),
                  what);
        };
        wall({0, 138, -35}, {0, 0, -66}, "exposed headwall");
        wall({-88, 167.8F, -66}, {0, 0, -10}, "gallery back wall");
        wall({-17, 61.5F, -46}, {0, 0, 14}, "Petrel side armor");
        wall({10, 61.5F, -46}, {0, 0, -14}, "Petrel port armor");
        wall({188, 115.1F, 9}, {0, 0, -9}, "wing jig");
        wall({-168, 112.84F, -25}, {-12, 0, 0}, "Intake workbench");
        wall({26, 5.2F, 37}, {0, 0, 12}, "dock capstan");
        wall({-44.5F, 5.5F, 76}, {0, 0, -14}, "western cargo stack");
        wall({44.5F, 5.5F, 76}, {0, 0, -14}, "eastern cargo stack");
        wall({-208.2F, 115, 12}, {0, 0, 12}, "penstock support");
        wall({-247, 115, -14}, {0, 0, 18}, "spawn blast screen");
        wall({0, 6, 85}, {0, 0, -15}, "dock shutter");
        wall({-32, 115, 8}, {0, 0, -16}, "bridge winch");
        wall({-46, 221.5F, -82}, {0, 0, 19}, "snow trench");
        for (int x = -272; x <= 272; x += 8)
            for (int z = -126; z <= 174; z += 6) {
                const Vec3 eye{float(x), 440, float(z)}, down{0, -450, 0};
                const auto a = physics.raycast(eye, down), c = local.physics().raycast(eye, down);
                check(a && c && std::abs(a->position.y - c->position.y) < .02F,
                      "host and rendered arena disagree on surface");
            }
        std::cout << "PASS Fissure host/client surface grid and two-sided cover probes\n";
    }

    {
        Game walk(arena);
        const auto drive = [&](Vec3 start, float yaw, Chassis type, int ticks = 125) {
            walk.reset_player(type, start);
            walk.player_.yaw = walk.player_.hullYaw = yaw;
            Input in{};
            in.forward = 1;
            in.sprint = true;
            for (int t = 0; t < ticks; ++t)
                walk.step(in);
            return walk.player_.feet;
        };
        const float halfPi = std::numbers::pi_v<float> * .5F;
        for (auto type : {Chassis::pilot, Chassis::heavy}) {
            auto feet = drive({-258, 112.12F, 0}, halfPi, type);
            check(feet.x > -254 && feet.x < -249, "moved through west blast shield");
            feet = drive({258, 112.12F, 0}, -halfPi, type);
            check(feet.x < 254 && feet.x > 249, "moved through east blast shield");
            feet = drive({-254, 112.12F, 15}, halfPi, type);
            check(feet.x > -245 && feet.y > 111, "open spawn exit blocked");
        }
        auto feet = drive({-10, 58.12F, -46}, 0, Chassis::pilot);
        check(feet.z < -51 && feet.z > -54, "moved through Petrel armor");
        feet = drive({0, 4.12F, 85}, 0, Chassis::pilot);
        check(feet.z < 80 && feet.z > 77, "moved through dock door");
        for (float side : {-1.F, 1.F}) {
            feet = drive({side * 50, 102.12F, -15.55F}, side * halfPi, Chassis::pilot, 240);
            if (feet.y < 111.95F)
                std::cerr << "undertruss " << feet.x << " " << feet.y << " " << feet.z << "\n";
            check(feet.x * side >= 71.5F && feet.y >= 111.95F, "undertruss stair blocked");
            feet = drive({side * 28, -2.48F, 120}, 0, Chassis::pilot, 190);
            check(feet.z < 102 && feet.y >= 3.98F, "seaward stairs blocked");
            feet = drive({side * 42, -2.48F, 8}, std::numbers::pi_v<float>, Chassis::pilot, 190);
            check(feet.z > 26 && feet.y >= 3.98F, "inner stairs blocked");
        }
        clear({-85, 58, -46}, {85, 58, -46}, Chassis::pilot);
        std::cout << "PASS Fissure pilot and Sledge motor against walls, through exits and up "
                     "bridge and dock stairs\n";
    }

    // 3. Vertical capture isolation (3 m vertical bound around each flag floor).
    Player probe{};
    probe.chassis = Chassis::pilot;
    probe.armor = 100.F;
    probe.feet = {0.F, fissure::midY + .12F, 0.F};
    check(g.in_capture_ring(probe, 2), "C top deck capture");
    probe.feet = {0.F, fissure::undertrussY + .12F, -9.F};
    check(!g.in_capture_ring(probe, 2), "C undertruss must not capture");
    probe.feet = {0.F, fissure::shipY + .12F, fissure::shipZ};
    for (int k = 0; k < Match::flagCount; ++k)
        check(!g.in_capture_ring(probe, k), "Petrel must not capture any flag");
    probe.feet = {0.F, fissure::crownY + .12F, -82.F};
    check(g.in_capture_ring(probe, 1) && !g.in_capture_ring(probe, 2), "B Crown capture isolation");
    probe.feet = {0.F, fissure::dockY + .12F, 76.F};
    check(g.in_capture_ring(probe, 3) && !g.in_capture_ring(probe, 2),
          "D Tide Dock capture isolation");
    std::cout << "PASS Fissure vertical capture floor isolation\n";
    check_pilot_pads(g);

    // 4. Summit dive physics check at 60 Hz (normal run -> C deck; sprint -> clears C onto D
    // apron).
    for (float side : {-1.F, 1.F}) {
        Game sim(arena);
        // Normal run off each orange launch beam facing south (+Z, yaw = pi).
        sim.reset_player(Chassis::pilot, {side * fissure::diveX, fissure::crownY + .12F, -24.F});
        sim.player_.yaw = sim.player_.hullYaw = std::numbers::pi_v<float>;
        bool landedC = false;
        for (int t = 0; t < 360; ++t) {
            Input in{};
            in.forward = sim.player_.feet.y > fissure::crownY - 1.F ? 1.F : 0.F;
            sim.step(in);
            if (!sim.player_.airborne && sim.player_.feet.y < fissure::crownY - 20.F) {
                landedC = std::abs(sim.player_.feet.y - fissure::midY) < 2.F &&
                          sim.player_.feet.z >= -fissure::bridgeHalfZ &&
                          sim.player_.feet.z <= fissure::bridgeHalfZ;
                break;
            }
        }
        check(landedC, "normal run from Crown launch beam did not land on C bridge deck");

        sim.reset_player(Chassis::pilot, {side * fissure::diveX, fissure::crownY + .12F, -26.F});
        sim.player_.yaw = sim.player_.hullYaw = std::numbers::pi_v<float>;
        bool landedD = false;
        for (int t = 0; t < 480; ++t) {
            Input in{};
            if (sim.player_.feet.y > fissure::crownY - 1.F) {
                in.forward = 1.F;
                in.sprint = true;
            }
            sim.step(in);
            if (!sim.player_.airborne && sim.player_.feet.y < fissure::midY - 20.F) {
                landedD = std::abs(sim.player_.feet.y - fissure::dockY) < 2.F &&
                          sim.player_.feet.z >= fissure::apronMinZ - 2.F &&
                          sim.player_.feet.z <= fissure::apronMaxZ + 2.F;
                break;
            }
        }
        check(landedD, "sprint dive from Crown launch beam did not land on D catch apron");
    }
    std::cout << "PASS Fissure summit dives on both sides (run -> C, sprint -> D)\n";

    // 5. Occupied Sledge walker + pilot + grunt transport rides + death-in-motion cleanup.
    {
        m.stage = Match::Stage::live;
        // Align match clock right before Mid departure of the outer inclines (phase == dwell - 2).
        const int departElapsed = (fissure::Incline::cycle - fissure::Incline::phaseOffset +
                                   fissure::Incline::dwell - 2) %
                                  fissure::Incline::cycle;
        m.elapsed = departElapsed;
        // Test every segment, both directions and both walls, at motor
        // resolution. An endpoint-only check misses a trip through a roof.
        const auto ride = [&](int id, int car, int tick, int duration, auto path) {
            m.elapsed = tick;
            g.spawn_actor(id, Chassis::heavy, path(tick) + Vec3{0, .12F, 0});
            auto &slot = g.squad_.at(id);
            for (int t = 0; t <= duration; ++t) {
                m.elapsed = tick + t;
                g.exchange(slot);
                g.advance_player({});
                g.exchange(slot);
                const auto expected = path(m.elapsed);
                if (!slot.player.ridingLift || length(slot.player.feet - expected) > .3F) {
                    std::cerr << "Interrupted car " << car << " tick " << m.elapsed << " expected "
                              << expected.x << "," << expected.y << "," << expected.z << "\n";
                    throw std::runtime_error("unobstructed Fissure transport failed");
                }
            }
            ++m.elapsed;
            g.exchange(slot);
            g.advance_player({});
            g.exchange(slot);
            check(!slot.player.ridingLift &&
                      std::abs(slot.player.feet.y - path(m.elapsed).y) < .35F,
                  "failed to leave car on the destination floor");
        };
        for (int car = 0; car < 4; ++car)
            for (int leg : {0, fissure::Incline::leg})
                ride(5, car, departElapsed + 1 + leg, fissure::Incline::travel,
                     [&](int tick) { return fissure::Incline(tick, car).position(); });
        for (int car = 0; car < 2; ++car)
            for (int leg = 0; leg < fissure::Cage::legs; ++leg)
                ride(5, car + 4, fissure::Cage::dwell - 1 + leg * fissure::Cage::leg,
                     fissure::Cage::travel,
                     [&](int tick) { return fissure::Cage(tick, car).position(); });
        m.elapsed = departElapsed;
        g.spawn_actor(1, Chassis::heavy,
                      {-fissure::Incline::midX, fissure::midY + .12F, -fissure::Incline::midZ});
        g.spawn_actor(3, Chassis::pilot,
                      {-fissure::Incline::midX, fissure::midY + .12F, fissure::Incline::midZ});
        bool sledgeRode = false, pilotRode = false;
        for (int t = 0; t < fissure::Incline::travel + 16; ++t) {
            ++m.elapsed;
            for (int id : {1, 3}) {
                auto &slot = g.squad_.at(id);
                g.exchange(slot);
                g.advance_player({});
                g.exchange(slot);
            }
            sledgeRode |= g.squad_.at(1).player.ridingLift;
            pilotRode |= g.squad_.at(3).player.ridingLift;
        }
        check(sledgeRode && !g.squad_.at(1).player.ridingLift &&
                  std::abs(g.squad_.at(1).player.feet.y - fissure::crownY) < 2.5F,
              "occupied Sledge failed to ride incline to B Crown");
        check(pilotRode && !g.squad_.at(3).player.ridingLift &&
                  std::abs(g.squad_.at(3).player.feet.y - fissure::dockY) < 2.5F,
              "pilot failed to ride incline to D Tide Dock");

        m.elapsed = fissure::Cage::dwell - 2;
        const int gruntId = Match::parkedLast + 1;
        g.spawn_actor(gruntId, Chassis::pilot,
                      {-fissure::Cage::landingX, fissure::midY + .12F, fissure::Cage::towerZ});
        bool gruntRode = false;
        for (int t = 0; t < fissure::Cage::travel + 16; ++t) {
            ++m.elapsed;
            auto &slot = g.squad_.at(gruntId);
            g.exchange(slot);
            g.advance_player({});
            g.exchange(slot);
            gruntRode |= slot.player.ridingLift;
        }
        check(gruntRode && !g.squad_.at(gruntId).player.ridingLift &&
                  std::abs(g.squad_.at(gruntId).player.feet.y - fissure::fallsY) < 2.5F,
              "grunt failed to ride vertical cage to Falls Gallery");

        // Death in motion immediately releases ridingLift cleanly.
        m.elapsed = departElapsed;
        g.spawn_actor(1, Chassis::pilot,
                      {-fissure::Incline::midX, fissure::midY + .12F, -fissure::Incline::midZ});
        for (int t = 0; t < 10; ++t) {
            ++m.elapsed;
            auto &slot = g.squad_.at(1);
            g.exchange(slot);
            g.advance_player({});
            g.exchange(slot);
        }
        check(g.squad_.at(1).player.ridingLift, "pilot did not board before death test");
        g.squad_.at(1).player.armor = 0.F;
        g.step_control(1);
        check(!g.squad_.at(1).player.ridingLift && g.squad_.at(1).player.liftCar == -1,
              "death in motion left ridingLift stuck");
        std::cout << "PASS Fissure occupied Sledge incline, pilot incline, grunt cage and "
                     "death-in-motion\n";
    }

    // 6. Airspace, under-bridge Dart flight slot, Goliath orbit, open-sky drops & strikes.
    check(flight::clear_circle(arena, fissure::orbitCenter, flight::gunshipEntry),
          "Goliath channel orbit obstructed");
    check(!physics.sweep_sphere({-72.F, 89.F, 0.F}, {72.F, 89.F, 0.F}, 4.5F),
          "under-bridge Dart flight slot blocked");
    check(!physics.sweep_sphere({0.F, 89.F, -32.F}, {0.F, 89.F, 64.F}, 4.5F),
          "north-south flight pass under C blocked");

    {
        g.spawn_actor(5, Chassis::aircraft, {});
        auto &slot = g.squad_.at(5);
        g.exchange(slot);
        auto &pilot = g.player_;
        pilot.flight.position = {0, 89, 48};
        pilot.flight.velocity = {0, 0, -54};
        pilot.cruiseHeight = 89;
        for (int t = 0; t < 150 && pilot.flight.position.z > -28.F; ++t) {
            g.advance_player({.forward = 1});
            check(pilot.armor > 0 && std::abs(pilot.flight.position.y - 89.F) < .1F,
                  "Dart hit an overhead deck while flying under C");
        }
        check(pilot.flight.position.z <= -28.F, "Dart failed to cross under the bridge");
        g.exchange(slot);

        g.spawn_actor(5, Chassis::goliath, {});
        g.exchange(slot);
        for (int t = 0; t < 90; ++t) {
            ++m.elapsed;
            g.advance_player({});
            auto delta = pilot.flight.position - fissure::orbitCenter;
            check(std::abs(std::hypot(delta.x, delta.z) - flight::orbitRadius) < .1F,
                  "gunship left the fjord orbit");
        }
        g.exchange(slot);
    }

    // Open-sky Titan drops: accept Crown, C open deck, D open apron; reject C undertruss & Petrel
    // interior.
    Player caller{};
    caller.chassis = Chassis::pilot;
    caller.armor = 100.F;
    caller.pitch = -.45F;
    caller.yaw = 0.F;
    caller.feet = {-12.F, fissure::crownY + .12F, -72.F};
    check(g.drop_site(Chassis::heavy, caller).has_value(), "rejected legal Crown drop");
    caller.feet = {0.F, fissure::midY + .12F, 6.F};
    check(g.drop_site(Chassis::heavy, caller).has_value(), "rejected legal Crosshead drop");
    caller.feet = {0.F, fissure::dockY + .12F, 44.F};
    check(g.drop_site(Chassis::heavy, caller).has_value(), "rejected legal Tide Dock apron drop");
    caller.feet = {0.F, fissure::undertrussY + .12F, -9.F};
    check(!g.drop_site(Chassis::heavy, caller).has_value(), "accepted buried drop in C undertruss");
    caller.feet = {0.F, fissure::shipY + .12F, fissure::shipZ};
    check(!g.drop_site(Chassis::heavy, caller).has_value(), "accepted buried drop inside Petrel");

    const auto sCrown = g.strike_site(0.F, -82.F);
    const auto sBridge = g.strike_site(0.F, 0.F);
    const auto sDock = g.strike_site(0.F, 40.F);
    const auto sWater = g.strike_site(0.F, 160.F);
    check(sCrown && std::abs(sCrown->y - fissure::crownY) < 2.F, "strike missed Crown crest");
    check(sBridge && std::abs(sBridge->y - fissure::midY) < 2.F, "strike missed Crosshead deck");
    check(sDock && std::abs(sDock->y - fissure::dockY) < 2.F, "strike missed Tide Dock apron");
    check(!sWater.has_value(), "strike accepted open fjord water");
    std::cout << "PASS Fissure Goliath orbit, under-bridge flight, open-sky drops and strikes\n";

    // The middle west staging lane at B is inside basalt. Force the nearest
    // choice there and require a different, still-forward reinforcement.
    g.start_match();
    m.flags[1].owner = 0;
    m.flags[1].progress = Match::full;
    auto &reserve = g.squad_.at(Match::parkedLast + 57).player;
    reserve.armor = 0;
    for (int i = 0; i < 3200; ++i) {
        ++g.tick_;
        g.step_transports();
    }
    check(reserve.armor > 0 && std::abs(reserve.feet.y - fissure::crownY) < .3F &&
              std::abs(reserve.feet.x + 26.F) > 3.F,
          "Crown reinforcements failed to find a clear forward lane");

    g.start_match();
    for (int id = 1; id <= Match::seats; ++id)
        g.replace_seat(id, {});
    m.stage = Match::Stage::live;
    std::array<bool, Match::flagCount> reached{}, captured{};
    bool deployed = false;
    for (int t = 0; t < 90000 && !m.results(); ++t) {
        g.step_domination();
        for (int k = 0; k < Match::flagCount; ++k)
            captured[k] |= m.flags[k].owner >= 0;
        for (const auto &[id, slot] : g.squad_) {
            const auto &p = slot.player;
            if (p.armor <= 0)
                continue;
            check(birch::finite(p.feet) && p.feet.y > -4 && arena.inside(p.feet, -10.F),
                  "actor escaped Fissure bounds");
            if (id > Match::seats)
                continue;
            deployed |= p.chassis != Chassis::pilot;
            if (t < 3600 && !p.airborne && !p.ridingLift)
                for (int k = 0; k < Match::flagCount; ++k)
                    reached[k] |= g.in_capture_ring(p, k);
        }
    }
    for (int k = 0; k < Match::flagCount; ++k) {
        if (!reached[k] || !captured[k])
            throw std::runtime_error(std::string("missing Fissure approach or capture at ") +
                                     char('A' + k));
    }
    check(m.results() && deployed && m.winner >= 0, "incomplete Fissure round");
    std::cout << "PASS Fissure 16v16 bots reached and captured all five flags, final " << m.score[0]
              << "-" << m.score[1] << " after " << m.elapsed / 60 << " s\n";
    g.rotate_match();
    check(m.map == Match::Map::eden && g.mission().eden(), "Fissure replay destination");
}
