#pragma once

#include "birch/terrain_tool.hpp"
#include "birch/ui_components.hpp"

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_mouse.h>

#include <cstddef>
#include <optional>
#include <span>

namespace birch::app {

// The bar owns selection, the session owns the item, and only the fixed tick
// can mutate terrain or durability. Merely selecting slot 2 never digs.
inline constexpr std::size_t worldTerrainToolSlot = 1;

inline void show_terrain_tool_slot(std::span<ui::ActionSlotView> slots,
                                   const std::optional<TerrainToolView> &tool) {
    if (slots.size() <= worldTerrainToolSlot)
        return;
    auto &slot = slots[worldTerrainToolSlot];
    slot.name = tool ? tool->name : std::string_view{};
    slot.action.reset(); // ActionBar::activate selects even without an activation ID.
}

struct TerrainToolPointerContext {
    bool focused{}, captured{}, ready{}, paused{}, panelOpen{}, barPointer{};
};

[[nodiscard]] inline std::optional<TerrainToolRequest> terrain_tool_pointer_request(
    const SDL_Event &event, TerrainToolPointerContext context, std::size_t selectedSlot,
    const std::optional<TerrainToolView> &tool, Vec3 aim) {
    if (!context.ready || !context.focused || !context.captured || context.paused ||
        context.panelOpen || context.barPointer || selectedSlot != worldTerrainToolSlot ||
        !tool || event.type != SDL_EVENT_MOUSE_BUTTON_DOWN)
        return {};
    if (event.button.button == SDL_BUTTON_LEFT)
        return TerrainToolRequest{tool->item, TerrainToolAction::lift, aim};
    if (event.button.button == SDL_BUTTON_RIGHT)
        return TerrainToolRequest{tool->item, TerrainToolAction::place, aim};
    return {};
}

[[nodiscard]] inline std::string_view terrain_tool_caption(const TerrainToolView &tool) {
    switch (tool.status) {
    case TerrainToolStatus::idle:
        return tool.carried ? "Block carried" : "Ready to lift";
    case TerrainToolStatus::preparing: return "Moving block...";
    case TerrainToolStatus::committed: return tool.carried ? "Block carried" : "Block placed";
    case TerrainToolStatus::busy: return "Terrain is busy";
    case TerrainToolStatus::noTarget: return "Aim at a block";
    case TerrainToolStatus::unavailable: return "Cannot move that block";
    case TerrainToolStatus::worn: return "Shovel worn out";
    case TerrainToolStatus::carryFull: return "Place the carried block first";
    case TerrainToolStatus::carryEmpty: return "Lift a block first";
    case TerrainToolStatus::occupied: return "Space occupied";
    case TerrainToolStatus::outOfReach: return "Out of reach";
    case TerrainToolStatus::timedOut: return "Terrain took too long";
    case TerrainToolStatus::failed: return "Terrain did not change";
    }
    return {};
}

} // namespace birch::app
