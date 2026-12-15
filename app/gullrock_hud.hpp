#pragma once

#include "birch/ui_style.hpp"
#include "birch/weather.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

namespace birch::app {

inline void draw_gullrock_hud(DrawList &ui, float width, float height, const WeatherSample &weather,
                              float speed, float windSpeed) {
    constexpr Color paper{.96F, .98F, .98F, 1}, sea{.52F, .9F, .82F, 1};
    constexpr Color amber{1.F, .79F, .39F, 1}, muted{.73F, .81F, .84F, 1};
    const float s = std::min({1.4F, width / 600, height / 620});
    const float x = 16 * s, y = height - 62 * s;
    const auto old = ui.text_style;
    ui.text_style = DrawList::TextStyle::modern;
    const auto label = [&](float left, const std::string &text, Color color) {
        ui.text(x + left * s, y + 15 * s, text, 1.48F * s, color);
    };
    const auto key = [&](float left, float size, const std::string &text) {
        ui::hud_rounded_fill(ui, x + left * s, y + 10 * s, size * s, 22 * s, 4 * s,
                             {.18F, .26F, .30F, 1});
        label(left + 5, text, paper);
    };
    ui::hud_rounded_fill(ui, x, y, 337 * s, 44 * s, 8 * s, {.025F, .066F, .088F, .91F});
    key(11, 27, "F5");
    label(45, "Weather", paper);
    char rate[12];
    std::snprintf(rate, sizeof(rate), "%gx", static_cast<double>(speed));
    const auto accent = speed > 1.5F ? amber : sea;
    label(108, rate, accent);
    key(150, 34, "F12");
    label(191, "Graphics", paper);
    label(267, std::to_string(std::lround(windSpeed)) + " m/s", muted);
    const float fraction = weather.seconds / static_cast<float>(weather.profile.periodSeconds);
    ui.rect(x + 10 * s, y + 39 * s, 317 * s, 2 * s, {.18F, .26F, .30F, 1});
    ui.rect(x + 10 * s, y + 39 * s, 317 * s * fraction, 2 * s, accent);
    ui.text_style = old;
}
} // namespace birch::app
