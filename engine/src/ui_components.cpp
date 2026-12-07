#include "birch/ui_components.hpp"
#include "birch/ui_style.hpp"

#include <stdexcept>

namespace birch::ui {
namespace {

constexpr Color ink{.96F, .98F, .93F, 1.F};
constexpr Color muted{.74F, .84F, .80F, 1.F};

struct Rect {
    float x, y, w, h;
    bool contains(Vec3 point) const {
        return point.x >= x && point.x < x + w && point.y >= y && point.y < y + h;
    }
};

Rect bag_card(Viewport view) {
    const float width = std::max(0.F, std::min(view.width - 32.F, 372.F));
    const float height = std::min(224.F, view.height - 12.F);
    return {(view.width - width) * .5F, (view.height - height) * .5F +
            std::min(8.F, (view.height - height) * .5F), width, height};
}

Rect bag_row(Rect card) {
    const float scale = card.h / 224.F;
    return {card.x + 20.F, card.y + 89.F * scale, card.w - 40.F, 46.F * scale};
}

Rect bag_button(Rect card) {
    const float scale = card.h / 224.F;
    return {card.x + 20.F, card.y + 145.F * scale, card.w - 40.F, 36.F * scale};
}

constexpr float barGap = 4.F, barHeight = 37.F, barBorder = 6.F;
Rect action_bar_layout(Viewport viewport, std::size_t slots, float bottomInset) {
    const float count = static_cast<float>(slots);
    const float slotWidth = std::min(73.F, (viewport.width - 28.F - (count - 1.F) * barGap) / count);
    if (slotWidth < 8.F || viewport.height < barHeight + 2.F * barBorder)
        return {};
    const float width = slotWidth * count + barGap * (count - 1.F);
    const float y = std::max(barBorder, viewport.height - barHeight - std::max(barBorder, bottomInset));
    return {(viewport.width - width) * .5F, y, slotWidth, barHeight};
}

void fitted(DrawList &draw, float x, float y, float width, std::string_view value, float scale,
            Color color = ink) {
    if (!value.empty() && width > 0.F)
        draw.text(x, y, std::string(value), std::min(scale, width / draw.text_width(value, 1.F)), color);
}

} // namespace

std::optional<ActivateAction> BagPanel::activate(const BagView &view, Press press) const {
    if (!press.focused || press.repeat || !view.item || !view.item->action)
        return {};
    return ActivateAction{*view.item->action};
}

std::optional<ActivateAction> BagPanel::click(Viewport viewport, const BagView &view,
                                              Vec3 pointer, PointerButton button, Press press) const {
    const auto card = bag_card(viewport);
    if (bag_row(card).contains(pointer) || (button == PointerButton::primary && bag_button(card).contains(pointer)))
        return activate(view, press);
    return {};
}

void BagPanel::draw(DrawList &draw, Viewport viewport, const BagView &view, std::optional<Vec3> pointer) const {
    const auto card = bag_card(viewport);
    if (card.w <= 40.F || card.h <= 0.F)
        return;
    const auto x = card.x + 20.F;
    const auto w = card.w - 40.F;
    const float scale = card.h / 224.F;
    const auto y = [&](float offset) { return card.y + offset * scale; };
    hud_card(draw, card.x, card.y, card.w, card.h);
    draw_icon(draw, UiIcon::bag, x, y(14.F), 26.F * scale);
    fitted(draw, x + 34.F, y(18.F), w - 34.F, "Bag", 2.32F * scale);
    if (view.meter) {
        const auto &meter = *view.meter;
        draw_value_bar(draw, x, y(52.F), w, meter.label, meter.amount,
                       meter.current, meter.maximum, meter.fill);
    }
    const auto row = bag_row(card);
    const bool hovered = pointer && view.item && view.item->action && row.contains(*pointer);
    draw.rect(row.x, row.y, row.w, row.h, hovered ? panelAction : panelInset);
    if (view.item) {
        fitted(draw, x + 10.F, y(96.F), w - 20.F, view.item->name, 1.82F * scale);
        fitted(draw, x + 10.F, y(117.F), w - 20.F, view.item->detail, 1.32F * scale, muted);
        if (view.item->action) {
            const auto button = bag_button(card);
            draw.rect(button.x, button.y, button.w, button.h, panelAction);
            fitted(draw, x + 10.F, y(155.F), w - 20.F, view.useHint, 1.55F * scale);
        }
    } else {
        fitted(draw, x + 10.F, y(97.F), w - 20.F, "Empty", 1.82F * scale);
        fitted(draw, x, y(153.F), w, view.emptyHint, 1.35F * scale, muted);
    }
    fitted(draw, x, y(195.F), w, view.closeHint, 1.32F * scale, muted);
}

std::array<Vec3, 3> map_arrow(Vec3 point, Vec3 direction, float size) {
    const Vec3 forward = normalized(Vec3{direction.x, direction.y, 0});
    const Vec3 side{-forward.y, forward.x, 0};
    return {point + forward * size, point - forward * (.65F * size) + side * (.63F * size),
            point - forward * (.65F * size) - side * (.63F * size)};
}

void MapPanel::draw(DrawList &draw, Viewport viewport, const MapView &view) const {
    const auto n = view.tilesPerSide;
    if (n == 0 || n > 128 || view.tiles.size() != n * n || !finite(view.player) ||
        !std::isfinite(view.metresAcross) || view.metresAcross <= 0.F ||
        viewport.width < 120.F || viewport.height < 160.F)
        return;
    const float side = std::max(68.F, std::min({viewport.width - 60.F, viewport.height - 126.F, 540.F}));
    const float x = (viewport.width - side) * .5F;
    const float y = (viewport.height - side) * .5F + 8.F;
    hud_card(draw, x - 16.F, y - 40.F, side + 32.F, side + 74.F);
    draw_icon(draw, UiIcon::map, x, y - 31.F, 24.F);
    draw.text(x + 32.F, y - 29.F, "Map", 2.2F, ink);
    draw.text(x + side - draw.text_width("N ^", 1.55F), y - 23.F, "N ^", 1.55F, ink);
    const float block = side / static_cast<float>(n);
    for (std::size_t tz = 0; tz < n; ++tz) {
        for (std::size_t tx = 0; tx < n; ++tx) {
            const auto &tile = view.tiles[tz * n + tx];
            const auto rise = view.tiles[tz * n + (tx > 0 ? tx - 1 : tx)].elevation -
                              view.tiles[(tz > 0 ? tz - 1 : tz) * n + tx].elevation;
            const float light = std::clamp(1.F + rise * .023F, .64F, 1.27F);
            draw.rect(x + static_cast<float>(tx) * block, y + static_cast<float>(tz) * block, block, block,
                      {std::min(1.F, tile.color.r * light), std::min(1.F, tile.color.g * light),
                       std::min(1.F, tile.color.b * light), 1.F});
        }
    }
    const Vec3 point{x + std::clamp(view.player.x, 0.F, 1.F) * side,
                     y + std::clamp(view.player.y, 0.F, 1.F) * side, 0};
    std::vector<Rect> occupied{{point.x - 13.F, point.y - 13.F, 26.F, 26.F}};
    for (const auto &marker : view.markers) {
        const auto m = marker.position;
        if (!finite(m) || m.x <= 0.F || m.y <= 0.F || m.x >= 1.F || m.y >= 1.F)
            continue;
        const float locationX = x + m.x * side, locationY = y + m.y * side;
        draw.rect(locationX - 2.F, locationY - 2.F, 4.F, 4.F, ink);
        constexpr float scale = 1.25F;
        const float iconWidth = marker.icon ? 16.F : 0.F;
        const float width = draw.text_width(marker.label, scale) + 8.F + iconWidth;
        if (width > side)
            continue;
        const float left = std::clamp(locationX + 5.F, x, x + side - width);
        for (const float top : {locationY - 19.F, locationY + 5.F}) {
            if (top < y || top + 15.F > y + side ||
                std::ranges::any_of(occupied, [&](const auto &r) {
                    return left < r.x + r.w && left + width > r.x && top < r.y + r.h && top + 15.F > r.y;
                }))
                continue;
            occupied.push_back({left, top, width, 15.F});
            draw.rect(left, top, width, 15.F, panelBackground);
            if (marker.icon)
                draw_icon(draw, *marker.icon, left + 4.F, top + 1.F, 13.F);
            draw.text(left + 4.F + iconWidth, top + 2.F, std::string(marker.label), scale, ink);
            break;
        }
    }
    draw.rect(point.x - 3.F, point.y - 3.F, 6.F, 6.F, {.06F, .10F, .13F, 1.F});
    for (const auto vertex : map_arrow(point, view.facing, 11.F))
        draw.vertices.push_back({vertex, {0, 0, 1}, {.06F, .10F, .13F, 1.F}});
    for (const auto vertex : map_arrow(point, view.facing, 8.F))
        draw.vertices.push_back({vertex, {0, 0, 1}, {.99F, .84F, .39F, 1.F}});

    const float length = side * .25F;
    draw.rect(x, y + side + 11.F, length, 2.F, muted);
    draw.rect(x, y + side + 7.F, 1.F, 6.F, muted);
    draw.rect(x + length - 1.F, y + side + 7.F, 1.F, 6.F, muted);
    const auto scale = std::to_string(std::lround(view.metresAcross * .25F)) + " m";
    fitted(draw, x, y + side + 17.F, side * .28F, scale, 1.3F);
    const float hintWidth = std::min(side * .70F, draw.text_width(view.closeHint, 1.3F));
    fitted(draw, x + side - hintWidth, y + side + 17.F, hintWidth, view.closeHint, 1.3F, muted);
}

ActionBar::ActionBar(std::size_t count) : count_(count) {
    if (count == 0 || count > maxSlots)
        throw std::invalid_argument("Action bar slot count must be between 1 and 16");
}

void ActionBar::move_selection(int step, Press press) {
    if (!press.focused || press.repeat)
        return;
    const auto count = static_cast<int>(count_);
    selected_ = static_cast<std::size_t>((static_cast<int>(selected_) + step % count + count) % count);
}

std::optional<ActivateAction> ActionBar::activate(std::span<const ActionSlotView> slots,
                                                 std::size_t slot, Press press) {
    if (!press.focused || press.repeat || slot >= count_)
        return {};
    selected_ = slot;
    if (slot >= slots.size() || !slots[slot].action)
        return {};
    return ActivateAction{*slots[slot].action};
}

std::optional<ActivateAction> ActionBar::click(Viewport viewport, std::span<const ActionSlotView> slots,
                                               Vec3 pointer, float bottomInset, Press press) {
    const auto layout = action_bar_layout(viewport, count_, bottomInset);
    if (layout.w == 0.F)
        return {};
    for (std::size_t i = 0; i < count_; ++i) {
        const Rect slot{layout.x + static_cast<float>(i) * (layout.w + barGap), layout.y, layout.w, layout.h};
        if (slot.contains(pointer))
            return activate(slots, i, press);
    }
    return {};
}

void ActionBar::draw(DrawList &draw, Viewport viewport, std::span<const ActionSlotView> slots,
                     float bottomInset) const {
    const auto layout = action_bar_layout(viewport, count_, bottomInset);
    if (layout.w == 0.F)
        return;
    const float width = layout.w * static_cast<float>(count_) + barGap * static_cast<float>(count_ - 1U);
    hud_card(draw, layout.x - barBorder, layout.y - barBorder, width + 2.F * barBorder, layout.h + 2.F * barBorder);
    for (std::size_t i = 0; i < count_; ++i) {
        const auto slot = i < slots.size() ? slots[i] : ActionSlotView{};
        const float left = layout.x + static_cast<float>(i) * (layout.w + barGap);
        if (i == selected_)
            hud_rounded_fill(draw, left - 1.F, layout.y - 1.F, layout.w + 2.F, layout.h + 2.F,
                             4.F, ui_neutral(.82F, .9F));
        hud_rounded_fill(draw, left, layout.y, layout.w, layout.h, 3.F, slot.action ? panelAction : panelInset);
        fitted(draw, left + 4.F, layout.y + 4.F, layout.w - 8.F, slot.keyLabel, 1.15F, muted);
        fitted(draw, left + 4.F, layout.y + 21.F, layout.w - 8.F, slot.name, 1.35F);
    }
}

} // namespace birch::ui
