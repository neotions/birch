#pragma once

#include <algorithm>

namespace birch::app {

// One geometry model for drawing and hit testing. Use drawable pixels here;
// mouse coordinates are converted from SDL window units at the call site.
struct MenuLayout {
    static constexpr float panelWidth = 476, header = 66, footer = 34;
    float scale, x, y, step;
    int rows;

    MenuLayout(float width, float height, int count, float rowStep)
        : scale(std::max(.1F, std::min({1.2F, (width - 24.F) / panelWidth,
                                      (height - 24.F) / (header + count * rowStep + footer)}))),
          x((width - panelWidth * scale) * .5F),
          y((height - (header + count * rowStep + footer) * scale) * .5F),
          step(rowStep), rows(count) {}

    float width() const { return panelWidth * scale; }
    float height() const { return (header + rows * step + footer) * scale; }
    float left() const { return x + 16 * scale; }
    float right() const { return x + width() - 16 * scale; }
    float rowTop(int i) const { return y + (header + i * step) * scale; }
    float rowHeight() const { return (step - 4) * scale; }

    int hit(float px, float py) const {
        if (px < left() || px >= right() || py < rowTop(0) || py >= rowTop(rows))
            return -1;
        const auto index = static_cast<int>((py - rowTop(0)) / (step * scale));
        return index < rows && py < rowTop(index) + rowHeight() ? index : -1;
    }
};

} // namespace birch::app
