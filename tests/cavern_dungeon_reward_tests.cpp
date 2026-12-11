#include "../games/dangerous_cavern/dungeon_items.hpp"
#include "../games/dangerous_cavern/launch.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <thread>

namespace {
using namespace birch;
using namespace dangerous_cavern;

TEST(DungeonRewards, WeightedChoiceRejectsBiasedWordsAndInvalidTables) {
    constexpr std::array<std::uint64_t, 3> weights{0, 2, 1};
    std::uint64_t word = 0;
    EXPECT_EQ(weighted_choice(weights, [&] { return word++; }), 1U);
    EXPECT_EQ(word, 2U); // Zero is outside the even multiple of the total.
    EXPECT_EQ(weighted_choice(weights, [] { return 2U; }), 2U);
    constexpr std::array<std::uint64_t, 2> overflow{UINT64_MAX,1U}, empty{0U,0U};
    auto noDraw = [] { ADD_FAILURE() << "Invalid weights must not consume RNG"; return 0U; };
    EXPECT_FALSE(weighted_choice(overflow, noDraw));
    EXPECT_FALSE(weighted_choice(empty, noDraw));
}

TEST(DungeonRewards, FixedSlotsGiveOneKeyAndNeverRollBossLoot) {
    std::size_t bonuses = 0;
    for (std::uint64_t seed = 0; seed < 1024U; ++seed) {
        DungeonRewards forward{seed}, backwards{seed};
        EXPECT_FALSE(forward.open(0));
        EXPECT_FALSE(forward.chest(4));
        for (std::size_t room = 0; room < DungeonRewards::roomCount; ++room) {
            ASSERT_TRUE(forward.clear(room));
            ASSERT_TRUE(forward.open(room));
            EXPECT_FALSE(forward.open(room));
            EXPECT_FALSE(forward.clear(room));
            const auto reversed = DungeonRewards::roomCount - room - 1;
            ASSERT_TRUE(backwards.clear(reversed));
            ASSERT_TRUE(backwards.open(reversed));
        }
        EXPECT_EQ(forward.key_count(), 4U);
        for (std::size_t room = 0; room < DungeonRewards::roomCount; ++room) {
            const auto expected = forward.chest(room)->weapon;
            EXPECT_EQ(expected, backwards.chest(room)->weapon);
            if (expected) {
                ++bonuses;
                ASSERT_NE(*expected, DungeonWeapon::iceWand);
                EXPECT_FALSE(forward.claim(room, [](auto) { return false; }));
                EXPECT_EQ(forward.chest(room)->weapon, expected);
                EXPECT_TRUE(forward.claim(room, [&](auto weapon) { return weapon == expected; }));
                EXPECT_FALSE(forward.claim(room, [](auto) { return true; }));
            }
        }
    }
    EXPECT_GT(bonuses, 1900U);
    EXPECT_LT(bonuses, 2196U);
}

TEST(DungeonRewards, FrozenEnemyThawsAfterExactlyTwoSecondsWithoutRefresh) {
    EntityRegistry entities;
    const auto mob = entities.spawn({});
    ASSERT_TRUE(entities.attachHealth(mob, {0.F, 10.F, 10.F}));
    constexpr GrowthTick start = 100;
    std::uint64_t serial = 1;
    while (!has_cavern_freeze(entities, mob, start) && serial < 128U)
        ice_wand_impact(entities, mob, start, serial++);
    ASSERT_TRUE(has_cavern_freeze(entities, mob, start));
    for (; serial < 256; ++serial)
        ice_wand_impact(entities, mob, start+1, serial);
    EXPECT_TRUE(has_cavern_freeze(entities, mob, start+freezeTicks-1));
    EXPECT_FALSE(has_cavern_freeze(entities, mob, start+freezeTicks));
}

ColumnRuntimeConfig test_tuning() {
    ColumnRuntimeConfig config{};
    config.column_bytes = 48U * 1024U * 1024U;
    return config;
}

bool settle(WorldPlay &play) {
    const auto deadline = std::chrono::steady_clock::now()+std::chrono::seconds(25);
    while (!play.ready() && std::chrono::steady_clock::now() < deadline) {
        play.pump();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return play.ready();
}

TEST(DungeonRewards, ARealDevItemInvokesWardWithoutChargingTheOtherClass) {
    WorldPlay play{dangerous_cavern::load(std::filesystem::path(BIRCH_CAVERN_TEST_PACK)), nullptr,
                   test_tuning(), {}, dangerous_cavern::playable_bounds()};
    ASSERT_TRUE(settle(play));
    DisciplineActions actions(play, Discipline::ranged);
    const auto startingFocus = actions.resource();
    ASSERT_TRUE(startingFocus);
    EXPECT_EQ(startingFocus->current, 50U);
    EXPECT_EQ(startingFocus->maximum, resourceCap);
    install_dev_ability_items(play, actions);
    const auto item = play.grant_world_item(devAbilityIds[1]);
    ASSERT_TRUE(item);
    ASSERT_TRUE(play.set_equipped_world_item(*item));
    play.tick({}, {}, ItemUseRequest{*item}, {}, WorldInteractionFallback::none);
    EXPECT_EQ(actions.resource()->current, startingFocus->current);
    EXPECT_EQ(play.entities().hit_absorb_remaining(play.player_handle()), wardDuration);
    EXPECT_FALSE(actions.armed()); // The real R slot is still Ranged.
    EXPECT_EQ(actions.timers()[1].remaining, wardDuration);
    const auto enemy = play.spawn_mortal_entity(play.position()+Vec3{1,0,0}, {0.F,10.F,10.F});
    ASSERT_TRUE(enemy);
    const auto health = play.health();
    ASSERT_TRUE(play.apply_entity_hit(*enemy, play.player_handle(), Attribute::health, -1.F));
    EXPECT_EQ(play.health(), health);
    EXPECT_EQ(actions.timers()[1].remaining, 0U);
    play.tick({});
    EXPECT_EQ(actions.resource()->current, startingFocus->current);
    const auto keenKit = play.grant_world_item(devAbilityIds[2]);
    ASSERT_TRUE(keenKit);
    ASSERT_TRUE(play.set_equipped_world_item(*keenKit));
    play.tick({}, {}, ItemUseRequest{*keenKit}, {}, WorldInteractionFallback::none);
    EXPECT_EQ(actions.sword_damage_scale(), HitProcs::criticalMultiplier);
    EXPECT_EQ(actions.resource()->current, startingFocus->current);
    const auto arrowKit = play.grant_world_item(devAbilityIds[0]);
    ASSERT_TRUE(arrowKit);
    ASSERT_TRUE(play.set_equipped_world_item(*arrowKit));
    play.tick({}, {}, ItemUseRequest{*arrowKit}, {}, WorldInteractionFallback::none);
    EXPECT_TRUE(actions.armed());
    EXPECT_EQ(actions.resource()->current, startingFocus->current);
    const auto arrow = actions.next_attack(birch_demo::DangerousItem::bow);
    ASSERT_TRUE(arrow.onHit);
    EXPECT_EQ(arrow.onHit->id, "cavern:flaming-arrow");
    EXPECT_FALSE(actions.armed());
    EXPECT_EQ(actions.resource()->current, startingFocus->current);
}

TEST(DungeonRewards, IceWandReusesRealCastAndSendsAColdBolt) {
    using namespace birch_demo;
    WorldPlay play{dangerous_cavern::load(std::filesystem::path(BIRCH_CAVERN_TEST_PACK)), nullptr,
                   test_tuning(), {}, dangerous_cavern::playable_bounds()};
    ASSERT_TRUE(settle(play));
    const auto enemyPosition = play.position() + Vec3{-2.1F,0.F,0.F};
    const auto target = play.spawn_mortal_entity(enemyPosition, {0.F,1000.F,1000.F});
    ASSERT_TRUE(target);
    const std::array boxes{HitBox{*target,0,{enemyPosition+Vec3{-.28F,.05F,-.28F},
                                            enemyPosition+Vec3{.28F,1.80F,.28F}}}};
    const DangerousItems items{play, DangerousItems::Placements{},
        [&] { return std::span<const HitBox>{boxes}; }, {}, true, dungeonWeaponVariants, false};
    EXPECT_FALSE(items.request_for_slot(play, 9)); // Definitions never give items to normal Play.
    const auto ice = play.grant_world_item(dungeonWeaponIds[3]);
    ASSERT_TRUE(ice);
    ASSERT_TRUE(play.set_equipped_world_item(*ice));
    EXPECT_EQ(items.slot_name(9), "Ice Wand");
    const auto request = items.request_for_slot(play, 9);
    ASSERT_TRUE(request);
    EXPECT_EQ(request->item, *ice);
    const auto pose = items.held(play, 9);
    ASSERT_TRUE(pose);
    EXPECT_TRUE(pose->accent);
    bool sawBlue = false;
    for (std::size_t i = 0; i < 24 && !frozen(play,*target); ++i) {
        const auto aim = enemyPosition + Vec3{0.F,1.4F,0.F} - play.eye();
        play.tick({}, {}, ItemUseRequest{*ice,aim});
        ASSERT_TRUE(play.item_cast());
        EXPECT_EQ(play.item_cast()->completes - play.item_cast()->started,
                  dangerous_item_detail::wandCastTicks);
        for (unsigned t = 0; t < 105U; ++t) {
            play.tick({});
            for (const auto &bolt : play.game_projectiles())
                sawBlue = sawBlue || (bolt.color.b > bolt.color.r && bolt.light &&
                                     bolt.light->color.z > bolt.light->color.x);
        }
    }
    EXPECT_TRUE(sawBlue);
    EXPECT_LT(play.entities().health(*target).value_or(1000.F), 1000.F);
    EXPECT_TRUE(frozen(play,*target));
}
} // namespace
