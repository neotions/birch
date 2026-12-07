#pragma once

#include "birch/ui_icons.hpp"

#include <optional>

namespace birch::app {

using ui::UiIcon;
using ui::draw_icon;

inline std::optional<UiIcon> chamber_icon(std::string_view name) {
    if (name == "Leap") return UiIcon::leap;
    if (name == "Breath") return UiIcon::breath;
    if (name == "Overlap") return UiIcon::overlap;
    return {};
}

} // namespace birch::app
