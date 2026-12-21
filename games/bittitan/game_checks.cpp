#include "../shared/identity/identity_provider.hpp"
#include "arena.hpp"
#include "basin.hpp"
#include "birch/content.hpp"
#include "birch/ui_components.hpp"
#include "capture.hpp"
#include "game.hpp"
#include "harbor_flight.hpp"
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
    input.pitchDelta = pitch - game.player().pitch -
                       game.player().aimKick * game.player().recoil_retention();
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
        // Test even the longest reload without live defenders killing the stationary pilot.
        game.start_gauntlet();
        require(game.player().selected == 0 && game.player().firstPerson, "pilot default");
        game.step({.weapon = i});
        for (int t = 0; t < pilot_gun(i).equip; ++t)
            game.step({});
        require(game.player().selected == i && game.player().firstPerson, "pilot selection");
        if (i == chargeRifleSlot) {
            for (int t = 0; t < 12; ++t)
                game.step({.fire = true});
            require(game.player().beamCharge == 12 && game.tracers().size() == 1 &&
                        game.tracers().front().trail == Trail::targeting && !game.sounds().hit,
                    "charge did not project a harmless targeting line");
            game.step({});
            require(!game.player().beamCharge && game.player().ammo == game.magazine() &&
                        game.tracers().empty(), "released a partial beam");
            for (int t = 1; t < chargeTicks; ++t) {
                game.step({.fire = true});
                require(!game.sounds().primary && game.player().beamCharge == t &&
                            game.player().ammo == game.magazine(), "charge fired early");
            }
        }
        game.step({.fire = true});
        if (i == 6) {
            require(!game.sounds().primary && game.player().ammo == game.magazine(),
                    "unlocked Sparrow fired");
            continue;
        }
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
        for (bool toggle : {false, true}) {
            if (toggle)
                zoom.step({.toggleCamera = true});
            require(zoom.player().firstPerson == (!is_aircraft(chassis) || toggle),
                    "camera mode after toggle");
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
    Game beam(arena, Chassis::pilot);
    beam.start_gauntlet();
    beam.step({.pitchDelta = .7F, .weapon = chargeRifleSlot});
    while (beam.player().equipTicks)
        beam.step({});
    for (int t = 0; t < chargeTicks; ++t)
        beam.step({.fire = true});
    const auto [start, end] = beam.tracers().at(0).segment();
    require(std::abs(length(end - start) - 420.F) < .01F, "instant laser range in open sky");
    for (int t = 0; t < pilot_gun(chargeRifleSlot).shot.cooldownTicks + 5; ++t)
        beam.step({.fire = true});
    require(beam.player().beamCharge > 0, "charge did not resume after cooldown");
    beam.step({.fire = true, .weapon = heavyARSlot});
    require(!beam.player().beamCharge && beam.player().clips[chargeRifleSlot] == 3,
            "weapon swap retained charge or consumed a second round");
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
        // The AR dot is now the outer rim of a disc in the foreground sight.
        constexpr Color core{1.F, .04F, .02F, 1.F};
        auto camera = game.camera();
        birch::DrawList scene, alpha, ui, foreground;
        draw_game(game, camera, scene, alpha, ui, foreground, width, height);
        float left = static_cast<float>(width), top = static_cast<float>(height), right = 0,
              bottom = 0;
        int count = 0;
        for (const auto &vertex : foreground.vertices) {
            if (vertex.color != core)
                continue;
            left = std::min(left, vertex.position.x);
            top = std::min(top, vertex.position.y);
            right = std::max(right, vertex.position.x);
            bottom = std::max(bottom, vertex.position.y);
            ++count;
        }
        if (game.sounds().primary) {
            const bool flare = std::ranges::any_of(foreground.vertices, [](const auto &v) {
                return v.color.r > 1.F;
            });
            require(camera.movingLight && flare != focused,
                    "pilot muzzle flash missing at hip or covering the raised sight");
        }
        require(focused ? count == 32 && std::abs(left + right - width) <= 2.F &&
                              std::abs(top + bottom - height) <= 2.F
                        : count == 0,
                "focus reticle was off center, doubled or left behind");
    };
    for (const int height : {720, 1080, 1440})
        centered(height * 16 / 9, height, true);
    game.step({.focus = true, .fire = true});
    centered(1280, 720, true);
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
    require(game.sounds().primary, "missing practice shot");
    centered(1280, 720, false);
    for (int n = 0; n < 6 && !game.score().down.back(); ++n) {
        game.step({.fire = true});
        require(!game.sounds().primary, "held input bypassed the pilot fire cooldown");
    }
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
void walker_feedback(Arena &arena) {
    for (const auto &[chassis, trail] :
         {std::pair{Chassis::light, Trail::vector}, std::pair{Chassis::medium, Trail::orion},
          std::pair{Chassis::heavy, Trail::sledge}, std::pair{Chassis::lynx, Trail::longbow}}) {
        Game game(arena, chassis);
        game.step({.toggleCamera = true});
        require(game.player().walker_shot_age() == -1, "false walker recoil on deployment");
        auto input = aim(game, game.player().feet + Vec3{0, -.5F, -12.F});
        input.fire = true;
        game.step(input);
        const auto &shot = game.tracers().at(0);
        const auto &spec = frame(chassis).weapons[0];
        require(game.sounds().primary && game.player().walker_shot_age() == 0 &&
                    game.player().cooldown[0] == spec.cooldownTicks && shot.trail == trail &&
                    shot.span > 3.F && shot.life == 1 && !game.sounds().hit &&
                    shot.payload.damage == spec.damage,
                "walker trail, damage, cooldown or impact mismatch");
        if (chassis == Chassis::lynx)
            require(game.bursts().back().contact == Contact::fracture,
                    "Longbow missed its distant contact effect");
        auto camera = game.camera();
        birch::DrawList scene, alpha, ui, rig;
        draw_game(game, camera, scene, alpha, ui, rig, 1280, 720);
        require(camera.movingLight && game.player().muzzleFlash &&
                    std::ranges::any_of(rig.vertices,
                                        [](const auto &v) {
                                            return v.color.r > 1.F && v.color.a > 0 &&
                                                   v.normal.z == 1.F;
                                        }),
                "walker firing presentation");
        game.step({.fire = true});
        require(!game.sounds().primary && game.player().walker_shot_age() == 1 &&
                    game.player().ammo == game.magazine() - 1,
                "held trigger restarted recoil");
        game.restart(chassis);
        require(game.player().walker_shot_age() == -1 && game.bursts().empty(),
                "stale walker feedback after restart");
    }
    Game lynx(arena, Chassis::lynx);
    constexpr float halfRad = std::numbers::pi_v<float> / 360.F;
    constexpr int settleTicks = 60; // Allow the focus animation to reach its endpoint.
    for (float fov : {73.F, 90.F}) {
        lynx.viewFov = fov;
        for (int optic : {0, 1}) {
            lynx.step({.focus = true, .weapon = optic});
            for (int t = 0; t < settleTicks; ++t)
                lynx.step({.focus = true});
            const float zoom = std::tan(lynx.viewFov * halfRad) /
                               std::tan(lynx.camera().fov_deg * halfRad);
            require(std::abs(zoom - (optic ? 12.F : 3.F)) < .01F, "Lynx magnification");
        }
        for (int t = 0; t < settleTicks; ++t)
            lynx.step({});
        require(std::abs(lynx.camera().fov_deg - lynx.viewFov) < .01F, "Lynx zoom release");
    }
    std::cout << "PASS ground Titan shot stages, Longbow, Lynx 3x/12x optics, terrain and restart\n";
}
void titan_armor_checks(Arena &arena) {
    for (int slot = 0; slot < pilotSlots; ++slot) {
        Game game(arena, Chassis::pilot);
        const auto &titan = game.defenders().at(2);
        require(titan.unit == Unit::lancer && titan.health == 640, "Lancer armor");
        game.step({.weapon = slot});
        while (game.player().equipTicks)
            game.step({});
        if (slot == chargeRifleSlot)
            for (int t = 1; t < chargeTicks; ++t)
                game.step({.fire = true});
        auto shot = aim(game, target_point(titan));
        shot.fire = true;
        game.step(shot);
        if (slot == 6) {
            require(!game.sounds().primary && game.player().ammo == game.magazine(),
                    "Sparrow accepted ground target");
            continue;
        }
        require(game.sounds().primary && game.player().ammo == game.magazine() - 1,
                "pilot armor check did not fire");
        // Rockets stay in flight across a slot change. Nearby bullets arrive immediately.
        if (slot == 5) {
            game.step({.weapon = 0});
            for (int i = 0; i < 90 && !game.sounds().hit; ++i)
                game.step({});
            require(game.sounds().hit && titan.health < titan.maxHealth, "launcher vs Lancer");
        } else if (slot == chargeRifleSlot) {
            const float remaining = titan.health;
            require(game.sounds().hit && remaining == titan.maxHealth - 400.F &&
                        !game.player().beamCharge && game.tracers().at(0).trail == Trail::beam,
                    "charge rifle must damage a Titan on the discharge tick");
            for (int i = 0; i < Tracer::beamTicks; ++i)
                game.step({});
            require(titan.health == remaining && game.tracers().empty(),
                    "beam afterglow persisted or dealt repeat damage");
        } else {
            const auto &round = game.tracers().at(0);
            require(round.life == 1 && length(round.to - target_point(titan)) < 3.F &&
                        titan.health == titan.maxHealth && !game.sounds().hit &&
                        !game.player().hits.ticks.front() && !titan.hitFlash &&
                        !game.player().points,
                    "pilot round bypassed Titan armor or falsely confirmed damage");
        }
    }
    std::cout << "PASS Lancer blocks six pilot guns, takes rocket and instant beam damage\n";
}
void pilot_chain(Arena &arena) {
    // A short collision fixture matches the 14.11 / 39 Harbor ramp grade.
    // Start on the staging deck, swing onto its lip, then jump to the overhead pad.
    birch::SectionMesh ramp;
    ramp.section = {42, 0, 0};
    ramp.revision = 1;
    for (auto [z, height] : {std::pair{5.F, .85F}, std::pair{1.F, .85F}, std::pair{-1.35F, 0.F}}) {
        ramp.collisionVertices.push_back(course::point(-3, height, z));
        ramp.collisionVertices.push_back(course::point(3, height, z));
    }
    ramp.collisionIndices = {0, 1, 3, 0, 3, 2, 2, 3, 5, 2, 5, 4};
    require(arena.physics().set_section_mesh(ramp), "pilot ramp fixture");
    Game game(arena, Chassis::pilot);
    game.start_gauntlet();
    auto latch = aim(game, game.camera().eye + Vec3{0, -1.5F, -22});
    latch.grapple = true;
    game.step(latch);
    for (int i = 1; i < 33; ++i)
        game.step({.forward = 1, .right = i < 7 ? .5F : 0.F});
    const auto &p = game.player();
    require(p.hook.active && -p.velocity.z > 14.F, "missing swing");
    game.step({.grapple = true});
    const auto release = std::hypot(p.velocity.x, p.velocity.z);
    for (int i = 0; i < 80 && !p.traversal.sliding; ++i)
        game.step({.forward = 1, .slideHeld = true});
    require(p.traversal.sliding && p.traversal.low &&
                std::hypot(p.velocity.x, p.velocity.z) >= .95F * release,
            "held landing lost grapple speed");
    const float landingY = p.feet.y;
    for (int i = 0; i < 9; ++i) {
        game.step({.forward = 1, .slideHeld = true});
        require(p.traversal.sliding && !p.airborne, "slide skipped over the crest");
    }
    const auto before = std::hypot(p.velocity.x, p.velocity.z);
    require(p.feet.y < landingY - .3F && before > release, "downhill carry");
    game.step({.forward = 1, .jump = true});
    require(p.airborne && !p.traversal.sliding && !p.traversal.airJumpUsed &&
                std::hypot(p.velocity.x, p.velocity.z) >= .98F * before,
            "slide takeoff lost speed or consumed the kit");
    for (int i = 0; i < 15; ++i)
        game.step({.forward = 1});
    const auto after = std::hypot(p.velocity.x, p.velocity.z);
    require(after >= .95F * before, "forward input braked the jump");
    latch = aim(game, course::anchors.front());
    latch.grapple = true;
    game.step(latch);
    require(p.hook.active && p.hook.charges() == 0 && game.tick() < Hook::recharge,
            "second anchor missed");
    arena.physics().remove_section(ramp.section);
    std::cout << "PASS grapple, downhill slide, jump and second latch at tick " << game.tick()
              << ", release " << release << ", before jump " << before << ", after " << after
              << " m/s\n";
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
            require(after[i] < before[i] && after[i] <= 11, "combat movement responsiveness");
        run.restart(chassis);
        for (int n = 0; n < 8; ++n)
            run.step({});
        float peak = 0, down = 0, approach = 0;
        int apex = 0, landed = 0;
        for (int n = 0; n < 510; ++n) {
            run.step({.jump = n == 0 || (pilot && n == 24), .lift = !pilot && n < 145 ? 1.F : 0.F});
            const auto &p = run.player();
            if (n == 84 && !pilot)
                require(p.airborne && !p.jetFuel && !p.jetTicks, "jet fuel cap");
            if (!pilot && p.airborne)
                require(!run.sounds().footfall, "in-flight footfall");
            if (p.feet.y > peak) {
                peak = p.feet.y;
                apex = n;
            }
            if (p.airborne) {
                approach = -p.velocity.y;
                down = std::max(down, approach);
            }
            if (n > apex && peak > 1.F && !p.airborne) {
                landed = n;
                break;
            }
        }
        std::cout << spec.name << " peak " << peak << " m, descent ticks " << (landed - apex)
                  << ", fastest fall " << down << " m/s, approach " << approach << " m/s\n";
        if (pilot)
            require(landed - apex >= 28 && landed - apex <= 34 && down > 13.F &&
                        approach > 13.F && !run.player().traversal.glideTicks,
                    "pilot boosted jump descent or unassisted gravity");
        else {
            require(peak > 5.F && peak < 8.5F && landed < 175, "walker jet height or hang time");
            require(landed - apex >= 55 && down <= 10.55F,
                    "uncontrolled walker fall or no touchdown");
        }
        for (int n = 0; n < 60; ++n)
            run.step({});
        require(!run.player().airborne && run.player().jetFuel == Player::jetCapacity,
                "jet landing or recharge");
    }
    float previous = 100.F;
    for (auto chassis : {Chassis::light, Chassis::medium, Chassis::heavy}) {
        Game game(arena, chassis);
        bool planted = false;
        int walkSteps = 0;
        float highest = 0;
        for (int t = 0; t < 100; ++t) {
            auto old = game.player();
            game.step({.forward = 1});
            const auto &p = game.player();
            walkSteps += game.sounds().footfall;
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
        require(dist < previous && dist > 2.F && highest < .6F && walkSteps && planted,
                "speed order, grounded gait or contacts");
        previous = dist;
        game.restart(chassis);
        int runSteps = 0;
        bool heelLift = false;
        for (int t = 0; t < 100; ++t) {
            const auto old = game.player().gait.sole;
            game.step({.forward = 1, .sprint = true});
            const auto &p = game.player();
            runSteps += game.sounds().footfall;
            heelLift |= p.gait.solePitch[0] < -.1F;
            const bool four = chassis == Chassis::heavy;
            require((old[0] == p.gait.sole[0] && (!four || old[3] == p.gait.sole[3])) ||
                        (old[1] == p.gait.sole[1] && (!four || old[2] == p.gait.sole[2])),
                    "sprint lost both planted feet");
            if (t >= 20)
                require(!p.airborne && -p.velocity.z > frame(chassis).speed * 1.8F &&
                            p.gait.lean < -.03F,
                        "walker failed to reach running speed");
        }
        const auto stop = game.player().feet;
        const auto speed = -game.player().velocity.z;
        for (int t = 0; t < 60; ++t)
            game.step({});
        const auto drift = length(game.player().feet - stop);
        require(runSteps > walkSteps && heelLift && drift < 1.2F && !game.player().gait.stepping &&
                    std::abs(game.player().gait.lean) < .001F,
                "walker stride, braking distance or idle pose");
        std::cout << frame(chassis).name << " walk/run " << frame(chassis).speed << "/" << speed
                  << " m/s, contacts " << walkSteps << "/" << runSteps << ", stop " << drift
                  << " m\n";
        game.restart(chassis);
        for (int t = 0; t < 24; ++t)
            game.step({.forward = 1, .right = 1, .sprint = true});
        const auto &strafe = game.player();
        require(std::abs(std::hypot(strafe.velocity.x, strafe.velocity.z) - speed) < .05F &&
                    strafe.hullYaw < -.65F && std::abs(strafe.yaw) < .001F,
                "diagonal sprint speed or aim drift");
        for (int t = 0; t < 14; ++t)
            game.step({.forward = 1, .right = 1});
        require(std::abs(std::hypot(strafe.velocity.x, strafe.velocity.z) - frame(chassis).speed) <
                    .05F,
                "sprint did not release");
        for (bool toggle : {false, true}) {
            game.restart(chassis);
            game.step({.toggleCamera = toggle});
            auto target = game.defenders().front().id;
            for (int t = 0; t < 14; ++t)
                game.step(aim(game, target_point(game.defenders().front())));
            game.step({.fire = true});
            require(game.sounds().hit ||
                        (!game.player().hits.ticks.front() &&
                         game.defenders().front().health == game.defenders().front().maxHealth),
                    "premature damage or hitmarker");
            for (int j = 0; j < 6 && !game.sounds().hit; ++j)
                game.step({});
            require(game.player().hits.ticks.front() == game.tick() && !game.tracers().empty() &&
                        game.tracers().front().life == 1 &&
                        length(game.tracers().front().segment().second -
                               game.tracers().front().to) < .001F,
                    "hit feedback missed contact tick");
            require(game.sounds().hit && game.player().firstPerson,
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
                  << " motion, planted footfall, locked cockpit reticle and three abilities\n";
    }
}
void ai_checks(Arena &arena) {
    Game game(arena, Chassis::pilot);
    const auto arcOpacity = [&] {
        auto camera = game.camera();
        birch::DrawList scene, alpha, ui, gun;
        draw_game(game, camera, scene, alpha, ui, gun, 1280, 720);
        float opacity = 0.F;
        for (const auto &v : ui.vertices)
            if (v.color.r == 1.F && v.color.g == .12F && v.color.b == .06F)
                opacity = std::max(opacity, v.color.a);
        return opacity;
    };
    bool incoming = false, hurt = false, charge = false, recovery = false, reposition = false,
         occluded = false;
    std::array<bool, 4> routed{};
    std::array<int, 4> rifleReady{};
    bool repeatedBurst = false;
    bool regained = false;
    int releases = 0;
    for (int t = 0; t < 7200 && game.phase() == Phase::active; ++t) {
        const auto before = game.defenders();
        const auto shots = game.projectiles();
        // Dodge the opening bursts so the defenders have time to reposition,
        // then stop and let them finish the pilot.
        game.step({.right = t < 360 ? (t % 80 < 40 ? 1.F : -1.F) : 0.F});
        incoming |= game.sounds().incoming;
        if (!hurt && game.sounds().hurt) {
            require(game.player().armor > 0 && arcOpacity() > 0.F, "missing live pilot damage arc");
            hurt = true;
        }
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
                if (u.unit == Unit::rifleman) {
                    require(shot.weapon == WeaponId::gruntServiceRifle && shot.damage == 10.F,
                            "rifleman service rifle damage");
                    if (old.salvo == 3) {
                        require(t >= rifleReady[slot], "rifleman repeated a burst too early");
                        repeatedBurst |= rifleReady[slot] > 0;
                        rifleReady[slot] = t + 120;
                    }
                }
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
    require(occluded && regained, "defender failed to regain line of sight");
    require(repeatedBurst && releases > 3 && incoming && hurt, "defender rifle bursts or damage");
    require(charge && recovery && reposition, "defender charge, recovery or reposition");
    require(game.phase() == Phase::defeat, "defenders failed to finish a stationary pilot");
    const int finish = game.tick();
    require(arcOpacity() == 1.F, "missing fatal pilot damage arc");
    for (int i = 0; i < DamageBearing::lifetime; ++i)
        game.step({});
    require(game.tick() == finish && arcOpacity() == 0.F, "pilot arc or clock after defeat");
    std::cout << releases
              << " unobstructed releases; PASS actual occluded movement, Titan "
                 "charge/recovery/reposition, hostile damage and defeat ("
              << game.tick() << " ticks)\n";
    verify_restart(game);
}
void lurch_checks(Arena &arena) {
    int charges = 3;
    for (auto chassis : {Chassis::light, Chassis::medium, Chassis::heavy}) {
        Game game(arena, chassis);
        const auto &p = game.player();
        require(p.lurch.stamina == charges * Lurch::charge, "class lurch capacity");
        for (int n = 0; n < charges; ++n) {
            const auto start = p.feet;
            const float sign = n % 2 ? -1.F : 1.F;
            game.step({.right = sign, .lurch = true});
            require(p.lurch.active == Lurch::dashTicks && p.velocity.x * sign < -30,
                    "lurch failed to follow strafe");
            for (int i = 1; i < Lurch::dashTicks; ++i)
                game.step({.lurch = i == 1});
            require((start.x - p.feet.x) * sign > 5.F && length(p.velocity) < .1F &&
                        p.jetFuel == Player::jetCapacity,
                    "lurch travel, braking or jet fuel");
        }
        game.step({.lurch = true});
        require(!p.lurch.active && p.lurch.stamina == charges * Lurch::dashTicks,
                "empty lurch or repeated charge");
        for (int n = game.tick(); n < Lurch::charge; ++n)
            game.step({});
        require(p.lurch.stamina == Lurch::charge - 1, "early lurch recharge");
        game.step({.lurch = true});
        require(p.lurch.stamina == 0 && p.velocity.z < -30, "forward lurch on recharge");
        game.restart(chassis);
        require(!p.lurch.active && p.lurch.stamina == charges * Lurch::charge, "lurch reset");
        --charges;
    }
    Game pilot(arena, Chassis::pilot);
    pilot.step({.lurch = true});
    require(!pilot.player().lurch.active && !pilot.player().lurch.stamina, "pilot gained lurch");
    std::cout << "PASS class lurch charges, direction, braking, exhaustion and recovery\n";
}
void kestrel_checks(Arena &arena) {
    Game game(arena, Chassis::aircraft);
    const auto &p = game.player();
    game.step({.lurch = true, .ability = {false, true, false}});
    require(!p.lurch.active && p.lurch.stamina == Lurch::charge && !p.cooldown[3] &&
                game.tracers().empty() && !game.sounds().ability,
            "ground boost or napalm");
    for (int i = 0; i < 60; ++i) {
        game.step({.pitchDelta = i ? 0.F : .38F, .fire = true});
        require(game.sounds().primary == (i % 12 == 0) && p.aimKick < .016F,
                "Sunbolt pace or recoil");
        if (!i) {
            const auto &round = game.tracers().at(0);
            require(std::abs(length(round.previous - round.from) -
                             std::min(Tracer::instantRange, length(round.to - round.from))) < .001F,
                    "trail length changed the first contact sweep");
        }
        if (i == 0) {
            const auto &tracer = game.tracers().at(0);
            const auto [a, b] = tracer.segment();
            require(length(b - a) > 8.F && tracer.width > .1F && b == tracer.previous,
                    "long Sunbolt trail or sweep");
        }
    }
    require(p.ammo == game.magazine() - 5, "Sunbolt magazine");
    game.restart(Chassis::aircraft);
    game.step({.flare = true});
    require(p.flareTicks == Player::flareDuration && p.aimKick == 0 && game.projectiles().empty() &&
                game.tracers().empty(),
            "flare fired a round");
    game.step({.pitchDelta = .3F, .ability = {true}, .flare = true});
    require(game.projectiles().size() == 1 &&
                game.projectiles()[0].kind == ProjectileKind::rocket &&
                length(game.projectiles()[0].velocity) > 122.F &&
                p.flareTicks == Player::flareDuration - 1 && p.ammo == game.magazine(),
            "flare consumed own missile or repeated");
    for (int i = 0; i < Player::flareDuration; ++i)
        game.step({.ability = {true}, .flare = true});
    require(p.cooldown[1] && p.flareDebt && !p.flareTicks && !game.sounds().ability,
            "missile or flare cooldown");
    game.restart(Chassis::aircraft);
    bool intercepted = false;
    for (int i = 0; i < 1200 && game.phase() == Phase::active; ++i) {
        const auto shot = std::ranges::find_if(game.projectiles(), [&](const Projectile &s) {
            const auto delta = p.flight.position - s.position;
            return length(delta) < 10 && dot(delta, s.velocity) > 0 &&
                   !arena.physics().raycast(s.position, delta);
        });
        if (shot == game.projectiles().end()) {
            game.step({});
            continue;
        }
        const auto id = shot->id;
        const auto pos = shot->position;
        const float armor = p.armor;
        game.step({.flare = true});
        intercepted =
            p.armor == armor &&
            std::ranges::find(game.projectiles(), id, &Projectile::id) ==
                game.projectiles().end() &&
            std::ranges::find(game.bursts(), pos, &Burst::position) != game.bursts().end();
        break;
    }
    require(intercepted, "Dart failed to intercept incoming fire");
    std::cout << "PASS Sunbolt five shots per second, missile, defensive flare and cooldowns\n";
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
        in.lurch = t == 85 || t == 86;
        game.step(in);
        const auto &p = game.player();
        if (t == 86)
            require(p.lurch.active == Lurch::boomTicks - 1 && p.lurch.stamina == 1 &&
                        length(p.velocity) > 120.F,
                    "airborne sonic boom");
        if (t == 85 + Lurch::boomTicks + 4)
            require(!p.lurch.active && length(p.velocity) < 23.F, "boom failed to recover");
        up |= !p.flight.grounded;
        bank |= std::abs(p.flight.bank) > .25F;
        peak = std::max(peak, p.feet.y);
        travel += length(p.feet - last);
        last = p.feet;
        require(p.feet.z >= Arena::checkpoints[0] + 2.9F && game.sector() == 0 && game.kills() == 0,
                "aircraft skipped closed gate");
    }
    std::cout << "Dart altitude " << peak << " travel " << travel << " bank " << bank << "\n";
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
    require(landed, "Dart landing");
    game.step({.toggleCamera = true});
    require(game.player().firstPerson, "Dart cockpit");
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
        const bool antiTitan = p.chassis == Chassis::pilot && target->unit != Unit::rifleman;
        in = aim(game, antiTitan ? target->feet + Vec3{0, target->height * .91F, 0}
                                 : target_point(*target));
        if (p.chassis == Chassis::pilot) {
            in.weapon = antiTitan ? chargeRifleSlot : 0;
            // Stay mobile while charging the anti-Titan shot.
            in.sprint = true;
            in.right = game.tick() % 64 < 32 ? 1.F : -1.F;
            in.jump = !p.airborne || (!p.traversal.airJumpUsed && p.velocity.y < 1.F);
        }
        in.fire = true;
        in.ability.fill(true);
    } else if (!game.defenders().empty()) {
        auto closest = std::ranges::min_element(
            game.defenders(), {}, [&](const auto &d) { return lengthSquared(d.feet - p.feet); });
        goal = closest->feet;
    }
    if (!target) {
        // A strafing pilot can land on a machine bed above the floor navigation
        // graph. Walk off it toward the gate before following ground waypoints.
        const bool aboveCover = p.chassis == Chassis::pilot && p.feet.y > 1.F &&
                                game.defenders().empty();
        const auto next = aboveCover ? goal : arena.next_waypoint(p.feet, goal);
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
static void check_damage_arc(const Game &victim) {
    const auto &hit = victim.player().incoming.front();
    require(hit.visible(victim.tick()), "missing incoming damage on victim");
    auto camera = victim.camera();
    // Rotate the rendered view around the same confirmed hit. Check the
    // arrowhead in actual HUD pixels, including Birch's screen-right sign.
    const auto front = normalized(Vec3{hit.direction.x, 0, hit.direction.z});
    const auto right = cross(Vec3{0, 1, 0}, front);
    for (int i = 0; i < 4; ++i) {
        camera.target = camera.eye + std::array{front, right, -front, -right}[i];
        birch::DrawList scene, alpha, ui, gun;
        draw_game(victim, camera, scene, alpha, ui, gun, 1280, 720, false);
        const std::array<Vec3, 4> expected{{{0, -1, 0}, {-1, 0, 0}, {0, 1, 0}, {1, 0, 0}}};
        Vec3 tip{};
        int count = 0;
        bool pointed = false;
        for (const auto &vertex : ui.vertices) {
            const auto ink = vertex.color;
            if (ink.r == 1.F && ink.g == .12F && ink.b == .06F && ink.a > 0.F) {
                tip += vertex.position - Vec3{640, 360, 0};
                if (++count % 3 == 0) {
                    pointed |= dot(normalized(tip), expected[i]) > .99F;
                    tip = {};
                }
            }
        }
        // A patrol may be firing at the same time as the other player.
        const auto visible = std::ranges::count_if(
            victim.player().incoming, [&](const auto &h) { return h.visible(victim.tick()); });
        require(count == 3 * visible && pointed,
                "damage indicator missing or on the wrong side of the reticle");
    }
}

static void check_batched_hit_confirmations(Arena &arena, const auto &capture) {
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
                    !view.player().hits.ticks.front() && !victim.incoming.front().tick &&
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
    require(dot(victim.incoming.front().direction, normalized(view.player().feet - victim.feet)) >
                    .98F &&
                !view.player().incoming.front().tick,
            "wrong pilot damage direction or recipient");
    check_damage_arc(second.view);
    capture(second.view, "pilot-incoming.bmp");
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
    BasinHost host("127.0.0.1", 0, HarborTime::cycle);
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
    upload_arena(renderer, arena);
    std::filesystem::create_directories(out);
    auto capture = [&](const Game &perspective, const char *file) {
        auto camera = perspective.camera();
        birch::DrawList scene, alpha, ui, fg;
        draw_game(perspective, camera, scene, alpha, ui, fg, renderer.width(), renderer.height(),
                  false);
        present(renderer, perspective, camera, scene, alpha, ui, fg);
        renderer.capture(out / file);
    };
    {
        BasinHost dedicated(HarborTime::night);
        require(dedicated.invite().empty() && !dedicated.issue_ticket(0, "Guest") &&
                    !dedicated.issue_ticket(1, "bad/name"),
                "dedicated admission policy");
        auto ticket = [&](std::uint64_t id, std::string_view name) {
            const auto token = dedicated.issue_ticket(id, name);
            require(token && !dedicated.issue_ticket(id, name), "duplicate account reservation");
            return birch::identity::encode_opaque_invite({"127.0.0.1", dedicated.port(), *token});
        };
        const auto invite = ticket(1, "Cloud Pilot");
        BasinClient first(arena, invite), second(arena, ticket(2, "Finch"));
        auto advance = [&] {
            dedicated.pump();
            first.poll();
            second.poll();
            std::this_thread::yield();
        };
        for (int i = 0; i < 600 && (first.view.allies().empty() || second.view.allies().empty());
             ++i)
            advance();
        require(first.view.harborTime == HarborTime::night &&
                    second.view.harborTime == HarborTime::night &&
                    harbor_hour(first.view.harborTime, first.view.tick()) == 22.F,
                "dedicated night lost on join");
        require(dedicated.online() == 2 && !dedicated.issue_ticket(1, "Duplicate") &&
                    !first.view.allies().empty() &&
                    first.view.allies().begin()->second.callsign == "Finch" &&
                    !second.view.allies().empty() &&
                    second.view.allies().begin()->second.callsign == "Cloud Pilot",
                "dedicated account names");
        BasinClient replay(arena, invite);
        bool rejected = false;
        for (int i = 0; i < 300 && !rejected; ++i) {
            advance();
            try {
                replay.poll();
            } catch (const std::runtime_error &) {
                rejected = true;
            }
        }
        require(rejected && !replay.ready() && dedicated.online() == 2, "ticket replay");
        std::cout << "PASS dedicated Basin names, duplicate accounts and single-use tickets\n";

        // Exercise both ends of the night sightline through ordinary client snapshots.
        first.send({}, static_cast<int>(Chassis::goliath));
        for (int i = 0; i < 24; ++i)
            advance();
        first.send({.weapon = 1, .orbit = true});
        second.send({.pitchDelta = 1.2F, .toggleCamera = true, .ability = {true}});
        for (int i = 0; i < 16; ++i)
            advance();
        require(first.view.player().orbit, "Goliath night orbit");
        for (int i = 0; i < 150; ++i) {
            first.send({.fire = true});
            advance();
            advance();
        }
        require(std::ranges::count(first.view.projectiles(), ShotKind::hammer,
                                   &Projectile::effect) >= 3,
                "missing replicated Hammer salvo");
        capture(first.view, "hammer-night.bmp");
        second.send({.pitchDelta = -.22F});
        for (int i = 0; i < 12; ++i)
            advance();
        const auto &sky = second.view;
        const auto rocket =
            std::ranges::find(sky.projectiles(), ProjectileKind::rocket, &Projectile::kind);
        require(rocket != sky.projectiles().end() && rocket->position.y > 250.F,
                "missing high-altitude rocket");
        capture(sky, "rocket-night.bmp");

        // Show the same break from the shooter's sight and the victim's cockpit.
        first.send({}, static_cast<int>(Chassis::medium));
        second.send({}, static_cast<int>(Chassis::light));
        for (int i = 0; i < 24; ++i)
            advance();
        second.send({.toggleCamera = true});
        const auto &victim = second.view.player();
        for (int i = 0; i < 90; ++i) {
            first.send({.forward = -1.F});
            advance();
            advance();
        }
        for (int i = 0; i < 96 && !victim.breakFlash; ++i) {
            auto input = aim(first.view, victim.feet + Vec3{0, 3.5F, 0});
            input.fire = i > 4;
            first.send(input);
            advance();
            advance();
        }
        first.send({});
        for (int i = 0; i < 12; ++i)
            advance();
        require(
            victim.breakFlash && victim.shields.charge == 0.F &&
                first.view.allies().begin()->second.shields.charge == 0.F &&
                std::ranges::count(first.view.bursts(), Contact::shieldBreak, &Burst::contact) == 1,
            "replicated shield break");
        check_damage_arc(second.view);
        capture(first.view, "shield-break.bmp");
        capture(second.view, "shield-cockpit.bmp");
        first.send({.toggleCamera = true});
        for (int i = 0; i < 24; ++i)
            advance();
        first.send({.fire = true});
        for (int i = 0; i < 16 && !first.view.player().muzzleFlash; ++i)
            advance();
        require(first.view.player().firstPerson && first.view.player().muzzleFlash &&
                    second.view.allies().begin()->second.muzzleFlash,
                "replicated muzzle flare");
        capture(first.view, "barrel-flare.bmp");

        second.send({}, static_cast<int>(Chassis::aircraft));
        first.send({});
        for (int i = 0; i < 24; ++i)
            advance();
        const auto runTick = [&] {
            advance();
            advance();
        };
        bool hullHit = false;
        // Orion starts with a partial magazine. Allow 84 hits and three reloads
        // against Dart's 2,500 total durability plus acquisition and travel time.
        for (int i = 0; i < 900 && victim.armor > 0; ++i) {
            auto input = aim(first.view, victim.flight.position);
            input.fire = i > 3;
            first.send(input);
            runTick();
            if (!hullHit && victim.armor > 0 && !victim.shields.charge && !victim.breakFlash &&
                victim.lastDamage && victim.damageFlash > 20) {
                check_damage_arc(second.view);
                capture(second.view, "dart-hit.bmp");
                hullHit = true;
            }
        }
        require(hullHit && second.view.phase() == Phase::defeat && victim.wreckTicks &&
                    !victim.crashed && victim.armor == 0.F,
                "Dart missing combat damage or destruction");
        first.send({});
        second.send({.restart = true});
        for (int i = 0; i < Player::wreckDuration + 12; ++i) {
            second.send({.forward = 1, .fire = true});
            runTick();
        }
        require(second.view.phase() == Phase::defeat && !victim.wreckTicks && victim.armor == 0.F,
                "Dart automatically respawned after combat");
        capture(second.view, "dart-destroyed.bmp");
        second.send({.restart = true});
        for (int i = 0; i < 10; ++i)
            runTick();
        require(victim.armor == frame(Chassis::aircraft).armor && victim.flight.grounded,
                "manual Dart redeploy");
        bool warned = false;
        for (int i = 0; i < 230 && victim.armor > 0; ++i) {
            const bool bank = victim.feet.z < 0.F && victim.flight.heading > -.78F;
            // Follow the original 18 m/s collision course at Dart's new climb rate.
            second.send({.forward = 1, .right = bank ? 1.F : 0.F, .lift = 18.F / flight::dart.climb});
            runTick();
            if (victim.collisionWarning && !warned) {
                capture(second.view, "dart-warning.bmp");
                warned = true;
            }
        }
        require(warned && victim.crashed && victim.wreckTicks &&
                    second.view.phase() == Phase::defeat,
                "Dart missed the gateway tower or collision warning");
        for (int i = 0; i < 9; ++i)
            runTick();
        capture(second.view, "dart-crash.bmp");
        require(std::ranges::any_of(first.view.deaths(),
                                    [&](const TitanDeath &d) {
                                        return d.explosion && d.chassis == Chassis::aircraft &&
                                               d.feet == victim.feet;
                                    }),
                "peer missed aircraft explosion");
        std::cout << "PASS network aircraft hits, destruction, manual redeploy and tower crash\n";
    }
    check_batched_hit_confirmations(arena, capture);
    const float z = -Arena::spacing - 44.F;
    const auto crown = arena.physics().raycast({-44, 235, z}, {0, -235, 0});
    const auto rail = arena.physics().raycast({-Arena::spacing, 40, 0}, {0, -41, 0});
    const auto street = arena.physics().raycast({0, 120, -64}, {0, -125, 0});
    require(crown && crown->position.y > 170 && rail && rail->position.y >= 13.F && street &&
                std::abs(street->position.y) < .01F,
            "tower, rail deck or takeoff corridor missing");
    for (auto p : {Vec3{-414, 100, -Arena::spacing * .5F}, Vec3{-Arena::spacing + 7.6F, 35, 53.5F},
                   Vec3{2.5F * Arena::spacing + 44, 60, Arena::spacing * .5F}, Vec3{-638, 60, 40},
                   Vec3{-523, 65, 30}, Vec3{44, 120, -44}, Vec3{-44, 120, -44}}) {
        auto drop = Vec3{0, -p.y - 2.F, 0};
        auto clientHit = arena.physics().raycast(p, drop);
        auto serverHit = host.world().mission().physics().raycast(p, drop);
        require(clientHit && serverHit && clientHit->position.y > 4 &&
                    std::abs(clientHit->position.y - serverHit->position.y) < .01F,
                "harbor landmark missing or client and host surfaces differ");
    }
    std::cout << "PASS downtown, stadium, rail access, runway, bridge, port and observation wheel "
                 "on host "
                 "and client\n";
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
    // Use adjacent pads before the outpost can fire at the stationary test players.
    const auto &shooter = clients[4]->view;
    const auto &bastion = clients[2]->view.player();
    const float armor = frame(Chassis::heavy).armor;
    require(bastion.armor == armor, "Sledge deployment");
    for (int slot : {0, 5}) {
        const bool launcher = slot == 5;
        const int fireTick = launcher ? pilot_gun(slot).equip + 2 : 3;
        bool confirmed = false;
        for (int t = 0; t < fireTick + 10; ++t) {
            auto input = aim(shooter, bastion.feet + Vec3{0, 3, 0});
            input.weapon = slot;
            input.fire = t == fireTick;
            clients[4]->send(input);
            step();
            confirmed |= shooter.sounds().hit > 0;
        }
        std::cout << pilot_gun(slot).shot.name << " vs Sledge, armor " << bastion.armor << ", hit "
                  << confirmed << ", ammo " << shooter.player().ammo << "\n";
        require(shooter.player().ammo == pilot_gun(slot).magazine - 1 && confirmed == launcher &&
                    (launcher ? bastion.armor < armor : bastion.armor == armor),
                "pilot damage or hit confirmation against a player Titan");
    }
    clients[2]->send({}, static_cast<int>(Chassis::heavy));
    clients[4]->send({}, static_cast<int>(Chassis::pilot));
    for (int i = 0; i < 36; ++i) {
        clients[1]->send({.focus = true, .jump = i == 0, .lift = 1});
        clients[4]->send({.forward = 1, .jump = i == 0 || i == 26, .toggleCamera = i == 0});
        step();
    }
    const auto &jumper = clients[1]->view;
    const auto &runner = clients[4]->view;
    require(jumper.player().jetTicks && jumper.player().feet.y > 2.5F &&
                jumper.player().feet.y < 4.F && jumper.camera().fov_deg < 46 &&
                runner.player().firstPerson && runner.player().jetTicks &&
                runner.player().velocity.z < -10,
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
    require(firedAt >= 0 && firstContact == firedAt, "unexpected network flight time");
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
    for (auto &client : clients)
        require(client->view.harborTime == HarborTime::cycle &&
                    std::abs(client->view.tick() - host.world().tick()) < 5,
                "late join lost host clock");
    require(harbor_hour(HarborTime::cycle, 2100 * 24) == harbor_hour(HarborTime::day, 0) &&
                harbor_hour(HarborTime::cycle, 2100 * 12) < 4.F,
            "day/night cycle");
    std::cout << "PASS dedicated night, synchronized cycle and late join\n";
    for (int i = 0; i < 320; ++i) {
        first.send({.forward = 1, .sprint = true});
        clients[3]->send({.forward = 1, .lift = 1});
        step();
    }
    require(view.player().feet.z < 0 && -view.player().velocity.z > 13.F, "no network sprint");
    require(clients[3]->view.player().feet.z < -35 && clients[3]->view.player().feet.y > 10,
            "flight still gated");
    capture(view, "advance.bmp");
    capture(clients[3]->view, "flight.bmp");
    auto &air = clients[3]->view;
    const auto airspeed = [&]() {
        return std::hypot(air.player().velocity.x, air.player().velocity.z);
    };
    const float full = airspeed();
    require(std::abs(full - 54.F) < .25F, "full throttle airspeed");
    const float boomStart = air.player().feet.z;
    clients[3]->send({.forward = 1,
                      .yawDelta = -.38F,
                      .pitchDelta = .21F,
                      .fire = true,
                      .lurch = true,
                      .ability = {true},
                      .flare = true});
    clients[3]->send({.forward = 1});
    for (int t = 0; t < 3; ++t)
        step();
    const auto &jet = air.player();
    require(jet.lurch.active && jet.lurch.stamina < 12 && jet.flareTicks &&
                jet.ammo == air.magazine() - 1 && jet.cooldown[1] && jet.flareDebt &&
                std::ranges::any_of(
                    air.tracers(), [](const Tracer &t) { return t.span > 5.F; }) &&
                std::ranges::any_of(
                    air.projectiles(),
                    [](const Projectile &p) { return p.kind == ProjectileKind::rocket; }),
            "network Dart actions");
    require(std::ranges::any_of(view.allies(),
                                [](const auto &peer) {
                                    return peer.second.chassis == Chassis::aircraft &&
                                           peer.second.lurch.active && peer.second.flareTicks;
                                }),
            "remote sonic boom or flare missing");
    capture(air, "sonic-boom.bmp");
    const float peakSpeed = airspeed();
    // The mouse now holds the selected bearing. Steer back down the avenue
    // before measuring the boost along the runway's Z axis.
    require(std::abs(jet.yaw - .38F) < .0001F, "Dart lost mouse bearing during boost");
    for (int t = 3; t < Lurch::boomTicks; ++t) {
        clients[3]->send({.forward = 1, .yawDelta = t == 3 ? .38F : 0.F});
        step();
    }
    const float distance = boomStart - air.player().feet.z;
    require(peakSpeed > 143.F && distance > 224.F && distance < 231.F, "sonic boom travel");
    const auto flyFor = [&](Input controls, int ticks) {
        for (int t = 0; t < ticks; ++t) {
            clients[3]->send(controls);
            step();
        }
        return airspeed();
    };
    const float cruise = flyFor({}, 135);
    require(std::abs(cruise - 17.F) < .15F && air.player().feet.y > 65.F &&
                !air.player().lurch.active,
            "release throttle to recover original cruise speed");
    const float startZ = air.player().feet.z;
    flyFor({.lurch = true}, 1);
    flyFor({}, Lurch::boomTicks - 1);
    const auto coastBoom = startZ - air.player().feet.z;
    require(coastBoom > 101.F && coastBoom < 108.F, "cruise boom must scale with airspeed");
    std::cout << "PASS Dart cruise/full " << cruise << "/" << full << " m/s, boosts " << coastBoom
              << "/" << distance << " m in " << Lurch::boomTicks / 60.F << " s\n";
    for (int i = 0; i < 600 && view.player().armor == frame(view.player().chassis).armor; ++i)
        step();
    require(view.player().armor < frame(view.player().chassis).armor, "no hostile damage");
    first.send({}, static_cast<int>(Chassis::pilot));
    for (int i = 0; i < 15; ++i)
        step();
    require(view.player().chassis == Chassis::pilot && view.kills() == 1, "redeploy reset match");
    for (int i = 0; i < 1200 && air.player().feet.z > -295; ++i) {
        clients[3]->send({.forward = 1});
        step();
    }
    require(air.player().feet.z <= -295 && air.player().feet.y > 28, "downtown flythrough");
    require(std::ranges::none_of(view.deaths(),
                                 [&](const TitanDeath &d) { return d.seed == death.seed; }),
            "expired destruction remained in snapshot");
    std::cout << "PASS first network confirmation after " << (firstContact - firedAt)
              << " ticks, synchronized death, jets, zoom and downtown flythrough at "
              << air.player().feet.y << " m\n";
    capture(air, "downtown.bmp");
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
        // A single lethal hit avoids racing incoming patrol fire for the final hit.
        input.weapon = 2;
        // A semi-auto press while equipping is intentionally ignored.
        input.fire = view.player().selected == 2 && !view.player().equipTicks &&
                     !view.player().cooldown[0];
        first.send(input);
        const auto priorTick = view.tick();
        const auto priorHit = view.player().hits.ticks.front();
        step(false);
        step(false);
        step(false);
        first.poll();
        const auto hit = view.player().hits.ticks.front();
        if (hit > priorHit && view.tick() >= priorTick + 2) {
            require(hit <= view.tick() && view.sounds().hit && !victim.hits.ticks.front() &&
                        view.player().hits.kinds.front() == HitKind::normal,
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
    check_damage_arc(clients[1]->view);
    capture(clients[1]->view, "pilot-fatal-incoming.bmp");
    capture(view, "player-score.bmp");
    clients[1]->send({.restart = true});
    for (int i = 0; i < 12; ++i)
        step();
    require(victim.armor > 0 && view.player().points == 15, "player respawn or duplicate kill");
    require(!victim.incoming.front().tick, "pilot damage arc survived respawn");
    auto grapple = aim(view, view.player().feet + Vec3{0, -.2F, -17});
    grapple.grapple = true;
    first.send(grapple);
    for (int i = 0; i < 9; ++i)
        step();
    require(view.player().hook.active && view.player().hook.charges() == 1 &&
                std::ranges::any_of(clients[1]->view.allies(),
                                    [](const auto &pair) { return pair.second.hook.active > 0; }),
            "replicated pilot grapple");
    // Render the replicated grapple into a banked Crown District view. Copying
    // the local city mesh to this frame used to exceed the dynamic vertex budget.
    const auto savedTime = view.harborTime;
    for (auto lighting : {HarborTime::day, HarborTime::night}) {
        view.harborTime = lighting;
        const bool night = lighting == HarborTime::night;
        auto cam = view.camera();
        cam.eye = {0.F, 13.45F, -220.F};
        cam.target = cam.eye + Vec3{0, 0, 1};
        cam.roll = night ? .07F : -.07F;
        birch::DrawList scene, alpha, ui, fg;
        const auto casters = draw_game(view, cam, scene, alpha, ui, fg, renderer.width(),
                                       renderer.height());
        present(renderer, view, cam, scene, alpha, ui, fg, false, casters);
        renderer.capture(out / (night ? "rope-night.bmp" : "rope-day.bmp"));
        std::cout << "PASS banked Harbor grapple " << (night ? "night" : "day") << ", "
                  << scene.vertices.size() + alpha.vertices.size() + ui.vertices.size() +
                         fg.vertices.size()
                  << " dynamic vertices\n";
    }
    view.harborTime = savedTime;
    first.send({.grapple = true});
    for (int i = 0; i < 9; ++i)
        step();
    require(!view.player().hook.active && view.player().hook.charges() == 1,
            "network grapple release");
    auto secondLatch = aim(view, view.player().feet + Vec3{0, -.2F, -17});
    secondLatch.grapple = true;
    first.send(secondLatch);
    for (int i = 0; i < 9; ++i)
        step();
    require(view.player().hook.active && !view.player().hook.charges(),
            "second grapple during network recharge");
    std::cout << "PASS player damage, +5 once, personal score, respawn and replicated grapple\n";
    first.send({}, static_cast<int>(Chassis::light));
    for (int i = 0; i < 10; ++i)
        step();
    first.send({.right = 1, .lurch = true});
    for (int i = 0; i < 7; ++i)
        step();
    require(view.player().feet.x < -2 && view.player().lurch.stamina / Lurch::charge == 2 &&
                std::ranges::any_of(
                    clients[1]->view.allies(),
                    [](const auto &peer) {
                        return peer.second.chassis == Chassis::light && peer.second.lurch.active;
                    }),
            "network strafe lurch");
    capture(view, "lurch.bmp");
    for (int i = 0; i < 26; ++i)
        step();
    require(!view.player().lurch.active && view.player().lurch.stamina / Lurch::charge == 2,
            "lurch repeated without fresh press");
    std::cout << "PASS network lurch, sonic boom, Sunbolt trail, missile and flare\n";
    first.send({}, static_cast<int>(Chassis::pilot));
    for (int i = 0; i < 12; ++i)
        step();
    constexpr std::array sights{"ads-ar.bmp", "ads-smg.bmp", "ads-sniper.bmp", "ads-lmg.bmp"};
    for (int slot = 0; slot < static_cast<int>(sights.size()); ++slot) {
        for (int t = 0; t < pilot_gun(slot).equip + 30; ++t) {
            first.send({.focus = true, .weapon = slot});
            step();
        }
        require(view.player().selected == slot && view.player().pilot_ads() == 1.F,
                "Basin pilot sight did not settle after equip");
        capture(view, sights[slot]);
    }
    const float aimedFov = view.camera().fov_deg;
    for (int t = 0; t < 8; ++t) {
        first.send({.focus = true, .toggleCamera = t == 0});
        step();
    }
    require(view.player().firstPerson && view.player().pilot_ads() == 1.F &&
                std::abs(view.camera().fov_deg - aimedFov) < .01F,
            "camera toggle disrupted the pilot optic");
    std::cout << "PASS network pilot ADS, four equipped sights and first-person lock\n";
    const auto pad = view.player().feet;
    for (int t = 0; t < 110; ++t) {
        first.send({.jump = t == 0 || t == 24});
        step();
        if (t == 45)
            require(view.player().airborne && view.player().feet.y > pad.y + 3.F &&
                        std::ranges::any_of(clients[1]->view.allies(),
                                            [&](const auto &pair) {
                                                return length(pair.second.feet -
                                                              view.player().feet) < .3F;
                                            }),
                    "missing local or remote pilot air boost");
    }
    require(!view.player().airborne && view.player().jetFuel == Player::jetCapacity,
            "network pilot did not land and recharge");
    std::cout << "PASS replicated pilot air boost, ballistic landing and recharge\n";
    bool caught = false;
    for (int t = 0; t < 120 && !caught; ++t) {
        first.send({.forward = 1, .jump = t == 25, .sprint = true, .slideHeld = t >= 36});
        step();
        caught = view.player().traversal.sliding && view.player().traversal.slidePose > 0 &&
                 std::ranges::any_of(clients[1]->view.allies(), [&](const auto &pair) {
                     return pair.second.traversal.sliding && pair.second.traversal.low &&
                            length(pair.second.feet - view.player().feet) < .5F;
                 });
    }
    require(caught, "held slide did not reach owner and observer");
    // Return to the neighboring pads before the exposed sliding pilot is killed.
    first.send({}, static_cast<int>(Chassis::pilot));
    clients[2]->send({}, static_cast<int>(Chassis::heavy));
    clients[4]->send({}, static_cast<int>(Chassis::heavy));
    for (int t = 0; t < 12; ++t)
        step();
    for (int slot : {heavyARSlot, chargeRifleSlot}) {
        for (int t = 0; t < pilot_gun(slot).equip + 30; ++t) {
            auto input = aim(view, bastion.feet + Vec3{0, 3, 0});
            input.focus = true;
            input.weapon = slot;
            first.send(input);
            step();
        }
        require(view.player().selected == slot && view.player().pilot_ads() == 1.F,
                "network pilot could not raise new weapon");
        if (slot == heavyARSlot)
            capture(view, "ads-heavy-ar.bmp");
    }
    const float beforeBeam = bastion.armor;
    auto &rear = clients[4]->view.player();
    float behindBeam = rear.armor;
    bool charging = false, discharged = false;
    for (int t = 0; t < chargeTicks + 12 && !discharged; ++t) {
        // Patrols can hit the rear walker during the one-second wind-up.
        // Measure penetration on the discharge tick, just like the leading hit.
        behindBeam = rear.armor;
        first.send({.focus = true, .fire = true});
        step();
        charging |= view.player().beamCharge > 0 && bastion.armor == beforeBeam &&
                    std::ranges::any_of(clients[1]->view.tracers(), [](const auto &tracer) {
                        return tracer.trail == Trail::targeting && !tracer.localLaunch;
                    }) &&
                    std::ranges::any_of(clients[1]->view.allies(), [](const auto &peer) {
                        return peer.second.beamCharge > 0;
                    });
        discharged = view.player().ammo == pilot_gun(chargeRifleSlot).magazine - 1 &&
                     std::ranges::any_of(view.tracers(), [](const auto &tracer) {
                         return tracer.localLaunch && tracer.trail == Trail::beam;
                     });
    }
    const float damage = 400.F;
    require(charging && discharged && view.player().hits.ticks.front() == view.tick() &&
                bastion.armor == beforeBeam - damage,
            "network pilot charge, discharge or player Titan hit missing");
    require(rear.armor == behindBeam - damage,
            ("beam penetration damage " + std::to_string(behindBeam - rear.armor) +
             " expected " + std::to_string(damage)).c_str());
    capture(view, "ads-charge-rifle.bmp");
    std::cout << "PASS network Heavy AR, visible targeting line and beam through two Titans\n";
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
    std::cout << "PASS Cinder Harbor: five clients, sixth refused, all deployments, shared Titan "
                 "kill, private ammo, disconnect and late join, movement, flight, damage, "
                 "redeploy, reinforcement, real-time worker and stale input"
              << std::endl;
}
#endif
#include "titan_checks.inc"
bool run_game_checks() {
    check_titan_kits();
    Arena arena;
    Tracer test({0, 0, 0}, {0, 0, -140}, {1, 1, 1, 1}, 4);
    auto near = test.tip();
    test.age = 1;
    auto mid = test.tip();
    test.age = 2;
    auto far = test.tip();
    require(near.z == -60.F && near.y == 0.F && mid.z < near.z && far.z < mid.z &&
                mid.z - far.z < near.z - mid.z && mid.y < 0.F && far.y < 2.F * mid.y,
            "instant range, slowdown and drop");
    std::cout << "PASS 60 m same-tick sweep, decreasing speed and increasing drop\n";
    walker_feedback(arena);
    pilot_rack(arena);
    pilot_feedback(arena);
    titan_armor_checks(arena);
    motion(arena);
    pilot_chain(arena);
    lurch_checks(arena);
    kestrel_checks(arena);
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
    std::cout << "Dart mission tick " << jet.tick() << " kills " << jet.kills() << " sector "
              << jet.sector() + 1 << " xyz " << jet.player().feet.x << "," << jet.player().feet.y
              << "," << jet.player().feet.z << " hp " << jet.player().armor << "\n";
    require(jet.phase() == Phase::victory && jet.kills() == 12, "Dart mission completion");
    verify_restart(jet);

    // Health normalization, 3-4-5 damage falloff, Pistol, and Firing Range regression checks.
    require(frame(Chassis::pilot).armor == 100.F, "normalized pilot health 100");
    require(pilot_gun(pistolSlot).shot.id == WeaponId::pistol &&
                weapon_name(WeaponId::pistol) == "Pistol",
            "pistol weapon registration");
    const auto approx = [](float a, float b) { return std::abs(a - b) < .01F; };
    require(approx(pilot_weapon_damage(WeaponId::pistol, 33.4F, 10.F), 33.4F) &&
                approx(pilot_weapon_damage(WeaponId::pistol, 33.4F, 10.1F), 25.F),
            "pistol falloff");
    require(approx(pilot_weapon_damage(WeaponId::ar, 25.F, 40.F), 25.F) &&
                approx(pilot_weapon_damage(WeaponId::ar, 25.F, 40.1F), 20.F),
            "AR falloff");
    require(approx(pilot_weapon_damage(WeaponId::lmg, 33.4F, 5.F), 33.4F) &&
                approx(pilot_weapon_damage(WeaponId::lmg, 33.4F, 150.F), 33.4F),
            "LMG flat damage");
    require(approx(pilot_weapon_damage(WeaponId::sniper, 100.F, 5.F), 100.F) &&
                approx(pilot_weapon_damage(WeaponId::sniper, 100.F, 200.F), 100.F),
            "Sniper flat damage");
    require(approx(pilot_weapon_damage(WeaponId::dmr, 50.F, 100.F), 50.F) &&
                approx(pilot_weapon_damage(WeaponId::dmr, 50.F, 100.1F), 33.4F),
            "DMR falloff");
    require(approx(pilot_weapon_damage(WeaponId::smg, 25.F, 10.F), 25.F) &&
                approx(pilot_weapon_damage(WeaponId::smg, 25.F, 25.F), 20.F) &&
                approx(pilot_weapon_damage(WeaponId::smg, 25.F, 40.F), 20.F) &&
                approx(pilot_weapon_damage(WeaponId::smg, 25.F, 40.1F), 16.7F),
            "SMG falloff");
    require(approx(pilot_weapon_damage(WeaponId::heavyAr, 33.4F, 50.F), 33.4F) &&
                approx(pilot_weapon_damage(WeaponId::heavyAr, 33.4F, 50.1F), 25.F),
            "Heavy AR falloff");
    require(pilot_gun(lightARSlot).shot.id == WeaponId::lightAr &&
                weapon_name(WeaponId::lightAr) == "Light AR" &&
                approx(pilot_weapon_damage(WeaponId::lightAr, 20.F, 35.F), 20.F) &&
                approx(pilot_weapon_damage(WeaponId::lightAr, 20.F, 35.1F), 16.7F),
            "Light AR registration and falloff");

    Arena rangeArena(Arena::Layout::range);
    Game range(rangeArena, Chassis::pilot);
    require(range.firing_range() && !range.basin() && range.open_airspace(), "firing range flags");
    // Verify all 6 Titan types + 6x20m Pilot/Grunt targets exist and stay stationary & non-firing.
    std::array<bool, deploymentCount> seenChassis{};
    int gruntTargets = 0, pilotTargets = 0;
    std::map<std::uint64_t, Vec3> initialPositions;
    for (const auto &[id, target] : range.allies()) {
        seenChassis[static_cast<size_t>(target.chassis)] = true;
        initialPositions[id] = target.feet;
        if (target.chassis == Chassis::pilot) {
            if (target.callsign == "Grunt") {
                require(approx(target.armor, 80.F), "firing range grunt health 80");
                ++gruntTargets;
            } else {
                require(approx(target.armor, 100.F), "firing range pilot health 100");
                ++pilotTargets;
            }
        }
    }
    for (int c = 0; c < deploymentCount; ++c)
        require(seenChassis[c], "every chassis present downrange in firing range");
    require(pilotTargets == 6 && gruntTargets == 6, "20m interval pilot and grunt targets");
    for (int t = 0; t < 30; ++t)
        range.step({});
    require(range.player().armor == 100.F, "firing range targets never fire at player");
    for (const auto &[id, target] : range.allies())
        require(lengthSquared(target.feet - initialPositions[id]) < 1.e-6F,
                "firing range targets never move");
    // Deploy into every Titan chassis in Firing Range and confirm it works.
    for (auto chassis : {Chassis::light, Chassis::medium, Chassis::heavy, Chassis::lynx,
                         Chassis::ares, Chassis::ion, Chassis::aircraft, Chassis::goliath,
                         Chassis::pilot}) {
        range.deploy(chassis);
        range.step({});
        require(range.player().chassis == chassis && range.player().armor > 0.F,
                "firing range deploy every chassis");
    }
    // Shoot the 20m Pilot target with Pistol (beyond 10m -> 25 damage) and verify hit damage pulse.
    range.deploy(Chassis::pilot);
    range.step({.weapon = pistolSlot});
    for (int t = 0; t < pilot_gun(pistolSlot).equip + 2; ++t)
        range.step({});
    const Vec3 pilot20 = {-14.F, .12F + frame(Chassis::pilot).height * .6F, -20.F};
    const Vec3 aim = pilot20 - range.camera().eye;
    const float desiredYaw = std::atan2(aim.x, -aim.z);
    const float desiredPitch = std::atan2(aim.y, std::hypot(aim.x, aim.z));
    range.step({.yawDelta = range.player().yaw - desiredYaw,
                .pitchDelta = desiredPitch - range.player().pitch});
    range.step({.fire = true});
    for (int t = 0; t < 10 && !range.player().hits.ticks[0]; ++t)
        range.step({});
    require(range.player().hits.ticks[0] > 0 && approx(range.player().hits.damages[0], 25.F),
            "firing range records exact shot damage next to hit marker");

    range.deploy(Chassis::pilot);
    range.step({.weapon = heavyARSlot});
    while (range.player().equipTicks)
        range.step({});
    int heavyShots = 0;
    for (int t = 0; t <= 219; ++t) {
        range.step({.fire = true});
        if (range.sounds().primary) {
            require(t == std::lround(heavyShots * 3600.0 / 378.0), "Heavy AR shot timing");
            ++heavyShots;
        }
    }
    require(heavyShots == 24 && !range.player().ammo && range.player().reloadTicks == 92,
            "Heavy AR magazine or reload");
    std::cout << "PASS Heavy AR 378 RPM, 24 rounds and 92-tick reload\n";

    // Semi-auto trigger checks: Pistol (no trigger-finger limit), DMR (resistant), Sniper.
    for (int slot : {pistolSlot, 4, 2}) {
        range.deploy(Chassis::pilot);
        range.step({.weapon = slot});
        for (int t = 0; t < pilot_gun(slot).equip + 2; ++t)
            range.step({});
        const int mag = range.player().ammo;
        for (int t = 0; t < 70; ++t)
            range.step({.fire = true});
        require(range.player().ammo == mag - 1, "semi-auto holds fire to one shot per pull");
    }
    // Pistol trigger-finger: rapid click/release fires every pull with no artificial cap.
    range.deploy(Chassis::pilot);
    range.step({.weapon = pistolSlot});
    for (int t = 0; t < pilot_gun(pistolSlot).equip + 2; ++t)
        range.step({});
    const int pistolMag = range.player().ammo;
    for (int shot = 0; shot < 5; ++shot) {
        range.step({.fire = true});
        range.step({.fire = false});
    }
    require(range.player().ammo == pistolMag - 5, "pistol trigger-finger has no artificial cap");
    // DMR trigger resistance: fresh click before cooldownTicks does not fire, after does.
    range.deploy(Chassis::pilot);
    range.step({.weapon = 4});
    for (int t = 0; t < pilot_gun(4).equip + 2; ++t)
        range.step({});
    const int dmrMag = range.player().ammo;
    range.step({.fire = true});
    for (int t = 0; t < 10; ++t)
        range.step({.fire = false});
    range.step({.fire = true});
    require(range.player().ammo == dmrMag - 1, "DMR resists rapid re-fire");
    for (int t = 0; t < pilot_gun(4).shot.cooldownTicks; ++t)
        range.step({.fire = false});
    range.step({.fire = true});
    require(range.player().ammo == dmrMag - 2, "DMR fires again after cooldown");
    std::cout << "PASS weapon rebalance, Pistol, semi-auto triggers, and Firing Range checks\n";
    return true;
}
} // namespace bittitan
