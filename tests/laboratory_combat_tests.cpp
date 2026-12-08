#include "../games/birch_demo/demo_world_play.hpp"
#include "birch/world_play.hpp"

#include <gtest/gtest.h>
#include <chrono>
#include <thread>

using namespace birch;
using namespace birch_demo;

TEST(LaboratoryCombat, UsesThreeItemsPaintsOneVoxelAndResetsOnlyTheAimedDummy) {
    DemoWorldPlay play(WorldMode::laboratory);
    const auto settle = [&] {
        const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(12);
        do {
            play.pump();
            if (play.ready())
                return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        } while (std::chrono::steady_clock::now() < until);
        return false;
    };
    ASSERT_TRUE(settle());
    const auto move = [&](Vec3 feet) {
        play.teleport(feet);
        return settle();
    };
    ASSERT_TRUE(move(kLaboratoryCombat.viewer));
    const auto advance = [&](unsigned ticks) {
        for (unsigned i = 0; i < ticks; ++i) {
            play.pump();
            play.tick({});
        }
    };
    const auto hit = [&](LabCombatItem item, Vec3 aim) {
        const auto request = play.lab_combat_use(item, aim);
        EXPECT_TRUE(request);
        play.tick({}, {}, request);
    };
    const auto aim = [&](std::size_t i) {
        return kLaboratoryCombat.dummies[i] + kLabDummyAim - play.eye();
    };
    ASSERT_TRUE(play.lab_dummy(0));
    EXPECT_FLOAT_EQ(play.lab_dummy(0)->health, 100.F);
    hit(LabCombatItem::marksman, aim(0));
    ASSERT_TRUE(play.lab_hit_snapshot());
    EXPECT_EQ(play.lab_hit_snapshot()->result.entity, play.lab_dummy(0)->entity);
    EXPECT_FLOAT_EQ(play.lab_dummy(0)->health, 60.F);
    EXPECT_TRUE(std::ranges::any_of(play.last_tick_facts(), [](const GameplayFact &f) {
        const auto *use = std::get_if<ItemUsed>(&f);
        return use && use->definition == "lab_marksman";
    }));
    const auto firstConfirmation = play.last_player_hit_tick();
    ASSERT_TRUE(firstConfirmation);
    EXPECT_TRUE(std::ranges::any_of(play.last_tick_facts(), [&](const GameplayFact &fact) {
        const auto *hit = std::get_if<EntityHitConfirmed>(&fact);
        return hit && hit->actor == play.player_handle() && hit->target == play.lab_dummy(0)->entity;
    }));
    hit(LabCombatItem::slingshot, aim(1));
    EXPECT_EQ(play.last_player_hit_tick(), firstConfirmation);
    EXPECT_FLOAT_EQ(play.lab_dummy(1)->health, 100.F);
    advance(75);
    EXPECT_FLOAT_EQ(play.lab_dummy(1)->health, 85.F);
    EXPECT_GT(play.last_player_hit_tick().value_or(0), *firstConfirmation);

    // Deliberate downward aim counters the fixed pop-up of the balloon.
    auto balloonAim = aim(0);
    balloonAim.y -= .78F;
    hit(LabCombatItem::balloon, balloonAim);
    EXPECT_FLOAT_EQ(play.lab_dummy(0)->wet, 0.F);
    advance(150);
    EXPECT_FLOAT_EQ(play.lab_dummy(0)->wet, 1.F);
    EXPECT_FLOAT_EQ(play.lab_dummy(0)->health, 60.F);

    const auto wetConfirmation = play.last_player_hit_tick();
    hit(LabCombatItem::balloon, {-1.F, -.70F, .16F});
    advance(180);
    ASSERT_TRUE(play.lab_hit_snapshot());
    EXPECT_EQ(play.last_player_hit_tick(), wetConfirmation);
    const auto paint = play.lab_hit_snapshot()->result.voxel;
    ASSERT_TRUE(paint);
    EXPECT_TRUE(play.lab_blue_cell(paint->cell));
    EXPECT_FALSE(play.lab_blue_cell({paint->cell.x, paint->cell.y + 1, paint->cell.z}));
    EXPECT_EQ(play.terrain().read_terrain(paint->cell).material, paint->material);

    const auto reset = kLaboratoryCombat.dummies[0] + kLabDummyReset;
    ASSERT_TRUE(move({34.3F, 4.02F, reset.z}));
    const auto resetAim = reset - play.eye();
    const auto hovered = play.hover(play.eye(), resetAim);
    ASSERT_TRUE(hovered);
    EXPECT_EQ(hovered->name, "Reset dummy");
    play.tick({}, resetAim);
    EXPECT_FLOAT_EQ(play.lab_dummy(0)->health, 100.F);
    EXPECT_FLOAT_EQ(play.lab_dummy(0)->wet, 0.F);
    EXPECT_FLOAT_EQ(play.lab_dummy(1)->health, 85.F);
    EXPECT_TRUE(play.lab_blue_cell(paint->cell));
}

TEST(LaboratoryCombat, OtherWorldsDoNotProvisionPracticeItems) {
    DemoWorldPlay play(WorldMode::mini);
    EXPECT_FALSE(play.has_lab_combat());
    EXPECT_FALSE(play.lab_combat_use(LabCombatItem::marksman, {1.F,0.F,0.F}));
    EXPECT_FALSE(play.lab_dummy(0));
}
