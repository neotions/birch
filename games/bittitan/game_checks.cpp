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
    const auto &p = game.player();
    const bool pilot = p.chassis == Chassis::pilot;
    input.yawDelta = std::remainder(p.yaw + p.aimDrift * (pilot ? 1.F : .86F) - worldYaw,
                                    2.F * std::numbers::pi_v<float>);
    input.pitchDelta = pitch - p.pitch - p.aimKick * (pilot ? 1.F : p.recoil_retention());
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
    require(game.phase() == Phase::active && game.kills() == 0 && game.tick() == 0 &&
                !game.player().points && game.defenders().size() == 4,
            "restart failed");
}
void pilot_rack(Arena &arena) {
    Game thrower(arena, Chassis::pilot);
    // The longer arc now crosses the first gate. Aim through its offset opening.
    thrower.step({.yawDelta = .18F, .pitchDelta = .3F, .grenade = true, .grenadeHeld = true});
    for (int t = 1; t < 30; ++t)
        thrower.step({.grenadeHeld = true});
    require(thrower.player().fragFuse == fragFuseTicks - 30, "solo frag cook");
    const auto arc = thrower.grenade_arc();
    require(arc.size() >= 13, "held frag preview");
    const auto origin = thrower.camera().eye;
    for (int t = 0; t < 57; ++t)
        thrower.step({});
    require(thrower.grenade_arc().empty() &&
                std::ranges::any_of(thrower.projectiles(), [&](const auto &shot) {
                    return shot.effect == ShotKind::frag && length(shot.position - arc[12]) < .01F;
                }), "frag followed preview for 52 flight ticks");
    for (int t = 57; t < 60; ++t)
        thrower.step({});
    require(std::ranges::any_of(thrower.projectiles(), [&](const auto &shot) {
                return shot.effect == ShotKind::frag && shot.life == fragFuseTicks - 90 &&
                       length(shot.position - origin) > 48.F &&
                       length(shot.position - origin) < 60.F && !thrower.player().throwTicks;
            }), "solo frag throw range and fuse");
    std::cout << "PASS solo frag cook, release, 48-60 m after one second and recovery\n";
    thrower.restart(Chassis::pilot);
    // Pitch down to hit bare concrete before the Lancer in the center lane.
    thrower.step({.pitchDelta = -.55F, .grenade = true, .grenadeSlot = Loadout::stickySlot});
    const auto stickyArc = thrower.grenade_arc();
    for (int t = 1; t < 75; ++t)
        thrower.step({});
    const auto stuck = [&] {
        return std::ranges::find(thrower.projectiles(), ShotKind::sticky, &Projectile::effect);
    };
    require(stuck() != thrower.projectiles().end() && stuck()->velocity == Vec3{} &&
                !stuck()->target.generation && std::abs(stuck()->position.y - .11F) < .02F,
            "sticky bounced off the foundry floor");
    const auto fixed = stuck()->position;
    require(!stickyArc.empty() && length(stickyArc.back() - fixed) < .01F,
            "sticky preview ended at floor contact");
    for (int t = 0; t < 30; ++t)
        thrower.step({});
    require(stuck() != thrower.projectiles().end() && stuck()->position == fixed,
            "sticky moved after surface contact");
    std::cout << "PASS stationary sticky on the foundry floor\n";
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
        if (i == 5 || i == sideWinderSlot) {
            require(!game.projectiles().empty(), "launcher did not launch");
            const auto &shot = game.projectiles().back();
            require(std::abs(length(shot.velocity) - (i == 5 ? 123.F : 82.F)) < .01F &&
                        std::abs(shot.size - (i == 5 ? .44F : .44F / 3)) < .0001F,
                    "rocket speed and size");
        } else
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
void pilot_cover(Arena &arena) {
    Game game(arena, Chassis::pilot);
    const Vec3 target = course::plates.back() + Vec3{0, 1.2F, 0};
    for (const Vec3 half : {Vec3{.6F, .06F, .06F}, Vec3{.07F, .6F, .07F},
                            Vec3{.6F, .6F, .6F}}) {
        game.start_gauntlet();
        game.step({.weapon = f303bSlot});
        for (int t = 0; t < 60; ++t)
            game.step({.focus = true});
        auto input = aim(game, target);
        input.focus = true;
        game.step(input);
        const auto eye = game.camera().eye;
        const auto barrel = game.muzzle();
        const auto center = barrel + normalized(target - barrel) * 1.5F;
        birch::SolidBox cover(arena.physics(), {center - half, center + half});
        const bool blocked = half.x == .6F && half.y == .6F;
        require(arena.physics().raycast(barrel, target - barrel) &&
                    arena.physics().raycast(eye, target - eye).has_value() == blocked,
                "invalid pilot cover fixture");
        game.step({.focus = true, .fire = true});
        require(game.tracers().at(0).payload.id == WeaponId::f303b, "missing F-303B shot");
        for (int t = 0; t < 6; ++t)
            game.step({.focus = true});
        require(game.score().down.back() != blocked, "pilot shot disagreed with visible cover");
    }
}
void pilot_aim(Arena &arena) {
    Game game(arena, Chassis::pilot);
    const auto equip = [&](int slot, bool gauntlet = true) {
        if (gauntlet)
            game.start_gauntlet();
        else
            game.deploy(Chassis::pilot);
        game.step({.pitchDelta = .55F, .weapon = slot});
        for (int t = 0; t < 60; ++t)
            game.step({.focus = true});
        require(game.player().pilot_ads() == 1.F && game.player().selected == slot,
                "pilot aim fixture did not seat the optic");
    };
    // Sample the etched point on the submitted mesh, including the middle of the bolt
    // stroke. Testing for any foreground vertex near center misses a wandering optic.
    const auto dotError = [&](int width, int height) {
        auto view = game.camera();
        birch::DrawList scene, alpha, ui, weapon;
        draw_game(game, view, scene, alpha, ui, weapon, width, height);
        float left = float(width), top = float(height), right = 0, bottom = 0;
        for (const auto &v : weapon.vertices) {
            if (v.color != Color{1.F, .29F, .12F, 1.F})
                continue;
            left = std::min(left, v.position.x);
            right = std::max(right, v.position.x);
            top = std::min(top, v.position.y);
            bottom = std::max(bottom, v.position.y);
        }
        require(left < right && top < bottom, "missing sniper dot during bolt cycle");
        return .5F * std::hypot(left + right - width, top + bottom - height);
    };
    float worstDot = 0.F;
    for (float fov : {55.F, 73.F, 100.F}) {
        game.viewFov = fov;
        equip(2);
        for (int t = 0; t <= pilot_gun(2).shot.cooldownTicks; ++t) {
            game.step({.focus = true, .fire = t == 0});
            require(game.sounds().primary == (t == 0), "sniper did not cycle exactly once");
            worstDot = std::max(worstDot, dotError(1920, 1080));
            if (t == pilot_gun(2).shot.cooldownTicks / 2)
                worstDot = std::max(worstDot, dotError(801, 601));
        }
    }
    game.viewFov = 73.F;
    equip(2, false);
    game.step({.focus = true, .grenade = true});
    game.step({.focus = true});
    require(game.player().throwTicks && !game.player().can_focus() && dotError(1920, 1080) <= .5F,
            "scope shifted before the grenade crosshair took over");

    equip(pistolSlot);
    const auto baseline = game.camera().axes().forward;
    for (int t = 0; t < 9; ++t)
        game.step({.focus = true, .fire = t % 2 == 0});
    const auto &p = game.player();
    require(p.ammo == game.magazine() - 5 && p.aimKick > 0 && p.aimDrift != 0,
            "rapid pistol taps must generate recoil on both axes");
    const Input pull{.yawDelta = p.aimDrift, .pitchDelta = -p.aimKick, .focus = true};
    const float previewError = length(game.camera(pull).axes().forward - baseline);
    game.step(pull);
    require(p.aimKick == 0 && p.aimDrift == 0, "compensated recoil still pending");
    for (int t = 0; t < 60; ++t)
        game.step({.focus = true});
    const float returnError = length(game.camera().axes().forward - baseline);

    // Recover only the uncorrected half. Travel beyond that remainder is deliberate
    // player input and must survive the rest of the recovery.
    game.step({.focus = true, .fire = true});
    const float kick = p.aimKick, drift = p.aimDrift;
    require(kick > 0 && drift < 0, "sixth pistol tap should kick to the other side");
    const float yaw = p.yaw, pitch = p.pitch;
    game.step({.yawDelta = drift * .5F, .pitchDelta = -kick * .5F, .focus = true});
    require(std::abs(p.aimKick - kick * .5F * p.recoil_retention()) < 1.e-6F &&
                std::abs(p.aimDrift - drift * .5F * .86F) < 1.e-6F && p.pitch == pitch &&
                p.yaw == yaw,
            "partial correction changed resting aim");
    game.step({.yawDelta = p.aimDrift - .03F, .pitchDelta = -p.aimKick - .02F, .focus = true});
    for (int t = 0; t < 30; ++t)
        game.step({.focus = true});
    require(std::abs(p.pitch - pitch + .02F) < 1.e-6F && std::abs(p.yaw - yaw - .03F) < 1.e-6F,
            "lost excess recoil correction");

    // Use a clear sky to isolate convergence from cover and drop. Check both a
    // stationary burst and continuous fire while reversing horizontal tracking.
    const auto launchError = [&](int slot, int rounds) {
        equip(slot);
        float worst = 0.F;
        int shots = 0;
        const int last = pilot_gun(slot).shot_tick(rounds - 1);
        for (int t = 0; t <= last; ++t) {
            Input input{.focus = true, .fire = t == 0 || slot == 0};
            if (slot == 0) {
                input.yawDelta = t < last / 2 ? .008F : -.008F;
                input.pitchDelta = -.001F;
            }
            const auto view = game.camera(input);
            game.step(input);
            if (!game.sounds().primary)
                continue;
            ++shots;
            require(!game.tracers().empty(), "missing launch on accepted shot");
            const auto &shot = game.tracers().back();
            require(shot.age == 0 && shot.payload.id == pilot_gun(slot).shot.id,
                    "expected this tick's pilot round");
            require(length(shot.from - view.eye) < .0001F, "pilot shot started off sight");
            const auto expected = view.axes().forward;
            worst = std::max(worst, length(normalized(shot.to - shot.from) - expected));
        }
        require(shots == rounds, "unexpected shot count during tracking");
        return worst;
    };
    const float worstBurst = launchError(f303bSlot, 3);
    const float worstAuto = launchError(0, 12);
    require(worstDot <= .5F, "seated scope wandered during bolt cycle");
    require(previewError < .0001F, "pilot look not previewed between ticks");
    require(returnError < .0001F, "recovery repeated manual recoil compensation");
    require(worstBurst < .0001F && worstAuto < .0001F, "round left the pre-kick sight line");
    std::cout << "PASS pilot aim: sniper dot " << worstDot << " px, direction errors (preview "
              << previewError << ", compensated rest " << returnError << ", burst " << worstBurst
              << ", automatic " << worstAuto << ")\n";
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
            require(camera.spotlight && camera.spotlight->light.position == game.muzzle() &&
                        dot(camera.spotlight->direction, camera.axes().forward) > .99F &&
                        camera.spotlight->outerCos > .85F && camera.spotlight->light.radius >= 8.F &&
                        flare != focused,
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
        require(camera.spotlight && camera.spotlight->light.position == game.muzzle() &&
                    dot(camera.spotlight->direction, camera.axes().forward) > .97F &&
                    game.player().muzzleFlash &&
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
    {
        Game game(arena, Chassis::pilot);
        const auto &titan = game.defenders().at(2);
        auto latch = aim(game, target_point(titan));
        latch.grapple = true;
        game.step(latch);
        require(game.player().hook.active && game.player().hook.titan == titan.id,
                "grapple missed AI Lancer");
        game.step({.grapple = true});
        require(!game.player().hook.active && game.player().hook.charges() == 1,
                "manual Titan release");
    }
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
        if (slot == 5 || slot == sideWinderSlot) {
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
    std::cout << "PASS Lancer blocks pilot bullets, takes rocket and instant beam damage\n";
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
    if (!target && game.defenders().empty())
        return {};
    Vec3 goal{};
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
        const auto next = arena.next_waypoint(p.feet, goal);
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
void check_basin(birch::Renderer &renderer, const std::filesystem::path &out) {
    BasinHost host("127.0.0.1", 0, HarborTime::cycle);
    const auto &population = host.world().defenders();
    require(population.size() == 38 &&
                std::ranges::count(population, Unit::rifleman, &Defender::unit) == 19,
            "Basin population");
    for (const auto &d : population) {
        auto at = d.feet + Vec3{0, d.radius + .8F, 0};
        require(
            host.world().mission().inside(d.feet, d.radius) &&
                !host.world().mission().physics().sweep_sphere(at, at + Vec3{0, .01F, 0}, d.radius),
            ("blocked outpost spawn at " + std::to_string(at.x) + "," + std::to_string(at.y) + "," +
             std::to_string(at.z))
                .c_str());
    }
    Arena arena(Arena::Layout::roam);
    upload_arena(renderer, arena);
    std::filesystem::create_directories(out);
    auto capture = [&](const Game &perspective, const char *file, bool selecting = false,
                       bool calling = false) {
        auto camera = perspective.camera();
        birch::DrawList scene, alpha, ui, fg;
        draw_game(perspective, camera, scene, alpha, ui, fg, renderer.width(), renderer.height(),
                  selecting, Prompts{.calling = calling});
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
        require(dedicated.name_in_use("CLOUD pilot") && !dedicated.name_in_use("Cloud"),
                "a pending ticket holds exactly its pilot name");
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
        require(dedicated.online() == 2 && dedicated.name_in_use("cloud pilot") &&
                    dedicated.name_in_use("FINCH") && !dedicated.issue_ticket(1, "Duplicate") &&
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

    }
    require(arena.downtown() && !arena.domination() && host.world().mission().roam() &&
                !host.world().domination(),
            "City Roam selected match rules");
    for (float x : {-184.F, -100.F, 0.F, 122.F})
        for (float z : {0.F, 70.F, -72.F}) {
            const auto a = arena.physics().raycast({x, 400, z}, {0, -600, 0});
            const auto b = host.world().mission().physics().raycast({x, 400, z}, {0, -600, 0});
            require(a && b && std::abs(a->position.y - b->position.y) < .01F,
                    "host and client Downtown collision");
        }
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
    capture(view, "roster.bmp", true);
    auto advance = [&](int frames) {
        for (int i = 0; i < frames; ++i)
            step();
    };
    auto choose = [&](Chassis type, bool drop = false) {
        Input order{};
        order.callDrop = drop;
        first.send(order, int(type));
        advance(6);
    };
    for (auto type : deploymentOrder) {
        choose(type);
        require(view.player().chassis == type && view.player().armor > 0, "instant deployment");
    }
    require(view.player().chassis == Chassis::pilot, "roam picker order");
    capture(view, "call-menu.bmp", true, true);
    const int rifleAmmo = view.player().ammo;
    first.send({.weapon = sideWinderSlot});
    advance(30);
    require(view.player().clips[0] == rifleAmmo, "stowed rifle magazine on client");
    require(view.player().selected == sideWinderSlot &&
                std::ranges::any_of(clients[1]->view.allies(),
                                    [](const auto &other) {
                                        return other.second.chassis == Chassis::pilot &&
                                               other.second.selected == sideWinderSlot;
                                    }),
            "remote Side Winder");
    capture(view, "side-winder.bmp");
    first.send({.weapon = xm64Slot});
    advance(18);
    require(view.player().selected == xm64Slot && view.player().ammo == 30 &&
                std::ranges::any_of(clients[1]->view.allies(), [](const auto &other) {
                    return other.second.chassis == Chassis::pilot && other.second.selected == xm64Slot;
                }),
            "remote XM64 Compact");
    capture(view, "xm64.bmp");
    first.send({.weapon = model2097Slot});
    advance(26);
    require(view.player().selected == model2097Slot && view.player().ammo == 6 &&
                std::ranges::any_of(clients[1]->view.allies(),
                                    [](const auto &other) {
                                        return other.second.chassis == Chassis::pilot &&
                                               other.second.selected == model2097Slot;
                                    }),
            "remote Model 2097");
    first.send({.fire = true});
    advance(4);
    first.send({});
    advance(18);
    require(view.player().ammo == 5 && view.player().cooldown[0] > 0,
            "Model 2097 pump cycle missing on owner");
    capture(view, "model2097-pump.bmp");
    advance(30);
    require(!view.player().cooldown[0], "Model 2097 pump did not finish on owner");
    first.send({.weapon = f303bSlot});
    advance(22);
    require(view.player().selected == f303bSlot && view.player().ammo == 30 &&
                std::ranges::any_of(clients[1]->view.allies(),
                                    [](const auto &other) {
                                        return other.second.chassis == Chassis::pilot &&
                                               other.second.selected == f303bSlot;
                                    }),
            "remote F-303B");
    first.send({.fire = true});
    advance(1);
    first.send({});
    advance(12);
    require(view.player().ammo == 27 && view.player().cooldown[0] > 0,
            "F-303B three-round burst did not complete on owner");
    capture(view, "f303b.bmp");
    advance(20);
    require(!view.player().cooldown[0], "F-303B burst cooldown did not finish on owner");
    first.send({.pitchDelta = -.16F});
    advance(4);
    auto landing = view.drop_site(Chassis::light, view.player());
    require(bool(landing), "clear deployment lane at city spawn");
    int local = view.match().local;
    auto pending = [&]() { return view.match().roster[local].drop; };
    choose(Chassis::light, true);
    require(pending() > 0 && view.player().chassis == Chassis::pilot, "City Roam drop");
    choose(Chassis::heavy, true);
    require(pending() > 0 && view.match().roster[local].vehicle == Chassis::heavy,
            "replace pending");
    capture(view, "call-in.bmp");
    for (int i = 0; i < 162 && pending(); ++i)
        step();
    require(!pending(), "City Roam drop timed out");
    auto parked = [&]() {
        return std::ranges::count_if(view.allies(), [](const auto &entry) {
            return entry.second.parked && entry.second.dome;
        });
    };
    require(parked() == 1 && view.allies().size() == 5, "one protected parked walker");
    advance(12);
    capture(view, "dome.bmp");
    // Step back and look up to frame the complete field in the pilot camera.
    first.send({.forward = -1.F, .pitchDelta = .29F});
    for (int t = 0; t < 78; ++t) {
        if (t % 6 == 5)
            first.send({.forward = -1.F});
        step();
    }
    first.send({});
    advance(12);
    capture(view, "drop-shield.bmp");
    first.send({.pitchDelta = -.29F});
    advance(4);
    auto score = view.player().points;
    choose(Chassis::medium, true);
    require(pending() && !parked() && view.player().points == score,
            "replace landed without reward");
    clients.back().reset();
    advance(30);
    require(view.allies().size() == 3, "ghost seat");
    join(clients.back());
    advance(6);
    require(view.allies().size() == 4 && clients.back()->view.harborTime == HarborTime::cycle,
            "late join");
    const auto &arriving = clients.back()->view.match().roster[local];
    require(arriving.drop && arriving.vehicle == Chassis::medium &&
                lengthSquared(arriving.landing - view.match().roster[local].landing) < .01F,
            "new client must see a drop already in flight");
    choose(Chassis::pilot);
    require(!pending() && !parked() && view.player().points == score &&
                !clients.back()->view.match().roster[local].drop,
            "instant switch clears deployment for all clients");
    std::cout
        << "PASS five City Roam clients, all chassis, drop replacement, late join and clocks\n";
    for (auto &client : clients)
        client.reset();
    advance(30);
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
    require(length(stopped-start)>.1F, "remote move invisible");
    until([&] { return watching.view.tick() > joined + 65; });
    require(length(stopped - watching.view.allies().begin()->second.feet) < .02F,
            "stale input kept moving");
    std::cout<<"PASS real-time City Roam worker and input expiry"
              << std::endl;
}
#endif
#include "titan_checks.inc"
static void check_superflat() {
    Arena arena(Arena::Layout::superflat);
    Game game(arena);
    require(game.superflat() && !game.basin() && !game.gauntlet() && !game.domination() &&
                !game.firing_range() && game.player().chassis == Chassis::pilot,
            "Roam must start as a solo pilot");
    const auto &mesh = arena.geometry().vertices;
    require(!mesh.empty() && std::ranges::all_of(mesh, [](const auto &v) { return v.position.y == 0; }),
            "Roam terrain must be level");
    for (float x : {-650.F, 0.F, 650.F})
        for (float z : {-650.F, 0.F, 650.F}) {
            const auto ground = arena.physics().raycast({x, 5, z}, {0, -10, 0});
            require(ground && std::abs(ground->fraction - .5F) < .001F,
                    "Roam ground and collision must agree");
        }
    for (int tick = 0; tick < 60; ++tick)
        game.step({});
    const Vec3 start = game.player().feet;
    float peak = start.y;
    for (int tick = 0; tick < 600; ++tick) {
        game.step({.forward = 1, .jump = tick == 10, .sprint = true});
        peak = std::max(peak, game.player().feet.y);
    }
    require(peak > start.y + .5F && std::abs(game.player().feet.y - start.y) < .1F &&
                birch::length(game.player().feet - start) > 50.F && game.defenders().empty() &&
                game.phase() == Phase::active && game.score().started < 0,
            "Roam traversal, jump, landing and free play");
    game.step({.restart = true});
    require(game.player().chassis == Chassis::pilot && game.tick() == 0,
            "Roam restart must return to pilot spawn");
    std::cout << "PASS solo superflat Roam collision, movement, jump, landing and restart\n";
}

bool run_game_checks() {
    check_superflat();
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
    pilot_cover(arena);
    pilot_aim(arena);
    pilot_feedback(arena);
    titan_armor_checks(arena);
    motion(arena);
    pilot_chain(arena);
    lurch_checks(arena);
    kestrel_checks(arena);
    flight_checks(arena);
    ai_checks(arena);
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
    require(approx(pilot_weapon_damage(WeaponId::dmr, 60.F, 100.F), 60.F) &&
                approx(pilot_weapon_damage(WeaponId::dmr, 60.F, 100.1F), 33.4F),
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
    const auto &compact = pilot_gun(xm64Slot).shot;
    require(compact.id == WeaponId::xm64Compact && weapon_name(compact.id) == "XM64 Compact" &&
                compact.name == weapon_name(compact.id) && PilotClass{xm64Slot, 5}.valid() &&
                !PilotClass{0, xm64Slot}.valid(),
            "XM64 Compact primary registration");
    for (const auto [meters, damage] : {std::pair{18.F, 25.F}, {18.1F, 20.F}, {45.F, 20.F},
                                        {45.1F, 14.3F}, {120.F, 14.3F}})
        require(approx(pilot_weapon_damage(compact.id, compact.damage, meters), damage),
                "XM64 Compact damage bands");
    const auto &buckshot = pilot_gun(model2097Slot).shot;
    for (const auto [meters, damage] : {std::pair{15.F, 180.F},
                                        {15.01F, 135.F},
                                        {25.F, 135.F},
                                        {25.01F, 90.F},
                                        {35.F, 90.F},
                                        {35.01F, 45.F},
                                        {50.F, 45.F},
                                        {50.01F, 0.F}})
        require(approx(pilot_weapon_damage(buckshot.id, buckshot.damage, meters), damage),
                "Model 2097 damage bands");
    const auto &burstRail = pilot_gun(f303bSlot).shot;
    require(burstRail.id == WeaponId::f303b && weapon_name(burstRail.id) == "F-303B" &&
                burstRail.name == weapon_name(burstRail.id) && PilotClass{f303bSlot, 5}.valid() &&
                !PilotClass{0, f303bSlot}.valid(),
            "F-303B primary registration");
    for (const auto [meters, damage] :
         {std::pair{10.F, 34.F}, {45.F, 34.F}, {45.1F, 25.F}, {120.F, 25.F}})
        require(approx(pilot_weapon_damage(burstRail.id, burstRail.damage, meters), damage),
                "F-303B damage bands");

    Arena rangeArena(Arena::Layout::range);
    Game range(rangeArena, Chassis::pilot);
    require(range.firing_range() && !range.basin() && range.open_airspace(), "firing range flags");
    range.step({.weapon = 2});
    while (range.player().equipTicks)
        range.step({});
    const Input upward{.pitchDelta = 2.F, .fire = true};
    const auto sky = range.camera(upward).axes().forward;
    range.step(upward);
    require(range.sounds().primary && sky.y > .99F && sky.z < 0 &&
                range.camera().axes().forward.z < 0 && range.player().aimKick == 0,
            "range pitch preview or sniper kick crossed vertical");
    range.deploy(Chassis::pilot);
    // Verify all chassis and the 20 m infantry targets stay stationary and non-firing.
    std::array<bool, deploymentCount> seenChassis{};
    int gruntTargets = 0, pilotTargets = 0;
    std::map<std::uint64_t, Vec3> initialPositions;
    for (const auto &[id, target] : range.allies()) {
        seenChassis[static_cast<size_t>(target.chassis)] = true;
        initialPositions[id] = target.feet;
        if (target.chassis == Chassis::pilot) {
            if (target.callsign == "Rail" || target.callsign == "Practice")
                continue;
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
    for (int t = 0; t < 150; ++t)
        range.step({});
    require(range.player().armor == 100.F, "firing range targets never fire at player");
    for (const auto &[id, target] : range.allies())
        if (target.callsign == "Rail")
            require(lengthSquared(target.feet - initialPositions[id]) > .01F, "rail travels");
        else
            require(lengthSquared(target.feet - initialPositions[id]) < 1.e-6F,
                    "firing range targets never move");
    // Deploy into every Titan chassis in Firing Range and confirm it works.
    for (auto chassis :
         {Chassis::light, Chassis::medium, Chassis::heavy, Chassis::lynx, Chassis::ares,
          Chassis::ion, Chassis::viper, Chassis::aircraft, Chassis::goliath, Chassis::pilot}) {
        range.deploy(chassis);
        range.step({});
        require(range.player().chassis == chassis && range.player().armor > 0.F,
                "firing range deploy every chassis");
    }
    // Approach the actual consoles through the open atrium aisle.
    Game visitor(rangeArena, Chassis::pilot);
    auto walk = [&](float x, float z) {
        for (int tick = 0; tick < 900; ++tick) {
            Vec3 delta = Vec3{x, 0, z} - visitor.player().feet;
            float d = std::hypot(delta.x, delta.z);
            if (d < .22F)
                break;
            visitor.step({.forward = -delta.z / d, .right = -delta.x / d});
        }
        for (int tick = 0; tick < 15; ++tick)
            visitor.step({});
        if (lengthSquared(visitor.player().feet - Vec3{x, 0, z}) >= 1.F)
            std::cerr << "Walk to " << x << ", " << z << " stopped at " << visitor.player().feet.x
                      << ", " << visitor.player().feet.z << '\n';
        require(lengthSquared(visitor.player().feet - Vec3{x, 0, z}) < 1.F,
                "walk from atrium to range controls");
    };
    walk(0, 9);
    walk(-39.4F, 9);
    walk(-39.4F, 4.4F);
    visitor.step({.interact = true});
    const auto rail = visitor.targets().back().actor;
    const float paused = visitor.allies().at(rail).feet.x;
    for (int tick = 0; tick < 30; ++tick)
        visitor.step({.interact = true});
    require(!visitor.rail_running() && visitor.active_lane() == campus::Lane::traverse &&
                visitor.allies().at(rail).feet.x == paused,
            "held motion switch toggles once");
    // Shoot the paused carriage at its actual position, then change lanes without firing.
    visitor.step({.weapon = pistolSlot});
    while (visitor.player().equipTicks)
        visitor.step({});
    const auto moving = std::ranges::find_if(visitor.targets(), [](const auto &target) {
        return target.lane == campus::Lane::traverse;
    });
    const auto movingId = moving->actor;
    const Vec3 delta = visitor.allies().at(movingId).feet + Vec3{0, 1.F, 0} - visitor.camera().eye;
    visitor.step({.yawDelta = -std::atan2(delta.x, -delta.z),
                  .pitchDelta = std::atan2(delta.y, std::hypot(delta.x, delta.z))});
    visitor.step({.fire = true});
    for (int tick = 0; tick < 10 && !moving->flash; ++tick)
        visitor.step({});
    require(moving->flash && visitor.allies().at(movingId).armor < 100.F,
            "shot lights rail target");
    visitor.step({.yawDelta = visitor.player().yaw, .pitchDelta = -visitor.player().pitch});
    visitor.step({.interact = true});
    require(visitor.rail_running(), "second press resumes motion");
    walk(-39, 9);
    walk(-24, 9);
    walk(-24, 4.4F);
    visitor.step({.interact = true});
    require(visitor.active_lane() == campus::Lane::fixed, "station selects its own lane");
    walk(-24, 9);
    walk(10, 9);
    walk(10, 15.4F);
    walk(17, 15.4F);
    visitor.step({.interact = true});
    require(visitor.player().chassis == Chassis::light &&
                lengthSquared(visitor.player().feet - campus::pad) < 1.F,
            "hangar deploys on apron");
    require(visitor.allies().at(movingId).armor < 100.F, "deployment preserves other lane damage");
    visitor.restart(Chassis::pilot);
    require(visitor.active_lane() == campus::Lane::none && visitor.rail_running() &&
                visitor.allies().at(movingId).armor == 100.F,
            "a new range visit restores all lanes");
    // Run both sides of the demolition drill via the normal movement and hold inputs.
    walk(0, 15);
    walk(-5.5F, 15);
    const auto &bomb = visitor.bomb_drill();
    const auto hold = [&](int ticks) {
        for (int i = 0; i < ticks; ++i)
            visitor.step({.interact = true});
    };
    const auto magazineBeforePlant = visitor.player().ammo;
    for (int i = 0; i < bomb.plantTicks - 1; ++i)
        visitor.step({.fire = true, .interact = true});
    require(bomb.lift == bomb.raiseTicks && !bomb.disarming &&
                visitor.player().ammo == magazineBeforePlant, "plant controller occupies both hands");
    visitor.step({});
    require(!bomb.hold && !bomb.fuse, "release cancels an incomplete plant");
    hold(bomb.plantTicks);
    require(bomb.fuse == bomb.fuseTicks, "completed plant starts a full fuse");
    hold(bomb.defuseTicks);
    require(!bomb.hold && bomb.fuse > 0, "plant cannot automatically defuse itself");
    visitor.step({});
    hold(60);
    require(bomb.disarming && bomb.displayTicks == 60, "defuse controller tracks hold");
    visitor.step({});
    require(!bomb.hold && bomb.fuse > 0, "aborted defuse leaves the fuse running");
    hold(bomb.defuseTicks);
    require(bomb.defused && !bomb.fuse && bomb.cooldown && !visitor.sounds().blast,
            "solo defuse prevents the blast");
    for (int i = 0; i < bomb.resetTicks; ++i)
        visitor.step({});
    hold(bomb.plantTicks);
    walk(0, 15);
    walk(0, 33);
    require(bomb.fuse > 1 && !bomb.lift, "leaving stows the controller but keeps the charge armed");
    for (int i = 0; i < bomb.fuseTicks && bomb.fuse > 1; ++i)
        visitor.step({});
    require(bomb.fuse == 1 && !visitor.sounds().blast, "demolition charge blew early or stalled");
    visitor.step({});
    require(bomb.cooldown && !bomb.defused && visitor.sounds().blast &&
                visitor.player().armor == 100.F && !visitor.bursts().empty() &&
                visitor.bursts().back().radius == bomb.radius, "bomb detonates at zero with safe escape");
    visitor.restart(Chassis::pilot);
    walk(0, 15);
    walk(-5.5F, 15);
    hold(bomb.plantTicks);
    for (int i = 0; i < bomb.fuseTicks - bomb.defuseTicks; ++i)
        visitor.step({});
    hold(bomb.defuseTicks);
    require(!bomb.defused && visitor.player().armor <= 0 && visitor.sounds().blast,
            "defuse at zero is too late to survive the blast");
    visitor.restart(Chassis::pilot);
    require(!bomb.fuse && !bomb.cooldown && visitor.tanks().size() == 1, "range drill restart");
    walk(0, 9);
    walk(-67, 9);
    const auto aimTank = visitor.tanks().front().site.pos - visitor.camera().eye;
    visitor.step({.yawDelta = visitor.player().yaw - std::atan2(aimTank.x, -aimTank.z),
                  .pitchDelta = std::atan2(aimTank.y, std::hypot(aimTank.x, aimTank.z)) -
                                visitor.player().pitch});
    for (int i = 0; i < 60 && visitor.tanks().front().hp == assault::Tank::health; ++i)
        visitor.step({.fire = true});
    require(visitor.tanks().front().hp < assault::Tank::health, "pilot rounds hit the range vessel");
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

    require(range.active_lane() == campus::Lane::fixed, "confirmed shot selects fixed lane");
    range.deploy(Chassis::pilot);
    require(range.allies().at(200).armor == 100.F, "deployment refreshes active target");
    range.step({.weapon = sideWinderSlot});
    while (range.player().equipTicks)
        range.step({});
    for (int t = 0; t <= 290; ++t) {
        range.step({.fire = true});
        require(range.sounds().primary == (t % 10 == 0), "Side Winder firing interval");
    }
    require(!range.player().ammo && range.player().reloadTicks, "Side Winder magazine");
    int validKits = 0;
    for (int code = -1; code <= PilotClass::limit; ++code) {
        const auto kit = PilotClass::unpack(code);
        if (!kit.valid())
            continue;
        ++validKits;
        const int legacy = code % 3840;
        const bool sticky = legacy >= 2880;
        require(kit.packed() == code && kit.sidearm == (code >= 3840 ? magnumSlot : pistolSlot) &&
                    int(kit.hero) == (sticky ? (legacy - 2880) / 160 : legacy / 480) &&
                    kit.ordnance == (sticky ? Loadout::stickySlot : code % 480 / 160),
                "pilot loadout encoding");
    }
    require(validKits == 1920, "hero loadout count");
    std::cout << "PASS 30 Side Winder rockets at 6 per second and all pilot loadouts\n";
    range.deploy(Chassis::pilot);
    range.step({.weapon = heavyARSlot});
    while (range.player().equipTicks)
        range.step({});
    int heavyShots = 0;
    for (int t = 0; t <= pilot_gun(heavyARSlot).shot_tick(23); ++t) {
        range.step({.fire = true});
        if (range.sounds().primary) {
            require(t == std::lround(heavyShots * 3600.0 / 500.0), "Heavy AR shot timing");
            ++heavyShots;
        }
    }
    require(heavyShots == 24 && !range.player().ammo && range.player().reloadTicks == 92,
            "Heavy AR magazine or reload");
    std::cout << "PASS Heavy AR 500 RPM, 24 rounds and 92-tick reload\n";

    range.deploy(Chassis::pilot);
    range.step({.weapon = xm64Slot});
    while (range.player().equipTicks)
        range.step({});
    int compactShots = 0;
    for (int t = 0; t <= 139; ++t) {
        range.step({.fire = true});
        if (range.sounds().primary) {
            require(t == std::lround(compactShots * 3600.0 / 750.0), "XM64 Compact shot timing");
            ++compactShots;
        }
    }
    require(compactShots == 30 && !range.player().ammo && range.player().reloadTicks == 72,
            "XM64 Compact magazine or reload");
    std::cout << "PASS XM64 Compact 750 RPM, 30 rounds and 72-tick reload\n";

    range.deploy(Chassis::pilot);
    range.step({.weapon = model2097Slot});
    while (range.player().equipTicks)
        range.step({});
    const auto &pump = range.player().infantry_gun();
    require(pump.shot.id == WeaponId::model2097 && weapon_name(pump.shot.id) == "Model 2097" &&
                pump.shot.kind == ShotKind::scatter && pump.magazine == 6 &&
                PilotClass{model2097Slot, 5}.valid() && !PilotClass{0, model2097Slot}.valid(),
            "Model 2097 pilot primary registration");
    for (int t = 0; t <= 5 * 48; ++t) {
        range.step({.fire = t % 2 == 0});
        require(range.sounds().primary == (t % 48 == 0), "Model 2097 pump lockout");
        if (range.sounds().primary)
            require(range.tracers().size() == 18 && range.player().ammo == 5 - t / 48,
                    "Model 2097 pellet count or shell consumption");
    }
    require(!range.player().ammo && range.player().reloadTicks == 144, "Model 2097 empty reload");

    // F-303B: 3-round burst at 900 RPM (0, +4, +8 ticks), 16-tick delay, 5-tick click buffer,
    // straight railgun trajectory, and 30-round magazine (10 bursts).
    range.deploy(Chassis::pilot);
    range.step({.weapon = f303bSlot});
    while (range.player().equipTicks)
        range.step({});
    // Single tap fires exactly 3 rounds at ticks 0, 4, 8 and waits 16 ticks before ready at 24.
    int burstShots = 0;
    for (int t = 0; t <= 24; ++t) {
        range.step({.fire = t == 0 || t == 20}); // Second tap buffered 4 ticks early -> fires at 24.
        if (range.sounds().primary) {
            require(t == 0 || t == 4 || t == 8 || t == 24, "F-303B burst or buffered start timing");
            ++burstShots;
        }
    }
    require(burstShots == 4 && range.player().ammo == 26 && range.player().burstRemaining == 2,
            "F-303B burst count or buffered second burst");
    // Reload mid-burst cleanly cancels the remaining rounds of the active burst.
    range.step({.reload = true});
    require(range.player().reloadTicks == 84 && !range.player().burstRemaining,
            "F-303B mid-burst reload cancellation");
    for (int t = 0; t < 84; ++t)
        range.step({});
    require(range.player().ammo == 30 && !range.player().reloadTicks, "F-303B reload completion");
    // Drain all 10 bursts across a full 30-round magazine.
    int totalRailShots = 0;
    for (int t = 0; t <= pilot_gun(f303bSlot).shot_tick(29); ++t) {
        range.step({.fire = t % 24 == 0});
        if (range.sounds().primary) {
            require(t == pilot_gun(f303bSlot).shot_tick(totalRailShots), "F-303B full-mag timing");
            ++totalRailShots;
        }
    }
    require(totalRailShots == 30 && !range.player().ammo && range.player().reloadTicks == 84,
            "F-303B 30-round magazine or auto-reload");
    std::cout << "PASS F-303B 3-round burst railgun (900 RPM burst, 30 rounds, 84-tick reload)\n";
    std::cout << "PASS Model 2097 48-tick pump, 6 shells and 18 pellets per shot\n";

    // Semi-auto trigger checks: Pistol (no trigger-finger limit), Rail DMR (buffered), Sniper.
    for (int slot : {pistolSlot, magnumSlot, 4, 2, model2097Slot}) {
        range.deploy(Chassis::pilot);
        range.step({.weapon = slot});
        for (int t = 0; t < pilot_gun(slot).equip + 2; ++t)
            range.step({});
        const int mag = range.player().ammo;
        for (int t = 0; t < 70; ++t)
            range.step({.fire = true});
        require(range.player().ammo == mag - 1, "semi-auto holds fire to one shot per pull");
    }
    const auto &magnum = pilot_gun(magnumSlot);
    require(magnum.shot.id == WeaponId::magnum && weapon_name(magnum.shot.id) == magnum.shot.name &&
                !PilotClass{magnumSlot, 5}.valid() && !PilotClass{0, magnumSlot}.valid(),
            "M6 is a sidearm only");
    for (auto [distance, damage] :
         {std::pair{24.F, 55.F}, {24.1F, 38.F}, {60.F, 38.F}, {60.1F, 25.F}})
        require(approx(pilot_weapon_damage(magnum.shot.id, magnum.shot.damage, distance), damage),
                "M6 damage bands");
    range.deploy(Chassis::pilot);
    range.step({.weapon = magnumSlot});
    while (range.player().equipTicks)
        range.step({});
    for (int t = 0; t <= 110; ++t) {
        range.step({.fire = t == 0 || t % 22 == 16 || t % 22 == 18});
        require(range.sounds().primary == (t % 22 == 0), "M6 trigger buffer or cycle timing");
        if (t == 0)
            require(!range.player().aimDrift && range.player().aimKick > .075F &&
                        range.tracers().front().drop > 0 && !range.tracers().front().long_trail(),
                    "M6 vertical kick and ballistic tracer");
        if (t == 21)
            require(range.player().aimKick < .001F, "M6 recovery before next round");
    }
    require(!range.player().ammo && range.player().reloadTicks == 102, "empty M6 cylinder");
    for (int t = 0; t < 102; ++t)
        range.step({});
    require(range.player().ammo == 6, "M6 reload");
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
    range.deploy(Chassis::pilot);
    range.step({.weapon = railDmrSlot});
    while (range.player().equipTicks)
        range.step({});
    const int dmrMag = range.player().ammo;
    for (int t = 0; t <= 60; ++t) {
        // Too early, exactly five ticks early, then two ticks early and held.
        range.step({.fire = t == 0 || t == 8 || t == 13 || t >= 34});
        const bool shot = t == 0 || t == 18 || t == 36;
        require(range.sounds().primary == shot, "Rail DMR buffered cadence");
        if (shot)
            require(range.player().aimKick > .07F && std::abs(range.player().aimDrift) < .001F,
                    "Rail DMR vertical recoil");
    }
    require(range.player().ammo == dmrMag - 3 && range.player().aimKick < .001F,
            "Rail DMR held trigger or recovery");
    std::cout << "PASS Rail DMR buffered clicks at 200 RPM, no held repeat and full recovery\n";
    std::cout << "PASS weapon rebalance, Pistol, semi-auto triggers, and Firing Range checks\n";
    return true;
}
#include "breakers_checks.inc"
} // namespace bittitan
