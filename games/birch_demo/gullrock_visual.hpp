#pragma once

#include "birch/weather.hpp"
#include "birch/column_runtime.hpp"
#include <span>

namespace birch_demo::gullrock {

struct Tuft {
    birch::Vec3 root;
    float height, phase;
    unsigned seed;
    bool woodland{};
};

struct GrassView {
    float range{31.F};     // Metres to the last visible tufts.
    bool preserveHeight{}; // Keep the stalk and seed head at every detail level.
};

void append_grass(std::vector<birch::DrawVertex> &out, std::span<const Tuft> plants,
                  const birch::WeatherSample &weather, birch::Vec3 eye, birch::Vec3 aim, float time,
                  GrassView view = {});

// Grass, gulls and the lens write world depth. The beam and breaking water
// blend over that surface. Both passes use the same committed weather sample.
// Exposed sea along the west side of a world. Closed channels beyond
// surfLimitX retain the ordinary liquid surface.
struct WestCoast {
    float level, worldWidth, surfLimitX;
    birch::Vec3 flockOffset;
};
void append_coast(std::vector<birch::DrawVertex> &scene, std::vector<birch::DrawVertex> &out,
                  const birch::ColumnRuntime &terrain, const birch::WeatherSample &weather,
                  birch::Vec3 eye, birch::Vec3 aim, float night, WestCoast shore);

void append_beacon(std::vector<birch::DrawVertex> &scene, std::vector<birch::DrawVertex> &out,
                   birch::Vec3 lens, birch::Vec3 eye, float clouds, float time, float night);
void append(std::vector<birch::DrawVertex> &scene, std::vector<birch::DrawVertex> &translucent,
            const birch::WeatherSample &weather, birch::Vec3 eye, birch::Vec3 aim,
            double playSeconds, float night = 0.F);

} // namespace birch_demo::gullrock
