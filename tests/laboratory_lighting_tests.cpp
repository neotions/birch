#include "../games/birch_demo/demo_world_play.hpp"
#include "birch/world_play.hpp"

#include <chrono>
#include <gtest/gtest.h>
#include <thread>

using namespace birch;
using namespace birch_demo;

TEST(LaboratoryLighting, WalksThroughHallDoorAndSwitchesEachLampIndependently) {
    DemoWorldPlay play(WorldMode::laboratory);
    const auto *layout = play.definition().laboratory_lighting();
    ASSERT_TRUE(layout);
    play.teleport({37.55F, 4.04F, layout->viewer.z});
    const auto limit = std::chrono::steady_clock::now() + std::chrono::seconds(12);
    do {
        play.pump();
        if (play.ready())
            break;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    } while (std::chrono::steady_clock::now() < limit);
    ASSERT_TRUE(play.ready());
    EXPECT_EQ(play.definition().laboratory_room(play.position()), "Central hall");
    for (int i = 0; i < 200 && play.position().x > layout->viewer.x; ++i) {
        play.tick({{-1.F,0.F,0.F}});
        play.pump();
    }
    EXPECT_EQ(play.definition().laboratory_room(play.position()), "Lighting Chamber");
    EXPECT_NEAR(play.position().x, layout->viewer.x, .1F);

    const auto press = [&](std::size_t i, std::string_view expected) {
        const auto towards = layout->switches[i] - play.eye();
        const auto target = play.hover(play.eye(), towards);
        ASSERT_TRUE(target);
        ASSERT_EQ(target->name, expected);
        play.tick({}, towards);
        EXPECT_TRUE(std::ranges::any_of(play.last_tick_facts(), [&](const GameplayFact &fact) {
            const auto *event = std::get_if<EntityInteracted>(&fact);
            return event && target->entity == event->target;
        }));
        play.pump();
    };
    const auto check = [&](bool warm, bool cool) {
        const auto lights = play.lighting_volume();
        ASSERT_TRUE(lights);
        EXPECT_EQ(lights->lights[0].radius > 0.F, warm);
        EXPECT_EQ(lights->lights[1].radius > 0.F, cool);
    };
    check(false, false);
    press(0, "Warm light switch");
    check(true, false);
    press(1, "Cool light switch");
    check(true, true);
    press(0, "Warm light switch");
    check(false, true);
    press(1, "Cool light switch");
    check(false, false);
}

TEST(LaboratoryLighting, DoesNotAlterMiniWorldLighting) {
    DemoWorldPlay play(WorldMode::mini);
    EXPECT_EQ(play.definition().laboratory_lighting(), nullptr);
    EXPECT_FALSE(play.lighting_volume());
}
