#pragma once

#include "birch/render.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace birch::ui {

inline constexpr Color ui_neutral(float shade, float opacity) {
    return {shade, shade, shade, opacity};
}

// Shared native UI surfaces use neutral charcoal. Color belongs to content,
// such as map tiles and meter fills, rather than the surfaces behind it.
inline constexpr Color panelBackground = ui_neutral(.065F, .82F);
inline constexpr Color panelBorder = ui_neutral(.59F, .34F);
inline constexpr Color panelInset = ui_neutral(.16F, .76F);
inline constexpr Color panelAction = ui_neutral(.31F, .90F);

inline float bounded_fraction(float current, float maximum) {
    if (!std::isfinite(current) || !std::isfinite(maximum) || maximum <= 0.F)
        return 0.F;
    return std::clamp(current / maximum, 0.F, 1.F);
}

inline void draw_value_bar(DrawList &ui, float x, float y, float width, std::string_view label,
                           std::string_view amount, float current, float maximum, Color fill) {
    constexpr Color text{.93F, .96F, .91F, 1.F};
    constexpr float textScale = 1.35F;
    ui.text(x, y, std::string(label), textScale, text);
    ui.text(x + width - ui.text_width(amount, textScale), y, std::string(amount), textScale, text);
    ui.rect(x, y + 15.F, width, 7.F, panelInset);
    const auto filled = (width - 2.F) * bounded_fraction(current, maximum);
    if (filled > 0.F)
        ui.rect(x + 1.F, y + 16.F, filled, 5.F, fill);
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
    hud_rounded_fill(ui, x, y, w, h, 7, panelBorder);
    hud_rounded_fill(ui, x + 1, y + 1, w - 2, h - 2, 6, panelBackground);
}

} // namespace birch::ui
