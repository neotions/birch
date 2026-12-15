#include "arena.hpp"
#include "basin.hpp"
#include "birch/content.hpp"
#include "birch/ui_components.hpp"
#include "capture.hpp"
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
                game.tick() == 0 && !game.player().points && game.defenders().size() == 4 &&
                game.mission().gate_height(0) == 0,
            "restart failed");
}
void pilot_rack(Arena &arena) {
    for (int i = 0; i < pilotSlots; ++i) {
        Game game(arena, Chassis::pilot);
        require(game.player().selected == 0 && game.player().firstPerson, "pilot default");
        game.step({.weapon = i});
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
    for (auto chassis :
         {Chassis::light, Chassis::medium, Chassis::heavy, Chassis::aircraft, Chassis::pilot}) {
        Game zoom(arena, chassis);
        for (bool cockpit : {false, true}) {
            if (cockpit)
                zoom.step({.toggleCamera = true});
            const auto before = zoom.camera().fov_deg;
            for (int n = 0; n < 30; ++n)
                zoom.step({.focus = true});
            require(zoom.camera().fov_deg < before * (chassis == Chassis::pilot ? .9F : .7F),
                    "missing zoom");
            for (int n = 0; n < 45; ++n)
                zoom.step({});
            require(std::abs(zoom.camera().fov_deg - before) < .1F, "zoom did not release");
        }
    }
    Game retained(arena, Chassis::pilot);
    retained.step({.fire = true});
    retained.step({.reload = true});
    retained.step({.weapon = 5});
    retained.step({.weapon = 0});
    require(retained.player().ammo == pilot_gun(0).magazine - 1 && !retained.player().reloadTicks,
            "stowing a partial magazine must cancel and preserve it");
}
void pilot_feedback(Arena &arena) {
    HitPulses pulses;
    pulses.confirm(12);
    require(HitPulses::opacity(0) == 1.F && HitPulses::opacity(4) < .4F,
            "the first hit obscured the second onset");
    pulses.confirm(16);
    require(pulses.ticks[0] == 16 && pulses.ticks[1] == 12 &&
                HitPulses::opacity(16 - pulses.ticks[0]) >
                    HitPulses::opacity(16 - pulses.ticks[1]) &&
                HitPulses::opacity(HitPulses::lifetime) == 0.F,
            "four-tick spacing or multi-tick presentation lost a hit pulse");

    Game game(arena, Chassis::pilot);
    for (int n = 0; n < 30; ++n)
        game.step({.forward = 1, .focus = true});
    const auto centered = [&](int width, int height, bool focused) {
        constexpr Color core{.99F, .18F, .13F, 1.F};
        auto camera = game.camera();
        birch::DrawList scene, alpha, ui, foreground;
        draw_game(game, camera, scene, alpha, ui, foreground, width, height);
        float left = static_cast<float>(width), top = static_cast<float>(height), right = 0,
              bottom = 0;
        int count = 0;
        for (const auto &vertex : ui.vertices) {
            if (vertex.color != core)
                continue;
            left = std::min(left, vertex.position.x);
            top = std::min(top, vertex.position.y);
            right = std::max(right, vertex.position.x);
            bottom = std::max(bottom, vertex.position.y);
            ++count;
        }
        require(focused ? count == 6 && std::abs(left + right - width) <= 2.F &&
                              std::abs(top + bottom - height) <= 2.F
                        : count == 0,
                "focus reticle was off center, doubled or left behind");
    };
    for (const int height : {720, 1080, 1440})
        centered(height * 16 / 9, height, true);
    game.step({.focus = true, .fire = true});
    game.step({.focus = true, .reload = true});
    for (int n = 0; n < 10; ++n)
        game.step({.focus = true});
    require(game.player().reloadTicks > 0, "reload did not open");
    centered(1280, 720, false);
    game.step({.focus = true, .weapon = 2});
    centered(1920, 1080, false);

    game.start_gauntlet();
    auto input = aim(game, course::plates.back() + Vec3{0, 1.2F, 0});
    input.fire = true;
    game.step(input);
    require(game.sounds().primary && !game.sounds().hit && !game.player().hits.ticks.front(),
            "the pilot confirmed the practice shot before impact");
    game.step({.fire = true});
    require(!game.sounds().primary, "held input bypassed the pilot fire cooldown");
    for (int n = 0; n < 24 && !game.score().down.back(); ++n)
        game.step({});
    require(game.score().down.back() && game.sounds().hit &&
                game.player().hits.ticks.front() == game.tick() && game.score().hits == 0,
            "pilot damage, marker and cue disagreed on the practice contact tick");
    const int contact = game.tick();
    input = aim(game, course::plates.back() + Vec3{0, 1.2F, 0});
    input.fire = true;
    for (int n = 0; n < 35; ++n) {
        game.step(n == 0 ? input : Input{.fire = true});
        require(!game.sounds().hit && game.player().hits.ticks.front() == contact,
                "a duplicate practice plate shot was confirmed");
    }
    auto cover = aim(game, game.player().feet + Vec3{0, -.5F, -2.F});
    cover.fire = true;
    for (int n = 0; n < 12; ++n) {
        game.step(n == 0 ? cover : Input{.fire = true});
        require(!game.sounds().hit && game.player().hits.ticks.front() == contact,
                "terrain contact received target confirmation");
    }
    std::cout
        << "PASS focused pilot reticle 720p/1080p/1440p, pulse spacing, contact and rejection\n";
}
void motion(Arena &arena) {
    for (auto chassis : {Chassis::pilot, Chassis::light, Chassis::medium, Chassis::heavy}) {
        const auto &spec = frame(chassis);
        const bool pilot = chassis == Chassis::pilot;
        const float top = spec.speed * (pilot ? 1.565F : 1.F);
        // Apply the same flat-deck inputs to the earlier BitTitan tuning and
        // the live combat controls. Times are fixed ticks, not input latency.
        auto measure = [&](auto advance) {
            for (int n = 0; n < 8; ++n)
                advance(0);
            auto duration = [&](float axis, auto done) {
                for (int n = 1; n <= 90; ++n)
                    if (done(advance(axis)))
                        return n;
                return 91;
            };
            auto start = duration(1, [&](float v) { return -v >= top * .95F; });
            for (int i = 0; i < 6; ++i)
                advance(1);
            auto reverse = duration(-1, [](float v) { return v > 0; });
            for (int n = 0; n < 55; ++n)
                advance(-1);
            auto stop = duration(0, [](float v) { return std::abs(v) < .1F; });
            return std::array{start, reverse, stop};
        };
        birch::MotorConfig config;
        config.radius = spec.radius;
        config.standing_height = spec.height;
        config.max_speed = spec.speed;
        config.ground_acceleration = pilot ? 38.F : spec.speed * 1.25F;
        config.braking = pilot ? 36.F : spec.speed * 1.75F;
        config.gravity = 29.F;
        config.step_height = .45F;
        birch::CharacterMotor baseline(arena.physics(), config, Arena::player_spawn());
        auto before = measure([&](float axis) {
            auto old = baseline.position();
            baseline.fixed_step({.direction = {0, 0, -axis}}, stepSeconds, {},
                                {.speed_scale = pilot ? 1.565F : 1.F});
            return (baseline.position().z - old.z) / stepSeconds;
        });
        Game run(arena, chassis);
        auto after = measure([&](float axis) {
            run.step({.forward = axis, .sprint = pilot});
            return run.player().velocity.z;
        });
        std::cout << spec.name << " 95% speed, reversal, stop ticks " << before[0] << "/"
                  << before[1] << "/" << before[2] << " -> " << after[0] << "/" << after[1] << "/"
                  << after[2] << "\n";
        for (int i = 0; i < 3; ++i)
            require(after[i] < before[i] && after[i] <= 19, "combat movement responsiveness");
        run.restart(chassis);
        for (int n = 0; n < 8; ++n)
            run.step({});
        float peak = 0, down = 0;
        int apex = 0, landed = 0;
        for (int n = 0; n < 510; ++n) {
            run.step({.jump = n == 0 || (pilot && n == 24), .lift = !pilot && n < 145 ? 1.F : 0.F});
            const auto &p = run.player();
            if (n == 144 && !pilot)
                require(p.feet.y > 23 && !p.jetFuel && !p.jetTicks, "jet lift or fuel cap");
            if (p.feet.y > peak) {
                peak = p.feet.y;
                apex = n;
            }
            if (p.airborne)
                down = std::max(down, -p.velocity.y);
            if (n > apex && peak > 1.F && !p.airborne) {
                landed = n;
                break;
            }
        }
        std::cout << spec.name << " peak " << peak << " m, descent ticks " << (landed - apex)
                  << ", fastest fall " << down << " m/s\n";
        require(landed > apex && down <= (pilot ? 7.55F : 10.55F) &&
                    landed - apex >= (pilot ? 44 : 180),
                "uncontrolled fall or no touchdown");
        for (int n = 0; n < 60; ++n)
            run.step({});
        require(!run.player().airborne && run.player().jetFuel == Player::jetCapacity,
                "jet landing or recharge");
    }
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
            require(!game.sounds().hit && !game.player().hits.ticks.front() &&
                        game.defenders().front().health == game.defenders().front().maxHealth,
                    "premature damage or hitmarker");
            for (int j = 0; j < 25 && !game.sounds().hit; ++j)
                game.step({});
            require(game.player().hits.ticks.front() == game.tick() && !game.tracers().empty() &&
                        game.tracers().front().life == 1 &&
                        length(game.tracers().front().segment().second -
                               game.tracers().front().to) < .001F,
                    "hit feedback missed contact tick");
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
#if defined(_WIN32) || defined(__linux__)
static void check_batched_hit_confirmations(Arena &arena) {
    // Separate match so the extra shots, deployments and ticks cannot affect
    // the five-client score, patrols or full-length traversal acceptance.
    BasinHost host("127.0.0.1");
    BasinClient first(arena, host.invite()), second(arena, host.invite());
    const std::array clients{&first, &second};
    auto step = [&](bool pollFirst = true) {
        host.pump();
        host.pump();
        if (pollFirst)
            first.poll();
        second.poll();
        std::this_thread::yield();
    };
    for (int i = 0; i < 300 && (!first.ready() || !second.ready()); ++i)
        step();
    require(first.ready() && second.ready(), "batched confirmation fixture admission");
    const auto &view = first.view;
    const auto &victim = second.view.player();

    const auto readySmg = [&] {
        for (int i : {0, 1})
            clients[i]->send({}, static_cast<int>(Chassis::pilot));
        for (int i = 0; i < 12; ++i)
            step();
        auto input = aim(view, victim.feet + Vec3{0, 1, 0});
        input.weapon = 1;
        first.send(input);
        for (int i = 0; i < 15; ++i)
            step();
        require(view.player().selected == 1 && !view.player().equipTicks &&
                    !view.player().hits.ticks.front() &&
                    victim.armor == frame(Chassis::pilot).armor,
                "fresh pilots and an equipped SMG for batched confirmations");
    };
    const auto fireWhileOwnerWaits = [&](int shotCount) {
        const int prior = view.tick();
        int contacts = 0;
        float armor = victim.armor;
        for (int i = 0; i < 24 && contacts < shotCount; ++i) {
            auto input = aim(view, victim.feet + Vec3{0, 1, 0});
            input.fire = i <= (shotCount - 1) * pilot_gun(1).shot.cooldownTicks;
            first.send(input);
            step(false);
            if (victim.armor < armor) {
                ++contacts;
                armor = victim.armor;
            }
        }
        require(view.tick() == prior && contacts == shotCount, "batched test missed a pilot hit");
    };

    readySmg();
    fireWhileOwnerWaits(1);
    for (int i = 0; i < HitPulses::lifetime + 2; ++i) {
        first.send({});
        step(false);
    }
    require(first.poll() && !view.player().hits.ticks.front() && !view.sounds().hit,
            "a confirmation delayed past its lifetime played from an intermediate snapshot");

    readySmg();
    fireWhileOwnerWaits(1);
    first.send({}, static_cast<int>(Chassis::pilot));
    for (int i = 0; i < 3; ++i)
        step(false);
    require(first.poll() && view.player().selected == 0 && !view.player().hits.ticks.front() &&
                !view.sounds().hit,
            "an old deployment played a confirmation after redeploy in the same poll");

    readySmg();
    fireWhileOwnerWaits(2);
    first.send({});
    require(first.poll() && view.sounds().hit == 2 && !victim.hits.ticks.front() &&
                view.player().hits.ticks[0] - view.player().hits.ticks[1] == 4,
            "two confirmations four ticks apart were lost or attributed to the wrong owner");
    first.poll();
    require(!view.sounds().hit, "a second poll repeated a batched confirmation");
    std::cout << "PASS batched owner hit audio: expired, redeployed, both fresh and no repeat\n";
}

void check_basin(birch::Renderer &renderer, const std::filesystem::path &out) {
    BasinHost host("127.0.0.1");
    const auto &population = host.world().defenders();
    require(population.size() == 351 &&
                std::ranges::count(population, Unit::rifleman, &Defender::unit) == 243,
            "Basin population");
    for (const auto &d : population) {
        auto at = d.feet + Vec3{0, d.radius + .8F, 0};
        require(
            Arena::in_bounds(d.feet, d.radius) &&
                !host.world().mission().physics().sweep_sphere(at, at + Vec3{0, .01F, 0}, d.radius),
            ("blocked outpost spawn at " + std::to_string(at.x) + "," + std::to_string(at.y) + "," +
             std::to_string(at.z))
                .c_str());
    }
    Arena arena(Arena::Layout::basin);
    check_batched_hit_confirmations(arena);
    const float peak = arena.ground(0, -294);
    auto contact = arena.physics().sweep_sphere({0, 240, -294}, {0, 0, -294}, .1F);
    require(peak > 165 && contact && std::abs(contact->position.y - peak) < 1.F &&
                Arena::wetness(300, 0) > .98F && Arena::wetness(-300, 0) < .02F,
            "mountain or climate mismatch");
    std::cout << "Summit " << peak << " m above runway, collision confirmed\n";
    upload_arena(renderer, arena);
    std::filesystem::create_directories(out);
    std::array<std::unique_ptr<BasinClient>, 5> clients;
    auto step = [&](bool pollFirst = true) {
        host.pump();
        host.pump();
        for (std::size_t i = pollFirst ? 0U : 1U; i < clients.size(); ++i)
            if (clients[i])
                clients[i]->poll();
        std::this_thread::yield();
    };
    auto join = [&](auto &client) {
        client = std::make_unique<BasinClient>(arena, host.invite());
        for (int t = 0; t < 300 && !client->ready(); ++t)
            step();
        require(client->ready(), "Basin admission");
    };
    for (auto &client : clients)
        join(client);
    auto &first = *clients.front();
    auto &view = first.view;
    auto capture = [&](const Game &perspective, const char *file) {
        auto camera = perspective.camera();
        birch::DrawList scene, alpha, ui, fg;
        draw_game(perspective, camera, scene, alpha, ui, fg, renderer.width(), renderer.height(),
                  false);
        present(renderer, perspective, camera, scene, alpha, ui, fg);
        renderer.capture(out / file);
    };
    for (int t = 0; t < 10; ++t)
        step();
    require(view.allies().size() == 4, "missing teammates");
    bool rejected = false;
    BasinClient extra(arena, host.invite());
    for (int t = 0; t < 100 && !rejected; ++t) {
        step();
        try {
            extra.poll();
        } catch (const std::runtime_error &) {
            rejected = true;
        }
    }
    require(rejected && !extra.ready(), "sixth player admitted");
    for (int i = 0; i < 5; ++i)
        clients[i]->send({}, i);
    for (int t = 0; t < 15; ++t)
        step();
    for (int i = 0; i < 5; ++i)
        require(static_cast<int>(clients[i]->view.player().chassis) == i, "wrong deployment");
    capture(view, "squad.bmp");
    for (int i = 0; i < 36; ++i) {
        clients[1]->send({.focus = true, .jump = i == 0, .lift = 1});
        clients[4]->send({.forward = 1, .jump = i == 0 || i == 26, .toggleCamera = i == 0});
        step();
    }
    const auto &jumper = clients[1]->view;
    const auto &runner = clients[4]->view;
    require(jumper.player().jetTicks && jumper.player().feet.y > 3 &&
                jumper.camera().fov_deg < 46 && !runner.player().firstPerson &&
                runner.player().jetTicks && runner.player().velocity.z < -10,
            "network jets, pilot air boost or zoom");
    capture(jumper, "jets.bmp");
    capture(runner, "pilot.bmp");
    for (int i = 0; i < 2; ++i)
        clients[i ? 4 : 1]->send({}, i ? 4 : 1);
    for (int i = 0; i < 10; ++i)
        step();
    const auto initial = std::ranges::find_if(view.defenders(), [](const Defender &u) {
        return u.unit == Unit::lancer && lengthSquared(u.feet - Arena::outpost(0, 0)) < 35.F * 35.F;
    });
    require(initial != view.defenders().end(), "missing launch strip Titan");
    const auto target = initial->id;
    int firedAt = -1, firstContact = -1;
    for (int t = 0; t < 300; ++t) {
        auto unit = std::ranges::find(view.defenders(), target, &Defender::id);
        if (unit == view.defenders().end())
            break;
        auto in = aim(view, target_point(*unit));
        in.fire = t >= 5;
        first.send(in);
        step();
        if (view.sounds().primary && firedAt < 0)
            firedAt = view.tick();
        if (view.sounds().hit && firstContact < 0)
            firstContact = view.tick();
        if (!view.kills())
            require(view.deaths().empty(), "nonlethal Titan destruction");
    }
    for (int i = 0; i < 10; ++i)
        step();
    require(view.player().ammo < view.magazine() &&
                clients[1]->view.player().ammo == clients[1]->view.magazine(),
            "private magazines");
    require(host.world().kills() == 1 &&
                std::ranges::find(population, target, &Defender::id) == population.end(),
            "host Titan kill");
    for (auto &c : clients)
        require(c->view.kills() == 1 &&
                    std::ranges::find(c->view.defenders(), target, &Defender::id) ==
                        c->view.defenders().end(),
                "shared Titan kill");
    require(firedAt >= 0 && firstContact > firedAt + 10, "premature network hit feedback");
    require(view.player().points == 10 && view.player().awards.front().points == 10 &&
                clients[1]->view.player().points == 0,
            "private Titan award");
    capture(view, "titan-score.bmp");
    require(host.world().deaths().size() == 1, "missing or duplicate Titan destruction");
    const auto death = host.world().deaths().front();
    for (auto &c : clients)
        require(c->view.deaths().size() == 1 && c->view.deaths().front().seed == death.seed &&
                    c->view.deaths().front().explosion == death.explosion,
                "inconsistent network destruction");
    clients.back().reset();
    for (int i = 0; i < 20; ++i)
        step();
    require(view.allies().size() == 3, "ghost player");
    join(clients.back());
    require(clients.back()->view.kills() == 1, "late join lost progress");
    for (int i = 0; i < 320; ++i) {
        first.send({.forward = 1, .sprint = true});
        clients[3]->send({.forward = 1, .lift = 1});
        step();
    }
    require(view.player().feet.z < 0, "no network movement");
    require(clients[3]->view.player().feet.z < -35 && clients[3]->view.player().feet.y > 10,
            "flight still gated");
    capture(view, "advance.bmp");
    capture(clients[3]->view, "flight.bmp");
    for (int i = 0; i < 600 && view.player().armor == frame(view.player().chassis).armor; ++i)
        step();
    require(view.player().armor < frame(view.player().chassis).armor, "no hostile damage");
    first.send({}, static_cast<int>(Chassis::pilot));
    for (int i = 0; i < 15; ++i)
        step();
    require(view.player().chassis == Chassis::pilot && view.kills() == 1, "redeploy reset match");
    auto &air = clients[3]->view;
    for (int i = 0; i < 1200 && air.player().feet.z > -295; ++i) {
        clients[3]->send({.forward = 1});
        step();
    }
    require(air.player().feet.z <= -295 && air.player().feet.y > 180, "summit crossing");
    require(std::ranges::none_of(view.deaths(),
                                 [&](const TitanDeath &d) { return d.seed == death.seed; }),
            "expired destruction remained in snapshot");
    std::cout << "PASS first network confirmation after " << (firstContact - firedAt)
              << " ticks, synchronized death, jets, zoom and summit crossing at "
              << air.player().feet.y << " m\n";
    capture(air, "summit.bmp");
    // Adjacent pads give a clear 6 m shot. Both clients are pilots, and
    // only the attacker's running score should change on the lethal round.
    for (int i : {0, 1})
        clients[i]->send({}, static_cast<int>(Chassis::pilot));
    for (int i = 0; i < 12; ++i)
        step();
    const auto &victim = clients[1]->view.player();
    require(view.player().points == 10 && victim.armor == frame(Chassis::pilot).armor,
            "redeploy did not keep the score or restore armor");

    bool privatePulse = false;
    for (int i = 0; i < 100 && victim.armor > 0; ++i) {
        auto input = aim(view, victim.feet + Vec3{0, 1, 0});
        input.fire = true;
        first.send(input);
        const auto priorTick = view.tick();
        const auto priorHit = view.player().hits.ticks.front();
        step(false);
        step(false);
        step(false);
        first.poll();
        const auto hit = view.player().hits.ticks.front();
        if (hit > priorHit && view.tick() >= priorTick + 2) {
            require(hit <= view.tick() && view.sounds().hit && !victim.hits.ticks.front(),
                    "coalesced hit confirmations reached the wrong owner");
            first.poll();
            require(!view.sounds().hit && view.player().hits.ticks.front() == hit,
                    "a second poll repeated the previous hit cue");
            privatePulse = true;
        }
        if (victim.armor > 0)
            require(view.player().points == 10, "premature player score");
    }
    require(privatePulse, "no private hit pulse after draining multiple Basin snapshots");
    first.send({});
    for (int i = 0; i < 8; ++i)
        step();
    require(victim.armor <= 0 && victim.points == 0 && view.player().points == 15 &&
                view.player().awards.front().points == 5 && view.kills() == 1,
            "player elimination, duplicate credit or NPC count");
    capture(view, "player-score.bmp");
    clients[1]->send({.restart = true});
    for (int i = 0; i < 12; ++i)
        step();
    require(victim.armor > 0 && view.player().points == 15, "player respawn or duplicate kill");
    auto grapple = aim(view, view.player().feet + Vec3{0, -.2F, -17});
    grapple.grapple = true;
    first.send(grapple);
    for (int i = 0; i < 9; ++i)
        step();
    require(view.player().hook.active &&
                std::ranges::any_of(clients[1]->view.allies(),
                                    [](const auto &pair) { return pair.second.hook.active > 0; }),
            "replicated pilot grapple");
    first.send({.grapple = true});
    for (int i = 0; i < 9; ++i)
        step();
    require(!view.player().hook.active && view.player().hook.cooldown, "network grapple release");
    std::cout << "PASS player damage, +5 once, personal score, respawn and replicated grapple\n";
    for (auto &client : clients)
        client.reset();
    for (int t = 0; t < 5500; ++t)
        step();
    require(population.size() == 351 &&
                std::ranges::find(population, target, &Defender::id) == population.end(),
            "reinforcement identity or population");
    // Repeat with the same real-time worker used by the interactive host.
    // A client which stops sending input must stop moving without disconnecting.
    const auto invite = host.invite();
    std::jthread worker([&](std::stop_token stop) { host.run(stop); });
    BasinClient moving(arena, invite), watching(arena, invite);
    auto until = [&](auto ready) {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(4);
        while (!ready()) {
            moving.poll();
            watching.poll();
            require(std::chrono::steady_clock::now() < deadline, "real-time Basin timeout");
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
    };
    until([&] { return moving.ready() && watching.ready() && watching.view.allies().size() == 1; });
    const auto start = moving.view.player().feet;
    const int joined = moving.view.tick();
    moving.send({.forward = 1});
    until([&] { return watching.view.tick() > joined + 45; });
    auto stopped = watching.view.allies().begin()->second.feet;
    require(stopped.z < start.z - .1F, "remote move invisible");
    until([&] { return watching.view.tick() > joined + 65; });
    require(length(stopped - watching.view.allies().begin()->second.feet) < .02F,
            "stale input kept moving");
    std::cout << "PASS Cinder Basin: five clients, sixth refused, all deployments, shared Titan "
                 "kill, private ammo, disconnect and late join, movement, flight, damage, "
                 "redeploy, reinforcement, real-time worker and stale input"
              << std::endl;
}
#endif
bool run_game_checks() {
    Arena arena;
    pilot_rack(arena);
    pilot_feedback(arena);
    motion(arena);
    flight_checks(arena);
    ai_checks(arena);
    bool shattered = false, exploded = false;
    for (auto chassis : {Chassis::medium, Chassis::light, Chassis::heavy, Chassis::pilot}) {
        Game game(arena, chassis);
        int cleared = 0;
        bool shield = false;
        for (int t = 0; t < 14400 && game.phase() == Phase::active; ++t) {
            const auto sector = game.sector();
            auto in = combat_replay_input(game, arena);
            game.step(in);
            for (const auto &death : game.deaths()) {
                require(death.age < death.duration() && death.chassis != Chassis::pilot,
                        "invalid debris");
                shattered |= !death.explosion;
                exploded |= death.explosion;
            }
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
        require(game.player().points == 57, "seven infantry and five Titan awards");
        std::cout << "PASS " << frame(chassis).name << " secured all 3 sectors in " << game.tick()
                  << " ticks, shield observed " << shield << "\n";
        verify_restart(game);
    }
    require(shattered && exploded, "both Titan death effects expected");
    std::cout << "PASS Titan breakup and detonation on lethal damage\n";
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
