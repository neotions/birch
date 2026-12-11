#pragma once
#include "birch/animation.hpp"
#include <array>

namespace kilnfall {
// Contact positions are world-space. Only one diagonal pair swings at a time;
// stationary feet stay on the deck as the hip translates and the turret turns.
struct WalkerPose {
    std::array<birch::Vec3, 4> sole{}, start{}, goal{};
    float phase{}, shift{}, compression{};
    int group{}, settle{};
    bool stepping{}, initialized{};
    bool advance(birch::Vec3 feet, float yaw, float height, birch::Vec3 velocity, bool four) {
        const int count = four ? 4 : 2;
        const float c = std::cos(yaw), s = std::sin(yaw);
        std::array<birch::Vec3, 4> ideal{};
        bool needsStep = false;
        const auto moving = [&](int i) { return ((i % 2) ^ (i / 2)) == group; };
        for (int i = 0; i < count; ++i) {
            float x = (i % 2 ? 1.F : -1.F) * height * (four ? .215F : .165F),
                  z = four ? (i / 2 ? 1.F : -1.F) * height * .145F : 0.F;
            ideal[i] = feet + birch::Vec3{x * c - z * s, .05F, x * s + z * c};
            if (!initialized)
                sole[i] = ideal[i];
            needsStep |= birch::lengthSquared(sole[i] - ideal[i]) > height * height * .012F;
        }
        initialized = true;
        if (!stepping && needsStep && settle == 0) {
            stepping = true;
            phase = 0;
            for (int i = 0; i < count; ++i)
                if (moving(i)) {
                    start[i] = sole[i];
                    goal[i] = ideal[i] + birch::Vec3{velocity.x, 0, velocity.z} * .29F;
                }
        }
        bool contact = false;
        if (stepping) {
            phase = std::min(1.F, phase + (four ? .048F : .054F));
            float u =
                birch::AnimationTrack<float>{0, 1, birch::AnimationCurve::smooth}.sample(phase);
            for (int i = 0; i < count; ++i)
                if (moving(i)) {
                    sole[i] = birch::lerp(start[i], goal[i], u);
                    sole[i].y += std::sin(phase * 3.14159265F) * height * .11F;
                }
            shift = (group ? 1.F : -1.F) * std::sin(phase * 3.14159265F) * height * .025F;
            if (phase >= 1) {
                stepping = false;
                group = 1 - group;
                contact = true;
                compression = height * .026F;
                settle = 2;
            }
        } else {
            settle = std::max(0, settle - 1);
            shift *= .85F;
        }
        compression *= .82F;
        return contact;
    }
};
} // namespace kilnfall
