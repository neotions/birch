#pragma once

#include "birch/math.hpp"

#include <algorithm>
#include <cmath>
#include <type_traits>
#include <numbers>

namespace birch {

enum class AnimationCurve { linear, smooth, step };

// An immutable, two-key track. Multiple properties can share one playback
// phase; the engine never needs to know if a value is an angle, tint or light gain.
template<class T>
struct AnimationTrack {
    T from, to;
    AnimationCurve curve = AnimationCurve::linear;

    [[nodiscard]] constexpr T sample(float phase) const noexcept {
        const float u = phase > 0.F ? std::min(phase, 1.F) : 0.F;
        if constexpr (std::is_same_v<T, bool>) {
            return u < 1.F ? from : to;
        } else {
            if (curve == AnimationCurve::step || u == 0.F)
                return u == 1.F ? to : from;
            if (u == 1.F)
                return to;
            const float weight = curve == AnimationCurve::smooth ? u * u * (3.F - 2.F * u) : u;
            return from + (to - from) * weight;
        }
    }
};

// Presentation-only playback between the endpoints of a clip. The analytic
// critically damped response preserves position and velocity on retarget;
// sampling 30, 60 or 144 times per second does not change the trajectory.
// Rate is in inverse seconds, not progress per frame.
class AnimationPlayback {
  public:
    explicit AnimationPlayback(double rate) noexcept
        : rate_(std::isfinite(rate) && rate > 0.0 ? rate : 1.0) {}

    void reset(bool end = false) noexcept {
        target_ = source_ = end ? 1.0 : 0.0;
        velocity_ = seconds_ = 0.0;
    }

    void retarget(bool end) noexcept {
        const double target = end ? 1.0 : 0.0;
        if (target == target_)
            return;
        const auto point = evaluate();
        source_ = point.position;
        velocity_ = point.velocity;
        target_ = target;
        seconds_ = 0.0;
    }

    void advance(double seconds) noexcept {
        if (std::isfinite(seconds) && seconds > 0.0)
            seconds_ = std::min(seconds_ + seconds, 16.0 / rate_);
    }

    [[nodiscard]] float phase() const noexcept {
        return static_cast<float>(std::clamp(evaluate().position, 0.0, 1.0));
    }

  private:
    struct Sample { double position, velocity; };

    [[nodiscard]] Sample evaluate() const noexcept {
        const auto w = rate_ * seconds_;
        if (w >= 16.0 || (source_ == target_ && velocity_ == 0.0))
            return {target_, 0.0};
        const auto delta = source_ - target_;
        const auto a = velocity_ / rate_ + delta;
        const auto decay = std::exp(-w);
        return {target_ + (delta + a * w) * decay, (velocity_ - rate_ * a * w) * decay};
    }

    double rate_;
    double target_{}, source_{}, velocity_{}, seconds_{};
};

// Smooth retargeting of a cyclic angle using the shortest arc. Motion retains
// its velocity on reversal and integrates analytically over each frame.
class AnimatedAngle {
  public:
    explicit AnimatedAngle(float angle = 0.F) noexcept : value_(angle) {}

    void advance_towards(float angle, double seconds) noexcept {
        if (!std::isfinite(angle) || !std::isfinite(seconds) || seconds <= 0.0)
            return;
        constexpr double turn = 2.0 * std::numbers::pi;
        constexpr double rate = 18.0;
        const auto delta = -std::remainder(static_cast<double>(angle) - value_, turn);
        const auto w = rate * seconds;
        if (w >= 16.0) {
            value_ = std::remainder(static_cast<double>(angle), turn);
            velocity_ = 0.0;
            return;
        }
        const auto a = velocity_ / rate + delta;
        const auto decay = std::exp(-w);
        value_ = std::remainder(value_ - delta + (delta + a * w) * decay, turn);
        velocity_ = (velocity_ - rate * a * w) * decay;
    }
    [[nodiscard]] float value() const noexcept { return static_cast<float>(value_); }

  private:
    double value_, velocity_{};
};

// A looping clock for periodic tracks. Sampling the same time always gives
// the same phase; the caller controls when time advances.
class AnimationLoop {
  public:
    explicit AnimationLoop(double period) noexcept
        : period_(std::isfinite(period) && period > 0.0 ? period : 1.0) {}

    void advance(double seconds) noexcept {
        if (std::isfinite(seconds) && seconds > 0.0) {
            const double step = std::fmod(seconds, period_);
            const double remaining = period_ - elapsed_;
            elapsed_ = step >= remaining ? step - remaining : elapsed_ + step;
        }
    }

    [[nodiscard]] float phase() const noexcept {
        return static_cast<float>(elapsed_ / period_);
    }

  private:
    double period_, elapsed_{};
};

} // namespace birch
