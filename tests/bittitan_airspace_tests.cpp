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
    std::cout << "PASS five guests, seven deployments and full named snapshots\n";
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
    // Fire from a stationary side view at the standard entry height. A fast
    // shell must still sweep the target and preserve a distinct travel beat.
    ship.flight.position = {0, flight::gunshipEntry, 140};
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
    while (victim.player.armor > 0 && ticks < 52) {
        game.update_projectiles();
        ++ticks;
    }
    expect(ticks >= 44 && ticks <= 48, "Colossus side shot timing");
    expect(victim.player.armor == 0 && nearby.player.armor > 0 &&
               nearby.player.armor < frame(Chassis::medium).armor,
           "Colossus direct vs splash");
    expect(victim.player.killCamTicks == 210 && victim.player.killGun == 2 &&
               victim.player.killerName == "Cloud" && gunner.player.points == 5,
           "kill attribution");
    victim.input.skipCam = true;
    game.step_basin();
    expect(!victim.player.killCamTicks, "death view skip");
    for (int gun = 0; gun < 2; ++gun) {
        deploy(2, Chassis::pilot);
        game.exchange(gunner);
        game.hit_player(victim, victim.player.armor, gunship_gun(gun).kind);
        game.exchange(gunner);
        expect(victim.player.killCamTicks && victim.player.killGun == gun, "gunship death view");
    }

    for (auto chassis : {Chassis::aircraft, Chassis::goliath}) {
        deploy(2, chassis);
        game.exchange(gunner);
        game.splash(victim.player.feet, big, victim.entity);
        game.exchange(gunner);
        expect(victim.player.armor == 0 && victim.player.killGun == 2, "air Titan direct hit");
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
    // eligible for both Lynx and Sparrow. The pilot must acquire before firing.
    game.remove_member(3);
    for (auto chassis : {Chassis::pilot, Chassis::lynx}) {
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
