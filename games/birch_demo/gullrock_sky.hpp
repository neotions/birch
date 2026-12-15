#pragma once

#include "gullrock_weather.hpp"

#include <algorithm>
#include <cmath>

namespace birch_demo::gullrock {
// The landmarks and strikes share world coordinates. A bolt stays over
// the same patch of water as the observer walks or turns.
inline void lightning(std::vector<birch::DrawVertex> &out, birch::Vec3 eye, std::size_t strike,
                      float intensity) {
    using namespace birch;
    constexpr std::array sites{Vec3{126, 10, 211}, Vec3{117, 10, 118}, Vec3{122, 10, 244},
                               Vec3{125, 10, 146}};
    static_assert(sites.size() == lightningSeconds.size());
    const Vec3 foot = sites[strike];
    const float sign = strike % 2 == 0 ? 1.F : -1.F;
    const auto section = [&](Vec3 a, Vec3 b, float width) {
        const auto across = normalized(cross(b - a, eye - a));
        for (float scale : {4.F, 1.F}) {
            const auto side = across * (width * scale);
            const Color color{.81F, .91F, 1.F, intensity * (scale > 1.F ? .2F : .98F)};
            for (Vec3 p : {a - side, a + side, b + side, b + side, b - side, a - side})
                out.push_back({p, kEmissiveWorldNormal, color});
        }
    };
    constexpr std::array<Vec3, 12> trail{{{0, 0, 0},
                                          {1, 9, 5},
                                          {-1, 13, 4},
                                          {0, 21, 10},
                                          {-1, 19, 5},
                                          {0, 28, 9},
                                          {3, 33, 7},
                                          {0, 43, 15},
                                          {0, 42, 10},
                                          {1, 53, 18},
                                          {0, 59, 15},
                                          {-2, 80, 23}}};
    const auto point = [&](Vec3 offset) {
        return foot + Vec3{offset.x, offset.y, sign * offset.z};
    };
    for (std::size_t i = 1; i < trail.size(); ++i)
        section(point(trail[i - 1]), point(trail[i]), .17F);
    const auto fork = point({1, 25, -1});
    section(point(trail[6]), fork, .085F);
    section(fork, point({2, 19, -4}), .06F);
}

inline void storm_sky(birch::Atmosphere &sky, std::vector<birch::DrawVertex> &translucent,
                      const birch::WeatherSample &weather, birch::Vec3 eye, float night) {
    // Keep the time-dependent sunset and moonlight when the bank rolls in.
    const auto fair = sky;
    sky = weather.shade(fair);
    const float cloud = weather.overcast;
    for (unsigned i = 0; i < 3; ++i) {
        sky.horizon[i] *= 1.F - .85F * cloud * night;
        sky.zenith[i] *= 1.F - .90F * cloud * night;
    }
    sky.horizon[3] += fair.horizon[3] * .28F * cloud;
    sky.key[3] += fair.key[3] * .15F * cloud;

    // A single soft pulse per event. There is no repeated strobe, even
    // when the preview is accelerated. Thunder follows on the same clock.
    for (std::size_t i = 0; i < lightningSeconds.size(); ++i) {
        const float dt = weather.seconds - lightningSeconds[i];
        if (dt < 0 || dt >= 2)
            continue;
        const float strength = std::clamp(dt * 6.F, 0.F, 1.F) * std::exp(-2.F * dt);
        if (dt < .75F)
            lightning(translucent, eye, i, std::min(1.F, strength * 1.6F) * (1.F - dt / .75F));
        constexpr std::array tint{.63F, .78F, 1.F};
        for (unsigned c = 0; c < 3; ++c) {
            const float flash = strength * tint[c];
            sky.zenith[c] += .14F * flash;
            sky.horizon[c] += .18F * flash;
            sky.ambient[c] += .22F * flash;
        }
    }
}
} // namespace birch_demo::gullrock
