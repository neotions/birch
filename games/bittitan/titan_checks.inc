// Included by game_checks.cpp. Exercise the host combat stages without a
// renderer, network or live bot match. Count rounds leaving the muzzle, so
// cover, travel time and weak points cannot skew the firing-rate checks.
void check_titan_kits() {
    Arena arena(Arena::Layout::downtownHost);
    Game game(arena);
    auto &p = game.player_;
    // Use the open Market Quarter lane so the strike and its targets share the same ground.
    constexpr float laneZ = DominationMatch::spacing;
    const auto lane = [](float x, float lift = .12F) {
        return Vec3{x, Arena::downtown_ground(x, laneZ) + lift, laneZ};
    };
    const auto deploy = [&](Chassis chassis) {
        game.restart(chassis);
        game.match_ = {};
        game.reset_player(chassis, lane(-35));
        p.actor = 1;
        p.pitch = 0;
        p.yaw = p.hullYaw = std::numbers::pi_v<float> / 2;
    };
    const auto tick = [&](const Input &in) {
        ++game.tick_;
        game.sounds_ = {};
        game.tick_abilities(p);
        game.update_kit(in);
        game.perform_attacks(in);
    };
    const auto fire = [&](int ticks, int rounds, float damage) {
        game.tracers_.clear();
        for (int k = 0; k < ticks; ++k)
            tick({.fire = true});
        require(int(game.tracers_.size()) == rounds, "Titan primary cadence");
        for (const auto &shot : game.tracers_)
            require(shot.payload.damage == damage, "Titan primary damage");
    };
    const auto durability = [&](Chassis chassis, float hull, float shield) {
        deploy(chassis);
        require(p.armor == hull + shield && p.shields.charge == shield &&
                    frame(chassis).hull() == hull && p.hull_fraction() == 1.F,
                "Titan hull and shield at deployment");
    };

    {
        namespace hq = city_layout::hq;
        using Car = hq::Car;
        Arena city(Arena::Layout::roamHost);
        Game roam(city);
        require(!roam.domination() && city.downtown(), "City Roam map or mode");
        auto place = [&](int id, Vec3 at) {
            auto &member = roam.squad_[id];
            member.pad = id - 1;
            roam.exchange(member);
            roam.reset_player(Chassis::pilot, at);
            roam.player_.harborOwner = id;
            roam.player_.yaw = std::numbers::pi_v<float> / 2;
            roam.exchange(member);
        };
        for (int id : {1, 2})
            place(id, {hq::door - 1.3F, hq::ground + .1F, hq::z + (id == 1 ? -1.F : 1.F)});
        for (bool up : {true, false}) {
            const int start = up ? 0 : Car::leg;
            while (roam.tick_ < start + Car::leg + Car::exit) {
                roam.step_basin();
                if (roam.tick_ == start + Car::dwell + Car::travel / 2)
                    for (int id : {1, 2}) {
                        const auto &passenger = roam.squad_.at(id).player;
                        require(passenger.ridingLift &&
                                    std::abs(passenger.feet.y -
                                             (hq::ground + hq::executive) * .5F) < .2F,
                                "two pilots sharing a City Roam glass elevator");
                    }
            }
            for (int id : {1, 2}) {
                const auto &passenger = roam.squad_.at(id).player;
                require(!passenger.ridingLift &&
                            std::abs(passenger.feet.y - (up ? hq::executive : hq::ground)) < .2F,
                        "City Roam elevator arrival");
            }
            if (up)
                for (int t = 0; t < 60; ++t) {
                    for (int id : {1, 2}) {
                        auto &member = roam.squad_.at(id);
                        member.input.forward = member.player.feet.x < hq::door - 1.6F ? 1.F : 0.F;
                        member.idle = 0;
                    }
                    roam.step_basin();
                }
        }
        roam.remove_member(1);
        roam.remove_member(2);
        place(1, lane(-24));
        auto &seat = roam.match_.roster[1];
        const auto land = [&] {
            seat.vehicle = Chassis::medium;
            seat.landing = lane(-20);
            seat.drop = 1;
            roam.step_basin();
            require(roam.squad_.at(parkedBase).player.dome == 600, "City Roam touchdown");
        };
        const auto hold = [&](int frames) {
            for (int i = 0; i < frames; ++i) {
                auto &member = roam.squad_.at(1);
                member.input.interact = true;
                member.idle = 0;
                roam.step_basin();
            }
        };
        land();
        hold(20);
        require(seat.board == 20 && roam.squad_.at(parkedBase).player.dome == 580,
                "boarding restarted or removed the dome early");
        roam.remove_member(1);
        require(roam.squad_.empty() && !seat.board && !seat.drop,
                "abandoned drop after disconnect");
        place(1, lane(-24));
        land();
        hold(48);
        const auto &mounted = roam.squad_.at(1).player;
        require(roam.squad_.size() == 1 && !mounted.dome && mounted.chassis == Chassis::medium,
                "City Roam handoff on a reused seat");
        std::cout
            << "PASS two City Roam riders up and down, boarding disconnect and redeployment\n";
    }
    for (int actor : {2, 3}) {
        deploy(Chassis::pilot);
        game.spawn_actor(actor, Chassis::medium, lane(-24));
        auto &target = game.squad_.at(actor);
        game.grapple({.grapple = true}, {});
        require(p.hook.active && p.hook.titan == target.entity && p.hook.charges() == 1,
                "pilot grapple missed ground Titan");
        const auto first = p.hook.anchor;
        target.player.feet.z += 2.F;
        game.grapple({}, {});
        require(p.hook.active && length(p.hook.anchor - first - Vec3{0, 0, 2}) < .001F,
                "grapple did not follow moving Titan");
        target.player.hullYaw += std::numbers::pi_v<float>;
        game.grapple({}, {});
        require(p.hook.active && p.hook.anchor.x > target.player.feet.x,
                "grapple did not turn with Titan");
        target.player.armor = 0;
        game.grapple({}, {});
        require(!p.hook.active && p.hook.charges() == 1, "destroyed Titan held grapple");
    }
    std::cout << "PASS friendly and enemy Titan grapple, translation, rotation and destruction\n";
    for (int actor : {2, 3}) {
        deploy(Chassis::pilot);
        game.spawn_actor(actor, Chassis::medium, lane(-24));
        auto &carrier = game.squad_.at(actor).player;
        for (int i = 0; i < 100 && !p.hook.riding; ++i) {
            ++game.tick_;
            game.advance_player({.grapple = i == 0});
        }
        require(p.hook.riding && !p.hook.active && p.hook.charges() == 1 &&
                    p.feet.y > carrier.feet.y + 5.F,
                "grapple did not carry pilot onto Titan");
        const auto before = p.feet;
        carrier.feet.z += .15F;
        carrier.velocity.z = 9.F;
        const float aimBefore = p.yaw;
        ++game.tick_;
        game.advance_player({.yawDelta = .3F});
        require(p.hook.riding && length(p.feet - before - Vec3{0, 0, .15F}) < .001F &&
                    p.yaw != aimBefore,
                "Titan rider lost movement or free aim");
        const int ammo = p.ammo;
        game.perform_attacks({.fire = true});
        require(p.hook.riding && p.ammo == ammo - 1, "rider could not fire");
        if (actor == 2) {
            ++game.tick_;
            game.advance_player({.jump = true});
            require(!p.hook.riding && p.velocity.y > 4.F && p.velocity.z > 4.F,
                    "Titan jump lost inherited movement");
        } else {
            carrier.armor = 0;
            ++game.tick_;
            game.advance_player({});
            require(!p.hook.riding && p.velocity.y < 0, "rider held by destroyed Titan");
        }
    }
    std::cout << "PASS grapple mount, ride, aim, fire, jump and loss of carrier\n";
    {
        deploy(Chassis::pilot);
        game.spawn_actor(2, Chassis::light, lane(-24));
        const auto &carrier = game.squad_.at(2);
        const auto roof = carrier.player.feet + Vec3{0, frame(Chassis::light).height, 0};
        require(!game.land_on_titan(roof - Vec3{0, 1, 0}, roof + Vec3{0, 1, 0}) &&
                    !game.land_on_titan(roof + Vec3{3, 1, 0}, roof + Vec3{3, -1, 0}) &&
                    !game.land_on_titan(lane(-24, 1), lane(-24)),
                "passing beside or rising through Titan mounted the pilot");
        p.feet = roof + Vec3{0, .5F, 0};
        require(game.motor_->teleport(p.feet), "pilot above Titan");
        for (int k = 0; k < 40 && !p.hook.riding; ++k) {
            ++game.tick_;
            game.advance_player({});
        }
        require(p.hook.riding && p.hook.titan == carrier.entity && p.hook.charges() == 2,
                "landing on Titan should mount without a charge");
        game.spawn_actor(3, Chassis::pilot, lane(-16));
        auto &second = game.squad_.at(3);
        game.exchange(second);
        require(!game.begin_ride(carrier.entity), "two pilots occupied one Titan");
        game.exchange(second);
        const auto safe = game.motor_->position();
        const birch::MotorMovementGuard blocked{nullptr, [](void *, Vec3, Vec3, float) {
                                                   return false;
                                               }};
        require(!game.ride_titan({}, blocked) && !p.hook.riding &&
                    length(game.motor_->position() - safe) < .001F,
                "blocked ride crossed movement boundary");
        require(game.begin_ride(carrier.entity), "empty Titan could not be remounted");
        ++game.tick_;
        game.advance_player({});
        require(p.hook.riding, "second mount");
        game.spawn_actor(2, Chassis::light, lane(-24));
        ++game.tick_;
        game.advance_player({});
        require(!p.hook.riding && !p.hook.climbing, "rider transferred to replacement Titan");
    }
    std::cout << "PASS Titan roof landing, side misses and replacement\n";
    // Depleting the last few HP must not cancel a running kit or report
    // the new reserve health as healing on the attacker's HUD.
    for (auto type : {Chassis::ares, Chassis::ion}) {
        deploy(Chassis::light);
        game.spawn_actor(2, type, lane(-27));
        auto &v = game.squad_.at(2);
        game.hit_player(v, frame(type).armor - 10.F, ShotKind::ray);
        ++game.tick_;
        if (type == Chassis::ares) {
            v.player.spin = AresKit::spoolTicks;
            v.player.ares.deployed = true;
        } else {
            v.player.ion.vortex = true;
            v.player.ion.vortexCount = 2;
        }
        const auto dealt = game.hit_player(v, 100.F, ShotKind::ray);
        require(v.player.lastStand && dealt == 10.F, "damage on Last Stand entry");
        require(type == Chassis::ares ? v.player.ares.deployed && v.player.minigun_ready()
                                      : v.player.ion.vortex && v.player.ion.vortexCount == 2,
                "lost running ability on Last Stand entry");
    }
    // Exercise ownership changes with two attackers on the same team. A
    // disabled vehicle can be finished, abandoned, or lost with its pilot.
    for (int scenario = 0; scenario < 4; ++scenario) {
        Game match(arena);
        const auto type = scenario < 2 ? Chassis::light : Chassis::aircraft;
        match.spawn_actor(1, Chassis::medium, lane(-35));
        match.spawn_actor(3, Chassis::medium, lane(-44));
        match.spawn_actor(2, Chassis::pilot, lane(-18));
        match.match_.roster[2].vehicle = type;
        if (!is_aircraft(type))
            match.spawn_actor(2 + DominationMatch::seats, type, lane(-18));
        match.board(2);
        auto &a = match.squad_.at(1);
        auto &b = match.squad_.at(3);
        auto &target = match.squad_.at(2);
        match.exchange(a);
        match.hit_player(target, 10000, ShotKind::rocket);
        match.exchange(a);
        require(!a.player.coreCharge && !match.match_.roster[1].points, "early disable credit");
        if (scenario < 2) {
            match.exchange(b);
            match.hit_player(target, scenario == 0 ? 900.F : 10.F, ShotKind::ray);
            match.exchange(b);
        }
        if (scenario == 1 || scenario == 2) {
            require(match.dismount(2, true), "manual ejection");
            require(a.player.coreCharge == Player::killCharge && !b.player.coreCharge &&
                        match.match_.roster[1].points == 10 && !match.match_.roster[3].points,
                    "eject must credit first attacker");
        } else {
            if (scenario == 3)
                for (int i = 0; i < 180; ++i)
                    match.step_control(2);
            const int winner = scenario == 0 ? 3 : 1;
            require(!target.player.armor && match.squad_.at(winner).player.coreCharge == 3456 &&
                        !match.squad_.at(4 - winner).player.coreCharge &&
                        match.match_.roster[winner].points == 15 &&
                        !match.match_.roster[4 - winner].points,
                    "occupied kill or countdown must credit a single attacker");
        }
    }
    {
        Game match(arena);
        match.spawn_actor(1, Chassis::pilot, lane(-23));
        auto &seat = match.match_.roster[1];
        seat.vehicle = Chassis::medium;
        seat.landing = lane(-20);
        seat.drop = 1;
        match.spawn_actor(2, Chassis::heavy, seat.landing);
        match.step_control(1);
        auto &parked = match.squad_.at(1 + DominationMatch::seats);
        auto &walker = parked.player;
        require(walker.dome == 600 && !match.hurt_member(parked, match.squad_.at(2).entity, 9999),
                "touchdown protection");
        match.update_domes();
        match.update_domes();
        require(!match.squad_.at(2).player.armor && walker.coreCharge == 3456 && seat.points == 15,
                "landing must destroy occupied Titan once");
        walker.dome = 592;
        const auto center = dome_center(walker);
        const auto outside = center + Vec3{10, 0, 0};
        auto source = match.squad_.at(1).entity;
        require(match.blocked_by_barrier(center, outside, source) &&
                    match.blocked_by_barrier(outside, center, source) &&
                    !match.blocked_by_barrier(center, center + Vec3{.5F, 0, 0}, source),
                "dome crossfire");
        match.board(1);
        auto &mounted = match.squad_.at(1);
        require(!mounted.player.dome && mounted.player.coreCharge == 3456, "boarding handoff");
        match.exchange(mounted);
        for (int i = 0; i < 1800; ++i)
            match.update_kit({});
        require(match.player_.coreCharge == 5256, "73 percent after 30 seconds");
        match.exchange(mounted);
    }
    std::cout
        << "PASS contested kills, ejection, timeout, dome crossfire and boarding at 48% Core\n";
    {
        Game match(arena);
        match.spawn_actor(1, Chassis::pilot, lane(-29));
        auto &seat = match.match_.roster[1];
        seat.vehicle = Chassis::medium;
        seat.landing = lane(-20);
        seat.drop = 1;
        match.step_control(1);
        auto &walker = match.squad_.at(1 + DominationMatch::seats).player;
        walker.dome = 582;
        match.spawn_actor(2, Chassis::pilot, lane(-17));
        match.spawn_actor(3, Chassis::pilot, lane(-23));
        for (int i = 0; i < 60; ++i)
            match.update_domes();
        require(std::abs(match.squad_.at(2).player.armor - 50.F) < .01F &&
                    match.squad_.at(3).player.armor == 100.F,
                "dome enemy infantry damage per second");
    }
    for (bool landing : {false, true}) {
        deploy(Chassis::heavy);
        game.spawn_actor(2, Chassis::pilot, lane(-31));
        game.spawn_actor(3, Chassis::pilot, lane(-39));
        for (int key : {2, 3})
            game.squad_.at(key).player.feet = p.feet + Vec3{0, 0, .7F};
        p.velocity = {};
        game.crush(false);
        require(game.squad_.at(2).player.armor == 100.F && !p.crunch, "stationary foot damage");
        if (!landing)
            p.velocity = Vec3{8, 0, 0};
        game.crush(landing);
        require(!game.squad_.at(2).player.armor && game.squad_.at(3).player.armor == 100.F &&
                    p.crunch && p.coreCharge == Player::pilotCharge,
                "enemy-only trample");
        game.crush(landing);
        require(p.coreCharge == Player::pilotCharge, "duplicate trample");
    }
    std::cout << "PASS dome infantry damage, idle feet, movement and landing team checks\n";
    for (auto type : {Chassis::pilot, Chassis::medium}) {
        deploy(Chassis::pilot);
        game.spawn_actor(2, type, lane(-24));
        auto &target = game.squad_.at(2);
        const auto direct = [&] {
            game.splash(target.player.feet, pilot_gun(sideWinderSlot).shot, target.entity);
        };
        const float hp = target.player.armor;
        direct();
        require(std::abs(hp - target.player.armor - (type == Chassis::pilot ? 33.4F : 50.F)) < .01F,
                "Side Winder direct damage");
        if (type == Chassis::pilot) {
            direct();
            require(target.player.armor > 0, "two rockets killed a full-health pilot");
            direct();
            require(!target.player.armor, "three rockets must kill a pilot");
        }
    }
    // Drive real damage, movement and scoring through the same code used by a match.
    for (auto type : deploymentOrder) {
        if (type == Chassis::pilot)
            continue;
        deploy(Chassis::medium);
        game.spawn_actor(2, type, lane(-27));
        auto &v = game.squad_.at(2);
        v.player.shieldTicks = 0;
        game.hit_player(v, 12000, ShotKind::rocket);
        require(!p.coreCharge && !game.match_.roster[1].points, "premature disable award");
        if (is_aircraft(type)) {
            require(!v.player.lastStand && v.player.critical == 180, "flight countdown");
            continue;
        }
        require(v.player.lastStand && v.player.armor == stand_health(type) && !v.player.critical,
                "class Last Stand health");
        game.exchange(v);
        game.restore_shield(frame(type).shield);
        game.exchange(v);
        require(v.player.armor == stand_health(type) + frame(type).shield,
                "Last Stand shield capacity");
        game.close_combat({.melee = true});
        require(!v.player.armor && p.meleeCooldown == 90 && game.match_.roster[1].points == 15 &&
                    p.coreCharge == Player::killCharge + Player::pilotCharge,
                "execution through shields");
        game.close_combat({.melee = true});
        require(game.match_.roster[1].points == 15, "duplicate execution credit");
    }
    for (auto type : {Chassis::light, Chassis::medium, Chassis::heavy}) {
        deploy(type);
        game.spawn_actor(2, Chassis::heavy, lane(-29));
        auto &v = game.squad_.at(2);
        const float before = v.player.armor;
        game.close_combat({.melee = true});
        require(before - v.player.armor == 250 + 100 * weight_class(type) && p.meleeCooldown == 90,
                "class punch damage");
    }
    deploy(Chassis::pilot);
    game.spawn_actor(2, Chassis::pilot, lane(-33));
    game.close_combat({.melee = true});
    require(!game.squad_.at(2).player.armor && p.meleeCooldown == 60, "pilot melee");
    deploy(Chassis::pilot);
    game.spawn_actor(2, Chassis::light, lane(-33));
    game.close_combat({.melee = true});
    require(game.squad_.at(2).player.armor == frame(Chassis::light).armor, "pilot hit a Titan");
    for (auto type : {Chassis::aircraft, Chassis::goliath}) {
        deploy(type);
        game.close_combat({.melee = true});
        require(!p.meleePose && !p.meleeCooldown, "flight melee");
    }
    deploy(Chassis::heavy);
    game.add_field(FieldKind::mine, lane(-30));
    auto &mineTest = game.effects_.back();
    require(game.damage_mine(mineTest.entity, 99) && mineTest.durability == 1 &&
                game.damage_mine(mineTest.entity, 1) && !mineTest.durability,
            "mine durability");
    std::cout << "PASS pilot melee, class punches, executions, flight exclusions and mine health\n";
    durability(Chassis::light, 1500, 500);
    require(p.ammo == 48 && p.lurch.stamina == 3 * Lurch::charge, "Vector starting kit");
    fire(60, 20, 15);
    const auto &rounds = game.tracers_;
    require(length(rounds[0].from - rounds[1].from) > .5F &&
                length(rounds[0].from - rounds[2].from) < .1F,
            "Vector did not alternate muzzles");
    game.tracers_.clear();
    const auto attacker = game.entities_.spawn({Vec3{0, 5, 0}});
    game.hurt(attacker, 750, 0, {});
    tick({.ability = {true, true, true}});
    require(game.tracers_.size() == 12 && p.dashBoostTicks == 600 && p.conversionTicks == 240,
            "Vector Ordinance, Tactical and Defensive");
    game.hurt(attacker, 300, 0, {1, 0, 0});
    require(p.shields.charge == 300 && p.armor == 1550, "Conversion repaired hull");
    game.hurt(attacker, 800, 0, {-1, 0, 0});
    require(p.shields.charge == 500 && p.armor == 1750, "Conversion overflow");
    for (int i = 0; i < 240; ++i)
        game.tick_abilities(p);
    game.hurt(attacker, 100, 0, {});
    require(p.shields.charge == 400 && p.dashBoostTicks == 360, "Conversion expiry");

    deploy(Chassis::light);
    game.credit_titan();
    require(p.coreCharge == Player::killCharge, "Core Titan kill credit");
    for (int i = 0; i < Player::coreCapacity-Player::killCharge-1; ++i)
        game.update_kit({});
    require(!p.core_ready(), "Core charged early");
    tick({.core = true});
    require(p.coreTicks == 900 && !p.coreCharge, "Overdrive charge or duration");
    fire(48, 48, 15);
    require(!p.ammo && p.reloadTicks == 76, "Overdrive bypassed magazine or reload");
    for (int i = 48; i < 900; ++i)
        game.tick_abilities(p);
    require(!p.coreTicks && p.primary_cycle() == 3, "Overdrive expiry");

    durability(Chassis::medium, 2000, 1000);
    require(p.magazine() == 30, "Orion magazine");
    fire(60, 10, 30);
    tick({.ability = {true, false, true}});
    for (int i = 0; i < 30; ++i)
        tick({});
    require(game.projectiles_.size() == 6 && p.cooldown[1] && p.cooldown[3], "Orion salvo");
    p.lurch.stamina = 0;
    tick({.ability = {false, true}});
    require(!p.cooldown[1] && !p.cooldown[3] && p.cooldown[2] && !p.lurch.stamina && p.ammo == 20,
            "Instant Reload changed primary, dash or wrong cooldown");
    deploy(Chassis::medium);
    p.coreCharge = Player::coreCapacity;
    tick({.core = true});
    require(p.escalated && p.magazine() == 35 && !p.coreCharge && !p.orionKills,
            "Escalation base capacity");
    fire(120, 23, 30);
    game.credit_titan();
    require(p.orionKills == 1 && p.magazine() == 36, "Escalation first credited kill");
    for (int i = 1; i < 50; ++i)
        game.credit_titan();
    require(p.magazine() == 110, "Escalation prematurely capped");
    p.ammo = p.magazine();
    for (int i = 0; i < 10; ++i)
        game.tick_abilities(p);
    fire(120, 73, 30);
    game.entities_.changeHealth(game.pilot_, -p.armor);
    game.resolve_damage(false, true);
    require(!p.escalated && !p.orionKills && p.magazine() == 30 && p.ammo <= 30,
            "Escalation survived destruction");

    deploy(Chassis::medium);
    game.spawn_actor(2, Chassis::light, lane(-15));
    auto &victim = game.squad_.at(2);
    p.firstPerson = true;
    game.hurt(victim.entity, 600, 0, {});
    game.fire(3);
    require(p.shields.charge == 800 && p.armor == 2800 && victim.player.shields.charge == 100,
            "Shield Lance did not transfer actual shield damage");
    victim.player.coreCharge = Player::coreCapacity - 1;
    game.hit_player(victim, 2000, ShotKind::ray);
    require(p.coreCharge==0 && victim.player.lastStand && victim.player.armor==400 && !victim.player.critical,"Last Stand entry");
    game.hit_player(victim,500,ShotKind::ray);
    require(!victim.player.armor && !victim.player.coreTicks && p.coreCharge==3456,
            "occupied walker final hit");

    durability(Chassis::heavy, 3500, 1500);
    fire(180, 5, 240);
    tick({.ability = {true, false, true}});
    require(game.projectiles_.size() == 1 && game.projectiles_[0].effect == ShotKind::cluster &&
                p.barrierTicks == 420,
            "Sledge cluster and barrier");
    const Vec3 front = barrier_center(p) + barrier_normal(p) * 10;
    const Vec3 back = barrier_center(p) - barrier_normal(p) * 10;
    const Vec3 above{0, 5, 0};
    require(game.blocked_by_barrier(front, back, {}) && !game.blocked_by_barrier(back, front, {}) &&
                !game.blocked_by_barrier(front + above, back + above, {}) &&
                !game.blocked_by_barrier(front, back, game.pilot_),
            "Weapon Shield facing, bounds or self-interception");
    deploy(Chassis::heavy);
    game.fire(2);
    require(game.effects_.size() == 2, "Sledge mine pair");
    const auto mine = game.effects_.front().point;
    game.spawn_actor(2, Chassis::pilot, mine);
    game.tick_ += 60;
    game.update_fields();
    require(game.effects_.size() == 2 && game.squad_.at(2).player.armor == 100,
            "pilot triggered a Titan mine");
    game.spawn_actor(2, Chassis::light, mine);
    ++game.tick_;
    game.update_fields();
    require(game.effects_.size() == 1 && game.squad_.at(2).player.armor == 1500,
            "armed mine failed to deal 500 damage");

    durability(Chassis::lynx, 1500, 1000);
    tick({.ability = {true, true, true}});
    require(game.projectiles_.empty() && p.scanTicks == 480 && p.cloakTicks == 360,
            "Lynx unlocked missile, scan or cloak");
    fire(120, 2, 400);
    require(!p.cloakTicks, "Longbow did not break cloak");
    durability(Chassis::viper, 2000, 1000);
    fire(60, 10, 36);
    durability(Chassis::aircraft, 1500, 1000);
    p.flight.grounded = false;
    tick({.ability = {false, true, true}, .core = true, .flare = true});
    require(game.projectiles_.size() == 1 && game.projectiles_.front().effect == ShotKind::napalm &&
                p.flareDebt == 600 && !p.coreCharge && !p.cloakTicks,
            "Dart bomb, flares or Core");
    fire(60, 5, 60);
    game.spawn_actor(2, Chassis::heavy, lane(-15));
    game.add_field(FieldKind::napalm, lane(-29, .25F));
    for (int second = 1; second <= 10; ++second) {
        game.tick_ += 60;
        game.update_fields();
        require(game.squad_.at(2).player.armor == 5000 - 40 * second,
                "Napalm fire radius or damage");
    }
    require(game.effects_.empty(), "Napalm fire exceeded ten seconds");
    durability(Chassis::goliath, 3500, 1500);
    game.populate_drones();
    auto &friendWing = game.drones_[0];
    auto &atLimit = game.drones_[Drone::combatCount / 2];
    auto &outside = game.drones_[Drone::combatCount / 2 + 1];
    auto &scout = game.drones_.back();
    friendWing.position = p.flight.position + Vec3{0, -75, 0};
    atLimit.position = p.flight.position + Vec3{120, -160, 0};
    outside.position = p.flight.position + Vec3{120, -161, 0};
    scout.position = p.flight.position + Vec3{0, -100, 0};
    p.coreCharge = Player::coreCapacity;
    game.core_input({.core = true});
    require(friendWing.health > 0 && !atLimit.health && outside.health > 0 &&
                !scout.health && !p.coreCharge, "EMP allegiance or 200 m sphere");

    const auto strike = [&](Chassis type) {
        deploy(type);
        p.coreCharge = Player::coreCapacity;
        tick({.core = true});
        tick({.fire = true, .confirmStrike = true, .strikeX = Arena::downtownExtent + 1});
        require(p.targeting && p.core_ready() && game.tracers_.empty() && game.effects_.empty(),
                "invalid strike consumed charge or fired a weapon");
        tick({.cancelStrike = true});
        require(!p.targeting && p.core_ready(), "cancelled strike spent Core");
        tick({.core = true});
        tick({.confirmStrike = true, .strikeX = -15, .strikeZ = laneZ});
        require(!p.targeting && !p.coreCharge && game.effects_.size() == 1,
                "valid strike did not commit");
        if (type == Chassis::heavy) {
            // Same ground, same detonation time. Survivors receive a single dose.
            game.add_field(FieldKind::fallout, game.effects_.front().point);
        }
        game.exchange(game.squad_[1]);
        return game.effects_.front().start;
    };
    const int warning = strike(Chassis::heavy);
    auto &sledge = game.squad_.at(1).player;
    sledge.feet = lane(-85);
    sledge.coreCharge = 480;
    game.spawn_actor(2, Chassis::heavy, lane(-10));
    game.spawn_actor(3, Chassis::pilot, lane(-25));
    game.spawn_actor(4, Chassis::medium, lane(40));
    const auto hp = [&](int id) { return game.squad_.at(id).player.armor; };
    game.tick_ = warning + 479;
    game.update_fields();
    require(hp(1) == 5000 && hp(2) == 5000, "TACTICAL NUKE landed early");
    ++game.tick_;
    game.update_fields();
    require(hp(1) == 5000 && !hp(2) && !game.squad_.at(2).player.critical && hp(3) == 100 && hp(4) == 3000,
            "TACTICAL NUKE lethality, emergency bypass, ally exemption or radius");
    game.spawn_actor(2, Chassis::heavy, lane(-10));
    for (int second = 1; second <= 120; ++second) {
        game.tick_ += 60;
        game.update_fields();
        require(hp(2) == 5000 - 5 * second && hp(3) == 100, "radiation damage or teams");
    }
    require(sledge.coreCharge == 480, "Tactical Nuke kill recharged Core");
    require(game.effects_.empty(), "radiation expiry");

    const int barrage = strike(Chassis::lynx);
    game.retire_actor(1);
    int impacts = 0;
    for (int age = 1; age <= 2880; ++age) {
        game.tick_ = barrage + age;
        game.sounds_ = {};
        game.update_fields();
        if (game.sounds_.blast) {
            require(age == 180 + 30 * impacts, "Mortar Barrage timing");
            ++impacts;
        }
    }
    require(impacts == 90 && game.effects_.empty(), "Mortar Barrage lifetime after death");
    Arena range(Arena::Layout::range);
    Game practice(range);
    durability(Chassis::ares, 2500, 1500);
    game.fire(1);
    require(game.projectiles_.size() == 1 && game.projectiles_.front().effect == ShotKind::impactEmp &&
                game.projectiles_.front().radius == 16.F && game.projectiles_.front().damage == 1000.F &&
                std::abs(length(game.projectiles_.front().velocity - Vec3{0, 10.F, 0}) - 116.F) < .01F &&
                p.cooldown[1] == 900, "Ares impact grenade range, drain or recharge");
    deploy(Chassis::ares);
    for (int i = 1; i < AresKit::spoolTicks; ++i)
        tick({.fire = true});
    require(p.ammo == 400 && game.tracers_.empty() && !game.sounds_.primary && !p.muzzleFlash,
            "Ares fired before spin-up");
    fire(60, 60, 500.F / 60.F);
    require(p.ammo == 340, "Ares belt consumption after spin-up");
    for (int i = 0; i < AresKit::spoolTicks; ++i)
        tick({});
    p.coreCharge = Player::coreCapacity;
    tick({.fire = true, .core = true});
    require(p.infinite_belt() && !game.sounds_.primary, "Barrage Core bypassed spin-up");
    for (int i = 1; i < AresKit::spoolTicks; ++i)
        tick({.focus = true});
    require(p.minigun_ready() && game.tracers_.size() == 60, "Ares pre-spin fired a round");
    fire(1, 2, 500.F / 60.F);
    require(p.ammo == 340, "Barrage Core spent belt ammo");

    practice.restart(Chassis::ares);
    const auto &ares = practice.player();
    for (int i = 0; i < 30; ++i)
        practice.step({.forward = 1, .sprint = true});
    const float sprint = -ares.velocity.z;
    for (int i = 0; i < AresKit::spoolTicks + 12; ++i)
        practice.step({.forward = 1, .focus = true, .sprint = true});
    const float spun = -ares.velocity.z;
    require(sprint > 10.F && std::abs(spun - sprint * .65F) < .01F && ares.ammo == 400,
            "Ares pre-spin movement or ammo");
    practice.step({.forward = 1, .fire = true, .sprint = true});
    require(ares.ammo == 399 && std::abs(-ares.velocity.z - spun) < .01F,
            "Ares failed to fire immediately from pre-spin");
    for (int i = 0; i < AresKit::spoolTicks; ++i)
        practice.step({.forward = 1, .sprint = true});
    require(!ares.spin && std::abs(-ares.velocity.z - sprint) < .01F,
            "Ares did not recover movement after spin-down");
    std::cout << "PASS Ares spin-up, pre-spin, Barrage Core and sprint " << sprint << " to "
              << spun << " m/s\n";

    const auto checkKick = [&](Chassis chassis, float expected, int weapon = 0) {
        practice.restart(chassis);
        for (int i = 0; i <= AresKit::spoolTicks && !practice.sounds().primary; ++i)
            practice.step({.fire = true, .weapon = weapon});
        const auto &shooter = practice.player();
        require(practice.sounds().primary && std::abs(shooter.aimKick - expected) < .000001F &&
                    std::abs(shooter.aimDrift - expected * .14F) < .000001F,
                "first-shot vertical or horizontal recoil");
    };
    checkKick(Chassis::light, .0048F);
    checkKick(Chassis::medium, .0081F);
    checkKick(Chassis::heavy, .0114F);
    checkKick(Chassis::lynx, .0186F);
    checkKick(Chassis::ares, .00072F);
    checkKick(Chassis::ion, .006F);
    checkKick(Chassis::viper, .0081F);
    checkKick(Chassis::aircraft, .003F);
    checkKick(Chassis::goliath, .0006F);
    checkKick(Chassis::goliath, .0057F, 1);
    checkKick(Chassis::goliath, .0141F, 2);
    checkKick(Chassis::pilot, pilot_gun(0).recoil.impulse);
    std::cout << "PASS Titan primary recoil across all chassis and unchanged pilot recoil\n";

    practice.restart(Chassis::heavy);
    practice.player_.coreCharge = Player::coreCapacity;
    practice.step({.core = true});
    {
        auto overhead = practice.camera();
        birch::DrawList scene, alpha, ui, foreground;
        draw_game(practice, overhead, scene, alpha, ui, foreground, 1280, 720);
        require(!ui.vertices.empty() && foreground.vertices.empty() &&
                    overhead.eye.y > 500.F &&
                    birch::ui::project_world_anchor(overhead, {1280, 720}, practice.player_.feet),
                "overhead targeting missing map, locator or projection");
    }
    practice.step({.cancelStrike = true});
    practice.add_field(FieldKind::fallout, practice.player_.feet);
    practice.tick_ += 479;
    practice.step({});
    require(practice.phase() == Phase::defeat && !practice.player_.armor,
            "TACTICAL NUKE left an active wreck at the firing range");

    // Quasar: Medium Atlas chassis, shared energy pool, Splitter Rifle + ADS 3-way Split Shot,
    // Laser Shot, Laser Tripwire, Vortex Shield catch-and-reflect, and Laser Core.
    durability(Chassis::ion, 2000, 1000);
    require(p.ammo == 40 && p.lurch.stamina == 2 * Lurch::charge &&
                p.ion.energy == IonKit::maxEnergy,
            "Quasar starting kit and full energy pool");
    fire(63, 9, 22);
    require(p.ion.energy == IonKit::maxEnergy, "Quasar hip-fire Splitter Rifle spent energy");
    // ADS Split Shot fires 3 horizontal bolts for 16 damage each and spends 45 energy.
    deploy(Chassis::ion);
    for (int i = 0; i < 30; ++i)
        p.focus.retarget(true), p.focus.advance(stepSeconds);
    game.tracers_.clear();
    tick({.focus = true, .fire = true});
    require(game.tracers_.size() == 3 && game.tracers_[0].payload.damage == 16.F &&
                p.ion.energy == IonKit::maxEnergy - IonKit::splitCost,
            "Quasar ADS Split Shot cadence, damage or energy cost");
    // Energy insufficient for Split Shot cleanly falls back to standard single bolt.
    p.ion.energy = IonKit::splitCost - 2;
    p.cooldown[0] = 0;
    game.tracers_.clear();
    tick({.focus = true, .fire = true});
    require(game.tracers_.size() == 1 && game.tracers_[0].payload.damage == 22.F,
            "Quasar Split Shot fallback on low energy");
    // Laser Shot: 55% energy, 300 damage hitscan beam; blocked when energy < 330.
    deploy(Chassis::ion);
    game.tracers_.clear();
    tick({.ability = {true, false, false}});
    require(game.tracers_.size() == 1 && game.tracers_.back().trail == Trail::beam &&
                game.tracers_.back().payload.damage == 300.F &&
                p.ion.energy == IonKit::maxEnergy - IonKit::laserCost,
            "Quasar Laser Shot beam or energy cost");
    p.cooldown[1] = 0;
    p.ion.energy = IonKit::laserCost - 2;
    game.tracers_.clear();
    tick({.ability = {true, false, false}});
    require(game.tracers_.empty(), "Quasar Laser Shot fired without enough energy");
    // Tripwire: 35% energy, 3-pylon line triggered by Pilot OR Titan for 400 damage.
    deploy(Chassis::ion);
    tick({.ability = {false, true, false}});
    require(game.effects_.size() == 1 && game.effects_.front().kind == FieldKind::tripwire &&
                p.ion.energy == IonKit::maxEnergy - IonKit::tripwireCost,
            "Quasar Tripwire placement or energy cost");
    const auto wirePoint = game.effects_.front().point;
    game.spawn_actor(2, Chassis::pilot, wirePoint);
    game.tick_ += 30;
    game.update_fields();
    require(game.effects_.empty() && game.squad_.at(2).player.armor <= 0.F,
            "Quasar Tripwire did not trigger on enemy pilot");
    // Vortex Shield: drains energy while raised, catches enemy fire, reflects 75% on release.
    deploy(Chassis::ion);
    tick({.ability = {false, false, true}});
    require(p.ion.vortex && !p.ion.vortexCount, "Quasar Vortex Shield activation");
    const Vec3 vFront = vortex_center(p) + vortex_normal(p) * 8.F;
    const Vec3 vBack = vortex_center(p) - vortex_normal(p) * 8.F;
    const auto foe = game.entities_.spawn({vFront});
    require(game.intercept_vortex(vFront, vBack, foe, 240.F, Color{1, .5F, 0, 1}) &&
                game.intercept_vortex(vFront, vBack, foe, 160.F, Color{1, .5F, 0, 1}) &&
                !game.intercept_vortex(vBack, vFront, foe, 100.F, Color{1, .5F, 0, 1}) &&
                !game.intercept_vortex(vFront, vBack, game.pilot_, 100.F, Color{1, .5F, 0, 1}),
            "Quasar Vortex Shield front-plane catch or self-exclusion");
    require(p.ion.vortexCount == 2 && std::abs(p.ion.vortexDamage - 400.F) < .01F,
            "Quasar Vortex Shield caught damage accounting");
    game.tracers_.clear();
    tick({.fire = true});
    require(!p.ion.vortex && !p.ion.vortexCount && game.tracers_.size() == 2 &&
                game.tracers_.front().payload.kind == ShotKind::vortexReturn &&
                std::abs(game.tracers_.front().payload.damage - 150.F) < .01F,
            "Quasar Vortex Shield release reflection");
    // Laser Core: 36-tick windup then 180-tick sustained chest beam dealing 600 DPS.
    deploy(Chassis::ion);
    p.coreCharge = Player::coreCapacity;
    tick({.core = true});
    require(p.coreTicks == IonKit::coreTotal && !p.coreCharge && !p.ion_laser_firing(),
            "Quasar Laser Core windup start");
    game.tracers_.clear();
    for (int i = 0; i < IonKit::coreWindup; ++i)
        tick({});
    require(p.ion_laser_firing() && !game.tracers_.empty() &&
                game.tracers_.back().payload.id == WeaponId::laserCore &&
                game.tracers_.back().payload.damage == 20.F &&
                game.tracers_.back().trail == Trail::beam,
            "Quasar Laser Core sustained chest beam");

    std::cout << "PASS Titan durability, firing rates, abilities, Core and strike timing\n";
}
