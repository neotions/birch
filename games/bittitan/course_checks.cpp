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

static void check_shotgun(ControlReplay &drill) {
    // The range republishes its targets every tick. Keep only the first Pilot's ID and position.
    const auto &game = drill.game;
    const auto target = std::ranges::find_if(game.allies(), [](const auto &entry) {
        return entry.second.callsign == "Pilot" && entry.second.armor == 100.F;
    });
    drill.expect(target != game.allies().end(), "missing full-health range Pilot");
    const auto id = target->first;
    const auto feet = target->second.feet;
    const auto distance = [&] { return length(feet - game.player().feet); };
    drill.tap(SDL_SCANCODE_RIGHTBRACKET);
    drill.sendKey(SDL_SCANCODE_W, true);
    drill.sendKey(SDL_SCANCODE_LSHIFT, true);
    for (int t = 0; t < 600 && distance() > 8.4F; ++t) {
        const auto delta = feet + Vec3{0, 1.2F, 0} - game.camera().eye;
        drill.mouse(std::atan2(delta.x, -delta.z),
                    std::atan2(delta.y, std::hypot(delta.x, delta.z)));
        drill.tick();
    }
    drill.sendKey(SDL_SCANCODE_W, false);
    drill.sendKey(SDL_SCANCODE_LSHIFT, false);
    for (int t = 0; t < 30; ++t)
        drill.tick();
    std::cout << "Shotgun approach distance " << distance() << " m, z " << game.player().feet.z << '\n';
    drill.expect(game.player().selected == model2097Slot && distance() > 7.5F && distance() <= 8.F,
                 "Model 2097 range approach");
    drill.snap("model2097-chest");
    drill.sendButton(SDL_BUTTON_LEFT, true);
    drill.tick();
    drill.expect(!game.allies().contains(id) && game.player().ammo == 5 &&
                     game.player().hits.damages.front() == 100.F,
                 "Model 2097 range chest shot");
    drill.sendButton(SDL_BUTTON_LEFT, false);
    for (int t = 0; t < 22; ++t)
        drill.tick();
    drill.snap("model2097-kill");
    std::cout << "PASS SDL Model 2097 chest shot at " << distance() << " m for 100 damage\n";
}

void ControlReplay::check_movement_and_grapple() {
    // The combat fixture can kill a stationary Pilot before the Charge Rifle fires.
    // Use the non-hostile range to capture the full draw, shot and reload sequence.
    if (!film) {
        Arena range(Arena::Layout::range);
        if (!evidence.empty())
            upload_arena(renderer, range);
        Game pilot(range, Chassis::pilot);
        Controls input;
        ControlReplay shots{renderer, evidence, film, prefs, range, pilot, sound, input};
        check_shotgun(shots);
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
    expect(game.gauntlet() && !keys.paused(), "Gauntlet entry");
    snap("staging");
    // Leaving staging sideways must not start the clock or set a record.
    sendKey(SDL_SCANCODE_A, true);
    for (int i = 0; i < 210 && game.phase() == Phase::active; ++i)
        tick();
    sendKey(SDL_SCANCODE_A, false);
    expect(game.phase() == Phase::defeat && game.score().started < 0 && !game.score().best,
           "falling into the yard counted as a run");
    const auto aimAt = [&](Vec3 point) {
        const auto delta = point - game.camera().eye;
        const auto &p = game.player();
        const float yaw = std::atan2(delta.x, -delta.z),
                    pitch = std::atan2(delta.y, std::hypot(delta.x, delta.z));
        const float dx = yaw - p.yaw, dy = pitch - p.pitch;
        mouse(p.yaw + std::clamp(dx, -.13F, .13F), p.pitch + std::clamp(dy, -.09F, .09F));
        return std::abs(dx) <= .13F && std::abs(dy) <= .09F;
    };
    int oldBest = 0;
    for (int lap = 0; lap < 2; ++lap) {
        // Run both lines without releasing forward for the targets. The ground
        // lap deliberately misses every transfer, including the final launch.
        const bool race = lap == 1;
        if (race && film)
            movieTick = 0;
        tap(SDL_SCANCODE_G);
        tick();
        expect(game.score().started < 0 && game.score().hits == 0 && game.score().best == oldBest,
               "retry staging or personal best");
        bool jumped = false, spent = false, recharged = false, kick = false, boost = false,
             secondWall = false;
        bool slide = false, sliding = false, caught = false, rejoined = false, hooked = false,
             released = false;
        bool launched = false, crossed = false, boosted = false, banked = false;
        int fired = -100;
        sendKey(SDL_SCANCODE_LSHIFT, true);
        sendKey(SDL_SCANCODE_W, true);
        for (int t = 0; t < 5400 && game.phase() == Phase::active; ++t) {
            const auto &p = game.player();
            const float x = p.feet.x - course::origin, z = p.feet.z;
            const auto &m = p.traversal;
            float yaw = 0, pitch = 0;
            if (race && z > -36) {
                const float target = kick ? -1.68F : spent ? 1.68F : 0.F;
                sendKey(SDL_SCANCODE_A, x < target - .10F);
                sendKey(SDL_SCANCODE_D, x > target + .10F);
                if (!jumped && z < -6) {
                    tap(SDL_SCANCODE_SPACE);
                    jumped = true;
                } else if (!spent && z < -8) {
                    tap(SDL_SCANCODE_SPACE);
                    spent = true;
                }
                if (spent && m.wallSide == -1 && m.wallTicks >= 3 && !m.airJumpUsed)
                    recharged = true;
                if (!kick && m.wallSide == -1 && z < -19.3F) {
                    tap(SDL_SCANCODE_SPACE);
                    kick = true;
                } else if (kick && !boost && !m.wallSide && z < -20.85F) {
                    tap(SDL_SCANCODE_SPACE);
                    boost = true;
                }
                if (kick && !secondWall && m.wallSide == 1) {
                    secondWall = true;
                    snap("wall-transfer");
                }
            } else if (race && z < -120 && z > -171) {
                const float target = 26.F + (crossed ? 2.4F : -2.4F);
                sendKey(SDL_SCANCODE_A, x < target - .1F);
                sendKey(SDL_SCANCODE_D, x > target + .1F);
                if (!launched && z < -130) {
                    tap(SDL_SCANCODE_SPACE);
                    launched = true;
                } else if (!crossed && m.wallSide == 1 && z < -146) {
                    tap(SDL_SCANCODE_SPACE);
                    crossed = true;
                }
                if (crossed && !boosted && x > 25.4F && !m.wallSide) {
                    tap(SDL_SCANCODE_SPACE);
                    boosted = true;
                }
                if (boosted && !banked && m.wallSide == -1 && p.feet.y > 0) {
                    banked = true;
                    snap("channel-transfer");
                }
            } else {
                sendKey(SDL_SCANCODE_A, false);
                sendKey(SDL_SCANCODE_D, false);
                // Look down the next stretch of road through each bend.
                const float ahead = z - 7;
                for (size_t i = 1; i < course::deck.size(); ++i) {
                    auto a = course::deck[i - 1], b = course::deck[i];
                    if (ahead < b.z)
                        continue;
                    const float u = (ahead - a.z) / (b.z - a.z);
                    yaw = std::atan2(std::lerp(a.x, b.x, u) - x, 7.F);
                    pitch = std::atan2(b.y - a.y, a.z - b.z) - .05F;
                    break;
                }
            }
            if (!slide && z < -57 && race) {
                tap(SDL_SCANCODE_LCTRL);
                slide = true;
            }
            sliding |= m.sliding && z < -58 && z > -68;
            if (!race && z < -629 && z > -640 && !p.airborne && p.feet.y < -4.9F)
                caught = true;
            if (caught && z < -664 && !p.airborne && p.feet.y > .9F)
                rejoined = true;

            bool aiming = false;
            if (race && !hooked && z < -612.F) {
                if (!aimAt(course::anchors.back())) {
                    tick();
                    continue;
                }
                tap(SDL_SCANCODE_E);
                tick();
                expect(game.player().hook.active && game.player().hook.anchor.z < -651,
                       "final grapple missed");
                hooked = true;
                continue;
            }
            if (hooked && !released && z < -643.F) {
                std::cout << "Kilnworks release height " << p.feet.y << " speed "
                          << length(p.velocity) << " active " << p.hook.active << "\n";
                expect(p.hook.active && p.feet.y > 3.F, "grapple lost tension");
                snap("gantry-swing");
                tap(SDL_SCANCODE_E);
                mouse(0, -.13F);
                tick();
                expect(!game.player().hook.active && game.player().velocity.z < -14.F,
                       "grapple release lost momentum");
                released = true;
                continue;
            }
            if (race && game.score().started >= 0 && t - fired > 10) {
                for (int i = 0; i < course::count; ++i) {
                    auto target = course::plates[i] + Vec3{0, 1.2F, 0};
                    if (game.score().down[i] || z - target.z > 23 || z < target.z ||
                        arena.physics().raycast(game.camera().eye, target - game.camera().eye))
                        continue;
                    aiming = true;
                    if (aimAt(target)) {
                        sendButton(SDL_BUTTON_LEFT, true);
                        sendButton(SDL_BUTTON_LEFT, false);
                        fired = t;
                    }
                    break;
                }
            }
            if (!aiming)
                mouse(p.yaw + std::clamp(yaw - p.yaw, -.13F, .13F),
                      p.pitch + std::clamp(pitch - p.pitch, -.09F, .09F));
            tick();
            if (race && !evidence.empty() && !film) {
                for (auto [line, name] :
                     std::array<std::pair<int, const char *>, 6>{{{-49, "freight"},
                                                                  {-122, "east-wall"},
                                                                  {-192, "viaduct"},
                                                                  {-278, "channel"},
                                                                  {-490, "mill"},
                                                                  {-593, "smelter"}}})
                    if (z > line && game.player().feet.z <= line)
                        snap(name);
            }
        }
        const auto &s = game.score();
        const auto &p = game.player();
        std::cout << "Gauntlet lap " << lap + 1 << " at " << p.feet.x - course::origin << ","
                  << p.feet.y << "," << p.feet.z << " splits " << s.gate << " path " << runDistance
                  << " m, raw " << s.raw << " ticks, hits " << s.hits << " adjusted "
                  << s.adjusted() << " best " << s.best << " wall recharge/kick/transfer "
                  << recharged << "/" << kick << "/" << secondWall << " slide " << sliding
                  << " swing " << released << " recovery " << caught << "/" << rejoined << "\n";
        expect(game.phase() == Phase::victory &&
                   s.gate == static_cast<int>(course::splits.size()) && runDistance > 675.F,
               "SDL course length and finish");
        expect(!race || banked, "second channel transfer");
        expect(race ? recharged && kick && boost && secondWall && sliding && released
                    : caught && rejoined,
               "Kilnworks transfer or recovery");
        expect(s.hits == (race ? course::count : 0) && s.raw > 0 &&
                   s.adjusted() == s.raw + (course::count - s.hits) * 120,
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
    const auto standingEye = game.camera().eye;
    sendKey(SDL_SCANCODE_C, true);
    for (int t = 0; t < 60; ++t) {
        tick();
        expect(game.player().traversal.low && !game.player().traversal.sliding &&
                   game.camera().eye.y < standingEye.y - .5F,
               "stationary C did not hold a crouch");
    }
    sendKey(SDL_SCANCODE_C, false);
    const auto start = game.player().feet;
    sendKey(SDL_SCANCODE_W, true);
    for (int t = 0; t < 18; ++t)
        tick();
    expect(game.player().traversal.low && !game.player().traversal.sliding &&
               length(game.player().feet - start) > .5F,
           "crouch did not persist during movement");
    tap(SDL_SCANCODE_C);
    tick();
    expect(!game.player().traversal.low, "second press did not stand up");
    tap(SDL_SCANCODE_LCTRL);
    tick();
    expect(game.player().traversal.low, "moving crouch failed");
    std::cout << "PASS pilot crouch toggle, eye height and movement\n";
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
