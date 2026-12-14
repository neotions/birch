#pragma once

#include "../../app/world_settings.hpp"

#include <algorithm>
#include <cmath>

namespace dangerous_cavern {

// Birch drives the stride from resolved travel at the motor tick. Only its
// visual amplitude and fade depend on Dangerous Cavern's presentation.
class WalkBob {
  public:
    using Mode = birch::app::WalkingBob;
    Mode mode{Mode::normal};

    void begin_frame(bool active, bool aiming, double seconds) noexcept {
        // A scripted camera or an equipment preview can skip sample entirely.
        rendered_ = 0.F;
        if (!active || mode == Mode::off) {
            amplitude_ = 0.F;
            return;
        }
        const float peak = mode == Mode::subtle ? .004F : .010F;
        const float mix = -std::expm1(-18.F * static_cast<float>(std::max(0., seconds)));
        amplitude_ = std::lerp(amplitude_, aiming ? 0.F : peak, mix);
    }

    [[nodiscard]] float sample(float stride) const noexcept {
        rendered_ = std::clamp(stride, -1.F, 1.F) * amplitude_;
        return rendered_;
    }

    // The renderer hands the displaced eye back for aim feedback. Undo only
    // this frame's decoration, keeping network interpolation and stair motion.
    [[nodiscard]] float aim_height(float renderedHeight) const noexcept {
        return renderedHeight - rendered_;
    }

  private:
    float amplitude_{};
    mutable float rendered_{};
};

} // namespace dangerous_cavern
