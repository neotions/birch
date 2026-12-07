#include "../app/held_shovel_visual.hpp"
#include "../app/player_panels.hpp"
#include "../app/terrain_tool_input.hpp"

#include <gtest/gtest.h>

namespace {
using namespace birch;
using namespace birch::app;

constexpr TerrainToolPointerContext gameplay{true,true,true,false,false,false};
constexpr EntityHandle toolId{7,4};
constexpr Vec3 downSlope{0.F,-.6F,.8F};
const std::optional<TerrainToolView> shovel{TerrainToolView{toolId,"Shovel",20,20,{},TerrainToolStatus::idle}};

SDL_Event button(Uint8 which, SDL_EventType type = SDL_EVENT_MOUSE_BUTTON_DOWN) {
    SDL_Event event{};
    event.type = type;
    event.button.button = which;
    return event;
}

TEST(TerrainToolInput, CapturedButtonDownOnlyEmitsTypedRequestForSelectedRealInstance) {
    const auto lift = terrain_tool_pointer_request(button(SDL_BUTTON_LEFT),gameplay,
                                                  worldTerrainToolSlot,shovel,downSlope);
    const auto place = terrain_tool_pointer_request(button(SDL_BUTTON_RIGHT),gameplay,
                                                   worldTerrainToolSlot,shovel,downSlope);
    ASSERT_TRUE(lift);
    ASSERT_TRUE(place);
    EXPECT_EQ(lift->item,toolId);
    EXPECT_EQ(place->item,toolId);
    EXPECT_EQ(lift->action,TerrainToolAction::lift);
    EXPECT_EQ(place->action,TerrainToolAction::place);
    EXPECT_EQ(lift->direction,downSlope);
    EXPECT_EQ(place->direction,downSlope);
    EXPECT_FALSE(terrain_tool_pointer_request(button(SDL_BUTTON_LEFT),gameplay,1,{},downSlope));
    EXPECT_FALSE(terrain_tool_pointer_request(button(SDL_BUTTON_LEFT),gameplay,0,shovel,downSlope));
    EXPECT_FALSE(terrain_tool_pointer_request(button(SDL_BUTTON_RIGHT),gameplay,9,shovel,downSlope));
    EXPECT_FALSE(terrain_tool_pointer_request(button(SDL_BUTTON_MIDDLE),gameplay,1,shovel,downSlope));
    EXPECT_FALSE(terrain_tool_pointer_request(button(SDL_BUTTON_LEFT,SDL_EVENT_MOUSE_BUTTON_UP),gameplay,1,shovel,downSlope));
    SDL_Event interact{};
    interact.type = SDL_EVENT_KEY_DOWN;
    interact.key.scancode = SDL_SCANCODE_F;
    EXPECT_FALSE(terrain_tool_pointer_request(interact,gameplay,1,shovel,downSlope));
}

TEST(TerrainToolInput, UICapturePauseFocusAndReadinessKeepHandsOffTheTerrain) {
    const std::array muted{
        TerrainToolPointerContext{false,true,true,false,false,false}, // focus moved
        TerrainToolPointerContext{true,false,true,false,false,false}, // relative mode released
        TerrainToolPointerContext{true,true,false,false,false,false}, // loading
        TerrainToolPointerContext{true,true,true,true,false,false},   // Escape menu
        TerrainToolPointerContext{true,true,true,false,true,false},   // M or B panel
        TerrainToolPointerContext{true,true,true,false,false,true},   // Alt slot pointer
    };
    for (const auto context : muted)
        for (const auto which : std::array<Uint8, 2>{SDL_BUTTON_LEFT, SDL_BUTTON_RIGHT})
            EXPECT_FALSE(terrain_tool_pointer_request(button(which),context,1,shovel,downSlope));
}

TEST(TerrainToolInput, ShovelSlotSelectsWithoutBecomingAConsumableAction) {
    std::array<ui::ActionSlotView,10> slots{};
    constexpr ui::ActionId berry{42};
    slots[0] = {"1","Berry",berry};
    slots[1].keyLabel = "2";
    show_terrain_tool_slot(slots,shovel);
    EXPECT_EQ(slots[1].name,"Shovel");
    EXPECT_EQ(slots[1].keyLabel,"2");
    EXPECT_FALSE(slots[1].action);
    EXPECT_EQ(slots[0].action,berry);

    ui::ActionBar bar;
    EXPECT_FALSE(world_action_for_key(bar,slots,SDL_SCANCODE_2,{}));
    EXPECT_EQ(bar.selected_slot(),worldTerrainToolSlot);
    EXPECT_FALSE(world_action_for_key(bar,slots,SDL_SCANCODE_1,{false,false}));
    EXPECT_EQ(bar.selected_slot(),worldTerrainToolSlot);
    auto food = world_action_for_key(bar,slots,SDL_SCANCODE_1,{});
    ASSERT_TRUE(food);
    EXPECT_EQ(food->id,berry);
    EXPECT_EQ(bar.selected_slot(),worldHeldItemSlot);

    // At 600x300 slot 2 includes (100,270), slot 1 includes (40,270).
    EXPECT_FALSE(bar.click({600,300},slots,{100,270,0}));
    EXPECT_EQ(bar.selected_slot(),worldTerrainToolSlot);
    bar.move_selection(-1);
    EXPECT_EQ(bar.selected_slot(),worldHeldItemSlot);
    bar.move_selection(-1);
    EXPECT_EQ(bar.selected_slot(),9U);
    bar.move_selection(2);
    EXPECT_EQ(bar.selected_slot(),worldTerrainToolSlot);
    food = bar.click({600,300},slots,{40,270,0});
    ASSERT_TRUE(food);
    EXPECT_EQ(food->id,berry);
    show_terrain_tool_slot(slots,{});
    EXPECT_TRUE(slots[1].name.empty());
    EXPECT_EQ(slots[0].action,berry);
    // Unsupported smaller action bars are not expanded by this presentation.
    show_terrain_tool_slot(std::span{slots}.first(1),shovel);
    EXPECT_EQ(slots[0].action,berry);
}

TEST(TerrainToolInput, DeadToolCanStillEmitPlaceForItsLastPayload) {
    const TerrainToolView worn{toolId,"Shovel",0,20,MaterialId{9},TerrainToolStatus::committed};
    const auto request = terrain_tool_pointer_request(button(SDL_BUTTON_RIGHT),gameplay,1,worn,downSlope);
    ASSERT_TRUE(request);
    EXPECT_EQ(request->action,TerrainToolAction::place);
    EXPECT_EQ(request->item,toolId);
}

TEST(TerrainToolVisual, HeldGeometryClearsTheReticleAndHonorsTheCarriedMaterial) {
    constexpr Color clay{.83F,.29F,.10F,1.F};
    for (const auto viewport : {ui::Viewport{1440,900},ui::Viewport{640,480},ui::Viewport{400,800}}) {
        DrawList bare,loaded;
        draw_held_shovel(bare,viewport.width,viewport.height);
        draw_held_shovel(loaded,viewport.width,viewport.height,clay);
        EXPECT_GT(bare.vertices.size(),0U);
        EXPECT_GT(loaded.vertices.size(),bare.vertices.size());
        EXPECT_TRUE(std::ranges::any_of(loaded.vertices,[&](const auto &v){return v.color == clay;}));
        for (const auto &v : loaded.vertices) {
            EXPECT_GT(v.position.x,viewport.width*.54F);
            EXPECT_GT(v.position.y,viewport.height*.5F);
            EXPECT_LT(v.position.x,viewport.width);
            EXPECT_LT(v.position.y,viewport.height);
            EXPECT_FLOAT_EQ(v.position.z,0.F);
        }
    }
    DrawList pickup;
    draw_shovel_pickup(pickup,{1,2,3});
    EXPECT_FALSE(pickup.vertices.empty());
}

} // namespace
