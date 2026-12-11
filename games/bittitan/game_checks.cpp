#include "arena.hpp"
#include "birch/ui_components.hpp"
#include "game.hpp"
#include "visuals.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <numbers>
#include <stdexcept>

namespace bittitan {
namespace {
void require(bool pass, const char *message) {
    if (!pass)
        throw std::runtime_error(message);
}
Vec3 target_point(const Defender &m) {
    return m.feet + Vec3{0, m.height * .53F, 0};
}
Input aim(const Game &game, Vec3 target) {
    const Vec3 delta = target - game.camera().eye;
    const float worldYaw = std::atan2(delta.x, -delta.z);
    const float pitch = std::atan2(delta.y, std::hypot(delta.x, delta.z));
    Input input;
    input.yawDelta = std::remainder(game.player().yaw + game.player().aimDrift * .86F - worldYaw,
                                    2.F * std::numbers::pi_v<float>);
    input.pitchDelta = pitch - game.player().pitch - game.player().aimKick * .90F;
    return input;
}
const Defender *nearest_visible(const Game &game, const Arena &arena) {
    const Defender *result = nullptr;
    const Vec3 eye = game.camera().eye;
    float nearest = 1.e6F;
    for (const Defender &m : game.defenders()) {
        const Vec3 delta = target_point(m) - eye;
        if (lengthSquared(delta) >= nearest || arena.physics().raycast(eye, delta) ||
            arena.physics().raycast(game.muzzle(), target_point(m) - game.muzzle()))
            continue;
        nearest = lengthSquared(delta);
        result = &m;
    }
    return result;
}

void verify_restart(Game &game) {
    game.step({.restart = true});
    require(game.phase() == Phase::active && game.sector() == 0 && game.kills() == 0 &&
                game.tick() == 0 && game.defenders().size() == 4 &&
                game.mission().gate_height(0) == 0,
            "restart failed");
}
void pilot_rack(Arena &arena) {
    for (int i = 0; i < pilotSlots; ++i) {
        Game game(arena, Chassis::pilot);
        require(game.player().selected == 0 && game.player().firstPerson, "pilot default");
        game.step({.toggleCamera = true, .weapon = i});
        for (int t = 0; t < pilot_gun(i).equip; ++t)
            game.step({});
        require(game.player().selected == i && game.player().firstPerson, "pilot selection");
        game.step({.fire = true});
        require(game.sounds().primary && game.player().ammo == game.magazine() - 1,
                "pilot trigger");
        if (i == 5)
            require(!game.projectiles().empty(), "launcher did not launch");
        else
            require(!game.tracers().empty(), "primary did not draw a tracer");
        game.step({.reload = true});
        for (int t = 0; t < game.reload_duration(); ++t)
            game.step({});
        require(game.player().ammo == game.magazine() && !game.player().reloadTicks,
                "pilot reload");
        std::cout << "PASS pilot " << pilot_gun(i).shot.name << " select/fire/reload, "
                  << game.magazine() << " rounds\n";
    }
    Game retained(arena, Chassis::pilot);
    retained.step({.fire = true});
    retained.step({.reload = true});
    retained.step({.weapon = 5});
    retained.step({.weapon = 0});
    require(retained.player().ammo == pilot_gun(0).magazine - 1 && !retained.player().reloadTicks,
            "stowing a partial magazine must cancel and preserve it");
}
void motion(Arena &arena) {
    float previous = 100.F;
    for (auto chassis : {Chassis::light, Chassis::medium, Chassis::heavy}) {
        Game game(arena, chassis);
        bool landed = false, planted = false;
        float highest = 0;
        for (int t = 0; t < 100; ++t) {
            auto old = game.player();
            game.step({.forward = 1});
            const auto &p = game.player();
            landed |= game.sounds().footfall;
            planted |= length(p.feet - old.feet) > .015F && p.gait.sole[0] == old.gait.sole[0] &&
                       p.gait.sole[1] != old.gait.sole[1];
            highest = std::max(highest, p.feet.y);
            require(
                !arena.physics().raycast(
                    p.feet + Vec3{0, frame(chassis).height * .75F + .65F, 0},
                    game.camera().eye - (p.feet + Vec3{0, frame(chassis).height * .75F + .65F, 0})),
                "follow camera clipped");
        }
        float dist = Arena::player_spawn().z - game.player().feet.z;
        require(dist < previous && dist > 2.F && highest < .6F && landed && planted,
                "speed order, grounded gait or contacts");
        previous = dist;
        for (bool fp : {false, true}) {
            game.restart(chassis);
            game.step({.toggleCamera = fp});
            auto target = game.defenders().front().id;
            for (int t = 0; t < 14; ++t)
                game.step(aim(game, target_point(game.defenders().front())));
            game.step({.fire = true});
            require(game.sounds().hit && game.player().firstPerson == fp,
                    "reticle missed initial defender");
            const auto hit = std::ranges::find(game.defenders(), target, &Defender::id);
            require(hit == game.defenders().end() || hit->health < hit->maxHealth,
                    "reticle hit another defender");
            for (int slot = 0; slot < 3; ++slot) {
                Input in;
                in.ability[slot] = true;
                game.step(in);
                require(game.sounds().ability, "ability trigger");
            }
        }
        std::cout << "PASS " << frame(chassis).name
                  << " motion, planted footfall, both reticles and three abilities\n";
    }
}
void ai_checks(Arena &arena) {
    Game game(arena, Chassis::pilot);
    bool incoming = false, hurt = false, charge = false, recovery = false, reposition = false,
         occluded = false;
    std::array<bool, 4> routed{};
    bool regained = false;
    int releases = 0;
    for (int t = 0; t < 7200 && game.phase() == Phase::active; ++t) {
        const auto before = game.defenders();
        const auto shots = game.projectiles();
        game.step({});
        incoming |= game.sounds().incoming;
        hurt |= game.sounds().hurt;
        for (const auto &u : game.defenders()) {
            const auto &old = *std::ranges::find(before, u.id, &Defender::id);
            const Vec3 eye = old.feet + Vec3{0, old.height * .74F, 0},
                       to = game.player().feet + Vec3{0, frame(Chassis::pilot).height * .59F, 0} -
                            eye;
            bool blocked = arena.physics().raycast(eye, to).has_value();
            auto slot = static_cast<size_t>(&old - before.data());
            if (blocked && old.tactic == Tactic::maneuver &&
                lengthSquared(u.feet - old.feet) > .00001F) {
                occluded = true;
                routed[slot] = true;
            }
            for (const auto &shot : game.projectiles()) {
                if (shot.source != u.id ||
                    std::ranges::find(shots, shot.id, &Projectile::id) != shots.end())
                    continue;
                require(!blocked && !arena.physics().raycast(eye, old.lockedAim - eye),
                        "hostile shot released through cover");
                ++releases;
                regained |= routed[slot];
            }
            if (u.unit != Unit::rifleman) {
                charge |= u.tactic == Tactic::windup;
                recovery |= u.tactic == Tactic::recover;
                reposition |= u.maneuvers > 1 && lengthSquared(u.velocity) > 1.F;
            }
        }
    }
    require(regained && releases > 3 && incoming && hurt && charge && recovery && reposition &&
                occluded && game.phase() == Phase::defeat,
            "defender LOS, maneuver, volley, recovery or defeat");
    std::cout << releases
              << " unobstructed releases; PASS actual occluded movement, Titan "
                 "charge/recovery/reposition, hostile damage and defeat ("
              << game.tick() << " ticks)\n";
    verify_restart(game);
}
void flight_checks(Arena &arena) {
    Game game(arena, Chassis::aircraft);
    bool up = false, bank = false;
    float peak = 0, travel = 0;
    Vec3 last = game.player().feet;
    for (int t = 0; t < 1000 && game.phase() == Phase::active; ++t) {
        Input in;
        in.forward = t < 100 ? 1.F : 0.F;
        in.right = t > 110 && t < 172 ? .7F : 0.F;
        in.lift = t < 130 ? 1.F : 0.F;
        game.step(in);
        const auto &p = game.player();
        up |= !p.flight.grounded;
        bank |= std::abs(p.flight.bank) > .25F;
        peak = std::max(peak, p.feet.y);
        travel += length(p.feet - last);
        last = p.feet;
        require(p.feet.z >= Arena::checkpoints[0] + 2.9F && game.sector() == 0 && game.kills() == 0,
                "aircraft skipped closed gate");
    }
    std::cout << "Kestrel altitude " << peak << " travel " << travel << " bank " << bank << "\n";
    require(up && bank && peak > 5 && travel > 65, "aircraft needs lift, bank and forward flight");
    game.restart(Chassis::aircraft);
    bool lifted = false, landed = false;
    for (int t = 0; t < 380; ++t) {
        Input in;
        in.forward = t < 60 ? 1.F : 0.F;
        in.lift = t < 60 ? .8F : -1.F;
        game.step(in);
        if (lifted && game.player().flight.grounded) {
            landed = true;
            break;
        }
        lifted |= !game.player().flight.grounded;
    }
    require(landed, "Kestrel landing");
    game.step({.toggleCamera = true});
    require(game.player().firstPerson, "Kestrel cockpit");
    std::cout << "PASS takeoff, forward translation, bank, approach, touchdown, cockpit and locked "
                 "airspace\n";
}
} // namespace
Input combat_replay_input(const Game &game, const Arena &arena) {
    const auto &p = game.player();
    Input in;
    const Defender *target = nearest_visible(game, arena);
    const float gateX = Arena::gateX[game.sector()];
    Vec3 goal{gateX, .12F, Arena::checkpoints[game.sector()] - 3.F};
    if (target) {
        in = aim(game, target_point(*target));
        in.fire = true;
        in.ability.fill(true);
    } else if (!game.defenders().empty()) {
        auto closest = std::ranges::min_element(
            game.defenders(), {}, [&](const auto &d) { return lengthSquared(d.feet - p.feet); });
        goal = closest->feet;
    }
    if (!target) {
        auto next = arena.next_waypoint(p.feet, goal);
        auto dir = normalized(Vec3{next.x - p.feet.x, 0, next.z - p.feet.z});
        in.yawDelta =
            std::clamp(std::remainder(p.yaw - std::atan2(dir.x, -dir.z), 6.2831853F), -.06F, .06F);
        in.pitchDelta = std::clamp(-.08F - p.pitch, -.04F, .04F);
        const float yaw = p.yaw - in.yawDelta;
        in.forward = dot(dir, {std::sin(yaw), 0, -std::cos(yaw)});
        in.right = dot(dir, {-std::cos(yaw), 0, -std::sin(yaw)});
    }
    return in;
}
bool run_game_checks() {
    Arena arena;
    pilot_rack(arena);
    motion(arena);
    flight_checks(arena);
    ai_checks(arena);
    for (auto chassis : {Chassis::medium, Chassis::light, Chassis::heavy, Chassis::pilot}) {
        Game game(arena, chassis);
        int cleared = 0;
        bool shield = false;
        for (int t = 0; t < 14400 && game.phase() == Phase::active; ++t) {
            const auto sector = game.sector();
            auto in = combat_replay_input(game, arena);
            game.step(in);
            if (game.sector() != sector) {
                require(game.kills() == (sector + 1) * 4 && arena.gate_height(sector) >= 10,
                        "premature sector transition");
                ++cleared;
            }
            for (const auto &u : game.defenders())
                shield |= u.unit == Unit::bulwark && u.shield;
        }
        if (game.phase() != Phase::victory)
            std::cerr << frame(chassis).name << " tick " << game.tick() << " xyz "
                      << game.player().feet.x << "," << game.player().feet.y << ","
                      << game.player().feet.z << " sector " << game.sector() << " kills "
                      << game.kills() << " hp " << game.player().armor << "\n";
        require(shield && game.phase() == Phase::victory && game.kills() == 12 && cleared == 2,
                "linear mission victory");
        std::cout << "PASS " << frame(chassis).name << " secured all 3 sectors in " << game.tick()
                  << " ticks, shield observed " << shield << "\n";
        verify_restart(game);
    }
    Game jet(arena, Chassis::aircraft);
    for (int t = 0; t < 18000 && jet.phase() == Phase::active; ++t) {
        Input in = combat_replay_input(jet, arena);
        const auto &p = jet.player();
        Vec3 waypoint{0, 0, Arena::checkpoints[jet.sector()] - 5.F};
        if (!jet.defenders().empty()) {
            float z = Arena::checkpoints[jet.sector()] + 16.F;
            // Fly an oval around the encounter with the gimballed reticle free to track.
            float a = static_cast<float>(t) * .009F;
            waypoint = {std::sin(a) * 29.F, 0, z + std::cos(a) * 17.F};
        }

        const auto delta = waypoint - p.feet;
        float angle = std::remainder(std::atan2(delta.x, -delta.z) - p.flight.heading, 6.2831853F);
        in.forward = t < 95 ? 1.F : -.33F;
        in.right = t < 85 ? 0.F : -std::clamp(angle * 1.8F, -1.F, 1.F);
        in.lift = p.cruiseHeight < 25.F ? 1.F : 0.F;
        jet.step(in);
        if (jet.sector() < 2 && !jet.defenders().empty())
            require(jet.player().feet.z >= Arena::checkpoints[jet.sector()] + 2.98F,
                    "in-flight encounter bypass");
        require(jet.kills() >= jet.sector() * 4, "air corridor opened early");
    }
    std::cout << "Kestrel mission tick " << jet.tick() << " kills " << jet.kills() << " sector "
              << jet.sector() + 1 << " xyz " << jet.player().feet.x << "," << jet.player().feet.y
              << "," << jet.player().feet.z << " hp " << jet.player().armor << "\n";
    require(jet.phase() == Phase::victory && jet.kills() == 12, "Kestrel mission completion");
    verify_restart(jet);
    return true;
}
} // namespace bittitan
