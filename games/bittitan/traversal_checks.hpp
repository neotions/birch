#pragma once
#include "game.hpp"
#include <SDL3/SDL.h>
#include <iostream>
#include <stdexcept>
namespace bittitan {
// Each sample starts at staging via normal retry. Approach the first shear wall directly
// and reach the opposite wall by kicking across the open shaft.
template <class SendKey, class Tap, class Tick>
void measure_gauntlet(Game &game, SendKey send, Tap tap, Tick tick, std::ostream *samples) {
    const auto fresh = [&] {
        for (auto key : {SDL_SCANCODE_W, SDL_SCANCODE_A, SDL_SCANCODE_D, SDL_SCANCODE_LSHIFT})
            send(key, false);
        tap(SDL_SCANCODE_G);
        for (int i = 0; i < 12; ++i)
            tick();
        if (!game.gauntlet() || game.player().airborne)
            throw std::runtime_error("Gauntlet measurement spawn");
    };
    for (int jumps : {1, 2}) {
        fresh();
        float base = game.player().feet.y, apex = base, launch = 0, fallSpeed = 0;
        int top = 0, air = 0;
        for (int i = 1; i < 150; ++i) {
            if (i == 1 || (i == 25 && jumps == 2))
                tap(SDL_SCANCODE_SPACE);
            tick();
            const auto &p = game.player();
            if (samples)
                *samples << jumps << ',' << i << ',' << p.feet.y - base << ',' << p.velocity.y
                         << ',' << !p.airborne << '\n';
            if (i == 1)
                launch = p.velocity.y;
            if (p.feet.y > apex) {
                apex = p.feet.y;
                top = i;
            }
            if (!p.airborne) {
                air = i;
                break;
            }
            fallSpeed = std::max(fallSpeed, -p.velocity.y);
        }
        // Ballistic normal jump and brief second-jump boost under full post-boost gravity.
        const int descent = air - top;
        if (!air || launch < 9.9F || game.player().traversal.glideTicks ||
            (jumps == 1 &&
             (descent < 20 || descent > 25 || apex - base < 1.89F || fallSpeed < 9.5F)) ||
            (jumps == 2 && (descent < 28 || descent > 34 || std::abs(apex - base - 3.57F) > .10F ||
                            fallSpeed < 13.F)))
            throw std::runtime_error("Gauntlet flat jump");
        std::cout << "GAUNTLET " << jumps << " jump: launch " << launch << " m/s, apex "
                  << apex - base << " m at " << top << " ticks, descent " << air - top
                  << " ticks, airborne until tick " << air << ", peak sampled descent " << fallSpeed
                  << " m/s\n";
    }
    for (int side : {-1, 1}) {
        for (int action = 0; action < 3; ++action) {
            fresh();
            send(SDL_SCANCODE_LSHIFT, true);
            send(SDL_SCANCODE_W, true);
            bool firstJump = false, transfer = false, boost = false;
            int contact = 0;
            bool exited = false;
            for (int i = 0; i < 500 && !exited; ++i) {
                const auto before = game.player();
                float x = before.feet.x - course::origin;
                float target = transfer ? -1.68F : 1.68F;
                send(SDL_SCANCODE_A, x < target - .10F);
                send(SDL_SCANCODE_D, x > target + .10F);
                if (!firstJump && before.feet.z < -10.F) {
                    tap(SDL_SCANCODE_SPACE);
                    firstJump = true;
                }
                if (side > 0 && !transfer && before.traversal.wallSide == -1 &&
                    before.feet.z < -19.3F) {
                    tap(SDL_SCANCODE_SPACE);
                    transfer = true;
                }
                if (side == 1 && action == 0 && transfer && !boost && x < .25F &&
                    !before.traversal.wallSide) {
                    tap(SDL_SCANCODE_SPACE);
                    boost = true;
                }
                if (before.traversal.wallSide == side) {
                    ++contact;
                    if (contact == 8 && action == 1)
                        send(SDL_SCANCODE_W, false);
                    if (contact == 8 && action == 2)
                        tap(SDL_SCANCODE_SPACE);
                }
                tick();
                const auto at = game.player();
                if (before.traversal.wallSide != side || at.traversal.wallSide)
                    continue;
                if (contact < 6 || !at.airborne)
                    throw std::runtime_error("Gauntlet wall fixture grounded before exit");
                auto normal = before.traversal.wallNormal;
                send(SDL_SCANCODE_A, false);
                send(SDL_SCANCODE_D, false);
                for (int j = 0; j < 6; ++j)
                    tick();
                const auto later = game.player();
                const auto separation = dot(normal, later.feet - before.feet);
                std::cout << "GAUNTLET wall " << side << " "
                          << std::array{"edge", "release", "kick"}[action] << ": tangent "
                          << -before.velocity.z << " -> " << -at.velocity.z << " -> "
                          << -later.velocity.z << " m/s, outward " << dot(at.velocity, normal)
                          << " -> " << dot(later.velocity, normal) << " m/s, separation "
                          << separation << " m after 0.117 s, exit vertical " << at.velocity.y
                          << " m/s\n";
                if (dot(at.velocity, normal) < (action == 2 ? 5.8F : 2.45F) ||
                    -later.velocity.z < -.91F * before.velocity.z || separation < .2F ||
                    at.traversal.airJumpUsed != before.traversal.airJumpUsed ||
                    at.traversal.wallSide || later.traversal.wallSide)
                    throw std::runtime_error("exit consumed boost or reattached to same wall");
                exited = true;
            }
            if (!exited)
                throw std::runtime_error("Gauntlet wall fixture missed");
        }
    }
    for (int side : {-1, 1})
        for (bool brush : {true, false}) {
            fresh();
            send(SDL_SCANCODE_W, true);
            send(SDL_SCANCODE_LSHIFT, true);
            bool jumped = false, spent = false, cross = false, success = false;
            for (int i = 0; i < 420 && !success; ++i) {
                const auto p = game.player();
                const float x = p.feet.x - course::origin, z = p.feet.z;
                float target = side < 0 && !spent ? 0.F : cross ? -1.68F : 1.68F;
                send(SDL_SCANCODE_A, x < target - .10F);
                send(SDL_SCANCODE_D, x > target + .10F);
                if (!jumped && z < (side < 0 ? -6.F : -10.F)) {
                    tap(SDL_SCANCODE_SPACE);
                    jumped = true;
                }
                if (side > 0 && !cross && p.traversal.wallSide == -1 && z < -19.3F) {
                    tap(SDL_SCANCODE_SPACE);
                    cross = true;
                }
                if (!spent && ((side < 0 && z < -8.F) || (side > 0 && cross && x < .3F)) &&
                    !p.traversal.wallSide) {
                    tap(SDL_SCANCODE_SPACE);
                    tick();
                    spent = game.player().traversal.airJumpUsed;
                    if (!spent)
                        throw std::runtime_error("did not spend boost before wall");
                    continue;
                }
                if (p.traversal.wallSide == side && spent) {
                    if (p.traversal.glideTicks)
                        throw std::runtime_error("jet glide carried onto wall");
                    if (p.traversal.wallTicks < 3 && !p.traversal.airJumpUsed)
                        throw std::runtime_error("brush restored boost");
                    if (brush) {
                        send(SDL_SCANCODE_W, false);
                        tick();
                        send(SDL_SCANCODE_W, true);
                        tick();
                        if (!game.player().traversal.airJumpUsed ||
                            game.player().traversal.wallSide)
                            throw std::runtime_error("probe dropout granted a charge");
                        success = true;
                        continue;
                    }
                    if (p.traversal.wallTicks >= 6) {
                        if (p.traversal.airJumpUsed)
                            throw std::runtime_error("confirmed wall failed to restore boost");
                        tap(SDL_SCANCODE_SPACE);
                        tick();
                        if (game.player().traversal.airJumpUsed || game.player().traversal.wallSide)
                            throw std::runtime_error("kick spent restored charge");
                        send(SDL_SCANCODE_A, false);
                        send(SDL_SCANCODE_D, false);
                        tap(SDL_SCANCODE_SPACE);
                        tick();
                        float raised = game.player().velocity.y;
                        tap(SDL_SCANCODE_SPACE);
                        tick();
                        if (!game.player().traversal.airJumpUsed || raised < 7.5F ||
                            game.player().velocity.y >= raised)
                            throw std::runtime_error("restored charge consumption");
                        success = true;
                        continue;
                    }
                }
                tick();
            }
            if (!success)
                throw std::runtime_error("charge test missed wall");
            std::cout << "PASS Gauntlet wall " << side
                      << (brush ? " brush and flicker rejected"
                                : " recharge, kick, one boost, extra press rejected")
                      << "\n";
        }
    fresh();
}
} // namespace bittitan
