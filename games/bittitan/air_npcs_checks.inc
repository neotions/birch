// Run on a populated Harbor host before any real sessions are admitted.
void check_drones(Game &host) {
    auto check = [](bool pass, const char *message) {
        if (!pass)
            throw std::runtime_error(message);
    };
    auto &air = host.drones_;
    check(air.size() == Drone::capacity && std::ranges::count(air, true, &Drone::hornet) == 24 &&
              std::ranges::count(air, true, &Drone::harpoon) == 2 &&
              std::ranges::count(air, true, &Drone::locust) == 48,
          "Harbor drone population");
    for (int slot = 0; slot < Drone::hornets / 2; ++slot)
        check(length(air[slot].position - air[slot + Drone::hornets / 2].position) > 100.F,
              "second Hornet patrol duplicated the original route");
    auto step = [&] {
        ++host.tick_;
        host.update_drones();
        for (const auto &d : air)
            check(birch::finite(d.position) && d.position.y <= d.ceiling() &&
                      length(d.velocity) <=
                          (d.hornet() ? 16.F : d.harpoon() ? air_rules::harpoonDive : 10.F) + .01F &&
                      d.health <= d.max_health() && (d.health > 0) == host.entities_.alive(d.id),
                  "drone speed, ceiling, health or registry lifetime");
    };
    check(host.squad_.empty(), "drone check requires an empty host");
    auto &member = host.squad_[1];
    member.deployment = static_cast<int>(Chassis::goliath);
    host.add_member(1);
    auto &p = member.player;
    // A Hornet ready to shoot passes up a gunship even in a head-on pass.
    auto &scout = air.front();
    scout.position = {-508, scout.ceiling() - 1.F, 0};
    scout.velocity = {0, 10, 0};
    scout.attackTicks = 0;
    host.entities_.setPosition(scout.id, scout.position);
    p.flight.position = {-500, flight::goliath.ceiling, 0};
    p.feet = p.flight.position - Vec3{0, 1.1F, 0};
    host.tick_ = 5;
    step();
    check(scout.ceiling() == 350.F && host.projectiles_.empty(), "Hornet fired up at Goliath");
    p.flight.position = {-430, 350, 0};
    scout.velocity = {10, 0, 0};
    host.tick_ = 11;
    step();
    check(host.projectiles_.empty(), "Hornet pursued gunship at fighter altitude");
    member.deployment = static_cast<int>(Chassis::aircraft);
    host.add_member(1);
    p.flight.grounded = false;
    p.flight.position = {-430, 350, 0};
    host.tick_ = 17;
    step();
    check(std::ranges::any_of(host.projectiles_,
                              [&](const auto &shot) { return shot.source == scout.id; }),
          "Hornet ignored Dart at fighter ceiling");
    check(std::abs(length(scout.steering) - 16.F) < .01F &&
              length(scout.steering) < frame(Chassis::aircraft).speed,
          "Hornet pursuit should fall behind a cruising Dart");
    member.deployment = static_cast<int>(Chassis::goliath);
    host.add_member(1);
    for (const auto &pulse : host.projectiles_)
        host.entities_.destroy(pulse.id);
    host.projectiles_.clear();
    p.feet = AirRelay::location;
    step();
    check(!host.relay_.active() && !p.markedTicks, "aircraft triggered a ground relay");
    // The same exposed spot at Southbank attracts a flock to a pilot but
    // leaves aircraft alone.
    p.feet = {0, .12F, Arena::spacing * 2};
    p.flight.position = p.feet + Vec3{0, 1.1F, 0};
    host.tick_ = 5;
    step();
    check(!p.markedTicks, "Locusts marked a low Goliath");
    member.deployment = static_cast<int>(Chassis::pilot);
    host.add_member(1);
    host.tick_ = 11;
    p.feet = {0, .12F, Arena::spacing * 2};
    step();
    check(p.markedTicks > 0, "exposed pilot escaped Locust scan");
    // Move east against the flock's westbound patrol.
    const auto southbank =
        std::span{air}.subspan(Drone::neutralScouts + 2 * Drone::swarmSize, Drone::swarmSize);
    p.feet.x += 16.F;
    const auto full = p.armor;
    for (int i = 1; i < 60; ++i)
        step();
    check(std::ranges::count_if(southbank, [](const Drone &d) { return d.velocity.x > 0; }) >= 9,
          "Locust pack stayed on patrol instead of turning after its mark");
    check(host.projectiles_.empty() && p.armor == full, "Locust fired before the warning elapsed");
    step();
    check(host.projectiles_.size() == 1 && host.projectiles_.front().droneTeam == -1,
          "Locust flock failed to open with a single pulse");
    const auto shooter = host.projectiles_.front().source;
    for (int i = 0; i < 18; ++i) {
        host.update_projectiles();
        step();
    }
    check(p.armor < full && host.projectiles_.size() == 1 &&
              host.projectiles_.front().source != shooter,
          "Locust pulse missed stationary pilot or next shooter failed to rotate");
    for (int i = 0; i < 18; ++i)
        host.update_projectiles();
    check(host.projectiles_.empty(), "unresolved Locust pulse");
    p.feet = AirRelay::location;
    step();
    check(!p.markedTicks && host.relay_.active_ticks() == AirRelay::duration &&
              host.sheltered(p.feet) && !host.sheltered(p.feet + Vec3{25, 0, 0}),
          "relay failed to protect its crossing");
    host.relay_.remaining = AirRelay::cooldown + 1;
    step();
    check(!host.sheltered(p.feet) && host.relay_.remaining == AirRelay::cooldown,
          "relay immediately retriggered");

    auto &locust = air.at(Drone::neutralScouts);
    auto &wing = air.at(Drone::neutralScouts + 1);
    const auto old = locust.id;
    host.exchange(member);
    host.damage(locust, locust.max_health());
    host.damage(locust, locust.max_health());
    host.exchange(member);
    check(!host.entities_.alive(old) && wing.scatterTicks > 0 && p.points == 1,
          "individual Locust removal, scatter or duplicate award");
    const auto before = wing.position - locust.position;
    for (int i = 0; i < 12; ++i)
        step();
    check(dot(wing.velocity, before) > 0 && air[wing.slot + Drone::swarmSize].scatterTicks == 0,
          "Locust flock did not peel away from its own hit");
    for (int i = 0; i < 90; ++i)
        step();
    check(!wing.scatterTicks && wing.health > 0, "surviving Locust did not resume patrol");
    host.tick_ = locust.respawnTick - 1;
    step();
    check(!host.entities_.alive(old) && locust.health == 0, "drone respawn near player");
    p.feet = {0, 0, 32};
    step();
    check(locust.id != old && !host.entities_.alive(old) && locust.health == locust.max_health(),
          "stale Locust lifetime on respawn");

    // Fire a real Dart missile down an isolated lane. The wingman is close
    // enough for splash, but outside the swept path of the missile.
    member.deployment = static_cast<int>(Chassis::aircraft);
    host.add_member(1);
    p.flight.grounded = false;
    p.flight.position = {-500, 332, 45};
    p.feet = p.flight.position - Vec3{0, 1.1F, 0};
    const auto place = [&](Drone &d, Vec3 at) {
        d.position = at;
        host.entities_.setPosition(d.id, at);
    };
    place(scout, {-500, 332, 0});
    auto &wingman = air.at(1);
    place(wingman, {-496, 332, 0});
    const int points = p.points;
    host.exchange(member);
    host.fire(1);
    host.exchange(member);
    for (int i = 0; i < 30 && !host.projectiles_.empty(); ++i)
        host.update_projectiles();
    check(!host.entities_.alive(scout.id) && scout.health == 0 && p.points == points + 5 &&
              wingman.health == wingman.max_health() - frame(Chassis::aircraft).weapons[1].damage &&
              wingman.health > 0,
          "Dart direct missile kill or ordinary splash damage");
    member.deployment = static_cast<int>(Chassis::pilot);
    host.add_member(1);
    host.exchange(member);
    for (int slot : {5, 6}) {
        auto &target = air.at(slot);
        host.splash(target.position, pilot_gun(slot).shot, target.id);
        check(!host.entities_.alive(target.id) && target.health == 0,
              "direct pilot rocket or Sparrow missed a full-health Hornet");
    }
    host.exchange(member);
    member.deployment = static_cast<int>(Chassis::heavy);
    host.add_member(1);
    auto &harpoon = air.at(Drone::hornets);
    place(harpoon, p.feet + Vec3{0, 65, 0});
    harpoon.attackTicks = 0;
    p.parked = true;
    host.steer_harpoon(harpoon);
    check(!harpoon.diving, "neutral Harpoon attacked parked Titan");
    p.parked = false;
    place(harpoon, p.feet + Vec3{0, 230, 0});
    host.steer_harpoon(harpoon);
    check(!harpoon.diving, "Harpoon acquired beyond its search radius");
    place(harpoon, p.feet + Vec3{0, 215, 0});
    host.steer_harpoon(harpoon);
    check(harpoon.diving && harpoon.diveTarget == member.entity, "neutral Harpoon missed walker");
    host.tick_ += air_rules::harpoonWarning - 1;
    host.steer_harpoon(harpoon);
    check(length(harpoon.steering) > 10.F && harpoon.steering.y == 0.F,
          "Harpoon stopped moving or descended during warning");
    ++host.tick_;
    host.steer_harpoon(harpoon);
    check(harpoon.steering.y < -54.F, "Harpoon did not commit after the warning");
    const auto oldLife = harpoon.id;
    const auto hp = p.armor;
    host.exchange(member);
    host.damage(harpoon, harpoon.max_health());
    host.exchange(member);
    check(!harpoon.diving && !host.entities_.alive(oldLife) && p.armor == hp,
          "shooting down a diving Harpoon damaged its target");
    host.tick_ = harpoon.respawnTick - 1;
    step();
    check(harpoon.id != oldLife && harpoon.health == harpoon.max_health() &&
              !harpoon.diving && !harpoon.diveTarget.generation && harpoon.attackTicks,
          "respawned Harpoon carried an old attack into the new life");

    // Keep a scout near the outer scan limit on the open north-south road.
    // Holding it there also tests that the pulse survives the entire trip.
    member.deployment = static_cast<int>(Chassis::pilot);
    host.add_member(1);
    // Earlier hits deliberately scattered this flock and started its cooldown.
    host.hunts_ = {};
    locust.scatterTicks = 0;
    for (auto &d : air)
        if (d.locust() && d.health > 0 && d.slot != locust.slot)
            place(d, {-500, 32, -500});
    place(locust, p.feet + Vec3{0, 40, 50});
    host.tick_ += 6 - host.tick_ % 6;
    const auto health = p.armor;
    for (int i = 0; i <= 60; ++i) {
        host.update_locusts();
        ++host.tick_;
    }
    check(p.markedTicks && host.projectiles_.size() == 1 &&
              host.projectiles_.front().source == locust.id,
          "Locust failed to engage near 65 m");
    for (int i = 0; i < 60 && !host.projectiles_.empty(); ++i)
        host.update_projectiles();
    check(p.armor < health, "Locust pulse expired before reaching a distant target");
    host.remove_member(1);
    host.entities_.drainFacts(host.facts_);
}
