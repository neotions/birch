#include "games/bittitan/basin.hpp"
#include "games/bittitan/harbor_flight.hpp"

#include <cmath>
#include <iostream>
#include <numbers>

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
    clients[2]->send({}, int(Chassis::viper));
    run(15);
    const auto &ship = clients[0]->view.player();
    const auto &lynx = clients[1]->view.player();
    expect(ship.chassis == Chassis::goliath && lynx.chassis == Chassis::lynx, "new deployments");
    clients[0]->send({.weapon = 2, .ability = {false, true, true}, .nightVision = true,
                      .flare = true, .orbit = true});
    clients[1]->send({.weapon = 1, .ability = {false, true, true}});
    clients[2]->send({.ability = {false, true, false}});
    clients[4]->send({.weapon = 6});
    run(15);
    expect(ship.orbit && ship.thermalTicks && ship.nightVision && ship.flare_charges() == 1 &&
               ship.shieldTicks && ship.selected == 2,
           "gunship mode replication");
    expect(lynx.cloakTicks && lynx.scanTicks && lynx.selected == 1 &&
               clients[4]->view.player().selected == 6,
           "scope, cloak and Sparrow selection");
    expect(clients[2]->view.player().chassis == Chassis::viper &&
               clients[2]->view.player().scanTicks, "Viper deployment and radar replication");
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
    std::cout << "PASS five guests, eight deployments and full named snapshots\n";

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

// Measure both dogfight crowding and the footprint seen from the ground.
// Count either team, since opposing flights can collapse onto the same target.
struct FighterSpacing {
    int samples{}, neighbors{}, overhead{}, crowded{};
    void sample(const Game &game) {
        for (const auto &d : game.drones()) {
            if (!d.hornet() || d.health <= 0)
                continue;
            ++samples;
            int nearCount = 0;
            for (const auto &other : game.drones()) {
                if (!other.hornet() || other.health <= 0 || d.slot == other.slot)
                    continue;
                const auto delta = d.position - other.position;
                nearCount += lengthSquared(delta) < 50.F * 50.F;
                overhead += delta.x * delta.x + delta.z * delta.z < 50.F * 50.F;
            }
            neighbors += nearCount;
            crowded += nearCount >= 4;
        }
    }
    void report(const char *label) const {
        expect(samples > 0, "no live fighter samples");
        std::cout << label << " fighters within 50 m: mean " << float(neighbors) / samples
                  << ", horizontal " << float(overhead) / samples << ", four or more "
                  << crowded << '/' << samples << '\n';
    }
};

bool airspace_checks() {
    Arena arena(Arena::Layout::basinHost);
    const auto world = std::make_unique<Game>(arena);
    auto &game = *world;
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
    const auto durability = [](Chassis chassis, float hp, float shield) {
        const auto &spec = frame(chassis);
        expect(spec.hull() == hp && spec.shield == shield && spec.armor == hp + shield,
               "wrong chassis health or shield");
    };
    durability(Chassis::light, 1500, 500);
    durability(Chassis::medium, 2000, 1000);
    durability(Chassis::heavy, 3500, 1500);
    durability(Chassis::aircraft, 1500, 1000);
    durability(Chassis::lynx, 1500, 1000);
    durability(Chassis::goliath, 3500, 1500);
    durability(Chassis::pilot, 100, 0);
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
                               Chassis::ares, Chassis::ion, Chassis::viper, Chassis::aircraft, Chassis::goliath}) {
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
        if (!air) {
            for (float yaw : {0.F, 1.2F}) {
                p.yaw = yaw;
                const Vec3 forward{std::sin(yaw), 0, -std::cos(yaw)};
                const Vec3 across{std::cos(yaw), 0, std::sin(yaw)};
                const auto shot = [&](float x, float y) {
                    const auto aim = p.feet + across * x + up * (spec.height * y);
                    return game.trace(aim + forward * 12, aim, true, 0, shooter);
                };
                const auto visor = shot(0, .85F);
                expect(visor.entity == unit.entity && visor.region == top.region,
                       "front visor should score a critical hit");
                const auto center = p.feet + up * (spec.height * .86F);
                const auto rear = game.trace(center - forward * 12, center, true, 0, shooter);
                expect(rear.entity == unit.entity && rear.region == top.region,
                       "rear window should score a critical hit");
                for (float side : {-1.F, 1.F}) {
                    const auto flank =
                        game.trace(center + across * (side * 12), center, true, 0, shooter);
                    expect(flank.entity == unit.entity && flank.region == hull.region,
                           "side armor should protect the cab");
                    const auto shoulder = shot(side * spec.radius * .85F, .82F);
                    expect(shoulder.entity == unit.entity && shoulder.region == hull.region,
                           "shoulder should take ordinary damage");
                    expect(!shot(side * spec.height * .4F, .82F).entity,
                           "shot outside the shoulder should miss");
                }
            }
        }
        const float charge = p.shields.charge;
        expect(game.hurt_member(unit, shooter, 10, top.region) == HitKind::shield &&
                   p.shields.charge == charge - 10 && !unit.cues.shieldBreak,
               "canopy bonus applied before shield break");
        const auto expectedHit = air ? HitKind::titan : HitKind::titanCritical;
        expect(game.hurt_member(unit, shooter, p.shields.charge + 20, top.region) == expectedHit &&
                   p.armor == spec.armor - charge - 30 && unit.cues.shieldBreak,
               "canopy bonus must apply only to exposed health");
    }
    std::cout << "PASS cab and canopy damage through rechargeable shields\n";
    // Resolve each weapon against the specific actor struck, even after a
    // weapon switch. Only exposed hull gets the weak-point multiplier.
    for (const int slot : {5, 6, chargeRifleSlot}) {
        const auto &shot = pilot_gun(slot).shot;
        const float directHit = slot == 5 ? 600.F : slot == 6 ? 500.F : 400.F;
        expect(shot.damage == (slot == 5 ? 108.F : slot == 6 ? 155.F : 390.F),
               "anti-Titan damage leaked into the base payload");
        for (bool weak : {false, true}) {
            auto &target = deploy(1, Chassis::heavy);
            auto &pilot = game.squad_.at(2);
            auto &other = deploy(3, Chassis::heavy);
            const auto origin = Vec3{0, 300, 0};
            target.player.feet = other.player.feet = origin;
            const auto point = origin + Vec3{0, 4, 0};
            const auto region = game.trace(origin + Vec3{0, weak ? 16.F : -6.F, 0}, point, true,
                                           0, pilot.entity).region;
            expect(region == (weak ? 1U : 2U), "anti-Titan fixture missed the cab or hull");
            game.hurt_member(target, pilot.entity, 1300.F);
            const auto before = target.player.armor;
            ++game.tick_;
            game.exchange(pilot);
            if (slot == chargeRifleSlot) {
                Tracer beam{point + Vec3{0, 0, 20}, point, shot.color, 0};
                beam.payload = shot;
                beam.previous = point;
                game.impact(beam, {.point = point, .entity = target.entity, .region = region});
            } else {
                game.splash(point, shot, target.entity, region);
            }
            game.exchange(pilot);
            expect(pilot.player.hits.kinds.front() == (weak ? HitKind::titanCritical : HitKind::titan),
                   "Titan critical marker must survive same-tick splash");
            const float expected = 200.F + (directHit - 200.F) * (weak ? 1.5F : 1.F);
            expect(!target.player.shields.charge && before - target.player.armor == expected,
                   "anti-Titan direct hit or weak point used the wrong damage");
            expect(other.player.armor == 5000.F - (slot == chargeRifleSlot ? 0.F : shot.damage),
                   "direct Titan override applied to splash");
            game.remove_member(3);
        }
    }
    std::cout << "PASS anti-Titan direct hits, weak points, shield overflow and splash\n";
    game.restart(Chassis::medium);
    // Exercise the actual host timers in a quiet Harbor, including the tick on
    // which each defense returns. A gunship retains its old repair schedule.
    auto &fighter = deploy(1, Chassis::aircraft);
    auto &attacker = deploy(2, Chassis::goliath);
    game.hurt_member(fighter, attacker.entity, 200.F);
    game.hurt_member(attacker, fighter.entity, 200.F);
    const float damaged = fighter.player.armor;
    const float gunshipDamaged = attacker.player.armor;
    fighter.input.flare = true;
    game.step_basin();
    expect(fighter.player.flareTicks && fighter.player.flareDebt == 600 &&
               !fighter.player.cooldown[2] &&
               fighter.player.lastDamage == 200 &&
               fighter.player.damageFlash == Player::airHitDuration - 1,
           "Dart flare recharge or damage feedback");
    for (int i = 1; i < 600; ++i) {
        fighter.input.flare = true;
        game.step_basin();
    }
    expect(!fighter.player.flareTicks && fighter.player.flareDebt == 1 &&
               attacker.player.armor == gunshipDamaged,
           "early Dart flare or early gunship repair");
    fighter.input.flare = true;
    game.step_basin();
    expect(fighter.player.flareTicks == Player::flareDuration, "late Dart flare");
    for (int i = 601; i < 720; ++i)
        game.step_basin();
    expect(fighter.player.armor == damaged && attacker.player.armor == gunshipDamaged,
           "aircraft repaired before the twelve-second delay");
    for (int i = 0; i < 60; ++i)
        game.step_basin();
    expect(attacker.player.armor == frame(Chassis::goliath).armor,
           "gunship did not recover 200 HP in the first repair second");
    expect(std::abs(fighter.player.armor - damaged - frame(Chassis::aircraft).shield / 6.F) < .01F,
           "Dart repair rate");
    const auto breaks = [&] {
        return std::ranges::count(game.bursts_, Contact::shieldBreak, &Burst::contact);
    };
    game.hurt_member(fighter, attacker.entity, fighter.player.shields.charge + 30.F);
    game.hurt_member(fighter, attacker.entity, 10.F);
    expect(breaks() == 1 && fighter.player.shields.charge == 0 &&
               fighter.player.breakFlash == Burst::breakTicks && fighter.player.armor == 1460.F,
           "shield overflow must damage health and shatter exactly once");
    for (int i = 0; i < 1100; ++i)
        game.step_basin();
    expect(!breaks() && !fighter.player.breakFlash && fighter.player.armor == 2460.F &&
               fighter.player.shields.charge == 1000.F,
           "Dart should regenerate only shields");
    game.hurt_member(fighter, attacker.entity, 1000.F);
    expect(breaks() == 1 && fighter.player.armor == 1460.F, "exact depletion after recharge");
    deploy(1, Chassis::pilot);
    game.hurt_member(fighter, attacker.entity, 45.F);
    expect(breaks() == 1 && !fighter.player.breakFlash && fighter.player.shields.charge == 0.F,
           "pilot inherited Titan shield");
    std::cout << "PASS shield overflow, recharge, repeated depletion and pilot deployment\n";
    game.restart(Chassis::medium);
    auto &gunner = deploy(1, Chassis::goliath);
    gunner.player.callsign = "Cloud";
    gunner.input = {.ability = {false, true}, .nightVision = true, .flare = true};
    game.step_basin();
    auto &ship = gunner.player;
    expect(ship.thermalTicks == 600 && ship.nightVision && ship.flare_charges() == 1,
           "thermal and first flare");
    for (int i = 0; i < 59; ++i)
        game.step_basin();
    gunner.input.flare = true;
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
    expect(victim.player.armor == 1500.F && !victim.player.shields.charge &&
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
               victim.player.killerName == "Cloud" && gunner.player.points == 15,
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
    expect(victim.player.armor == armor && nearby.player.armor == titanArmor,
           "Rattler fragments reached a distant pilot or Titan");
    game.impact(bullet, {.point = nearby.player.feet + Vec3{0, 3.F, 0}});
    expect(nearby.player.armor < titanArmor && nearby.player.armor >= titanArmor - 3,
           "Rattler failed to splash a nearby Titan from terrain");
    game.impact(bullet, {.point = feet});
    const float wounded = victim.player.armor;
    expect(armor - wounded > 0 && armor - wounded <= 3, "Rattler splash at pilot feet");
    const auto oldFeet = nearby.player.feet;
    nearby.player.feet = feet;
    const auto beforeSplash = nearby.player.armor;
    game.impact(bullet, {.point = feet + Vec3{0, 1.F, 0}, .entity = victim.entity});
    expect(nearby.player.armor < beforeSplash && nearby.player.armor >= beforeSplash - 3,
           "Rattler direct hit omitted secondary Titan splash");
    nearby.player.feet = oldFeet;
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
               victim.player.shields.charge == 1500.F,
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
    // === 0.10.3 Acceptance Checks (Items 1-6) ===
    // 1. Sparrow vs airborne enemy Goliath in Downtown (near & far passes > 465 m,
    //    45-tick lock, flares, friendly exclusion, cover, landed exclusion, other seekers).
    {
        Arena domArena(Arena::Layout::downtownHost);
        Game dom(domArena, Chassis::pilot);

        {
            dom.start_match();
            dom.spawn_actor(1, Chassis::viper, {0, 310, 0});
            auto &seat = dom.squad_.at(1);
            seat.player.feet = {0, 310, 0};
            for (auto &d : dom.drones_)
                d.position = {800, 310, 0};
            auto &wingman = dom.drones_.front();
            wingman.position = {0, 380, -70};
            dom.exchange(seat);
            dom.player_.coreCharge = Player::coreCapacity;
            dom.core_input({.core = true});
            expect(!dom.player_.coreCharge && dom.player_.coreTicks == 900 &&
                       dom.projectiles_.size() == ViperKit::swarmSize, "Skyfall empty-sky launch");
            dom.exchange(seat);
            const auto firstId = dom.projectiles_.front().id;
            auto &intruder = dom.drones_[Drone::hornets];
            const auto advance = [&](int frames) {
                while (frames--) {
                    ++dom.tick_;
                    dom.age_effects();
                    dom.tick_abilities(seat.player);
                    dom.update_projectiles();
                }
            };
            advance(120);
            expect(dom.projectiles_.size() == ViperKit::swarmSize && dom.tracers_.empty() &&
                       length(dom.projectiles_[0].position - dom.projectiles_[1].position) > 20,
                   "Skyfall did not spread out and patrol");
            intruder.position = {38, 395, -110};
            advance(120);
            expect(intruder.health == 0 && wingman.health == wingman.max_health(),
                   "Skyfall failed to hunt an arriving hostile selectively");
            advance(659);
            expect(dom.entities_.get(firstId) && seat.player.coreTicks == 1, "early swarm expiry");
            advance(1);
            expect(dom.projectiles_.empty() && !seat.player.coreTicks && !dom.entities_.get(firstId),
                   "Skyfall leaked after 15 seconds");
            dom.exchange(seat);
            dom.player_.coreCharge = Player::coreCapacity;
            dom.core_input({.core = true});
            dom.exchange(seat);
            dom.spawn_actor(1, Chassis::viper, {0, 310, 0});
            advance(1);
            expect(dom.projectiles_.empty(), "Skyfall transferred to a new life");
            std::cout << "PASS Skyfall launch, patrol, late interception, lifetime and retirement\n";
        }

        {
            dom.start_match();
            dom.spawn_actor(1, Chassis::viper, {0, 310, 0});
            dom.spawn_actor(2, Chassis::medium, {0, 310, -30});
            auto &slot = dom.squad_.at(1);
            auto &ground = dom.squad_.at(2);
            ground.player.shieldTicks = 0;
            for (auto &d : dom.drones_)
                d.position = {800, 300, 0};
            dom.exchange(slot);
            auto &p = dom.player_;
            p.feet = {0, 310, 0};
            p.yaw = p.pitch = 0;
            p.coreCharge = Player::coreCapacity;
            dom.fire(1);
            expect(p.core_ready() && !p.cooldown[1] && dom.projectiles_.empty(),
                   "empty sky spent ordnance");
            auto &ally = dom.drones_.front();
            auto &enemy = dom.drones_[Drone::hornets];
            ally.position = {4, 315, -20};
            enemy.position = {4, 315, -45};
            const Vec3 start{0, 315, 0}, end{0, 315, -60};
            const auto fuse = frame(p.chassis).weapons[0].radius;
            const auto near = dom.trace(start, end, false, 0, dom.pilot_, {}, 0, fuse);
            expect(near.entity == ground.entity,
                   "flak fused on an ally or passed through a walker");
            const auto offset = Vec3{4, 0, 0};
            ground.player.feet += offset;
            const auto contact = dom.trace(start, end, false, 0, dom.pilot_, {}, 0, fuse);
            expect(contact.entity == enemy.id &&
                       !dom.trace(start, end, false, 0, dom.pilot_).entity,
                   "air fuse expanded ground hit box or missed a passing drone");
            dom.fire(0);
            expect(p.leftBarrel && p.ammo == 47, "port flak cannon");
            const auto flak = dom.tracers_.back();
            auto &wing = dom.drones_[Drone::hornets + 1];
            wing.position = contact.point + Vec3{12, 0, 0};
            auto &distant = dom.drones_[Drone::hornets + 2];
            distant.position = contact.point + Vec3{ViperKit::fragmentRange + .5F, 0, 0};
            ally.position = contact.point + Vec3{-10, 0, 0};
            const auto initialArmor = ground.player.armor;
            dom.impact(flak, near);
            expect(ground.player.armor < initialArmor && wing.health == wing.max_health() &&
                       enemy.health == enemy.max_health(), "ground impact armed air fragments");
            const auto afterDirect = ground.player.armor;
            dom.splash(ground.player.feet, frame(p.chassis).weapons[1], ground.entity);
            expect(ground.player.armor == afterDirect, "Hydra damaged a ground target");
            dom.impact(flak, contact);
            expect(enemy.health == enemy.max_health() - 80 && wing.health == wing.max_health() - 40 &&
                       ally.health == ally.max_health() && distant.health == distant.max_health() &&
                       ground.player.armor == afterDirect &&
                       dom.bursts_.back().contact == Contact::flakBurst,
                   "flak direct, fragment and friendly damage");
            expect(2 * ViperKit::flakDamage < enemy.max_health() &&
                       3 * ViperKit::flakDamage >= enemy.max_health(), "three-round Hornet kill");
            p.cooldown[0] = 0;
            dom.fire(0);
            expect(!p.leftBarrel && p.ammo == 46, "starboard flak cannon");
            ground.player.feet = {0, 310, -100};
            for (int i = 1; i < 6; ++i)
                dom.drones_[Drone::hornets + i].position = {float(i * 12), 315, -125};
            enemy.diving = ally.diving = true;
            auto &edge = dom.drones_[Drone::hornets + 6];
            auto &outside = dom.drones_[Drone::hornets + 7];
            edge.position = {319, 315, 0};
            outside.position = {321, 315, 0};
            edge.diving = outside.diving = true;
            dom.fire(3);
            const auto flashed = [&](const Drone &drone) {
                return std::ranges::any_of(dom.bursts_, [&](const Burst &b) {
                    return b.contact == Contact::jamHit && b.position == drone.position;
                });
            };
            expect(!enemy.diving && ally.diving && !edge.diving && outside.diving &&
                       flashed(enemy) && flashed(edge) && !flashed(ally) && !flashed(outside) &&
                       enemy.attackTicks >= ViperKit::jamTicks &&
                       dom.bursts_.back().contact == Contact::jamWave,
                   "jammer failed to interrupt hostile dive selectively");
            dom.fire(2);
            dom.fire(1);
            expect(p.scanTicks && p.cooldown[1] == 240 && dom.projectiles_.size() == 4, "Hydra limit");
            for (const auto &shot : dom.projectiles_)
                expect(shot.target != ally.id && std::ranges::count(dom.projectiles_, shot.target,
                                                                    &Projectile::target) == 1,
                       "Hydra duplicate or friendly lock");
            const float groundArmor = ground.player.armor;
            dom.exchange(slot);
            for (int i = 0; i < 60; ++i)
                dom.update_projectiles();
            expect(enemy.health == 0 && ground.player.armor == groundArmor,
                   "missile air-only damage");
            dom.spawn_actor(4, Chassis::aircraft, {});
            dom.spawn_actor(3, Chassis::aircraft, {});
            auto &hostile = dom.squad_.at(4);
            auto &friendly = dom.squad_.at(3);
            for (auto &d : dom.drones_)
                d.position = {800, 300, 0};
            for (auto *jet : {&hostile, &friendly}) {
                jet->player.flight.grounded = false;
                jet->player.flight.position = {0, 315, -110};
                jet->player.lockTicks = Player::lockTime;
                jet->player.lockTarget = slot.entity;
            }
            Input bot{};
            dom.viper_aim(bot, slot.player);
            expect(bot.fire && !bot.sprint, "Viper bot ignored visible aircraft");
            dom.exchange(slot);
            p.cooldown = {};
            p.scanTicks = 0;
            p.equipTicks = p.reloadTicks = 0;
            for (int tick = 0; tick < Player::lockTime; ++tick)
                dom.update_locks({.focus = true});
            expect(p.lockTarget == hostile.entity && p.lockTicks == Player::lockTime,
                   "Viper failed to prioritize a hostile aircraft");
            dom.fire(3);
            expect(!hostile.player.lockTarget.generation && !hostile.player.lockTicks &&
                       hostile.player.jamUntil == dom.tick_ + ViperKit::jamTicks &&
                       friendly.player.lockTicks == Player::lockTime && !friendly.player.jamUntil,
                   "Viper disrupted friendly locks or retained a hostile lock");
            hostile.player.flight.position = {120, 315, -110};
            dom.fire(1);
            expect(!p.cooldown[1], "unscanned Hydra acquired outside its cone");
            dom.fire(2);
            dom.fire(1);
            expect(p.cooldown[1] && dom.projectiles_.back().target == hostile.entity,
                   "radar did not widen the Hydra cone");
            hostile.player.flareTicks = 1;
            dom.guide(dom.projectiles_.back());
            expect(!dom.projectiles_.back().target.generation, "Hydra ignored flares");
            dom.exchange(slot);
            std::cout
                << "PASS Viper proximity flak, team filtering, Hydra, jammer, radar and Skyfall\n";
        }

        {
            dom.start_match();
            for (auto &d : dom.drones_)
                d.position = {};
            auto &wing = dom.drones_.front();
            auto &flags = dom.match_.flags;
            const auto qualify = [&] {
                for (int i = 0; i < air_rules::qualifyTicks; ++i)
                    dom.count_air();
            };
            // Inside A and C, but C is nearer. Crossing the bisector must
            // not carry qualification over to A or contribute to both.
            wing.position = {-40, 160, 0};
            qualify();
            expect(flags[0].airLead == -1 && flags[2].airLead == 0, "overlapping air zones");
            wing.position.x = -85;
            dom.count_air();
            expect(flags[0].airLead == -1 && flags[2].airLead == -1, "borrowed qualification");
            qualify();
            expect(flags[0].airLead == 0 && flags[2].airLead == -1, "air zone reassignment");
            wing.position = dom.match_.flag_pos(0) + Vec3{-144, 300, 0};
            dom.count_air();
            expect(flags[0].airLead == 0, "air exit margin");
            wing.position.x -= 2;
            dom.count_air();
            expect(flags[0].airLead == -1, "air beyond exit margin");
            wing.position = dom.match_.flag_pos(0) + Vec3{-121, 160, 0};
            qualify();
            expect(flags[0].airLead == -1, "new entry through exit margin");
            dom.match_.map = DominationMatch::Map::fissure;
            wing.position = {0, 278, -50};
            qualify();
            expect(flags[2].airLead == 0 && flags[1].airLead == -1, "vertical air centroid");
            std::cout << "PASS airspace overlap, qualification, exit and stacked elevations\n";
        }

        {
            dom.start_match();
            for (auto &d : dom.drones_)
                if (d.team)
                    d.position = {300, 15, 300};
            auto &wing = dom.drones_.front();
            auto &target = dom.drones_[Drone::hornets];
            wing.position = {-130, 248, -202};
            wing.velocity = {35, 0, 0};
            wing.attackTicks = 0;
            target.position = {145, 248, -202};
            dom.steer_fighter(wing);
            expect(wing.interceptTarget == target.id && dom.projectiles_.empty(),
                   "fighter failed to intercept beyond firing range");
            target.position.x = -25;
            dom.steer_fighter(wing);
            expect(dom.projectiles_.size() == 1 && dom.projectiles_.back().source == wing.id,
                   "fighter failed to fire at an exposed target");
            dom.tick_ += 600;
            dom.steer_fighter(wing);
            expect(!wing.interceptTarget.generation && wing.regroupUntil > dom.tick_ &&
                       length(wing.steering) > 34.F,
                   "pursuit did not break off at speed");
            // Put the aircraft on a reciprocal course between steering updates.
            // It must continue forward while banking, including at the ceiling.
            wing.steering = {-35, 0, 0};
            dom.tick_ += 1 - dom.tick_ % 6;
            dom.update_drones();
            expect(wing.velocity.x > 34.F && std::abs(wing.bank) > .01F,
                   "braking instead of banking on a reversal");
            wing.position.y = wing.ceiling();
            wing.velocity = wing.steering = {0, 35, 0};
            const auto before = wing.position;
            ++dom.tick_;
            dom.update_drones();
            expect(wing.position.y <= wing.ceiling() &&
                       length(wing.position - before) > .5F && std::abs(wing.velocity.y) < .1F,
                   "climb stalled against the ceiling");
            std::cout << "PASS pursuit, firing range, regroup, banked reversal and ceiling recovery\n";
        }

        {
            dom.start_match();
            int samples = 0, slow = 0, banked = 0, engaged = 0;
            FighterSpacing downtown;
            float distance = 0;
            for (int tick = 1; tick <= 1200; ++tick) {
                dom.match_.elapsed = ++dom.tick_;
                std::array<Vec3, Drone::combatCount> before{};
                for (const auto &d : dom.drones_)
                    if (d.hornet())
                        before[d.slot] = d.position;
                dom.update_drones();
                dom.count_air();
                dom.update_projectiles();
                dom.entities_.drainFacts(dom.facts_);
                if (tick % 30 == 0)
                    downtown.sample(dom);
                for (const auto &d : dom.drones_) {
                    if (!d.hornet() || !d.health || tick <= 120)
                        continue;
                    const float step = length(d.position - before[d.slot]);
                    expect(std::isfinite(step) && step <= 1.06F && domArena.inside(d.position, 4),
                           "fighter left bounds or exceeded velocity budget");
                    ++samples;
                    distance += step;
                    slow += step < 10.F / 60;
                    banked += std::abs(d.bank) > .25F;
                    engaged += d.interceptTarget.generation != 0;
                }
            }
            downtown.report("Downtown");
            expect(downtown.crowded * 10 < downtown.samples && downtown.neighbors < 2 * downtown.samples,
                   "Downtown flights collapsed into one dogfight");
            std::cout << "Downtown live fighter samples " << samples << ", mean speed "
                      << distance * 60 / std::max(1, samples) << " m/s, below 10 m/s " << slow
                      << ", banked " << banked << ", intercepting " << engaged << '\n';
            expect(samples > 10000 && slow * 20 < samples && distance * 60 > 25 * samples &&
                       banked > samples / 10 && engaged > 0,
                   "fighter momentum, banking or interception");
        }

        // Isolate a blue flock over an open street, with a closer ally and
        // one exposed opponent. Run the normal mark, release and hit paths.
        {
            dom.start_match();
            const Vec3 street{0, .12F, DominationMatch::spacing};
            dom.spawn_actor(1, Chassis::pilot, street);
            dom.spawn_actor(2, Chassis::pilot, street + Vec3{12, 0, 0});
            auto &ally = dom.squad_.at(1).player;
            auto &enemy = dom.squad_.at(2);
            auto &lead = dom.drones_[Drone::matchScouts];
            for (int i = 0; i < Drone::scoutsPerSide; ++i) {
                auto &d = dom.drones_[Drone::matchScouts + i];
                d.position = street + Vec3{0, 14, float(2 * i - 5)};
                dom.entities_.setPosition(d.id, d.position);
            }
            const auto scan = [&] {
                ++dom.tick_;
                dom.update_locusts();
            };
            const auto acquire = [&] {
                for (int i = 0; i < 306 && !enemy.player.markedTicks; ++i)
                    scan();
                expect(enemy.player.markedTicks && !ally.markedTicks,
                       "team Locusts missed enemy or marked friendly pilot");
            };
            acquire();
            int shots = 0;
            for (int i = 0; i < 240; ++i) {
                const auto before = dom.projectiles_.size();
                scan();
                if (dom.projectiles_.size() > before) {
                    expect(dom.projectiles_.back().droneTeam == 0, "Locust pulse lost its team");
                    ++shots;
                }
                dom.update_projectiles();
            }
            expect(shots == 4 && enemy.player.armor < 100 && ally.armor == 100 &&
                       !enemy.player.markedTicks && dom.projectiles_.empty(),
                   "Locust salvo size, impact, friendly protection or recovery");
            acquire();
            for (int i = 1; i < 60; ++i)
                scan();
            {
                const auto roof = enemy.player.feet + Vec3{0, 4, 0};
                birch::SolidBox cover(domArena.physics(),
                                      {roof - Vec3{6, .5F, 6}, roof + Vec3{6, .5F, 6}});
                scan();
                expect(!enemy.player.markedTicks && dom.projectiles_.empty(),
                       "Locust fired through cover on release tick");
            }
            acquire();
            enemy.player.cloakTicks = 1;
            scan();
            expect(!enemy.player.markedTicks, "Locust ignored cloak");
            enemy.player.cloakTicks = 0;
            acquire();
            dom.spawn_actor(2, Chassis::pilot, street + Vec3{12, 0, 0});
            scan();
            expect(!enemy.player.markedTicks, "Locust hunt transferred across deployments");
            acquire();
            dom.drone_hit(lead, 1.F, enemy.entity, 2);
            for (int i = 0; i < 60; ++i)
                scan();
            expect(!enemy.player.markedTicks && dom.projectiles_.empty(),
                   "scattered Locusts continued a volley");
            std::cout << "PASS Locust volley, teams, cover, cloak, redeployment and scatter\n";
        }

        const auto aim_at = [&](Player &p, Vec3 eye, Vec3 target) {
            const auto d = target - eye;
            p.yaw = std::atan2(d.x, -d.z);
            p.pitch = std::clamp(std::atan2(d.y, std::hypot(d.x, d.z)), -1.35F, 1.48F);
        };

        struct PassCase {
            const char *name;
            Vec3 pilotPos;
            int elapsed;
            bool expectBeyond465;
        };
        const std::array<PassCase, 3> passes{{
            {"Flag A near pass", DominationMatch::flag(0) + Vec3{0, .12F, 0}, 1508, false},
            // Avoid the headquarters over C on the far pass, preserving the >520 m check.
            {"Flag A far pass", DominationMatch::flag(0) + Vec3{-10, .12F, 0}, 240, true},
            {"Spawn far pass",
             {-324.F, Arena::downtown_ground(-324.F, -4.F) + .12F, -4.F},
             0,
             true},
        }};
        for (const auto &c : passes) {
            dom.start_match();
            dom.match_.roster[1].human = dom.match_.roster[1].ready = true;
            dom.match_.roster[1].next = {0, 6}; // AR + Sparrow
            dom.match_.roster[2].human = dom.match_.roster[2].ready = true;
            dom.match_.elapsed = c.elapsed;
            dom.spawn_actor(1, Chassis::pilot, c.pilotPos);
            dom.spawn_actor(2, Chassis::goliath, {});
            auto &pilotSlot = dom.squad_.at(1);
            auto &shipSlot = dom.squad_.at(2);
            pilotSlot.player.selected = 6;
            pilotSlot.player.ammo = pilot_gun(6).magazine;
            pilotSlot.player.equipTicks = 0;

            const float startDist =
                length(shipSlot.player.flight.position - (pilotSlot.player.feet + Vec3{0, 1.5F, 0}));
            expect(c.expectBeyond465 ? startDist > 520.F : startDist < 465.F,
                   "Sparrow pass geometry");

            for (int t = 0; t < Player::lockTime; ++t) {
                dom.exchange(pilotSlot);
                aim_at(dom.player_, dom.camera().eye, shipSlot.player.flight.position);
                dom.update_locks({.focus = true});
                if (t == Player::lockTime - 2) {
                    dom.fire(0);
                    expect(dom.projectiles_.empty(), "Sparrow fired before 45-tick lock");
                }
                dom.exchange(pilotSlot);
            }
            std::cout << c.name << " range " << startDist << " lock " << pilotSlot.player.lockTicks
                      << "/" << Player::lockTime << '\n';
            expect(pilotSlot.player.lockTicks == Player::lockTime &&
                       pilotSlot.player.lockTarget == shipSlot.entity,
                   "Sparrow failed 45-tick lock on airborne Goliath");
            dom.exchange(pilotSlot);
            aim_at(dom.player_, dom.camera().eye, shipSlot.player.flight.position);
            dom.fire(0);
            dom.exchange(pilotSlot);
            expect(dom.projectiles_.size() == 1 && dom.projectiles_.front().weapon == WeaponId::sparrow,
                   "Sparrow did not launch with stable weapon ID");
            const float beforeArmor = shipSlot.player.armor;
            for (int t = 0; t < 340 && shipSlot.player.armor == beforeArmor; ++t) {
                ++dom.match_.elapsed;
                dom.exchange(shipSlot);
                dom.advance_player({});
                dom.exchange(shipSlot);
                dom.update_projectiles();
            }
            expect(shipSlot.player.armor == beforeArmor - 500.F,
                   "Sparrow missed airborne Goliath on clear pass");
        }

        // Negative & preservation cases: flares, friendly exclusion, cover, landed aircraft, Lynx 465 m.
        dom.start_match();
        dom.match_.roster[1].human = dom.match_.roster[1].ready = true;
        dom.match_.roster[1].next = {0, 6};
        dom.match_.elapsed = 0;
        dom.spawn_actor(1, Chassis::pilot, DominationMatch::flag(0) + Vec3{0, .12F, 0});
        dom.spawn_actor(2, Chassis::goliath, {});
        dom.spawn_actor(3, Chassis::goliath, {}); // Friendly team 0
        auto &pSlot = dom.squad_.at(1);
        auto &enemyShip = dom.squad_.at(2);
        auto &allyShip = dom.squad_.at(3);
        pSlot.player.selected = 6;
        pSlot.player.equipTicks = 0;

        dom.exchange(pSlot);
        aim_at(dom.player_, dom.camera().eye, allyShip.player.flight.position);
        dom.update_locks({.focus = true});
        expect(!dom.player_.lockTicks, "Sparrow locked friendly Goliath");

        enemyShip.player.flareTicks = Player::flareDuration;
        aim_at(dom.player_, dom.camera().eye, enemyShip.player.flight.position);
        dom.update_locks({.focus = true});
        expect(!dom.player_.lockTicks, "Sparrow locked flaring Goliath");
        enemyShip.player.flareTicks = 0;

        enemyShip.player.flight.grounded = true;
        aim_at(dom.player_, dom.camera().eye, enemyShip.player.flight.position);
        dom.update_locks({.focus = true});
        expect(!dom.player_.lockTicks, "Sparrow locked landed Goliath");
        enemyShip.player.flight.grounded = false;

        const Vec3 eye = dom.camera().eye;
        const Vec3 roofCenter = eye + normalized(enemyShip.player.flight.position - eye) * 4.F;
        {
            birch::SolidBox cover(domArena.physics(),
                                  {roofCenter - Vec3{3.F, 1.F, 3.F}, roofCenter + Vec3{3.F, 1.F, 3.F}});
            aim_at(dom.player_, eye, enemyShip.player.flight.position);
            dom.update_locks({.focus = true});
            expect(!dom.player_.lockTicks, "Sparrow locked through cover");
        }
        dom.exchange(pSlot);

        dom.spawn_actor(1, Chassis::lynx, DominationMatch::flag(0) + Vec3{0, .12F, 0});
        dom.exchange(dom.squad_.at(1));
        aim_at(dom.player_, dom.camera().eye, enemyShip.player.flight.position);
        dom.update_locks({.focus = true});
        expect(!dom.player_.lockTicks, "Lynx exceeded 465 m seeker lock limit");
        dom.exchange(dom.squad_.at(1));
        std::cout << "PASS Sparrow near/far Goliath lock (>465 m), hit, flares, friendly, cover, "
                     "landed and seeker preservation\n";
    }

    // The non-Domination host now serves City Roam. Keep the original Harbor
    // arena for the isolated flight and ballistics fixtures above.
    Arena roam(Arena::Layout::roamHost);
    // 2. Bullet travel & tracers: distant hit beyond former cutoff + blocked shot for all 3 classes,
    //    safe retirement math, and multiplayer 32-tracer segment priority & remote visibility.
    {
        Tracer extreme({0, 0, 0}, {0, 0, -2000}, {1, 1, 1, 1}, 3);
        extreme.drag = .09F;
        expect(extreme.flight_ticks(2000.F) == Tracer::maxLife, "asymptote retirement overflow");

        const auto test_ballistic = [&](Chassis shooterChassis, float dist, int pilotSlot = 0) {
            game.restart(Chassis::medium);
            auto &shooter = deploy(1, shooterChassis);
            auto &target = deploy(2, shooterChassis == Chassis::pilot ? Chassis::pilot
                                                                      : Chassis::heavy);
            const bool air = is_aircraft(shooterChassis);
            const float y = air ? 260.F : .12F;
            shooter.player.feet = {0.F, y, 0.F};
            shooter.player.flight.position = shooter.player.feet + Vec3{0, 1.1F, 0};
            shooter.player.flight.grounded = !air;
            shooter.player.flight.heading = 0.F;
            shooter.player.yaw = 0.F;
            shooter.player.firstPerson = true;
            if (shooterChassis == Chassis::pilot) {
                shooter.player.selected = pilotSlot;
                shooter.player.ammo = pilot_gun(pilotSlot).magazine;
            }
            if (shooterChassis == Chassis::goliath) {
                shooter.player.selected = 0;
                shooter.player.spin = 12;
            }
            target.player.feet = {0.F, y, -dist};
            target.player.flight.position = target.player.feet + Vec3{0, 1.1F, 0};
            const float targetH = frame(target.player.chassis).height;

            const auto fire_and_step = [&](bool addCover) {
                std::optional<birch::SolidBox> blocker;
                if (addCover)
                    blocker.emplace(arena.physics(),
                                    birch::Aabb{{-4.F, y - 2.F, -dist * .5F - 1.F},
                                                {4.F, y + 12.F, -dist * .5F + 1.F}});
                const float startHp = target.player.armor;
                game.exchange(shooter);
                const float extra = std::max(0.F, dist - Tracer::instantRange);
                const float dropRate = shooterChassis == Chassis::goliath ? 0.F
                                       : shooterChassis == Chassis::pilot && pilotSlot != 2
                                           ? .000018F
                                           : .000012F;
                const Vec3 aimPoint =
                    target.player.feet + Vec3{0, targetH * .5F + dropRate * extra * extra, 0};
                const Vec3 delta = aimPoint - game.camera().eye;
                game.player_.yaw = std::atan2(delta.x, -delta.z);
                game.player_.pitch = std::atan2(delta.y, std::hypot(delta.x, delta.z));
                if (air) {
                    game.player_.flight.heading = game.player_.yaw;
                    game.player_.flight.pitch = game.player_.pitch;
                }
                game.fire(0);
                game.exchange(shooter);
                for (int t = 0; t < 60 && !game.tracers_.empty(); ++t) {
                    game.advance_rounds();
                    game.age_effects();
                }
                return startHp - target.player.armor;
            };
            expect(fire_and_step(false) > 0.F, "distant ballistic shot missed beyond former cutoff");
            shooter.player.cooldown = {};
            if (shooterChassis == Chassis::goliath)
                shooter.player.spin = 12;
            expect(fire_and_step(true) == 0.F, "ballistic shot penetrated cover");
        };
        test_ballistic(Chassis::pilot, 280.F, 0);
        test_ballistic(Chassis::pilot, 420.F, 2);
        test_ballistic(Chassis::light, 320.F);
        test_ballistic(Chassis::aircraft, 450.F);
        test_ballistic(Chassis::goliath, 560.F);

        const auto server = std::make_unique<BasinHost>("127.0.0.1");
        auto &mpHost = *server;
        const auto shooterConnection = std::make_unique<BasinClient>(roam, mpHost.invite());
        const auto observerConnection = std::make_unique<BasinClient>(roam, mpHost.invite());
        auto &shooterClient = *shooterConnection;
        auto &observerClient = *observerConnection;
        const auto mpStep = [&] {
            mpHost.pump();
            mpHost.pump();
            shooterClient.poll();
            observerClient.poll();
        };
        for (int i = 0; i < 80 && (!shooterClient.ready() || !observerClient.ready()); ++i)
            mpStep();
        expect(shooterClient.ready() && observerClient.ready(), "tracer clients did not join");
        shooterClient.send({}, int(Chassis::pilot));
        observerClient.send({}, int(Chassis::pilot));
        for (int i = 0; i < 12; ++i)
            mpStep();
        auto &srv = const_cast<Game &>(mpHost.world());
        for (int k = 0; k < 36; ++k) {
            Tracer noise({260.F, 1.F, 260.F}, {265.F, 1.F, 260.F}, {1, 1, 1, 1}, 4);
            noise.life = 10;
            srv.tracers_.push_back(noise);
        }
        const Vec3 obsFeet = observerClient.view.player().feet;
        Tracer incoming({obsFeet.x + 2.F, obsFeet.y + 1.5F, obsFeet.z - 600.F},
                        {obsFeet.x + 2.F, obsFeet.y + 1.5F, obsFeet.z + 80.F}, {1, .5F, .1F, 1},
                        10, .1F, 4.F);
        incoming.source = srv.squad_.at(1).entity;
        incoming.trail = Trail::pilot;
        incoming.drag = .012F;
        incoming.drop = 0.F;
        incoming.age = 23;
        incoming.previous = incoming.tip();
        incoming.tail = incoming.previous - Vec3{0, 0, 4.F};
        incoming.life = 8;
        srv.tracers_.push_back(incoming);
        mpHost.pump();
        mpHost.pump();
        observerClient.poll();
        expect(observerClient.privateBytes <= 4096 &&
                   observerClient.view.tracers().size() == 32 &&
                   std::ranges::any_of(observerClient.view.tracers(),
                                       [&](const Tracer &tr) {
                                           return tr.trail == Trail::pilot &&
                                                  length(tr.segment().second -
                                                         (obsFeet + Vec3{2.F, 1.5F, 0.F})) < 35.F;
                                       }),
               "remote client missed prioritized long-range travelling tracer segment");
        std::cout << "PASS bullet travel (>140/215/350/500 m), cover block, asymptote bound and "
                     "32-tracer segment priority\n";
    }

    // 3 & 4. Kill feed & Death camera in Domination (direct kill, weapon swap before impact,
    //        critical/ejection credit, wire replication, camera direction over time, fixed point,
    //        no replacement-occupant tracking, delayed critical death, skip, ejection, no-attacker).
    {
        const auto server = std::make_unique<BasinHost>("127.0.0.1", 0, HarborTime::day, true,
                                                        DominationMatch::Map::downtown);
        auto &domHost = *server;
        Arena domClientArena(Arena::Layout::downtown);
        const auto first = std::make_unique<BasinClient>(domClientArena, domHost.invite());
        const auto second = std::make_unique<BasinClient>(domClientArena, domHost.invite());
        auto &c1 = *first;
        auto &c2 = *second;
        const auto domStep = [&] {
            domHost.pump();
            domHost.pump();
            c1.poll();
            c2.poll();
        };
        for (int i = 0; i < 120 && (!c1.ready() || !c2.ready()); ++i)
            domStep();
        expect(c1.ready() && c2.ready(), "Domination killfeed/deathcam clients");
        c1.send({.loadout = 5});  // AR + Rocket Launcher
        c2.send({.loadout = 16}); // SMG + Sparrow
        for (int i = 0; i < DominationMatch::openingTicks + 60 &&
                        (!c1.view.match().live() || !c2.view.match().live());
             ++i)
            domStep();
        expect(c1.view.match().live() && c2.view.match().live(), "killfeed opening timeout");

        auto &dg = const_cast<Game &>(domHost.world());
        // Use a clear line of fire on the Market Quarter street, away from the subway pillars.
        const auto lane = [](float x, float offset = 0.F) {
            const float z = DominationMatch::spacing + offset;
            return Vec3{x, Arena::downtown_ground(x, z) + .12F, z};
        };
        dg.spawn_actor(1, Chassis::pilot, lane(-20));
        dg.spawn_actor(2, Chassis::pilot, lane(20));
        auto &s1 = dg.squad_.at(1);
        auto &s2 = dg.squad_.at(2);
        s1.player.selected = 2; // Sniper
        s1.player.ammo = 4;
        s1.player.equipTicks = 0;
        const Vec3 attackerPos = s1.player.feet + Vec3{0, frame(Chassis::pilot).height * .65F, 0};
        s2.player.yaw = 0.F;
        dg.exchange(s1);
        const Vec3 d = (s2.player.feet + Vec3{0, 1.F, 0}) - dg.camera().eye;
        dg.player_.yaw = std::atan2(d.x, -d.z);
        dg.player_.pitch = std::atan2(d.y, std::hypot(d.x, d.z));
        dg.fire(0);
        dg.exchange(s1);
        dg.advance_rounds();
        expect(s2.player.armor <= 0 && dg.match_.feed[0].source == 1 &&
                   dg.match_.feed[0].victim == 2 && dg.match_.feed[0].weapon == WeaponId::sniper &&
                   s2.player.killCamTicks == 210 &&
                   length(s2.player.killCamTarget - attackerPos) < .01F,
               "direct kill feed weapon or non-Goliath death camera capture");

        dg.exchange(s2);
        const auto cam0 = dg.camera();
        const Vec3 dir0 = normalized(cam0.target - cam0.eye);
        const Vec3 toTarget = normalized(attackerPos - cam0.eye);
        expect(dot(dir0, toTarget) < .2F, "death camera started already snapped to attacker");
        dg.exchange(s2);
        // Move attacker & replace occupant at seat 1.
        dg.spawn_actor(1, Chassis::pilot, lane(150));
        // Enter the Domination respawn flow before sampling the 66-tick pan.
        // The first control tick shortens the death view for the spawn map.
        dg.step_control(2);
        expect(s2.player.killCamTicks == DominationMatch::deathViewTicks,
               "Domination death view did not start");
        for (int k = 0; k < 33; ++k)
            dg.step_control(2);
        dg.exchange(s2);
        const auto camMid = dg.camera();
        const Vec3 dirMid = normalized(camMid.target - camMid.eye);
        expect(dot(dirMid, toTarget) > dot(dir0, toTarget) + .3F && dot(dirMid, toTarget) < .98F,
               "death camera did not ease smoothly at mid-pan");
        dg.exchange(s2);
        for (int k = 0; k < 35; ++k)
            dg.step_control(2);
        dg.exchange(s2);
        const auto camEnd = dg.camera();
        const Vec3 dirEnd = normalized(camEnd.target - camEnd.eye);
        expect(dot(dirEnd, toTarget) > .999F &&
                   length(dg.player_.killCamTarget - attackerPos) < .01F,
               "death camera missed fixed attacker point or followed replacement occupant");
        dg.exchange(s2);

        domHost.pump();
        domHost.pump();
        c1.poll();
        c2.poll();
        expect(c1.publicBytes <= 4096 && c1.privateBytes <= 4096 &&
                   c1.view.match().feed[0].weapon == WeaponId::sniper &&
                   c2.view.player().killCamTicks > 0,
               "Domination kill feed / death cam snapshot replication or budget");

        // Weapon swap before delayed projectile impact cannot rewrite the kill.
        dg.spawn_actor(1, Chassis::pilot, lane(-30));
        dg.spawn_actor(2, Chassis::pilot, lane(30));
        s1.player.selected = 5; // Rocket Launcher
        s1.player.ammo = 1;
        s1.player.equipTicks = 0;
        dg.exchange(s1);
        const Vec3 d2 = (s2.player.feet + Vec3{0, 1.F, 0}) - dg.camera().eye;
        dg.player_.yaw = std::atan2(d2.x, -d2.z);
        dg.player_.pitch = std::atan2(d2.y, std::hypot(d2.x, d2.z));
        dg.fire(0);
        dg.player_.selected = 1; // Swap to SMG before impact!
        dg.exchange(s1);
        for (int t = 0; t < 45 && s2.player.armor > 0; ++t)
            dg.update_projectiles();
        expect(s2.player.armor <= 0 && dg.match_.feed[0].weapon == WeaponId::rocketLauncher,
               "weapon swap before impact rewrote kill feed weapon");

        // Aircraft have a timed emergency. Walkers now have a health-based last stand.
        dg.match_.roster[2].vehicle = Chassis::aircraft;
        dg.spawn_actor(2, Chassis::pilot, lane(10, 4));
        dg.board(2);
        dg.spawn_actor(1, Chassis::pilot, lane(-40));
        const int killsBefore = dg.match_.roster[1].kills;
        const int pointsBefore = dg.match_.roster[1].points;
        const Vec3 disablerPos = s1.player.feet + Vec3{0, frame(Chassis::pilot).height * .65F, 0};
        dg.exchange(s1);
        dg.hit_player(s2, 5000.F, ShotKind::laser, true, 0, {1, 0, 0}, WeaponId::chargeRifle);
        dg.exchange(s1);
        expect(s2.player.critical == 180 && !s2.player.killCamTicks &&
                   s2.player.disablingWeapon == WeaponId::chargeRifle &&
                   dg.match_.roster[1].kills == killsBefore &&
                   dg.match_.roster[1].points == pointsBefore,
               "lost critical hit source or awarded before the chance to eject");
        s1.player.feet = lane(200);
        for (int t = 0; t < 185 && s2.player.armor > 0; ++t)
            dg.step_control(2);
        expect(s2.player.armor <= 0 && s2.player.killCamTicks == 210 - Player::wreckDuration &&
                   length(s2.player.killCamTarget - disablerPos) < .01F &&
                   dg.match_.feed[0].weapon == WeaponId::chargeRifle &&
                   dg.match_.roster[1].kills == killsBefore + 2 &&
                   dg.match_.roster[1].points == pointsBefore + 15,
               "delayed critical death lost disabling attacker position or double-awarded");
        s2.input.skipCam = true;
        dg.step_control(2);
        expect(!s2.player.killCamTicks && dg.match_.roster[2].respawn > 0,
               "death camera skip or respawn timing broken");

        // Successful ejection gets NO pan; voluntary Goliath bailout under fire preserves captured weapon.
        dg.match_.roster[2].vehicle = Chassis::goliath;
        dg.spawn_actor(2, Chassis::pilot, lane(0));
        dg.board(2);
        dg.spawn_actor(1, Chassis::pilot, lane(-20));
        const int killsBeforeEject = dg.match_.roster[1].kills;
        dg.exchange(s1);
        dg.hit_player(s2, 155.F, ShotKind::seeker, true, 0, {1, 0, 0}, WeaponId::sparrow);
        s1.player.selected = 0;
        dg.exchange(s1);
        expect(!s2.player.critical && dg.dismount(2, true), "voluntary Goliath ejection");
        expect(s2.player.armor > 0 && !s2.player.killCamTicks &&
                   dg.match_.feed[0].weapon == WeaponId::sparrow &&
                   dg.match_.roster[1].kills == killsBeforeEject + 1,
               "ejection credit weapon or unwanted death camera pan");
        std::cout << "PASS kill feed (direct, swap, critical, ejection) and death camera (pan, "
                     "fixed point, delayed critical, skip, ejection)\n";
    }

    // 6. Pilot jump kit & gravity: normal jump, boosted jump, ledge drop, grapple release,
    //    Domination ejection; solo vs multiplayer equality & pure -29 m/s^2 post-boost gravity.
    {
        Arena soloArena;
        const auto run_jump_compare = [&](bool boosted) {
            Game solo(soloArena, Chassis::pilot);
            for (int i = 0; i < 6; ++i)
                solo.step({});
            const float soloBase = solo.player().feet.y;

            BasinHost mpHost("127.0.0.1");
            BasinClient mpClient(roam, mpHost.invite());
            const auto mpStep = [&] {
                mpHost.pump();
                mpHost.pump();
                mpClient.poll();
            };
            for (int i = 0; i < 60 && !mpClient.ready(); ++i)
                mpStep();
            mpClient.send({}, int(Chassis::pilot));
            for (int i = 0; i < 12; ++i)
                mpStep();
            const float mpBase = mpClient.view.player().feet.y;

            float prevVy = 0.F;
            for (int t = 1; t <= 90; ++t) {
                Input in{};
                if (t == 1 || (boosted && t == 25))
                    in.jump = true;
                solo.step(in);
                mpClient.send(in);
                mpStep();
                const auto &sp = solo.player();
                const auto &np = mpClient.view.player();
                expect(std::abs((sp.feet.y - soloBase) - (np.feet.y - mpBase)) < .002F &&
                           std::abs(sp.velocity.y - np.velocity.y) < .005F,
                       "solo vs multiplayer pilot vertical mismatch");
                if (boosted && t >= 26 && t <= 34)
                    expect(std::abs((sp.velocity.y - prevVy) / stepSeconds + 14.5F) < .1F,
                           "gravity did not act during pilot brief boost");
                if (boosted && t >= 35 && sp.airborne && prevVy != 0.F && sp.feet.y > soloBase + .5F)
                    expect(std::abs((sp.velocity.y - prevVy) / stepSeconds + 29.F) < .1F,
                           "post-boost pilot acceleration deviated from -29 m/s^2");
                if (!boosted && t >= 23 && sp.airborne && sp.feet.y > soloBase + .5F)
                    expect(std::abs((sp.velocity.y - prevVy) / stepSeconds + 29.F) < .1F,
                           "normal jump descent deviated from -29 m/s^2");
                prevVy = sp.velocity.y;
            }
        };
        run_jump_compare(false);
        run_jump_compare(true);

        {
            birch::SolidBox ledge(soloArena.physics(), {{-3.F, 11.F, 19.F}, {3.F, 12.F, 25.F}});
            Game g(soloArena, Chassis::pilot);
            g.reset_player(Chassis::pilot, {0.F, 12.05F, 22.F});
            for (int i = 0; i < 10; ++i)
                g.step({});
            int dropTick = -1, checked = 0;
            float prevVy = 0.F;
            bool prevAir = false;
            for (int t = 1; t <= 120; ++t) {
                g.step({.forward = 1.F, .sprint = true});
                const auto &p = g.player();
                if (dropTick < 0 && p.airborne)
                    dropTick = t;
                if (dropTick >= 0 && t > dropTick + 3 && prevAir && p.airborne && p.feet.y > 1.F) {
                    expect(std::abs((p.velocity.y - prevVy) / stepSeconds + 29.F) < .1F,
                           "ledge drop received passive jet assistance");
                    ++checked;
                }
                if (dropTick >= 0 && !p.airborne)
                    break;
                prevVy = p.velocity.y;
                prevAir = p.airborne;
            }
            expect(checked >= 35, "ledge drop did not sample free fall");
        }

        {
            Game g(soloArena, Chassis::pilot);
            g.start_gauntlet();
            const auto delta = course::anchors.front() - g.camera().eye;
            g.step({.yawDelta = g.player().yaw - std::atan2(delta.x, -delta.z),
                    .pitchDelta =
                        std::atan2(delta.y, std::hypot(delta.x, delta.z)) - g.player().pitch,
                    .grapple = true});
            for (int i = 0; i < 18; ++i)
                g.step({.forward = 1.F});
            g.step({.grapple = true});
            float prevVy = g.player().velocity.y;
            int checked = 0;
            for (int t = 0; t < 60 && g.player().airborne; ++t) {
                g.step({});
                if (g.player().airborne && g.player().feet.y > .6F) {
                    expect(std::abs((g.player().velocity.y - prevVy) / stepSeconds + 29.F) < .1F,
                           "grapple release received passive jet assistance");
                    ++checked;
                }
                prevVy = g.player().velocity.y;
            }
            expect(checked >= 20, "grapple release did not sample ballistic descent");
        }

        {
            Arena domArena(Arena::Layout::downtownHost);
            Game g(domArena, Chassis::pilot);
            g.start_match();
            g.match_.stage = DominationMatch::Stage::live;
            g.match_.roster[1].human = g.match_.roster[1].ready = true;
            g.match_.roster[1].vehicle = Chassis::medium;
            // Measure the full ballistic arc on an open street, clear of the station canopy.
            g.spawn_actor(DominationMatch::seats + 1, Chassis::medium,
                          {0, .12F, DominationMatch::spacing});
            g.board(1);
            auto &slot = g.squad_.at(1);
            slot.player.lastStand = true;
            slot.input.eject = true;
            g.step_domination();
            float prevVy = slot.player.velocity.y;
            int checked = 0;
            for (int t = 0; t < 130 && slot.player.airborne; ++t) {
                slot.input = {};
                g.step_domination();
                if (slot.player.airborne && slot.player.feet.y > 1.F) {
                    expect(std::abs((slot.player.velocity.y - prevVy) / stepSeconds + 29.F) < .15F,
                           "ejection received passive jet assistance");
                    ++checked;
                }
                prevVy = slot.player.velocity.y;
            }
            expect(checked >= 90, "ejection did not sample full rise and descent");
        }
        // Goliath 400 m ejection free fall past -100 m/s: air-jump and grapple must not throw!
        {
            Arena domArena(Arena::Layout::downtownHost);
            Game g(domArena, Chassis::pilot);
            g.start_match();
            g.match_.stage = DominationMatch::Stage::live;
            g.match_.roster[1].human = g.match_.roster[1].ready = true;
            g.match_.roster[1].vehicle = Chassis::goliath;
            g.spawn_actor(1, Chassis::pilot, DominationMatch::flag(2) + Vec3{0, .12F, 0});
            g.board(1);
            auto &slot = g.squad_.at(1);
            expect(g.dismount(1, true) && slot.player.feet.y > 395.F, "high Goliath eject");
            for (int t = 0; t < 290 && slot.player.velocity.y > -105.F; ++t) {
                slot.input = {};
                g.step_domination();
            }
            expect(slot.player.airborne && slot.player.velocity.y <= -105.F,
                   "pilot did not exceed 100 m/s downward speed after 400 m Goliath eject");
            slot.input = {.jump = true};
            g.step_domination();
            expect(slot.player.velocity.y > 0.F, "high-speed air-jump failed to arrest fall");
        }
        std::cout << "PASS pilot jump kit & gravity (normal, boost, ledge, grapple, eject; solo == "
                     "MP)\n";
    }

    {
        Arena olympus(Arena::Layout::assault);
        auto session = std::make_unique<Game>(olympus, Chassis::pilot);
        auto &sim = *session;
        auto &front = *sim.assault_;
        // Check both teams' full flight corridors at every reinforcement line.
        for (int stage : {0, 1, 2, 4, 5, 6}) {
            front.stage = stage;
            for (front.line = 0; front.line <= front.approaches[stage]; ++front.line)
                for (int team : {0, 1}) {
                    Transport t{};
                    t.team = team;
                    t.carrier = true;
                    expect(sim.transport_route(t) && t.entry.y > t.hover.y &&
                               olympus.inside(t.hover, 24.F) &&
                               olympus.inside(t.hover + Vec3{t.direction() * 18.F, 0, 0}, 24.F),
                           "missing Assault carrier route");
                }
        }
        front.stage = front.line = 0;
        const auto checkRoster = [&] {
            expect(sim.drones_.size() == 32, "Assault drone count");
            for (int team : {0, 1}) {
                int fighters = 0, strikes = 0, scouts = 0;
                for (const auto &d : sim.drones_) {
                    expect(&d == &sim.drones_.at(d.slot), "Assault carrier slot mismatch");
                    if (d.team != team)
                        continue;
                    fighters += d.hornet();
                    strikes += d.harpoon();
                    scouts += d.locust();
                }
                expect(fighters == 12 && strikes == 1 && scouts == 3, "Assault drone mix");
            }
        };
        checkRoster();
        auto &scout = sim.drones_.back();
        sim.drone_hit(scout, 1.F, sim.squad_.at(1).entity, 1);
        for (const auto &d : sim.drones_)
            expect(bool(d.scatterTicks) == (d.locust() && d.team == 1),
                   "Assault scatter crossed flock boundary");
        std::array<birch::EntityHandle, 8> lost{};
        for (int i = 0; i < 8; ++i) {
            auto &d = sim.drones_[i % 4 + (i / 4) * Drone::assault.fighters];
            lost[i] = d.id;
            sim.retire_drone(d);
        }
        sim.step({});
        expect(sim.transports_[1].active() && sim.transports_[3].active() &&
                   !sim.transports_[0].active() && !sim.transports_[2].active(),
               "Assault did not dispatch both drone carriers");
        for (int i = 0; i < 1400; ++i) {
            ++sim.tick_;
            sim.step_transports();
        }
        for (int i = 0; i < 8; ++i) {
            const auto &d = sim.drones_[i % 4 + (i / 4) * Drone::assault.fighters];
            expect(d.health == d.max_health() && d.id != lost[i] && sim.entities_.alive(d.id) &&
                       !d.interceptTarget.generation && !d.diving && olympus.inside(d.position, 4.F),
                   "carrier failed to return a new drone life");
        }
        checkRoster();
        sim.restart(Chassis::pilot);
        checkRoster();
        expect(!sim.transports_[1].active() && !sim.transports_[3].active(),
               "carrier survived match restart");
        std::cout << "PASS Assault air resupply, routes, fresh lives and restart\n";
        FighterSpacing launch, combat;
        launch.sample(sim);
        launch.report("Assault launch");
        expect(launch.samples == 24 && !launch.crowded &&
                   launch.overhead <= 2 * launch.samples,
               "Assault launch flights overlap");
        for (int i = 1; i <= 1800; ++i) {
            sim.match_.elapsed = ++sim.tick_;
            sim.update_drones();
            sim.count_air();
            sim.update_projectiles();
            sim.entities_.drainFacts(sim.facts_);
            if (i % 30 == 0)
                combat.sample(sim);
        }
        combat.report("Assault combat");
        // Keep the same minimum live fraction across 60 samples at half strength.
        expect(combat.samples > 1000 && combat.crowded * 8 < combat.samples &&
                   combat.overhead < 6 * combat.samples,
               "Assault patrols crowded the same air column");
    }
    {
        assault::MatchState front;
        front.stage = 2;
        front.line = front.approaches[2];
        front.progress[2] = front.progress[3] = .5F;
        for (int i = 0; i < 100; ++i)
            front.advance({0, 0, 25, -25}, true, {0, 1});
        expect(std::abs(front.progress[2] - (.5F + 1.15F * 2500 / 32400)) < .00001F &&
                   std::abs(front.progress[3] - (.5F - .55F * 1.15F * 2500 / 32400)) < .00001F,
               "Assault capture and rollback must receive 15 percent support independently");
        const auto saved = front.progress;
        front.advance({}, true, {0, 1});
        expect(saved == front.progress, "air alone changed Assault capture");
    }
    multiplayer(roam);
    return true;
}
} // namespace bittitan

int main() {
    std::cout << std::unitbuf;
    try {
        return bittitan::airspace_checks() ? 0 : 1;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
