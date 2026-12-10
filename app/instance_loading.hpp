#pragma once

#include "birch/render.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <string>
#include <string_view>

namespace birch::app {

// Indeterminate by design: a column count is not a progress estimate,
// especially when spawn readiness waits for collider publication.
inline void draw_instance_loading(Renderer &renderer, std::string_view destination) {
    const auto width = static_cast<float>(renderer.width());
    const auto height = static_cast<float>(renderer.height());
    const float scale = std::clamp(std::min(width / 640.F, height / 400.F), .7F, 1.6F);
    DrawList ui;
    ui.text_style = DrawList::TextStyle::modern;
    ui.rect(0.F, 0.F, width, height, {.027F, .030F, .036F, 1.F});
    const auto textScale = 2.35F * scale;
    const auto textWidth = ui.text_width(destination, textScale);
    const auto textY = height * .5F + 16.F * scale;
    ui.text((width - textWidth) * .5F, textY, std::string(destination), textScale,
            {.90F, .92F, .94F, 1.F});

    using namespace std::chrono;
    constexpr int segments = 12;
    const auto ms = duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
    const auto head = static_cast<int>(((ms / 72) % segments + segments) % segments);
    const auto tau = 2.F * std::numbers::pi_v<float>;
    const float centerY = height * .5F - 12.F * scale;
    for (int segment = 0; segment < segments; ++segment) {
        const auto angle = tau * static_cast<float>(segment) / static_cast<float>(segments);
        const auto age = (head - segment + segments) % segments;
        const auto alpha = .17F + .8F * (1.F - static_cast<float>(age) / segments);
        const auto radius = 10.F * scale;
        const auto size = 2.1F * scale;
        ui.rect(width * .5F + std::cos(angle) * radius - size * .5F,
                centerY + std::sin(angle) * radius - size * .5F, size, size,
                {.77F, .82F, .89F, alpha});
    }
    renderer.draw({{0.F, 0.F, 0.F}, {0.F, 0.F, 1.F}, 78.F, 2.F}, {}, ui);
}

} // namespace birch::app
