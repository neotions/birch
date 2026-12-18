#include "games/bittitan/game.hpp"
#include "games/bittitan/pilot_motion.hpp"

#include <cmath>
#include <iostream>
#include <stdexcept>

namespace {
using namespace bittitan;

void require(bool condition, const char *message) {
    if (!condition)
        throw std::runtime_error(message);
}

void landing_intent() {
    for (int lead = 1; lead <= 12; ++lead) {
        PilotMotion motion;
        for (int tick = 0; tick < lead; ++tick)
            require(!motion.request_slide(false, tick == 0, false), "midair slide");
        motion.landed = true;
        require(motion.request_slide(true, false, false) == (lead <= 8), "slide buffer boundary");
        motion.landed = false;
        require(!motion.request_slide(true, false, true), "held slide repeated on floor");
        motion.landed = true;
        require(motion.request_slide(true, false, true), "held landing missed");
    }
}

void swing_and_recharge() {
    Hook hook;
    require(Hook::recharge == 300 && Hook::capacity == 600, "5-second grapple recharge");
    require(hook.charges() == 2, "fresh grapple");
    hook.latch({0, 12, 0}, 12, 1);
    require(hook.charges() == 1 && hook.cooldown == 300, "first grapple spend");
    hook.cooldown -= 96;
    require(hook.charges() == 1 && hook.cooldown == 204,
            "grapple unavailable during first recharge");
    hook.latch({15, 0, 0}, 15, 97);
    require(hook.charges() == 0 && hook.cooldown == 504, "grapple recharge restarted");
    // Cooldown display uses (cooldown - recharge) when empty and (capacity - cooldown) / capacity.
    require(hook.cooldown - Hook::recharge == 204, "grapple cooldown readout");
    hook.active = 0;
    hook.latch({20, 0, 0}, 20, 98);
    require(!hook.active && hook.charges() == 0 && hook.cooldown == 504,
            "third grapple latch accepted while empty");
    hook.cooldown -= 203;
    require(hook.charges() == 0 && hook.cooldown == 301, "first charge restored early");
    hook.cooldown -= 1;
    require(hook.charges() == 1 && hook.cooldown == 300, "first charge not restored at boundary");
    hook.cooldown -= 299;
    require(hook.charges() == 1 && hook.cooldown == 1, "second charge restored early");
    hook.cooldown -= 1;
    require(hook.charges() == 2 && hook.cooldown == 0, "second charge not restored at boundary");

    const Vec3 v{22, -6, 0};
    const auto taut = pilot::tether_velocity(v, {}, {0, 1, 0}, 0);
    const auto loose = pilot::tether_velocity(v, {}, {0, 1, 0}, .12F);
    require(taut.x == 22 && taut.y == 0 && loose.y < -5, "outward velocity or slack");
    auto flat = pilot::steer(taut, {1, 0, 0}, 10.72F);
    require(flat == taut, "forward input braked swing");
    flat = pilot::steer(flat, {0, 0, 1}, 10.72F);
    require(flat.z > 0, "no lateral steering");
    for (int tick = 0; tick < 300; ++tick)
        flat = pilot::steer(flat, {0, 0, tick % 2 ? 1.F : -1.F}, 10.72F);
    require(std::abs(length(flat) - 22.F) < .01F, "strafe changed speed budget");
}

void slopes() {
    const auto ramp = normalized(Vec3{14.11F, 39, 0});
    float speed = 22;
    for (int tick = 1; tick <= 18; ++tick) {
        birch::MotorMedium medium;
        pilot::grade_response(medium, {speed, 0, 0}, ramp, tick);
        require(medium.sustain_slide && medium.slide_acceleration, "downhill contact");
        speed += *medium.slide_acceleration * stepSeconds;
    }
    require(std::abs(speed - 23.056F) < .01F, "Harbor downhill speed");
    birch::MotorMedium medium;
    pilot::grade_response(medium, {0, 0, 22}, ramp, 12);
    require(!medium.sustain_slide && medium.slide_acceleration == -5.5F, "cross slope gain");
    pilot::grade_response(medium, {-22, 0, 0}, ramp, 12);
    require(medium.slide_acceleration < -5.5F, "uphill drag");
    pilot::grade_response(medium, {27, 0, 0}, ramp, 92);
    require(!medium.sustain_slide && medium.slide_acceleration == 0.F, "speed or time limit");
    birch::MotorMedium unsupported;
    pilot::grade_response(unsupported, {22, 0, 0}, {1, 0, 0}, 4);
    require(!unsupported.slide_acceleration && !unsupported.sustain_slide, "wall counted as ramp");
    std::cout << "Harbor grade model, 18 ticks: 22 -> " << speed << " m/s\n";
}
} // namespace

int main() {
    try {
        landing_intent();
        swing_and_recharge();
        slopes();
        std::cout << "PASS pilot timing, tether, charges, steering and grade response\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
