#include "../games/birch_demo/demo_world_play.hpp"
#include "../app/held_shovel_visual.hpp"
#include "../app/player_panels.hpp"
#include "../app/terrain_tool_input.hpp"

#include <gtest/gtest.h>
#include <chrono>
#include <thread>

namespace {
using namespace birch;
using namespace birch_demo;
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

TEST(FlashlightInput, PicksUpARealItemAndOnlyUsesItFromItsSelectedSlot) {
    DemoWorldPlay play(WorldMode::laboratory);
    ASSERT_TRUE(birch_demo::place_flashlight(play, birch_demo::labFlashlightPickup, birch_demo::labFlashlightId));
    const auto *layout = play.definition().laboratory_lighting();
    ASSERT_TRUE(layout);
    play.teleport(layout->viewer);
    const auto limit = std::chrono::steady_clock::now() + std::chrono::seconds(12);
    do {
        play.pump();
        if (play.ready())
            break;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    } while (std::chrono::steady_clock::now() < limit);
    ASSERT_TRUE(play.ready());
    EXPECT_FALSE(birch_demo::flashlight_use(play));
    EXPECT_TRUE(world_action_slots(play)[labFlashlightSlot].name.empty());
    const auto figures = play.figures();
    const auto placed = std::ranges::find(figures, "Flashlight", &WorldFigure::name);
    ASSERT_NE(placed, figures.end());
    const auto owner = placed->entity;
    const auto aim = (placed->bounds.min + placed->bounds.max) * .5F - play.eye();
    const auto hovered = play.hover(play.eye(), aim);
    ASSERT_TRUE(hovered && owner);
    ASSERT_EQ(hovered->entity, owner);
    play.tick({}, aim);
    play.pump();
    ASSERT_TRUE(birch_demo::flashlight_use(play));
    EXPECT_EQ(birch_demo::flashlight_use(play)->item, *owner);
    EXPECT_FALSE(birch_demo::flashlight_on(play));
    EXPECT_TRUE(std::ranges::none_of(play.figures(), [](const WorldFigure &f) { return f.name == "Flashlight"; }));

    const auto slots = world_action_slots(play);
    EXPECT_EQ(slots[labFlashlightSlot].name, "Flashlight");
    ui::ActionBar bar;
    const PlayerClickContext gameplayClick{PlayerPanel::closed, false, false, {}, {800,500}, {}, 80.F,
                                           true, true, {-1.F,0.F,.1F}};
    const auto left = button(SDL_BUTTON_LEFT);
    EXPECT_FALSE(player_click_action(left, gameplayClick, bar, play).item);
    EXPECT_FALSE(world_action_for_key(bar, slots, SDL_SCANCODE_6, {}));
    EXPECT_EQ(bar.selected_slot(), labFlashlightSlot);
    const auto right = player_click_action(button(SDL_BUTTON_RIGHT), gameplayClick, bar, play);
    EXPECT_FALSE(right.item);
    EXPECT_TRUE(right.contextualUse);
    ASSERT_TRUE(play.set_equipped_world_item(*owner));
    const auto emptyAim = Vec3{0.F, 1.F, .01F};
    play.tick({}, emptyAim); // An ordinary world interaction is not an item action.
    EXPECT_FALSE(birch_demo::flashlight_on(play));
    play.tick({}, right.contextualUse ? std::optional{emptyAim} : std::nullopt, {}, {},
              WorldInteractionFallback::equipped_secondary);
    ASSERT_TRUE(birch_demo::flashlight_on(play));
    EXPECT_EQ(std::ranges::count_if(play.last_tick_facts(), [](const GameplayFact &fact) {
        const auto *event = std::get_if<ItemUsed>(&fact);
        return event && event->action == WorldItemAction::secondary;
    }), 1);
    play.tick({}, emptyAim, {}, {}, WorldInteractionFallback::equipped_secondary);
    EXPECT_FALSE(birch_demo::flashlight_on(play));
    auto paused = gameplayClick;
    paused.paused = true;
    EXPECT_FALSE(player_click_action(left, paused, bar, play).item);
    const auto click = player_click_action(left, gameplayClick, bar, play).item;
    ASSERT_TRUE(click);
    EXPECT_EQ(click->item, *owner);
    play.tick({}, {}, click);
    ASSERT_TRUE(birch_demo::flashlight_on(play));
    const auto beam = play.world_spotlight(play.eye(), gameplayClick.aim);
    ASSERT_TRUE(beam);
    EXPECT_NEAR(lengthSquared(beam->direction), 1.F, .00001F);
    EXPECT_NEAR(beam->direction.z, .0995F, .0001F);
    EXPECT_FALSE(play.world_spotlight(play.eye(), {}));
    EXPECT_TRUE(std::ranges::any_of(play.last_tick_facts(), [&](const GameplayFact &fact) {
        const auto *used = std::get_if<ItemUsed>(&fact);
        return used && used->definition == "lab_flashlight" && used->item == *owner;
    }));
    play.tick({}, {}, player_click_action(left, gameplayClick, bar, play).item);
    EXPECT_FALSE(birch_demo::flashlight_on(play));
    EXPECT_FALSE(play.world_spotlight(play.eye(), gameplayClick.aim));
    EXPECT_EQ(birch_demo::flashlight_use(play)->item, *owner); // Not consumed.

    const auto charge = [&] {
        return play.world_item_attributes(*owner)->base<ItemScalar>(birch_demo::flashlightCharge)->raw;
    };
    const auto before = charge();
    const auto duplicate = play.spawn_world_item(birch_demo::labFlashlightId, birch_demo::labFlashlightPickup);
    ASSERT_TRUE(duplicate);
    play.pump();
    const auto secondAim = birch_demo::labFlashlightPickup - play.eye();
    const auto secondTarget = play.hover(play.eye(), secondAim);
    ASSERT_TRUE(secondTarget);
    ASSERT_EQ(secondTarget->entity, duplicate);
    play.tick({}, secondAim, {}, {}, WorldInteractionFallback::equipped_secondary);
    EXPECT_FALSE(birch_demo::flashlight_on(play)); // The real pickup wins over the equipped action.
    ASSERT_TRUE(play.override_world_item(*owner, birch_demo::flashlightTint, Vec3{.4F, .6F, .8F}, 2));
    play.tick({}, {}, click);
    ASSERT_TRUE(play.world_spotlight(play.eye(), emptyAim));
    EXPECT_EQ(play.world_spotlight(play.eye(), emptyAim)->light.color, (Vec3{.4F, .6F, .8F}));
    play.tick({}); // The half-open override expires before this tick's published snapshot.
    ASSERT_TRUE(play.world_spotlight(play.eye(), emptyAim));
    EXPECT_EQ(play.world_spotlight(play.eye(), emptyAim)->light.color, (Vec3{1.50F, 1.43F, 1.25F}));
    for (int n = 2; n < 120; ++n)
        play.tick({});
    ASSERT_TRUE(play.world_spotlight(play.eye(), emptyAim));
    EXPECT_EQ(play.world_spotlight(play.eye(), emptyAim)->light.color, (Vec3{1.50F, 1.43F, 1.25F}));
    EXPECT_EQ(charge(), before - 100);
    EXPECT_EQ(play.world_item_attributes(*duplicate)->base<ItemScalar>(birch_demo::flashlightCharge)->raw, 20000);
    ASSERT_TRUE(play.set_equipped_world_item({}));
    EXPECT_FALSE(birch_demo::flashlight_on(play));
    const auto stowed = charge();
    for (int n = 0; n < 120; ++n)
        play.tick({});
    EXPECT_EQ(charge(), stowed);
    ASSERT_TRUE(play.set_equipped_world_item(*owner));
    ASSERT_TRUE(play.override_world_item(*owner, birch_demo::flashlightRate, ItemScalar{10000}, 260));
    unsigned depletions = 0;
    for (int n = 0; n < 250; ++n) {
        play.tick({}, {}, n == 0 ? click : std::nullopt);
        depletions += static_cast<unsigned>(std::ranges::count_if(play.last_tick_facts(), [&](const GameplayFact &fact) {
            const auto *event = std::get_if<ItemResourceDepleted>(&fact);
            return event && event->item == *owner && event->resource == birch_demo::flashlightCharge;
        }));
    }
    EXPECT_EQ(charge(), 0);
    EXPECT_EQ(depletions, 1U);
    EXPECT_FALSE(play.world_spotlight(play.eye(), emptyAim));
    play.tick({}, {}, click); // Empty batteries reject, rather than emit a successful ItemUsed.
    EXPECT_FALSE(std::ranges::any_of(play.last_tick_facts(), [](const auto &fact) {
        return std::holds_alternative<ItemUsed>(fact);
    }));
    ASSERT_TRUE(play.destroy_world_item(*duplicate));
    EXPECT_EQ(play.world_item_attributes(*duplicate), nullptr);
    const auto replacement = play.spawn_world_item(birch_demo::labFlashlightId, birch_demo::labFlashlightPickup);
    ASSERT_TRUE(replacement);
    EXPECT_EQ(duplicate->index, replacement->index);
    EXPECT_NE(duplicate->generation, replacement->generation);
    EXPECT_FALSE(play.set_equipped_world_item(*duplicate));
    EXPECT_FALSE(play.override_world_item(*duplicate, birch_demo::flashlightTint, Vec3{1,1,1}, 2));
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
