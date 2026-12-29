// Keep the transport out of this test so input arrival can straddle a step exactly.
void BasinHost::check_turns() {
    for (bool downtown : {true, false}) {
        BasinHost host(HarborTime::day, {}, downtown);
        const auto grant = host.admit(host.issue_ticket(1, "Pilot").value(), {}).grant.value();
        const auto seat = host.seat_for(grant.actorId);
        auto &game = host.game_;
        if (downtown) {
            game.replace_seat(int(seat), "Pilot", Loadout{1, 5});
            game.match_.stage = Match::Stage::live;
        } else {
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

        // Pull the sight back onto target, then reverse in the same host tick. Neither
        // a snapshot before the tick nor the ACK may restore the cancelled recoil.
        auto &pilot = game.squad_.at(seat).player;
        const float yawAtRest = pilot.yaw;
        const float pitchAtRest = pilot.pitch;
        pilot.aimKick = .04F;
        pilot.aimDrift = -.01F;
        client.apply(host.snapshot(grant.session));
        receive(client.prepare_input({.yawDelta = -.01F, .pitchDelta = -.04F}, -1));
        receive(client.prepare_input({.yawDelta = .005F, .pitchDelta = .02F}, -1));
        const auto checkCorrection = [&] {
            check(yaw(), yawAtRest - .005F, "repeated yaw correction after recoil");
            check(client.view.player().pitch, pitchAtRest + .02F, "repeated pitch correction");
            check(client.view.player().aimKick, 0.F, "restored vertical recoil");
            check(client.view.player().aimDrift, 0.F, "restored horizontal recoil");
        };
        checkCorrection();
        client.apply(host.snapshot(grant.session));
        checkCorrection();
        host.pump();
        host.pump();
        client.apply(host.snapshot(grant.session));
        checkCorrection();
        if (!client.pending_.empty())
            throw std::runtime_error("Recoil correction not acknowledged");

        const int resumeTick = game.tick();
        if (downtown) {
            // Rejoin partway through a cooldown, a teammate's scan and a Split.
            game.abilities_[seat] = {resumeTick + 420, 1800};
            auto &copy = game.doubles_[Game::doubleBase + 2];
            copy = {game.squad_.at(2).player, resumeTick - 5, 1, true};
            copy.body.actor = Game::doubleBase + 2;
            game.scans_[seat].push_back({3, copy.body.actor, resumeTick + 47,
                                         {unsigned(copy.body.actor), unsigned(copy.born + 1)}});
        }
        const auto beforeResume = host.snapshot(grant.session);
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
        check(replacement.view.player().yaw, before - .1F,
              "Resume retained previous controller input");
        if (!replacement.pending_.empty())
            throw std::runtime_error("Resume did not acknowledge the new controller");
        if (downtown) {
            const int actor = Game::doubleBase + 2;
            const auto &view = replacement.view;
            const int current = view.tick();
            replacement.apply(beforeResume);
            if (current <= resumeTick || view.tick() != current ||
                view.ability(int(seat)).readyAt != resumeTick + 420 ||
                view.revealedUntil_[actor] != resumeTick + 47 ||
                view.doubles().at(actor).born != resumeTick - 5)
                throw std::runtime_error("Resume or reordered packet reset hero timers");
            std::cout << "PASS resumed cooldown, original Split age and remaining allied scan\n";
        }
        auto &slot = game.squad_.at(seat);
        // A co-op selection must survive a second packet in the same tick.
        // In a match, the confirmed kit wins even if the client requests an EMP.
        if (downtown)
            game.match_.roster[seat].current.ordnance = Loadout::stickySlot;
        receive(replacement.prepare_input(
            {.grenade = true, .grenadeSlot = downtown ? Loadout::empSlot : Loadout::stickySlot}, -1));
        receive(replacement.prepare_input({}, -1));
        for (int n = 0; n <= throwDuration - throwRelease; ++n) {
            host.pump();
            host.pump();
            replacement.apply(host.snapshot(grant.session));
            if (n == 0 && (replacement.view.player().throwSlot != Loadout::stickySlot ||
                           replacement.view.player().throwTicks != throwDuration))
                throw std::runtime_error("Sticky windup lost across snapshots");
        }
        const auto &shots = replacement.view.projectiles();
        if (!std::ranges::any_of(shots, [](const Projectile &shot) {
                return shot.effect == ShotKind::sticky && shot.life == stickyFuseTicks - 1;
            }))
            throw std::runtime_error("Sticky projectile or fuse lost in transit");
        std::cout << "PASS sticky input, windup and fuse replication\n";

        // A confirmation is a press, not held fire. Tie it to the controller's
        // actual body and discard its map deltas on the camera replay path.
        const auto sledge = [&] {
            if (downtown)
                game.spawn_actor(int(seat), Chassis::heavy,
                                 Match::flag(2, game.match_.map) + Vec3{0, .12F, 0});
            else {
                slot.deployment = int(Chassis::heavy);
                game.add_member(seat);
            }
            slot.player.coreCharge = Player::coreCapacity;
            slot.player.targeting = true;
            slot.player.strikePoint = {24.F, 1.F, -30.F};
            slot.input = {};
        };
        sledge();
        replacement.apply(host.snapshot(grant.session));
        if (!replacement.view.player().targeting || !replacement.view.player().core_ready() ||
            replacement.view.player().strikePoint != slot.player.strikePoint)
            throw std::runtime_error("Target selection state lost");
        const auto click = replacement.prepare_input({.yawDelta = .12F,
                                                      .fire = true,
                                                      .confirmStrike = true,
                                                      .strikeX = 24.F,
                                                      .strikeZ = -30.F},
                                                     -1);
        receive(click);
        receive(replacement.prepare_input({}, -1));
        if (!replacement.pending_.empty() || slot.input.fire || !slot.input.confirmStrike ||
            slot.input.strikeX != 24.F || slot.input.strikeZ != -30.F)
            throw std::runtime_error("Lost or replayed map input");
        receive(replacement.prepare_input({.cancelStrike = true}, -1));
        if (!slot.input.cancelStrike || slot.input.confirmStrike)
            throw std::runtime_error("Cancellation did not supersede confirmation");
        const auto delayed = replacement.prepare_input({.confirmStrike = true}, -1);
        sledge();
        receive(delayed);
        if (slot.input.confirmStrike)
            throw std::runtime_error("New deployment inherited strike confirmation");
        if (downtown) {
            // A slow client may still be uploading terrain when the opening ends.
            // Its previous-round packets must not take the seat away from the bot.
            const auto obsolete = replacement.prepare_input({.fire = true}, -1);
            auto &match = game.match_;
            match.score = {Match::target, 0};
            match.score_tick();
            const auto oldRound = match.round;
            for (int i = 0; i < Match::lobbyTicks + Match::openingTicks; ++i)
                host.step_game();
            receive(obsolete);
            if (!match.live() || match.round != oldRound + 1 ||
                !match.roster[seat].awaitingMap || game.squad_.at(seat).input.fire)
                throw std::runtime_error("Late map packet interrupted bot coverage");
            replacement.apply(host.snapshot(grant.session));
            if (replacement.view.ability(int(seat)).readyAt > replacement.view.tick() ||
                !replacement.view.doubles().empty() || replacement.view.revealed(Game::doubleBase + 2))
                throw std::runtime_error("Hero state carried into the next round");
            replacement.set_arena(*game.domArenas_[size_t(match.map)]);
            receive(replacement.prepare_input({}, -1));
            if (match.roster[seat].awaitingMap || !match.live() || match.elapsed)
                throw std::runtime_error("Map acknowledgement reset the round or kept the bot");
            std::cout << "PASS slow map handoff and stale round input rejection\n";
        }
        std::cout << "PASS " << (downtown ? "Downtown" : "City Roam")
                  << " preview, 40 late turns, delayed sweep, pitch, recoil reversal and resume\n";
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
        p.shields = {frame(p.chassis).shield - 125.F, 240};
        p.ammo = frame(p.chassis).magazine;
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
        if (i == 2 || i == 4) {
            p.chassis = i == 2 ? Chassis::light : Chassis::heavy;
            p.armor = frame(p.chassis).armor;
            p.shields = {frame(p.chassis).shield, 0};
            p.leftBarrel = i == 2;
            p.conversionTicks = i == 2 ? 240 : 0;
            p.barrierTicks = i == 4 ? 420 : 0;
        } else if (i == 3) {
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
    if (snap.publicPayload.size() > publicBudget || snap.privatePayload.size() > privateBudget)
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
        p.shields.delay != 240 || p.shields.charge != 1375.F || !p.collisionWarning ||
        p.lastDamage != 125 || v.allies().at(2).shields.charge != 875.F ||
        !v.allies().at(3).leftBarrel || v.allies().at(3).conversionTicks != 240 ||
        v.allies().at(5).barrierTicks != 420)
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
        v.allies().size() != partySize - 1 || v.allies().begin()->second.chassis != Chassis::lynx)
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
    badProtocol.publicPayload[0] = std::byte{0x25}; // 0.10.4 named protocol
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

    // A late join during overlapping strikes sees every active hazard, even
    // with full projectile, death, tracer and burst lists. Preserve long ages.
    g.tick_ = 8000;
    auto &orion = g.squad_.at(1).player;
    orion.chassis = Chassis::medium;
    orion.armor = frame(orion.chassis).armor;
    orion.shields.charge = frame(orion.chassis).shield;
    orion.selected = 0;
    orion.escalated = true;
    orion.orionKills = 50;
    orion.ammo = orion.magazine();
    for (unsigned i = 0; i < FieldEffect::capacity; ++i) {
        FieldEffect field{};
        field.kind = i ? static_cast<FieldKind>(i % 7) : FieldKind::fallout;
        field.start = i ? g.tick_ - 15 : g.tick_ - 7679;
        field.point = {float(i), 2.F, 51.F};
        field.seed = 0x80000000u + i;
        g.effects_.push_back(field);
    }
    auto full = host.snapshot(owner);
    client.apply(full);
    if (full.privatePayload.size() > payloadLimit || v.effects().size() != FieldEffect::capacity ||
        v.effects().front().start != g.effects_.front().start ||
        v.effects().back().seed != g.effects_.back().seed ||
        v.effects().back().point != g.effects_.back().point ||
        v.tracers().size() != snapshot_limits(FieldEffect::capacity).tracers ||
        v.bursts().size() != snapshot_limits(FieldEffect::capacity).bursts || !p.escalated ||
        p.orionKills != 50 || p.ammo != orion.ammo || p.ammo <= 100)
        throw std::runtime_error("Field priority, age or enhanced capacity lost on the wire");
    auto unknownField = full;
    unknownField.privatePayload[4] = std::byte{0xff};
    reject(std::move(unknownField));
    full.privatePayload[0] = static_cast<std::byte>(FieldEffect::capacity + 1);
    reject(std::move(full));

    // Ion 4-bit chassis ID, shared energy pool, Vortex Shield and Laser Core round-trip.
    auto &ion = g.squad_.at(1).player;
    ion = Player{};
    ion.chassis = Chassis::ion;
    ion.armor = frame(Chassis::ion).armor;
    ion.shields.charge = frame(Chassis::ion).shield;
    ion.ammo = frame(Chassis::ion).magazine;
    ion.ion.energy = 345;
    ion.ion.vortex = true;
    ion.ion.vortexCount = 5;
    ion.ion.vortexDamage = 480.F;
    ion.coreTicks = IonKit::coreDuration;
    g.deaths_.front().chassis = Chassis::ion;
    const auto ionSnap = host.snapshot(owner);
    client.apply(ionSnap);
    if (v.player().chassis != Chassis::ion || v.player().ion.energy != 345 ||
        !v.player().ion.vortex || v.player().ion.vortexCount != 5 ||
        v.player().ion.vortexDamage != 480.F || v.player().coreTicks != IonKit::coreDuration ||
        v.deaths().front().chassis != Chassis::ion)
        throw std::runtime_error("Ion 4-bit chassis or energy kit failed to round-trip");

    auto &viper = g.squad_.at(1);
    viper.player = Player{};
    viper.player.chassis = Chassis::viper;
    viper.player.armor = frame(Chassis::viper).armor;
    viper.player.shields.charge = frame(Chassis::viper).shield;
    viper.player.ammo = frame(Chassis::viper).magazine;
    g.projectiles_.clear();
    g.bursts_.clear();
    g.exchange(viper);
    g.launch_skyfall();
    g.fire(3);
    g.exchange(viper);
    client.apply(host.snapshot(owner));
    const auto pulse = std::ranges::find(v.bursts(), Contact::jamWave, &Burst::contact);
    if (v.player().coreTicks != ViperKit::swarmTicks ||
        std::ranges::count(v.projectiles(), ShotKind::interceptor, &Projectile::effect) != ViperKit::swarmSize ||
        pulse == v.bursts().end() || pulse->radius != ViperKit::jammer ||
        pulse->life != ViperKit::waveTicks)
        throw std::runtime_error("Viper swarm or jammer did not reach its owner");
}
