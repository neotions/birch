void check_transports() {
    using M = DominationMatch;
    constexpr int firstGrunt = M::parkedLast + 1;
    auto expect = [](bool ok, const char *why) {
        if (!ok)
            throw std::runtime_error(why);
    };
    std::cout << "Checking ground convoys" << std::endl;
    for (auto map : {M::Map::downtown, M::Map::mountain, M::Map::eden, M::Map::fissure,
                     M::Map::olympus, M::Map::heavenfall}) {
        auto host = std::make_unique<BasinHost>(HarborTime::day, nullptr, true, map);
        auto &game = host->game_;
        auto &match = game.match_;
        match.stage = M::Stage::live;
        match.elapsed = 3599;
        game.step_convoys();
        expect(!game.convoys_[0].mule.active(), "early convoy");
        ++match.elapsed;
        game.step_convoys();
        std::cout << M::map_name(map) << std::endl;
        auto &c = game.convoys_[0];
        expect(c.mule.active() && game.convoys_[1].mule.active(), "Mule route");
        const auto advance = [&](int ticks) {
            while (ticks--) {
                ++game.tick_;
                ++match.elapsed;
                game.step_convoys();
            }
        };
        advance(1439);
        expect(!c.units[0].hull && c.mule.count == 2, "early ramp release");
        game.player_.actor = 2;
        game.player_.chassis = Chassis::pilot;
        game.emp_impact(c.mule.position, empGrenade, c.mule.id);
        advance(300);
        expect(!c.units[0].hull && !c.mule.stall, "EMP failed to hold ramp");
        advance(1);
        expect(c.units[0].hull && !c.units[1].hull, "first load");
        advance(179);
        expect(!c.units[1].hull, "second load too close");
        advance(90);
        for (const auto &fleet : game.convoys_)
            expect(fleet.units[0].hull && fleet.units[1].hull &&
                       fleet.mule.phase == Transport::returning, "incomplete deployment");
        if (map != M::Map::downtown && map != M::Map::heavenfall)
            continue;
        const auto grant = host->admit(host->issue_ticket(1, "Scout").value(), {}).grant.value();
        auto client = std::unique_ptr<BasinClient>(new BasinClient(host->arena_));
        client->grant_ = grant;
        auto sync = [&] { client->apply(host->snapshot(grant.session)); };
        sync();
        expect(client->view.convoys()[0].mule.released == 2 &&
                   client->view.convoys()[0].units[1].hull == Piston::armor, "late join cargo");
        const auto truck = c.mule.id;
        game.hit_convoy(truck, 3500, WeaponId::rocketLauncher);
        expect(!game.hit_convoy(truck, 3500, WeaponId::rocketLauncher) &&
                   c.units[0].hull && match.roster[2].points == 15, "Mule paid twice or lost units");
        auto &unit = c.units[1];
        const Vec3 middle = unit.feet + Vec3{0, .7F, 0};
        const auto rear = game.trace(middle - c.forward * 3, middle);
        expect(rear.entity == unit.id && rear.region == 1, "radiator missed");
        Tracer shot(middle - c.forward * 3, middle, {}, 0);
        shot.payload = pilot_gun(xm64Slot).shot;
        game.impact(shot, rear);
        expect(unit.hull == 550, "XM64 radiator damage");
        game.splash(middle, {"", ShotKind::rocket, {}, 0, 100, 0, WeaponId::rocketLauncher}, unit.id);
        expect(!unit.hull && match.roster[2].points == 19 && match.roster[2].meter == 19 &&
                   match.score[1] == (match.deathmatch ? 14 : 0), "Piston reward");
        sync();
        expect(!client->view.convoys()[0].units[1].hull && !client->view.convoys()[0].mule.active(),
               "stale Piston or Mule");
        match.elapsed = c.nextLaunch - 1;
        game.step_convoys();
        expect(!c.mule.active(), "early refill");
        advance(1);
        expect(c.mule.active() && c.mule.count == 1, "refill must reserve only the vacancy");
        advance(1439);
        game.hit_convoy(c.mule.id, 3500, WeaponId::rocketLauncher);
        advance(1);
        expect(!unit.hull && c.units[0].hull, "lost cargo escaped");
        match.elapsed = c.nextLaunch - 1;
        advance(1 + Convoy::approach + Convoy::ramp + Convoy::deploy + 360);
        expect(unit.hull && c.units[0].hull && lengthSquared(unit.feet - c.units[0].feet) >= 16.F,
               "replacement overlapped surviving Piston");
        game.start_match();
        expect(!c.units[0].hull && !c.mule.active() && c.nextLaunch == 3600, "round reset");
    }
    for (auto layout : {Arena::Layout::range, Arena::Layout::training, Arena::Layout::olympus,
                        Arena::Layout::superflat}) {
        Arena arena(layout);
        auto game = std::make_unique<Game>(arena, Chassis::pilot);
        auto &c = game->convoys_[1];
        expect(!c.mule.active(), "unexpected practice convoy");
        if (arena.olympus()) {
            game->start_second_shift();
            game->shift_.ticks = SecondShift::end - 1;
            game->shift_.jumped = SecondShift::plunge;
            game->step({});
        } else
            game->step({.convoy = true});
        expect(c.mule.active(), "missing offline convoy");
        for (int i = 0; i < 1700; ++i)
            game->step_convoys();
        expect(c.units[0].hull && c.units[1].hull, "offline deployment");
        if (arena.range()) {
            auto &p = c.units[0];
            p.remaining = 0;
            game->player_.feet = p.feet + c.forward * 9.F;
            game->player_.cloakTicks = 60;
            for (int i = 0; i < 60; ++i)
                game->step_piston(c, p);
            expect(!p.settle && !p.reload, "Piston acquired cloak");
            game->player_.cloakTicks = 0;
            const float before = game->player_.armor;
            for (int i = 0; i < 60; ++i)
                game->step_piston(c, p);
            expect(p.reload == 180 && game->player_.armor == before - 75 && game->player_.armor > 0,
                   "Piston direct shot");
        }
        if (!arena.olympus()) {
            game->step({.convoy = true});
            expect(!c.mule.active() && !c.units[0].hull && !game->drill_, "drill reset");
        }
    }
    bool edenPlayed = false;
    for (auto map :
         {M::Map::fissure, M::Map::mountain, M::Map::downtown, M::Map::eden, M::Map::eden}) {
        auto host = std::make_unique<BasinHost>(HarborTime::day, nullptr, true, map, edenPlayed);
        auto &g = host->game_;
        auto &m = g.match_;
        std::cout << "Route " << int(map) << std::endl;
        expect(m.map == map, "incorrect map");
        const auto ticket = host->issue_ticket(1, "Transport").value();
        BasinClient client(host->arena_);
        client.grant_ = host->admit(ticket, {}).grant.value();
        auto sync = [&] { client.apply(host->snapshot(client.grant_->session)); };
        m.stage = M::Stage::live;
        m.deathmatch = edenPlayed;
        edenPlayed = map == M::Map::eden;
        m.flags[1].owner = 0;
        m.flags[1].progress = M::full;
        auto step = [&](int ticks) {
            while (ticks--) {
                ++g.tick_;
                g.step_transports();
            }
        };
        for (int i = firstGrunt; i <= firstGrunt + 19; ++i)
            g.squad_.at(i).player.armor = 0;
        for (auto &d : g.drones_)
            if (d.slot % Drone::hornets < 8 && d.hornet())
                g.retire_drone(d);
        auto &v = g.transports_[0], &c = g.transports_[1];
        step(1);
        for (auto &t : g.transports_) {
            std::cout << t.team << " " << t.carrier << " hover " << t.hover.x << " " << t.hover.y
                      << " " << t.hover.z << std::endl;
            expect(t.phase == Transport::inbound && t.count == (t.carrier ? 8 : 10),
                   "missing flight");
        }
        if (map == M::Map::fissure)
            expect(std::abs(v.feet[0].y - fissure::crownY) < 1, "Crown missed");
        step(1199);
        expect(!v.released && !c.released, "early release");
        step(1);
        expect(v.released == 2 && c.released == 1, "first delivery");
        g.player_.actor = 2;
        g.emp_impact(v.position, empGrenade, v.id);
        sync();
        expect(client.view.transports()[0].stall == 180 && !v.shield && v.hull == 3000,
               "pilot EMP transport stall, shield or replication");
        g.hit_transport(v, 0, true);
        g.hit_transport(c, 0, true);
        step(299);
        sync();
        expect(std::abs(v.hover.y - v.position.y - 5.98F) < .02F, "emergency descent");
        const auto &remote = client.view.transports()[0];
        expect(remote.stall == 1 && remote.shield == 0 && remote.hull == 3000 &&
                   remote.released == 2 && !remote.riders[0].actor && c.released == 1 &&
                   g.squad_.at(firstGrunt).player.armor > 0,
               "EMP release or replication");
        step(2);
        sync();
        expect(client.view.transports()[0].riders[0].actor == firstGrunt + 4, "missing rider");
        step(36);
        expect(c.released == 3, "side bay cadence");
        g.player_.actor = 4;
        g.hit_transport(c, 3000);
        g.hit_transport(c, 3000);
        expect(m.roster[2].points == 5 && m.roster[4].points == 15 && m.roster[4].meter == 15 &&
                   m.score[1] == (m.deathmatch ? 10 : 0),
               "stacked awards");
        expect(g.drones_[2].health > 0 && g.drones_[3].health <= 0, "carrier payload");
        g.hit_transport(v, 3000);
        step(150);
        expect(g.squad_.at(firstGrunt + 4).player.armor > 0 && g.squad_.at(firstGrunt + 4).player.armor < 80 &&
                   g.squad_.at(firstGrunt + 8).player.armor <= 0,
               "fall damage");
        step(1650);
        expect(c.age == 0 && c.active() && v.active(), "destruction cooldown");
        step(1200 + 145 * 5 + 720);
        expect(!v.active() && !c.active() && g.squad_.at(firstGrunt + 18).player.armor > 0, "safe exit");
        g.start_match();
        expect(!v.active() && !v.available, "match reset");
        g.squad_.at(firstGrunt).player.armor = 0;
        step(1800);
        expect(!v.active(), "partial load early");
        step(1);
        expect(v.active() && v.count == 1, "partial load timeout");
        g.player_.actor = 2;
        step(400);
        auto hit = g.trace(v.position + Vec3{0, -18, 0}, v.position);
        expect(hit.entity == v.id, "approach trace");
        g.splash(hit.point, {"", ShotKind::rocket, {}, 0, 100, 4, WeaponId::rocketLauncher}, v.id);
        expect(v.shield == 0 && v.hull == 2900, "direct vehicle damage");
        g.player_.actor = 4;
        g.hit_transport(v, 2890);
        g.player_.actor = 6;
        g.hit_transport(v, 10);
        expect(m.roster[6].points == 10 && m.roster[4].points == 5 && m.roster[2].points == 5,
               "finisher below threshold");
        step(1800);
        expect(v.active(), "retry payload");
        step(1200 + 145);
        expect(v.phase == Transport::returning, "return phase");
        g.hit_transport(v, 3500);
        expect(v.phase == Transport::wreck && g.squad_.at(firstGrunt).player.armor > 0,
               "departure destruction");
        step(1800);
        g.squad_.at(firstGrunt).player.armor = 0;
        step(1801);
        expect(v.active(), "missing last flight");
        g.start_match();
        expect(!v.active(), "reset in flight");

        // Overflow must wait for the original flight and exactly 15 seconds
        // after exit, even when the first request has aged past 30 seconds.
        for (int id = firstGrunt; id <= firstGrunt + 20; id += 2)
            g.squad_.at(id).player.armor = 0;
        for (int slot = 0; slot < 9; ++slot)
            g.retire_drone(g.drones_[slot]);
        step(1);
        expect(v.count == 10 && c.count == 8, "overbooked transport");
        const int start = g.tick_;
        step(1200 + 288 + 720);
        expect(!c.active() && c.available == g.tick_ + 900, "carrier exit");
        step(899);
        expect(!c.active() && !v.active() && g.drones_[8].health <= 0, "cooldown bypass");
        step(1);
        expect(c.active() && c.count == 1 && c.manifest[0] == 8, "drone queue overflow");
        step(start + 1200 + 725 + 720 + 900 - g.tick_);
        expect(v.active() && v.count == 1 && v.manifest[0] == firstGrunt + 20, "grunt queue overflow");
        step(1200);
        g.player_.actor = 2;
        // Exercise the actual Goliath ability and the player weapon path.
        g.player_.chassis = Chassis::goliath;
        g.player_.flight.position = v.position + Vec3{0, 200, 0};
        g.player_.coreCharge = Player::coreCapacity;
        g.core_input({.core = true});
        expect(!g.player_.coreCharge && !v.shield && v.stall == 300 && v.damage[2] == 500,
               "Goliath EMP on VTOL");
        g.hit_transport(v, 3500);
        step(160);
        expect(g.squad_.at(firstGrunt + 20).player.armor <= 0, "high fall must be fatal");
        if (map == M::Map::eden && !m.deathmatch) {
            g.start_match();
            m.flags[4].owner = 1;
            m.flags[4].progress = -M::full;
            g.squad_.at(firstGrunt + 21).player.armor = 0;
            step(3200);
            auto at = g.squad_.at(firstGrunt + 21).player.feet;
            std::cout << "Terminal landing " << at.x << " " << at.y << " " << at.z << std::endl;
            expect(g.squad_.at(firstGrunt + 21).player.armor > 0 && length(at - m.flag_pos(4)) < 48.F,
                   "terminal approach");
        }
        g.start_match();
        for (int id = firstGrunt; id <= firstGrunt + 8; id += 2)
            g.squad_.at(id).player.armor = 0;
        step(1201);
        auto &shooter = g.squad_.at(2);
        shooter.player.feet = v.position - Vec3{0, 20, -10};
        shooter.player.selected = 2;
        shooter.player.ammo = 4;
        shooter.player.equipTicks = 0;
        g.exchange(shooter);
        const Vec3 aim = v.position - g.camera().eye;
        g.player_.yaw = std::atan2(aim.x, -aim.z);
        g.player_.pitch = std::atan2(aim.y, std::hypot(aim.x, aim.z));
        g.fire(0);
        g.exchange(shooter);
        for (int i = 0; i < 6; ++i)
            g.advance_rounds();
        expect(v.shield < 500 && v.damage[2] > 0, "sniper interception");
        std::cout << "PASS transport routes, EMP, payload, snapshots and awards" << std::endl;
    }
    std::cout << "PASS Piston and Mule routes, interception, drill, rewards and reset\n";
}
