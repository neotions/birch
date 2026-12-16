#pragma once
#include "birch/animation.hpp"
#include <array>

namespace bittitan {
inline constexpr float stepSeconds = 1.F / 60.F;
inline constexpr float walkerRunScale = 1.85F;

// Contact positions are world-space. Only one diagonal pair swings at a time;
// stationary feet stay on the deck as the hip translates and the turret turns.
struct WalkerPose {
    std::array<birch::Vec3, 4> sole{}, start{}, goal{};
    std::array<float, 4> solePitch{};
    float phase{}, shift{}, compression{}, lean{};
    int group{};
    bool stepping{}, initialized{};
    bool advance(birch::Vec3 feet, float yaw, float height, birch::Vec3 velocity, bool four,
                 float walkSpeed = 0.F) {
        const int count = four ? 4 : 2;
        const float c = std::cos(yaw), s = std::sin(yaw);
        const birch::Vec3 travel{velocity.x, 0, velocity.z};
        const birch::Vec3 forward{s, 0, -c};
        if (walkSpeed > 0 && initialized) {
            const float run = (dot(travel, forward) / walkSpeed - 1.F) / (walkerRunScale - 1.F);
            lean = std::lerp(lean, std::clamp(run, 0.F, 1.F) * (four ? -.07F : -.14F), .27F);
        }
        const float pace = birch::length(travel) / height;
        // Quicker foot exchanges keep a running hip within reach of its planted foot.
        const float cadence = std::clamp(2.F + 1.7F * pace, 2.8F, 6.F);
        std::array<birch::Vec3, 4> ideal{};
        bool needsStep = initialized && pace > .3F;
        const auto moving = [&](int i) { return ((i % 2) ^ (i / 2)) == group; };
        for (int i = 0; i < count; ++i) {
            float x = (i % 2 ? 1.F : -1.F) * height * (four ? .215F : .165F),
                  z = four ? (i / 2 ? 1.F : -1.F) * height * .145F : 0.F;
            ideal[i] = feet + birch::Vec3{x * c - z * s, .05F, x * s + z * c};
            if (!initialized)
                sole[i] = ideal[i];
            needsStep |= birch::lengthSquared(sole[i] - ideal[i]) > height * height * .0064F;
        }
        initialized = true;
        if (!stepping && needsStep) {
            stepping = true;
            phase = 0;
            for (int i = 0; i < count; ++i)
                if (moving(i))
                    start[i] = sole[i];
        }
        bool contact = false;
        if (stepping) {
            const bool first = phase == 0;
            phase = std::min(1.F, phase + stepSeconds * cadence);
            const float u =
                birch::AnimationTrack<float>{0, 1, birch::AnimationCurve::smooth}.sample(phase);
            const float swing = phase < 1.F ? std::sin(phase * 3.14159265F) : 0.F;
            const float lift = height * std::clamp(.045F + .03F * pace, .045F, .105F);
            for (int i = 0; i < count; ++i)
                if (moving(i)) {
                    // Land half a step ahead. Adjust only the swinging foot when
                    // braking or changing direction, leaving its partner locked.
                    const auto target = ideal[i] + travel * ((1.5F - phase) / cadence);
                    goal[i] = first ? target : birch::lerp(goal[i], target, .38F);
                    sole[i] = birch::lerp(start[i], goal[i], u);
                    sole[i].y += swing * swing * lift;
                    // Roll a swinging foot in its direction of travel. Keep
                    // enough toe clearance and come back flat at contact.
                    const float stride = dot(goal[i] - start[i], forward) / height;
                    solePitch[i] = -std::clamp(stride * 1.6F, -1.F, 1.F) * swing * swing *
                                   (3.F * lift / height);
                }
            shift = (group ? -1.F : 1.F) * swing * height * (four ? .006F : .014F);
            compression = std::lerp(compression, (1.F - swing) * lift * .24F, .45F);
            if (phase >= 1) {
                stepping = false;
                group = 1 - group;
                contact = true;
            }
        } else {
            shift = 0.F;
            compression *= .78F;
        }
        return contact;
    }
};
} // namespace bittitan
