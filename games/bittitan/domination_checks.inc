void check_pilot_timing(Arena &arena) {
    Game sim(arena);
    sim.restart(Chassis::pilot);
    sim.match_ = {};
    sim.spawn_actor(1, Chassis::pilot, {-35, .12F, 0});
    sim.spawn_actor(2, Chassis::pilot, {-15, .12F, 0});
    sim.tick_ = 11; // Pilot 1 searches on this tick.
    for (int age = 0; age <= 90; ++age, ++sim.tick_) {
        const auto in = sim.bot_input(1);
        if (!in.focus || in.fire != ((age >= 42 && age < 57) || age == 90))
            throw std::runtime_error("pilot reaction or burst timing");
    }
    sim.spawn_actor(2, Chassis::pilot, {-15, .12F, 0});
    if (sim.bot_input(1).focus)
        throw std::runtime_error("new occupant inherited stale tracking");
    while ((sim.tick_ + 1) % 12)
        ++sim.tick_;
    const auto fresh = sim.bot_input(1);
    if (!fresh.focus || fresh.fire)
        throw std::runtime_error("new target skipped reaction delay");
    std::cout << "PASS AI pilot reaction, burst, pause and reacquisition\n";
}

void check_domination() {
    const auto check = [](bool ok, const char *what) {
        if (!ok)
            throw std::runtime_error(what);
    };
    Match::Flag f;
    for (int j = 0; j < 360; ++j)
        f.step(5, 0);
    check(f.owner == 0, "capture");
    f.step(10, 10);
    check(f.contested && f.progress == Match::full, "contest");
    for (int j = 0; j < 360; ++j)
        f.step(0, 10);
    check(f.owner == 1, "walker flip");
    BasinHost host("127.0.0.1", 0, HarborTime::day, true);
    check_pilot_timing(host.arena_);
    {
        // Isolate two actors on the park crossing. Tick 11 is a scheduled
        // search for both pilot 1 and grunt 25, who spawn facing east.
        Game sim(host.arena_);
        const auto duel = [&](int weapon, float distance, int id = 1,
                              Chassis type = Chassis::pilot) {
            sim.restart(Chassis::pilot);
            sim.match_ = {};
            sim.match_.roster[1].next.primary = weapon;
            sim.spawn_actor(id, type, {-35, .12F, 0});
            sim.spawn_actor(2, Chassis::pilot, {distance - 35, .12F, 0});
            sim.tick_ = 11;
        };
        for (const auto [id, type] : {std::pair{1, Chassis::pilot}, std::pair{25, Chassis::pilot},
                                      std::pair{1, Chassis::medium}}) {
            duel(0, -15, id, type);
            auto &bot = sim.squad_.at(id);
            check(!sim.bot_input(id).focus, "ground bot spotted a pilot behind it");
            check(bool(sim.hurt_member(bot, sim.squad_.at(2).entity, 1.F, 0, {-1, 0, 0})),
                  "missing hit from behind");
            bool returnedFire = false;
            for (int k = 0; k < 120 && !returnedFire; ++k, ++sim.tick_) {
                const auto in = sim.bot_input(id);
                if (in.focus)
                    check(-std::sin(bot.player.yaw) > .55F, "damage revealed an unseen pilot");
                returnedFire = in.fire;
                sim.exchange(bot);
                sim.advance_player(in);
                sim.exchange(bot);
            }
            check(returnedFire, "ground bot failed to turn and return fire");
        }
        for (const auto [weapon, range] :
             {std::pair{0, 55}, {1, 35}, {2, 80}, {3, 55}, {4, 65}, {heavyARSlot, 55}}) {
            duel(weapon, float(range + 1));
            check(!sim.bot_input(1).focus, "pilot acquired beyond primary range");
            duel(weapon, float(range - 1));
            check(sim.bot_input(1).focus, "pilot missed an in-range opponent");
            ++sim.tick_;
            sim.squad_.at(2).player.feet.x += 2;
            check(!sim.bot_input(1).focus, "pilot tracked beyond primary range");
        }
        duel(1, 100);
        sim.spawn_actor(2, Chassis::medium, {65, .12F, 0});
        check(sim.bot_input(1).weapon == 5, "SMG range restricted anti-Titan fire");
        duel(0, 25);
        auto &watch = sim.squad_.at(1).player;
        watch.yaw = flight::halfPi * .4F; // 54 degrees off target.
        check(sim.bot_input(1).focus, "target inside peripheral vision missed");
        ++sim.tick_;
        watch.yaw = flight::halfPi * .37F;
        check(!sim.bot_input(1).focus, "target outside peripheral vision tracked");
        // Move the sight line across the solid center of the park fountain.
        duel(0, 20);
        sim.squad_.at(1).player.feet = {-10, 0, 20};
        sim.squad_.at(2).player.feet = {10, 0, 20};
        check(sim.bot_input(1).focus, "clear sight beside fountain");
        ++sim.tick_;
        sim.squad_.at(2).player.feet.z = 28;
        check(!sim.bot_input(1).focus, "bot tracked through cover between searches");

        std::cout << "PASS ground vision, rear hits, cover and primary ranges\n";

        // Replay first shots with identical aim phases. Hold the shooter still
        // and move the victim with the pilot motor. Count actual damage, including
        // a sniper round's travel beyond the first 60 metres.
        // A scoped shot at 70 m lands only a few times in 48 attempts.
        // Sample more of the slow aim cycle before comparing the two rates.
        const auto firstHits = [&](int weapon, float distance, bool strafe, int trials = 48) {
            int hits = 0;
            const int delay = weapon == 2 ? 60 : 42;
            for (int trial = 0; trial < trials; ++trial) {
                duel(weapon, distance);
                sim.tick_ += 12 * trial;
                auto &bot = sim.squad_.at(1);
                auto &victim = sim.squad_.at(2);
                for (int age = 0; age <= delay + 2; ++age, ++sim.tick_) {
                    sim.age_effects();
                    auto in = sim.bot_input(1);
                    if (age <= delay)
                        check(in.focus && in.fire == (age == delay), "first shot timing");
                    in.forward = in.right = 0;
                    in.jump = false;
                    sim.exchange(bot);
                    sim.advance_player(in);
                    sim.exchange(bot);
                    sim.exchange(victim);
                    sim.advance_player({.right = strafe ? (trial % 2 ? -1.F : 1.F) : 0.F});
                    sim.exchange(victim);
                    sim.exchange(bot);
                    sim.perform_attacks(in);
                    sim.exchange(bot);
                    sim.advance_rounds();
                    if (victim.player.armor < frame(Chassis::pilot).armor) {
                        ++hits;
                        break;
                    }
                }
            }
            return hits;
        };
        check(firstHits(0, 10, false) >= 40, "ineffective close-range pilot");
        for (const auto [weapon, range] : {std::pair{0, 35.F}, {2, 70.F}}) {
            const int trials = weapon == 2 ? 480 : 48;
            const int still = firstHits(weapon, range, false, trials);
            const int moving = firstHits(weapon, range, true, trials);
            std::cout << "Pilot " << pilot_gun(weapon).shot.name << " at " << range
                      << " m: " << still << "/" << trials << " stationary, " << moving << "/"
                      << trials << " strafing\n";
            check(moving < still && (weapon != 2 || still < trials), "pilot tracking too precise");
        }

        duel(0, 20, 1, Chassis::medium);
        sim.spawn_actor(2, Chassis::medium, {-15, .12F, 0});
        auto &orion = sim.squad_.at(1).player;
        orion.shields.charge -= 400;
        auto order = sim.bot_input(1);
        check(order.ability[0] && order.ability[2] && !order.ability[1],
              "Orion bot missed salvo and lance");
        orion.cooldown[1] = orion.cooldown[3] = 360;
        orion.salvoTicks = 12;
        check(!sim.bot_input(1).ability[1], "Orion bot interrupted its own salvo");
        orion.salvoTicks = 0;
        check(sim.bot_input(1).ability[1], "Orion bot failed to refresh both powers");
        orion.coreCharge = Player::coreCapacity;
        orion.critical = 120;
        order = sim.bot_input(1);
        check(order.core && order.fire && !order.ability[1] && !order.eject,
              "critical bot did not switch to its weapon Core");
        orion.critical = 104;
        check(sim.bot_input(1).eject, "bot missed emergency ejection");

        duel(0, 20, 1, Chassis::lynx);
        sim.spawn_actor(2, Chassis::medium, {-15, .12F, 0});
        auto &lynx = sim.squad_.at(1).player;
        lynx.coreCharge = Player::coreCapacity;
        sim.squad_.at(2).player.cloakTicks = 90;
        order = sim.bot_input(1);
        check(!order.focus && !order.core && order.ability[1],
              "bot saw cloaked contact before scanning");
        lynx.scanTicks = 120;
        check(sim.bot_input(1).core, "bot ignored scanned Titan");
        lynx.targeting = true;
        ++sim.tick_;
        order = sim.bot_input(1);
        check(order.confirmStrike && !order.fire && order.strikeX == -15 && order.strikeZ == 0,
              "bot failed to confirm mortar coordinates");
        lynx.scanTicks = 0;
        check(sim.bot_input(1).cancelStrike, "bot retained a vanished strike target");
        for (auto type : {Chassis::aircraft, Chassis::goliath}) {
            duel(0, 20, 1, type);
            sim.squad_.at(1).player.warning = 2;
            check(sim.bot_input(1).flare, "aircraft bot failed to flare");
        }
        std::cout << "PASS bot abilities, critical Core, scanned strikes and flares\n";
    }
    auto &g = host.game_;
    std::vector<std::unique_ptr<BasinClient>> clients;
    for (int id = 0; id < 12; ++id) {
        clients.emplace_back(std::make_unique<BasinClient>(host.arena_, host.invite()));
        for (int k = 0; k < 120 && !clients.back()->ready(); ++k) {
            host.pump();
            for (auto &c : clients)
                c->poll();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        check(clients.back()->ready(), "client admission");
        Input i;
        i.loadout = 78;
        clients.back()->send(i);
        for (int k = 0; k < 12; ++k) {
            host.pump();
            for (auto &c : clients)
                c->poll();
        }
    }
    check(host.online() == 12 && host.lobby_.start && g.match_.elapsed > 0, "late joins");
    for (const auto &client : clients) {
        const auto &air = client->view.drones();
        check(air.size() == Drone::downtownCount &&
                  std::ranges::count(air, true, &Drone::hornet) == Drone::hornets,
              "missing Downtown air patrols on join");
        for (const auto &d : air)
            check(g.entities_.alive(d.id) && host.arena_.inside(d.position, d.radius()) &&
                      d.position.y <= d.ceiling(),
                  "Downtown drone outside flight bounds");
    }
    const auto initialAir = clients.front()->view.drones();
    auto &s = g.match_.roster[1];
    auto &slot = g.squad_.at(1);
    check(s.current.primary == 7 && slot.player.selected == 7, "loadout");
    const auto prior = clients[0]->grant_->controlGeneration;
    clients[0]->socket_.disconnect();
    for (int k = 0; k < 100 && clients[0]->grant_->controlGeneration == prior; ++k) {
        host.pump();
        for (auto &c : clients)
            c->poll();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    check(clients[0]->grant_->controlGeneration > prior && host.online() == 12,
          "resume pilot seat");
    // Five friendly grunts count as four against a single hostile pilot.
    for (int id : {25, 27, 29, 31, 33, 2})
        g.squad_.at(id).player.feet = Match::flag(1);
    g.capture_flags();
    check(g.match_.flags[1].progress == -1, "grunt capture cap");
    for (int id : {25, 27, 29, 31, 33, 2})
        g.squad_.at(id).player.feet = g.squad_.at(id).motor->position();
    g.match_.flags[1] = {};
    auto &ally = g.squad_.at(3);
    const auto hp = ally.player.armor;
    g.exchange(slot);
    g.hit_player(ally, 999, ShotKind::rocket, true);
    g.exchange(slot);
    check(ally.player.armor == hp && !s.meter && !ally.player.incoming.front().tick,
          "friendly fire or false damage direction");
    // Observe a real sentry over several changes of post, without nearby enemies.
    g.spawn_actor(25, Chassis::pilot, Match::flag(0) + Vec3{0, .12F, 0});
    const auto &guard = g.squad_.at(25).player;
    for (int k = 0; k < 360; ++k) {
        g.step_domination();
        check(length(guard.feet - Match::flag(0)) < 12.F, "sentry abandoned its point");
    }
    check(guard.stride > 10 && !g.relay_.remaining, "idle sentry or hidden Harbor relay");
    g.grant_points(1, 0, 5);
    g.grant_points(1, 2, 5);
    g.grant_points(1, 4, 10);
    check(s.meter == 20, "Titan points");
    slot.input.loadout = 15;
    g.step_domination();
    check(s.current.primary == 7 && s.next.primary == 1, "deferred loadout");
    slot.deployment = int(Chassis::medium);
    g.step_domination();
    check(s.drop == 150 && !s.meter, "drop");
    for (int k = 0; k < 150; ++k)
        g.step_domination();
    check(g.squad_.contains(13), "land");
    check(slot.motor->teleport(s.landing + Vec3{0, 0, 4}), "move");
    slot.player.feet = slot.motor->position();
    for (int k = 0; k < 48; ++k) {
        slot.input.interact = true;
        g.step_domination();
    }
    check(slot.player.chassis == Chassis::medium, "boarding");
    check(g.dismount(1, false), "park");
    g.grant_points(1, 0, 10);
    check(!s.meter, "parked meter");
    g.squad_.at(13).player.cooldown[0] = 10;
    g.step_domination();
    check(g.squad_.at(13).player.cooldown[0] == 9, "parked cooldown");
    g.board(1);
    auto enemy = g.squad_.at(2).entity;
    check(bool(g.hurt_member(slot, enemy, 3000)) && slot.player.critical == 180, "emergency");
    slot.input.eject = true;
    g.step_domination();
    check(slot.player.chassis == Chassis::pilot && !s.owns(), "eject");
    for (int id : {1, 3}) {
        g.match_.roster[id].meter = 20;
        g.squad_.at(id).deployment = int(Chassis::goliath);
    }
    g.step_domination();
    check(slot.player.orbit && g.match_.roster[3].meter == 20, "orbit cap");
    // Launch the opponent half a circuit later, when a fixed entry point
    // would put both gunships on top of each other.
    for (int k = 0; k < 1508; ++k)
        g.step_domination();
    auto &second = g.squad_.at(2);
    g.match_.roster[2].meter = 20;
    second.deployment = int(Chassis::goliath);
    g.step_domination();
    const auto separation = length(slot.player.feet - second.player.feet);
    check(second.player.orbit && std::abs(separation - 2 * flight::orbitRadius) < .01F,
          "late Goliath must enter opposite its opponent");
    for (auto *ship : {&slot, &second}) {
        ship->input = {.pitchDelta = -ship->player.pitch, .fire = true, .weapon = 2, .track = true};
    }
    g.step_domination();
    check(slot.player.tracking == 2 && second.player.tracking == 2, "mutual Goliath tracking");
    for (int k = 0; k < 60; ++k)
        g.step_domination();
    for (auto *ship : {&slot, &second}) {
        const auto &p = ship->player;
        check(p.armor == frame(p.chassis).shield && !p.shields.charge && !p.critical && p.orbit,
              "both shielded Goliaths must survive a direct Colossus hit");
        check(p.incoming.front().visible(g.tick()) &&
                  dot(p.incoming.front().direction, normalized(Vec3{-p.feet.x, 0, -p.feet.z})) >
                      .97F,
              "gunship damage direction");
        ship->input = {.fire = true, .weapon = 1};
    }
    g.step_domination();
    for (int k = 0; k < 105; ++k)
        g.step_domination();
    check(slot.player.lastDamage == gunship_gun(1).damage &&
              second.player.lastDamage == gunship_gun(1).damage,
          "Hammer tracking after switching guns");
    for (int k = 0; k < 12; ++k) {
        slot.input = second.input = {.fire = true, .weapon = 0};
        g.step_domination();
    }
    slot.input = second.input = {};
    for (int k = 0; k < 20; ++k)
        g.step_domination();
    check(slot.player.lastDamage == gunship_gun(0).damage &&
              second.player.lastDamage == gunship_gun(0).damage,
          "Rattler tracking after spin-up");
    const int reload = slot.player.colossusCooldown;
    for (int k = 1; k < reload; ++k)
        g.step_domination();
    check(!second.player.shields.charge, "early shield recharge");
    slot.input = {.fire = true, .weapon = 2};
    for (int k = 0; k < 60 && !second.player.critical; ++k)
        g.step_domination();
    check(second.player.critical == 180, "shieldless aircraft must enter emergency");
    std::cout << "PASS staggered Goliath launches, mutual hits and shieldless emergency\n";
    for (int k = 0; k < 181; ++k)
        g.step_domination();
    check(second.player.armor <= 0 && g.match_.roster[2].respawn == 300, "emergency timeout");
    // Check the settled optics independently of the focus transition.
    slot.player.focus.reset(true);
    for (int gun = 0; gun < 3; ++gun) {
        slot.input = {.focus = true, .weapon = gun};
        g.step_domination();
        g.exchange(slot);
        const float rad = std::numbers::pi_v<float> / 360.F;
        const float zoom = std::tan((g.viewFov - 1) * rad) / std::tan(g.camera().fov_deg * rad);
        g.exchange(slot);
        check(std::abs(zoom - (6 - 2 * gun)) < .01F, "Goliath magnification");
    }
    const auto deaths = s.deaths;
    for (int k = 0; k < 47; ++k) {
        slot.input = {.interact = true};
        g.step_domination();
    }
    check(slot.player.orbit && s.board == 47, "premature Goliath exit");
    slot.input = {};
    g.step_domination();
    check(!s.board, "Goliath exit not cancelled");
    for (int k = 0; k < 48; ++k) {
        slot.input = {.interact = true};
        g.step_domination();
    }
    check(slot.player.chassis == Chassis::pilot && slot.player.armor > 0 && !s.owns() &&
              s.deaths == deaths && g.match_.available(0),
          "Goliath exit must return a live pilot and release the team slot");
    for (int id = 4; id <= 12; ++id) {
        auto &seat = g.match_.roster[id];
        seat.vehicle = Chassis::heavy;
        seat.landing = Vec3{float(id * 10), 0, 0};
        g.spawn_actor(id + 12, seat.vehicle, seat.landing);
    }
    for (int k = 0; k < 20; ++k) {
        host.pump();
        for (auto &c : clients)
            c->poll();
    }
    check(clients[0]->view.allies().size() == 36 && clients[0]->publicBytes <= 4096, "roster wire");
    const auto &air = clients[0]->view.drones();
    check(air.size() == initialAir.size() &&
              length(air.front().position - initialAir.front().position) > 20 &&
              length(air.back().position - initialAir.back().position) > 20,
          "stationary or missing multiplayer patrols");
    std::cout << "PASS sentry patrol, " << air.size() << " moving Downtown drones, "
              << clients[0]->publicBytes << " public bytes with parked walkers\n";
    clients.pop_back();
    for (int k = 0; k < 620; ++k) {
        host.pump();
        for (auto &c : clients)
            c->poll();
    }
    check(host.online() == 11 && !g.match_.roster[12].human, "bot return");
    // Exercise the complete local match without waiting on a wall clock.
    for (int id = 2; id <= 12; ++id)
        g.replace_seat(id, {});
    g.start_match();
    bool captured = false, deployed = false;
    int firstHit = 0;
    for (int k = 0; k < 72000 && !g.match_.intermission; ++k) {
        // Sprint down the boulevard toward B until the first hit, then let
        // the bots play out the round. The local seat keeps its human input.
        auto &local = g.squad_.at(1);
        if (!firstHit)
            local.input = {.forward = 1.F, .sprint = true};
        g.step_domination();
        if (!firstHit && local.player.lastDamage) {
            firstHit = g.match_.elapsed;
            local.input = {};
        }
        if (k % 120 == 0) {
            for (int id = 2; id <= Match::seats; ++id) {
                captured |= g.match_.roster[id].captures > 0;
                deployed |= g.squad_.at(id).player.chassis != Chassis::pilot;
            }
            auto data = host.snapshot(host.sessions_.begin()->second.id);
            clients[0]->apply(data);
        }
    }
    check(firstHit && captured && deployed, "missing bot combat, capture or deployment");
    std::cout << "PASS approach to B, first damage at tick " << firstHit
              << ", bot captures and vehicle deployment\n";
    check(g.match_.winner >= 0, "AI match did not finish");
    std::cout << "PASS 12 clients, resume, vehicle transfers, bot fill, final " << g.match_.score[0]
              << "-" << g.match_.score[1] << " after " << g.match_.elapsed / 60 << " s. Snapshot "
              << clients[0]->publicBytes << " + " << clients[0]->privateBytes << " bytes\n";
    for (int k = 0; k < 600; ++k)
        g.step_domination();
    check(!g.match_.score[0] && !g.match_.elapsed && g.match_.winner < 0, "rematch");
    check(g.drones_.size() == Drone::downtownCount && g.entities_.alive(g.drones_.back().id),
          "missing drone population after rematch");

    // No opponent is in acquisition range at spawn. React to the shot itself.
    auto &patrol = g.squad_.at(25);
    check(bool(g.hurt_member(patrol, g.squad_.at(2).entity, 1.F, 0, {0, 0, 1})),
          "grunt took no damage");
    for (int k = 0; k < 24; ++k)
        g.step_domination();
    check(-std::cos(patrol.player.yaw) > .95F, "grunt ignored fire from the side");
    auto &locust = g.drones_.back();
    const auto old = locust.id;
    auto &shooter = g.squad_.at(1);
    g.exchange(shooter);
    g.damage(locust, locust.max_health());
    g.exchange(shooter);
    check(!g.entities_.alive(old) && g.drones_[locust.slot - 1].scatterTicks &&
              !shooter.player.points && !g.match_.roster[1].meter,
          "Downtown drone destruction, scatter or scoring");
    locust.respawnTick = g.tick_;
    for (int k = 0; k < 1800 && locust.id == old; ++k)
        g.step_domination();
    check(locust.id != old && g.entities_.alive(locust.id), "missing Downtown drone respawn");
}
