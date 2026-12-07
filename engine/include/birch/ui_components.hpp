#pragma once

#include "birch/ui_icons.hpp"

#include <array>
#include <cstdint>
#include <optional>

namespace birch::ui {

// Action identity belongs to the game. A request never implies successful activation.
struct ActionId {
    std::uint64_t value;
    friend constexpr bool operator==(ActionId, ActionId) = default;
};

struct ActivateAction {
    ActionId id;
    friend constexpr bool operator==(ActivateAction, ActivateAction) = default;
};

struct Press {
    bool focused = true;
    bool repeat = false;
};

enum class PointerButton { primary, secondary };

struct Viewport { float width, height; };
struct MeterView {
    std::string_view label, amount;
    float current, maximum;
    Color fill;
};

struct BagItemView {
    std::string_view name, detail;
    std::optional<ActionId> action;
};
struct BagView {
    std::optional<MeterView> meter;
    std::optional<BagItemView> item;
    std::string_view emptyHint, useHint, closeHint;
};

class BagPanel {
  public:
    void draw(DrawList &draw, Viewport viewport, const BagView &view, std::optional<Vec3> pointer = {}) const;
    [[nodiscard]] std::optional<ActivateAction> activate(const BagView &view, Press press = {}) const;
    [[nodiscard]] std::optional<ActivateAction> click(Viewport viewport, const BagView &view,
                                                       Vec3 pointer, PointerButton button, Press press = {}) const;
};

struct MapTile {
    float elevation;
    Color color;
};
struct MapMarker {
    Vec3 position; // Normalized screen-plane x/y. Origin at the top left.
    std::string_view label;
    std::optional<UiIcon> icon;
};
struct MapView {
    std::span<const MapTile> tiles; // Square, row-major grid, up to 128 by 128.
    std::size_t tilesPerSide;
    Vec3 player, facing; // Normalized map position and screen-plane direction.
    float metresAcross;
    std::span<const MapMarker> markers;
    std::string_view closeHint;
};

[[nodiscard]] std::array<Vec3, 3> map_arrow(Vec3 point, Vec3 direction, float size);

class MapPanel {
  public:
    void draw(DrawList &draw, Viewport viewport, const MapView &view) const;
};

struct ActionSlotView {
    std::string_view keyLabel, name;
    std::optional<ActionId> action;
};

class ActionBar {
  public:
    static constexpr std::size_t defaultSlots = 10;
    static constexpr std::size_t maxSlots = 16;
    explicit ActionBar(std::size_t count = defaultSlots);
    [[nodiscard]] std::size_t slot_count() const noexcept { return count_; }
    [[nodiscard]] std::size_t selected_slot() const noexcept { return selected_; }
    void move_selection(int step, Press press = {});
    [[nodiscard]] std::optional<ActivateAction> click(Viewport viewport, std::span<const ActionSlotView> slots,
                                                       Vec3 pointer, float bottomInset = 14.F, Press press = {});
    void draw(DrawList &draw, Viewport viewport, std::span<const ActionSlotView> slots,
              float bottomInset = 14.F) const;
    // The host resolves its binding to a zero-based slot and supplies focus.
    [[nodiscard]] std::optional<ActivateAction> activate(std::span<const ActionSlotView> slots,
                                                        std::size_t slot, Press press = {});

  private:
    std::size_t count_, selected_{};
};

} // namespace birch::ui
