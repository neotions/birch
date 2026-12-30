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
    // Complete the final objective on the host, then verify both perspectives and
    // the next round without reconnecting either socket.
    auto &world = host->game_;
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
        if (view.phase() != Phase::active || view.match().round != round + 1 ||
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
    std::cout << "PASS Assault two clients, objective clock, remote positions, kits, results, "
                 "restart and capacity "
              << a->publicBytes << "/" << a->privateBytes << std::endl;
}
