#pragma once

#include "birch/render.hpp"
#include "birch/world_play.hpp"

#include <algorithm>
#include <array>
#include <cmath>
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

// Small fixed-size rounded polygons in the existing native UI pass. Browser
// uses its own backdrop blur; this native fallback never samples scene pixels.
inline void hud_rounded_fill(DrawList &ui, float x, float y, float w, float h, float radius,
                             Color color) {
    if (w <= 0 || h <= 0)
        return;
    const float r = std::clamp(radius, 0.0F, std::min(w, h) * 0.5F);
    if (r == 0) {
        ui.rect(x, y, w, h, color);
        return;
    }
    const Vec3 mid{x + w * .5F, y + h * .5F, 0};
    const std::array<Vec3, 4> centers{{{x + w - r, y + r, 0},
                                       {x + w - r, y + h - r, 0},
                                       {x + r, y + h - r, 0},
                                       {x + r, y + r, 0}}};
    constexpr int segments = 4;
    constexpr float quarterTurn = 1.57079632679F;
    constexpr Vec3 normal{0, 0, 1};
    auto edge = [&](int corner, int segment) {
        const auto angle =
            (static_cast<float>(corner) - 1.F + static_cast<float>(segment) / segments) *
            quarterTurn;
        return centers[static_cast<std::size_t>(corner)] +
               Vec3{r * std::cos(angle), r * std::sin(angle), 0};
    };
    Vec3 previous = edge(3, segments);
    for (int corner = 0; corner < 4; ++corner) {
        for (int segment = 0; segment <= segments; ++segment) {
            const auto next = edge(corner, segment);
            ui.vertices.push_back({mid, normal, color});
            ui.vertices.push_back({previous, normal, color});
            ui.vertices.push_back({next, normal, color});
            previous = next;
        }
    }
}

inline void hud_card(DrawList &ui, float x, float y, float w, float h) {
    hud_rounded_fill(ui, x, y, w, h, 7, {.57F, .66F, .55F, .34F});
    hud_rounded_fill(ui, x + 1, y + 1, w - 2, h - 2, 6, {.038F, .073F, .064F, .77F});
}

} // namespace birch::app
