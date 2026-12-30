#pragma once
#include "birch/render.hpp"
#include <algorithm>
#include <cmath>

namespace bittitan {

// The sled stays locked during ejection and the grapple. Follow the guide rails
// through the open gallery before pitching over towards the planet.
struct DropPod {
    using Vec3 = birch::Vec3;
    static constexpr int unlock = 98, ignition = unlock + 14, cut = ignition + 285;
    static constexpr Vec3 cradle{-123, 14.8F, 10};
    static constexpr Vec3 rail{0, .63F, .7766F};
    static constexpr Vec3 descent{.622F, -.55F, .557F};
    Vec3 position, direction, right, up;
    float time;

    explicit DropPod(int reel) : time(float(reel - ignition) / 60.F) {
        constexpr float burn = .8F, speed = 115, start = 2, duration = 1.05F;
        const float t = std::max(time, 0.F);
        const float run = speed * (t < burn ? .5F * t * t / burn : t - .5F * burn);
        const float turn = std::clamp((t - start) / duration, 0.F, 1.F);
        // Integrate the change in velocity to keep both position and speed
        // continuous at either end of the gravity turn.
        const float along =
            speed * (.5F * duration * turn * turn + std::max(0.F, t - start - duration));
        position = cradle + rail * (run - along) + descent * along;
        direction = normalized(rail + (descent - rail) * turn);
        const float tip = std::clamp((t - .09F) * 2.5F, 0.F, 1.F);
        const Vec3 normal{0, 0, 1};
        const auto axis = normalized(normal + (direction - normal) * (tip * tip * (3 - 2 * tip)));
        right = normalized(cross(Vec3{0, 1, 0}, axis));
        up = cross(axis, right);
    }

    Vec3 transform(Vec3 v) const {
        return right * v.x + up * v.y + cross(right, up) * v.z;
    }
};
} // namespace bittitan
