void check_transports() {
    using M = DominationMatch;
    constexpr int firstGrunt = M::parkedLast + 1;
    auto expect = [](bool ok, const char *why) {
        if (!ok)
            throw std::runtime_error(why);
    };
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
}
