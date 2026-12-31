void check_pilot_pads(Game &game) {
    const auto &m = game.match_;
    for (int id : {1, 2}) {
        for (int location = 0; location < Match::flagCount; ++location) {
            const auto pad = game.pilot_pad(id, location);
            Player pilot{};
            pilot.chassis = Chassis::pilot;
            pilot.armor = 100;
            pilot.feet = pad.value_or(Vec3{});
            if (!pad || !game.in_capture_ring(pilot, location))
                throw std::runtime_error(std::string(Match::map_name(m.map)) +
                                         " invalid pilot spawn at " + char('A' + location));
        }
    }
    std::cout << "PASS both teams have pilot pads on all five capture floors in "
              << Match::map_name(m.map) << '\n';
}

void check_spawn_selection(Game &sim) {
    const auto check = [](bool ok, const char *what) {
        if (!ok)
            throw std::runtime_error(what);
    };
    sim.start_match();
    auto &m = sim.match_;
    m.stage = Match::Stage::live;
    auto &flag = m.flags[3];
    for (int side : {0, 1}) {
        for (int owner : {-1, 0, 1})
            for (int lead : {-1, 0, 1}) {
                flag = {.owner = owner, .contested = true, .airLead = lead};
                check(m.can_spawn(side + 1, 3) == (owner == side && lead == side) &&
                          m.can_spawn(side + 1, Match::home),
                      "ground and air eligibility matrix");
            }
    }
    flag = {.owner = 0, .progress = 200, .contested = true, .airLead = 0};
    for (int id : {1, 3}) {
        sim.replace_seat(id, "Pilot", Loadout{});
        sim.squad_.at(id).player.armor = 0;
        sim.step_control(id);
        auto &seat = m.roster[id];
        seat.respawn = 0;
        seat.spawn.location = 3;
    }
    sim.advance_spawns();
    auto &one = m.roster[1].spawn;
    auto &three = m.roster[3].spawn;
    check(one.descent && three.descent, "contested flag did not start both approaches");
    flag.airLead = -1;
    sim.advance_spawns();
    check(one.location == -1 && three.location == -1 && !one.descent && !m.roster[1].respawn,
          "air tie failed to cancel or reset timer");
    flag.airLead = 0;
    one.location = 3;
    sim.advance_spawns();
    flag.owner = -1;
    sim.advance_spawns();
    check(one.location == -1, "neutralization did not cancel the descent");
    flag.owner = 0;
    one.location = 3;
    sim.advance_spawns();
    check(one.descent, "blocked-pad setup");
    // Incoming Titans cover the deck between confirmation and arrival.
    for (int j = 0; j < 8; ++j) {
        auto &drop = m.roster[5 + j];
        const float angle = j * flight::halfPi * .5F;
        drop.landing = m.flag_pos(3) + Vec3{6 * std::cos(angle), 0, 6 * std::sin(angle)};
        drop.drop = 10;
    }
    one.descent = 1;
    sim.advance_spawns();
    check(one.pending() && one.location == -1 && !one.descent && !m.roster[1].respawn,
          "blocked deck bypassed selection or restarted the clock");
    for (int j = 0; j < 8; ++j)
        m.roster[5 + j].drop = 0;
    one.location = three.location = 3;
    sim.advance_spawns();
    three.feet = one.feet; // Force the same desired pad on the last tick.
    for (int n = 0; n < Match::descentTicks; ++n)
        sim.advance_spawns();
    const auto &a = sim.squad_.at(1).player;
    const auto &b = sim.squad_.at(3).player;
    check(sim.in_capture_ring(a, 3) && sim.in_capture_ring(b, 3) &&
              length(a.feet - b.feet) > 1.F && !one.pending() && !three.pending(),
          "overlapping or wrong-floor Downtown D arrivals");
    sim.replace_seat(5, "Joining");
    auto &joining = m.roster[5];
    joining.ready = true;
    joining.spawn.kind = Match::Spawn::Kind::joining;
    joining.spawn.location = Match::home;
    sim.advance_spawns();
    const auto bot = sim.squad_.at(5).entity;
    m.score = {Match::target, 0};
    m.score_tick();
    sim.advance_spawns();
    check(m.results() && !joining.participated && !joining.spawn.descent &&
              joining.spawn.location == -1 && sim.squad_.at(5).entity == bot,
          "round end handed off a pending seat");
    std::cout << "PASS ownership, air, contest, blocked and simultaneous deck arrivals, "
                 "round-end cancellation\n";
}

#include "hero_checks.inc"

void check_pilot_timing(Arena &arena) {
    check_heroes(arena);
    {
        Game reserve(arena);
        reserve.restart(Chassis::pilot);
        auto &m = reserve.match_;
        m = {};
        m.stage = Match::Stage::live;
        const auto feet = m.flag_pos(2);
        reserve.spawn_actor(21, Chassis::pilot, feet);
        auto order = [&] {
            (void)reserve.bot_input(21);
            return reserve.bots_[21].plan.objective;
        };
        if (order() != 2)
            throw std::runtime_error("reserve lost center lane");
        m.flags[1].owner = 0;
        m.flags[1].contested = true;
        m.elapsed = 119;
        if (order() != 2)
            throw std::runtime_error("reserve abandoned its commitment");
        ++m.elapsed;
        if (order() != 1)
            throw std::runtime_error("reserve missed threatened flag");
        m.flags[1] = {.owner = 0, .progress = Match::full};
        if (order() != 2)
            throw std::runtime_error("reserve did not release secure flag");
        m.flags[2] = m.flags[1];
        m.flags[1] = {};
        reserve.suggest_objectives({m.round, m.elapsed, {3, 1}});
        if (order() != 3)
            throw std::runtime_error("team priority did not break tie");
        m.elapsed += 300;
        if (reserve.pilotAdvice_.flag(m, 0) != -1)
            throw std::runtime_error("expired pilot advice");
        reserve.suggest_objectives({m.round + 1, m.elapsed, {3, 1}});
        if (reserve.pilotAdvice_.flag(m, 0) != -1)
            throw std::runtime_error("wrong round pilot advice");
        reserve.spawn_actor(21, Chassis::pilot, feet);
        m.deathmatch = true;
        if (order() != -1)
            throw std::runtime_error("reserve order survived respawn or entered deathmatch");
        std::cout << "PASS reserve commitment, defense, reassignment and advice expiry\n";
    }
    Game sim(arena);
    sim.restart(Chassis::pilot);
    sim.match_ = {};
    // Keep the 20 m sightline on the station floor, clear of the west glass lift.
    const float x = arena.downtown() ? Match::flag(2).x : -25.F;
    const float y = arena.ground(x, 0.F) + .12F;
    sim.spawn_actor(1, Chassis::pilot, {x - 10, y, 0});
    sim.spawn_actor(2, Chassis::pilot, {x + 10, y, 0});
    sim.tick_ = 11; // Pilot 1 searches on this tick.
    for (int age = 0; age <= 90; ++age, ++sim.tick_) {
        const auto in = sim.bot_input(1);
        if (!in.focus || in.fire != ((age >= 42 && age < 57) || age == 90))
            throw std::runtime_error("pilot reaction or burst timing");
    }
    sim.spawn_actor(2, Chassis::pilot, {x + 10, y, 0});
    if (sim.bot_input(1).focus)
        throw std::runtime_error("new occupant inherited stale tracking");
    while ((sim.tick_ + 1) % 12)
        ++sim.tick_;
    const auto fresh = sim.bot_input(1);
    if (!fresh.focus || fresh.fire)
        throw std::runtime_error("new target skipped reaction delay");
    std::cout << "PASS AI pilot reaction, burst, pause and reacquisition\n";

    if (!arena.downtown())
        return;
    const auto check = [](bool ok, const char *what) {
        if (!ok)
            throw std::runtime_error(what);
    };
    constexpr float laneZ = Match::spacing;

    // The center subway pillar blocks an east-west sightline at Z=0.
    const auto subway = [&](bool hit) {
        sim.restart(Chassis::pilot);
        sim.match_ = {};
        sim.spawn_actor(1, Chassis::pilot, {-3, -5.88F, 2.4F});
        sim.spawn_actor(2, Chassis::pilot, {6, -5.88F, 2.4F});
        sim.tick_ = 11;
        check(sim.bot_input(1).focus, "missing clear subway contact");
        if (hit)
            check(bool(sim.hurt_member(sim.squad_.at(1), sim.squad_.at(2).entity, 1.F)),
                  "missing subway hit");
    };
    subway(false);
    for (int age = 1; age < 180; ++age) {
        sim.tick_ = 11 + age;
        sim.squad_.at(2).player.feet.z = age < 90 ? -4.F : -6.F;
        const auto in = sim.bot_input(1);
        check(!in.focus && !in.fire && !in.sprint && std::abs(in.yawDelta) < .01F,
              "pilot forgot the corner or followed a hidden shooter");
    }
    ++sim.tick_;
    check(sim.bot_input(1).sprint, "expired sighting still held up the objective");
    subway(true);
    sim.squad_.at(2).player.feet.z = -4.F;
    ++sim.tick_;
    check(!sim.bot_input(1).focus, "pillar failed to break lock");
    sim.squad_.at(2).player.feet.z = 2.4F;
    sim.tick_ = 71;
    for (int age = 0; age < 54; ++age, ++sim.tick_) {
        const auto in = sim.bot_input(1);
        check(in.focus && !in.fire, "re-peek skipped close reaction time");
    }
    sim.spawn_actor(2, Chassis::pilot, {6, -5.88F, -4.F});
    check(!sim.bot_input(1).focus && !sim.bots_[1].target.actor,
          "sighting passed to a replacement pilot");

    subway(true);
    auto &defender = sim.squad_.at(1);
    for (int t = 0; t < 75; ++t, ++sim.tick_) {
        const auto in = sim.bot_input(1);
        check(!in.sprint && !in.jump, "pilot rushed out of cover");
        sim.exchange(defender);
        sim.advance_player(in);
        sim.exchange(defender);
    }
    const auto eye = defender.player.feet + Vec3{0, 1.5F, 0};
    const auto shot = sim.squad_.at(2).player.feet + Vec3{0, 1.5F, 0};
    check(defender.player.feet.x < -3 && arena.physics().raycast(eye, shot - eye) &&
              !sim.bot_input(1).focus,
          "pilot failed to break sight behind the subway pillar");
    std::cout << "PASS pilot cover, last sighting, expiry, replacement and re-peek\n";

    // An eastbound pilot can see a westbound shot miss on the open boulevard.
    // A muzzle flash facing across the street should not interrupt the order.
    sim.restart(Chassis::pilot);
    sim.match_ = {};
    sim.spawn_actor(3, Chassis::pilot, {-35, .12F, laneZ});
    sim.spawn_actor(2, Chassis::pilot, {-10, .12F, laneZ});
    sim.tick_ = 9;
    auto &gunner = sim.squad_.at(2);
    auto &runner = sim.squad_.at(3);
    gunner.player.yaw = 0;
    gunner.player.muzzleFlash = 2;
    check(sim.bot_input(3).forward > .5F, "unrelated burst stopped the advance");
    gunner.player.yaw = -flight::halfPi + .08F;
    sim.exchange(gunner);
    sim.perform_attacks({.fire = true});
    sim.exchange(gunner);
    sim.advance_rounds();
    check(gunner.player.muzzleFlash && runner.player.armor == 100, "expected a visible miss");
    for (int t = 0; t < 22; ++t) {
        ++sim.tick_;
        const auto in = sim.bot_input(3);
        sim.exchange(runner);
        sim.advance_player(in);
        sim.exchange(runner);
        sim.exchange(gunner);
        sim.advance_player({});
        sim.exchange(gunner);
    }
    check(runner.player.feet.x < -35.25F && std::abs(runner.player.feet.z - laneZ) > 1.F,
          "pilot ran into a visible burst or abandoned its sidestep");
    std::cout << "PASS pilot reacts to a visible miss and ignores unrelated fire\n";

    // Two AR pilots cover the same 8 m crossing. Hold their feet still to isolate
    // reaction, tracking and burst timing. Resolve real shots against the motor.
    constexpr int trials = 48;
    for (bool strafe : {false, true}) {
        int alive90 = 0, alive120 = 0, alive180 = 0;
        for (int trial = 0; trial < trials; ++trial) {
            sim.restart(Chassis::pilot);
            sim.match_ = {};
            sim.spawn_actor(1, Chassis::pilot, {-35, .12F, laneZ - 1.5F});
            sim.spawn_actor(3, Chassis::pilot, {-35, .12F, laneZ + 1.5F});
            sim.spawn_actor(2, Chassis::pilot, {-27, .12F, laneZ});
            sim.tick_ = 9 + 12 * trial;
            const auto &victim = sim.squad_.at(2).player;
            for (int t = 0; t < 180 && victim.armor > 0; ++t, ++sim.tick_) {
                sim.age_effects();
                for (int id : {1, 2, 3}) {
                    auto &slot = sim.squad_.at(id);
                    auto &in = slot.input;
                    if (id == 2) {
                        // Vary the turn relative to the shooters' first bursts.
                        const int leg = (t + trial * 7) / 32;
                        in.right = !strafe ? 0.F : leg % 2 ? 1.F : -1.F;
                    } else {
                        in = sim.bot_input(id);
                        in.forward = in.right = 0;
                        in.jump = false;
                    }
                    sim.exchange(slot);
                    sim.advance_player(in);
                    sim.exchange(slot);
                }
                for (int id : {1, 3}) {
                    auto &bot = sim.squad_.at(id);
                    sim.exchange(bot);
                    sim.perform_attacks(bot.input);
                    sim.exchange(bot);
                }
                sim.advance_rounds();
                if (t == 89 && victim.armor > 0)
                    ++alive90;
                if (t == 119 && victim.armor > 0)
                    ++alive120;
            }
            alive180 += victim.armor > 0;
        }
        std::cout << "Two AR pilots at 8 m, " << (strafe ? "strafing" : "stationary")
                  << " target alive at 1.5/2/3 s " << alive90 << "/" << alive120 << "/" << alive180
                  << " of " << trials << '\n';
        if (strafe)
            check(alive120 >= 32 && alive180 >= 12, "no time to dodge two close pilots");
        else
            check(alive90 >= 12 && alive180 <= 6, "close pair too lethal or ineffective");
    }

    sim.restart(Chassis::pilot);
    sim.match_ = {};
    sim.match_.roster[1].next.primary = railDmrSlot;
    sim.spawn_actor(1, Chassis::pilot, {-35, .12F, laneZ});
    sim.spawn_actor(2, Chassis::pilot, {-25, .12F, laneZ});
    for (int t = 0; t <= 18; ++t) {
        sim.tick_ = 11 + t;
        sim.age_effects();
        auto &shooter = sim.squad_.at(1);
        shooter.cues = {};
        sim.exchange(shooter);
        sim.tick_abilities(sim.player_);
        if (!t) {
            const auto aim = sim.squad_.at(2).player.feet + Vec3{0, 1.2F, 0} - sim.camera().eye;
            sim.player_.yaw = std::atan2(aim.x, -aim.z);
            sim.player_.pitch = std::atan2(aim.y, std::hypot(aim.x, aim.z));
        }
        sim.perform_attacks({.fire = t == 0 || t == 14});
        check(sim.player_.ammo == (t < 18 ? 11 : 10), "rail follow-up timing");
        sim.exchange(shooter);
        sim.advance_rounds();
        if (t < 18)
            check(sim.squad_.at(2).player.armor == 40, "rail damage or early follow-up");
    }
    check(sim.squad_.at(2).player.killWeapon == WeaponId::dmr &&
              sim.match_.roster[1].kills == 1, "rail follow-up or kill credit");
    std::cout << "PASS Rail DMR 60 damage and buffered second shot at 300 ms\n";

    for (int id : {2, Match::parkedLast + 2}) {
        sim.restart(Chassis::pilot);
        sim.match_ = {};
        sim.spawn_actor(1, Chassis::pilot, {-35, .12F, laneZ});
        sim.spawn_actor(id, Chassis::pilot, {-25, .12F, laneZ});
        auto &target = sim.squad_.at(id);
        auto &attacker = sim.squad_.at(1);
        const auto cast = [&](float height, float side) {
            const auto at = target.player.feet + Vec3{0, height, side};
            return sim.trace(at - Vec3{5, 0, 0}, at + Vec3{1, 0, 0}, false, 0, attacker.entity);
        };
        const auto chest = cast(1.2F, 0), helmet = cast(1.58F, 0);
        check(chest.entity == target.entity && helmet.entity == target.entity &&
                  chest.region == 0 && helmet.region != 0 && !cast(1.58F, .28F).entity,
              "infantry head, chest or empty shoulder space");
        const float startHealth = target.player.armor;
        sim.exchange(attacker);
        for (auto hit : {chest, helmet}) {
            ++sim.tick_;
            Tracer roundHit{hit.point - Vec3{5, 0, 0}, hit.point, {}, 0};
            roundHit.payload = pilot_gun(0).shot;
            roundHit.previous = hit.point;
            sim.impact(roundHit, hit);
            check(sim.player().hits.kinds.front() == (hit.region ? HitKind::headshot : HitKind::normal),
                  "infantry hit feedback region");
            check(startHealth - target.player.armor == (hit.region ? 56.25F : 25.F),
                  "AR body or 1.25x headshot damage");
        }
        sim.exchange(attacker);
    }
    std::cout << "PASS pilot and grunt headshots, body damage and helmet width\n";

    // Shoot the same standing pilot from the flat boulevard, with no intervening tick.
    {
        sim.restart(Chassis::light);
        sim.match_ = {};
        sim.spawn_actor(1, Chassis::light, {-35, .12F, laneZ});
        sim.spawn_actor(2, Chassis::medium, {-25, .12F, laneZ});
        auto &vector = sim.squad_.at(1);
        const auto &target = sim.squad_.at(2).player;
        const float before = target.armor;
        sim.exchange(vector);
        const auto aim = target.feet + Vec3{0, frame(target.chassis).height * .5F, 0} - sim.camera().eye;
        sim.player_.yaw = std::atan2(aim.x, -aim.z);
        sim.player_.pitch = std::atan2(aim.y, std::hypot(aim.x, aim.z));
        Input blast;
        blast.ability[0] = true;
        sim.perform_attacks(blast);
        sim.exchange(vector);
        sim.advance_rounds();
        check(sim.tracers_.size() == 12 && before - target.armor == 600.F,
              "Vector Shotgun Blast at 10 m");
    }
    const auto buckshot = [&](float meters, float aimHeight, float offset = 0.F) {
        sim.restart(Chassis::pilot);
        sim.match_ = {};
        sim.match_.roster[1].next.primary = model2097Slot;
        sim.spawn_actor(1, Chassis::pilot, {-35, .12F, laneZ});
        sim.spawn_actor(2, Chassis::pilot, {meters - 35, .12F, laneZ});
        sim.tick_ = 11;
        auto &shooter = sim.squad_.at(1);
        const auto &target = sim.squad_.at(2).player;
        sim.exchange(shooter);
        const auto aim = target.feet + Vec3{0, aimHeight, offset} - sim.camera().eye;
        sim.player_.yaw = std::atan2(aim.x, -aim.z);
        sim.player_.pitch = std::atan2(aim.y, std::hypot(aim.x, aim.z));
        sim.perform_attacks({.fire = true});
        sim.exchange(shooter);
        sim.advance_rounds();
        check(shooter.player.ammo == 5 && sim.tracers_.size() == scatterPellets &&
                  std::abs(shooter.player.hits.damages.front() - (100.F - target.armor)) < .001F,
              "Model 2097 shell or hit aggregation");
        return target.armor;
    };
    // Center the whole pellet pattern between the legs and the helmet at 10 m.
    constexpr float chest = 1.08F;
    for (float meters : {1.F, 3.F, 5.F, 7.F, 8.F, 10.F}) {
        check(buckshot(meters, chest) == 0 && sim.match_.roster[1].kills == 1 &&
                  sim.match_.roster[1].points == 5 &&
                  sim.squad_.at(2).player.killWeapon == WeaponId::model2097,
              "Model 2097 chest kill or attribution through 10 m");
    }
    check(buckshot(10.01F, chest) == 0 && sim.match_.roster[1].kills == 1,
          "Model 2097 damage just beyond 10 m");
    check(buckshot(3.F, .35F) > 0, "Model 2097 leg hit was lethal");
    for (float side : {-1.F, 1.F}) {
        check(buckshot(10.F, chest, side * .14F) == 0, "Model 2097 off-center chest hit");
        check(buckshot(10.01F, chest, side * .14F) == 0, "Model 2097 off-center hit beyond 10 m");
        // Probe the outer part of the 32 cm pattern beyond the padded torso.
        const float graze = buckshot(10.F, chest, side * .52F);
        check(graze > 0 && graze < 100, "Model 2097 edge of pattern");
        const float edge = buckshot(10.F, chest, side * .64F);
        check(edge > graze && edge < 100.F, "Model 2097 outer pellet");
        check(buckshot(10.F, chest, side * .8F) == 100, "Model 2097 miss");
    }
    std::cout
        << "PASS Model 2097 centered and offset chest kills through 10.01 m, "
           "legs, grazes and misses\n";

    sim.restart(Chassis::pilot);
    sim.match_ = {};
    sim.spawn_actor(1, Chassis::pilot, {-35, .12F, laneZ});
    sim.spawn_actor(2, Chassis::pilot, {-25, .12F, laneZ});
    sim.tick_ = 11;
    sim.spawn_actor(3, Chassis::medium, {-25, .12F, laneZ + 4});
    sim.spawn_actor(4, Chassis::medium, {-25, .12F, laneZ - 4});
    auto &empPilot = sim.squad_.at(1);
    auto &foe = sim.squad_.at(4).player;
    foe.dome = 200;
    const float shield = foe.shields.charge;
    const float hull = foe.armor - shield;
    sim.match_.roster[1].current.ordnance = Loadout::empSlot;
    sim.exchange(empPilot);
    sim.perform_attacks({.grenade = true});
    for (int t = 0; t < throwDuration - throwRelease; ++t)
        sim.perform_attacks({.grenadeHeld = true});
    sim.exchange(empPilot);
    check(sim.projectiles_.size() == 1 && sim.projectiles_.front().effect == ShotKind::pilotEmp &&
              empPilot.player.cooldown[1] == 720, "EMP release or shared recharge");
    auto &pulse = sim.projectiles_.front();
    pulse.position = {-23, .55F, laneZ};
    pulse.velocity = {0, -12, 0};
    for (int t = 0; t < 5; ++t)
        sim.update_projectiles();
    check(sim.projectiles_.empty() && foe.empSlow == 180 &&
              shield == 1000.F && foe.shields.charge == 0.F &&
              foe.armor - foe.shields.charge == hull &&
              !sim.squad_.at(3).player.empSlow && sim.squad_.at(2).player.armor == 100 &&
              std::ranges::count(sim.bursts_, Contact::empPulse, &Burst::contact) == 1 &&
              std::ranges::find(sim.bursts_, Contact::empPulse, &Burst::contact)->radius == 20.F,
          "EMP first impact, shield drain, slow, friendly or infantry immunity");
    sim.exchange(empPilot);
    const auto middle = foe.feet + Vec3{0, frame(foe.chassis).height * .5F, 0};
    foe.empSlow = 0;
    sim.emp_impact(middle + Vec3{20.01F, 0, 0}, empGrenade, {});
    check(!foe.empSlow, "EMP beyond radius");
    sim.emp_impact(middle + Vec3{20.F, 0, 0}, empGrenade, {});
    check(foe.empSlow == 180 && foe.armor - foe.shields.charge == hull, "EMP radius or hull spill");
    const auto below = foe.feet - Vec3{0, 2, 0};
    check(bool(arena.physics().raycast(middle, below - middle)), "missing EMP cover fixture");
    foe.empSlow = 0;
    sim.emp_impact(below, empGrenade, {});
    check(foe.empSlow == 180, "solid cover stopped the EMP");
    sim.exchange(empPilot);
    sim.spawn_actor(6, Chassis::aircraft, {-23, 40, laneZ});
    auto &jet = sim.squad_.at(6);
    sim.exchange(empPilot);
    sim.emp_impact(jet.player.flight.position, empGrenade, jet.entity);
    sim.exchange(empPilot);
    check(jet.player.empSlow == 180, "EMP aircraft stall");
    sim.exchange(jet);
    const auto stalled = sim.player_.flight.position;
    for (int n = 0; n < 180; ++n) {
        ++sim.tick_;
        sim.advance_player({.forward = 1.F});
        check(sim.player_.empSlow == 179 - n, "EMP recovery timer");
    }
    check(sim.player_.flight.position == stalled && sim.player_.flight.velocity == Vec3{},
          "stalled aircraft moved");
    ++sim.tick_;
    sim.advance_player({.forward = 1.F});
    check(sim.player_.flight.position != stalled, "aircraft did not recover from EMP");
    sim.exchange(jet);
    std::cout << "PASS pilot EMP impact, range, immunity, shields and recharge\n";

    sim.restart(Chassis::pilot);
    sim.match_ = {};
    sim.spawn_actor(1, Chassis::pilot, {-45, .12F, laneZ});
    sim.spawn_actor(2, Chassis::pilot, {-25, .12F, laneZ});
    sim.tick_ = 11;
    auto &thrower = sim.squad_.at(1);
    const auto ammo = thrower.player.ammo;
    sim.exchange(thrower);
    sim.perform_attacks({.grenade = true});
    for (int n = 1; n < throwDuration - throwRelease; ++n)
        sim.perform_attacks({});
    check(sim.projectiles_.empty() && sim.player_.throwTicks == throwRelease + 1,
          "frag left hand before release");
    sim.perform_attacks({});
    sim.exchange(thrower);
    check(sim.projectiles_.size() == 1 && thrower.player.ammo == ammo &&
              thrower.player.cooldown[1] == pilotGrenade.cooldownTicks,
          "grenade charge or weapon magazine");
    const auto initial = sim.projectiles_.front().velocity.y;
    sim.update_projectiles();
    check(!sim.projectiles_.empty() && sim.projectiles_.front().velocity.y < initial,
          "grenade did not arc");
    auto &round = sim.projectiles_.front();
    check(std::abs(length(round.velocity) - 64.F) < .8F &&
              round.damage == 440.F && round.radius == 20.F &&
              round.life == fragFuseTicks - (throwDuration - throwRelease) - 1, "frag launch");
    round.position = {-23, .55F, laneZ};
    round.velocity = {0, -12, 0};
    round.life = 25;
    for (int n = 0; n < 4; ++n)
        sim.update_projectiles();
    check(!sim.projectiles_.empty() && round.velocity.y > 0 && round.life == 21,
          "grenade failed to bounce");
    for (int n = 0; n < 20; ++n)
        sim.update_projectiles();
    check(sim.squad_.at(2).player.armor == 100, "early detonation");
    sim.update_projectiles();
    const auto &target = sim.squad_.at(2).player;
    check(sim.projectiles_.empty() && target.armor <= 0 &&
              target.killWeapon == WeaponId::frag && thrower.player.armor == 100 &&
              std::ranges::any_of(sim.bursts_, [](const Burst &b) {
                  return std::abs(b.radius - 9.8F) < .001F;
              }),
          "grenade fuse or kill attribution");
    sim.exchange(thrower);
    for (int n = 0; n < throwRelease; ++n)
        sim.perform_attacks({});
    sim.exchange(thrower);
    for (int n = 1; n < pilotGrenade.cooldownTicks; ++n)
        sim.tick_abilities(thrower.player);
    check(thrower.player.cooldown[1] == 1, "early grenade recharge");
    sim.tick_abilities(thrower.player);
    sim.exchange(thrower);
    sim.perform_attacks({.grenade = true, .grenadeHeld = true});
    for (int n = 1; n < 60; ++n)
        sim.perform_attacks({.grenadeHeld = true});
    check(sim.projectiles_.empty() && sim.player_.throwTicks == throwReady, "cooking threw early");
    for (int n = 0; n < throwReady - throwRelease; ++n)
        sim.perform_attacks({});
    sim.exchange(thrower);
    check(sim.projectiles_.size() == 1 && sim.projectiles_.front().life == fragFuseTicks - 60 - (throwReady - throwRelease - 1),
          "grenade recharge or remaining fuse");

    sim.spawn_actor(2, Chassis::pilot, {-25, .12F, laneZ});
    const auto &victim = sim.squad_.at(2);
    const auto point = victim.player.feet +
                       Vec3{17.5F + frame(Chassis::pilot).radius,
                            victim.motor->height() * .5F, 0};
    sim.spawn_actor(3, Chassis::pilot, {-22, .12F, laneZ + 1});
    sim.spawn_actor(4, Chassis::medium, {-22, .12F, laneZ - 3});
    const auto armor = sim.squad_.at(4).player.armor;
    sim.exchange(sim.squad_.at(1));
    sim.splash(point, pilotGrenade);
    sim.exchange(sim.squad_.at(1));
    check(std::abs(sim.squad_.at(2).player.armor - 45.F) < .01F &&
              sim.squad_.at(3).player.armor == 100 && sim.squad_.at(4).player.armor == armor,
          "grenade falloff, ally or Titan damage");
    sim.restart(Chassis::pilot);
    sim.match_ = {};
    sim.spawn_actor(1, Chassis::pilot, {-35, .12F, laneZ});
    sim.tick_ = 11;
    auto &pilot = sim.squad_.at(1);
    sim.exchange(pilot);
    sim.perform_attacks({.smoke = true});
    for (int n = 0; n < throwDuration; ++n)
        sim.perform_attacks({});
    sim.exchange(pilot);
    for (int n = 0; n < smokeFuseTicks; ++n)
        sim.update_projectiles();
    check(sim.effects_.size() == 1 && sim.effects_.front().kind == FieldKind::smoke &&
              sim.projectiles_.empty() && pilot.player.armor == 100 && !sim.fieldReservations_,
          "smoke deployment");
    sim.tick_ += 60;
    const auto cloud = sim.effects_.front().point + Vec3{0, 3.2F, 0};
    check(smokeDuration == 1200 && sim.smoke_obscures(cloud - Vec3{10, 0, 9.99F}, {20, 0, 0}) &&
              !sim.smoke_obscures(cloud - Vec3{10, 0, 10.01F}, {20, 0, 0}), "smoke sightline");
    sim.tick_ += smokeDuration - 60;
    sim.update_fields();
    check(sim.effects_.empty(), "smoke expiry");
    pilot.player.cooldown[1] = 0;
    sim.exchange(pilot);
    for (int n = 0; n < fragFuseTicks; ++n)
        sim.perform_attacks({.grenade = n == 0, .grenadeHeld = true});
    sim.exchange(pilot);
    sim.update_projectiles();
    check(pilot.player.armor <= 0 && sim.projectiles_.empty(), "overcooked frag");
    std::cout << "PASS grenade cooking, bounce, kill attribution, recharge, falloff, exclusions and smoke\n";
    for (bool respawn : {false, true}) {
        sim.restart(Chassis::pilot);
        sim.match_ = {};
        sim.match_.roster[1].next.ordnance = Loadout::stickySlot;
        sim.spawn_actor(1, Chassis::pilot, {-35, .12F, laneZ});
        sim.spawn_actor(2, Chassis::pilot, {-10, .12F, laneZ});
        sim.tick_ = 11;
        auto &owner = sim.squad_.at(1);
        auto &carrier = sim.squad_.at(2);
        sim.exchange(owner);
        sim.player_.yaw = flight::halfPi;
        sim.player_.pitch = -.032F;
        for (int n = 0; n <= throwDuration - throwRelease; ++n)
            sim.perform_attacks({.grenade = n == 0, .grenadeHeld = true});
        sim.exchange(owner);
        check(sim.projectiles_.size() == 1 && owner.player.cooldown[1] == 720 &&
                  !owner.player.fragFuse && sim.projectiles_.front().life == 120,
              "sticky release, fuse or cooldown");
        for (int n = 0; n < 30; ++n)
            sim.update_projectiles();
        auto &charge = sim.projectiles_.at(0);
        check(charge.effect == ShotKind::sticky && charge.target == carrier.entity &&
                  charge.velocity == Vec3{} && carrier.player.armor == 100,
              "sticky grenade did not attach to pilot");
        const auto contact = charge.position;
        carrier.player.feet.x += 2.F;
        sim.entities_.setPosition(carrier.entity, carrier.player.feet);
        sim.update_projectiles();
        check(length(charge.position - contact - Vec3{2, 0, 0}) < .001F,
              "sticky grenade lost moving pilot");
        const auto last = charge.position;
        if (respawn)
            sim.spawn_actor(2, Chassis::pilot, {25, .12F, laneZ});
        for (int n = 31; n < 119; ++n)
            sim.update_projectiles();
        check(charge.life == 1 && charge.position == last && carrier.player.armor == 100 &&
                  (!respawn || !charge.target.generation), "sticky fuse or replacement target");
        sim.update_projectiles();
        check(sim.projectiles_.empty() && owner.player.armor == 100 &&
                  (respawn ? carrier.player.armor == 100
                           : carrier.player.armor == 0 && carrier.player.killWeapon == WeaponId::sticky),
              "sticky detonation or kill attribution");
    }
    std::cout << "PASS sticky grenade attachment, movement, fuse, respawn and kill attribution\n";
    if (arena.downtown()) {
        sim.start_match();
        auto &wing = sim.drones_.front();
        auto &ally = sim.drones_[Drone::hornets];
        ally.position = wing.position;
        const float allyHealth = ally.health;
        sim.exchange(sim.squad_.at(2));
        sim.emp_impact(wing.position, empGrenade, {});
        sim.exchange(sim.squad_.at(2));
        check(wing.health == 0 && allyHealth > 0 && ally.health == allyHealth,
              "pilot EMP enemy and friendly drones");
        std::cout << "PASS pilot EMP destroys only enemy drones\n";
        check_spawn_selection(sim);
    }
}

void check_grunt_lift(Arena &arena) {
    using namespace city_layout;
    Game sim(arena);
    constexpr int first = Match::parkedLast + 31;
    sim.packs_[6].goal = 3;
    sim.packs_[6].elevator = -1;
    for (int j = 0; j < 5; ++j)
        sim.spawn_actor(first + 2 * j, Chassis::pilot,
                        {-35.F, lobby + .12F, canalZ + float(j - 2)});
    std::array<bool, 5> arrived{};
    for (int tick = 1; tick <= 1200; ++tick) {
        sim.tick_ = sim.match_.elapsed = tick;
        for (int j = 0; j < 5; ++j) {
            const int id = first + 2 * j;
            auto &rider = sim.squad_.at(id);
            const auto input = sim.bot_input(id);
            sim.exchange(rider);
            sim.advance_player(input);
            sim.exchange(rider);
            arrived[j] |= length(rider.player.feet - Match::flag(3)) < 12.F;
        }
    }
    for (int j = 0; j < 5; ++j) {
        const auto at = sim.squad_.at(first + 2 * j).player.feet;
        if (!arrived[j])
            throw std::runtime_error("D squad stalled at " + std::to_string(at.x) + ", " +
                                     std::to_string(at.y) + ", " + std::to_string(at.z));
    }
    std::cout << "PASS five grunts approach the lift and reach the garden ring\n";
}

void check_eden() {
    const auto check = [](bool ok, const char *what) {
        if (!ok)
            throw std::runtime_error(what);
    };
    {
        auto host =
            std::make_unique<BasinHost>(HarborTime::day, nullptr, true, Match::Map::eden, true);
        auto &world = host->game_;
        auto &m = world.match_;
        const auto admit = [&](BasinClient &c, int id) {
            const auto token = host->issue_ticket(id, "Pilot" + std::to_string(id)).value();
            c.grant_ = host->admit(token, {}).grant.value();
            c.apply(host->snapshot(c.grant_->session));
        };
        BasinClient first(host->arena_);
        admit(first, 1);
        world.replace_seat(1, "Pilot1", Loadout{1, 5});
        m.stage = Match::Stage::live;
        check(m.featured && !m.deathmatch && m.map == Match::Map::eden, "wrong opening mode");
        check_pilot_pads(world);
        for (int i = 0; i < 3; ++i)
            m.flags[i].owner = 0;
        m.score_tick();
        world.grant_points(1, 2, 5);
        m.score_tick();
        check(m.score[0] == 6 && m.roster[1].points == 5, "kills affected Domination");
        m.score[0] = 599;
        m.score_tick();
        const auto advance = [&](bool tdm) {
            for (int i = 0; i < Match::lobbyTicks + Match::openingTicks; ++i)
                host->step_game();
            check(m.live() && m.deathmatch == tdm && !m.score[0] && !m.score[1] &&
                      m.map == Match::Map::eden,
                  "playlist rotation or reset");
            first.apply(host->snapshot(first.grant_->session));
            check(first.view.match().deathmatch == tdm, "mode replication");
        };
        advance(true);
        BasinClient late(host->arena_);
        admit(late, 2);
        check(late.view.match().deathmatch, "late join mode");
        check(!m.roster[2].spawn.pending() && !m.can_spawn(2, Match::home),
              "spawn picker leaked into Team Deathmatch");
        const auto previousFeed = m.feed.front().victim;
        world.grant_points(1, Match::parkedLast + 2, 1);
        check(m.feed.front().victim == previousFeed, "grunt death displaced kill feed");
        world.grant_points(1, Match::locustKill, 1);
        world.grant_points(1, Match::hornetKill, 2);
        world.grant_points(1, 2, 5);
        world.grant_points(1, 4, 10);
        check(m.score[0] == 19 && m.roster[1].meter == 19, "kill values or Titan meter");
        world.grant_points(1, 4, 5);
        check(m.score[0] == 24 && m.roster[1].meter == 20, "pilot bonus");
        world.replace_seat(2, "Pilot2", Loadout{1, 5});
        check(m.score[0] == 24, "seat replacement changed team score");
        {
            auto &shooter = world.squad_.at(2).player;
            const auto observe = [&](int ticks, int flash) {
                world.tick_ += ticks;
                shooter.muzzleFlash = flash;
                first.apply(host->snapshot(first.grant_->session));
                return first.view.allies().at(2);
            };
            const auto shot = observe(1, 5);
            check(shot.radarTicks == Player::radarLifetime && shot.radarOrigin == shot.feet,
                  "no radar contact from remote shot");
            shooter.feet.x += 1.F;
            const auto fading = observe(1, 4);
            check(fading.radarTicks == Player::radarLifetime - 1 &&
                      fading.radarOrigin == shot.feet && fading.feet != shot.feet,
                  "fading flash tracked the shooter or extended the ping");
            check(!observe(Player::radarLifetime - 1, 0).radarTicks, "stale radar contact");
        }
        m.score = {599, 599};
        world.grant_points(1, 2, 1);
        world.grant_points(2, 1, 1);
        m.score_tick();
        check(m.live(), "simultaneous tie ended Deathmatch");
        world.grant_points(2, 1, 10);
        m.score_tick();
        check(m.winner == 1 && m.score[1] == 610, "overtime win");
        host->step_game();
        for (auto *c : {&first, &late}) {
            c->apply(host->snapshot(c->grant_->session));
            check(c->view.match().winner == 1 && c->view.match().score == m.score,
                  "results disagree");
        }
        advance(false);
        for (float s : {-1.F, 1.F}) {
            Vec3 a{s * 60, 3, 0}, b{s * 72, 3, 0};
            check(!host->arena_.physics().raycast(a, b - a) && world.blocked_by_barrier(a, b, {}) &&
                      world.blocked_by_barrier(b, a, {}) &&
                      world.trace(a, b).status == birch::HitStatus::blocked &&
                      world.trace(b, a).status == birch::HitStatus::blocked,
                  "Garden curtain");
        }
        // Recreate a reinforcement directly under the sloped glass and the crown.
        for (float x : {0.F, 18.84F, -18.84F})
            world.spawn_actor(76, Chassis::pilot, {x, .12F, 1.93F});
        Player caller;
        caller.chassis = Chassis::heavy;
        caller.feet = {78, .12F, 0};
        const auto roof = world.strike_site(0, 0, &caller);
        caller.feet = {0, .12F, 0};
        const auto floor = world.strike_site(0, 0, &caller);
        check(roof && roof->y > 49 && !eden::garden(*roof) && floor && floor->y < .2F &&
                  eden::garden(*floor),
              "Garden targeting");
        check(eden::gravity({78, 0, 0}) == .8F && eden::gravity({0, 0, 0}) == 1 &&
                  eden::gravity({34, -12, 0}) == 1,
              "pressure gravity");
        for (auto site : eden::buildings) {
            Vec3 room{site.x, site.base, site.z};
            if (site.use == eden::Use::power) {
                check(eden::gravity(room) == .8F, "outdoor array pressure");
                room = {93, -18, 304};
            }
            check(eden::gravity(room) == 1, "building gravity");
        }
        check(eden::gravity(m.flag_pos(4)) == .8F, "docking apron pressure");
        check(eden::gravity({-68, 64.6F, -276}) == .8F && eden::gravity({-88, 65, -286}) == 1 &&
                  eden::gravity({288, 47, 93}) == .8F && eden::gravity({288, 47, 65}) == 1 &&
                  eden::gravity({-282, 49, -58}) == 1 && eden::gravity({-296, 49, -58}) == .8F,
              "pressure against sloped roofs");
        check(host->arena_.ground(236, 28) == 28 && host->arena_.ground(236, 87) == 28 &&
                  host->arena_.ground(221, 23) < 27,
              "transfer apron elevation");
        // Hold the strike on its original side and sample the victim anew for each dose.
        world.spawn_actor(2, Chassis::pilot, {64, .12F, 0});
        auto &shooter = world.squad_.at(1);
        auto &target = world.squad_.at(2).player;
        world.exchange(shooter);
        world.add_field(FieldKind::fallout, {69, .08F, 0});
        world.exchange(shooter);
        const auto field = world.effects_.back();
        const auto armor = target.armor;
        world.tick_ = field.start + 480;
        world.apply_field(field, field.point, 50, 0, WeaponId::tacticalNuke);
        world.tick_ += 60;
        world.apply_field(field, field.point, 50, 5, WeaponId::tacticalNuke);
        check(target.armor == armor, "blast or radiation passed the Garden curtain");
        target.feet = {72, .12F, 0};
        world.tick_ += 60;
        world.apply_field(field, field.point, 50, 5, WeaponId::tacticalNuke);
        check(target.armor < armor, "leaving the dome retained radiation immunity");
        // Exercise the real pilot motor on every front approach, including the hillside stairs.
        const auto cross = [&](Chassis kind, Vec3 from, Vec3 to, int ticks, int flag = -1) {
            world.spawn_actor(1, kind, from);
            auto &actor = world.squad_.at(1);
            const auto direction = normalized(Vec3{to.x - from.x, 0, to.z - from.z});
            actor.player.yaw = std::atan2(direction.x, -direction.z);
            for (int i = 0; i < ticks; ++i) {
                ++world.tick_;
                // Follow the road markings on the curved bridge and perimeter roads.
                auto ahead = actor.player.feet + direction * 7;
                if (from.x < -90 && to.x < -90 && std::abs(from.x - to.x) > 145)
                    ahead.z = from.z + eden::bridge_z(ahead.x);
                if (std::abs(from.x) == 352 && std::abs(from.z - to.z) == 288)
                    ahead.x = eden::flank_x(std::copysign(1.F, from.x), ahead.z);
                if (flag >= 0)
                    ahead = eden::route(actor.player.feet, flag, to);
                auto tangent = ahead - actor.player.feet;
                actor.player.yaw = std::atan2(tangent.x, -tangent.z);
                world.exchange(actor);
                world.advance_player({.forward = 1});
                world.exchange(actor);
                auto p = actor.player.feet;
                if ((flag >= 0 ? std::hypot(to.x - p.x, to.z - p.z) < 7
                               : dot(to - p, direction) <= 0) &&
                    std::abs(to.y - p.y) < 1)
                    return;
            }
            auto p = actor.player.feet;
            std::cerr << "Route " << from.x << "," << from.z << " stopped at " << p.x << "," << p.y
                      << "," << p.z << "\n";
            check(false, "blocked route");
        };
        for (auto site : eden::buildings) {
            float entry =
                site.z + site.d / 2 + 5 + std::ceil(eden::stair_rise(site.use) / .25F) * .46F;
            const float pavement = site.base - eden::stair_rise(site.use);
            cross(Chassis::pilot, {site.x, pavement + .12F, entry}, {site.x, site.base, site.z},
                  720);
            cross(Chassis::pilot, {site.x, site.base + .12F, site.z}, {site.x, pavement, entry},
                  720);
        }
        for (float s : {1.F, -1.F}) {
            for (auto kind : {Chassis::pilot, Chassis::heavy})
                cross(kind, {s * 75, .12F, 0}, {-s * 75, 0, 0}, 2900);
            cross(Chassis::pilot, {40, eden::grade(40, 252 * s) + .12F, 252 * s},
                  {40, eden::grade(40, -252 * s), -252 * s}, 8000);
            cross(Chassis::heavy, {s * 254, 28.12F, 0}, {s * 100, 0, 0}, 3000);
            for (float offset : {-8.F, 8.F})
                cross(Chassis::pilot, {s * 100, .12F, offset}, {s * 254, 28, offset}, 3000);
            cross(Chassis::pilot, {s * 352, 28.12F, 0},
                  {s * 352, eden::grade(352, s * 288), s * 288}, 4800);
        }
        // Each site has its own approach and a distinct accessible upper route.
        cross(Chassis::pilot, {-310, 28.12F, -65.8F}, {-310, 33, -78}, 500);
        cross(Chassis::pilot, {-62, 48.12F, -282}, {-62, 54, -267}, 500);
        cross(Chassis::pilot, {93, -17.88F, 313}, {93, -18, 295}, 500);
        cross(Chassis::pilot, {81.6F, -17.88F, 295}, {81.6F, -12, 309}, 500);
        cross(Chassis::pilot, {312, 28.12F, 57}, {312, 34, 42}, 500);
        cross(Chassis::heavy, {352, 28.12F, 65}, m.flag_pos(4), 2400);
        cross(Chassis::pilot, {-257, 28.12F, -46}, {-257, 38, -24}, 600);
        cross(Chassis::pilot, {-130, 6.12F, -42}, {-130, 20, -71}, 660);
        cross(Chassis::pilot, {-102, 24.12F, -127}, {-102, 34, -149}, 600);
        cross(Chassis::pilot, {108, .12F, -67}, {108, 15, 30}, 1350);
        cross(Chassis::pilot, {135, .12F, 27}, {135, 15, 58}, 700);
        // Drive the same steering targets as the bots, including both
        // turns between the shuttle apron and the central boulevard.
        for (int k : {0, 4}) {
            cross(Chassis::heavy, {0, .12F, 0}, m.flag_pos(k), 5600, k);
            cross(Chassis::pilot, m.flag_pos(k) + Vec3{0, .12F, 0}, m.flag_pos(2), 5600, 2);
        }
        for (int k : {1, 3})
            for (float side : {-1.F, 1.F})
                cross(Chassis::pilot, {side * 352, 28.12F, 0}, m.flag_pos(k), 8500, k);
        for (int k = 0; k < Match::flagCount; ++k) {
            world.spawn_actor(1, Chassis::pilot, m.flag_pos(k) + Vec3{0, .12F, 0});
            check(world.in_capture_ring(world.squad_.at(1).player, k), "capture at landmark");
        }
        cross(Chassis::pilot, {-87, 6.12F, -50}, {-87, 12, -65}, 480);
        cross(Chassis::pilot, {-91, 6.12F, -76}, {-91, 24, -124}, 1200);
        cross(Chassis::pilot, {-91, 24.12F, -124}, {-91, 6, -76}, 1200);
        for (int i = 0; i < 8; ++i) {
            Vec3 at{7.5F * i, 0, 5.F};
            const auto glass = host->arena_.physics().raycast({at.x, 100, at.z}, {0, -100, 0});
            check(glass && std::abs(eden::ceiling(at) - glass->position.y) < .04F &&
                      !eden::garden(glass->position + Vec3{0, .08F, 0}) &&
                      eden::garden(glass->position - Vec3{0, .4F, 0}),
                  "Garden pressure does not follow the roof");
        }
        // The old walking route used the covered terminal aisle. Both ropes
        // now need an open approach beside the shuttle, clear of its struts.
        world.start_match();
        m.flags[4].owner = 1;
        m.flags[4].progress = -Match::full;
        constexpr int relief = Match::parkedLast + 22;
        world.squad_.at(relief).player.armor = 0;
        for (int i = 0; i < 3200; ++i) {
            ++world.tick_;
            world.step_transports();
        }
        const auto pad = world.squad_.at(relief).player.feet;
        check(world.squad_.at(relief).player.armor > 0 && length(pad - m.flag_pos(4)) < 48.F &&
                  !host->arena_.physics().raycast(pad + Vec3{0, .5F, 0}, {0, 60, 0}),
              "terminal reinforcement apron");
        for (bool tdm : {false, true}) {
            world.start_match();
            world.replace_seat(1, {});
            world.replace_seat(2, {});
            m.stage = Match::Stage::live;
            m.deathmatch = tdm;
            bool center = false;
            for (int k = 0; k < 120000 && !m.results(); ++k) {
                try {
                    world.step_domination();
                } catch (const std::invalid_argument &) {
                    const auto &p = world.player_;
                    std::cerr << "Eden step " << k << " actor " << p.actor << " at " << p.feet.x
                              << "," << p.feet.y << "," << p.feet.z << " velocity " << p.velocity.x
                              << "," << p.velocity.y << "," << p.velocity.z << "\n";
                    throw;
                }
                for (const auto &[id, slot] : world.squad_) {
                    auto pos = slot.player.feet;
                    check(std::isfinite(pos.x + pos.y + pos.z) && pos.y > -85,
                          "invalid New Eden bot pose");
                    if (!Match::parked(int(id)) && world.in_capture_ring(slot.player, 2))
                        center = true;
                }
            }
            std::cout << "New Eden " << m.mode_name() << " after " << m.elapsed / 60 << " seconds "
                      << m.score[0] << "-" << m.score[1] << ", Garden visited " << center << "\n";
            check(center && m.results() && m.winner >= 0 && m.score[m.winner] >= Match::target,
                  "New Eden bot combat stalled");
            if (tdm)
                for (auto &f : m.flags)
                    check(f.owner < 0 && !f.progress, "Deathmatch captured a flag");
        }
        std::cout << "PASS featured room Domination, Team Deathmatch, Domination, late join, tie, "
                     "gates and targeting\n";
    }
}

void check_domination(bool capacityOnly) {
    const auto check = [](bool ok, const char *what) {
        if (!ok)
            throw std::runtime_error(what);
    };
    std::cout << std::unitbuf;
    {
        auto room =
            std::make_unique<BasinHost>(HarborTime::day, nullptr, true, Match::Map::olympus, true);
        auto &world = room->game_;
        auto &m = world.match_;
        BasinClient client(room->arena_);
        const auto token = room->issue_ticket(1, "OlympusPilot").value();
        client.grant_ = room->admit(token, {}).grant.value();
        world.replace_seat(1, "OlympusPilot", Loadout{1, 5});
        m.stage = Match::Stage::live;
        const auto refresh = [&] { client.apply(room->snapshot(client.grant_->session)); };
        refresh();
        check(m.featured && client.view.match().featured &&
                  client.view.match().map == Match::Map::olympus &&
                  client.view.match().upcoming_map() == Match::Map::olympus &&
                  client.view.player().feet.y > 1024.F &&
                  client.view.allies().at(4).feet.y > 1134.F,
              "Olympus high-altitude remote spawn");
        for (int id = 1; id <= Match::seats; ++id) {
            auto &slot = world.squad_.at(id);
            check(std::abs(slot.player.feet.y - world.home_pad(id).y) < .25F, "Olympus spawn pad");
            for (int other = 1; other < id; ++other)
                check(length(world.home_pad(id) - world.home_pad(other)) >= 2.F,
                      "overlapping Olympus pads");
        }
        for (int k = 0; k < Match::flagCount; ++k)
            world.spawn_actor(1 + 2 * k, Chassis::pilot, m.flag_pos(k) + Vec3{0, .12F, 0});
        world.spawn_actor(2, Chassis::pilot, m.flag_pos(0) + Vec3{0, .12F, 0});
        world.capture_flags();
        check(m.flags[0].contested && !m.flags[0].progress, "Olympus opposing pilots");
        world.spawn_actor(2, Chassis::pilot, world.home_pad(2));
        m.elapsed = 1;
        for (int i = 0; i < 360; ++i)
            world.capture_flags();
        m.score_tick();
        refresh();
        check(client.view.match().score[0] == 5 && client.view.match().flags[4].secure(0) &&
                  client.view.match().can_spawn(1, 4) && !client.view.match().can_spawn(2, 4),
              "Olympus flag scoring");
        m.score[0] = Match::target;
        m.score_tick();
        for (int n = 0; n < Match::lobbyTicks + Match::openingTicks; ++n)
            room->step_game();
        refresh();
        check(m.live() && m.deathmatch && client.view.match().map == Match::Map::olympus &&
                  client.view.match().deathmatch,
              "Olympus featured replay");
        for (int n = 0; n < 1200; ++n)
            room->step_game();
        refresh();
        check(m.score[0] + m.score[1] > 0, "Olympus bots never engaged");
        for (int id = 2; id <= Match::seats; ++id) {
            const auto ticket = room->issue_ticket(id, "Pilot" + std::to_string(id));
            check(ticket && room->admit(*ticket, {}).grant.has_value(), "Olympus admission");
        }
        refresh();
        check(!room->issue_ticket(Match::seats + 1, "Extra") &&
                  std::ranges::count(client.view.match().roster, true, &Match::Seat::human) == 32,
              "Olympus room capacity");
        std::cout
            << "PASS Olympus 24/7 spawns, five captures, scoring, altitude, combat and replay\n";
    }
    {
        // Exercise the dedicated ticket path without relying on a Discord service or wall time.
        const auto server = std::make_unique<BasinHost>(HarborTime::day, nullptr, true, Match::Map::downtown);
        auto &dedicated = *server;
        auto &game = dedicated.game_;
        auto &m = game.match_;
        check((m.map == Match::Map::downtown || m.map == Match::Map::eden) &&
                  !game.domArenas_[size_t(Match::Map::olympus)] &&
                  !game.domArenas_[size_t(Match::Map::mountain)],
              "regular Domination selected or preloaded a non-rotation map");
        std::array<BasinClient *, Match::seats + 1> viewers{};
        const auto join = [&](int id, BasinClient &c) {
            const std::string name = "Pilot000000000" + std::to_string(10 + id);
            const auto token = dedicated.issue_ticket(id, name).value();
            c.grant_ = dedicated.admit(token, {}).grant.value();
            viewers[id] = &c;
            c.apply(dedicated.snapshot(c.grant_->session));
        };
        const auto send = [&](BasinClient &c, int kit) {
            Input action;
            action.loadout = kit;
            action.forward = 1;
            action.fire = true;
            auto packet = c.prepare_input(action, -1);
            dedicated.input(c.grant_->session, packet.sequence, packet.payload);
        };
        const auto refresh = [&](BasinClient &c) {
            auto snapshot = dedicated.snapshot(c.grant_->session);
            check(snapshot.publicPayload.size() <= payloadLimit &&
                      snapshot.privatePayload.size() <= payloadLimit,
                  "Domination snapshot budget");
            c.apply(snapshot);
            return snapshot;
        };
        // Each view owns a full simulation, including all 32 passenger slots.
        const auto makeClient = [&] {
            return std::unique_ptr<BasinClient>(new BasinClient(dedicated.arena_));
        };
        const auto blueClient = makeClient();
        const auto redClient = makeClient();
        auto &blue = *blueClient;
        auto &red = *redClient;
        join(1, blue);
        send(blue, 33);
        dedicated.step_game();
        check(m.stage == Match::Stage::waiting, "invalid kit started the lobby");
        send(blue, 78);
        dedicated.step_game();
        check(m.online && m.remaining == 900 && !m.elapsed, "dedicated lobby start");
        const auto early = refresh(blue);
        for (int i = 0; i < 720; ++i)
            dedicated.step_game();
        join(2, red);
        check(red.view.match().remaining == 180 && red.view.match().local == 2,
              "late admission reset the clock");
        send(red, 15);
        for (int i = 0; i < 180; ++i)
            dedicated.step_game();
        check(m.opening() && m.remaining == 300, "opening deadline");
        const auto lateClient = makeClient();
        auto &late = *lateClient;
        join(3, late);
        check(late.view.match().opening(), "join during flyover");
        auto &pilot = game.squad_.at(1);
        const auto before = pilot.player.feet;
        const auto ammo = pilot.player.ammo;
        for (int i = 0; i < 300; ++i) {
            pilot.input.fire = true;
            pilot.input.forward = 1;
            pilot.deployment = int(Chassis::heavy);
            dedicated.step_game();
            check(!m.elapsed && !m.score[0] && !m.flags[0].progress && !pilot.input.fire &&
                      pilot.deployment < 0 && pilot.player.ammo == ammo &&
                      lengthSquared(pilot.player.feet - before) == 0,
                  "early gameplay");
        }
        refresh(blue);
        refresh(red);
        check(blue.view.match().live() && red.view.match().live() &&
                  blue.view.tick() == red.view.tick(),
              "clients gained control at different times");
        blue.apply(early);
        check(blue.view.match().live(), "old snapshot rewound the clock");
        send(blue, 15);
        dedicated.step_game();
        check(m.roster[1].current.primary == 1, "lobby consumed the spawn window");
        // Join a live round through the same grant, kit and input path as a remote client.
        const auto newcomerClient = makeClient();
        auto &newcomer = *newcomerClient;
        const auto covered = game.squad_.at(4).entity;
        join(4, newcomer);
        send(newcomer, 15);
        dedicated.step_game();
        refresh(newcomer);
        check(newcomer.view.match().choosing_spawn() && game.squad_.at(4).entity == covered,
              "live join created a temporary pilot");
        const auto choose = [&](int location) {
            auto packet = newcomer.prepare_input({.spawnChoice = location}, -1);
            dedicated.input(newcomer.grant_->session, packet.sequence, packet.payload);
        };
        choose(2);
        dedicated.step_game();
        check(m.roster[4].spawn.location == -1, "neutral spawn accepted");
        choose(Match::home);
        for (int n = 0; n < Match::descentTicks; ++n)
            dedicated.step_game();
        check(m.roster[4].spawn.descent == 1 && game.squad_.at(4).entity == covered,
              "joined before reaching first person");
        dedicated.step_game();
        refresh(newcomer);
        refresh(blue);
        const auto &arrived = game.squad_.at(4);
        check(!newcomer.view.match().choosing_spawn() && arrived.entity != covered &&
                  arrived.player.selected == 1 && length(arrived.player.feet - game.home_pad(4)) < 1 &&
                  length(blue.view.allies().at(4).feet - newcomer.view.player().feet) < .15F,
              "live join handoff or remote pilot mismatch");
        std::cout << "PASS live spawn reservation, neutral rejection and single handoff\n";
        std::vector<std::unique_ptr<BasinClient>> arrivals;
        for (int id = 5; id <= Match::seats; ++id) {
            auto &arriving = *arrivals.emplace_back(makeClient());
            join(id, arriving);
            check(arriving.view.match().live(), "late join rewound live play");
        }
        check(!dedicated.issue_ticket(Match::seats + 1, "Extra"), "overbooked a full room");
        for (int id = 1; id <= Match::seats; ++id) {
            game.squad_.at(id).player.hook.active = 1;
            // Packet stress only. No second motor can occupy the pilot's exact position.
            auto &parked = game.squad_[id + Match::seats].player;
            parked.chassis = Chassis::medium;
            parked.armor = frame(parked.chassis).armor;
            parked.shields.charge = frame(parked.chassis).shield;
        }
        auto &diver = game.drones_[Drone::matchScouts - 1];
        diver.diving = true;
        const auto full = refresh(blue);
        const auto &air = blue.view.drones();
        check(air.size() == Drone::downtownCount && air.at(diver.slot).harpoon() &&
                  air.at(diver.slot).diving && air.back().id == game.drones_.back().id &&
                  air.back().locust(), "crowded snapshot lost a drone or dive warning");
        // The busiest frame keeps every persistent hazard and drone even
        // with all 32 pilots grappling and all their walkers on the ground.
        const auto effects = game.effects_;
        const auto projectiles = game.projectiles_;
        game.effects_.resize(FieldEffect::capacity);
        game.projectiles_.resize(maxShots);
        const auto savedRoster = m.roster;
        const auto savedTransports = game.transports_;
        const auto savedConvoys = game.convoys_;
        for (auto &c : game.convoys_) {
            c.forward = {1, 0, 0};
            c.mule.phase = Transport::returning;
            c.mule.hull = Convoy::armor;
            c.mule.released = c.mule.count = 2;
            for (auto &p : c.units)
                p.hull = Piston::armor;
        }
        for (int n = 0; n < 4; ++n) {
            auto &t = game.transports_[n];
            t.carrier = n % 2 != 0;
            t.phase = Transport::wreck;
        }
        for (int id = 1; id <= Match::seats; ++id) {
            auto &seat = m.roster[id];
            seat.current.hero = Hero::pixel;
            seat.next.hero = Hero(id % int(Hero::count));
            auto &copy = game.doubles_[Game::doubleBase + id];
            copy = {game.squad_.at(id).player, game.tick_ - id, id, true};
            copy.body.actor = Game::doubleBase + id;
        }
        game.abilities_[1] = {game.tick_ + 720, 1500, game.tick_ + 1};
        game.scans_[1].push_back({3, Game::doubleBase + 2, game.tick_ + 240,
                                  {Game::doubleBase + 2, unsigned(game.tick_ - 1)}});
        const auto crowded = refresh(blue);
        check(blue.view.doubles().size() == 32 && blue.view.revealed(Game::doubleBase + 2) &&
                  blue.view.doubles().at(Game::lastDouble).born == game.tick_ - 32 &&
                  blue.view.ability(1).readyAt == game.tick_ + 720 &&
                  blue.view.projectiles().size() >= 15, "hero payload or projectile priority");
        for (int n = 1; n <= Match::seats; ++n)
            check(blue.view.match().roster[n].current.hero == Hero::pixel &&
                      blue.view.match().roster[n].next.hero == m.roster[n].next.hero,
                  "current and queued hero round trip");
        refresh(red);
        check(!red.view.revealed(Game::doubleBase + 2), "private Echo leaked");
        for (int id = 1; id <= Match::seats; ++id) {
            auto *probe = viewers[id];
            refresh(*probe);
            check(probe->view.doubles().size() == 32 &&
                      probe->view.revealed(Game::doubleBase + 2) == (id == 1),
                  "missing decoy or disclosure to another seat");
        }
        game.scans_[1].clear();
        game.abilities_[1] = {};
        for (auto &[id, copy] : game.doubles_)
            copy.born = game.tick_ - heroes[int(Hero::pixel)].duration;
        game.step_heroes();
        for (int id = 1; id <= Match::seats; ++id) {
            refresh(*viewers[id]);
            check(viewers[id]->view.doubles().empty(), "expired projection persisted on client");
        }
        check(blue.view.convoys()[1].units[1].hull == Piston::armor &&
                  blue.view.convoys()[0].mule.phase == Transport::returning,
              "crowded snapshot lost convoy");
        game.convoys_ = savedConvoys;
        game.transports_ = savedTransports;
        m.roster = savedRoster;
        check(blue.view.effects().size() == FieldEffect::capacity &&
                  blue.view.drones().size() == Drone::downtownCount &&
                  blue.view.allies().size() == Match::lastActor - 1,
              "full match lost hazards or actors");
        std::cout << "PASS 32 pilots, walkers and decoys, 120 grunts, 64 drones, 96 hazards: "
                  << crowded.publicPayload.size() << " + " << crowded.privatePayload.size() << '\n';
        game.effects_ = effects;
        game.projectiles_ = projectiles;
        refresh(blue);
        check(blue.view.doubles().empty() && !blue.view.revealed(Game::doubleBase + 2),
              "replacement snapshot left a stale decoy");
        diver.diving = false;
        for (int id = 1; id <= Match::seats; ++id)
            game.squad_.erase(id + Match::seats);
        const auto malformed = [&](size_t offset, unsigned byte) {
            auto bad = full;
            bad.publicPayload.at(offset) = std::byte(byte);
            const auto readerClient = makeClient();
            auto &reader = *readerClient;
            reader.grant_ = blue.grant_;
            try {
                reader.apply(bad);
            } catch (const std::runtime_error &) {
                return true;
            }
            return false;
        };
        check(malformed(0, 0) && malformed(28, 7) && malformed(29, 255),
              "bad protocol, stage or duration accepted");
        for (int round = 0; round < 3; ++round) {
            const auto expected = Match::next_map(m.map);
            const auto number = m.round;
            m.score = {Match::target, Match::target};
            m.flags = {};
            m.score_tick();
            check(m.live(), "a tie ended the round");
            m.roster[1].kills = 17;
            m.flags[0].owner = 0;
            m.score_tick();
            check(m.results() && m.remaining == 900, "results clock");
            const auto final = refresh(red);
            const auto previous = m.roster[1].name;
            game.replace_seat(1, "Replacement", Loadout{1, 5});
            refresh(blue);
            check(!blue.view.match().roster[1].participated &&
                      blue.view.match().standings[1].name == previous &&
                      blue.view.match().standings[1].kills == 17,
                  "score transferred with seat");
            for (int i = 0; i < 899; ++i)
                dedicated.step_game();
            game.doubles_[Game::doubleBase + 2].born = game.tick_ - 899;
            refresh(red);
            check(red.view.doubles().empty(), "expired projection in frozen results");
            check(m.results() && m.remaining == 1 && m.score[0] == Match::target + 1,
                  "results changed or expired early");
            dedicated.step_game();
            check(m.round == number + 1 && m.map == expected && m.opening() && m.remaining == 300 &&
                      m.roster[2].current.primary == 1,
                  "rotation or kit");
            for (int i = 0; i < 300; ++i)
                dedicated.step_game();
            refresh(blue);
            refresh(red);
            check(m.live() && !m.elapsed && blue.view.match().map == red.view.match().map,
                  "rematch gained an extra lobby or wrong map");
            std::cout << "PASS dedicated 900 + 300, frozen standings and rotation to "
                      << Match::map_name(m.map) << ", full live " << full.publicPayload.size()
                      << " + " << full.privatePayload.size() << ", results "
                      << final.publicPayload.size() << " + " << final.privatePayload.size() << '\n';
        }
        m.score[1] = Match::target;
        m.score_tick();
        for (auto &seat : m.roster)
            seat.disconnected = true;
        for (int i = 0; i < 901; ++i)
            dedicated.step_game();
        check(m.results() && !m.remaining, "reserved seat started an empty round");
    }
    if (capacityOnly)
        return;
    {
        // Cinder Basin remains available as an explicit private opening map.
        const auto server = std::make_unique<BasinHost>("127.0.0.1", 0, HarborTime::day, true,
                                                        Match::Map::mountain);
        auto &host = *server;
        auto &g = host.game_;
        BasinClient pilot(host.arena_);
        const auto invite = birch::identity::decode_opaque_invite(host.invite()).value();
        pilot.grant_ = host.admit(invite.inviteToken, "Pilot").grant.value();
        g.squad_.at(1).input.loadout = 78;
        g.step_domination();
        for (int k = 0; k < Match::openingTicks; ++k)
            g.step_domination();
        check(g.match_.live(), "Cinder Basin opening timeout");
        check_pilot_pads(g);
        check(!g.match_.score[0] && !g.match_.elapsed && g.match_.winner < 0 &&
                  g.match_.map == Match::Map::mountain && g.mission().mountain() &&
                  g.harborTime == HarborTime::day,
              "requested Cinder Basin start failed");
        check(g.drones_.size() == Drone::downtownCount && g.entities_.alive(g.drones_.back().id),
              "missing drone population on Cinder Basin");
        for (int k = 0; k < Match::flagCount; ++k) {
            const auto pos = g.match_.flag_pos(k);
            check(std::abs(g.mission().ground(pos.x, pos.z) - pos.y) < .15F,
                  "Cinder Basin flag height mismatch");
        }
        pilot.apply(host.snapshot(pilot.grant_->session));
        check(pilot.view.match().map == Match::Map::mountain &&
                  pilot.view.harborTime == HarborTime::day,
              "client did not replicate Cinder Basin start");

        bool mountainNorth = false, mountainCenter = false, mountainSouth = false,
             mountainDeployed = false;
        int mountainHit = 0;
        for (int k = 0; k < 90000 && !g.match_.results(); ++k) {
            auto &local = g.squad_.at(1);
            if (!mountainHit) {
                local.input = g.bot_input(1);
                local.input.fire = false;
            }
            g.step_domination();
            for (const auto &[sid, sslot] : g.squad_) {
                const auto &pos = sslot.player.feet;
                if (!std::isfinite(pos.x) || !std::isfinite(pos.y) || !std::isfinite(pos.z) ||
                    pos.y < -25.F) {
                    throw std::runtime_error("mountain actor " + std::to_string(sid) +
                                             " out of world at tick " + std::to_string(k));
                }
            }
            if (!mountainHit && local.player.lastDamage) {
                mountainHit = g.match_.elapsed;
                local.input = {};
            }
            mountainNorth |= g.match_.flags[1].owner >= 0;
            mountainCenter |= g.match_.flags[2].owner >= 0;
            mountainSouth |= g.match_.flags[3].owner >= 0;
            if (k % 120 == 0) {
                for (int id = 2; id <= Match::seats; ++id)
                    mountainDeployed |= g.squad_.at(id).player.chassis != Chassis::pilot;
                pilot.apply(host.snapshot(pilot.grant_->session));
            }
        }
        std::cout << "Cinder Basin round at tick " << g.match_.elapsed << ": first hit "
                  << mountainHit << ", captures B/C/D " << mountainNorth << '/' << mountainCenter
                  << '/' << mountainSouth << ", vehicle deployed " << mountainDeployed << '\n';
        check(mountainHit && mountainNorth && mountainCenter && mountainSouth && mountainDeployed,
              "missing Cinder Basin multi-front combat, capture or deployment");
        check(g.match_.winner >= 0 && g.harborTime == HarborTime::day,
              "Cinder Basin match did not finish in daylight");
        std::cout << "PASS Cinder Basin 16v16 match, final " << g.match_.score[0] << "-"
                  << g.match_.score[1] << " after " << g.match_.elapsed / 60 << " s\n";
        for (int k = 0; k < 910; ++k)
            g.step_domination();
        check(g.match_.results() && !g.match_.online, "private results expired without a choice");
        g.squad_.at(1).input.restart = true;
        g.step_domination();
        check(g.match_.opening() && g.match_.remaining == Match::openingTicks, "private replay");
        for (int k = 0; k < Match::openingTicks && !g.match_.live(); ++k)
            g.step_domination();
        check(g.match_.live(), "replay opening timeout");
        check(g.match_.map == Match::Map::eden && g.mission().eden(),
              "Cinder Basin replay did not rejoin the rotation on New Eden");
        pilot.set_arena(*g.arena_);
        pilot.apply(host.snapshot(pilot.grant_->session));
        check(pilot.view.match().map == Match::Map::eden, "missing New Eden snapshot");
    }
    Match::Flag f;
    for (int j = 0; j < 360; ++j)
        f.step(5, 0);
    check(f.owner == 0, "capture");
    f.step(10, 10);
    check(f.contested && f.progress == Match::full, "contest");
    for (int j = 0; j < 360; ++j)
        f.step(0, 10);
    check(f.owner == 1, "walker flip");
    Arena::check_facade_skins();
    const auto server = std::make_unique<BasinHost>("127.0.0.1", 0, HarborTime::night, true,
                                                    Match::Map::downtown);
    auto &host = *server;
    check(host.game_.harborTime == HarborTime::day && host.game_.match_.map == Match::Map::downtown,
          "Domination must start in daylight on requested map");
    check_pilot_timing(host.arena_);
    check_pilot_pads(host.game_);
    {
        const auto world = std::make_unique<Game>(host.arena_);
        auto &sim = *world;
        sim.start_match();
        auto &air = sim.drones_;
        for (const auto &a : air)
            for (const auto &b : air)
                if (a.hornet() && b.hornet() && a.slot < b.slot)
                    check(length(a.position - b.position) > a.radius() + b.radius(),
                          "overlapping Hornet launch positions");
        sim.match_.elapsed = 240;
        sim.match_.flags[1].contested = true;
        sim.update_drones();
        check(air[18].objective != air[21].objective && air[18].objective == air[20].objective &&
                  air[21].objective == air[23].objective,
              "reserve flights split or stacked");

        auto &strike = air[Drone::combatCount];
        auto &other = air[Drone::combatCount + 1];
        const auto b = Match::flag(1) + Vec3{0, .12F, 0};
        sim.spawn_actor(1, Chassis::heavy, b + Vec3{-9, 0, 0});
        sim.spawn_actor(2, Chassis::pilot, b);
        sim.spawn_actor(4, Chassis::aircraft, {});
        strike.position = other.position = b + Vec3{0, 58, 0};
        strike.attackTicks = other.attackTicks = 0;
        sim.steer_harpoon(strike);
        check(!strike.diving, "Harpoon selected infantry, aircraft or friendly walker");
        sim.spawn_actor(2, Chassis::heavy, b);
        auto &target = sim.squad_.at(2).player;
        const auto acquire = [&] {
            strike.attackTicks = 0;
            sim.steer_harpoon(strike);
            check(strike.diving && strike.diveTarget == sim.squad_.at(2).entity,
                  "Harpoon ignored exposed Titan");
        };
        acquire();
        sim.steer_harpoon(other);
        check(!other.diving, "multiple Harpoons on one Titan");
        target.cloakTicks = 60;
        sim.steer_harpoon(strike);
        check(!strike.diving, "Harpoon ignored cloak");
        target.cloakTicks = 0;
        acquire();
        target.dome = 30;
        sim.steer_harpoon(strike);
        check(!strike.diving, "Harpoon ignored dome");
        target.dome = 0;
        acquire();
        sim.spawn_actor(2, Chassis::pilot, b);
        sim.steer_harpoon(strike);
        check(!strike.diving && strike.attackTicks, "Harpoon transferred to ejected pilot");
        sim.spawn_actor(2, Chassis::heavy, b);
        acquire();
        const auto hp = target.armor;
        sim.tick_ += 119;
        sim.steer_harpoon(strike);
        check(strike.steering.y == 0 && length(strike.steering) > 10.F && target.armor == hp,
              "early Harpoon dive");
        const auto life = strike.id;
        for (int i = 0; i < 180 && strike.health > 0; ++i) {
            ++sim.tick_;
            ++sim.match_.elapsed;
            sim.update_drones();
        }
        check(target.armor == hp - 450 && !sim.entities_.alive(life) && !strike.health &&
                  !strike.diving && strike.respawnTick > sim.tick_,
              "Harpoon impact or retirement");
        sim.drone_hit(other, 100.F, sim.squad_.at(2).entity, 2);
        check(sim.match_.roster[2].points == 2 &&
                  sim.match_.feed.front().victim == Match::harpoonKill,
              "Harpoon interception credit");
        std::cout << "PASS reserve flights, Harpoon exclusions, warning, interception and impact\n";
    }
    {
        const auto simulation = std::make_unique<Game>(host.arena_);
        auto &sim = *simulation;
        sim.start_match();
        auto &wing = sim.drones_.front();
        const auto b = Match::flag(1);
        wing.position = b + Vec3{0, 86, 0};
        wing.objective = 1;
        sim.match_.flags[1].airLead = 0;
        sim.tick_ = 90;
        sim.spawn_actor(2, Chassis::pilot, b + Vec3{1.F, .12F, 0});
        for (auto &foe : sim.drones_)
            if (foe.team == 1)
                foe.position = {150, 320, 100};
        sim.steer_fighter(wing);
        check(wing.diving && sim.match_.flags[1].nextPass == 1290, "missing dive warning");
        sim.tick_ += 119;
        sim.steer_fighter(wing);
        check(sim.projectiles_.empty(), "strafe before two-second warning");
        ++sim.tick_;
        sim.steer_fighter(wing);
        check(sim.projectiles_.size() == 1 && sim.projectiles_.back().droneTeam == 0,
              "missing strafe after warning");
        sim.drone_hit(wing, 53.F, sim.squad_.at(2).entity, 2);
        check(!wing.diving && sim.match_.flags[1].nextPass == 1290,
              "suppression did not consume the pass");
        auto &opponent = sim.drones_[Drone::hornets];
        opponent.position = wing.position + Vec3{30, 0, 0};
        wing.attackTicks = 0;
        sim.steer_fighter(wing);
        for (int n = 0; n < 20; ++n)
            sim.update_projectiles();
        check(opponent.health < opponent.max_health(), "Hornet failed to hit opposing drone");
        std::cout << "PASS drone dogfight, two-second warning and strafe cooldown\n";
    }
    check_grunt_lift(host.arena_);
    {
        const auto simulation = std::make_unique<Game>(host.arena_);
        auto &sim = *simulation;
        sim.start_match();
        check(sim.squad_.size() == Match::seats + 120, "missing grunts");
        for (int team : {0, 1}) {
            int fighters = 0, scouts = 0, harpoons = 0;
            for (const auto &d : sim.drones_)
                if (d.team == team)
                    ++(d.hornet() ? fighters : d.locust() ? scouts : harpoons);
            check(fighters == 24 && scouts == 6 && harpoons == 2, "unbalanced drone formations");
        }
        const auto flag = Match::flag(3);
        auto &front = sim.match_.flags[3];
        for (auto &d : sim.drones_)
            d.position = {0, 0, 0};
        sim.spawn_actor(1, Chassis::aircraft, {});
        auto &jet = sim.squad_.at(1).player;
        jet.flight.position = flag + Vec3{0, 50, 0};
        auto &blue = sim.drones_[0];
        blue.position = flag + Vec3{10, 50, 0};
        for (int j = Drone::hornets; j < Drone::hornets + 3; ++j)
            sim.drones_[j].position = flag + Vec3{-float(j), 50, 0};
        for (int n = 0; n < air_rules::qualifyTicks - 1; ++n)
            sim.count_air();
        check(front.airLead == -1, "early air influence");
        sim.count_air();
        check(front.airLead == 0, "Dart plus Hornet must beat three Hornets");
        front.step(5, 5);
        check(front.progress == 0 && front.boost == -1, "air broke a ground tie");
        for (int n = 0; n < 100; ++n)
            front.step(1, 0);
        check(front.progress == 133 && front.boost == 0, "fractional capture bonus");
        jet.flight.position.x += air_rules::exit - 1.F;
        sim.count_air();
        check(front.airLead == 0, "lost exit buffer");
        jet.flight.position.y = flag.y + air_rules::low - 1.F;
        sim.count_air();
        check(front.airLead == 1, "low Dart influenced garden");
        auto &shooter = sim.squad_.at(2);
        sim.exchange(shooter);
        blue.diving = true;
        sim.damage(blue, 52.F);
        check(blue.diving, "suppressed too early");
        sim.damage(blue, .5F);
        check(!blue.diving && blue.health > 0, "no suppression");
        sim.damage(blue, 300.F);
        sim.damage(blue, 300.F);
        sim.damage(sim.drones_[Drone::hornets], 300.F);
        sim.exchange(shooter);
        check(sim.match_.roster[2].meter == 2 && sim.drones_[Drone::hornets].health == 210.F,
              "drone rewards or friendly damage");
        auto &home = sim.match_.flags[0];
        home.owner = 0;
        home.progress = Match::full;
        const int gruntId = Match::parkedLast + 1;
        auto &grunt = sim.squad_.at(gruntId).player;
        grunt.armor = 0;
        auto deliver = [&] {
            for (int i = 0; i < 4200 && grunt.armor <= 0; ++i) {
                ++sim.tick_;
                sim.step_transports();
            }
            check(grunt.armor > 0, "missing VTOL delivery");
        };
        deliver();
        check(length(grunt.feet - Match::flag(0)) < 46.F, "no forward reinforcement");
        home.step(0, 1);
        grunt.armor = 0;
        deliver();
        check(length(grunt.feet - sim.home_pad(gruntId)) < 46.F,
              "partly held flag reinforced itself");
        std::cout << "PASS 120 grunts, forward wave, air weighting, suppression and rewards\n";
    }
    {
        using namespace city_layout;
        const auto &a = host.arena_;
        check(Match::seats == 32 && a.inside({330.49F, 0, 0}, 0) && !a.inside({0, 0, -330.51F}, 0),
              "Downtown roster or boundary");
        const auto d = Match::flag(3);
        check(std::round(-Match::flag(0).x) == 123 && std::round(Match::flag(4).x) == 123 &&
                  std::round(-Match::flag(1).z) == 212 && std::round(d.z) == 212 && d.y == deck,
              "Downtown objective spacing");
        check(!a.physics().sweep_sphere({0, lobby + 4, canalZ - 23.F},
                                        {0, lobby + 4, canalZ + 23.F}, 2.F),
              "blocked Titan atrium");
        check(a.physics().raycast({upperDoor - 1, deck + 1.6F, shaft_z(1)},
                                  {-2 * (upperDoor - 1), 0, shaft_z(-1) - shaft_z(1)}).has_value(),
              "single sightline covers both lift doors");
        check(!a.physics().raycast({0, deck + 1.5F, canalZ + 22.F}, {0, 50, 0}),
              "garden has no open terrace");
        const auto cover = a.physics().raycast({0, 350, canalZ}, {0, -360, 0});
        check(cover && std::abs(cover->position.y - lobby - 200.F) < .01F,
              "canal tower roof height");
        const auto b = Match::flag(1) + Vec3{0, 1.6F, 0};
        for (auto from : {Vec3{42, 0, 0}, Vec3{-42, 0, 0}, Vec3{0, 0, 35}})
            check(!a.physics().sweep_sphere(b + from, b, 1.5F), "blocked Citadel lane");
        const auto simulation = std::make_unique<Game>(host.arena_);
        auto &sim = *simulation;
        sim.restart(Chassis::pilot);
        sim.match_ = {};
        for (float side : {-1.F, 1.F}) {
            for (Vec3 off : {Vec3{200 * side, 180, 0}, Vec3{0, 170, 200 * side},
                             Vec3{80 * side, 2, 0}}) {
                const auto target = d + Vec3{side * 10, 1, 0};
                check(a.physics().raycast(d + off, target - (d + off)).has_value(),
                      "canal capture floor exposed to aircraft");
            }
            sim.spawn_actor(1, Chassis::pilot, {side * (lowerDoor + 1), lobby + .1F, shaft_z(side)});
            auto &rider = sim.squad_.at(1);
            sim.match_.elapsed = side > 0 ? 0 : Lift::leg;
            for (bool up : {true, false}) {
                if (!up) {
                    check(rider.motor->teleport({side * (upperDoor - 1), deck + .1F, shaft_z(side)}),
                          "upper lift pad");
                    rider.player.feet = rider.motor->position();
                }
                const int start = sim.match_.elapsed / Lift::leg * Lift::leg;
                while (sim.match_.elapsed < start + Lift::leg + Lift::transfer) {
                    ++sim.match_.elapsed;
                    ++sim.tick_;
                    sim.exchange(rider);
                    sim.advance_player({});
                    sim.exchange(rider);
                    if (sim.match_.elapsed == start + Lift::dwell + Lift::travel / 2)
                        check(rider.player.ridingLift &&
                                  std::abs(rider.player.feet.y - (lobby + deck) * .5F) < .2F,
                              "pilot did not travel with elevator");
                }
                check(!rider.player.ridingLift &&
                          std::abs(rider.player.feet.y - (up ? deck : lobby)) < .2F &&
                          std::abs(rider.player.feet.x) > 12.F, "unsafe lift arrival");
            }
        }
        for (float y : {lobby, roof, deck}) {
            sim.squad_.at(1).player.feet = {0, y, canalZ};
            sim.capture_flags();
            check(sim.match_.flags[3].progress == (y == deck ? 5 : 0), "tower capture height");
        }
        std::cout << "PASS Citadel lanes, 200 m canal tower cover, lifts and deck capture\n";
        // Anchor the checks to the match objective, independently of the tower coordinates.
        const auto c = Match::flag(2);
        const auto pad = a.physics().raycast(c + Vec3{0, 210, 0}, {0, -170, 0});
        check(pad && std::abs(pad->position.y - c.y - 150) < .02F, "headquarters roof over C");
        check(!a.physics().raycast({0, 240, -346.F * scale}, {0, -160, 0}),
              "headquarters left at B");
        auto &pilot = sim.squad_.at(1).player;
        for (float floor : {-6.F, c.y, hq::executive, hq::rooftop}) {
            pilot.feet = {c.x, floor, c.z};
            check(sim.in_capture_ring(pilot, 2) == (floor == c.y), "station capture level");
        }
        for (float side : {-1.F, 1.F}) {
            // Check both approaches around the lobby partitions, then the
            // route from each executive landing to the roof stairs.
            const float approach = side * (hq::door - 1.3F);
            const Vec3 arrival{side * (hq::door - padDepth - 1), hq::executive + 1, hq::z};
            const Vec3 corner{arrival.x, arrival.y, hq::z + 9.5F};
            const float stairs = side * 29 * scale;
            const auto clear = [&](Vec3 from, Vec3 to) {
                return !a.physics().sweep_sphere(from, to, .5F);
            };
            for (float flank : {-1.F, 1.F}) {
                const Vec3 entry = c + Vec3{0, 1, flank * 6.4F * scale};
                const Vec3 turn{approach, entry.y, entry.z};
                check(clear(c + Vec3{0, 1, 0}, entry) && clear(entry, turn) &&
                          clear(turn, {turn.x, turn.y, hq::z}),
                      "blocked station lobby");
                const float sx = side * 39.5F * scale;
                check(clear({sx, -4.5F, flank * 16.F * scale}, {sx, 7.5F, flank * 34.F * scale}),
                      "blocked subway stairs");
            }
            check(clear(arrival, corner) && clear(corner, {stairs, corner.y, corner.z}),
                  "blocked executive landing");
            const float x = side * hq::carX;
            for (auto across : {Vec3{side * 6, 0, 0}, Vec3{0, 0, 6}, Vec3{0, 0, -6}})
                check(a.physics().raycast({x, 90, hq::z}, across).has_value(),
                      "unprotected glass lift");
            sim.spawn_actor(1, Chassis::pilot, {approach, hq::ground + .1F, hq::z + side * .6F});
            auto &rider = sim.squad_.at(1);
            using Car = hq::Car;
            sim.match_.elapsed = side > 0 ? 0 : Car::leg;
            const auto step = [&](Input in) {
                ++sim.match_.elapsed;
                ++sim.tick_;
                sim.exchange(rider);
                sim.advance_player(in);
                sim.exchange(rider);
            };
            for (bool up : {true, false}) {
                const int start = sim.match_.elapsed / Car::leg * Car::leg;
                while (sim.match_.elapsed < start + Car::leg + Car::exit) {
                    step({});
                    const int t = sim.match_.elapsed - start;
                    if (t == Car::dwell + Car::travel / 2)
                        check(rider.player.ridingLift &&
                                  std::abs(rider.player.feet.y -
                                           (hq::ground + hq::executive) * .5F) < .2F,
                              "glass lift travel");
                }
                check(!rider.player.ridingLift &&
                          std::abs(rider.player.feet.y - (up ? hq::executive : hq::ground)) < .2F &&
                          std::abs(rider.player.feet.x) < hq::door - padDepth,
                      "headquarters arrival");
                if (up) {
                    // Walk back onto the pad to request the return trip.
                    rider.player.yaw = side * flight::halfPi;
                    for (int i = 0; i < 60 && std::abs(rider.player.feet.x) < hq::door - 1.6F; ++i)
                        step({.forward = 1.F});
                }
            }
            sim.spawn_actor(1, Chassis::pilot, {stairs, hq::executive + .1F, hq::z + 9.5F});
            rider.player.yaw = 0;
            for (int i = 0; i < 250 && rider.player.feet.z > hq::z - 9.F; ++i)
                step({.forward = 1.F});
            check(rider.player.feet.z <= hq::z - 9.F &&
                      std::abs(rider.player.feet.y - hq::rooftop) < .25F,
                  "unable to walk up headquarters stairs");
        }
        std::cout
            << "PASS C station capture, subway, 150 m headquarters, both lifts and roof stairs\n";
    }
    {
        const auto simulation = std::make_unique<Game>(host.arena_);
        auto &sim = *simulation;
        sim.start_match();
        sim.replace_seat(1, "Pilot", Loadout{0, 5});
        sim.match_.stage = Match::Stage::live;
        auto &pilot = sim.squad_.at(1);
        const auto &seat = sim.match_.roster[1];
        const auto spawn = pilot.player.feet;
        const auto life = pilot.entity;
        const int born = sim.tick_;
        const auto selectAt = [&](float distance, int primary) {
            check(pilot.motor->teleport(spawn + Vec3{distance, 0, 0}), "position for kit change");
            pilot.player.feet = pilot.motor->position();
            pilot.input.loadout = primary * 10 + 5;
            sim.step_domination();
            check(pilot.entity == life && !seat.deaths && seat.next.primary == primary,
                  "loadout change replaced pilot or lost next kit");
        };
        selectAt(5.01F, 1);
        check(seat.current.primary == 0, "kit applied outside spawn radius");
        selectAt(5.F, 1);
        check(seat.current.primary == 1 && pilot.player.selected == 1 &&
                  std::abs(pilot.player.feet.x - spawn.x - 5.F) < .01F,
              "kit unavailable at 5 m or moved pilot");
        sim.tick_ = born + 898;
        selectAt(0.F, 2);
        check(seat.current.primary == 2, "repeat kit change rejected before 15 seconds");
        selectAt(0.F, 3);
        check(seat.current.primary == 2, "kit applied at 15 seconds or timer restarted");
        std::cout << "PASS in-place loadout changes at 5 m and before 15 seconds\n";
    }
    {
        // Isolate two actors on the flat Market Quarter boulevard (Z = +spacing, Y = 0).
        // Tick 11 is a scheduled search for pilot 1, who spawns facing east.
        const auto simulation = std::make_unique<Game>(host.arena_);
        auto &sim = *simulation;
        constexpr float laneZ = Match::spacing;
        constexpr int firstGrunt = Match::parkedLast + 1;
        const auto duel = [&](int weapon, float distance, int id = 1,
                              Chassis type = Chassis::pilot) {
            sim.restart(Chassis::pilot);
            sim.match_ = {};
            sim.match_.roster[1].next.primary = weapon;
            sim.spawn_actor(id, type, {-35, .12F, laneZ});
            sim.spawn_actor(2, Chassis::pilot, {distance - 35, .12F, laneZ});
            sim.tick_ = 11;
        };
        {
            duel(0, 15.F, firstGrunt);
            auto &grunt = sim.squad_.at(firstGrunt);
            auto &target = sim.squad_.at(2).player;
            while ((sim.tick_ + firstGrunt) % 12)
                ++sim.tick_;
            check(sim.bot_input(firstGrunt).fire, "grunt delayed a ready burst");
            grunt.player.pitch = -.035F;
            for (int age = 0; age < 240; ++age, ++sim.tick_) {
                // Tap once, then hold through the recovery and second burst.
                Input in{};
                in.fire = age == 0 || age >= 16;
                sim.age_effects();
                grunt.cues = {};
                sim.exchange(grunt);
                sim.advance_player(in);
                sim.perform_attacks(in);
                sim.exchange(grunt);
                const int offset = age % 120;
                check(grunt.cues.primary == (offset == 0 || offset == 7 || offset == 14),
                      "grunt burst size, spacing or two-second rate limit");
                if (grunt.cues.primary) {
                    const auto &shot = sim.tracers_.back().payload;
                    check(shot.id == WeaponId::gruntServiceRifle && shot.damage == 10.F &&
                              weapon_name(shot.id) == "Grunt Service Rifle",
                          "grunt fired a pilot weapon or incorrect damage");
                }
                sim.advance_rounds();
                if (offset == 119)
                    check(target.armor == frame(Chassis::pilot).armor - 30.F * (age / 120 + 1),
                          "grunt burst did not deal 30 damage on three hits");
            }
            std::cout << "PASS Grunt Service Rifle, 10 damage x 3 rounds every 120 ticks\n";
        }
        for (const auto &[id, type] :
             {std::pair{1, Chassis::pilot}, std::pair{firstGrunt, Chassis::pilot},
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
        for (const auto &[weapon, range] :
             {std::pair{0, 55}, {1, 35}, {2, 80}, {3, 55}, {4, 65}, {heavyARSlot, 55},
              {lightARSlot, 55}, {xm64Slot, 45}, {model2097Slot, 12}}) {
            duel(weapon, float(range + 1));
            check(!sim.bot_input(1).focus, "pilot acquired beyond primary range");
            duel(weapon, float(range - 1));
            check(sim.bot_input(1).focus, "pilot missed an in-range opponent");
            ++sim.tick_;
            sim.squad_.at(2).player.feet.x += 2;
            check(!sim.bot_input(1).focus, "pilot tracked beyond primary range");
        }
        duel(1, 100);
        sim.spawn_actor(2, Chassis::medium, {65, .12F, laneZ});
        check(sim.bot_input(1).weapon == 5, "SMG range restricted anti-Titan fire");
        duel(0, 25);
        auto &watch = sim.squad_.at(1).player;
        watch.yaw = flight::halfPi * .4F; // 54 degrees off target.
        check(sim.bot_input(1).focus, "target inside peripheral vision missed");
        ++sim.tick_;
        watch.yaw = flight::halfPi * .37F;
        check(!sim.bot_input(1).focus, "target outside peripheral vision tracked");
        // Move the sight line across the solid wall of the Central Station South CQC Wing.
        duel(0, 10);
        sim.squad_.at(1).player.feet = {8 * city_layout::scale, 6.12F, 15 * city_layout::scale};
        sim.squad_.at(2).player.feet = {18 * city_layout::scale, 6.12F, 15 * city_layout::scale};
        check(sim.bot_input(1).focus, "clear sight inside station court");
        ++sim.tick_;
        sim.squad_.at(2).player.feet.z = 21 * city_layout::scale;
        check(!sim.bot_input(1).focus, "bot tracked through CQC wall between searches");

        std::cout << "PASS ground vision, rear hits, CQC cover and primary ranges\n";

        // AI-controlled Goliaths must never select Colossus (gun 2) or snipe parked Titans.
        {
            sim.restart(Chassis::pilot);
            sim.match_ = {};
            sim.spawn_actor(1, Chassis::goliath, {});
            sim.spawn_actor(2 + Match::seats, Chassis::ion, {-35, .12F, laneZ});
            sim.tick_ = 11;
            check(!sim.bot_input(1).focus, "AI Goliath targeted an empty parked Titan");
            sim.retire_actor(2 + Match::seats);
            sim.spawn_actor(2, Chassis::ion, {-35, .12F, laneZ});
            auto &aiShip = sim.squad_.at(1).player;
            aiShip.colossusCooldown = 0;
            aiShip.hammerAmmo = 0;
            aiShip.hammerReload = 60;
            const auto rattlerPick = sim.bot_input(1);
            check(rattlerPick.focus && rattlerPick.weapon == 0,
                  "AI Goliath selected Colossus while Hammer reloading");
            aiShip.hammerAmmo = 12;
            aiShip.hammerReload = 0;
            const auto hammerPick = sim.bot_input(1);
            check(hammerPick.focus && hammerPick.weapon == 1,
                  "AI Goliath did not stay on Hammer/Rattler");
            // AI pilots with full meter must never deploy Goliath, even when available.
            sim.restart(Chassis::pilot);
            sim.match_ = {};
            for (int seatId = 1; seatId <= Match::seats; ++seatId) {
                sim.spawn_actor(seatId, Chassis::pilot, {-35, .12F, laneZ});
                sim.match_.roster[seatId].ready = true;
                sim.match_.roster[seatId].human = false;
                sim.match_.roster[seatId].meter = Match::cost;
                sim.bot_input(seatId);
                check(sim.squad_.at(seatId).deployment != int(Chassis::goliath),
                      "AI pilot deployed Goliath");
            }
            std::cout << "PASS AI pilots never deploy Goliath (and AI fallback never uses Colossus)\n";
        }

        const auto firstHits = [&](int weapon, float distance, bool strafe, int trials = 48) {
            int hits = 0;
            const int delay = weapon == 2 ? 60 : 42;
            for (int trial = 0; trial < trials; ++trial) {
                duel(weapon, distance);
                sim.tick_ += 12 * trial;
                auto &bot = sim.squad_.at(1);
                auto &victim = sim.squad_.at(2);
                const int earliest = delay + (distance <= 10 ? 12 : 0);
                const int latest = delay + (distance <= 10 ? 28 : 0);
                int first = -1;
                for (int age = 0; age <= latest + 2; ++age, ++sim.tick_) {
                    sim.age_effects();
                    auto in = sim.bot_input(1);
                    if (first < 0) {
                        check(in.focus && (in.fire ? age >= earliest : age < latest),
                              "first shot timing");
                        if (in.fire)
                            first = age;
                    } else if (age > first + 2)
                        break;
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
        const int closeHits = firstHits(0, 10, false);
        std::cout << "Pilot AR at 10 m: " << closeHits << "/48 stationary\n";
        check(closeHits >= 20 && closeHits < 44, "close pilot accuracy outside tuning window");
        check(firstHits(0, 20, false) >= 40, "ineffective mid-range pilot");
        for (const auto &[weapon, range] : {std::pair{0, 35.F}, {2, 70.F}}) {
            const int trials = weapon == 2 ? 480 : 48;
            const int still = firstHits(weapon, range, false, trials);
            const int moving = firstHits(weapon, range, true, trials);
            std::cout << "Pilot " << pilot_gun(weapon).shot.name << " at " << range
                      << " m: " << still << "/" << trials << " stationary, " << moving << "/"
                      << trials << " strafing\n";
            check(moving < still && (weapon != 2 || still < trials), "pilot tracking too precise");
        }

        duel(0, 20, 1, Chassis::medium);
        sim.spawn_actor(2, Chassis::medium, {-15, .12F, laneZ});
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
        sim.spawn_actor(2, Chassis::medium, {-15, .12F, laneZ});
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
        check(order.confirmStrike && !order.fire && order.strikeX == -15 &&
                  std::abs(order.strikeZ - laneZ) < .01F,
              "bot failed to confirm mortar coordinates");
        lynx.scanTicks = 0;
        check(sim.bot_input(1).cancelStrike, "bot retained a vanished strike target");
        for (auto type : {Chassis::aircraft, Chassis::goliath}) {
            duel(0, 20, 1, type);
            sim.squad_.at(1).player.warning = 2;
            check(sim.bot_input(1).flare, "aircraft bot failed to flare");
        }
        std::cout << "PASS bot abilities, critical Core, scanned strikes and flares\n";

        // Verify multi-elevation Titan drops (+20 m North Citadel, +4 m Exchange, -6 m South Basin)
        // and rejection of elevated building rooftops.
        for (const auto &[px, py, pz] :
             {std::tuple{-18.F, 20.12F, -2.F * Match::spacing}, std::tuple{-165.F, 4.12F, 0.F},
              std::tuple{-165.F, -5.88F, 185.5F}}) {
            sim.spawn_actor(1, Chassis::pilot, {px, py, pz});
            sim.squad_.at(1).player.pitch = -.18F;
            const auto site = sim.drop_site(Chassis::medium, sim.squad_.at(1).player);
            check(site.has_value() && std::abs(site->y - py) < 1.8F,
                  "Titan drop failed on valid topographic terrace");
        }
        sim.spawn_actor(1, Chassis::pilot, {-29.4F, 10.6F, Match::spacing + 18.9F});
        sim.squad_.at(1).player.pitch = -.45F;
        check(!sim.drop_site(Chassis::medium, sim.squad_.at(1).player).has_value(),
              "Titan drop unexpectedly accepted an elevated CQC roof");

        // Verify flush CQC alley wall-running (continuous run outside the facade boards).
        const float wallFaceZ = Match::spacing + 38.F * city_layout::scale;
        const float alleyZ = wallFaceZ + .82F * city_layout::scale + .55F;
        sim.spawn_actor(1, Chassis::pilot, {-42.F, 4.3F, alleyZ});
        auto &runner = sim.squad_.at(1);
        runner.player.yaw = flight::halfPi;
        runner.motor->add_impulse({9.8F, .4F, 0.F});
        int maxWallTicks = 0;
        float minAlleyZ = runner.player.feet.z;
        float wallSpeed = 0.F;
        for (int k = 0; k < 84; ++k, ++sim.tick_) {
            sim.exchange(runner);
            sim.advance_player({.forward = 1.F, .sprint = true});
            sim.exchange(runner);
            maxWallTicks = std::max(maxWallTicks, runner.player.traversal.wallTicks);
            minAlleyZ = std::min(minAlleyZ, runner.player.feet.z);
            if (runner.player.traversal.wallSide && runner.player.traversal.wallTicks == 40)
                wallSpeed = runner.player.velocity.x;
        }
        check(wallSpeed > 13.F, "wall run failed to accelerate past sprint speed");
        check(maxWallTicks >= 72 && runner.player.feet.x > -30.F,
              "CQC alley facade snagged or dropped wall-run");
        check(minAlleyZ >= wallFaceZ + .82F * city_layout::scale + .33F, "wall-running pilot clipped into facade boards");

        // A grapple can deliver the pilot above wall cruise speed.
        sim.spawn_actor(1, Chassis::pilot, {-42.F, 4.3F, alleyZ});
        auto &fast = sim.squad_.at(1);
        fast.player.yaw = flight::halfPi;
        fast.motor->add_impulse({21.F, .4F, 0.F});
        for (int k = 0; k < 36; ++k, ++sim.tick_) {
            sim.exchange(fast);
            sim.advance_player({.forward = 1.F, .jump = k == 16});
            sim.exchange(fast);
            if (k == 15)
                check(fast.player.traversal.wallSide && fast.player.velocity.x > 20.5F,
                      "wall run braked a fast entry");
        }
        check(!fast.player.traversal.wallSide && fast.player.velocity.x > 20.5F,
              "wall kick lost forward momentum");
        std::cout << "PASS wall run 9.8 to " << wallSpeed << " m/s, fast kick exit "
                  << fast.player.velocity.x << " m/s\n";

        // Verify unobstructed street-to-upper-tower grapple climb (no cornice/awning snap).
        const float towerX = -Match::spacing + 44.F * city_layout::scale;
        sim.spawn_actor(1, Chassis::pilot, {towerX, 4.12F, 1.1F});
        auto &climber = sim.squad_.at(1);
        climber.player.yaw = 0.F;
        climber.player.pitch = .78F;
        // Give the winch a second to accelerate the pilot up the facade.
        for (int k = 0; k < 60; ++k, ++sim.tick_) {
            sim.exchange(climber);
            sim.advance_player({.forward = 1.F, .grapple = k == 0});
            sim.exchange(climber);
            check(climber.player.hook.active > 0,
                  k == 0 ? "grapple missed tower" : "upward grapple severed by facade overhang");
        }
        check(climber.player.feet.y > 11.F, "grapple failed to lift pilot above street level");
        std::cout << "PASS multi-elevation Titan drops, flush CQC wall-run and grapple climb\n";
    }
    auto &g = host.game_;
    std::vector<std::unique_ptr<BasinClient>> clients;
    for (int id = 0; id < Match::seats; ++id) {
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
    for (int k = 0; k < 2 * Match::openingTicks + 8 && !g.match_.elapsed; ++k) {
        host.pump();
        for (auto &c : clients)
            c->poll();
    }
    check(host.online() == Match::seats && host.lobby_.start && g.match_.elapsed > 0, "late joins");
    for (const auto &client : clients) {
        const auto &air = client->view.drones();
        check(air.size() == Drone::downtownCount &&
                  std::ranges::count(air, true, &Drone::hornet) == Drone::combatCount,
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
    check(clients[0]->grant_->controlGeneration > prior && host.online() == Match::seats,
          "resume pilot seat");
    // Five friendly grunts count as four against a single hostile pilot.
    constexpr int sentry = Match::parkedLast + 1;
    constexpr std::array contest{sentry, sentry + 2, sentry + 4, sentry + 6, sentry + 8, 2};
    for (int id : contest)
        g.squad_.at(id).player.feet = Match::flag(2);
    g.capture_flags();
    check(g.match_.flags[2].progress == -1, "grunt capture cap");
    for (int id : contest)
        g.squad_.at(id).player.feet = g.squad_.at(id).motor->position();
    g.match_.flags[2] = {};
    auto &ally = g.squad_.at(3);
    const auto hp = ally.player.armor;
    g.exchange(slot);
    g.hit_player(ally, 999, ShotKind::rocket, true);
    g.exchange(slot);
    check(ally.player.armor == hp && !s.meter && !ally.player.incoming.front().tick,
          "friendly fire or false damage direction");
    // Socket admission time must not select the initial patrol angle. Run from the same
    // simulation tick and allow one eleven-post cycle, including the longest watch.
    {
        const auto spectator = std::make_unique<Game>(host.arena_);
        auto &watch = *spectator;
        watch.start_match();
        watch.match_.stage = Match::Stage::live;
        for (int i = 1; i <= Match::seats; ++i)
            watch.match_.roster[i].human = true;
        watch.spawn_actor(sentry, Chassis::pilot, Match::flag(0) + Vec3{0, .12F, 0});
        const auto &guard = watch.squad_.at(sentry).player;
        for (int k = 0; k < 11 * 428 && (k < 360 || guard.stride <= 10); ++k) {
            watch.step_domination();
            const auto offset = guard.feet - Match::flag(0);
            check(std::hypot(offset.x, offset.z) < 12.F, "sentry abandoned its point");
        }
        check(guard.stride > 10, "idle sentry");
        check(!watch.relay_.remaining, "hidden Harbor relay");
    }
    g.grant_points(1, 0, 5);
    g.grant_points(1, 2, 5);
    g.grant_points(1, 4, 10);
    check(s.meter == 20, "Titan points");
    // Position seat 1 on the clear West Exchange approach before requesting a Walker drop.
    check(slot.motor->teleport({-165.F, 4.12F, 0.F}), "position for drop");
    slot.player.feet = slot.motor->position();
    slot.input.loadout = 15;
    g.step_domination();
    check(!s.disconnected && s.ready, "resumed seat still covered by a bot");
    check(s.current.primary == 7 && s.next.primary == 1, "deferred loadout away from spawn");
    slot.player.yaw = flight::halfPi;
    slot.player.pitch = -.15F;
    slot.deployment = int(Chassis::medium);
    g.step_domination();
    check(s.drop == 150 && !s.meter, "drop");
    for (int k = 0; k < 150; ++k)
        g.step_domination();
    check(g.squad_.contains(1 + Match::seats), "land");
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
    g.squad_.at(1 + Match::seats).player.cooldown[0] = 10;
    g.step_domination();
    check(g.squad_.at(1 + Match::seats).player.cooldown[0] == 9, "parked cooldown");
    g.board(1);
    auto enemy = g.squad_.at(2).entity;
    check(bool(g.hurt_member(slot, enemy, 3000)) && slot.player.lastStand && !slot.player.critical, "Last Stand");
    slot.input.eject = true;
    g.step_domination();
    check(slot.player.chassis == Chassis::pilot && !s.owns(), "eject");
    for (int id : {1, 2, 3}) {
        g.match_.roster[id].meter = 20;
        g.squad_.at(id).deployment = int(Chassis::goliath);
    }
    g.step_domination();
    check(slot.player.orbit && !g.match_.goliath_available(), "Goliath slot claimed");
    for (int id : {2, 3}) {
        const auto &seat = g.match_.roster[id];
        check(seat.rejected && !seat.owns() && seat.meter == Match::cost,
              "Goliath cap must cover both teams without spending points");
    }
    for (int k = 0; k < 1508; ++k)
        g.step_domination();
    auto &second = g.squad_.at(2);
    second.deployment = int(Chassis::goliath);
    g.step_domination();
    check(g.match_.roster[2].rejected && !second.player.orbit &&
              g.match_.roster[2].meter == Match::cost,
          "opposing Goliath admitted late");
    // Keep the weapon tracking fixture independent of the deployment limit.
    g.match_.roster[2].vehicle = Chassis::goliath;
    g.match_.roster[2].meter = 0;
    g.board(2);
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
    std::cout << "PASS shared Goliath slot, mutual hits and shieldless emergency\n";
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
              s.deaths == deaths && g.match_.goliath_available(),
          "Goliath exit must return a live pilot and release the shared slot");
    for (int id = 1; id <= Match::seats; ++id) {
        auto &seat = g.match_.roster[id];
        seat.vehicle = Chassis::heavy;
        const float lx = -120.F + float(id * 11);
        seat.landing = Vec3{lx, Arena::downtown_ground(lx, Match::spacing) + .12F, Match::spacing};
        g.spawn_actor(id + Match::seats, seat.vehicle, seat.landing);
    }
    for (int k = 0; k < 20; ++k) {
        host.pump();
        for (auto &c : clients)
            c->poll();
    }
    check(clients[0]->view.allies().size() == Match::lastActor - 1 &&
              clients[0]->publicBytes <= 4096 && clients[0]->privateBytes <= 4096,
          "roster wire");
    const auto &air = clients[0]->view.drones();
    // Combat can remove members. Compare surviving patrols by lifetime, not array index.
    for (bool fighter : {true, false}) {
        check(std::ranges::any_of(air, [&](const Drone &d) {
            if (d.hornet() != fighter)
                return false;
            const auto old = std::ranges::find(initialAir, d.id, &Drone::id);
            return old != initialAir.end() && length(d.position - old->position) > 20;
        }), "stationary or missing multiplayer patrols");
    }
    std::cout << "PASS sentry patrol, " << air.size() << " moving Downtown drones, "
              << clients[0]->publicBytes << " public bytes with 32 parked walkers\n";
    clients.pop_back();
    for (int k = 0; k < 620; ++k) {
        host.pump();
        for (auto &c : clients)
            c->poll();
    }
    check(host.online() == Match::seats - 1 && !g.match_.roster[Match::seats].human, "bot return");
    // Exercise the complete 16v16 local match across all five objectives.
    for (int id = 2; id <= Match::seats; ++id)
        g.replace_seat(id, {});
    g.start_match();
    bool capturedNorth = false, capturedCenter = false, capturedSouth = false, deployed = false;
    int firstHit = 0;
    for (int k = 0; k < 90000 && !g.match_.results(); ++k) {
        auto &local = g.squad_.at(1);
        if (!firstHit) {
            local.input = g.bot_input(1);
            local.input.fire = false;
            if (g.match_.flags[2].owner == 0 && local.player.feet.y > 4.5F) {
                const Vec3 to = Match::flag(4) - local.player.feet;
                const float desired = std::atan2(to.x, -to.z);
                local.input.yawDelta =
                    std::clamp(flight::wrap(local.player.yaw - desired), -.12F, .12F);
                local.input.forward = 1.F;
                local.input.right = 0.F;
                local.input.sprint = true;
            }
        }
        g.step_domination();
        for (const auto &[sid, sslot] : g.squad_) {
            const auto &pos = sslot.player.feet;
            if (!std::isfinite(pos.x) || !std::isfinite(pos.y) || !std::isfinite(pos.z) ||
                pos.y < -25.F) {
                throw std::runtime_error("actor " + std::to_string(sid) + " out of world at tick " +
                                         std::to_string(k) + " pos=(" + std::to_string(pos.x) +
                                         "," + std::to_string(pos.y) + "," + std::to_string(pos.z) +
                                         ")");
            }
        }
        if (!firstHit && local.player.lastDamage) {
            firstHit = g.match_.elapsed;
            local.input = {};
        }
        capturedNorth |= g.match_.flags[1].owner >= 0;
        capturedCenter |= g.match_.flags[2].owner >= 0;
        capturedSouth |= g.match_.flags[3].owner >= 0;
        if (k % 120 == 0) {
            for (int id = 2; id <= Match::seats; ++id)
                deployed |= g.squad_.at(id).player.chassis != Chassis::pilot;
            auto data = host.snapshot(host.sessions_.begin()->second.id);
            clients[0]->apply(data);
        }
    }
    std::cout << "Round at tick " << g.match_.elapsed << ": first hit " << firstHit
              << ", captures B/C/D " << capturedNorth << '/' << capturedCenter << '/'
              << capturedSouth << ", vehicle deployed " << deployed << '\n';
    check(firstHit && capturedNorth && capturedCenter && capturedSouth && deployed,
          "missing multi-front combat, capture or deployment");
    std::cout << "PASS multi-front captures (North B, Center C, South D), first damage at tick "
              << firstHit << " and vehicle deployment\n";
    check(g.match_.winner >= 0, "AI match did not finish");
    std::cout << "PASS 32 clients, resume, vehicle transfers, bot fill, final " << g.match_.score[0]
              << "-" << g.match_.score[1] << " after " << g.match_.elapsed / 60 << " s. Snapshot "
              << clients[0]->publicBytes << " + " << clients[0]->privateBytes << " bytes\n";
    for (int k = 0; k < 910; ++k)
        g.step_domination();
    check(g.match_.results() && !g.match_.online, "private results expired without a choice");
    g.squad_.at(1).input.restart = true;
    g.step_domination();
    check(g.match_.opening() && g.match_.remaining == Match::openingTicks, "private replay");
    for (int k = 0; k < Match::openingTicks && !g.match_.live(); ++k)
        g.step_domination();
    check(g.match_.live(), "replay opening timeout");
    check(!g.match_.score[0] && !g.match_.elapsed && g.match_.winner < 0 &&
              g.match_.map == Match::Map::eden && g.mission().eden() &&
              g.harborTime == HarborTime::day,
          "Downtown replay did not rotate to daytime New Eden");
    check(g.drones_.size() == Drone::downtownCount && g.entities_.alive(g.drones_.back().id),
          "missing drone population after rotation");
    clients[0]->set_arena(*g.arena_);
    clients[0]->apply(host.snapshot(host.sessions_.begin()->second.id));
    check(clients[0]->view.match().map == Match::Map::eden, "missing New Eden snapshot");
    g.match_.score[0] = Match::target;
    g.match_.score_tick();
    g.squad_.at(1).input.restart = true;
    g.step_domination();
    for (int k = 0; k < Match::openingTicks && !g.match_.live(); ++k)
        g.step_domination();
    check(g.match_.live(), "New Eden replay timeout");
    check(!g.match_.score[0] && !g.match_.elapsed && g.match_.winner < 0 &&
              g.match_.map == Match::Map::downtown && g.mission().downtown() &&
              g.harborTime == HarborTime::day,
          "rematch did not rotate back to daytime Downtown");
    clients[0]->set_arena(host.arena_);
    clients[0]->apply(host.snapshot(host.sessions_.begin()->second.id));
    check(clients[0]->view.match().map == Match::Map::downtown,
          "client did not replicate Downtown rotation");
    check(g.drones_.size() == Drone::downtownCount && g.entities_.alive(g.drones_.back().id),
          "missing drone population after Downtown rotation");

    // No opponent is in acquisition range at spawn. React to the shot itself.
    auto &patrol = g.squad_.at(Match::parkedLast + 1);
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
              g.match_.roster[1].points == 1 && g.match_.roster[1].meter == 1,
          "Downtown drone destruction, scatter or scoring");
    for (int k = 0; k < 3100 && locust.id == old; ++k) {
        ++g.tick_;
        g.step_transports();
    }
    check(locust.id != old && g.entities_.alive(locust.id), "missing Downtown drone respawn");
}
