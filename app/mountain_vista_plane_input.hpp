#pragma once

#include "birch/flight_motion.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace birch::app {

// Relative desktop mouse motion is turned into a bounded attitude goal;
// the fixed-step flight controller, not the camera, moves the aircraft.
class VistaPlanePilot {
  public:
    void reset() noexcept { *this = {}; }

    void mouse(float dx, float dy, float heading, bool orbit, bool invert) noexcept {
        if (orbit || !std::isfinite(dx) || !std::isfinite(dy) || !std::isfinite(heading))
            return;
        settle_heading(heading);
        if (dx != 0.F) {
            const float previous = hasHeading_ ? std::remainder(targetHeading_ - heading, tau) : 0.F;
            const float demand = std::clamp(previous + dx * .0032F, -.88F, .88F);
            targetHeading_ = std::remainder(heading + demand, tau);
            headingDirection_ = std::copysign(1.F, demand);
            hasHeading_ = std::abs(demand) > headingEpsilon;
        }
        pitch_ = std::clamp(pitch_ + dy * (invert ? .0060F : -.0060F), -1.F, 1.F);
    }

    [[nodiscard]] FlightControls controls(float heading, bool powered, float roll) noexcept {
        settle_heading(heading);
        return {.power = powered ? 1.F : 0.F, .pitch = pitch_, .roll = roll,
                .yaw = hasHeading_ ? std::clamp(std::remainder(targetHeading_ - heading, tau) * 2.25F,
                                               -1.F, 1.F) : 0.F};
    }

  private:
    void settle_heading(float heading) noexcept {
        if (hasHeading_ && std::remainder(targetHeading_ - heading, tau) * headingDirection_ <= headingEpsilon)
            hasHeading_ = false;
    }

    static constexpr float tau = 2.F * std::numbers::pi_v<float>;
    static constexpr float headingEpsilon = .017F;
    float targetHeading_{}, headingDirection_{}, pitch_{};
    bool hasHeading_{};
};

} // namespace birch::app
