#pragma once

#include "../games/birch_demo/demo_worlds.hpp"

#include "terrain_tool_input.hpp"
#include "../games/birch_demo/flashlight_item.hpp"
#include "world_hud.hpp"
#include "birch/ui_components.hpp"
#include "world_ui.hpp"

#include <SDL3/SDL.h>

namespace birch::app {
using birch_demo::WorldMode;

enum class PlayerPanel { closed, map, bag, modal };

// Input belongs to the page that was on screen when it was pressed. In
// particular a double press must not confirm the page it just opened.
class ModalInput {
    bool presented_{}, waitForRelease_{};
  public:
    void presented(bool visible) { presented_ = visible; }
    bool take() {
        const bool visible = presented_;
        presented_ = false;
        return visible;
    }
    bool gameplay_hold(bool down, bool inModal) {
        if (!down) waitForRelease_ = false;
        else if (inModal) waitForRelease_ = true;
        return down && !waitForRelease_;
    }
};

struct PlayerUiVisibility { bool map = true, bag = true, actionBar = true; };

inline constexpr std::array worldUiVisibility{
    PlayerUiVisibility{}, // Peaceful Realm
    PlayerUiVisibility{}, // Mini
    PlayerUiVisibility{}, // XTREME Mode
    PlayerUiVisibility{}, // Mountain Vista
    PlayerUiVisibility{}, // The Laboratory
};

inline PlayerUiVisibility world_ui_visibility(WorldMode mode) {
    return worldUiVisibility.at(static_cast<std::size_t>(mode));
}
struct PlayerPanelAction { PlayerPanel panel; std::optional<ui::ActivateAction> action{}; };

inline std::optional<ui::ActionId> item_action(const WorldPlay &play) {
    if (const auto request = play.held_item_use())
        return ui::ActionId{(std::uint64_t{request->item.generation} << 32U) | request->item.index};
    return {};
}

inline ItemUseRequest item_request(ui::ActivateAction action) {
    return {{static_cast<std::uint32_t>(action.id.value), static_cast<std::uint32_t>(action.id.value >> 32U)}};
}

inline ui::BagView bag_input_view(const WorldPlay &play) {
    return {{}, ui::BagItemView{play.held_item(), {}, item_action(play)}, {}, {}, {}};
}

// A bag activation closes the panel before the shared gameplay tick consumes it.
inline PlayerPanelAction player_panel_action(PlayerPanel active, SDL_Scancode key, const ui::BagView &bag,
                                             PlayerUiVisibility visible = {}) {
    if (key == SDL_SCANCODE_M && visible.map)
        return {active == PlayerPanel::map ? PlayerPanel::closed : PlayerPanel::map};
    if (key == SDL_SCANCODE_B && visible.bag)
        return {active == PlayerPanel::bag ? PlayerPanel::closed : PlayerPanel::bag};
    if (active != PlayerPanel::closed && key == SDL_SCANCODE_ESCAPE)
        return {PlayerPanel::closed};
    if (active == PlayerPanel::bag && visible.bag &&
        (key == SDL_SCANCODE_Q || key == SDL_SCANCODE_RETURN || key == SDL_SCANCODE_KP_ENTER)) {
        if (const auto command = ui::BagPanel{}.activate(bag))
            return {PlayerPanel::closed, command};
    }
    return {active};
}

inline constexpr std::size_t worldHeldItemSlot = 0;
inline constexpr std::size_t firstLabCombatSlot = 2;
inline constexpr std::size_t labFlashlightSlot = firstLabCombatSlot + kLabCombatNames.size();
inline std::optional<LabCombatItem> selected_lab_combat(const WorldPlay &play, std::size_t slot) {
    if (!play.has_lab_combat() || slot < firstLabCombatSlot ||
        slot >= firstLabCombatSlot + kLabCombatNames.size())
        return {};
    return static_cast<LabCombatItem>(slot - firstLabCombatSlot);
}

inline constexpr std::array worldSlotKeys{
    SDL_SCANCODE_1, SDL_SCANCODE_2, SDL_SCANCODE_3, SDL_SCANCODE_4, SDL_SCANCODE_5,
    SDL_SCANCODE_6, SDL_SCANCODE_7, SDL_SCANCODE_8, SDL_SCANCODE_9, SDL_SCANCODE_0,
};

inline std::array<ui::ActionSlotView, worldSlotKeys.size()> world_action_slots(const WorldPlay &play) {
    constexpr std::array<std::string_view, worldSlotKeys.size()> labels{"1", "2", "3", "4", "5", "6", "7", "8", "9", "0"};
    std::array<ui::ActionSlotView, labels.size()> slots{};
    for (std::size_t i = 0; i < slots.size(); ++i)
        slots[i].keyLabel = labels[i];
    slots[worldHeldItemSlot].name = play.held_item();
    slots[worldHeldItemSlot].action = item_action(play);
    show_terrain_tool_slot(slots, play.equipped_terrain_tool());
    if (birch_demo::flashlight_use(play))
        slots[labFlashlightSlot].name = "Flashlight";
    if (play.has_lab_combat())
        for (std::size_t i = 0; i < kLabCombatNames.size(); ++i)
            slots[firstLabCombatSlot + i].name = kLabCombatNames[i];
    return slots;
}

inline std::optional<ui::ActivateAction> world_action_for_key(ui::ActionBar &bar,
    std::span<const ui::ActionSlotView> slots, SDL_Scancode key, ui::Press press, PlayerUiVisibility visible = {}) {
    const auto binding = std::ranges::find(worldSlotKeys, key);
    if (!visible.actionBar || binding == worldSlotKeys.end())
        return {};
    const auto slot = static_cast<std::size_t>(binding - worldSlotKeys.begin());
    return bar.activate(slots, slot, press);
}

inline constexpr float vitalsX = 14.F, vitalsY = 41.F, vitalsWidth = 208.F;
inline constexpr float vitalsHeight = 43.F, vitalsGap = 6.F, vitalsButtonHeight = 33.F;

inline bool show_breath_card(const WorldPlay &play) {
    return !play.player_dead() &&
        (play.breath_submerged() || play.breath_capacity_ticks() != kWorldBreathTicks);
}

struct VitalsButton {
    PlayerPanel panel;
    ui::UiIcon icon;
    std::string label;
    float x, y, w;
    [[nodiscard]] bool contains(Vec3 point) const {
        return point.x >= x && point.x < x + w && point.y >= y && point.y < y + vitalsButtonHeight;
    }
};

inline constexpr float vitalsButtonInset = 9.F, vitalsButtonIcon = 16.F, vitalsButtonIconGap = 6.F;
inline constexpr float vitalsButtonTextX = vitalsButtonInset + vitalsButtonIcon + vitalsButtonIconGap;
inline constexpr float vitalsButtonScale = 1.3F;

struct PanelKeys {
    std::string_view map{"m"}, bag{"b"};
};

inline std::array<VitalsButton, 2> vitals_buttons(PlayerUiVisibility visible, float viewportWidth,
                                                  PanelKeys keys = {}) {
    DrawList measure;
    measure.text_style = DrawList::TextStyle::modern;
    std::array<VitalsButton, 2> buttons{{
        {PlayerPanel::map, ui::UiIcon::map, "Map (" + std::string(keys.map) + ")", 0.F, vitalsY, 0.F},
        {PlayerPanel::bag, ui::UiIcon::bag, "Bag (" + std::string(keys.bag) + ")", 0.F, vitalsY, 0.F},
    }};
    const std::array enabled{visible.map, visible.bag};
    float right = viewportWidth - vitalsX;
    // Draw and hit-test use the same intrinsic widths and right alignment.
    for (std::size_t i = buttons.size(); i-- > 0;) {
        if (!enabled[i])
            continue;
        auto &button = buttons[i];
        button.w = vitalsButtonTextX + measure.text_width(button.label, vitalsButtonScale) + vitalsButtonInset;
        button.x = right - button.w;
        right = button.x - vitalsGap;
    }
    return buttons;
}

inline std::optional<PlayerPanel> vitals_panel_at(PlayerPanel active, PlayerUiVisibility visible,
                                                 float viewportWidth, Vec3 pixel, PanelKeys keys = {}) {
    for (const auto &button : vitals_buttons(visible, viewportWidth, keys))
        if (button.contains(pixel))
            return button.panel == active ? PlayerPanel::closed : button.panel;
    return {};
}

struct PlayerClickContext {
    PlayerPanel panel;
    bool paused, barPointer;
    PlayerUiVisibility visible;
    ui::Viewport viewport;
    Vec3 pixel;
    float barBottom;
    bool focused{true}, captured{true};
    Vec3 aim{};
    PanelKeys panelKeys{};
};

struct PlayerClickAction {
    PlayerPanel panel;
    std::optional<ItemUseRequest> item{};
    std::optional<TerrainToolRequest> tool{};
    bool contextualUse{};
};

inline PlayerClickAction player_click_action(const SDL_Event &event, const PlayerClickContext &context,
                                              ui::ActionBar &bar, const WorldPlay &play) {
    if (context.paused || !play.ready() || event.type != SDL_EVENT_MOUSE_BUTTON_DOWN)
        return {context.panel};
    const auto button = event.button.button;
    if (button == SDL_BUTTON_LEFT && context.focused &&
        (context.barPointer || !context.captured || context.panel != PlayerPanel::closed)) {
        if (const auto panel = vitals_panel_at(context.panel, context.visible, context.viewport.width,
                                              context.pixel, context.panelKeys))
            return {*panel};
    }
    if (context.panel == PlayerPanel::bag && context.visible.bag &&
        (button == SDL_BUTTON_LEFT || button == SDL_BUTTON_RIGHT)) {
        const auto pointerButton = button == SDL_BUTTON_LEFT ? ui::PointerButton::primary :
                                                               ui::PointerButton::secondary;
        if (const auto action = ui::BagPanel{}.click(context.viewport, bag_input_view(play),
                                                    context.pixel, pointerButton))
            return {PlayerPanel::closed, item_request(*action)};
    }
    if (context.panel != PlayerPanel::closed)
        return {context.panel};
    if (context.barPointer) {
        if (button == SDL_BUTTON_LEFT && context.visible.actionBar)
            if (const auto action = bar.click(context.viewport, world_action_slots(play),
                                              context.pixel, context.barBottom))
                return {context.panel, item_request(*action)};
        return {context.panel};
    }
    if (context.visible.actionBar && bar.selected_slot() == worldTerrainToolSlot) {
        const auto tool = terrain_tool_pointer_request(
            event, {context.focused, context.captured, true, false, false, false},
            bar.selected_slot(), play.equipped_terrain_tool(), context.aim);
        return {context.panel, {}, tool};
    }
    if (context.visible.actionBar && button == SDL_BUTTON_LEFT && context.focused && context.captured)
        if (const auto combat = selected_lab_combat(play, bar.selected_slot()))
            return {context.panel, play.lab_combat_use(*combat, context.aim)};
    if (button == SDL_BUTTON_RIGHT && context.focused && context.captured)
        return {context.panel, {}, {}, true};
    if (context.visible.actionBar && bar.selected_slot() == labFlashlightSlot &&
        button == SDL_BUTTON_LEFT && context.focused && context.captured)
        return {context.panel, birch_demo::flashlight_use(play)};
    // The captured mouse uses the food slot even if there is no HUD.
    if (button == SDL_BUTTON_LEFT && context.focused && context.captured &&
        (!context.visible.actionBar || bar.selected_slot() == worldHeldItemSlot))
        return {context.panel, play.held_item_use()};
    return {context.panel};
}

inline std::string seconds_label(GrowthTick ticks) {
    return std::to_string((ticks + kWorldTicksPerSecond - 1) / kWorldTicksPerSecond);
}

struct ResourceMeter {
    std::string_view label;
    AbilityResource pool;
    Color fill;
};

struct ReplicaVitals {
    float health{}, maximumHealth{100.F};
    bool dead{};
    GrowthTick breathTicks{kWorldBreathTicks};
    bool breathSubmerged{};
};

struct VitalsRow {
    float center, top, width, height, scale;
};

inline std::optional<VitalsRow> vitals_above_action_bar(ui::Viewport viewport, const ui::ActionBar &bar,
                                                       float bottomInset) {
    const auto barTop = bar.top(viewport, bottomInset);
    if (!barTop)
        return {};
    // Leave the outer slots clear for shortcuts that dock above narrow bars.
    const float center = std::floor(viewport.width * .5F);
    const float available = center - ui::AbilityBadge::width - 24.F - vitalsGap * .5F;
    const float scale = std::clamp(std::min(viewport.height / 800.F, available / 228.F), 1.F, 1.4F);
    const float height = std::round(44.F * scale);
    const float top = *barTop - vitalsGap - height;
    if (available < 150.F || top < viewport.height * .5F + 96.F)
        return {};
    return VitalsRow{center, top, std::floor(std::min(available, 228.F * scale)), height, scale};
}

// Keep short-lived effects, breath and tool meters in their original stack.
// Only the two primary cards move together, and their positions never depend on HP.
inline float draw_primary_vitals(DrawList &ui, float health, float maximumHealth, bool dead,
                                 const std::optional<ResourceMeter> &resource, std::optional<VitalsRow> row,
                                 bool rounded = false) {
    const float scale = row ? row->scale : 1.F;
    const float width = row ? row->width : vitalsWidth;
    const float height = row ? row->height : vitalsHeight;
    const float inset = std::round(9.F * scale);
    float x = row ? row->center - (resource ? width + vitalsGap * .5F : width * .5F) : vitalsX;
    float y = row ? row->top : vitalsY;
    const auto card = [&](std::string_view name, std::string_view amount, float value, float maximum, Color fill) {
        hud_card(ui, x, y, width, height);
        draw_value_bar(ui, x + inset, y + std::round(7.F * scale), width - 2.F * inset,
                       name, amount, value, maximum, fill,
                       {.scale = scale, .bar_height = row ? 8.F : 5.F, .rounded = rounded});
        if (row)
            x += width + vitalsGap;
        else
            y += height + vitalsGap;
    };
    const auto hp = std::to_string(static_cast<int>(std::ceil(health))) + "/" +
                    std::to_string(static_cast<int>(std::ceil(maximumHealth)));
    card(dead ? "Dead" : "Health", hp, health, maximumHealth, {.81F, .38F, .32F, 1.F});
    if (resource) {
        const auto [current, maximum] = resource->pool;
        card(resource->label, std::to_string(current) + "/" + std::to_string(maximum),
             static_cast<float>(current), static_cast<float>(maximum), resource->fill);
    }
    return row ? vitalsY : y;
}

inline void draw_player_vitals(DrawList &ui, float viewportWidth, const WorldPlay &play, PlayerUiVisibility visible,
                               const std::optional<TerrainToolView> &tool, PlayerPanel active,
                               std::optional<Vec3> pointer = {}, bool showItemBattery = false,
                               std::span<const ui::TimedStatusView> activeStatuses = {},
                               std::optional<ResourceMeter> resource = {}, const ReplicaVitals *replica = nullptr,
                               PanelKeys keys = {}, std::optional<VitalsRow> row = {}, bool rounded = false) {
    const auto effects = play.player_effects();
    constexpr float inset = 9.F, inner = vitalsWidth - 2.F * inset, x = vitalsX + inset;
    const auto oldStyle = ui.text_style;
    ui.text_style = DrawList::TextStyle::modern;
    float y = draw_primary_vitals(ui, replica ? replica->health : play.health(),
                                  replica ? replica->maximumHealth : play.maximum_health(),
                                  replica ? replica->dead : play.player_dead(), resource, row, rounded);
    const auto card = [&] {
        hud_card(ui, vitalsX, y, vitalsWidth, vitalsHeight);
        const float labelY = y + 7.F;
        y += vitalsHeight + vitalsGap;
        return labelY;
    };
    const auto timer = [&](std::string_view title, GrowthTick current, GrowthTick total, Color color) {
        draw_value_bar(ui, x, card(), inner, title, seconds_label(current) + "/" + seconds_label(total) + "s",
                       static_cast<float>(current), static_cast<float>(total), color, {.rounded = rounded});
    };
    for (const auto &status : activeStatuses)
        if (!status.name.empty() && status.remaining > 0 && status.duration > 0)
            timer(status.name, std::min(status.remaining, status.duration), status.duration, status.fill);
    if (replica && replica->breathSubmerged)
        timer("Breath", replica->breathTicks, kWorldBreathTicks, {.36F, .74F, .86F, 1.F});
    if (!replica && show_breath_card(play))
        timer("Breath", play.breath_ticks(), play.breath_capacity_ticks(), {.36F, .74F, .86F, 1.F});
    for (const auto &effect : effects) {
        const bool overlap = std::ranges::count(effects, effect.attribute, &EffectStatus::attribute) > 1;
        const auto name = overlap ? std::string(effect.name) + (effect.active ? " active" : " waiting")
                                  : std::string(effect.name);
        timer(name, effect.remaining, effect.duration,
              effect.active ? Color{.90F, .71F, .33F, 1.F} : ui_neutral(.50F, 1.F));
    }
    if (tool) {
        const auto amount = std::to_string(tool->durability) + "/" + std::to_string(tool->maxDurability);
        draw_value_bar(ui, x, card(), inner, "Shovel durability", amount, static_cast<float>(tool->durability),
                       static_cast<float>(tool->maxDurability), {.53F, .68F, .83F, 1.F});
    }
    if (showItemBattery)
        if (const auto use = birch_demo::flashlight_use(play))
            if (const auto *attrs = play.world_item_attributes(use->item))
                if (const auto state = attrs->scalar_range(birch_demo::flashlightCharge)) {
                    const auto tenths = (state->current + 50) / 100;
                    const auto label = std::to_string(tenths / 10) + "." + std::to_string(tenths % 10) +
                                       "/" + std::to_string(state->maximum / 1000);
                    draw_value_bar(ui, x, card(), inner, "Battery", label,
                                   static_cast<float>(state->current), static_cast<float>(state->maximum),
                                   {.83F, .68F, .39F, 1.F});
                }
    for (const auto &button : vitals_buttons(visible, viewportWidth, keys)) {
        if (button.w <= 0.F)
            continue;
        hud_card(ui, button.x, button.y, button.w, vitalsButtonHeight);
        if (active == button.panel || (pointer && button.contains(*pointer)))
            hud_rounded_fill(ui, button.x + 1.F, button.y + 1.F, button.w - 2.F, vitalsButtonHeight - 2.F,
                             6.F, ui_neutral(.38F, .38F));
        ui::draw_icon(ui, button.icon, button.x + vitalsButtonInset, button.y + 7.F, vitalsButtonIcon);
        ui.text(button.x + vitalsButtonTextX, button.y + 10.F, std::string(button.label), vitalsButtonScale, ui_neutral(.93F, 1.F));
    }
    if (play.player_dead() && play.definition().has_test_fixtures()) {
        const float top = y;
        hud_card(ui, vitalsX, top, vitalsWidth, vitalsButtonHeight);
        ui.text(x, top + 10.F, "R Reset lab test", 1.27F, ui_neutral(.90F, 1.F));
    }
    ui.text_style = oldStyle;
}

inline void draw_bag(DrawList &draw, float width, float height, const WorldPlay &play,
                     std::optional<Vec3> pointer = {}, bool gamepadInput = false) {
    const auto amount = std::to_string(static_cast<int>(std::ceil(play.health()))) + "/" +
                        std::to_string(static_cast<int>(std::ceil(play.maximum_health())));
    ui::BagView view{{ui::MeterView{play.player_dead() ? "Dead" : "Health", amount, play.health(),
                                      play.maximum_health(), {.81F, .38F, .32F, 1.F}}},
                     {}, play.player_dead() ? "" : "Press F on an item to pick it up.",
                     gamepadInput ? "Use item  [A]" : "Use item  [Enter]",
                     gamepadInput ? "[B] Close" : "[Esc] Close"};
    std::string detail;
    if (const auto *item = play.held_item_definition()) {
        const auto append = [&](std::string line) {
            if (!detail.empty())
                detail += "\n";
            detail += line;
        };
        if (item->restoreHealth > 0.F)
            append("Restore up to " + std::to_string(std::lround(item->restoreHealth)) + " health");
        if (!item->cureEffect.empty()) {
            const auto effect = play.effect_display_name(item->cureEffect);
            append(effect.empty() ? "Removes a status effect" : "Cures " + std::string(effect));
        }
        if (item->durationTicks > 0) {
            const auto percent = std::lround((item->moveMultiplier - 1.F) * 100.F);
            append("Speed " + std::string(percent >= 0 ? "+" : "") +
                   std::to_string(percent) + "% for " + seconds_label(item->durationTicks) + "s");
        }
        view.item = ui::BagItemView{item->name, detail, item_action(play)};
    }
    ui::BagPanel{}.draw(draw, {width, height}, view, pointer);
}

} // namespace birch::app
