#pragma once

#include "birch/ui_icons.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <string>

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

struct ActionPromptStyle {
    DrawList::TextStyle face = DrawList::TextStyle::modern;
    Color surface{.045F,.045F,.045F,.94F}, text{.97F,.97F,.97F,1.F};
    Color supportingText{.77F,.77F,.77F,1.F}, keySurface{.24F,.24F,.24F,1.F};
    float scale = 1.F;
};

struct Viewport { float width, height; };

// One non-modal screen message per HUD. show copies the text and replaces any
// previous message. Pass std::nullopt to keep an instruction up until clear().
class Message {
  public:
    DrawList::TextStyle face = DrawList::TextStyle::modern;
    Color surface{.045F, .045F, .045F, .88F}, text{.98F, .98F, .98F, 1.F};

    void show(std::string_view content, std::optional<double> durationSeconds = 3.0);
    void clear() noexcept;
    void advance(double seconds) noexcept;
    void draw(DrawList &draw, Viewport viewport) const;

  private:
    std::string content_;
    std::optional<double> duration_;
    double elapsed_{};
};

// Presentation only. The caller supplies an already-resolved input glyph,
// target, verb, or a disabled reason. The prompt never dispatches an action.
struct ActionPrompt {
    ActionPromptStyle style{};
    void draw(DrawList &draw, Viewport viewport, std::string_view target,
              std::string_view verb, std::string_view key, std::string_view disabled = {}) const;
};

// Defaults match a 120 Hz simulation. Games can tune the style independently
// of what their gameplay rules consider a hit.
struct HitMarker {
    unsigned holdTicks = 5, fadeTicks = 13;
    Color ink{.97F, .99F, .98F, 1.F}, emphasizedInk{1.F, .79F, .52F, 1.F};
    [[nodiscard]] float opacity(std::uint64_t tick, std::optional<std::uint64_t> confirmed) const noexcept;
    void draw(DrawList &draw, Viewport viewport, float opacity, bool emphasized = false) const;
};
// Projects a world anchor into drawable pixels; z is camera depth in metres.
// This only clips to the camera. Visibility/occlusion stays with the caller.
[[nodiscard]] std::optional<Vec3> project_world_anchor(const CameraView &camera,
                                                         Viewport viewport, Vec3 anchor) noexcept;

// A read-only snapshot for the same HUD cards used by native status effects.
struct TimedStatusView {
    std::string_view name;
    std::uint64_t remaining{}, duration{};
    Color fill{.69F,.56F,.89F,1.F};
};

struct EntityBarView {
    Vec3 anchor; // Projected entity anchor in drawable pixels.
    std::string_view caption;
    float current, minimum, maximum;
    bool showValue{};
    std::span<const TimedStatusView> statuses{};
};

// Screen-space presentation only: a game chooses which entities and stats to show.
struct EntityBar {
    Color fill{.92F, .38F, .37F, 1.F};
    bool thin{};
    [[nodiscard]] static std::optional<float> fraction(float current, float minimum,
                                                       float maximum) noexcept;
    void draw(DrawList &draw, Viewport viewport, const EntityBarView &view) const;
};

struct FloatingNumberFrame {
    float rise, scale, opacity;
};

// Screen-space transient; the caller owns when, where, and which value to show.
struct FloatingNumber {
    static constexpr float duration = .60F;
    Color ink{.94F, .49F, .44F, 1.F}, outline{.07F, .035F, .035F, .96F};
    float textScale = 2.80F;
    DrawList::TextStyle face = DrawList::TextStyle::modern;
    [[nodiscard]] static std::optional<FloatingNumberFrame> sample(float elapsed) noexcept;
    void draw(DrawList &draw, Viewport viewport, Vec3 anchor, float value, float elapsed) const;
};

struct CastBar {
    Color fill{.79F, .59F, .34F, 1.F}, surface{.055F, .05F, .045F, .94F};
    DrawList::TextStyle face = DrawList::TextStyle::modern;
    bool rounded{};
    // Cast intervals are half-open; rendering between ticks never commits the action.
    [[nodiscard]] static std::optional<float> progress(std::uint64_t tick, float subTick,
                                                       std::uint64_t started,
                                                       std::uint64_t completes) noexcept;
    void draw(DrawList &draw, Viewport viewport, std::optional<float> progress,
              std::string_view caption = {}, std::optional<float> secondsRemaining = {}) const;
};



struct MeterView {
    std::string_view label, amount;
    float current, maximum;
    Color fill;
};

// Games choose which attributes to expose and format their values and units.
struct HeldItemRange { float current, minimum, maximum; };
struct HeldItemStat {
    std::string_view label;
    std::string value;
    std::optional<HeldItemRange> range{};
};
struct HeldItemPanelArea {
    float rightInset, top, width, bottomLimit;
};
struct HeldItemPanel {
    static constexpr std::size_t maxRows = 4;
    DrawList::TextStyle face = DrawList::TextStyle::modern;
    Color title{.97F,.97F,.97F,1.F}, label{.81F,.81F,.81F,1.F}, value{.97F,.97F,.97F,1.F};
    Color meter{.68F,.57F,.83F,1.F};
    // Read-only HUD. The host passes no item when nothing is equipped. The
    // component never queries inventory or stores references across frames.
    // Returns the bottom edge for stacking related cards, or nothing when hidden.
    std::optional<float> draw(DrawList &, Viewport, HeldItemPanelArea, std::string_view itemName,
                              std::span<const HeldItemStat>) const;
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
    bool invokeOnly{}; // Dispatch without changing the held/selected slot.
    bool active{};
    std::optional<float> cooldownRemaining{}; // Normalized, presentation only.
    bool insufficientResource{};
};

class ActionBar {
  public:
    static constexpr std::size_t defaultSlots = 10;
    static constexpr std::size_t maxSlots = 16;
    explicit ActionBar(std::size_t count = defaultSlots);
    [[nodiscard]] std::size_t slot_count() const noexcept { return count_; }
    [[nodiscard]] std::size_t selected_slot() const noexcept { return selected_; }
    // Outer edge of the visible card. Other HUD elements can dock without
    // duplicating the slot, padding and minimum viewport calculations.
    [[nodiscard]] std::optional<float> top(Viewport viewport, float bottomInset = 14.F) const noexcept;
    [[nodiscard]] float side_clearance(Viewport viewport) const noexcept;
    void move_selection(int step, Press press = {}, std::span<const ActionSlotView> slots = {});
    [[nodiscard]] std::optional<ActivateAction> click(Viewport viewport, std::span<const ActionSlotView> slots,
                                                       Vec3 pointer, float bottomInset = 14.F, Press press = {});
    void draw(DrawList &draw, Viewport viewport, std::span<const ActionSlotView> slots,
              float bottomInset = 14.F, bool glass = false) const;
    // The host resolves its binding to a zero-based slot and supplies focus.
    [[nodiscard]] std::optional<ActivateAction> activate(std::span<const ActionSlotView> slots,
                                                        std::size_t slot, Press press = {});

  private:
    std::size_t count_, selected_{};
    std::array<std::size_t,maxSlots> order_{};
  public:
    // Physical keys and wheel positions map to stable logical actions.
    bool set_order(std::span<const std::size_t> order);
};

struct AbilityBadgeView {
    UiIcon icon;
    std::string_view keyLabel, name, detail;
    bool active{};
    std::optional<float> cooldownRemaining{}; // Normalized, presentation only.
    bool insufficientResource{};
};

// A standalone shortcut display; never occupies a hotbar slot or dispatches
// gameplay. Pass a screen-space pointer only while UI hover is enabled.
struct AbilityBadge {
    static constexpr float width = 46.F, height = 53.F;
    Color activeInk{.82F,.73F,.98F,1.F};
    DrawList::TextStyle face = DrawList::TextStyle::modern;
    [[nodiscard]] static std::optional<Vec3> beside_action_bar(Viewport, const ActionBar &,
                                                               float bottomInset = 14.F) noexcept;
    [[nodiscard]] static bool contains(Viewport, std::optional<Vec3> origin, Vec3 pointer) noexcept;
    void draw(DrawList &, Viewport, std::optional<Vec3> origin, const AbilityBadgeView &,
              std::optional<Vec3> pointer = {}) const;
};

struct ExperienceBarView {
    float current, minimum, next;
    unsigned level;
};

struct ExperienceBar {
    Color fill{.68F,.57F,.83F,1.F};
    bool rounded{};
    // Presentation only: the game supplies total XP and its current level band.
    void draw_below(DrawList &, Viewport, const ActionBar &, float bottomInset,
                    const ExperienceBarView &) const;
};

} // namespace birch::ui
