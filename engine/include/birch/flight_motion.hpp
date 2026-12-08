#pragma once

#include "birch/math.hpp"

#include <numbers>

namespace birch {

// Normalized control intent from any local, networked, or scripted pilot.
// Power is a target in [0,1]; the engine spools smoothly toward it. Negative
// pitch, roll, and yaw select the opposite directions of their respective axes.
struct FlightControls {
    float power{}, pitch{}, roll{}, yaw{};
    bool brake{};
};

// All distances are meters, time is seconds, angles are radians. Content
// supplies coefficients; this movement path owns no game or terrain policy.
struct FlightTuning {
    float powerResponse;
    float thrust;
    float gravity;
    float maxSpeed;
    float pitchLimit, groundPitchLimit, bankLimit;
    float pitchResponse, bankResponse, stallPitchDrop, stallRecoveryPitchLimit;
    float liftScale, liftAtZero, liftSlope, maxLiftCoefficient;
    float stallAngle, detachedAngle, stallLiftFactor;
    float parasiticDrag, inducedDrag, stalledDrag, sideDamping;
    float rollFriction, brakeDeceleration, taxiTurnRate, taxiTurnSpeed;
    float coordinationSpeed, liftoffPitch;
    float yawRate, yawBankAssist;
};

struct FlightState {
    Vec3 position{}, velocity{};
    float heading{}, pitch{}, bank{}, throttle{};
    bool grounded{true};
};

struct FlightFrame {
    Vec3 forward, right, up;

    [[nodiscard]] constexpr Vec3 transform(Vec3 local) const noexcept {
        return right * local.x + up * local.y + forward * local.z;
    }
};

// Heading zero points down -Z. Positive pitch raises the nose; positive bank
// lowers the right wing. Local airframe axes are right/up/nose, in that order.
[[nodiscard]] inline FlightFrame flight_frame(const FlightState &state) noexcept {
    const auto s = std::sin(state.heading), c = std::cos(state.heading);
    const Vec3 horizontal{s, 0.F, -c};
    const Vec3 levelRight{c, 0.F, s};
    const auto p = std::sin(state.pitch), q = std::cos(state.pitch);
    const auto b = std::sin(state.bank), d = std::cos(state.bank);
    const Vec3 levelUp = Vec3{0.F, q, 0.F} - horizontal * p;
    return {horizontal * q + Vec3{0.F, p, 0.F},
            levelRight * d - levelUp * b, levelUp * d + levelRight * b};
}

namespace flight_detail {
[[nodiscard]] inline float unit_axis(float value) noexcept {
    return std::isfinite(value) ? std::clamp(value, -1.F, 1.F) : 0.F;
}

[[nodiscard]] inline float smooth_rise(float x, float first, float last) noexcept {
    const auto t = std::clamp((x - first) / (last - first), 0.F, 1.F);
    return t * t * (3.F - 2.F * t);
}
} // namespace flight_detail

// Proposes the next fixed simulation pose. The caller resolves contact and
// commits position/grounded only if the swept carrier and rider paths clear.
// Initialize with a finite FlightState and positive, ordered tuning limits;
// in particular detachedAngle > stallAngle. Choose maxSpeed for the caller's sweep budget.
[[nodiscard]] inline FlightState step_flight_motion(FlightState state, FlightControls input,
                                                     const FlightTuning &t, float fixedSeconds) noexcept {
    if (!std::isfinite(fixedSeconds) || fixedSeconds <= 0.F || fixedSeconds > 1.F / 30.F)
        return state;
    using flight_detail::smooth_rise;
    using flight_detail::unit_axis;
    const auto dt = fixedSeconds;
    input.power = std::max(0.F, unit_axis(input.power));
    input.pitch = unit_axis(input.pitch);
    input.roll = unit_axis(input.roll);
    input.yaw = unit_axis(input.yaw);
    state.throttle = std::lerp(state.throttle, input.power, -std::expm1(-t.powerResponse * dt));
    if (state.throttle < .001F && input.power == 0.F)
        state.throttle = 0.F;
    const auto speed = length(state.velocity);
    const auto horizontal = std::hypot(state.velocity.x, state.velocity.z);
    const auto turnAuthority = smooth_rise(horizontal, 0.F, t.coordinationSpeed);
    auto targetPitch = state.grounded ?
        std::max(0.F, input.pitch) * t.groundPitchLimit :
        std::clamp(input.pitch * t.pitchLimit - t.stallPitchDrop * (1.F - turnAuthority),
                   -t.pitchLimit, t.pitchLimit);
    if (!state.grounded && state.velocity.y < 0.F && speed > .5F) {
        // A deep stall can leave the airflow far below the fuselage, even
        // with the stick centered. Let the nose fall toward the actual flight
        // path before blending back to the pilot's requested pitch.
        const auto pathPitch = std::atan2(state.velocity.y, horizontal);
        const auto recovery = smooth_rise(state.pitch - pathPitch, t.stallAngle, t.detachedAngle);
        const auto recoveryPitch = std::min(targetPitch,
            std::clamp(pathPitch + t.stallAngle * .55F, -t.stallRecoveryPitchLimit, 0.F));
        targetPitch = std::lerp(targetPitch, recoveryPitch, recovery * .8F);
    }
    const auto bankInput = std::abs(input.roll) > .01F ? input.roll : input.yaw * t.yawBankAssist;
    const auto targetBank = state.grounded ? 0.F : std::clamp(bankInput, -1.F, 1.F) * t.bankLimit * turnAuthority;
    state.pitch = std::lerp(state.pitch, targetPitch, -std::expm1(-t.pitchResponse * dt));
    state.bank = std::lerp(state.bank, targetBank, -std::expm1(-t.bankResponse * dt));

    auto frame = flight_frame(state);
    const auto forwardSpeed = std::max(0.F, dot(state.velocity, frame.forward));
    const auto attack = speed > .05F ? std::atan2(-dot(state.velocity, frame.up), forwardSpeed) : 0.F;
    const auto separation = smooth_rise(std::abs(attack), t.stallAngle, t.detachedAngle);
    const auto lift = std::clamp(t.liftAtZero + t.liftSlope * attack, -t.maxLiftCoefficient,
                                 t.maxLiftCoefficient) * std::lerp(1.F, t.stallLiftFactor, separation);
    const auto liftAccel = t.liftScale * forwardSpeed * forwardSpeed * lift;
    if (state.grounded) {
        // Nose-wheel steering on the ground; aerodynamic bank-to-turn in flight.
        state.heading += std::clamp(input.yaw + input.roll, -1.F, 1.F) * t.taxiTurnRate *
                         std::clamp(horizontal / t.taxiTurnSpeed, 0.F, 1.F) * dt;
        const auto longitudinal = state.throttle * t.thrust - t.rollFriction -
                                  t.parasiticDrag * speed * speed -
                                  (input.brake ? t.brakeDeceleration : 0.F);
        const auto groundSpeed = std::clamp(horizontal + longitudinal * dt, 0.F, t.maxSpeed);
        state.velocity = {std::sin(state.heading) * groundSpeed, 0.F,
                          -std::cos(state.heading) * groundSpeed};
        const auto surplusLift = liftAccel - t.gravity;
        if (!input.brake && state.pitch > t.liftoffPitch && surplusLift > 0.F) {
            state.grounded = false;
            state.velocity.y = surplusLift * dt;
        } else {
            // Allows falling off an edge if the contact layer finds no support.
            state.velocity.y = -t.gravity * dt;
        }
    } else {
        // Keep explicit pilot yaw independent of bank. A configurable amount
        // of bank assist above makes mouse-controlled turns feel coordinated.
        const auto bankTurn = t.gravity * std::tan(state.bank) / std::max(t.coordinationSpeed, horizontal);
        state.heading += (bankTurn + input.yaw * t.yawRate) * turnAuthority * (1.F - separation) * dt;
        frame = flight_frame(state);
        const auto along = speed > .05F ? state.velocity / speed : frame.forward;
        // Lift is perpendicular to travel, so it can't add kinetic energy.
        // Stall loses lift and adds drag instead of switching the plane to an
        // unrelated motion mode. Gravity can trade height back into airspeed.
        const auto liftDirection = normalized(frame.up - along * dot(frame.up, along));
        const auto drag = (t.parasiticDrag + t.inducedDrag * lift * lift +
                           t.stalledDrag * separation) * speed * speed;
        const auto acceleration = frame.forward * (t.thrust * state.throttle) +
                                  liftDirection * liftAccel - along * drag -
                                  frame.right * (t.sideDamping * dot(state.velocity, frame.right)) -
                                  Vec3{0.F, t.gravity, 0.F};
        state.velocity += acceleration * dt;
        const auto nextSpeed = length(state.velocity);
        if (nextSpeed > t.maxSpeed)
            state.velocity *= t.maxSpeed / nextSpeed;
    }
    state.heading = std::remainder(state.heading, 2.F * std::numbers::pi_v<float>);
    state.position += state.velocity * dt;
    return state;
}

} // namespace birch
