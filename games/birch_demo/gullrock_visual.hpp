#pragma once

#include "birch/weather.hpp"
#include <span>

namespace birch_demo::gullrock {

struct Tuft {
    birch::Vec3 root;
    float height, phase;
    unsigned seed;
    bool woodland{};
};

void append_grass(std::vector<birch::DrawVertex> &out, std::span<const Tuft> plants,
                  const birch::WeatherSample &weather, birch::Vec3 eye, birch::Vec3 aim, float time);

// Grass, gulls and the lens write world depth. The beam and breaking water
// blend over that surface. Both passes use the same committed weather sample.
void append(std::vector<birch::DrawVertex> &scene, std::vector<birch::DrawVertex> &translucent,
            const birch::WeatherSample &weather, birch::Vec3 eye, birch::Vec3 aim,
            double playSeconds, float night = 0.F);

} // namespace birch_demo::gullrock
