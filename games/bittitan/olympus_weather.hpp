#pragma once

#include "birch/math.hpp"
#include <algorithm>
#include <cmath>

namespace bittitan::olympus {
struct Storm {
    float seconds, height, slope, immersion, gale;
};

// A gust lifts the inversion up the face and over the lip. Use the same
// simulation clock and local altitude for the scatter, grit and suit audio.
inline Storm weather(int tick, birch::Vec3 eye) {
    const float t = tick / 60.F;
    const float phase = std::fmod(t, 126.F);
    const auto ramp = [](float x) {
        const float u = std::clamp(x, 0.F, 1.F);
        return u * u * (3.F - 2.F * u);
    };
    const float lift = ramp((phase - 14.F) / 52.F) * (1.F - ramp((phase - 79.F) / 39.F));
    const float height = 544.F + 906.F * lift + 26.F * std::sin(t * .53F);
    const float slope = .022F + .18F * lift * (1.F - lift);
    const float immersion = ramp((height - slope * eye.z - eye.y + 54.F) / 308.F);
    const float gust = .78F + .13F * std::sin(t * 1.9F) + .09F * std::cos(t * 3.7F);
    return {t, height, slope, immersion, gust * (.08F + .28F * lift + .64F * immersion)};
}
} // namespace bittitan::olympus
