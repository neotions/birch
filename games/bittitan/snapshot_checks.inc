// Exercise the actual named projection and reader at every cap simultaneously.
// Reserve even mutually exclusive fields (a hook, tracked points and kill view).
void BasinHost::check_snapshot(Arena &arena) {
    BasinHost host(HarborTime::night);
    BasinClient client(arena);
    auto &g = host.game_;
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
        p.collisionWarning = !i;
        p.lurch = {};
        p.hook.active = Hook::maxTicks;
        p.shieldTicks = 90;
        p.killerName = label;
        p.killGun = 2;
        p.killCamTicks = 210;
        p.targetCount = 3;
        p.targets.back() = {-100, 20, 42};
        p.flareDebt = 2 * Player::flareRecharge;
        p.nightVision = true;
        p.selected = i ? 1 : 2;
        p.warning = 2;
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
    if (std::ranges::count(v.tracers(), true, &Tracer::localLaunch) != 1 ||
        std::ranges::count(v.tracers(), Trail::charged, &Tracer::trail) != 1 ||
        std::ranges::count(v.bursts(), Contact::spall, &Burst::contact) != 1 ||
        v.bursts().back().contact != Contact::shieldBreak || v.bursts().back().life != 29 ||
        v.bursts().back().duration != Burst::breakTicks || p.breakFlash != 24 ||
        p.shields.delay != 240 || p.shields.charge != 610.F || !p.collisionWarning ||
        p.lastDamage != 125 ||
        v.allies().at(2).shields.charge != 151.F)
        throw std::runtime_error("Ground feedback tags failed to round-trip");
    if (v.drones().size() != Drone::capacity || !v.relay().active() ||
        v.drones().back().id != g.drones_.back().id ||
        length(v.drones().back().position - g.drones_.back().position) > .028F ||
        v.deaths().at(0).chassis != Chassis::goliath || v.deaths().at(1).chassis != Chassis::lynx ||
        v.deaths().at(0).hostile || !v.deaths().at(1).hostile || !v.deaths().at(0).explosion ||
        v.projectiles().at(0).effect != ShotKind::colossus || p.chassis != Chassis::goliath ||
        p.selected != 2 || !p.nightVision || p.warning != 2 || p.flare_charges() != 0 ||
        p.targetCount != 3 || p.targets.back().z != 42 || p.killerName.size() != maxName ||
        !p.killCamTicks || p.killGun != 2 || v.allies().size() != partySize - 1 ||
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
    snap.privatePayload.pop_back();
    reject(std::move(snap));
}
