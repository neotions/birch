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

// The track and its fill share a silhouette. The optional one-pixel rim sits
// outside the measured width so it never changes the indicated amount.
inline void hud_meter(DrawList &draw, float x, float y, float width, float height,
                      float fraction, Color track, Color fill, bool rounded);

// A soft edge is drawn once, outside the face. A full second fill for
// the border would change the opacity of the entire translucent panel.
inline void soft_panel(DrawList &draw, float x, float y, float w, float h, float left, float right,
                       Color face, Color edge, float feather) {
    const Vec3 normal{0, 0, 1};
    const DrawVertex center{{x + w * .5F, y + h * .5F, 0}, normal, face};
    constexpr int steps = 6;
    const auto point = [&](int i, float offset, Color color) {
        const int corner = i / (steps + 1);
        const float radius = corner < 2 ? right : left;
        const float angle = (corner - 1.F + float(i % (steps + 1)) / steps) * 1.57079633F;
        const float cx = corner < 2 ? x + w - radius : x + radius;
        const float cy = corner == 1 || corner == 2 ? y + h - radius : y + radius;
        return DrawVertex{
            {cx + (radius + offset) * std::cos(angle), cy + (radius + offset) * std::sin(angle), 0},
            normal,
            color};
    };
    Color clear = edge;
    clear.a = 0;
    constexpr int count = 4 * (steps + 1);
    auto inner = point(count - 1, -feather, face);
    auto outer = point(count - 1, feather, clear);
    for (int i = 0; i < count; ++i) {
        const auto a = point(i, -feather, face), b = point(i, feather, clear);
        draw.vertices.insert(draw.vertices.end(), {center, inner, a, inner, outer, b, inner, b, a});
        if (edge != face) {
            auto u = inner, v = a;
            u.color = v.color = edge;
            auto l = point((i + count - 1) % count, -3 * feather, clear);
            auto r = point(i, -3 * feather, clear);
            draw.vertices.insert(draw.vertices.end(), {u, outer, b, u, b, v, u, v, r, u, r, l});
        }
        inner = a;
        outer = b;
    }
}

inline void glass_card(DrawList &draw, float x, float y, float w, float h) {
    draw.blurRegions.push_back({x, y, w, h, 7});
    soft_panel(draw, x, y, w, h, 7, 7, ui_neutral(.065F, .30F), ui_neutral(1, .14F), .28F);
}

inline void segmented_meter(DrawList &draw, float x, float y, float width, float height,
                            float fraction, int count, Color fill) {
    if (count <= 0 || count > 256 || width <= 0 || height <= 0)
        return;
    const int active = int(std::round(bounded_fraction(fraction, 1.F) * count));
    const float gap = std::min(1.05F, width / count * .3F);
    const float pitch = (width + gap) / count, slot = pitch - gap;
    const float end = std::min(height, slot) * .5F, inner = std::min(end, 1.F);
    for (int i = 0; i < count; ++i) {
        const auto color = i < active ? fill : ui_neutral(.64F, .48F);
        soft_panel(draw, x + i * pitch, y, slot, height, i ? inner : end,
                   i + 1 == count ? end : inner, color, color, std::min(.26F, inner * .5F));
    }
}

// Value hierarchy can be reused by games without adopting a demo's palette.
struct ValueStyle {
    DrawList::TextStyle face = DrawList::TextStyle::modern;
    Color label{.79F, .79F, .79F, 1.F}, value{.97F, .97F, .97F, 1.F}, unit{.73F, .73F, .73F, 1.F};
    float label_scale{1.46F}, value_scale{2.16F}, unit_scale{1.42F};
    float scale{1.F}, bar_height{5.F};
    bool rounded{}, shadow{};
    int segments{};
};

inline void draw_value_bar(DrawList &ui, float x, float y, float width, std::string_view label,
                           std::string_view amount, float current, float maximum, Color fill,
                           ValueStyle style = {}) {
    if (width <= 4.F) return;
    const auto previous = ui.text_style;
    ui.text_style = style.face;
    style.label_scale *= style.scale;
    style.value_scale *= style.scale;
    style.unit_scale *= style.scale;
    const auto divider = amount.find('/');
    const auto primary = amount.substr(0, divider);
    const auto unit = divider == std::string_view::npos ? std::string{} :
        " / " + std::string(amount.substr(divider + 1));
    const auto maxAmount = width * .60F;
    const auto digits = std::max(1.F, ui.text_width(primary, style.value_scale) +
                                      ui.text_width(unit, style.unit_scale));
    const auto fit = std::min(1.F, maxAmount / digits);
    const auto keyScale = fit * style.value_scale, unitScale = fit * style.unit_scale;
    const auto unitWidth = ui.text_width(unit, unitScale);
    const auto numberX = x + width - unitWidth - ui.text_width(primary, keyScale);
    const auto labelScale = std::min(style.label_scale,
        std::max(1.F, numberX - x - 5.F) / std::max(1.F, ui.text_width(label, 1.F)));
    const auto baseline = y + std::round(4.F * style.scale);
    if (style.shadow) {
        const auto shade = ui_neutral(0.F, .8F);
        ui.text(x, baseline + .8F, std::string(label), labelScale, shade);
        ui.text(numberX, y + .8F, std::string(primary), keyScale, shade);
        ui.text(x + width - unitWidth, baseline + .8F, unit, unitScale, shade);
    }
    ui.text(x, baseline, std::string(label), labelScale, style.label);
    ui.text(numberX, y, std::string(primary), keyScale, style.value);
    ui.text(x + width - unitWidth, baseline, unit, unitScale, style.unit);
    const auto barY = y + std::round(21.F * style.scale);
    const auto barHeight = std::round(style.bar_height * style.scale);
    const float fraction = bounded_fraction(current, maximum);
    if (style.segments > 0 && style.segments <= 256)
        segmented_meter(ui, x, barY, width, barHeight, fraction, style.segments, fill);
    else
        hud_meter(ui, x, barY, width, barHeight, fraction, panelInset, fill, style.rounded);
    ui.text_style = previous;
}

// Small fixed-size rounded polygons in the existing native UI pass.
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

inline void hud_meter(DrawList &draw, float x, float y, float width, float height,
                      float fraction, Color track, Color fill, bool rounded) {
    if (!(width > 0.F && height > 0.F))
        return;
    const float radius = rounded ? height * .5F : 0.F;
    if (rounded)
        hud_rounded_fill(draw, x - 1.F, y - 1.F, width + 2.F, height + 2.F, radius + 1.F, panelBorder);
    hud_rounded_fill(draw, x, y, width, height, radius, track);
    const float filled = width * bounded_fraction(fraction, 1.F);
    // A sliver narrower than the cap must also shrink vertically to stay inside it.
    const float h = rounded ? std::min(height, filled) : height;
    hud_rounded_fill(draw, x, y + (height - h) * .5F, filled, h, radius, fill);
}

inline void hud_card(DrawList &ui, float x, float y, float w, float h) {
    hud_rounded_fill(ui, x, y, w, h, 7, panelBorder);
    hud_rounded_fill(ui, x + 1, y + 1, w - 2, h - 2, 6, panelBackground);
}

} // namespace birch::ui
