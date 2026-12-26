#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace birch::cloud_coverage {
// One R8 tile per renderer. Only the shape is static. The bank still moves,
// rises, receives light and intersects the scene in the fragment shader.
inline constexpr unsigned edge = 1024;
inline constexpr float period = 16.F; // matches billows() in scene.frag

inline float fract(float v) { return v - std::floor(v); }
inline float smooth(float t) { return t * t * (3.F - 2.F * t); }
inline float mix(float a, float b, float t) { return a + (b - a) * t; }

inline float lattice(float x, float y) {
    const float a = fract(x * .1031F), b = fract(y * .1031F);
    const float q = a * (b + 33.33F) + b * (a + 33.33F) + a * (a + 33.33F);
    return fract(((a + q) + (b + q)) * (a + q));
}

inline float noise(float x, float y) {
    const float i = std::floor(x), j = std::floor(y);
    const float u = smooth(x - i), v = smooth(y - j);
    return mix(mix(lattice(i, j), lattice(i + 1, j), u),
               mix(lattice(i, j + 1), lattice(i + 1, j + 1), u), v);
}

// Rotate and warp each successive octave by the height already accumulated.
inline float height(float x, float y) {
    const auto turn = [&] {
        const float next = 1.64F * x - 1.25F * y;
        y = 1.25F * x + 1.64F * y;
        x = next;
    };
    float n = noise(x, y);
    turn();
    n += .5F * noise(x + .8F * n, y + .8F * n);
    turn();
    n += .25F * noise(x - n, y - n);
    turn();
    n += .125F * noise(x + n, y + n);
    turn();
    return n + .07F * noise(x - n, y - n) - .035F;
}

inline void bake(std::uint8_t *dst) {
    // Crossfade the last cell on each axis into its periodic neighbour.
    // Evaluate at texel centres so linear repeat filtering crosses both seams.
    const auto coord = [](unsigned i) { return ((i + .5F) / edge - .5F) * period; };
    constexpr float start = period * .5F - 1.F;
    for (unsigned j = 0; j < edge; ++j) {
        const float y = coord(j);
        for (unsigned i = 0; i < edge; ++i) {
            const float x = coord(i);
            const auto row = [x](float v) {
                const float h = height(x, v);
                return x > start ? mix(h, height(x - period, v), smooth(x - start)) : h;
            };
            float h = row(y);
            if (y > start)
                h = mix(h, row(y - period), smooth(y - start));
            *dst++ = static_cast<std::uint8_t>(std::clamp(h * 127.5F + .5F, 0.F, 255.F));
        }
    }
}
} // namespace birch::cloud_coverage
