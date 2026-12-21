#include "birch/content.hpp"
#include "control_replay.hpp"
#include "capture.hpp"
#include "record_store.hpp"
#include "traversal_checks.hpp"
#include "visuals.hpp"
#include <iostream>
#include <stdexcept>

namespace bittitan {
void ControlReplay::check_grips(bool training) {
    if (evidence.empty() || film)
        return;
    const auto advance = [&](int n) {
        while (n-- > 0)
            tick();
    };
    for (int slot = 0; slot < pilotSlots; ++slot) {
        if (training) {
            tap(SDL_SCANCODE_G);
            tick();
        } else
            deploy(SDL_SCANCODE_5);
        const std::string prefix = std::string(training ? "gauntlet" : "range") + "-grip-" +
                                   std::to_string(slot + 1) + "-";
        tap(pilotSlotKeys[(slot + 1) % pilotSlots]);
        advance(48);
        tap(pilotSlotKeys[slot]);
        tick();
        const int equip = pilot_gun(slot).equip;
        advance(equip / 4);
        snap(prefix + "stow");
        advance(equip / 2);
        snap(prefix + "draw");
        advance(equip);
        snap(prefix + "idle");
        sendButton(SDL_BUTTON_RIGHT, true);
        advance(4);
        snap(prefix + "aiming");
        advance(30);
        snap(prefix + "aimed");
        sendButton(SDL_BUTTON_LEFT, true);
        if (slot == chargeRifleSlot) {
            advance(chargeTicks - 1);
            snap(prefix + "charging");
        }
        tick();
        sendButton(SDL_BUTTON_LEFT, false);
        if (slot == 6) {
            expect(!game.sounds().primary, "Sparrow requires a lock");
            snap(prefix + "unlocked");
            sendButton(SDL_BUTTON_RIGHT, false);
            tick();
            continue;
        }
        expect(game.sounds().primary, "grip check dry shot");
        snap(prefix + "kick");
        float strongest = 0;
        for (int sample = 0; sample < 8; ++sample) {
            const float shoulder = game.player().kick.phase();
            if (shoulder > strongest) {
                strongest = shoulder;
                snap(prefix + "shoulder");
            }
            tick();
        }
        sendButton(SDL_BUTTON_RIGHT, false);
        advance(14);
        tap(SDL_SCANCODE_R);
        tick();
        const int duration = game.reload_duration();
        expect(game.player().reloadTicks > 0, "grip check reload");
        advance(duration * 4 / 10);
        snap(prefix + "reload");
        advance(duration * 47 / 100);
        snap(prefix + "reseat");
    }
}

void ControlReplay::check_movement_and_grapple() {
    // The combat fixture can kill a stationary Pilot before the Charge Rifle fires.
    // Use the non-hostile range to capture the full draw, shot and reload sequence.
    if (!evidence.empty() && !film) {
        Arena range(Arena::Layout::range);
        upload_arena(renderer, range);
        Game pilot(range, Chassis::pilot);
        Controls input;
        ControlReplay shots{renderer, evidence, film, prefs, range, pilot, sound, input};
        shots.check_grips(false);
    }
    // Compare identical flat sprint inputs with the shipping 0.2.1 motor profile.
    {
        birch::MotorConfig old;
        old.radius = .36F;
        old.standing_height = 1.72F;
        old.max_speed = 7.4F;
        old.jump_height = 1.35F;
        old.gravity = 29;
        old.ground_acceleration = 38;
        old.air_acceleration = 19;
        birch::CharacterMotor previous(arena.physics(), old, Arena::player_spawn());
        float start = 0, oldRange = 0;
        for (int t = 0; t < 150; ++t) {
            if (t == 44)
                start = previous.position().z;
            previous.fixed_step({{0, 0, -1}, t == 44, true}, stepSeconds);
            if (t > 45 && previous.grounded()) {
                oldRange = start - previous.position().z;
                break;
            }
        }
        float single = 0;
        for (int attempt = 0; attempt < 2; ++attempt) {
            deploy(SDL_SCANCODE_5);
            sendKey(SDL_SCANCODE_W, true);
            sendKey(SDL_SCANCODE_LSHIFT, true);
            for (int i = 0; i < 44; ++i)
                tick();
            const float initial = game.player().feet.z;
            tap(SDL_SCANCODE_SPACE);
            tick();
            for (int i = 1; i < 150 && game.player().airborne; ++i) {
                if (attempt && (i == 30 || i == 35))
                    tap(SDL_SCANCODE_SPACE);
                float vy = game.player().velocity.y;
                tick();
                if (attempt && i == 30)
                    expect(game.player().traversal.airJumpUsed && game.player().velocity.y > vy + 6,
                           "air jump not applied");
                if (attempt && i == 35)
                    expect(game.player().velocity.y < vy, "third jump accepted");
            }
            float range = initial - game.player().feet.z;
            if (!attempt)
                single = range;
            expect(!game.player().airborne &&
                       (attempt ? range > single + 3.F : range > oldRange + 1.F),
                   "horizontal jump reach");
            std::cout << "PASS pilot " << (attempt ? "double" : "single") << " reach " << range
                      << " m, previous single " << oldRange << " m\n";
            tick();
            expect(!game.player().traversal.airJumpUsed, "air jump did not rearm on landing");
        }
        float prior = 100.F;
        for (int i = 0; i < 3; ++i) {
            deploy(static_cast<Key>(SDL_SCANCODE_1 + i));
            sendKey(SDL_SCANCODE_W, true);
            sendKey(SDL_SCANCODE_LSHIFT, false);
            for (int j = 0; j < 20; ++j)
                tick();
            const auto walk = -game.player().velocity.z;
            sendKey(SDL_SCANCODE_LSHIFT, true);
            for (int j = 0; j < 31; ++j)
                tick();
            expect(walk > 5.F && -game.player().velocity.z > walk * 1.8F, "SDL walker sprint");
            if (!film)
                snap("run-" + std::to_string(i + 1));
            tap(SDL_SCANCODE_SPACE);
            float launch = 0, peak = 0;
            int delay = 0;
            for (int t = 0; t < 110; ++t) {
                float beforeZ = game.player().feet.z;
                tick();
                auto &p = game.player();
                if (!delay && p.velocity.y > 2) {
                    delay = t + 1;
                    launch = beforeZ;
                }
                peak = std::max(peak, p.feet.y);
                if (delay && !p.airborne && t > delay + 1)
                    break;
            }
            float range = launch - game.player().feet.z;
            expect(delay == 6 + 3 * i && peak > .85F && peak < 1.7F && range > 1.2F &&
                       range < prior && game.player().jetFuel == Player::jetCapacity,
                   "walker jump profile");
            prior = range;
            std::cout << "PASS " << frame(game.player().chassis).name << " jump delay " << delay
                      << " ticks, peak " << peak << " m, reach " << range << " m\n";
        }
    }
    tap(SDL_SCANCODE_ESCAPE);
    tick();
    for (int i = 0; i < 2; ++i)
        tap(SDL_SCANCODE_DOWN);
    tap(SDL_SCANCODE_RETURN);
    tick();
    expect(game.gauntlet() && game.player().chassis == Chassis::pilot && !keys.paused(),
           "Gauntlet menu entry");
    check_grips(true);
    {
        std::ofstream jumps;
        if (!evidence.empty() && !film) {
            jumps.exceptions(std::ios::failbit | std::ios::badbit);
            jumps.open(evidence / "pilot-jumps.csv");
            jumps << "jumps,tick,height_m,vertical_mps,grounded\n";
        }
        measure_gauntlet(
            game, sendKey, tap, [this] { tick(); }, jumps.is_open() ? &jumps : nullptr);
    }
    tap(SDL_SCANCODE_G);
    tick();
    mouse(0, 1.2F);
    tap(SDL_SCANCODE_E);
    tick();
    expect(!game.player().hook.active && !game.player().hook.cooldown, "sky miss spent grapple");
    const Vec3 pad = course::anchors.front() - game.camera().eye;
    mouse(0, std::atan2(pad.y, -pad.z));
    tap(SDL_SCANCODE_E);
    tick();
    sendKey(SDL_SCANCODE_A, true);
    for (int i = 0; i < 19; ++i)
        tick();
    sendKey(SDL_SCANCODE_A, false);
    expect(game.player().hook.active && game.player().velocity.x > 3.F &&
               game.player().velocity.z < -10.F,
           "grapple steering");
    tap(SDL_SCANCODE_SPACE);
    tick();
    expect(!game.player().hook.active && game.player().hook.charges() == 1 &&
               game.player().velocity.y > 7.5F,
           "jump release or first grapple charge");
    const auto again = course::anchors.front() - game.camera().eye;
    mouse(std::atan2(again.x, -again.z), std::atan2(again.y, std::hypot(again.x, again.z)));
    tap(SDL_SCANCODE_E);
    tick();
    expect(game.player().hook.active && game.player().hook.charges() == 0,
           "second latch during recharge");
    tap(SDL_SCANCODE_E);
    tick();
    tap(SDL_SCANCODE_E);
    tick();
    expect(!game.player().hook.active && game.player().hook.cooldown > Hook::recharge,
           "third latch before recharge");
}

void ControlReplay::check_gauntlet() {
    tap(SDL_SCANCODE_ESCAPE);
    tick();
    for (int i = 0; i < 2; ++i)
        tap(SDL_SCANCODE_DOWN);
    tap(SDL_SCANCODE_RETURN);
    tick();
    snap("staging");
    const auto rows = course::plates;
    auto lookAt = [&](float yaw, float pitch) {
        if (film) {
            for (int turn = 0; turn < 35; ++turn) {
                const auto &p = game.player();
                float dy = std::remainder(yaw - p.yaw, 6.2831853F), dp = pitch - p.pitch;
                if (std::abs(dy) + std::abs(dp) < .008F)
                    break;
                mouse(p.yaw + std::clamp(dy, -.155F, .155F), p.pitch + std::clamp(dp, -.09F, .09F));
                tick();
            }
        }
        mouse(yaw, pitch);
        tick();
    };
    auto takeVisible = [&] {
        sendKey(SDL_SCANCODE_W, false);
        sendKey(SDL_SCANCODE_D, false);
        sendKey(SDL_SCANCODE_A, false);
        for (int i = 0; i < 23; ++i)
            tick();
        for (int i = 0; i < course::count; ++i) {
            if (game.score().down[i])
                continue;
            const auto point = rows[i] + Vec3{0, 1.2F, 0};
            auto delta = point - game.camera().eye;
            if (lengthSquared(delta) > 35.F * 35.F ||
                arena.physics().raycast(game.camera().eye, delta))
                continue;
            lookAt(std::atan2(delta.x, -delta.z),
                   std::atan2(delta.y, std::hypot(delta.x, delta.z)));
            sendButton(SDL_BUTTON_LEFT, true);
            sendButton(SDL_BUTTON_LEFT, false);
            tick();
            for (int j = 0; j < 12; ++j)
                tick();
        }
        lookAt(0, 0);
    };
    int oldBest = 0;
    for (int lap = 0; lap < 2; ++lap) {
        if (lap && film)
            movieTick = 0;
        tap(SDL_SCANCODE_G);
        tick();
        expect(game.score().started < 0 && game.score().hits == 0 && game.score().best == oldBest,
               "retry staging or personal best");
        bool preSpent = false, wallRefilled = false, flumeClear = false, shaftClear = false;
        int bridgeTick = -100, shaftLaunchTick = -100;
        bool passedLow = false, usedAirJump = false, bankBoost = false, bridgeJump = false,
             recovery = false, rejoined = false;
        bool firstJump = false, kick = false, secondWall = false, slide = false, bigJump = false,
             doubleJump = false, lastJump = false, firstWall = false;
        bool hooked = false, released = false;
        std::array<bool, 14> galleries{};
        sendKey(SDL_SCANCODE_LSHIFT, true);
        for (int t = 0; t < 5100 && game.phase() == Phase::active; ++t) {
            auto p = game.player();
            float x = p.feet.x - course::origin, z = p.feet.z;
            if (lap && !p.airborne) {
                constexpr std::array<float, 14> stands{-1.F,   -36.F,  -56.F,  -80.F,  -103.F,
                                                       -119.F, -145.F, -158.F, -172.F, -199.F,
                                                       -213.F, -236.F, -257.F, -311.F};
                for (size_t i = 0; i < stands.size(); ++i)
                    if (!galleries[i] && z <= stands[i]) {
                        galleries[i] = true;
                        takeVisible();
                    }
            }
            sendKey(SDL_SCANCODE_W, true);
            float targetX = kick ? -1.68F : lap && !preSpent ? 0.F : 1.68F;
            if (z < -34)
                targetX = z < -55 ? 2.1F : 0.F;
            if (z < -99)
                targetX = z > -121   ? -4.F
                          : z > -137 ? 4.F
                          : z > -153 ? 1.F
                          : z > -178 ? 2.F
                          : z > -207 ? -2.F
                          : z > -221 ? 1.F
                          : z > -237 ? -4.F
                                     : 2.8F;
            if (z < -259 && z > -300)
                targetX = -3.F;
            if (lap && !hooked && z < -263.F) {
                auto delta = course::anchors.back() - game.camera().eye;
                mouse(std::atan2(delta.x, -delta.z),
                      std::atan2(delta.y, std::hypot(delta.x, delta.z)));
                tap(SDL_SCANCODE_E);
                tick();
                expect(game.player().hook.active && game.player().hook.anchor.z < -291.F,
                       "final grapple missed");
                hooked = true;
                continue;
            }
            if (hooked && !released && z < -278.F) {
                std::cout << "Skyhook release at " << x << "," << p.feet.y << "," << z << " speed "
                          << length(p.velocity) << " active " << p.hook.active << "\n";
                snap("skyhook");
                expect(p.hook.active && p.feet.y > 9.F, "grapple lost tension");
                tap(SDL_SCANCODE_E);
                mouse(0, -.13F);
                tick();
                expect(!game.player().hook.active && game.player().velocity.z < -14.F,
                       "grapple release lost momentum");
                released = true;
                continue;
            }
            // Counter lateral swing before release, while the tether still lets us steer.
            const float steerX = p.hook.active ? x + p.velocity.x * .5F : x;
            sendKey(SDL_SCANCODE_A, steerX < targetX - .10F);
            sendKey(SDL_SCANCODE_D, steerX > targetX + .10F);
            if (!firstJump && z < (lap ? -6.F : -10.F)) {
                tap(SDL_SCANCODE_SPACE);
                firstJump = true;
            }
            if (lap && firstJump && !preSpent && z < -8.F) {
                tap(SDL_SCANCODE_SPACE);
                tick();
                preSpent = game.player().traversal.airJumpUsed;
                continue;
            }
            if (preSpent && p.traversal.wallSide == -1 && p.traversal.wallTicks >= 3 &&
                !p.traversal.airJumpUsed)
                wallRefilled = true;
            if (p.traversal.wallSide == -1)
                firstWall = true;
            if (!kick && p.traversal.wallSide == -1 && z < -19.3F) {
                tap(SDL_SCANCODE_SPACE);
                kick = true;
            }
            if (kick && !bankBoost && !p.traversal.wallSide && z < -20.85F) {
                tap(SDL_SCANCODE_SPACE);
                bankBoost = true;
            }
            if (z < -181 && z > -191 && !p.airborne && p.feet.y < 2.8F) {
                expect(game.score().gate == 6, "catch floor bypassed gate");
                recovery = true;
            }
            if (lap && z < -189.8F && z > -190.5F && p.feet.y >= 3.38F)
                flumeClear = true;
            if (z < -75.85F && z > -76.5F && p.feet.y >= 1.98F)
                shaftClear = true;
            if (recovery && z < -192 && !p.airborne && p.feet.y > 3.F)
                rejoined = true;
            if (lap && !bridgeJump && z < -180.45F) {
                tap(SDL_SCANCODE_SPACE);
                bridgeJump = true;
                bridgeTick = game.tick();
            }
            if (lap && bridgeJump && game.tick() - bridgeTick == 23)
                tap(SDL_SCANCODE_SPACE);
            if (kick && p.traversal.wallSide == 1) {
                if (!secondWall && lap)
                    snap("wall-transfer");
                secondWall = true;
                // On the target lap, drop early enough to stop for the gallery
                // and build sprint speed again before the slide tunnel.
                if (lap && !galleries[1] && z < -30.F)
                    sendKey(SDL_SCANCODE_W, false);
            }
            if (z < -51.5F && z > -54 && p.traversal.low && p.traversal.sliding)
                passedLow = true;
            if (bigJump && z > -76 && p.traversal.airJumpUsed)
                usedAirJump = true;
            if (!slide && z < -49.5F) {
                tap(SDL_SCANCODE_LCTRL);
                slide = true;
            }
            if (p.traversal.sliding && z < -52.F && z > -52.2F && lap)
                snap("low-passage");
            if (!bigJump && z < -65.25F) {
                tap(SDL_SCANCODE_SPACE);
                bigJump = true;
                shaftLaunchTick = game.tick();
            }
            if (bigJump && !doubleJump && game.tick() - shaftLaunchTick >= 23) {
                tap(SDL_SCANCODE_SPACE);
                doubleJump = true;
            }
            if (!lastJump && z < -85.1F) {
                tap(SDL_SCANCODE_SPACE);
                lastJump = true;
            }
            const Vec3 prev = game.player().feet;
            tick();
            if (lap && !evidence.empty() && !film) {
                for (auto [line, name] :
                     std::array<std::pair<int, const char *>, 4>{{{-105, "press-hall"},
                                                                  {-166, "quench-flume"},
                                                                  {-212, "fan-gallery"},
                                                                  {-270, "return-gantry"}}})
                    if (prev.z > line && game.player().feet.z <= line)
                        snap(name);
            }
        }
        auto s = game.score();
        if (!lap && !(recovery && rejoined))
            std::cout << "Recovery flags " << recovery << " " << rejoined << "\n";
        auto p = game.player();
        std::cout << "Gauntlet lap " << lap + 1 << " at " << p.feet.x - course::origin << ","
                  << p.feet.y << "," << p.feet.z << " gates " << s.gate << " wall " << firstWall
                  << "/" << secondWall << " sliding " << passedLow << " air boost " << usedAirJump
                  << " kick " << kick << " double " << doubleJump << " raw " << s.raw << " hits "
                  << s.hits << " adjusted " << s.adjusted() << " best " << s.best << " path "
                  << runDistance << " m, shaft/flume high " << shaftClear << "/" << flumeClear
                  << " recharged " << wallRefilled << " recovery " << recovery << "/" << rejoined
                  << "\n";
        expect(game.phase() == Phase::victory &&
                   s.gate == static_cast<int>(course::splits.size()) && firstWall && kick &&
                   secondWall && doubleJump && usedAirJump && passedLow,
               "SDL course finish and transfers");
        expect(!lap || (wallRefilled && shaftClear && flumeClear && released),
               "fast line missed a physical transfer");
        expect(lap || (recovery && rejoined), "missed flume jump did not recover");
        expect((lap ? s.hits == course::count : s.hits == 0) && s.raw > 0 &&
                   s.adjusted() == s.raw + (15 - s.hits) * 120,
               "course clock or missed-target penalty");
        oldBest = oldBest ? std::min(oldBest, s.adjusted()) : s.adjusted();
        expect(s.best == oldBest, "personal record");
        if (lap) {
            snap("finish");
            if (film) {
                for (int hold = 0; hold < 50; ++hold)
                    tick();
                movieTick = -1;
            }
        }
    }
    tap(SDL_SCANCODE_TAB);
    tick();
    expect(game.gauntlet(), "Tab must not launch a mission from training");
    if (!evidence.empty()) {
        const auto testFile =
            evidence / ("record-test-" + std::to_string(SDL_GetTicksNS()) + ".sqlite");
        {
            CourseRecord record(testFile);
            expect(record.best() == 0 && record.submit(oldBest) && record.submit(oldBest + 120),
                   "record insert/update");
        }
        {
            CourseRecord reopened(testFile);
            expect(reopened.best() == oldBest, "record lost on reopen");
        }
        std::filesystem::remove(testFile);
        std::cout << "PASS adjusted record survives reopen and slower submission\n";
    }
}

void ControlReplay::check_slide_and_walls() {
    deploy(SDL_SCANCODE_5);
    tap(SDL_SCANCODE_C);
    tick();
    expect(!game.player().traversal.low, "stationary slide accepted");
    sendKey(SDL_SCANCODE_W, true);
    sendKey(SDL_SCANCODE_LSHIFT, true);
    for (int t = 0; t < 42; ++t)
        tick();
    const auto entry = game.player().feet;
    const float preSpeed = std::hypot(game.player().velocity.x, game.player().velocity.z);
    tap(SDL_SCANCODE_LCTRL);
    tick();
    expect(game.player().traversal.low && game.player().traversal.sliding, "sprint slide rejected");
    const float boosted = std::hypot(game.player().velocity.x, game.player().velocity.z);
    expect(boosted > preSpeed * 1.08F && boosted < preSpeed * 1.15F,
           "clean sprint entry has no bounded boost");
    for (int t = 0; t < 12; ++t)
        tick();
    snap("slide");
    const float distance = length(game.player().feet - entry);
    const float slideSpeed = std::hypot(game.player().velocity.x, game.player().velocity.z);
    expect(distance > 1.4F && slideSpeed < boosted &&
               game.camera().eye.y - game.player().feet.y < 1.1F,
           "slide drag or eye height");
    tap(SDL_SCANCODE_SPACE);
    tick();
    expect(game.player().velocity.y > 2.F && game.player().traversal.sliding == 0 &&
               std::hypot(game.player().velocity.x, game.player().velocity.z) > slideSpeed * .87F,
           "slide jump failed to carry momentum");
    sendKey(SDL_SCANCODE_W, false);
    sendKey(SDL_SCANCODE_LSHIFT, false);
    std::cout << "PASS SDL sprint slide " << preSpeed << " to " << slideSpeed << " m/s, "
              << distance << " m before jump, takeoff " << game.player().velocity.y
              << " m/s; boost " << boosted << " m/s\n";
    for (int sign : {-1, 1}) {
        deploy(SDL_SCANCODE_5);
        const Key side = sign > 0 ? SDL_SCANCODE_D : SDL_SCANCODE_A;
        sendKey(side, true);
        sendKey(SDL_SCANCODE_LSHIFT, true);
        for (int t = 0; t < 81; ++t)
            tick();
        sendKey(side, false);
        sendKey(SDL_SCANCODE_W, true);
        for (int t = 0; t < 20; ++t)
            tick();
        tap(SDL_SCANCODE_SPACE);
        tick();
        bool seen = false;
        int steps = 0;
        for (int t = 0; t < 80; ++t) {
            tick();
            const auto &m = game.player().traversal;
            if (m.wallSide == sign) {
                seen = true;
                ++steps;
                if (sign > 0 && (steps == 4 || steps == 13))
                    mouse(steps == 4 ? -.98F : 0.F, 0);
                if (steps == 14) {
                    snap(sign < 0 ? "wall-left" : "wall-right");
                    const auto view = game.camera();
                    expect(view.roll == m.lean && view.roll * sign < -.08F &&
                               view.axes().right.y * sign > .07F,
                           "camera must lean away from the wall");
                    if (sign < 0)
                        break;
                }
            } else if (seen)
                break;
        }
        if (!seen)
            std::cerr << "wall replay sign " << sign << " pos " << game.player().feet.x << ","
                      << game.player().feet.y << "," << game.player().feet.z << "\n";
        expect(seen && steps >= 14, "airborne wall run");
        if (sign < 0) {
            auto n = game.player().traversal.wallNormal;
            tap(SDL_SCANCODE_SPACE);
            tick();
            expect(game.player().velocity.y > 4 && dot(game.player().velocity, n) > 2.F &&
                       !game.player().traversal.wallSide,
                   "wall kick impulse");
        }
        for (int t = 0; t < 100; ++t)
            tick();
        expect(!game.player().traversal.wallSide, "unlimited wall contact");
        expect(game.player().traversal.lean == 0.F, "camera stayed banked after wall run");
        std::cout << "PASS SDL " << (sign < 0 ? "left wall with kick" : "right wall and release")
                  << ", " << steps << " contact ticks\n";
    }
}
} // namespace bittitan
