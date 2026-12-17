// Run on a populated Harbor host before any real sessions are admitted.
void check_drones(Game &host) {
    auto check = [](bool pass, const char *message) {
        if (!pass)
            throw std::runtime_error(message);
    };
    auto &air = host.drones_;
    check(air.size() == Drone::capacity &&
              std::ranges::count(air, true, &Drone::hornet) == Drone::hornets,
          "Harbor drone population");
    auto step = [&] {
        ++host.tick_;
        host.update_drones();
        for (const auto &d : air)
            check(birch::finite(d.position) && d.position.y <= d.ceiling() &&
                      d.health <= d.max_health() && (d.health > 0) == host.entities_.alive(d.id),
                  "drone ceiling, health or registry lifetime");
    };
    check(host.squad_.empty(), "drone check requires an empty host");
    auto &member = host.squad_[1];
    member.deployment = static_cast<int>(Chassis::goliath);
    host.add_member(1);
    auto &p = member.player;
    // Put a Hornet below a Goliath near the top of its flight band.
    auto &scout = air.front();
    scout.position = {-508, scout.ceiling() - 1.F, 0};
    scout.attackTicks = 0;
    host.entities_.setPosition(scout.id, scout.position);
    p.flight.position = {-500, flight::goliath.ceiling, 0};
    p.feet = p.flight.position - Vec3{0, 1.1F, 0};
    host.tick_ = 5;
    step();
    check(std::ranges::any_of(host.projectiles_,
                              [&](const auto &shot) { return shot.source == scout.id; }),
          "Hornet ignored high Goliath");
    for (const auto &pulse : host.projectiles_)
        host.entities_.destroy(pulse.id);
    host.projectiles_.clear();
    p.feet = AirRelay::location;
    step();
    check(!host.relay_.active() && !p.markedTicks, "aircraft triggered a ground relay");
    // During the Southbank pulse, the same exposed spot marks a pilot
    // but leaves aircraft alone.
    p.feet = {0, .12F, Arena::spacing * 2};
    p.flight.position = p.feet + Vec3{0, 1.1F, 0};
    host.tick_ = 10;
    step();
    check(!p.markedTicks, "Wasps marked a low Goliath");
    member.deployment = static_cast<int>(Chassis::pilot);
    host.add_member(1);
    p.feet = {0, .12F, Arena::spacing * 2};
    step();
    check(p.markedTicks > 0, "exposed pilot escaped Wasp scan");
    p.feet = AirRelay::location;
    step();
    check(!p.markedTicks && host.relay_.active_ticks() == AirRelay::duration &&
              host.sheltered(p.feet) && !host.sheltered(p.feet + Vec3{25, 0, 0}),
          "relay failed to protect its crossing");
    host.relay_.remaining = AirRelay::cooldown + 1;
    step();
    check(!host.sheltered(p.feet) && host.relay_.remaining == AirRelay::cooldown,
          "relay immediately retriggered");

    auto &wasp = air.at(Drone::hornets);
    auto &wing = air.at(Drone::hornets + 1);
    const auto old = wasp.id;
    host.exchange(member);
    host.damage(wasp, wasp.max_health());
    host.damage(wasp, wasp.max_health());
    host.exchange(member);
    check(!host.entities_.alive(old) && wing.scatterTicks > 0 && p.points == 1,
          "individual Wasp removal, scatter or duplicate award");
    host.tick_ = wasp.respawnTick - 1;
    step();
    check(!host.entities_.alive(old) && wasp.health == 0, "drone respawn near player");
    p.feet = {0, 0, 32};
    step();
    check(wasp.id != old && !host.entities_.alive(old) && wasp.health == wasp.max_health(),
          "stale Wasp lifetime on respawn");
    host.remove_member(1);
    host.entities_.drainFacts(host.facts_);
}
