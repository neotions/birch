#pragma once

#include "birch/choice_form.hpp"
#include "birch/ui_icons.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>

namespace birch::ui {

struct LootRow {
    std::uint64_t id{};
    std::string_view label;
    unsigned quantity = 1;
    bool enabled = true;

    [[nodiscard]] bool available() const noexcept {
        return enabled && quantity != 0;
    }
};

// The host lends a single snapshot for each call. IDs identify offers, even
// when two rows have the same label or another player changes their order.
struct LootView {
    std::string_view title;
    std::span<const LootRow> rows;
    std::string_view status{}, takeKey = "F", takeAllKey = "R", closeKey = "Esc";
    std::optional<UiIcon> titleIcon{};
};

enum class LootAction { none, take, takeAll, close };

struct LootResult {
    LootAction action = LootAction::none;
    std::uint64_t id{}; // Only meaningful for take. Zero is a valid offer ID.
};

// Owns only focus for one open panel. The host maps inputs, validates the
// returned intent against current inventory, and resets the panel on reopen.
class LootPanel {
  public:
    static constexpr std::size_t maxRows = 8;
    using Rect = ChoiceFormRect;
    struct Layout {
        Rect card{}, take{}, takeAll{}, close{};
        std::array<Rect, maxRows> rows{};
        float em{}, dividerY{};
    };

    [[nodiscard]] std::optional<std::uint64_t> selected(const LootView &view) const noexcept {
        if (!valid(view) || view.rows.empty())
            return {};
        if (!focus_)
            return initial(view.rows);
        for (const auto &row : view.rows)
            if (row.id == focus_)
                return row.id;
        return {};
    }

    // A blocked row can still be inspected. A second input requests a transfer.
    void move(const LootView &view, int step) noexcept {
        if (!step || !valid(view) || view.rows.empty())
            return;
        const auto count = view.rows.size();
        const auto id = focus_.value_or(initial(view.rows));
        for (std::size_t i = 0; i < count; ++i) {
            if (view.rows[i].id != id)
                continue;
            focus_ = view.rows[(i + (step < 0 ? count - 1 : 1)) % count].id;
            return;
        }
        focus_ = step < 0 ? view.rows.back().id : view.rows.front().id;
    }

    [[nodiscard]] LootResult activate(const LootView &view, LootAction action) const noexcept {
        if (action == LootAction::close)
            return {action};
        if (action == LootAction::takeAll) {
            if (valid(view) && std::ranges::any_of(view.rows, &LootRow::available))
                return {action};
        } else if (action == LootAction::take) {
            if (const auto id = selected(view))
                for (const auto &row : view.rows)
                    if (row.id == *id && row.available())
                        return {action, row.id};
        }
        return {};
    }

    [[nodiscard]] Layout layout(const LootView &view, float w, float h) const noexcept {
        Layout box;
        if (!valid(view) || !std::isfinite(w) || !std::isfinite(h) || w < 240.F || h < 180.F)
            return box;

        // Measure the bound keys in ems before scaling the whole card to fit.
        DrawList measure;
        measure.text_style = DrawList::TextStyle::modern;
        const auto button = [&](std::string_view key, std::string_view label) {
            return key_space(measure, key) + measure.text_width(label, .93F / 8.F);
        };
        const float take = button(view.takeKey, "Take");
        const float all = button(view.takeAllKey, "Take all");
        const float close = button(view.closeKey, "Close");
        constexpr float gap = 1.35F;
        const float width = std::max(27.F, 2.F + take + all + close + 2.F * gap);
        const float divider = 3.15F + rowStep * static_cast<float>(view.rows.size());
        const float height = divider + 3.F + (view.status.empty() ? 0.F : 1.65F);
        const float em =
            std::min({std::clamp(w * .0183F, 18.F, 32.F), w * .94F / width, h * .93F / height});
        const float x = (w - width * em) * .5F, y = (h - height * em) * .5F;
        const float left = x + em, inside = (width - 2.F) * em;
        box.em = em;
        box.card = {x, y, width * em, height * em};
        box.dividerY = y + divider * em;
        for (std::size_t i = 0; i < view.rows.size(); ++i) {
            const float top = y + (2.95F + rowStep * static_cast<float>(i)) * em;
            box.rows[i] = {left, top, inside, (rowStep - .2F) * em};
        }
        const float top = y + (height - 2.5F) * em;
        box.take = {left, top, take * em, 2.F * em};
        box.takeAll = {left + (take + gap) * em, top, all * em, 2.F * em};
        box.close = {left + inside - close * em, top, close * em, 2.F * em};
        return box;
    }

    [[nodiscard]] LootResult click(const LootView &view, float w, float h, float px, float py) {
        const auto box = layout(view, w, h);
        if (!box.card.contains(px, py))
            return {};
        if (box.take.contains(px, py))
            return activate(view, LootAction::take);
        if (box.takeAll.contains(px, py))
            return activate(view, LootAction::takeAll);
        if (box.close.contains(px, py))
            return activate(view, LootAction::close);
        for (std::size_t i = 0; i < view.rows.size(); ++i)
            if (box.rows[i].contains(px, py))
                focus_ = view.rows[i].id;
        return {};
    }

    // The optional icon painter receives (draw, row, left, top, squareSize).
    template <class Icon = std::nullptr_t>
    void draw(DrawList &ui, const LootView &view, float w, float h,
              std::optional<Vec3> pointer = {}, Icon icon = {}) {
        const auto box = layout(view, w, h);
        const float em = box.em;
        if (em <= 0.F)
            return;
        // A vanishing selection cannot retarget Take until its replacement is shown.
        focus_ = selected(view);
        if (!focus_ && !view.rows.empty())
            focus_ = initial(view.rows);

        const auto old = ui.text_style;
        ui.text_style = DrawList::TextStyle::modern;
        constexpr auto white = ui_neutral(.98F, 1.F), quiet = ui_neutral(.83F, 1.F);
        constexpr auto muted = ui_neutral(.61F, 1.F), divider = ui_neutral(1.F, .18F);
        const auto hovered = [&](Rect r) { return pointer && r.contains(pointer->x, pointer->y); };
        const auto text = [&](float x, float center, std::string_view copy, float size, Color color,
                              float room, float align = 0.F) {
            const float unit = std::max(1.F, ui.text_width(copy, 1.F));
            const float scale = std::min(size * em / 8.F, room / unit);
            ui.text(std::round(x + align * (room - unit * scale)),
                    std::round(center - 4.4F * scale), std::string(copy), scale, color);
        };
        const auto [x, y, width, height] = box.card;
        const float left = x + em, inside = width - 2.F * em;
        hud_card(ui, x, y, width, height);
        const float inset = view.titleIcon ? 1.86F * em : 0.F;
        if (view.titleIcon)
            draw_icon(ui, *view.titleIcon, left, y + .64F * em, 1.38F * em);
        text(left + inset, y + 1.33F * em, view.title, 1.3F, white, inside - inset);
        ui.rect(left, y + 2.6F * em, inside, 1.F, divider);
        for (std::size_t i = 0; i < view.rows.size(); ++i) {
            const auto &row = view.rows[i];
            const auto r = box.rows[i];
            if (row.id == focus_ || hovered(r))
                hud_rounded_fill(ui, r.x, r.y, r.width, r.height, 4.F,
                                 ui_neutral(1.F, row.id == focus_ ? .16F : .08F));
            const float center = r.y + r.height * .5F;
            float start = r.x + .5F * em;
            if constexpr (!std::is_same_v<Icon, std::nullptr_t>) {
                icon(ui, row, start, center - em, 2.F * em);
                ui.text_style = DrawList::TextStyle::modern;
                start += 2.65F * em;
            }
            const auto amount = "x" + std::to_string(row.quantity);
            const float amountWidth = ui.text_width(amount, .96F * em / 8.F);
            const float end = r.x + r.width - .5F * em - amountWidth;
            text(start, center, row.label, 1.05F, row.available() ? white : muted,
                 end - start - em);
            text(end, center, amount, .96F, row.available() ? quiet : muted, amountWidth);
        }
        ui.rect(left, box.dividerY, inside, 1.F, divider);
        if (!view.status.empty())
            text(left, box.dividerY + 1.08F * em, view.status, .91F, quiet, inside);
        const auto button = [&](Rect r, LootAction action, std::string_view key,
                                std::string_view verb) {
            const bool enabled = activate(view, action).action != LootAction::none;
            const float center = r.y + .5F * r.height;
            const float space = key_space(ui, key) * em;
            if (!key.empty()) {
                const float cap = space - .5F * em;
                hud_rounded_fill(ui, r.x, center - .68F * em, cap, 1.36F * em, 3.F,
                                 ui_neutral(1.F, !enabled     ? .07F
                                                 : hovered(r) ? .30F
                                                              : .15F));
                text(r.x + .25F * em, center, key, .82F, enabled ? white : muted, cap - .5F * em,
                     .5F);
            }
            text(r.x + space, center, verb, .93F, enabled ? white : muted, r.width - space);
        };
        button(box.take, LootAction::take, view.takeKey, "Take");
        button(box.takeAll, LootAction::takeAll, view.takeAllKey, "Take all");
        button(box.close, LootAction::close, view.closeKey, "Close");
        ui.text_style = old;
    }

  private:
    static constexpr float rowStep = 2.6F;
    std::optional<std::uint64_t> focus_;

    static bool valid(const LootView &view) noexcept {
        if (view.rows.size() > maxRows || view.title.empty())
            return false;
        for (std::size_t i = 0; i < view.rows.size(); ++i) {
            if (view.rows[i].label.empty())
                return false;
            for (std::size_t j = 0; j < i; ++j)
                if (view.rows[i].id == view.rows[j].id)
                    return false;
        }
        return true;
    }

    static std::uint64_t initial(std::span<const LootRow> rows) noexcept {
        for (const auto &row : rows)
            if (row.available())
                return row.id;
        return rows.front().id;
    }

    static float key_space(const DrawList &ui, std::string_view key) noexcept {
        if (key.empty())
            return 0.F;
        const float cap = std::clamp(ui.text_width(key, .82F / 8.F) + .6F, 1.38F, 6.F);
        return cap + .5F;
    }
};

} // namespace birch::ui
