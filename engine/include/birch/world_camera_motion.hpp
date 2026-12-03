#pragma once
#include "birch/physics.hpp"

namespace birch {
// Presentation state sampled from resolved movement at the World fixed tick.
// Reset on teleport so a discontinuity cannot become a stride or landing.
class WorldCameraMotion {
  public:
    void advance(Vec3 travel, bool wasGrounded, bool grounded, MotorInput input,
                 float verticalSpeed, float dt) {
        // Ease the eye across discrete stair heights without delaying jumps or falls.
        stepOffset_ *= .87F;
        if (wasGrounded && !input.jump_pressed && travel.y > 0 && travel.y < .45F)
            stepOffset_ = std::max(-.34F, stepOffset_ - travel.y);
        const float distance = std::hypot(travel.x, travel.z);
        float targetBob = 0;
        if (grounded && input.sprint && distance > .001F) {
            stride_ = std::fmod(stride_ + distance * 3.5F, 6.2831853F);
            targetBob = .012F * std::sin(stride_);
        }
        bob_ += .18F * (targetBob - bob_);
        if (!grounded)
            fallSpeed_ = std::max(fallSpeed_, -verticalSpeed);
        else {
            if (!wasGrounded && fallSpeed_ > 2.F) {
                landingDepth_ = std::min(.028F, fallSpeed_ * .0025F);
                landingTime_ = .18F;
            }
            fallSpeed_ = 0;
        }
        landingTime_ = std::max(0.F, landingTime_ - dt);
        offset_ = stepOffset_ + bob_ - landingDepth_ * std::sin(3.14159265F * landingTime_ / .18F);
    }
    float offset() const noexcept {
        return offset_;
    }

  private:
    float stepOffset_{}, stride_{}, bob_{}, fallSpeed_{}, landingTime_{}, landingDepth_{},
        offset_{};
};
} // namespace birch
