#pragma once

#include "birch/choice_form.hpp"

#include <algorithm>
#include <cmath>
#include <string>
#include <string_view>
#include <vector>

namespace dangerous_cavern {

// Non-owning view of one page. The conversation owns the strings and decides
// what each answer means. Drawing and pointer input share the same reflow.
struct DialoguePanel {
    std::string_view speaker, topic, line, primary, secondary;
    std::string_view confirmKey = "F", cancelKey = "Esc";
    enum class Button { none, primary, secondary };
    using Rect = birch::ui::ChoiceFormRect;
    struct Layout {
        Rect card{}, primary{}, secondary{};
        float em{};
        std::vector<std::string_view> lines;
    };

    [[nodiscard]] Layout layout(float w, float h) const {
        Layout result;
        if (!(w > 0 && h > 0)) return result;
        birch::DrawList measure;
        measure.text_style = birch::DrawList::TextStyle::modern;
        const float base = std::max(22.F, h * .022F);
        const float em = std::min({std::clamp(w * .0183F, 15.F, base), w / 19.F, h / 19.F});
        const float width = std::min(w * (w < 640.F ? .94F : .78F), 37.F * em);
        const float inside = width - 2.06F * em;
        auto remaining = line;
        while (!remaining.empty()) {
            const auto start = remaining.find_first_not_of(" \n");
            if (start == remaining.npos) break;
            remaining.remove_prefix(start);
            auto end = std::min(remaining.find('\n'), remaining.size());
            while (measure.text_width(remaining.substr(0, end), 1.1F * em / 8.F) > inside) {
                const auto space = remaining.rfind(' ', end - 1);
                if (space == remaining.npos) break; // Fit a single long word at draw time.
                end = space;
            }
            result.lines.push_back(remaining.substr(0, end));
            remaining.remove_prefix(end);
        }

        const auto answerWidth = [&](std::string_view key, std::string_view label) {
            return std::min(inside, key_width(measure, key, em) + .5F * em +
                                    measure.text_width(label, .93F * em / 8.F));
        };
        const auto first = answerWidth(confirmKey, primary);
        const auto otherWidth = secondary.empty() ? 0.F : answerWidth(cancelKey, secondary);
        const bool stacked = otherWidth > 0 && first + 1.07F * em + otherWidth > inside;
        const float row = 1.8F * em;
        const float actions = (3.85F + 1.46F * static_cast<float>(result.lines.size())) * em;
        const float height = actions + row + (stacked ? row : 0.F) + .63F * em;
        const float x = std::round((w - width) * .5F);
        const float y = std::round(h - height - std::min(w * .035F, h * .07F));
        const float left = x + 1.03F * em;
        result.em = em;
        result.card = {x, y, width, height};
        result.primary = {left, y + actions, first, row};
        if (otherWidth > 0)
            result.secondary = {stacked ? left : left + first + 1.07F * em,
                                y + actions + (stacked ? row : 0.F), otherWidth, row};
        return result;
    }

    [[nodiscard]] Button hit(float w, float h, float px, float py) const {
        const auto box = layout(w, h);
        if (box.primary.contains(px, py)) return Button::primary;
        if (box.secondary.contains(px, py)) return Button::secondary;
        return Button::none;
    }

    void draw(birch::DrawList &ui, float w, float h, Button highlight = Button::none) const {
        using birch::Color;
        const auto box = layout(w, h);
        const float em = box.em;
        if (em <= 0) return;
        const auto old = ui.text_style;
        ui.text_style = birch::DrawList::TextStyle::modern;
        constexpr Color white{.98F, .98F, .98F, 1.F}, quiet{.82F, .82F, .84F, 1.F};
        const auto [x, y, width, height] = box.card;
        const float left = box.primary.x, right = x + width - (left - x);
        const auto label = [&](float at, float top, std::string_view copy, float size, Color color,
                               float room, bool alignRight = false) {
            const auto unit = std::max(1.F, ui.text_width(copy, 1.F));
            const float scale = std::min(size * em / 8.F, room / unit);
            ui.text(std::round(at - (alignRight ? unit * scale : 0.F)), std::round(top),
                    std::string(copy), scale, color);
        };
        birch::ui::hud_card(ui, x, y, width, height);
        const auto nameRoom = topic.empty() ? right - left :
            std::min(.5F * (right - left), ui.text_width(speaker, 1.13F * em / 8.F));
        label(left, y + .88F * em, speaker, 1.13F, white, nameRoom);
        if (!topic.empty())
            label(right, y + 1.15F * em, topic, .84F, quiet, right - left - nameRoom - .5F * em, true);
        ui.rect(left, std::round(y + 2.72F * em), right - left, 1.F, {1, 1, 1, .18F});
        float top = y + 3.36F * em;
        for (const auto words : box.lines) {
            label(left, top, words, 1.1F, white, right - left);
            top += 1.46F * em;
        }
        const auto answer = [&](Rect r, Button id, std::string_view key, std::string_view copy) {
            const bool active = id == highlight;
            const float cap = key_width(ui, key, em);
            const float keyText = std::min(cap - .5F * em, ui.text_width(key, .82F * em / 8.F));
            birch::ui::hud_rounded_fill(ui, r.x, r.y + .25F * em, cap, 1.3F * em, 3.F,
                                        {1, 1, 1, active ? .30F : .15F});
            label(r.x + (cap - keyText) * .5F, r.y + .44F * em, key, .82F, white, keyText);
            label(r.x + cap + .5F * em, r.y + .38F * em, copy, .93F,
                  active || id == Button::primary ? white : quiet, r.width - cap - .5F * em);
        };
        answer(box.primary, Button::primary, confirmKey, primary);
        if (!secondary.empty()) answer(box.secondary, Button::secondary, cancelKey, secondary);
        ui.text_style = old;
    }

  private:
    static float key_width(const birch::DrawList &ui, std::string_view key, float em) {
        return std::clamp(ui.text_width(key, .82F * em / 8.F) + .6F * em, 1.38F * em, 6.F * em);
    }
};

} // namespace dangerous_cavern
