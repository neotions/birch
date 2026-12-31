void check_assault_network() {
    auto host = std::make_unique<BasinHost>(BasinHost::AssaultRoom{});
    auto join = [&](Arena &arena, unsigned account) {
        const auto token = host->issue_ticket(account, "Pilot" + std::to_string(account)).value();
        const auto invite =
            birch::identity::encode_opaque_invite({"127.0.0.1", host->port(), token});
        return std::make_unique<BasinClient>(arena, invite);
    };
    Arena first(Arena::Layout::assaultView), second(Arena::Layout::assaultView);
    auto a = join(first, 1);
    auto b = join(second, 2);
    auto pump = [&] {
        host->pump();
        a->poll();
        b->poll();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    };
    for (int i = 0; i < 300 && (!a->ready() || !b->ready()); ++i)
        pump();
    if (!a->ready() || !b->ready() || host->online() != 2 ||
        a->view.local_pilot() == b->view.local_pilot())
        throw std::runtime_error("Assault admission");
    Input left, right;
    left.loadout = 78;
    right.loadout = 15;
    a->send(left);
    b->send(right);
    for (int i = 0; i < 48; ++i)
        pump();
    for (const auto *client : {a.get(), b.get()}) {
        const auto &view = client->view;
        const auto &state = *view.assault_state();
        if (view.match().roster[a->view.local_pilot()].next.primary != 7 ||
            view.match().roster[b->view.local_pilot()].next.primary != 1 ||
            state.time !=
                host->world().assault_state()->time + host->world().tick() - view.tick() ||
            state.stage != host->world().assault_state()->stage ||
            (view.local_pilot() == 2 && view.allies().at(1).feet.z >= -1024.F))
            throw std::runtime_error("Assault shared objective, loadouts or spawn range");
    }
    // Put both clients within interest range and destroy a real gallery vessel.
    auto &world = host->game_;
    world.assault_->stage = 1;
    world.assault_->line = 1;
    for (const auto *client : {a.get(), b.get()})
        world.assault_spawn(client->view.local_pilot(), Chassis::pilot);
    const auto &tank = world.assault_->tanks.front();
    world.damage_tanks(tank.entity, tank.health, tank.site.pos);
    world.resolve_tanks();
    // Also replay the previous host's unscaled wire value alongside this effect.
    world.burst(tank.site.pos, {1.F, .4F, .1F, 1.F}, 90.F, Contact::standard, 7.F);
    for (int i = 0; i < 12; ++i)
        pump();
    for (const auto *client : {a.get(), b.get()}) {
        const auto &view = client->view;
        const auto arrived = [&](float radius, float scale) {
            return std::ranges::any_of(view.bursts(), [&](const Burst &burst) {
                return burst.radius == radius && burst.scale == scale &&
                       burst.life > Burst::impactTicks && burst.life <= burst.duration;
            });
        };
        if (view.assault_state()->tanks.front().solid ||
            !arrived(tank.blastRadius, tank.blastScale) || !arrived(90.F, 7.F))
            throw std::runtime_error("Assault tank destruction or burst snapshot");
    }
    // Exercise normal combat credit on the host, then check both perspectives.
    const int source = a->view.local_pilot(), victim = b->view.local_pilot();
    auto &shooter = world.squad_.at(source);
    auto &target = world.squad_.at(victim);
    target.player.shieldTicks = 0;
    const int fired = world.tick();
    world.exchange(shooter);
    world.hit_player(target, 5000.F, ShotKind::ray, true, 0, {1, 0, 0}, WeaponId::sniper);
    world.exchange(shooter);
    const auto receivedKill = [&](const Game &game) {
        return std::ranges::any_of(game.match().feed, [&](const auto &kill) {
            return kill.source == source && kill.victim == victim && kill.tick == fired &&
                   kill.weapon == WeaponId::sniper && kill.destroyed == Chassis::pilot;
        });
    };
    if (target.player.armor > 0 || !receivedKill(world))
        throw std::runtime_error("Assault pilot kill missing from host feed");
    for (int i = 0; i < 48 && (!receivedKill(a->view) || !receivedKill(b->view)); ++i)
        pump();
    if (!receivedKill(a->view) || !receivedKill(b->view))
        throw std::runtime_error("Assault kill feed missing on attacker or victim client");
    // Finish the round on the same sockets after receiving both blast formats.
    world.assault_->stage = 6;
    world.assault_->line = 0;
    world.assault_->targets.front().hp = 0;
    for (int i = 0; i < 16; ++i)
        pump();
    for (const auto *client : {a.get(), b.get()}) {
        const auto &view = client->view;
        const auto expected = Match::team(view.local_pilot()) ? Phase::defeat : Phase::victory;
        if (view.phase() != expected || view.assault_state()->stage != 6 ||
            view.assault_state()->targets.front().hp != 0)
            throw std::runtime_error("Assault final objective");
    }
    const auto round = world.match().round;
    for (int i = 0; i < 1230; ++i)
        pump();
    for (const auto *client : {a.get(), b.get()}) {
        const auto &view = client->view;
        if (view.phase() != Phase::active || view.match().round != round + 1 || receivedKill(view) ||
            view.assault_state()->stage != 0 || view.assault_state()->targets.front().hp <= 0 ||
            view.match().roster[a->view.local_pilot()].next.primary != 7 ||
            view.match().roster[b->view.local_pilot()].next.primary != 1)
            throw std::runtime_error("Assault next round");
    }
    for (unsigned i = 3; i <= assault::MatchState::pilots; ++i)
        if (!host->issue_ticket(i, "Pilot" + std::to_string(i)))
            throw std::runtime_error("Assault capacity");
    if (host->issue_ticket(13, "Extra"))
        throw std::runtime_error("Assault overbooked");
    std::cout << "PASS Assault two clients, objective clock, remote positions, kits, kill feed, results, "
                 "restart and capacity "
              << a->publicBytes << "/" << a->privateBytes << std::endl;
}
