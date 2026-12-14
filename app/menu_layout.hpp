#pragma once

#include <algorithm>

namespace birch::app {

inline constexpr float statusHudHeight = 34.F;
inline constexpr float settingsStep = 33.F;
inline constexpr int mouseSensitivityRow = 15, stickSensitivityRow = 16;
inline constexpr int antialiasingRow = 17, showCoordinatesRow = 18, showGameTimeRow = 19;
inline constexpr int settingRows = 22, cavernHandednessRow = settingRows, heldDetailsRow = settingRows+1;
inline constexpr int controlsRow = heldDetailsRow + 1;
inline constexpr int setting_rows(bool standalone, bool controls = false) noexcept {
    return settingRows + (standalone ? 2 + static_cast<int>(controls) : 0);
}

// One geometry model for drawing and hit testing. Use drawable pixels here;
// mouse coordinates are converted from SDL window units at the call site.
struct MenuLayout {
    static constexpr float panelWidth = 476, header = 66, footer = 34;
    float scale, x, y, step;
    int rows;

    MenuLayout(float width, float height, int count, float rowStep)
        : scale(std::max(.1F, std::min({1.2F, (width - 24.F) / panelWidth,
                                        (height - statusHudHeight - 24.F) /
                                            (header + count * rowStep + footer)}))),
          x((width - panelWidth * scale) * .5F),
          y(statusHudHeight +
            (height - statusHudHeight - (header + count * rowStep + footer) * scale) * .5F),
          step(rowStep),
          rows(count) {}

    float width() const {
        return panelWidth * scale;
    }
    float height() const {
        return (header + rows * step + footer) * scale;
    }
    float left() const {
        return x + 16 * scale;
    }
    float right() const {
        return x + width() - 16 * scale;
    }
    float rowTop(int i) const {
        return y + (header + i * step) * scale;
    }
    float rowHeight() const {
        return (step - 4) * scale;
    }

    int hit(float px, float py) const {
        if (px < left() || px >= right() || py < rowTop(0) || py >= rowTop(rows))
            return -1;
        const auto index = static_cast<int>((py - rowTop(0)) / (step * scale));
        return index < rows && py < rowTop(index) + rowHeight() ? index : -1;
    }
};

// Anchored to the selected setting; kept inside the settings sheet at short
// window heights. The same geometry serves drawing and mouse hit testing.
struct DropdownLayout {
    float x, y, width, step, scale;
    int rows;

    DropdownLayout(const MenuLayout &menu, int anchor, int count)
        : x(menu.right() - 180.F * menu.scale), width(180.F * menu.scale), step(26.F * menu.scale),
          scale(menu.scale), rows(count) {
        const auto below = menu.rowTop(anchor) + menu.rowHeight() + 4.F * scale;
        const auto above = menu.rowTop(anchor) - height() - 4.F * scale;
        const auto bottom = menu.y + menu.height() - 6.F * scale;
        y = std::clamp(below + height() <= bottom ? below : above, menu.y + 6.F * scale,
                       std::max(menu.y + 6.F * scale, bottom - height()));
    }

    float height() const {
        return step * static_cast<float>(rows);
    }
    float rowTop(int index) const {
        return y + step * static_cast<float>(index);
    }
    int hit(float px, float py) const {
        if (px < x || px >= x + width || py < y || py >= y + height())
            return -1;
        return static_cast<int>((py - y) / step);
    }
};

} // namespace birch::app
