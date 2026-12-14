#pragma once

#include "knockwater_layout.hpp"

namespace dangerous_cavern::knockwater {

// The draw pass and the light picker share positions, even in a client
// without the simulation. Naturally luminous landmarks already have geometry.
enum class Beacon { post, caps, stone, landmark };
struct Glow {
    Beacon kind;
    Vec3 origin;
    float radius;
    Vec3 power;
};
inline constexpr Vec3 oil{2.10F, .99F, .31F}, spores{.28F, .85F, .71F},
    satin{.35F, .78F, 1.12F}, amethyst{.89F, .55F, 1.82F};
inline constexpr std::array caveLights{
    Glow{Beacon::post, {38, 167.65F, 109.8F}, 12, oil},
    Glow{Beacon::caps, {65, 164.48F, 105}, 6, spores},
    Glow{Beacon::stone, {85, 161.9F, 88}, 8, satin},
    Glow{Beacon::caps, {113, 158.48F, 87}, 5, spores},
    Glow{Beacon::caps, {163, 155.48F, 133}, 6, spores},
    Glow{Beacon::post, {185, 153.65F, 129}, 9, oil},
    Glow{Beacon::stone, {224, 149.9F, 84}, 9, satin},
    Glow{Beacon::stone, {246, 147.9F, 78}, 11, satin},
    Glow{Beacon::caps, {288, 144.48F, 104}, 6, spores},
    Glow{Beacon::post, {335, 145.65F, 122.5F}, 8, oil},
    Glow{Beacon::caps, {381, 140.48F, 81}, 5, spores},
    Glow{Beacon::post, {401, 141.65F, 104}, 9, oil},
    Glow{Beacon::landmark, {418, 142.5F, 101.5F}, 11, oil},
    Glow{Beacon::landmark, {421.4F, 143, 104.5F}, 14, oil},
    Glow{Beacon::landmark, {424, 142, 95.4F}, 11, oil},
    Glow{Beacon::landmark, {418, 142, 91}, 10, oil},
    Glow{Beacon::stone, {441, 140.9F, 77}, 9, satin},
    Glow{Beacon::stone, {454, 140.9F, 68}, 9, satin},
    Glow{Beacon::post, {443, 141.65F, 106.4F}, 10, oil},
    Glow{Beacon::caps, {451, 135.48F, 131}, 6, spores},
    Glow{Beacon::stone, {450, 135.9F, 169}, 8, satin},
    Glow{Beacon::caps, {429, 129.48F, 181}, 5, spores},
    Glow{Beacon::stone, {410, 124.9F, 159}, 9, satin},
    Glow{Beacon::post, {411, 125.65F, 140}, 9, oil},
    Glow{Beacon::caps, {382, 118.48F, 132}, 5, spores},
    Glow{Beacon::stone, {371, 108.9F, 173}, 7, satin},
    Glow{Beacon::caps, {388, 99.48F, 196}, 6, spores},
    Glow{Beacon::landmark, {406, 95.5F, 180}, 14, {.33F, 1.24F, 1.95F}},
    Glow{Beacon::landmark, {406, 123, 180}, 14, {.21F, .73F, 1.08F}},
    Glow{Beacon::landmark, {406, 140, 180}, 13, {.48F, .93F, 1.13F}},
    Glow{Beacon::caps, {398.4F, 94.48F, 182}, 5, spores},
    Glow{Beacon::stone, {409, 94.9F, 197}, 7, satin},
    Glow{Beacon::post, {407, 95.65F, 216}, 9, oil},
    Glow{Beacon::caps, {371, 94.48F, 239}, 7, spores},
    Glow{Beacon::stone, {322, 90.57F, 239}, 7, satin},
    Glow{Beacon::stone, {306, 89.9F, 208}, 10, satin},
    Glow{Beacon::caps, {268, 89.48F, 208}, 7, spores},
    Glow{Beacon::stone, {232, 84.9F, 186}, 8, satin},
    Glow{Beacon::caps, {190, 81.48F, 184}, 7, spores},
    Glow{Beacon::post, {136, 81.65F, 210}, 9, oil},
    Glow{Beacon::caps, {103, 79.48F, 221}, 5, spores},
    Glow{Beacon::caps, {68, 73.48F, 266}, 4, spores},
    Glow{Beacon::caps, {100, 70.48F, 294}, 6, spores},
    Glow{Beacon::landmark, {116,71.61F,295.89F}, 6.4F, {.79F,.58F,1.46F}},
    Glow{Beacon::landmark, {116.25F,72.4F,301.5F}, 7.8F, {.32F,.58F,.87F}},
    Glow{Beacon::caps, {143, 70.48F, 296}, 5, spores},
    Glow{Beacon::stone, {185, 60.9F, 244}, 7, amethyst},
    Glow{Beacon::caps, {242, 56.48F, 265}, 5, spores},
    Glow{Beacon::stone, {270, 56.9F, 263}, 8, amethyst},
    Glow{Beacon::stone, {334, 48.9F, 282}, 7, amethyst},
    Glow{Beacon::stone, {365, 39.9F, 247}, 8, amethyst},
    Glow{Beacon::landmark, {390, 42, 246.8F}, 14, amethyst},
    Glow{Beacon::landmark, {410, 42, 243.2F}, 14, amethyst},
    Glow{Beacon::stone, {400, 36.9F, 254}, 10, satin},
    Glow{Beacon::stone, {400, 36.9F, 236}, 10, satin},
    Glow{Beacon::stone, {433, 36.9F, 244}, 9, amethyst},
    Glow{Beacon::landmark, {475, 25, 241}, 6, {.18F, .89F, 1.32F}},
    Glow{Beacon::landmark, {478.7F, 27.7F, 245}, 18, {1.32F, .78F, 3.F}},
    Glow{Beacon::landmark, {478.1F, 30.4F, 245}, 10, {.28F, .84F, 1.35F}},
};
} // namespace dangerous_cavern::knockwater
