#include "games/bittitan/basin.hpp"
#include "games/bittitan/harbor_flight.hpp"

#include <iostream>

namespace bittitan {
#include "games/bittitan/air_npcs_checks.inc"
#include "games/bittitan/flight_checks.inc"

static void expect(bool pass, const char *message) {
    if (!pass)
        throw std::runtime_error(message);
}

static void multiplayer(Arena &arena) {
    BasinHost::check_snapshot(arena);
    BasinHost host("127.0.0.1");
    std::array<std::unique_ptr<BasinClient>, 5> clients;
    for (auto &client : clients)
        client = std::make_unique<BasinClient>(arena, host.invite());
    const auto run = [&](int ticks) {
        while (ticks--) {
            host.pump();
            host.pump();
            for (auto &client : clients)
                client->poll();
            std::this_thread::yield();
        }
    };
    run(100);
    for (auto &client : clients)
        expect(client->ready() && client->view.allies().size() == 4, "missing guest");
    for (int i = 0; i < 5; ++i)
        clients[i]->send({}, i);
    run(15);
    for (int i = 0; i < 5; ++i)
        expect(clients[i]->view.player().chassis == static_cast<Chassis>(i), "legacy deployment");
    clients[0]->send({}, 5);
    clients[1]->send({}, 6);
    run(15);
    const auto &ship = clients[0]->view.player();
    const auto &lynx = clients[1]->view.player();
    expect(ship.chassis == Chassis::goliath && lynx.chassis == Chassis::lynx, "new deployments");
    clients[0]->send(
        {.lurch = true, .weapon = 2, .ability = {true, true, true}, .nightVision = true});
    clients[1]->send({.weapon = 1, .ability = {false, true, false}});
    clients[4]->send({.weapon = 6});
    run(15);
    expect(ship.orbit && ship.thermalTicks && ship.nightVision && ship.flare_charges() == 1 &&
               ship.shieldTicks && ship.selected == 2,
           "gunship mode replication");
    expect(lynx.cloakTicks && lynx.selected == 1 && clients[4]->view.player().selected == 6,
           "scope, cloak and Sparrow selection");
    for (auto &client : clients)
        expect(client->view.drones().size() == Drone::capacity && client->publicBytes <= 4096 &&
                   client->privateBytes <= 4096,
               "airspace payload bounds");

    // Compare the rendered preview, local prediction and acknowledged pose.
    // Delay polling and batch several deltas to exercise both replay paths.
    auto &pilot = *clients[3];
    const auto &jet = pilot.view.player();
    for (int i = 0; i < 120; ++i) {
        pilot.send({.forward = 1, .lift = 1});
        run(1);
    }
    expect(!jet.flight.grounded && jet.armor > 0, "Dart takeoff before aim check");
    const auto start = jet.yaw;
    for (int i = 0; i < 6; ++i) {
        const Input input{.yawDelta = .012F, .pitchDelta = -.006F, .focus = true};
        const float before = jet.yaw;
        const auto preview = pilot.view.camera(input);
        expect(jet.yaw == before, "rendering consumed mouse movement");
        pilot.send(input);
        const auto sent = pilot.view.camera();
        expect(length((preview.target - preview.eye) - (sent.target - sent.eye)) < .0001F,
               "Dart view jumped on send");
        if (i % 3 == 2)
            run(1);
    }
    run(12);
    expect(std::abs(flight::wrap(jet.yaw - start + .072F)) < .0001F,
           "Dart view jumped on acknowledgement");
    pilot.send({.pitchDelta = 2.F});
    const float predicted = jet.pitch;
    run(6);
    expect(std::abs(predicted - jet.pitch) < .0001F && std::abs(jet.pitch - 1.03F) < .0001F,
           "Dart pitch limit differs between client and host");
    std::cout << "PASS mouse preview, batched flight input, acknowledgement and pitch limit\n";
    std::cout << "PASS five guests, seven deployments and full named snapshots\n";

    // Hold one airborne client's polls for a third of a second of game time.
    // TCP can deliver more than a receive buffer of valid snapshots at once.
    const auto delayedPoll = [&](BasinClient &flier) {
        expect(!flier.view.player().flight.grounded, "expected airborne client");
        const int before = host.world().tick();
        constexpr int delay = 20;
        for (int i = 0; i < delay; ++i) {
            host.pump();
            host.pump();
            for (auto &client : clients)
                if (client.get() != &flier)
                    client->poll();
        }
        expect(clients[1]->view.tick() > before, "active peer stalled during delayed poll");
        run(12);
        expect(host.online() == clients.size() && flier.view.tick() >= before + delay,
               "delayed client did not catch up");
        flier.send({}, static_cast<int>(Chassis::pilot));
        run(12);
        expect(flier.view.player().chassis == Chassis::pilot, "input lost after delayed poll");
    };
    delayedPoll(pilot);
    delayedPoll(*clients[0]);
    std::cout << "PASS delayed Dart and Goliath caught up and deployed without reconnecting\n";
}

bool airspace_checks() {
    Arena arena(Arena::Layout::basinHost);
    Game game(arena);
    game.populate_basin();
    check_flight(game);
    check_drones(game);
    std::cout << "PASS Harbor flight, drones and relay\n";
    game.restart(Chassis::medium);
    const auto deploy = [&](unsigned seat, Chassis chassis) -> SquadMember & {
        auto &slot = game.squad_[seat];
        slot.deployment = static_cast<int>(chassis);
        game.add_member(seat);
        return slot;
    };
    expect(frame(Chassis::light).armor == 1075.F && frame(Chassis::medium).armor == 1525.F &&
               frame(Chassis::heavy).armor == 2175.F && frame(Chassis::aircraft).armor == 1225.F &&
               frame(Chassis::lynx).armor == 1150.F && frame(Chassis::goliath).armor == 2000.F &&
               frame(Chassis::pilot).armor == 90.F,
           "Titan durability and unchanged pilot health");
    for (const auto chassis : {Chassis::aircraft, Chassis::goliath}) {
        auto &slot = deploy(1, chassis);
        auto &p = slot.player;
        const auto spawn = p.feet;
        const auto original = slot.entity;
        // Fly west from the open boulevard into the downtown tower.
        p.flight.position = {0, 72, -Arena::spacing - 44.F};
        p.feet = p.flight.position - Vec3{0, 1.1F, 0};
        p.cruiseHeight = p.flight.position.y;
        p.cruiseSpeed = frame(chassis).speed;
        p.flight.velocity = {-p.cruiseSpeed, 0, 0};
        p.flight.grounded = false;
        p.flight.heading = p.yaw = -flight::halfPi;
        if (chassis == Chassis::goliath)
            p.shieldTicks = 180;
        bool warned = false;
        for (int t = 0; t < 180 && p.armor > 0; ++t) {
            slot.input.forward = 1;
            game.step_basin();
            warned |= p.collisionWarning;
        }
        expect(warned && p.crashed && p.armor == 0 && p.shields.charge == 0 &&
                   p.wreckTicks == Player::wreckDuration && p.velocity == Vec3{} &&
                   game.deaths().size() == 1 && game.deaths().front().explosion &&
                   game.deaths().front().feet == p.feet && !p.points,
               "building impact must warn and explode once, even through Skyshield");
        const auto wreck = p.feet;
        slot.deployment = static_cast<int>(chassis);
        for (int t = 0; t < Player::wreckDuration + 20; ++t) {
            slot.input = {.forward = 1, .fire = true, .jump = true};
            game.step_basin();
        }
        expect(!p.wreckTicks && p.feet == wreck && p.armor == 0 && slot.entity == original &&
                   game.deaths().empty() && game.projectiles().empty() && game.tracers().empty(),
               "destroyed aircraft flew, fired or automatically respawned");
        slot.input = {};
        slot.deployment = static_cast<int>(chassis);
        game.step_basin();
        expect(slot.entity != original && p.armor == frame(chassis).armor && !p.crashed &&
                   !p.wreckTicks && length(p.feet - spawn) < 1.F,
               "aircraft failed to redeploy at its original entry");
        const auto &profile = chassis == Chassis::aircraft ? flight::dart : flight::goliath;
        const auto approach = [&](Vec3 position, float vertical) {
            p.flight.position = position;
            p.feet = position - Vec3{0, 1.1F, 0};
            p.cruiseHeight = position.y;
            p.flight.grounded = false;
            p.flight.velocity = {0, vertical, -frame(chassis).speed};
            p.flight.heading = p.flight.pitch = p.flight.bank = 0;
        };
        approach({0, profile.deckClearance + .5F, 32}, -2.F);
        for (int i = 0; i < 30 && !p.flight.grounded; ++i) {
            slot.input.lift = -1.F;
            game.step_basin();
        }
        expect(p.flight.grounded && !p.crashed && p.armor == frame(chassis).armor,
               "ordinary Harbor touchdown counted as a crash");
        const Vec3 edge{0, 330, -Arena::extent + profile.wingClearance + .01F};
        approach(edge, 0);
        slot.input = {};
        game.step_basin();
        expect(p.flight.position == edge && p.flight.heading != 0 && !p.crashed &&
                   p.armor == frame(chassis).armor,
               "map edge should turn the aircraft instead of destroying it");
    }
    std::cout << "PASS Dart and Goliath crash, wreck and explicit redeploy\n";
    game.restart(Chassis::medium);
    const auto shooter = deploy(2, Chassis::pilot).entity;
    for (const auto chassis : {Chassis::light, Chassis::medium, Chassis::heavy, Chassis::lynx,
                               Chassis::aircraft, Chassis::goliath}) {
        auto &unit = deploy(1, chassis);
        auto &p = unit.player;
        const auto &spec = frame(chassis);
        p.feet = {0, 275, 0};
        p.flight = {.position = p.feet + Vec3{0, 1.1F, 0},
                    .heading = .9F,
                    .pitch = .31F,
                    .bank = -.77F,
                    .grounded = false};
        const auto axes = birch::flight_frame(p.flight);
        const bool air = is_aircraft(chassis);
        const Vec3 up = air ? axes.up : Vec3{0, 1, 0};
        const auto cab =
            air ? p.flight.position + axes.forward * (chassis == Chassis::goliath ? 7.5F : 1.18F)
                : p.feet + up * (spec.height * .8F);
        const auto top = game.trace(cab + up * 6, cab, true, 0, shooter);
        const auto base = air ? p.flight.position : p.feet + up * (spec.height * .3F);
        const auto hull = game.trace(base - up * 6, base, true, 0, shooter);
        expect(top.entity == unit.entity && hull.entity == unit.entity && top.region &&
                   hull.region && top.region != hull.region,
               "cab and hull must follow the deployed vehicle");
        const float charge = p.shields.charge;
        expect(game.hurt_member(unit, shooter, 10, top.region) == HitKind::shield &&
                   p.shields.charge == charge - 10 && !unit.cues.shieldBreak,
               "canopy bonus applied before shield break");
        expect(game.hurt_member(unit, shooter, p.shields.charge + 20, top.region) == HitKind::titan &&
                   p.armor == spec.armor - charge - 30 && unit.cues.shieldBreak,
               "canopy bonus must apply only to exposed health");
    }
    std::cout << "PASS cab and canopy damage through rechargeable shields\n";
    game.restart(Chassis::medium);
    // Exercise the actual host timers in a quiet Harbor, including the tick on
    // which each defense returns. A gunship retains its old repair schedule.
    auto &fighter = deploy(1, Chassis::aircraft);
    auto &attacker = deploy(2, Chassis::goliath);
    game.hurt_member(fighter, attacker.entity, 200.F);
    game.hurt_member(attacker, fighter.entity, 200.F);
    const float damaged = fighter.player.armor;
    fighter.input.ability[1] = true;
    game.step_basin();
    expect(fighter.player.flareTicks && fighter.player.cooldown[2] == 600 &&
               fighter.player.lastDamage == 200 &&
               fighter.player.damageFlash == Player::airHitDuration - 1,
           "Dart flare recharge or damage feedback");
    for (int i = 1; i < 600; ++i) {
        fighter.input.ability[1] = true;
        game.step_basin();
    }
    expect(!fighter.player.flareTicks && fighter.player.cooldown[2] == 1 &&
               attacker.player.armor == frame(Chassis::goliath).armor,
           "early Dart flare or changed gunship repair");
    fighter.input.ability[1] = true;
    game.step_basin();
    expect(fighter.player.flareTicks == Player::flareDuration, "late Dart flare");
    for (int i = 601; i < 720; ++i)
        game.step_basin();
    expect(fighter.player.armor == damaged, "Dart repaired too soon");
    for (int i = 0; i < 60; ++i)
        game.step_basin();
    expect(std::abs(fighter.player.armor - damaged - frame(Chassis::aircraft).armor / 20.F) < .01F,
           "Dart repair rate");
    const auto breaks = [&] {
        return std::ranges::count(game.bursts_, Contact::shieldBreak, &Burst::contact);
    };
    game.hurt_member(fighter, attacker.entity, fighter.player.shields.charge + 30.F);
    game.hurt_member(fighter, attacker.entity, 10.F);
    expect(breaks() == 1 && fighter.player.shields.charge == 0 &&
               fighter.player.breakFlash == Burst::breakTicks && fighter.player.armor == 817.F,
           "shield overflow must damage health and shatter exactly once");
    for (int i = 0; i < 1100; ++i)
        game.step_basin();
    expect(!breaks() && !fighter.player.breakFlash && fighter.player.armor == 1185.F &&
               fighter.player.shields.charge == 368.F,
           "Dart should regenerate only shields");
    game.hurt_member(fighter, attacker.entity, 368.F);
    expect(breaks() == 1 && fighter.player.armor == 817.F, "exact depletion after recharge");
    deploy(1, Chassis::pilot);
    game.hurt_member(fighter, attacker.entity, 45.F);
    expect(breaks() == 1 && !fighter.player.breakFlash && fighter.player.shields.charge == 0.F,
           "pilot inherited Titan shield");
    std::cout << "PASS shield overflow, recharge, repeated depletion and pilot deployment\n";
    game.restart(Chassis::medium);
    auto &gunner = deploy(1, Chassis::goliath);
    gunner.player.callsign = "Cloud";
    gunner.input = {.lurch = true, .ability = {true}, .nightVision = true};
    game.step_basin();
    auto &ship = gunner.player;
    expect(ship.thermalTicks == 600 && ship.nightVision && ship.flare_charges() == 1,
           "thermal and first flare");
    for (int i = 0; i < 59; ++i)
        game.step_basin();
    gunner.input.ability[0] = true;
    game.step_basin();
    expect(ship.flare_charges() == 0 && ship.flareDebt == 1380, "second flare reset progress");
    for (int i = 0; i < 660; ++i)
        game.step_basin();
    expect(ship.flare_charges() == 1 && !ship.thermalTicks && ship.thermalCooldown == 1380 &&
               ship.nightVision,
           "recharge or thermal return to night vision");
    for (int i = 0; i < 720; ++i)
        game.step_basin();
    expect(ship.flare_charges() == 2, "flare capacity");

    // Keep the gunship off the strip. Isolate a direct hit and a nearby splash
    // through the actual host projectile path, independent of pilot aim.
    auto &victim = deploy(2, Chassis::heavy);
    auto &nearby = deploy(3, Chassis::medium);
    nearby.pad = 1;
    deploy(3, Chassis::medium);
    const auto &big = gunship_gun(2);
    // Use an oblique side view within the Colossus travel limit.
    ship.flight.position = {0, flight::gunshipEntry, victim.player.feet.z + 235.F};
    ship.flight.heading = -flight::halfPi;
    ship.orbit = true;
    ship.orbitSide = 1;
    ship.selected = 2;
    ship.yaw = 0;
    const auto targetOffset = victim.player.feet + Vec3{0, 4, 0} - flight::side_mount(ship);
    ship.pitch = std::atan2(targetOffset.y, -targetOffset.z);
    game.exchange(gunner);
    game.perform_attacks({.fire = true});
    game.fire(0);
    game.exchange(gunner);
    expect(ship.colossusCooldown == 360 && ship.aimKick > 0.F &&
               std::ranges::count(game.projectiles_, big.kind, &Projectile::effect) == 1,
           "Colossus must fire once and start its reload");
    int ticks = 0;
    while (!game.projectiles_.empty() && ticks < 60) {
        game.update_projectiles();
        ++ticks;
    }
    expect(ticks >= 56 && ticks <= 59, "Colossus side shot timing");
    expect(victim.player.armor == 653.F && !victim.player.shields.charge &&
               victim.player.breakFlash && !victim.player.killCamTicks && !ship.points &&
               nearby.player.armor >= frame(Chassis::medium).armor - big.damage &&
               nearby.player.armor < frame(Chassis::medium).armor,
           "Colossus direct vs splash");
    const auto direct = [&] {
        game.exchange(gunner);
        game.splash(victim.player.feet, big, victim.entity);
        game.exchange(gunner);
    };
    direct();
    expect(victim.player.killCamTicks == 210 && victim.player.killGun == 2 &&
               victim.player.killerName == "Cloud" && gunner.player.points == 5,
           "kill attribution");
    victim.input.skipCam = true;
    game.step_basin();
    expect(!victim.player.killCamTicks, "death view skip");
    deploy(2, Chassis::pilot);
    const auto feet = victim.player.feet;
    const auto armor = victim.player.armor;
    const auto titanArmor = nearby.player.armor;
    game.exchange(gunner);
    Tracer bullet{feet + Vec3{0, 100, 0}, feet, {}, 6};
    bullet.payload = gunship_gun(0);
    bullet.previous = feet;
    game.impact(bullet, {.point = feet + Vec3{2, 0, 0}});
    game.impact(bullet, {.point = nearby.player.feet});
    expect(victim.player.armor == armor && nearby.player.armor == titanArmor,
           "Rattler fragments reached a distant pilot or a Titan");
    game.impact(bullet, {.point = feet});
    const float wounded = victim.player.armor;
    expect(armor - wounded > 0 && armor - wounded <= 3, "Rattler splash at pilot feet");
    game.impact(bullet, {.point = feet, .entity = victim.entity});
    expect(wounded - victim.player.armor == bullet.payload.damage, "Rattler doubled direct damage");
    game.exchange(gunner);
    for (int gun = 0; gun < 2; ++gun) {
        deploy(2, Chassis::pilot);
        game.exchange(gunner);
        game.hit_player(victim, victim.player.armor, gunship_gun(gun).kind);
        game.exchange(gunner);
        expect(victim.player.killCamTicks && victim.player.killGun == gun, "gunship death view");
    }

    deploy(2, Chassis::goliath);
    victim.player.shieldTicks = 100;
    direct();
    expect(!victim.player.shieldTicks && victim.player.breakFlash == Burst::breakTicks &&
               victim.player.armor == frame(Chassis::goliath).armor &&
               victim.player.shields.charge == 600.F,
           "a Colossus should break Skyshield without damaging passive shields");
    for (auto chassis : {Chassis::light, Chassis::medium, Chassis::heavy, Chassis::lynx,
                         Chassis::aircraft, Chassis::goliath}) {
        deploy(2, chassis);
        const float charge = victim.player.shields.charge;
        direct();
        expect(victim.player.armor == charge && !victim.player.shields.charge &&
                   !victim.player.killCamTicks,
               "full shield must save a Titan from one Colossus round");
        deploy(2, chassis);
        game.hurt_member(victim, gunner.entity, charge - 1.F);
        direct();
        expect(victim.player.armor == 1.F, "one shield point must save a full hull");
        deploy(2, chassis);
        game.hurt_member(victim, gunner.entity, charge);
        direct();
        expect(!victim.player.armor && victim.player.killGun == 2,
               "one Colossus round must destroy a full unshielded hull");
        if (!is_aircraft(chassis))
            continue;
        expect(victim.player.armor == 0 && victim.player.killGun == 2 && !victim.player.crashed &&
                   victim.player.wreckTicks == Player::wreckDuration &&
                   game.deaths().back().explosion,
               "air Titan direct hit");
        const auto wreck = victim.player.feet;
        for (int t = 0; t < 225; ++t) {
            victim.input = {.forward = 1, .fire = true};
            game.step_basin();
        }
        expect(victim.player.armor == 0 && !victim.player.killCamTicks &&
                   victim.player.feet == wreck && victim.player.velocity == Vec3{},
               "combat kill revived an aircraft after its kill camera");
    }
    deploy(1, Chassis::goliath);
    const auto trade = [&](Chassis walker, int index, bool direct) {
        deploy(2, walker);
        const auto &gun = frame(walker).weapons[index];
        const float before = ship.armor;
        game.exchange(victim);
        game.hit_player(gunner, gun.damage, gun.kind, direct);
        game.exchange(victim);
        return before - ship.armor;
    };
    expect(trade(Chassis::light, 0, true) == 0 && trade(Chassis::medium, 0, true) == 0 &&
               trade(Chassis::medium, 1, false) == 0 && trade(Chassis::heavy, 0, false) == 0,
           "high Goliath should resist ordinary fire and near misses");
    expect(trade(Chassis::heavy, 0, true) == frame(Chassis::heavy).weapons[0].damage * .5F &&
               trade(Chassis::medium, 1, true) > 0 && trade(Chassis::lynx, 0, true) > 0,
           "high Goliath ground counters");
    ship.flight.position.y = 89.F;
    expect(trade(Chassis::light, 0, true) > 0, "low Goliath should be vulnerable");
    // Exercise actual travel and drop, not just the damage rules. Hold both
    // players still above the open runway while the host resolves the shot.
    const auto can_reach = [&](Chassis walker, Chassis target, float height) {
        deploy(1, target);
        ship.flight.position = {0, height, -72};
        ship.feet = ship.flight.position - Vec3{0, 1.1F, 0};
        ship.flight.grounded = false;
        deploy(2, walker);
        game.exchange(victim);
        game.player_.firstPerson = true;
        auto delta = ship.flight.position - game.camera().eye;
        game.player_.pitch = std::atan2(delta.y, -delta.z);
        if (walker == Chassis::heavy)
            game.player_.pitch += .013F; // Slag has more drop than the other primaries.
        const bool fuse = walker == Chassis::medium && target == Chassis::goliath;
        game.fire(fuse ? 1 : 0);
        game.exchange(victim);
        if (fuse) {
            for (int tick = 0; tick < 260 && !game.projectiles_.empty(); ++tick)
                game.update_projectiles();
        } else {
            for (int tick = 0; tick < 35; ++tick) {
                game.advance_rounds();
                game.age_effects();
            }
        }
        return ship.armor < frame(target).armor;
    };
    for (auto walker : {Chassis::light, Chassis::medium, Chassis::heavy, Chassis::lynx})
        expect(can_reach(walker, Chassis::aircraft, flight::dart.ceiling), "walker vs high Dart");
    for (auto walker : {Chassis::medium, Chassis::heavy, Chassis::lynx})
        expect(can_reach(walker, Chassis::goliath, flight::goliath.ceiling),
               "walker vs high Goliath");

    // A new lifetime must not inherit a lock. Goliath at altitude is still
    // eligible for Dart, Lynx and Sparrow. The pilot must acquire before firing.
    game.remove_member(3);
    for (auto chassis : {Chassis::pilot, Chassis::lynx, Chassis::aircraft}) {
        deploy(1, Chassis::goliath);
        deploy(2, chassis);
        game.exchange(victim);
        auto &p = game.player_;
        p.firstPerson = true;
        if (chassis == Chassis::pilot) {
            p.selected = 6;
            p.ammo = game.magazine();
            game.fire(0);
            expect(game.projectiles_.empty() && p.ammo == 1, "unlocked Sparrow");
        }
        ship.flight.position = {0, flight::goliath.ceiling, -72};
        ship.feet = ship.flight.position - Vec3{0, 1.1F, 0};
        if (chassis == Chassis::aircraft) {
            p.flight.position = {0, flight::dart.ceiling, 32};
            p.flight.grounded = false;
            p.flight.pitch = std::atan2(ship.flight.position.y - p.flight.position.y, 104.F);
        }
        auto delta = ship.flight.position - game.camera().eye;
        p.pitch = std::atan2(delta.y, -delta.z);
        for (int i = 0; i < Player::lockTime; ++i)
            game.update_locks({.focus = true});
        expect(p.lockTicks == Player::lockTime && ship.warning == 1, "missing acquisition");
        game.fire(chassis == Chassis::pilot ? 0 : 1);
        expect(game.projectiles_.size() == 1 && game.projectiles_.front().target == gunner.entity,
               "air lock not committed");
        game.exchange(victim);
        game.update_projectiles();
        expect(ship.warning == 2, "missing incoming cue");
        deploy(1, Chassis::goliath);
        game.update_projectiles();
        expect(!game.projectiles_.front().target.generation && !ship.warning, "stale target");
        for (auto &shot : game.projectiles_)
            game.entities_.destroy(shot.id);
        game.projectiles_.clear();
    }
    std::cout << "PASS flares, vision, kills, splash and lock lifetimes\n";
    game.restart(Chassis::medium);
    auto &cannon = deploy(1, Chassis::goliath);
    game.exchange(cannon);
    for (auto type : {Unit::lancer, Unit::bulwark}) {
        game.spawn_unit(type, {0, 0, 32}, 0);
        auto &unit = game.defenders_.back();
        const float charge = unit.shields.charge;
        unit.shield = type == Unit::bulwark;
        game.splash(unit.feet, big, unit.id);
        expect(!unit.shield && !unit.shields.charge && unit.health == charge,
               "shielded NPC Titan should survive a direct hit");
        game.spawn_unit(type, {0, 0, 32}, 0);
        auto &exposed = game.defenders_.back();
        game.damage(exposed, charge);
        game.splash(exposed.feet, big, exposed.id);
        expect(!exposed.health, "shieldless NPC Titan should fall to a direct hit");
    }
    game.exchange(cannon);
    std::cout << "PASS Colossus against shielded and exposed Titans\n";
    multiplayer(arena);
    return true;
}
} // namespace bittitan

int main() {
    try {
        return bittitan::airspace_checks() ? 0 : 1;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
