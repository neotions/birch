void check_heroes(Arena &arena) {
    const auto require = [](bool good, const char *reason) {
        if (!good)
            throw std::runtime_error(reason);
    };
    Input cast;
    cast.ability[0] = true;
    {
        Arena campusArena(Arena::Layout::range);
        auto training = std::make_unique<Game>(campusArena, Chassis::pilot);
        auto &g = *training;
        g.step(cast);
        require(!g.ability(0).readyAt, "full-health Stim spent a charge");
        g.practice_hero(Hero::doc);
        g.step(cast);
        for (int i = 1; i < 180; ++i)
            g.step({});
        require(g.player().armor == 100 && g.ability(0).readyAt == 1202, "Stim health or expiry");
        g.practice_hero(Hero::ghost);
        g.step(cast);
        require(g.player().cloakTicks == 480, "Cloak duration");
        g.step({.fire = true});
        require(!g.player().cloakTicks, "gunfire did not break Cloak");
        const auto dummy = g.targets().back().actor;
        g.practice_hero(Hero::echo);
        g.step(cast);
        require(g.revealed(int(dummy)) && !g.revealed(200), "range scan distance");
        g.practice_hero(Hero::dexter);
        g.step(cast);
        require(g.allies().at(dummy).jamUntil == g.tick() + 300, "range jammer");
        g.practice_hero(Hero::pixel);
        g.step(cast);
        const auto pos = g.doubles().begin()->second.body.feet;
        for (int t = 0; t < 20; ++t)
            g.step({});
        require(lengthSquared(pos - g.doubles().begin()->second.body.feet) > 1,
                "projection did not move");
        g.practice_hero(Hero::pyro);
        auto &target = g.squad_.at(dummy).player;
        const int ammo = g.player().ammo;
        g.player_.yaw = std::atan2(-4.F, 7.F);
        g.player_.pitch = -.09F;
        for (int t = 0; t < 30; ++t)
            g.step({.fire = true, .ability = {t == 0}});
        require(target.armor == 20 && g.player().ammo == ammo, "30 flame ticks or gun overlap");
        for (int t = 0; t < 120; ++t)
            g.step({});
        require(target.armor <= 0, "infantry burn did not finish at 120 ticks");
        const auto heavy = std::ranges::find_if(
            g.targets(), [](const auto &t) { return t.chassis == Chassis::medium; });
        require(heavy != g.targets().end(), "missing vehicle target");
        auto &walker = g.squad_.at(heavy->actor).player;
        walker.feet = g.player().feet + Vec3{0, 0, -8};
        const float armor = walker.armor;
        g.player_.yaw = 0;
        g.player_.pitch = .10F;
        for (int t = 0; t < 30; ++t)
            g.step({.fire = true});
        require(armor - walker.armor == 20 && !walker.burnUntil, "vehicle flame damage");
        std::cout << "PASS all six range abilities, 80 + 20 infantry and 20 vehicle damage\n";
    }
    auto world = std::make_unique<Game>(arena);
    auto &g = *world;
    g.start_match();
    auto &m = g.match_;
    m.stage = Match::Stage::live;
    g.tick_ = 120;
    const auto body = [&](int id) -> Player & { return g.squad_.at(id).player; };
    const auto activate = [&](int id, Hero choice) {
        m.roster[id].current.hero = choice;
        auto &slot = g.squad_.at(id);
        g.exchange(slot);
        g.use_hero(cast);
        g.exchange(slot);
    };
    const Vec3 origin = body(1).feet;
    for (int n : {2, 3, 4, 5, 6, 7, 8})
        body(n).feet = origin + Vec3{0, 0, -float(n)};
    body(3).feet = origin + Vec3{35, 0, 0};
    body(5).feet = origin + Vec3{35.1F, 0, 0};
    activate(2, Hero::ghost);
    activate(4, Hero::pixel);
    activate(1, Hero::echo);
    for (int subject : {2, 4, Game::doubleBase + 4})
        require(g.reveal_time(1, subject) == 240 && g.reveal_time(3, subject) == 240 &&
                    !g.reveal_time(5, subject),
                "Echo viewer set or double identity");
    body(5).feet = origin;
    body(3).feet = origin + Vec3{55, 0, 0};
    ++g.tick_;
    activate(6, Hero::dexter);
    require(!g.reveal_time(1, 2) && g.reveal_time(3, 2) == 239 && !g.reveal_time(5, 2),
            "jam erased another viewer or scan followed late ally");
    activate(5, Hero::pixel);
    require(!g.ability(5).readyAt, "jammed Split spent a charge");
    activate(5, Hero::pyro);
    require(g.ability(5).readyAt == g.tick_ + 1800, "jam blocked physical ability");
    const int deadline = g.ability(4).readyAt;
    m.roster[4].vehicle = Chassis::aircraft;
    g.board(4);
    require(g.doubles().contains(Game::doubleBase + 4) && g.ability(4).readyAt == deadline,
            "boarding erased a deployed double or reset cooldown");
    g.tick_ += 300;
    g.spawn_actor(2, Chassis::pilot, g.home_pad(2));
    activate(2, Hero::doc);
    require(g.ability(2).readyAt == 1620, "new body reset the cooldown");
    m.roster[7].human = m.roster[7].ready = m.roster[7].disconnected = true;
    activate(7, Hero::pixel);
    require(!g.ability(7).readyAt, "stand-in spent a human charge");
    g.tick_ = 840;
    g.step_heroes();
    require(g.doubles().empty() && !g.reveal_time(3, 2), "stale hero effect");
    auto &bot = body(8);
    for (int h = 0; h < int(Hero::count); ++h) {
        m.roster[8].current.hero = Hero(h);
        bot.armor = 40;
        Input decision;
        decision.fire = Hero(h) == Hero::pyro;
        g.bot_hero(decision, bot, &body(1), true);
        require(decision.ability[0], "bot missed an ability opportunity");
        bot.armor = 100;
        decision = {};
        g.bot_hero(decision, bot, nullptr, false);
        require(!decision.ability[0], "bot wasted a charge");
    }
    if (arena.downtown()) {
        g.restart(Chassis::pilot);
        m = {};
        m.stage = Match::Stage::live;
        g.tick_ = 119;
        g.spawn_actor(1, Chassis::pilot, {-3, -5.88F, 2.4F});
        g.spawn_actor(2, Chassis::pilot, {6, -5.88F, 2.4F});
        g.spawn_actor(3, Chassis::pilot, {-5, -5.88F, 2.4F});
        activate(2, Hero::pixel);
        auto &copy = g.doubles_.at(Game::doubleBase + 2).body;
        copy.feet.x = 3.F;
        const auto eye = body(1).feet + Vec3{0, 1.6F, 0};
        require(g.bot_target(1, eye) == &copy, "bot ignored a nearer projection");
        body(2).feet.z = -4.F;
        copy.feet = body(2).feet;
        copy.feet.z += .5F;
        activate(1, Hero::echo);
        ++g.tick_;
        require(!g.bot_target(1, eye) && g.bots_[1].target.searching &&
                    g.bots_[1].target.actor == copy.actor,
                "echo lost the decoy or granted a lock through the subway pillar");
        g.tick_ += 59;
        activate(3, Hero::echo);
        g.tick_ += 180;
        g.step_heroes();
        require(g.reveal_time(1, 2) == 60, "overlapping Echo expiry");
        g.spawn_actor(2, Chassis::pilot, {6, -5.88F, -4.F});
        require(!g.reveal_time(1, 2) && g.reveal_time(1, copy.actor) == 60,
                "scan transferred to new life or lost deployed projection");
        g.clear_hero(2);
        require(!g.bot_target(1, eye) && !g.bots_[1].target.actor, "stale decoy tracking");
        body(1).yaw = flight::halfPi;
        body(1).pitch = 0;
        body(2).feet = {6, -5.88F, 0};
        body(1).feet.z = 0;
        const auto hp = body(2).armor;
        auto &shooter = g.squad_.at(1);
        g.exchange(shooter);
        g.fire_flame();
        g.exchange(shooter);
        require(body(2).armor == hp && !body(2).burnUntil, "flame penetrated subway pillar");
        std::cout << "PASS bot deception, covered contacts, overlapping scans and flame cover\n";
    }
    if (arena.downtown()) {
        g.restart(Chassis::pilot);
        m = {};
        m.stage = Match::Stage::live;
        g.tick_ = 120;
        g.spawn_actor(1, Chassis::pilot, {-40, .12F, Match::spacing});
        activate(1, Hero::ghost);
        const int ready = g.ability(1).readyAt;
        require(body(1).cloakTicks && ready > g.tick_, "pre-boarding Cloak");
        auto &slot = g.squad_.at(1);
        slot.input = cast;
        slot.input.grapple = slot.input.slide = slot.input.sprint = true;
        m.roster[1].vehicle = Chassis::light;
        g.spawn_actor(1 + Match::seats, Chassis::light, {-35, .12F, Match::spacing});
        g.board(1);
        const auto &walker = slot.player;
        require(walker.chassis == Chassis::light && !walker.cloakTicks &&
                    !slot.input.ability[0] && !slot.input.grapple && !slot.input.slide &&
                    !slot.input.sprint && !g.ability(1).activeUntil && g.ability(1).readyAt == ready,
                "pilot state leaked through Vector boarding");
        const auto order = g.bot_input(1);
        require(order.sprint && !order.grapple && !order.slide && !order.lurch,
                "Vector travel did not use normal walker sprint");
        g.tick_ = ready;
        for (int h = 0; h < int(Hero::count); ++h) {
            m.roster[1].current.hero = Hero(h);
            Input drive = cast;
            drive.forward = 1;
            drive.sprint = drive.slide = drive.grapple = true;
            g.exchange(slot);
            g.advance_player(drive);
            g.perform_attacks(drive);
            g.exchange(slot);
            require(!walker.hook.active && !walker.traversal.sliding && !walker.cloakTicks &&
                        g.ability(1).readyAt == ready && !g.ability(1).activeUntil &&
                        g.doubles().empty(), "Vector used a pilot action");
            ++g.tick_;
        }
        std::cout << "PASS Vector boarding, walker sprint and all six pilot ability guards\n";
    }
    std::cout << "PASS hero sharing, jams, boarding, respawn, stand-ins, expiry and bot choices\n";
}
