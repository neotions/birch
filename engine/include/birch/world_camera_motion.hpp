#pragma once
#include "birch/physics.hpp"

namespace birch {
// Presentation state sampled from resolved movement at the World fixed tick.
// Reset on teleport so a discontinuity cannot become a stride or landing.
class WorldCameraMotion {
  public:
    void advance(Vec3 travel, bool wasGrounded, bool grounded, MotorInput input,
                 float verticalSpeed, float dt) {
        // A one-block tread changes the collider height at once. Feedback only
        // when both ticks were supported; jumps and open gaps stay physical.
        constexpr float settleSeconds = .058F;
        constexpr float maxStep = .42F;
        stepOffset_ *= std::exp(-dt / settleSeconds);
        if (wasGrounded && grounded && !input.jump_pressed && std::abs(travel.y) <= maxStep)
            stepOffset_ = std::clamp(stepOffset_ - travel.y, -maxStep, maxStep);
        const float distance = std::hypot(travel.x, travel.z);
        float targetBob = 0, targetWalk = 0;
        if (grounded && distance > .001F) {
            stride_ = std::fmod(stride_ + distance * 3.5F, 6.2831853F);
            if (input.sprint)
                targetBob = .012F * std::sin(stride_);
            else if (wasGrounded && (input.direction.x != 0.F || input.direction.z != 0.F))
                targetWalk = std::sin(stride_);
        }
        walk_ += .18F * (targetWalk - walk_);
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
    // Normalized stride for games that opt into walking motion. Keep the
    // additional displacement out of eye queries and character simulation.
    float walking_stride() const noexcept { return walk_; }

  private:
    float stepOffset_{}, stride_{}, bob_{}, walk_{}, fallSpeed_{}, landingTime_{}, landingDepth_{},
        offset_{};
};
} // namespace birch
