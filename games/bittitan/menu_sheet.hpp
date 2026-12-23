#pragma once
#include "../../app/world_menu.hpp"

namespace bittitan {

// Use the actual Settings layout so the divider, headings and footer stay
// put when moving between panels. Only a longer navigation list packs tighter.
struct MenuSheet {
    using Color = birch::Color;
    using Rows = birch::app::PausePages;
    using Layout = birch::app::MenuLayout;
    Layout body, rail;
    float s;
    static constexpr float actionX = 292, actionY = 404, actionW = 162, actionH = 40;

    MenuSheet(const birch::Renderer &renderer, int count)
        : body(Rows{.settings = true}.layout(float(renderer.width()), float(renderer.height()))),
          rail(body), s(body.scale) {
        rail.step = Rows::step * float(body.rows) / std::max(count, body.rows);
        rail.rows = count;
    }
    int hit(float x, float y) const {
        if (x < body.x - (Rows::railWidth - 12) * s || x >= body.x - 12 * s)
            return -1;
        return rail.hit(rail.left(), y);
    }
    bool action_hit(float x, float y) const {
        const float px = (x - body.x) / s, py = (y - body.y) / s;
        return px >= actionX && px < actionX + actionW && py >= actionY && py < actionY + actionH;
    }
    void box(birch::DrawList &ui, float x, float y, float w, float h, Color color,
             float radius = 0) const {
        birch::ui::hud_rounded_fill(ui, body.x + x * s, body.y + y * s, w * s, h * s, radius * s,
                                    color);
    }
    void text(birch::DrawList &ui, float x, float y, std::string_view value, float size,
              Color color, float limit, bool alignRight = false) const {
        const float font = std::min(size, limit / std::max(1.F, ui.text_width(value, 1.F))) * s;
        ui.text(body.x + x * s - (alignRight ? ui.text_width(value, font) : 0), body.y + y * s,
                std::string(value), font, color);
    }
    void rule(birch::DrawList &ui, float y) const {
        box(ui, 16, y, 444, 1, birch::ui::ui_neutral(.78F, .15F));
    }
    void begin(birch::DrawList &ui, std::string_view name, std::string_view title,
               std::string_view detail) const {
        namespace menu = birch::app;
        ui.text_style = birch::DrawList::TextStyle::modern;
        menu::menu_sheet(ui, body.x - Rows::railWidth * s, body.y,
                         body.width() + Rows::railWidth * s, body.height(), s, true);
        box(ui, 0, 16, 1, body.height() / s - 32, birch::ui::ui_neutral(.78F, .15F));
        text(ui, 22 - Rows::railWidth, 20, name, 2.45F, menu::menuMuted, Rows::railWidth - 36);
        const float meta = std::min(184.F, ui.text_width(detail, 1.43F));
        text(ui, 22, 18, title, 2.7F, menu::menuText, 415 - meta);
        text(ui, 454, 26, detail, 1.43F, menu::menuMuted, 184, true);
        rule(ui, 58);
    }
    void row(birch::DrawList &ui, int index, std::string_view label, std::string_view key,
             bool selected, bool focused) const {
        namespace menu = birch::app;
        using birch::ui::ui_neutral;
        const float top = (rail.rowTop(index) - body.y) / s, h = rail.rowHeight() / s;
        constexpr float x = 12 - Rows::railWidth;
        if (selected || focused)
            box(ui, x, top, Rows::railWidth - 24, h,
                focused ? ui_neutral(.56F, .38F) : ui_neutral(.48F, .18F), 6);
        if (selected)
            box(ui, x, top + 8, 2, h - 16, menu::menuAccent);
        const float space = key.empty() ? 0 : std::min(60.F, ui.text_width(key, 1.4F)) + 9;
        text(ui, x + 11, top + (h - 13) * .5F, label, 1.64F,
             selected || focused ? menu::menuText : menu::menuMuted, Rows::railWidth - 46 - space);
        text(ui, -23, top + (h - 11) * .5F, key, 1.4F, menu::menuMuted, 60, true);
    }
    void footer(birch::DrawList &ui, std::string_view hint, std::string_view action,
                bool focused) const {
        using birch::ui::ui_neutral;
        rule(ui, 388);
        text(ui, 22, 418, hint, 1.37F, birch::app::menuMuted, 255);
        box(ui, actionX, actionY, actionW, actionH,
            focused ? birch::app::menuAccent : ui_neutral(.86F, 1), 5);
        constexpr float maxWidth = actionW - 16;
        const float width = std::min(maxWidth, ui.text_width(action, 1.68F));
        text(ui, actionX + (actionW - width) * .5F, actionY + 13, action, 1.68F,
             ui_neutral(.08F, 1), maxWidth);
    }
};
// The map browser owns the whole drawable. The last entry (Back) sits
// beside the launch button so the pointer can cross to it without changing maps.
struct MapPickerLayout {
    int split, count;
    float s, width, height, step;
    static constexpr float inset = 20, actionH = 44;
    MapPickerLayout(const birch::Renderer &r, int rows)
        : split(int(std::round(std::clamp(r.height() * .56F, r.width() * .33F, r.width() * .43F)))),
          count(rows), s(std::min(split / 330.F, r.height() / 592.F)), width(split / s),
          height(r.height() / s), step(std::min(54.F, (height - 292) / (count - 1))) {}
    float actionX() const {
        return width * .43F;
    }
    float actionY() const {
        return height - 66;
    }
    float rowTop(int i) const {
        return i == count - 1 ? actionY() : 102 + i * step;
    }
    float rowHeight(int i) const {
        return i == count - 1 ? actionH : step - 4;
    }
    float rowWidth(int i) const {
        return (i == count - 1 ? actionX() - 10 : width - inset) - inset;
    }
    int hit(float x, float y) const {
        x /= s;
        y /= s;
        for (int i = 0; i < count; ++i)
            if (x >= inset && x < inset + rowWidth(i) && y >= rowTop(i) &&
                y < rowTop(i) + rowHeight(i))
                return i;
        return -1;
    }
    bool action_hit(float x, float y) const {
        return x >= actionX() * s && x < (width - inset) * s && y >= actionY() * s &&
               y < (actionY() + actionH) * s;
    }
};
} // namespace bittitan
