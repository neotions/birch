#pragma once

#include "birch/render.hpp"
#include "birch/world_play.hpp"

#include <cstdio>
#include <string>

namespace birch::app {

inline constexpr double hud_mib(std::size_t bytes) {
    return static_cast<double>(bytes) / (1024.0 * 1024.0);
}

inline std::string hud_coordinates(Vec3 feet) {
    char text[100]{};
    std::snprintf(text, sizeof(text), "X %.1f  Y %.1f  Z %.1f m", static_cast<double>(feet.x),
                  static_cast<double>(feet.y), static_cast<double>(feet.z));
    return text;
}

inline std::string hud_garden(const WorldPlay &play) {
    // This inspector must not settle the plot. The simulation owns catch-up.
    if (!play.plot_visible())
        return "Garden: unloaded, settles on return";
    std::string text = "Garden: fixed-point growth";
    for (unsigned half = 0; half < 2; ++half) {
        text += half == 0 ? "\nPlot A stages:" : "\nPlot B stages:";
        for (std::size_t crop = 0; crop < play.definition().plant_positions()[half].size(); ++crop)
            text += " " + std::to_string(play.garden().stage(half, crop));
    }
    return text;
}

inline std::string hud_growth_rule() {
    return "Dry " + std::to_string(kWorldCrop.dryPerTick) + " / wet " +
           std::to_string(kWorldCrop.wetPerTick) + " units per tick";
}

} // namespace birch::app
