#pragma once

#include "birch/ui_style.hpp"

namespace birch::app {

using ui::bounded_fraction;
using ui::draw_value_bar;
using ui::hud_card;
using ui::hud_rounded_fill;
using ui::panelAction;
using ui::panelBackground;
using ui::panelBorder;
using ui::panelInset;
using ui::ui_neutral;

inline std::string status_title(std::string_view realm, std::string_view version) {
    return realm.empty() ? std::string{version} : std::string{realm} + " | " + std::string{version};
}

inline void draw_status_hud(DrawList &ui, float width, std::string_view title,
                            std::string_view fps = {}, std::string_view coordinates = {}) {
    const auto oldStyle = ui.text_style;
    ui.text_style = DrawList::TextStyle::modern;
    std::string readouts{fps};
    if (!coordinates.empty()) {
        if (!readouts.empty())
            readouts += "  |  ";
        readouts += coordinates;
    }
    constexpr float margin = 14.F, y = 13.F, requestedScale = 1.72F;
    const auto textWidth = ui.text_width(title, requestedScale) +
                           ui.text_width(readouts, requestedScale);
    const auto available = std::max(1.F, width - 3.F * margin);
    const auto scale = requestedScale * std::min(1.F, available / std::max(1.F, textWidth));
    const auto chip = [&](float x, std::string_view text) {
        ui.rect(x - 5.F, y - 4.F, ui.text_width(text, scale) + 10.F, 8.F * scale + 8.F,
                panelBackground);
        ui.text(x, y, std::string{text}, scale, {.95F, .98F, .93F, 1.F});
    };
    chip(margin, title);
    if (!readouts.empty())
        chip(width - margin - ui.text_width(readouts, scale), readouts);
    ui.text_style = oldStyle;
}

} // namespace birch::app
