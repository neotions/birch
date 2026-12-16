#pragma once

#include "birch/ui_style.hpp"
#include <cstdio>

namespace birch::app {
inline constexpr Color debugBlue{.53F, .80F, 1.F, 1.F}, debugMint{.53F, .90F, .75F, 1.F};
inline constexpr Color debugAmber{1.F, .72F, .40F, 1.F}, debugInk{.94F, .96F, .98F, 1.F};

struct MetricHistory {
    static constexpr std::size_t size = 120;
    std::array<float, size> values{};
    std::size_t next{}, count{};
    void add(float value) {
        values[next] = value;
        next = (next + 1) % size;
        count = std::min(count + 1, size);
    }
    float p95() const {
        if (!count) return 0;
        auto sorted = values;
        const auto k = (95 * count - 1) / 100;
        std::nth_element(sorted.begin(), sorted.begin() + k, sorted.begin() + count);
        return sorted[k];
    }
};

// Both clients draw through the same HUD atlas and rounded menu surfaces.
struct DebugPanel {
    DrawList &draw;
    float x, y, width;
    float scale{1.F};

    void box(float height) const {
        ui::hud_card(draw, x, y, width, height * scale);
    }
    void line(float offset, const std::string &text, Color ink = debugInk, float font = 1.35F) const {
        const auto fit = (width - 22) / std::max(1.F, draw.text_width(text, 1.F));
        draw.text(x + 11, y + offset * scale, text, std::min(font * scale, fit), ink);
    }
    void graph(float offset, const MetricHistory &data, float ceiling, Color color,
               float threshold = 0) const {
        const float top = y + offset * scale, h = 34 * scale;
        const float left = x + 11, w = width - 22, step = w / MetricHistory::size;
        draw.rect(left, top, w, h, ui::panelInset);
        for (std::size_t i = 0; i < data.size; ++i) {
            const auto v = data.values[(data.next + i) % data.size];
            const float bar = h * ui::bounded_fraction(v, ceiling);
            if (bar > 0)
                draw.rect(left + static_cast<float>(i) * step, top + h - bar, step * .82F, bar,
                          threshold > 0 && v > threshold ? debugAmber : color);
        }
        if (threshold > 0)
            draw.rect(left, top + h * (1.F - threshold / ceiling), w, 1, ui::ui_neutral(.91F, .5F));
    }
    void frames(const MetricHistory &frames, double ms) const {
        char text[100]{};
        std::snprintf(text, sizeof(text), "FRAME   %.1f ms    P95   %.1f ms    /   120", ms,
                      static_cast<double>(frames.p95()));
        line(10, text, debugBlue, 1.49F);
        graph(29, frames, 50.F, debugBlue, 1000.F / 60.F);
    }
};
} // namespace birch::app
