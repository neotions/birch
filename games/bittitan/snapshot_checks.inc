// Keep the transport out of this test so input arrival can straddle a step exactly.
void BasinHost::check_turns() {
    for (bool downtown : {true, false}) {
        BasinHost host(HarborTime::day, {}, downtown);
        const auto grant = host.admit(host.issue_ticket(1, "Pilot").value(), {}).grant.value();
        const auto seat = host.seat_for(grant.actorId);
        auto &game = host.game_;
        if (downtown)
            game.replace_seat(int(seat), "Pilot", Loadout{1, 5});
        else {
            game.squad_.at(seat).deployment = int(Chassis::pilot);
            game.add_member(seat);
        }
        BasinClient client(host.arena_);
        client.grant_ = grant;
        client.apply(host.snapshot(grant.session));
        auto receive = [&](const ActorInputWire &msg) {
            host.input(grant.session, msg.sequence, msg.payload);
        };
        auto yaw = [&](Input pending = {}) {
            const auto camera = client.view.camera(pending);
            const auto aim = camera.target - camera.eye;
            return std::atan2(aim.x, -aim.z);
        };
        auto check = [](float actual, float expected, const char *message) {
            if (std::abs(flight::wrap(actual - expected)) > .00015F)
                throw std::runtime_error(message);
        };
        const float start = yaw();
        check(yaw({.yawDelta = .2F}), start - .2F, "Unsent pilot turn was not previewed");
        check(yaw(), start, "Preview changed simulation state");

        // Force a snapshot between receipt and simulation, including after yaw wraps.
        for (int i = 0; i < 40; ++i) {
            host.pump();
            const float expected = yaw() - .12F;
            receive(client.prepare_input({.yawDelta = .12F}, -1));
            host.pump();
            client.apply(host.snapshot(grant.session));
            check(yaw(), expected, "Snapshot rolled back an unprocessed turn");
            if (client.pending_.size() != 1)
                throw std::runtime_error("Premature turn acknowledgment");
            host.pump();
            client.apply(host.snapshot(grant.session));
            check(yaw(), expected, "Turn applied twice");
            if (!client.pending_.empty())
                throw std::runtime_error("Processed turn was not acknowledged");
            host.pump();
        }

        // Constant input, alternating arrival phase, snapshots delayed by one interval.
        std::optional<GameSnapshotWire> previous;
        constexpr float turn = std::numbers::pi_v<float> / 60.F;
        const float base = yaw();
        for (int i = 0; i < 10; ++i) {
            auto wire = client.prepare_input({.yawDelta = turn}, -1);
            if (i % 2)
                receive(wire);
            host.pump();
            if (!(i % 2))
                receive(wire);
            host.pump();
            if (previous)
                client.apply(*previous);
            previous = host.snapshot(grant.session);
            check(yaw(), base - (i + 1) * turn, "Uneven camera steps during constant turn");
        }
        client.apply(*previous);
        check(yaw(), base - 10 * turn, "Delayed turn ended at the wrong angle");
        receive(client.prepare_input({.pitchDelta = 1.4F}, -1));
        host.pump();
        host.pump();
        receive(client.prepare_input({.pitchDelta = .2F}, -1));
        receive(client.prepare_input({.pitchDelta = -.2F}, -1));
        host.pump();
        client.apply(host.snapshot(grant.session));
        check(client.view.player().pitch, 1.28F, "Batched pitch reversal lost its clamp");
        if (!client.pending_.empty())
            throw std::runtime_error("Turn queue did not drain");

        const auto before = yaw();
        receive(client.prepare_input({.yawDelta = .25F}, -1));
        const auto resumed = host.scheduler_.resume_session(grant.session, grant.resumeProof.token);
        BasinClient replacement(host.arena_);
        replacement.grant_ = resumed.grant.value();
        replacement.apply(host.snapshot(grant.session));
        receive(replacement.prepare_input({.yawDelta = .1F}, -1));
        host.pump();
        host.pump();
        replacement.apply(host.snapshot(grant.session));
        check(replacement.view.player().yaw, before - .1F, "Resume retained previous controller input");
        if (!replacement.pending_.empty())
            throw std::runtime_error("Resume did not acknowledge the new controller");
        std::cout << "PASS " << (downtown ? "Downtown" : "Cinder Harbor")
                  << " preview, 40 late turns, delayed sweep, pitch and resume\n";
    }
}

// Exercise the actual named projection and reader at every cap simultaneously.
// Reserve even mutually exclusive fields (a hook, tracked points and kill view).
void BasinHost::check_snapshot(Arena &arena) {
    BasinHost host(HarborTime::night);
    BasinClient client(arena);
    auto &g = host.game_;
    g.tick_ = 100;
    SessionId owner{};
    birch::EntityHandle shooter{};
    for (unsigned i = 0; i < partySize; ++i) {
        const std::string label(maxName, static_cast<char>('A' + i));
        const auto grant = host.admit(host.issue_ticket(1 + i, label).value(), {}).grant.value();
        auto &p = g.squad_.at(grant.actorId).player;
        if (!i) {
            owner = grant.session;
            shooter = g.squad_.at(grant.actorId).entity;
        }
        p.chassis = i ? Chassis::lynx : Chassis::goliath;
        p.armor = frame(p.chassis).armor - 125.F;
        p.shields = {TitanShield::capacity(frame(p.chassis).armor) - 125.F, 240};
        p.breakFlash = 24;
        p.lastDamage = 125;
        if (!i) {
            p.record_damage({0, 0, 1}, 92);
            p.record_damage({1, 0, 0}, 96);
            p.record_damage({0, 0, -1}, 98);
            p.record_damage({0, 0, -1}, 100);
        }
        p.collisionWarning = !i;
        p.lurch = {};
        p.hook.active = Hook::maxTicks;
        p.shieldTicks = 90;
        p.killerName = label;
        p.killGun = 2;
        p.killWeapon = WeaponId::colossus;
        p.killCamTicks = 210;
        p.targetCount = 3;
        p.targets.back() = {-100, 20, 42};
        p.flareDebt = 2 * Player::flareRecharge;
        p.nightVision = true;
        p.selected = i ? 1 : 2;
        p.warning = 2;
        if (i == 3) {
            p.chassis = Chassis::pilot;
            p.armor = frame(p.chassis).armor;
            p.shields = {};
            p.beamCharge = chargeTicks - 1;
        }
    }
    g.relay_.remaining = AirRelay::cycle;
    for (auto &d : g.defenders_)
        d.feet = {};
    g.projectiles_.resize(maxShots);
    g.projectiles_.front().effect = ShotKind::colossus;
    g.bursts_.resize(maxBursts);
    for (unsigned i = 0; i < maxTracers; ++i)
        g.tracers_.emplace_back(Vec3{}, Vec3{}, Color{}, 0);
    g.tracers_.front().trail = Trail::charged;
    g.tracers_.front().source = shooter;
    g.tracers_[1].trail = Trail::beam;
    g.tracers_[1].life = Tracer::beamTicks - 2;
    g.tracers_.back().source = shooter;
    g.tracers_.back().age = 1;
    g.bursts_.front().contact = Contact::spall;
    g.bursts_.back() = {{}, {}, 4.F, 29, Burst::breakTicks, Contact::shieldBreak};
    g.deaths_.resize(TitanDeath::capacity);
    for (unsigned i = 0; i < TitanDeath::capacity; ++i)
        g.deaths_[i] = {{}, 0, i % 2 ? Chassis::lynx : Chassis::goliath, i % 2 != 0, true, i};
    auto snap = host.snapshot(owner);
    if (snap.publicPayload.size() != publicBudget || snap.privatePayload.size() != privateBudget)
        throw std::runtime_error("Airspace snapshot budget changed");
    client.apply(snap);
    const auto &v = client.view;
    const auto &p = v.player();
    if (p.incoming[0].tick != 100 || p.incoming[0].direction != Vec3{0, 0, -1} ||
        p.incoming[1].tick != 96 || p.incoming[2].tick != 92 || v.allies().at(2).incoming[0].tick)
        throw std::runtime_error("Private crossfire directions or burst grouping");
    const auto beam = std::ranges::find(v.tracers(), Trail::beam, &Tracer::trail);
    if (beam == v.tracers().end() || beam->life != Tracer::beamTicks - 2 ||
        v.allies().at(4).beamCharge != chargeTicks - 1)
        throw std::runtime_error("Pilot charge and beam failed to round-trip");
    if (std::ranges::count(v.tracers(), true, &Tracer::localLaunch) != 1 ||
        std::ranges::count(v.tracers(), Trail::charged, &Tracer::trail) != 1 ||
        std::ranges::count(v.bursts(), Contact::spall, &Burst::contact) != 1 ||
        v.bursts().back().contact != Contact::shieldBreak || v.bursts().back().life != 29 ||
        v.bursts().back().duration != Burst::breakTicks || p.breakFlash != 24 ||
        p.shields.delay != 240 || p.shields.charge != 475.F || !p.collisionWarning ||
        p.lastDamage != 125 || v.allies().at(2).shields.charge != 220.F)
        throw std::runtime_error("Ground feedback tags failed to round-trip");
    if (v.drones().size() != Drone::capacity || !v.relay().active() ||
        v.drones().back().id != g.drones_.back().id ||
        length(v.drones().back().position - g.drones_.back().position) > .028F ||
        v.deaths().at(0).chassis != Chassis::goliath || v.deaths().at(1).chassis != Chassis::lynx ||
        v.deaths().at(0).hostile || !v.deaths().at(1).hostile || !v.deaths().at(0).explosion ||
        v.projectiles().at(0).effect != ShotKind::colossus || p.chassis != Chassis::goliath ||
        p.selected != 2 || !p.nightVision || p.warning != 2 || p.flare_charges() != 0 ||
        p.targetCount != 3 || p.targets.back().z != 42 || p.killerName.size() != maxName ||
        !p.killCamTicks || p.killGun != 2 || p.killWeapon != WeaponId::colossus ||
        v.allies().size() != partySize - 1 ||
        v.allies().begin()->second.chassis != Chassis::lynx)
        throw std::runtime_error("Airspace snapshot failed to round-trip");
    auto reject = [&](GameSnapshotWire bad) {
        try {
            client.apply(bad);
        } catch (const std::runtime_error &) {
            return;
        }
        throw std::runtime_error("Accepted malformed airspace snapshot");
    };
    auto duplicate = snap;
    duplicate.publicPayload[duplicate.publicPayload.size() - droneBytes] = std::byte{0};
    reject(std::move(duplicate));
    auto badProtocol = snap;
    badProtocol.publicPayload[0] = std::byte{0x22}; // 0.10.2 protocol word must be rejected
    reject(std::move(badProtocol));
    snap.privatePayload.pop_back();
    reject(std::move(snap));
    g.tick_ += DamageBearing::lifetime;
    client.apply(host.snapshot(owner));
    if (v.player().incoming.front().tick)
        throw std::runtime_error("Expired incoming fire in late snapshot");
    auto &other = g.squad_.at(2).player;
    other.feet = v.player().feet + Vec3{6, 0, 0};
    other.muzzleFlash = 5;
    ++g.tick_;
    client.apply(host.snapshot(owner));
    if (!v.sounds().incoming || v.sounds().hostilePort != other.feet)
        throw std::runtime_error("Nearby gunfire silent on observer");
    --other.muzzleFlash;
    ++g.tick_;
    client.apply(host.snapshot(owner));
    if (v.sounds().incoming)
        throw std::runtime_error("Repeated remote gunfire from a single shot");
}
