#pragma once

#include "terrain_tool_input.hpp"
#include "world_hud.hpp"
#include "birch/ui_components.hpp"
#include "world_ui.hpp"

#include <SDL3/SDL.h>

namespace birch::app {

enum class PlayerPanel { closed, map, bag };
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

struct PlayerClickContext {
    PlayerPanel panel;
    bool paused, barPointer;
    PlayerUiVisibility visible;
    ui::Viewport viewport;
    Vec3 pixel;
    float barBottom;
    bool focused{true}, captured{true};
    Vec3 aim{};
};

struct PlayerClickAction {
    PlayerPanel panel;
    std::optional<ItemUseRequest> item{};
    std::optional<TerrainToolRequest> tool{};
};

inline PlayerClickAction player_click_action(const SDL_Event &event, const PlayerClickContext &context,
                                              ui::ActionBar &bar, const WorldPlay &play) {
    if (context.paused || !play.ready() || event.type != SDL_EVENT_MOUSE_BUTTON_DOWN)
        return {context.panel};
    const auto button = event.button.button;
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
    // The captured mouse uses the food slot even if there is no HUD.
    if (button == SDL_BUTTON_LEFT && context.focused && context.captured &&
        (!context.visible.actionBar || bar.selected_slot() == worldHeldItemSlot))
        return {context.panel, play.held_item_use()};
    return {context.panel};
}

inline std::string seconds_label(GrowthTick ticks) {
    return std::to_string((ticks + kWorldTicksPerSecond - 1) / kWorldTicksPerSecond);
}

inline void draw_health_bar(DrawList &ui, float x, float y, float width, const WorldPlay &play) {
    const auto current = play.health();
    const auto maximum = play.maximum_health();
    const auto label = std::to_string(static_cast<int>(std::ceil(current))) + "/" +
                       std::to_string(static_cast<int>(std::ceil(maximum)));
    draw_value_bar(ui, x, y, width, play.player_dead() ? "Dead" : "Health",
                   label, current, maximum, {.81F, .38F, .32F, 1.F});
}

inline void draw_player_vitals(DrawList &ui, float width, const WorldPlay &play,
                               PlayerUiVisibility visible = {},
                               const std::optional<TerrainToolView> &tool = {}) {
    const auto effects = play.player_effects();
    const auto item = play.held_item();
    const auto breathCapacity = play.breath_capacity_ticks();
    const bool breath = !play.player_dead() && (play.breath_submerged() || breathCapacity != kWorldBreathTicks);
    constexpr float inner = 160.F, margin = 14.F;
    const float x = width - inner - margin - 8.F;
    float y = 49.F;
    const bool resetHint = play.player_dead() && play.definition().laboratory();
    hud_card(ui, x - 9.F, y - 7.F, inner + 18.F,
             54.F + 31.F * static_cast<float>(effects.size() + (breath ? 1U : 0U)) +
                 (item.empty() ? 0.F : 18.F) + (resetHint ? 18.F : 0.F) + (tool ? 49.F : 0.F));
    draw_health_bar(ui, x, y, inner, play);
    const auto timer = [&](std::string_view title, GrowthTick current, GrowthTick total, Color color) {
        y += 31.F;
        draw_value_bar(ui, x, y, inner, title, seconds_label(current) + "/" + seconds_label(total) + "s",
                       static_cast<float>(current), static_cast<float>(total), color);
    };
    if (breath)
        timer("Breath", play.breath_ticks(), breathCapacity, {.36F, .74F, .86F, 1.F});
    for (const auto &effect : effects) {
        const bool overlap = std::ranges::count(effects, effect.attribute, &EffectStatus::attribute) > 1;
        const auto name = overlap ? std::string(effect.name) + (effect.active ? " active" : " waiting")
                                  : std::string(effect.name);
        timer(name, effect.remaining, effect.duration,
              effect.active ? Color{.90F, .71F, .33F, 1.F} : ui_neutral(.50F, 1.F));
    }
    if (tool) {
        y += 31.F;
        const auto amount = std::to_string(tool->durability) + "/" + std::to_string(tool->maxDurability);
        draw_value_bar(ui, x, y, inner, "Shovel durability", amount, static_cast<float>(tool->durability),
                       static_cast<float>(tool->maxDurability), {.53F, .68F, .83F, 1.F});
        y += 18.F;
        ui.text(x, y + 13.F, std::string(terrain_tool_caption(*tool)), 1.27F, ui_neutral(.83F, 1.F));
    }
    if (!item.empty()) {
        const auto caption = std::string(item) + (play.player_dead() ? "" : "  |  Q");
        const auto scale = std::min(1.35F, inner / ui.text_width(caption, 1.F));
        y += 18.F;
        ui.text(x, y + 13.F, caption, scale, {.88F, .93F, .86F, 1.F});
    }
    if (resetHint) {
        y += 18.F;
        ui.text(x, y + 13.F, "R Reset lab test", 1.27F, {.88F, .93F, .86F, 1.F});
    }
    const auto panels = visible.map && visible.bag ? "M Map    B Bag" :
                        visible.map ? "M Map" : visible.bag ? "B Bag" : "";
    ui.text(x, y + 31.F, panels, 1.27F, {.72F, .83F, .78F, 1.F});
}

inline void draw_bag(DrawList &draw, float width, float height, const WorldPlay &play,
                     std::optional<Vec3> pointer = {}) {
    const auto amount = std::to_string(static_cast<int>(std::ceil(play.health()))) + "/" +
                        std::to_string(static_cast<int>(std::ceil(play.maximum_health())));
    ui::BagView view{{ui::MeterView{play.player_dead() ? "Dead" : "Health", amount, play.health(),
                                      play.maximum_health(), {.81F, .38F, .32F, 1.F}}},
                     {}, play.player_dead() ? "" : "Press F on an item to pick it up.",
                     "Use item  |  Click / Enter / Q / A", "B / Esc to close"};
    std::string detail;
    if (const auto *item = play.held_item_definition()) {
        detail = "Restore up to " + std::to_string(std::lround(item->restoreHealth)) + " health";
        if (item->durationTicks > 0) {
            const auto percent = std::lround((item->moveMultiplier - 1.F) * 100.F);
            detail += "  |  Speed " + std::string(percent >= 0 ? "+" : "") +
                      std::to_string(percent) + "% for " + seconds_label(item->durationTicks) + "s";
        }
        view.item = ui::BagItemView{item->name, detail, item_action(play)};
    }
    ui::BagPanel{}.draw(draw, {width, height}, view, pointer);
}

} // namespace birch::app
