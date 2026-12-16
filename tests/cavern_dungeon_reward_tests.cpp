#include "../games/dangerous_cavern/dungeon_test.hpp"
#include "../games/dangerous_cavern/upfall.hpp"
#include "../games/dangerous_cavern/strange_dimension.hpp"
#include "../games/dangerous_cavern/aim_feedback.hpp"
#include "../games/dangerous_cavern/trail_rewards.hpp"
#include "../games/dangerous_cavern/quest_rules.hpp"
#include "../games/dangerous_cavern/rewards_save.hpp"
#include "../games/dangerous_cavern/launch.hpp"
#include "../games/dangerous_cavern/knockwater_runtime.hpp"
#include "../games/dangerous_cavern/knockwater_save.hpp"
#include "../games/dangerous_cavern/knockwater_scene.hpp"
#include "../games/dangerous_cavern/knockwater_visual.hpp"
#include "../games/dangerous_cavern/solo_landing.hpp"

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

TEST(DungeonRewards, VictoryIsPermanentAcrossRetriesAndConflictingWriters) {
    const auto file = std::filesystem::temp_directory_path() /
        ("birch-hart-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".save");
    {
        knockwater::ExpeditionSave first{file}, otherWriter{file};
        EXPECT_FALSE(first.saved());
        EXPECT_TRUE(first.finish(false));
        EXPECT_FALSE(std::filesystem::exists(file));
        (void)first.poll(true);
        ASSERT_TRUE(first.finish(true));
        ASSERT_TRUE(otherWriter.finish(true));
        EXPECT_TRUE(knockwater::ExpeditionSave{file}.saved());
    }
    std::filesystem::remove(file);
    SaveSlot invalid{file};
    ASSERT_EQ(invalid.replace({SaveSlotStatus::missing},{1,"other"}),SaveSlotStatus::ok);
    EXPECT_THROW((void)knockwater::ExpeditionSave{file},std::runtime_error);
    ASSERT_EQ(invalid.read(1).snapshot->payload,"other");
    std::filesystem::remove(file);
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
    // Mirror the co-op host and the packed traversal tests. The cage moves
    // through multiple resident columns while the spring is live.
    config.resident_bytes = 640U * 1024U * 1024U;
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

namespace kw = dangerous_cavern::knockwater;
struct ExpeditionFixture {
    WorldPlay play{kw::load_pack(std::filesystem::path{BIRCH_CAVERN_DUNGEON_TEST_PACK}), nullptr,
                   test_tuning(), {}, kw::bounds};
    std::array<EntityHandle,1> actors{play.player_handle()};
    kw::ExpeditionState state;
    kw::ExpeditionRuntime expedition{play,state,[](auto){},
        [this]{return std::span<const EntityHandle>{actors};},
        [](auto){return kw::PlayerId{1};}, [](auto){},true};

    void step() {
        play.pump();
        expedition.pre_tick();
        play.tick({});
        expedition.post_tick();
    }
    bool operate(kw::Use use) {
        const auto s = std::ranges::find(kw::stations,use,&kw::Station::use);
        if (s == kw::stations.end()) return false;
        const auto target = s->feet + Vec3{0,.95F,0};
        if (!play.interact(play.player_handle(),normalized(target-play.eye()))) return false;
        step();
        return true;
    }
    bool arrive(Vec3 goal) {
        const auto deadline = std::chrono::steady_clock::now()+std::chrono::seconds(24);
        while (lengthSquared(play.position()-goal) > 2.F && std::chrono::steady_clock::now()<deadline) {
            step();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return lengthSquared(play.position()-goal) <= 2.F;
    }
};

TEST(TrailRewards, OldAccountsMigrationStableBalanceAndConflict) {
    const auto file = std::filesystem::temp_directory_path() /
        ("birch-purse-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    RewardsSave store(file), other(file);
    EXPECT_EQ(store.initial(false).unlocks,0);
    auto p=store.initial(true);
    ASSERT_EQ(p.unlocks,Rewards::ice | Rewards::strangeMatter);
    EXPECT_EQ(p.returnUntil,0U);
    EXPECT_EQ(p.matterUntil,0U);
    p.coins=15;
    ASSERT_TRUE(store.poll(p));
    p.coins-=4;
    p.skills.grant(Skill::fishing,125);
    p.skills.land(2,67);
    p.skills.bits|=SkillProgress::floatKit;
    p.feastUntil=1800000000;
    ASSERT_TRUE(p.assign(8,1));
    ASSERT_TRUE(store.flush(p));
    EXPECT_FALSE(other.flush(p));
    EXPECT_EQ(RewardsSave(file).initial(false),p);
    std::filesystem::remove(file);
}

TEST(TrailRewards, LegacyCacheIceAloneDoesNotGrantMatterAndBothTravelTimersPersist) {
    const auto file = std::filesystem::temp_directory_path() /
        ("birch-travel-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    SaveSlot slot{file};
    ASSERT_EQ(slot.replace({SaveSlotStatus::missing}, {1, "11 4 1800000000 0 v2 125"}), SaveSlotStatus::ok);
    RewardsSave legacy{file};
    auto rewards = legacy.initial(false);
    ASSERT_EQ(rewards.unlocks, Rewards::ice);
    EXPECT_EQ(rewards.skills.bits, 125U);
    EXPECT_EQ(rewards.returnUntil, 0U);
    EXPECT_EQ(rewards.matterUntil, 0U);
    rewards.matterUntil = 1800001100;
    EXPECT_FALSE(legacy.poll(rewards));
    rewards = legacy.initial(true);
    ASSERT_TRUE(rewards.unlocks & Rewards::strangeMatter);
    rewards.returnUntil = 1800001000;
    ASSERT_TRUE(legacy.poll(rewards));
    rewards.matterUntil = 1800001100;
    ASSERT_TRUE(legacy.flush(rewards));
    EXPECT_EQ(RewardsSave(file).initial(false), rewards);
    rewards.returnUntil = 253402300800ULL;
    EXPECT_FALSE(rewards.valid());
    std::filesystem::remove(file);
}

TEST(TrailRewards, HotbarSwapsAreReversibleAndBounded) {
    Rewards p;
    for(unsigned i=0;i<10;++i) for(unsigned j=0;j<10;++j) {
        ASSERT_TRUE(p.assign(i,j));
        EXPECT_EQ(p.binding(i),j);
        EXPECT_EQ(p.binding(j),i);
        ASSERT_TRUE(p.valid());
        ASSERT_TRUE(p.assign(i,i));
        EXPECT_EQ(p.layout,0U);
    }
    EXPECT_FALSE(p.assign(10,0));
    EXPECT_FALSE(p.assign(0,10));
    p.layout=0x9876543211ULL;
    EXPECT_FALSE(p.valid());
}

TEST(TrailRewards, EachActorHasOneClaimAndTheRollNeverReplacesOwnedGear) {
    using namespace birch_demo;
    ExpeditionFixture run;
    ASSERT_TRUE(settle(run.play));
    DangerousItems items{run.play, DangerousItems::Placements{}, {}, {}, true, dungeonWeaponVariants, false};
    auto &play=run.play;
    const auto hero=play.player_handle();
    trail::install(play, true, run.state, [hero](EntityHandle actor) { return actor == hero ? 1U : 2U; });
    trail::Rolls rolls;
    for(auto &d:rolls.draws) d={14,0};
    auto &bag=run.state.supplies[1];
    auto &other=run.state.supplies[2];
    trail::visit(play,hero,bag,1);
    EXPECT_EQ(play.owned_world_items(hero).size(),0U);
    for (unsigned i=4;i<8;++i) {
        const auto at = trail::caches[i].at;
        play.teleport(at + Vec3{0, .05F, 0});
        ASSERT_TRUE(settle(play));
        const auto mate = play.spawn_mortal_entity(play.position(), {0, 100, 100});
        ASSERT_TRUE(mate);
        ASSERT_TRUE(trail::restore(play, *mate, other.saved));
        const auto before = bag.saved;
        trail::open(play,hero,bag,i,rolls);
        trail::open(play,*mate,other,i,rolls);
        ASSERT_EQ(bag.loot, other.loot);
        EXPECT_EQ(before,bag.saved);
        EXPECT_FALSE(trail::take_loot(play, *mate, run.state, 1, 0, bag.loot.serial));
        ASSERT_TRUE(trail::take_loot(play, hero, run.state, 1, 0, bag.loot.serial));
        EXPECT_EQ(other.saved, before);
        ASSERT_TRUE(trail::take_loot(play, *mate, run.state, 2, 0, other.loot.serial));
        EXPECT_EQ(bag.saved,other.saved);
        EXPECT_FALSE(trail::take_loot(play, hero, run.state, 1, 0, bag.loot.serial));
        trail::open(play,hero,bag,i,rolls);
        EXPECT_EQ(bag.loot.source, LootView::closed);
        EXPECT_EQ(bag.saved,other.saved);
        ASSERT_TRUE(play.despawn_game_actor(*mate));
    }
    EXPECT_EQ(bag.saved.coins,17U); // Four cave caches plus the five-coin all-gear bonus.
    EXPECT_EQ(bag.saved.unlocks,7U);
    EXPECT_EQ(play.owned_world_items(hero).size(),7U);
    EXPECT_TRUE(trail::restore(play,hero,bag.saved));
    EXPECT_EQ(play.owned_world_items(hero).size(),7U);
    EXPECT_FALSE(play.world_item_request(hero,dungeonWeaponIds[0]));
    bag.claimed |= 8U;
    trail::visit(play,hero,bag,0);
    // Even a forged contact cannot redeem a manifest from inside the cave.
    EXPECT_FALSE(reply(play,hero,run.state,1,Reply::manifest,bag.talkSerial));
    EXPECT_EQ(bag.saved.price(false),4U);
    EXPECT_EQ(bag.saved.price(true),6U);
    trail::visit(play,hero,bag,1);
    trail::visit(play,hero,bag,2);
    EXPECT_EQ(bag.saved.coins,7U);
    EXPECT_EQ(other.saved.coins,17U);
    const auto count=play.owned_world_items(hero).size();
    ASSERT_TRUE(trail::drink(play,hero,true));
    play.tick({});
    EXPECT_EQ(play.owned_world_items(hero).size(),count-1);
    EXPECT_FALSE(trail::buy(play,hero,bag,true));
    EXPECT_EQ(bag.saved.coins,7U);
    EXPECT_EQ(trail::prize(0,{15,0}),-1);
    EXPECT_EQ(trail::prize(0,{14,2}),2);
    bag.supper(100);
    EXPECT_TRUE(bag.saved.feasting(3699));
    EXPECT_FALSE(bag.saved.feasting(3700));
    bag.supper(200);
    EXPECT_EQ(bag.saved.feastUntil,3800U);
}

TEST(TrailRewards, PartialClaimsSurviveCloseAndReconnectAndRejectStaleOrDistantInput) {
    using namespace birch_demo;
    ExpeditionFixture run;
    auto &play = run.play;
    const auto hero = play.player_handle();
    DangerousItems items{play, DangerousItems::Placements{}, {}, {}, true, dungeonWeaponVariants, false};
    trail::install(play, true, run.state, [](auto) { return 1U; });
    const auto at = trail::caches[4].at;
    play.teleport(at + Vec3{0, .05F, 0});
    ASSERT_TRUE(settle(play));
    auto &bag = run.state.supplies[1];
    auto &rolls = run.state.rolls[1];
    rolls.draws[0] = {0, 0};
    auto search = [&] { trail::open(play, hero, bag, 4, rolls); };
    const auto take = [&](unsigned row) {
        return trail::take_loot(play, hero, run.state, 1, row, bag.loot.serial);
    };
    search();
    const auto first = bag.loot;
    ASSERT_TRUE(first.remaining & loot_bit(LootItem::scimitar));
    EXPECT_TRUE(take(LootView::closed));
    EXPECT_FALSE(take(0));
    EXPECT_EQ(bag.saved, Rewards{});
    EXPECT_TRUE(play.owned_world_items(hero).empty());
    rolls.draws[0] = {99, 2}; // The first offer is already fixed.
    search();
    ASSERT_EQ(bag.loot.remaining, first.remaining);
    EXPECT_NE(bag.loot.serial, first.serial);
    EXPECT_FALSE(trail::take_loot(play, hero, run.state, 1, 0, first.serial));
    EXPECT_FALSE(take(9));
    EXPECT_FALSE(take(unsigned(LootItem::manifest)));
    ASSERT_TRUE(take(unsigned(LootItem::coins)));
    EXPECT_FALSE(take(unsigned(LootItem::coins)));
    EXPECT_EQ(bag.saved.coins, 2U);
    EXPECT_EQ(bag.loot.coins, 0U);
    EXPECT_EQ(bag.saved.unlocks, 0);
    bag.enter_combat();
    EXPECT_FALSE(take(0));
    search();
    EXPECT_EQ(bag.loot.source, LootView::closed);
    bag.work.lockout = 0;
    search();
    play.teleport(kw::spawn);
    ASSERT_TRUE(settle(play));
    EXPECT_FALSE(take(0));
    EXPECT_EQ(bag.loot.source, LootView::closed);
    EXPECT_EQ(bag.saved.unlocks, 0);
    play.teleport(at + Vec3{0, .05F, 0});
    ASSERT_TRUE(settle(play));
    auto &restored = run.state.supplies[2];
    restored = bag;
    trail::open(play, hero, restored, 4, rolls);
    ASSERT_EQ(restored.loot.remaining, loot_bit(LootItem::healing) | loot_bit(LootItem::scimitar));
    for (unsigned n = 0; n < 32 && trail::room(play, hero); ++n)
        ASSERT_TRUE(play.grant_world_item(hero, trail::potion(true)));
    ASSERT_FALSE(trail::room(play, hero));
    const auto serial = restored.loot.serial;
    EXPECT_TRUE(trail::take_loot(play, hero, run.state, 2, 0, serial));
    EXPECT_EQ(restored.saved.unlocks, Rewards::blade);
    EXPECT_EQ(restored.loot.remaining, loot_bit(LootItem::healing));
    EXPECT_EQ(restored.emptyCaches, 0U);
    EXPECT_FALSE(trail::take_loot(play, hero, run.state, 2, 0, serial));
    EXPECT_NE(restored.message.find("room"), std::string::npos);
    ASSERT_TRUE(trail::drink(play, hero, true));
    play.tick({});
    EXPECT_TRUE(trail::take_loot(play, hero, run.state, 2, 0, serial));
    EXPECT_EQ(restored.loot.source, LootView::closed);
    EXPECT_EQ(restored.emptyCaches, 1U << 4);
    EXPECT_EQ(restored.saved.coins, 2U);
    EXPECT_TRUE(play.world_item_request(hero, trail::potion(false)));
}

TEST(BrookLanding, EveryWorkSiteHasAnUnobstructedInteractionFromSolidGround) {
    auto pack = dangerous_cavern::load(std::filesystem::path{BIRCH_CAVERN_TEST_PACK});
    WorldPlay play{std::move(pack), nullptr, test_tuning(), {}, playable_bounds()};
    kw::ExpeditionState state;
    trail::install(play, false, state, [](auto) { return 1U; });
    auto &work = state.supplies[1].work;
    for (const auto &site : brook::stations) {
        SCOPED_TRACE(std::string(site.name));
        bool found = false;
        bool arrived = false;
        for (const Vec3 offset : {Vec3{0, 0, -1.4F}, Vec3{1.4F, 0, 0},
                                  Vec3{0, 0, 1.4F}, Vec3{-1.4F, 0, 0},
                                  Vec3{2.F, 0, .33F}, Vec3{-2.F, 0, .33F},
                                  Vec3{.8F, 0, .33F}, Vec3{-.8F, 0, .33F}}) {
            const auto at = site.feet + offset;
            const CellCoord floor{static_cast<int>(at.x * 3), static_cast<int>(at.y * 3 + .1F) - 1,
                                  static_cast<int>(at.z * 3)};
            const auto &world = play.definition();
            if (!world.materials()[world.material(floor)].solid)
                continue;
            if (!arrived) {
                bool clear = true;
                for (int x = -1; x <= 1; ++x)
                    for (int z = -1; z <= 1; ++z)
                        for (int y = 1; y <= 6; ++y)
                            if (world.materials()[world.material({floor.x+x, floor.y+y, floor.z+z})].solid)
                                clear = false;
                if (!clear) continue;
                ASSERT_NO_THROW(play.teleport(at+Vec3{0, .05F, 0}));
                ASSERT_NO_THROW(ASSERT_TRUE(settle(play)));
                arrived = true;
            }
            if (!play.relocate_actor(play.player_handle(), at)) continue;
            const auto dir = normalized(site.feet + Vec3{0, .48F, 0} - play.eye());
            const auto aim = play.hover(play.eye(), dir);
            if (!aim || !aim->interactable || aim->name != site.name)
                continue;
            EXPECT_EQ(aim->detail, site.action);
            const auto before = work.serial;
            ASSERT_TRUE(play.interact(play.player_handle(), dir));
            play.tick({});
            EXPECT_EQ(work.serial, before + 1);
            work.stop();
            found = true;
            break;
        }
        EXPECT_TRUE(found);
    }
}

TEST(TrailRewards, BetweenTwoFlecksIsPersonalAndDoesNotConsumeTheDrop) {
    Provisions bag;
    using enum flecks::Site;
    flecks::touch(bag, upfall);
    EXPECT_FALSE(bag.saved.unlocks);
    flecks::touch(bag, wood);
    EXPECT_EQ(bag.saved.unlocks, Rewards::touchedRail);
    EXPECT_TRUE(bag.saved.valid());
    flecks::touch(bag, upfall);
    EXPECT_FALSE(bag.saved.unlocks & Rewards::turnedRail);
    bag.saved.unlocks |= Rewards::strangeMatter;
    bag.saved.matterUntil = 12345678;
    flecks::touch(bag, upfall);
    EXPECT_TRUE(bag.saved.unlocks & Rewards::turnedRail);
    EXPECT_TRUE(bag.saved.valid());
    const auto prior = bag.saved;
    flecks::touch(bag, brook);
    EXPECT_EQ(bag.saved, prior);
    EXPECT_TRUE(bag.saved.unlocks & Rewards::strangeMatter);
    EXPECT_EQ(bag.saved.matterUntil, 12345678U);
    bag.saved.unlocks &= ~Rewards::strangeMatter;
    EXPECT_FALSE(bag.saved.valid());
}

TEST(Upfall, TestWeaponsDefaultToFullAndOnlyGrantSelections) {
    dungeon_test::Options options;
    std::vector<std::string_view> kit;
    const auto grant = [&](std::string_view id) { kit.push_back(id); };
    EXPECT_FALSE(options.portal);
    EXPECT_TRUE(options.strange);
    EXPECT_TRUE(options.all());
    EXPECT_EQ(options.grant_kit(Discipline::melee, grant), 4U);
    EXPECT_EQ(kit.size(), 10U);
    options.selected.fill(false);
    kit.clear();
    EXPECT_EQ(options.grant_kit(Discipline::magic, grant), 5U);
    EXPECT_EQ(kit.size(), 3U);
    options.selected[4] = options.selected[6] = true;
    kit.clear();
    EXPECT_EQ(options.grant_kit(Discipline::ranged, grant), 1U);
    ASSERT_EQ(kit.size(), 5U);
    EXPECT_EQ(kit[3], dungeonWeaponIds[1]);
    EXPECT_EQ(kit[4], dungeonWeaponIds[3]);
}

TEST(Upfall, CrossingRequiresAForwardJumpAndChecksOnlyNormalPlay) {
    using enum upfall::Crossing;
    EXPECT_EQ(upfall::route(false, false), none);
    EXPECT_EQ(upfall::route(false, true), dimension);
    EXPECT_EQ(upfall::route(true, false), dimension);
    EXPECT_EQ(upfall::route(true, true), dimension);
    const auto cross = [](bool open, bool walk, float z, float direction) {
        upfall::Jump jump;
        for (int i = -3; i <= 3; ++i)
            if (jump.step({478.63F + .06F * i * direction, 24.F + .04F * (i + 3), z},
                          walk || i == -3, open))
                return true;
        return false;
    };
    EXPECT_TRUE(cross(true, false, 245, 1));
    EXPECT_FALSE(cross(true, true, 245, 1));
    EXPECT_FALSE(cross(false, false, 245, 1));
    EXPECT_FALSE(cross(true, false, 245, -1));
    EXPECT_FALSE(cross(true, false, 249, 1));
}

TEST(Upfall, CreditsUseTheOriginalSpawnEvenWithACaveReturnPosition) {
    const auto credits = SoloTrip::from(1, {}, upfall::Crossing::credits);
    EXPECT_EQ(credits.destination, 0U);
    EXPECT_EQ(credits.landing, SoloTrip::Landing::spawn);
    EXPECT_EQ(SoloTrip::from(1, {}, {}).landing, SoloTrip::Landing::resume);
    EXPECT_EQ(SoloTrip::from(1, {}, upfall::Crossing::dimension).destination, 2U);
    EXPECT_EQ(SoloTrip::from(2, {}, upfall::Crossing::returnBank).landing, SoloTrip::Landing::bank);
    EXPECT_EQ(SoloTrip::from(2, orbs::Kind::home, {}).destination, 0U);
    EXPECT_EQ(SoloTrip::from(2, orbs::Kind::matter, {}).destination, 1U);
}

TEST(Upfall, ColdStartReservesBothEntranceAndBankAtStandardDetail) {
    auto tuning = test_tuning();
    tuning.radii.prefetch = 4;
    tuning.radii.retain = 6;
    auto pack = kw::load_pack(std::filesystem::path{BIRCH_CAVERN_DUNGEON_TEST_PACK});
    EXPECT_EQ(pack.plant_capacity(), 0U);
    EXPECT_FALSE(pack.residents().empty());
    // ColdArrival streams the saved pose as an additional observer.
    WorldPlay cave{std::move(pack), nullptr, tuning, {}, kw::bounds, std::nullopt, 1U};
    ASSERT_TRUE(settle(cave));
    ASSERT_TRUE(prepare_solo_landing(cave, SoloTrip::Landing::bank, [] {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }));
    EXPECT_LT(length(cave.position() - orbs::ledge()), .2F);
}

TEST(Upfall, StrangeOnlyKeepsTheSpawnAndStartsWithTheClassWeapon) {
    for (const auto portal : {false, true}) {
        for (const auto discipline : {Discipline::magic, Discipline::ranged, Discipline::melee}) {
            dungeon_test::Options options;
            options.portal = portal;
            options.strange = false;
            options.selected[1] = false;
            options.select_strange_only();
            EXPECT_EQ(options.portal, portal);
            EXPECT_TRUE(options.strange);
            std::vector<std::string_view> granted;
            const auto slot = options.grant_kit(discipline, [&](auto id) { granted.push_back(id); });
            EXPECT_EQ(slot, dungeon_test::starter(starter_weapon(discipline)).slot);
            EXPECT_EQ(granted.size(), starterTableItems.size() + strangeSet.size());
            for (const auto &look : strangeSet)
                EXPECT_EQ(std::ranges::count(granted, dungeon_test::starter(look.item).id), 1);
            for (const auto &variant : dungeonWeaponVariants)
                EXPECT_EQ(std::ranges::count(granted, variant.id), 0);
        }
    }
}

TEST(Upfall, StrangeSetFollowsTheTestKitWithoutReplacingOwnedItems) {
    using birch_demo::DangerousItems;
    WorldPlay cave{kw::load_pack(std::filesystem::path{BIRCH_CAVERN_DUNGEON_TEST_PACK}),
                   nullptr, test_tuning(), {}, kw::bounds};
    cave.teleport(orbs::ledge());
    WorldPlay shore{dimension::world(), nullptr, test_tuning(), {}, dimension::extent};
    ASSERT_TRUE(settle(cave));
    ASSERT_TRUE(settle(shore));
    DangerousItems a{cave, DangerousItems::Placements{}, {}, {}, true, dungeonWeaponVariants, false};
    DangerousItems b{shore, DangerousItems::Placements{}, {}, {}, true, dungeonWeaponVariants, false};
    dungeon_test::Options kit;
    EXPECT_TRUE(kit.strange);
    auto classic = kit;
    classic.strange = false;
    classic.apply_appearance(a);
    EXPECT_EQ(a.slot_name(4), "Sword");
    kit.apply_appearance(a);
    kit.apply_appearance(b);
    EXPECT_EQ(a.slot_name(9), "Ice Wand");
    EXPECT_EQ(a.slot_name(5), "Torch");
    EXPECT_FALSE(a.request_for_slot(cave, 4));
    kit.grant_kit(Discipline::magic, [&](auto id) { EXPECT_TRUE(cave.grant_world_item(id)); });
    const auto check = [](WorldPlay &world, const DangerousItems &items) {
        for (const auto &look : strangeSet) {
            const auto slot = dungeon_test::starter(look.item).slot;
            EXPECT_EQ(items.slot_name(slot), look.name);
            const auto request = items.request_for_slot(world, slot);
            ASSERT_TRUE(request);
            ASSERT_TRUE(world.set_equipped_world_item(request->item));
            const auto pose = items.held(world, slot);
            ASSERT_TRUE(pose);
            EXPECT_EQ(pose->kind, look.item);
            EXPECT_EQ(pose->silhouette, birch_demo::HeldSilhouette::splitStone);
            const auto original = DangerousItems::request(world, slot);
            ASSERT_TRUE(original);
            EXPECT_EQ(request->item, original->item);
        }
    };
    check(cave, a);
    ASSERT_EQ(cave.transfer_player_to(shore), PlayerTransferResult::success);
    check(shore, b);
    ASSERT_EQ(shore.transfer_player_to(cave), PlayerTransferResult::success);
    check(cave, a);
}

TEST(Upfall, ActualMotorCanJumpFromSubmergedStepAndReturnThroughLight) {
    WorldPlay cave{kw::load_pack(std::filesystem::path{BIRCH_CAVERN_DUNGEON_TEST_PACK}),
                   nullptr,
                   test_tuning(),
                   {},
                   kw::bounds};
    cave.teleport(orbs::ledge());
    ASSERT_TRUE(settle(cave));
    upfall::Jump jump;
    // Walk from the exact test spawn to the shallow step. No teleport,
    // passage interaction or completed hunt is needed to reach the jump.
    for (const auto target : {Vec3{477, 24, 249}, Vec3{477, 24, 245}}) {
        for (int i = 0; i < 360; ++i) {
            auto delta = target - cave.position();
            delta.y = 0;
            if (length(delta) < .22F)
                break;
            cave.tick({normalized(delta)});
            ASSERT_FALSE(jump.step(cave.position(), cave.grounded(), true));
        }
        ASSERT_LT(length(target - cave.position()), .7F)
            << cave.position().x << " " << cave.position().z;
    }
    bool crossed = false;
    for (int i = 0; i < 180; ++i) {
        cave.tick({i < 40 ? Vec3{} : Vec3{1, 0, 0}, i == 46});
        if (jump.step(cave.position(), cave.grounded(), true)) {
            crossed = true;
            break;
        }
    }
    ASSERT_TRUE(crossed) << cave.position().x << " " << cave.position().y;
    WorldPlay shore{dimension::world(), nullptr, test_tuning(), {}, dimension::extent};
    ASSERT_TRUE(settle(shore));
    brook::register_supplies(cave);
    brook::register_supplies(shore);
    ASSERT_TRUE(cave.grant_world_item(brook::supply(brook::Supply::timber).id));
    using birch_demo::DangerousItems;
    const DangerousItems caveItems{cave, DangerousItems::Placements{}, {},   {},
                                   true, dungeonWeaponVariants,        false};
    const DangerousItems shoreItems{shore, DangerousItems::Placements{}, {},   {},
                                    true,  dungeonWeaponVariants,        false};
    dungeon_test::Options options;
    options.selected.fill(false);
    options.selected.back() = true;
    EXPECT_EQ(options.grant_kit(Discipline::magic,
                                [&](auto id) { EXPECT_TRUE(cave.grant_world_item(id)); }),
              9U);
    const auto wait = [] { std::this_thread::sleep_for(std::chrono::milliseconds(1)); };
    ASSERT_TRUE(prepare_solo_landing(shore, SoloTrip::Landing::spawn, wait));
    ASSERT_EQ(cave.transfer_player_to(shore), PlayerTransferResult::success);
    EXPECT_LT(length(shore.position() - dimension::landing), .2F);
    EXPECT_TRUE(shoreItems.request_for_slot(shore, 9));
    EXPECT_FALSE(shoreItems.request_for_slot(shore, 2));
    EXPECT_EQ(brook::quantity(shore, shore.player_handle(), brook::Supply::timber), 1U);
    EXPECT_FALSE(dimension::returning(shore.position()));
    for (int i = 0; i < 240 && !dimension::returning(shore.position()); ++i)
        shore.tick({{0, 0, -1}});
    ASSERT_TRUE(dimension::returning(shore.position()));
    ASSERT_TRUE(prepare_solo_landing(cave, SoloTrip::Landing::bank, wait));
    ASSERT_EQ(shore.transfer_player_to(cave), PlayerTransferResult::success);
    EXPECT_LT(length(cave.position() - orbs::ledge()), .28F);
    EXPECT_TRUE(caveItems.request_for_slot(cave, 9));
    EXPECT_FALSE(caveItems.request_for_slot(cave, 2));
    EXPECT_EQ(brook::quantity(cave, cave.player_handle(), brook::Supply::timber), 1U);
}

TEST(Upfall, GeneratedBranchesHaveDryFootingAndClearance) {
    using dimension::Passage;
    for (unsigned seed = 0; seed < 128; ++seed) {
        const Passage plan(seed);
        const dimension::Shore shore(seed);
        int forks = 0;
        for (int z = Passage::start; z <= Passage::end; ++z) {
            const auto &row = plan.at(z);
            if ((z - Passage::start) % Passage::stride == Passage::span / 2)
                forks += row.split;
            for (bool high : {false, true}) {
                const auto &prev = plan.at(z - 1);
                const auto before = high ? prev.high : prev.low;
                const auto track = high ? row.high : row.low;
                ASSERT_LE(std::abs(track.x - before.x), 3);
                ASSERT_LE(std::abs(track.y - before.y), 1);
                for (int x = track.x - 2; x <= track.x + 2; ++x) {
                    std::array<MaterialId, 128> cells{};
                    shore.sample_column(x, z, cells);
                    ASSERT_TRUE(shore.materials()[cells[track.y - 1]].solid) << seed << " " << x << " " << z;
                    for (int y = track.y; y < track.y + 7; ++y)
                        ASSERT_EQ(cells[y], 0) << seed << " " << x << " " << y << " " << z;
                }
            }
        }
        EXPECT_EQ(forks, 2);
    }
}

TEST(Upfall, EachSeedConnectsThreeDistinctRoomsWithNarrowMouths) {
    using dimension::Passage;
    unsigned firstRooms = 0;
    for (unsigned seed = 0; seed < 32; ++seed) {
        const Passage plan(seed);
        const dimension::Shore shore(seed);
        firstRooms |= 1U << static_cast<unsigned>(plan.rooms.front().kind);
        unsigned visited = 0;
        for (const auto &room : plan.rooms) {
            visited |= 1U << static_cast<unsigned>(room.kind);
            const auto [kind, x, z] = room;
            for (int side : {-1, 1}) {
                const int mouth = z + side * (Passage::Room::half - 2);
                EXPECT_EQ(shore.ground_height(x, mouth), 24);
                EXPECT_EQ(shore.material({x, 30, mouth}), 0);
                EXPECT_NE(shore.material({x, 42, mouth}), 0);
                EXPECT_NE(shore.material({x + 15, 26, mouth}), 0);
                EXPECT_EQ(shore.material({x + 15, 29, z}), 0);
            }
            if (kind == Passage::Kind::pool) {
                EXPECT_LT(shore.ground_height(x, z), 22);
                EXPECT_EQ(shore.material({x, 21, z}), shore.materials().find("strange:lake"));
            } else if (kind == Passage::Kind::grove) {
                EXPECT_EQ(shore.ground_height(x, z), 24);
                const CellCoord root{x, 71, z};
                EXPECT_EQ(shore.plant_owner(root, shore.material(root)), root);
            } else {
                EXPECT_GT(shore.ground_height(x, z), 50);
            }
        }
        EXPECT_EQ(visited, 7U);
    }
    EXPECT_EQ(firstRooms, 7U);
}

TEST(Upfall, SeedReplaysTerrainAndChangesRoutesBeyondTheShore) {
    const dimension::Shore a(17), replay(17), b(71);
    std::array<MaterialId, 128> first{}, again{}, other{};
    int changed = 0;
    for (int z = 0; z < dimension::extent.max.z; z += 3)
        for (int x = 0; x < 256; x += 5) {
            a.sample_column(x, z, first);
            b.sample_column(x, z, other);
            replay.sample_column(x, z, again);
            ASSERT_EQ(first, again);
            if (z < 196) ASSERT_EQ(first, other);
            if (a.ground_height(x, z) != b.ground_height(x, z)) ++changed;
        }
    EXPECT_GT(changed, 500);
}

TEST(Upfall, MotorWalksGeneratedLowRoadAndReturnsOnHighRoad) {
    using dimension::Passage;
    constexpr unsigned seed = 17;
    const Passage plan(seed);
    WorldPlay play{dimension::world(seed), nullptr, test_tuning(), {}, dimension::extent};
    ASSERT_TRUE(settle(play));
    for (int direction : {1, -1}) {
        for (int z = direction > 0 ? 45 : Passage::end;
             z >= 30 && z <= Passage::end; z += direction * 2) {
            const auto &row = plan.at(z);
            const int x = direction > 0 ? row.low.x : row.high.x;
            const Vec3 target{(x + .5F) / 3.F, 0, (z + .5F) / 3.F};
            auto distance = [&] {
                auto delta = target - play.position();
                delta.y = 0;
                return delta;
            };
            for (int n = 0; n < 220 && length(distance()) > .18F; ++n) {
                play.pump();
                if (n > 60) std::this_thread::sleep_for(std::chrono::milliseconds(1));
                play.tick({normalized(distance())});
            }
            ASSERT_LT(length(distance()), .22F) << direction << " at " << x << ", " << z;
        }
    }
    EXPECT_TRUE(dimension::returning(play.position()));
}

TEST(Upfall, ShoreHasContinuousFootingAndHeadroom) {
    dimension::Shore shore;
    int y = 24;
    for (int z = 30; z <= 210; ++z) {
        const auto ground = shore.ground_height(127, z);
        ASSERT_LE(std::abs(ground - y), 1) << z;
        y = ground;
        for (int x = 126; x <= 128; ++x) {
            ASSERT_NE(shore.material({x, y - 1, z}), 0) << z;
            for (int dy = 0; dy < 6; ++dy)
                ASSERT_EQ(shore.material({x, y + dy, z}), 0) << z;
        }
    }
}

TEST(Upfall, ShorePlantsHaveRootsAndTheReturnLightIsOpen) {
    dimension::Shore shore;
    for (int x = 121; x <= 133; ++x)
        for (int y = 24; y <= 42; ++y)
            ASSERT_EQ(shore.material({x, y, 30}), 0);
    std::array<MaterialId, 128> cells{};
    int trees = 0;
    for (int x = 0; x < 256; ++x) {
        for (int z = 0; z < dimension::extent.max.z; ++z) {
            const auto sample = shore.sample_column(x, z, cells);
            if (!sample.plant) continue;
            const auto root = sample.plant->root;
            ASSERT_EQ(shore.plant_owner(root, shore.material(root)), root);
            EXPECT_GT(root.y, shore.ground_height(x, z));
            EXPECT_TRUE(shore.materials()[shore.material({x, root.y + 1, z})].solid);
            ++trees;
        }
    }
    EXPECT_EQ(trees, 3 + 2 * dimension::Passage::count + 5);
    ASSERT_FALSE(shore.residents().empty());
    for (const auto &fern : shore.residents()) {
        const auto [x, y, z] = fern.home;
        EXPECT_TRUE(fern.plant);
        EXPECT_TRUE(shore.materials()[shore.material({x, y - 1, z})].solid);
        EXPECT_EQ(shore.material(fern.home), 0) << x << ", " << z;
    }
}

TEST(TrailRewards, StrangeMatterAllFiveLandingsAndTheUnclearedWayHomeAreSafe) {
    ExpeditionFixture run;
    auto &play = run.play;
    run.state.supplies[1].saved.unlocks |= Rewards::strangeMatter;
    play.teleport(orbs::ledge());
    ASSERT_TRUE(settle(play));
    for (unsigned slot = 0; slot < 5; ++slot) {
        const auto p = orbs::ledge(slot);
        ASSERT_TRUE(play.relocate_actor(play.player_handle(), p)) << slot;
        for (int i=0;i<10;++i) run.step();
        EXPECT_LT(length(play.position()-p),.28F) << slot;
    }
    ASSERT_TRUE(play.relocate_actor(play.player_handle(), orbs::ledge(1)));
    ASSERT_TRUE(run.operate(kw::Use::ascend));
    EXPECT_TRUE(run.arrive(kw::entranceShortcut));
    EXPECT_FALSE(run.state.view.cleared);
    EXPECT_FALSE(run.state.view.complete);
}

TEST(TrailRewards, StrangeMatterThenHomeDoesNotTurnTheCaveMouthIntoAPortal) {
    WorldPlay cave{kw::load_pack(std::filesystem::path{BIRCH_CAVERN_DUNGEON_TEST_PACK}),
                   nullptr, test_tuning(), {}, kw::bounds};
    WorldPlay brook{dangerous_cavern::load(std::filesystem::path{BIRCH_CAVERN_TEST_PACK}),
                    nullptr, test_tuning(), {}, playable_bounds()};
    const auto wait = [] { std::this_thread::sleep_for(std::chrono::milliseconds(1)); };
    ASSERT_TRUE(settle(cave));
    ASSERT_TRUE(settle(brook));
    ASSERT_TRUE(prepare_solo_landing(cave, SoloTrip::Landing::bank, wait));
    ASSERT_LT(length(cave.position() - orbs::ledge()), .28F);
    ASSERT_TRUE(prepare_solo_landing(brook, SoloTrip::Landing::spawn, wait));
    ASSERT_EQ(cave.transfer_player_to(brook), PlayerTransferResult::success);
    EXPECT_LT(length(brook.position() - brook.definition().spawn()), .28F);
    ASSERT_TRUE(prepare_solo_landing(cave, SoloTrip::Landing::spawn, wait));
    ASSERT_EQ(brook.transfer_player_to(cave), PlayerTransferResult::success);
    EXPECT_LT(length(cave.position() - kw::spawn), .28F);
}

TEST(TrailRewards, NellOnlyAcceptsTheCurrentPlayersConfirmedOfferInReach) {
    auto pack = dangerous_cavern::load(std::filesystem::path{BIRCH_CAVERN_TEST_PACK});
    WorldPlay play{std::move(pack), nullptr, test_tuning(), {}, playable_bounds()};
    kw::ExpeditionState state;
    trail::install(play, false, state, [](auto) { return 1U; });
    const auto hero = play.player_handle();
    auto &bag = state.supplies[1];
    auto &other = state.supplies[2];
    const auto approach = trail::counter + Vec3{-1.5F, .05F, 0};
    play.teleport(approach);
    ASSERT_TRUE(settle(play));
    const auto greet = [&] {
        const auto before = bag.talkSerial;
        const auto direction = normalized(trail::counter + Vec3{0, 1.05F, 0} - play.eye());
        if (!play.interact(hero, direction)) return false;
        play.tick({});
        return bag.talk == Talk::nell && bag.talkSerial != before;
    };
    ASSERT_TRUE(greet());
    EXPECT_EQ(bag.highWater, 0);
    EXPECT_TRUE(bag.message.empty());
    const auto first = bag.talkSerial;
    EXPECT_FALSE(reply(play, hero, state, 2, Reply::highWater, first));
    EXPECT_EQ(other.talk, Talk::none);
    EXPECT_EQ(other.highWater, 0);
    EXPECT_FALSE(reply(play, hero, state, 1, Reply::manifest, first));
    ASSERT_TRUE(reply(play, hero, state, 1, Reply::leave, first));
    EXPECT_EQ(bag.highWater, 0);
    EXPECT_FALSE(reply(play, hero, state, 1, Reply::highWater, first));
    ASSERT_TRUE(greet());
    const auto interrupted = bag.talkSerial;
    bag.enter_combat();
    EXPECT_EQ(bag.talk, Talk::none);
    EXPECT_FALSE(reply(play, hero, state, 1, Reply::highWater, interrupted));
    EXPECT_FALSE(greet());
    EXPECT_NE(bag.message.find("fighting"), std::string::npos);
    bag.work.lockout = 0;
    EXPECT_FALSE(reply(play, hero, state, 1, Reply::highWater, interrupted));
    EXPECT_EQ(bag.highWater, 0);
    ASSERT_TRUE(greet());
    EXPECT_FALSE(reply(play, hero, state, 1, Reply::highWater, first));
    const auto nextContact = bag.talkSerial;
    play.teleport(approach - Vec3{12, 0, 0});
    ASSERT_TRUE(settle(play));
    EXPECT_FALSE(reply(play, hero, state, 1, Reply::highWater, nextContact));
    EXPECT_EQ(bag.highWater, 0);
    play.teleport(approach);
    ASSERT_TRUE(settle(play));
    ASSERT_TRUE(greet());
    ASSERT_TRUE(reply(play, hero, state, 1, Reply::highWater, bag.talkSerial));
    EXPECT_EQ(bag.talk, Talk::none);
    EXPECT_EQ(bag.highWater, 1);
    EXPECT_FALSE(reply(play, hero, state, 1, Reply::highWater, bag.talkSerial));
    EXPECT_EQ(bag.saved.unlocks, 0U);
    ASSERT_TRUE(greet());
    EXPECT_EQ(bag.nell_offer(), Reply::leave);
    // A newly collected manifest needs a new offer, even if client input was delayed.
    bag.claimed |= 8U;
    EXPECT_FALSE(reply(play, hero, state, 1, Reply::manifest, bag.talkSerial));
    ASSERT_TRUE(greet());
    ASSERT_TRUE(reply(play, hero, state, 1, Reply::leave, bag.talkSerial));
    EXPECT_EQ(bag.highWater, 1);
    EXPECT_EQ(bag.saved.unlocks, 0U);
    ASSERT_TRUE(greet());
    ASSERT_TRUE(reply(play, hero, state, 1, Reply::manifest, bag.talkSerial));
    EXPECT_EQ(bag.highWater, 2);
    EXPECT_FALSE(reply(play, hero, state, 1, Reply::manifest, bag.talkSerial));
    EXPECT_EQ(bag.saved.price(false), 3U);
    EXPECT_EQ(bag.saved.price(true), 5U);
    EXPECT_EQ(other.saved.price(false), 4U);
    EXPECT_EQ(other.saved.price(true), 6U);
}

TEST(TrailRewards, PackedSitesAreReachableByTheRealInteractionRay) {
    using namespace birch_demo;
    for(bool cave:{false,true}) {
        auto pack=cave ? kw::load_pack(std::filesystem::path{BIRCH_CAVERN_DUNGEON_TEST_PACK})
                       : dangerous_cavern::load(std::filesystem::path{BIRCH_CAVERN_TEST_PACK});
        WorldPlay play{std::move(pack),nullptr,test_tuning(),{},cave?kw::bounds:playable_bounds()};
        DangerousItems items{play,DangerousItems::Placements{}, {}, {}, true,dungeonWeaponVariants,false};
        kw::ExpeditionState state;
        trail::install(play,cave,state,[](auto) {return 1U;});
        auto &bag=state.supplies[1];
        for (const auto rail : flecks::rails) {
            if (cave == (rail.site == flecks::Site::brook)) continue;
            SCOPED_TRACE(rail.name);
            EXPECT_TRUE(trail::prop(rail.name));
            play.teleport(rail.feet+Vec3{0,.05F,0});
            ASSERT_TRUE(settle(play));
            // A second touch only gives a line of dialogue. Each site must
            // be approached with the personal flags for its first discovery.
            if (rail.site != flecks::Site::wood)
                bag.saved.unlocks = Rewards::touchedRail | Rewards::strangeMatter;
            if (rail.site == flecks::Site::brook) bag.saved.unlocks |= Rewards::turnedRail;
            const auto prior = bag.railSerial;
            for (float dz : {-1.55F,1.55F}) {
                if (!play.relocate_actor(play.player_handle(),rail.feet+Vec3{0,0,dz})) continue;
                if (play.interact(play.player_handle(),normalized(rail.feet + Vec3{0,1,0} - play.eye()))) {
                    play.tick({});
                    if (bag.railSerial != prior) break;
                }
            }
            EXPECT_EQ(bag.railSerial,prior+1);
            EXPECT_EQ(bag.railCue,static_cast<unsigned>(rail.site)+1);
            EXPECT_TRUE(bag.saved.valid());
            if (rail.site!=flecks::Site::brook) {
                flecks::touch(bag,rail.site);
                EXPECT_EQ(bag.railSerial,prior+1);
            }
            bag = {};
        }
        for(unsigned i=cave?4U:0U;i<(cave?8U:4U);++i) {
            const auto &c=trail::caches[i];
            SCOPED_TRACE(c.name);
            const auto at=c.at;
            const CellCoord cell{static_cast<int>(at.x*3.F),static_cast<int>(at.y*3.F+.1F),static_cast<int>(at.z*3.F)};
            const auto &def=play.definition();
            EXPECT_FALSE(def.materials()[def.material(cell)].solid);
            EXPECT_TRUE(def.materials()[def.material({cell.x,cell.y-1,cell.z})].solid);
            play.teleport(at+Vec3{0,.05F,0});
            ASSERT_NO_THROW(ASSERT_TRUE(settle(play)));
            const auto target=at+Vec3{0,.48F,0};
            bool opened=false;
            for(Vec3 offset:{Vec3{0,0,-1.6F},Vec3{1.6F,0,0},Vec3{0,0,1.6F},Vec3{-1.6F,0,0}}) {
                if (!play.relocate_actor(play.player_handle(),at+offset)) continue;
                if (play.interact(play.player_handle(),normalized(target-play.eye()))) {
                    const auto focus = aim::Feedback{}.query(play,cave,play.eye(),
                        normalized(target-play.eye()),{},std::span<const Entity>{});
                    play.tick({});
                    if (bag.loot.source == i) {
                        EXPECT_EQ(focus,aim::Focus::friendly);
                        EXPECT_FALSE(bag.claimed & (1U << i));
                        if (i == 3) {
                            EXPECT_NE(bag.nell_offer(), Reply::manifest);
                            ASSERT_TRUE(trail::take_loot(play, play.player_handle(), state, 1,
                                                         unsigned(LootItem::manifest), bag.loot.serial));
                            EXPECT_EQ(bag.nell_offer(), Reply::manifest);
                            EXPECT_EQ(bag.loot.coins, 3U);
                            EXPECT_FALSE(bag.emptyCaches & (1U << i));
                        }
                        ASSERT_TRUE(trail::take_loot(play, play.player_handle(), state, 1, 0, bag.loot.serial));
                        EXPECT_EQ(bag.loot.source, LootView::closed);
                        EXPECT_TRUE(bag.claimed & (1U << i));
                        EXPECT_TRUE(bag.emptyCaches & (1U << i));
                        opened=true;
                        break;
                    }
                }
            }
            EXPECT_TRUE(opened);
        }
        if (!cave) {
            for (unsigned i=0;i<3;++i) {
                SCOPED_TRACE(trail::wares[i]);
                const auto at=trail::counter_at(i);
                play.teleport(at+Vec3{-1.5F,.05F,0});
                ASSERT_NO_THROW(ASSERT_TRUE(settle(play)));
                ASSERT_TRUE(play.interact(play.player_handle(),normalized(at+Vec3{0,1.05F,0}-play.eye())));
                play.tick({});
                if (!i) {
                    ASSERT_EQ(bag.talk, Talk::nell);
                    EXPECT_EQ(bag.highWater, 0);
                    EXPECT_EQ(bag.saved.unlocks, 0U);
                    ASSERT_TRUE(reply(play, play.player_handle(), state, 1, Reply::manifest, bag.talkSerial));
                    EXPECT_EQ(bag.saved.price(false), 3U);
                    EXPECT_EQ(bag.saved.price(true), 5U);
                } else {
                    EXPECT_EQ(bag.stall,i);
                    EXPECT_EQ(bag.saved.coins,i==1 ? 10U : 7U);
                    ASSERT_TRUE(trail::buy(play,play.player_handle(),bag,i==2));
                }
                EXPECT_EQ(bag.saved.coins,i==0 ? 10U : i==1 ? 7U : 2U);
                EXPECT_EQ(bag.saved.unlocks,Rewards::discount);
            }
        }
    }
}

TEST(DungeonRewards, JournalFollowsCommittedPassagesOnFirstHuntAndReplay) {
    kw::ExpeditionView v;
    for (const bool cleared : {false, true}) {
        v.cleared = cleared;
        v.complete = false;
        v.openings = 0;
        EXPECT_TRUE(kw::cave_journal(v,false).next.starts_with("Take a torch"));
        EXPECT_TRUE(kw::cave_journal(v,true).next.starts_with("Roll"));
        v.openings = 1;
        EXPECT_TRUE(kw::cave_journal(v,true).next.starts_with("Follow the foam"));
        v.openings |= 2;
        EXPECT_TRUE(kw::cave_journal(v,true).next.starts_with("Lift the jaw"));
        v.openings |= 4;
        EXPECT_TRUE(kw::cave_journal(v,true).next.starts_with("Dodge"));
        v.openings |= 8;
        EXPECT_TRUE(kw::cave_journal(v,true).next.ends_with("Tarn."));
        v.complete = true;
        EXPECT_TRUE(kw::hart_journal(v,false).next.starts_with("Check the Hart chest"));
        EXPECT_TRUE(kw::hart_journal(v,true).next.starts_with("Leave"));
    }
    v.fishery = 2;
    v.snags = 1;
    EXPECT_EQ(kw::fishery_journal(v,false).next,"Sound the east bank stone.");
    v.snags = 2;
    EXPECT_EQ(kw::fishery_journal(v,false).next,"Sound the west bank stone.");
    v.fishery = 3;
    EXPECT_EQ(kw::fishery_journal(v,false).next,"Return to Ned for supper.");
    EXPECT_EQ(kw::fishery_journal(v,true).next,"You shared a meal with Ned.");
}

TEST(DungeonRewards, LateJoinAndRepeatedSnapshotsDoNotReplayTheOpening) {
    kw::art::CaveCues cues;
    kw::ExpeditionView v;
    v.openings = 1U;
    cues.observe(v, 1.F);
    EXPECT_LT(cues.rolled, 0.F);
    v.openings |= 2U;
    cues.observe(v, 1.1F);
    cues.observe(v, 1.2F);
    EXPECT_FLOAT_EQ(cues.released, 1.1F);
    v.openings |= 4U;
    cues.observe(v, 1.3F);
    EXPECT_FLOAT_EQ(cues.lifted, 1.3F);
    v.generation++;
    cues.observe(v, 1.4F);
    EXPECT_LT(cues.released, 0.F);
    EXPECT_LT(cues.lifted, 0.F);
}

TEST(TrailRewards, NedOffersOneTimedSupperAfterOldKnock) {
    ExpeditionFixture run;
    const auto ned = std::ranges::find(kw::stations,kw::Use::supper,&kw::Station::use);
    ASSERT_NE(ned,kw::stations.end());
    run.play.teleport(ned->feet+Vec3{1.6F,.04F,0});
    ASSERT_TRUE(settle(run.play));
    auto &bag=run.state.supplies[1];
    ASSERT_TRUE(run.operate(kw::Use::supper));
    EXPECT_EQ(bag.saved.feastUntil,0U);
    EXPECT_TRUE(bag.message.empty());
    ASSERT_EQ(bag.talk, Talk::ned);
    EXPECT_FALSE(bag.fisheryAccepted);
    EXPECT_FALSE(run.state.players.at(1).supperTaken);
    const auto hero = run.play.player_handle();
    const auto first = bag.talkSerial;
    ASSERT_TRUE(reply(run.play, hero, run.state, 1, Reply::leave, first));
    EXPECT_FALSE(bag.fisheryAccepted);
    ASSERT_TRUE(run.operate(kw::Use::supper));
    EXPECT_FALSE(reply(run.play, hero, run.state, 1, Reply::fishery, first));
    EXPECT_FALSE(reply(run.play, hero, run.state, 1, Reply::supper, bag.talkSerial));
    ASSERT_TRUE(reply(run.play, hero, run.state, 1, Reply::fishery, bag.talkSerial));
    EXPECT_TRUE(bag.fisheryAccepted);
    EXPECT_EQ(run.state.view.fishery,0U);
    EXPECT_EQ(bag.saved.feastUntil,0U);
    ASSERT_TRUE(run.operate(kw::Use::supper));
    run.state.view.fishery=3;
    EXPECT_FALSE(reply(run.play, hero, run.state, 1, Reply::supper, bag.talkSerial));
    const auto now=reward_time();
    ASSERT_TRUE(run.operate(kw::Use::supper));
    EXPECT_EQ(bag.saved.feastUntil,0U);
    EXPECT_FALSE(run.state.players.at(1).supperTaken);
    ASSERT_TRUE(reply(run.play, hero, run.state, 1, Reply::supper, bag.talkSerial));
    EXPECT_TRUE(run.state.players.at(1).supperTaken);
    EXPECT_TRUE(bag.message.starts_with("Fisher's Supper"));
    EXPECT_GE(bag.saved.feastUntil,now+3600);
    EXPECT_LE(bag.saved.feastUntil,reward_time()+3600);
    bag.saved.feastUntil-=50;
    const auto expiry=bag.saved.feastUntil;
    ASSERT_TRUE(run.operate(kw::Use::supper));
    EXPECT_FALSE(reply(run.play, hero, run.state, 1, Reply::supper, bag.talkSerial));
    EXPECT_EQ(bag.saved.feastUntil,expiry);
}

TEST(DungeonRewards, PortalReturnsToHuntBellAndReplayPreservesTheUnlock) {
    ExpeditionFixture run;
    ASSERT_TRUE(settle(run.play));
    run.step();
    run.state.view.cleared = run.state.view.complete = true;
    run.state.players[1].eligible = true;
    ASSERT_TRUE(run.operate(kw::Use::descend));
    ASSERT_TRUE(run.arrive(kw::portalShortcut));
    ASSERT_TRUE(run.operate(kw::Use::ascend));
    ASSERT_TRUE(run.arrive(kw::entranceShortcut));
    run.play.teleport(kw::spawn);
    ASSERT_TRUE(settle(run.play));
    ASSERT_TRUE(run.operate(kw::Use::replay));
    EXPECT_FALSE(run.state.view.complete);
    EXPECT_TRUE(run.state.view.cleared);
    EXPECT_TRUE(run.state.players.at(1).eligible);
    EXPECT_EQ(run.state.view.generation,2U);
}

TEST(DungeonRewards, WetTrailCommitsOneHuntAndVictoryReleasesTheWand) {
    using namespace birch_demo;
    ExpeditionFixture run;
    const DangerousItems items{run.play, DangerousItems::Placements{}, {}, {}, true, dungeonWeaponVariants, false};
    run.play.teleport(kw::huntStart + Vec3{0,0,4.F});
    ASSERT_TRUE(settle(run.play));
    auto &player = run.state.players[1];
    EXPECT_FALSE(player.entered);
    kw::claim_wand(run.play, run.play.player_handle(), player);
    EXPECT_FALSE(items.request_for_slot(run.play, 9));
    ASSERT_TRUE(run.operate(kw::Use::track));
    ASSERT_TRUE(run.arrive(kw::huntLanding));
    ASSERT_TRUE(player.entered && run.state.trueTrack);
    ASSERT_EQ(run.state.view.attempt, 1U);
    const auto boxes = run.expedition.combat().hit_boxes();
    ASSERT_FALSE(boxes.empty());
    const auto hart = boxes.front().entity;
    ASSERT_EQ(run.play.entity_health(hart), 780.F);
    ASSERT_TRUE(run.play.apply_entity_hit(run.play.player_handle(), hart, Attribute::health, -780.F));
    run.step();
    ASSERT_TRUE(run.state.view.cleared && player.eligible);
    for (int i=0; i<500 && !(run.state.view.openings & 16U); ++i) {
        run.step();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    EXPECT_NE(run.state.view.openings & 16U, 0U);
    const auto hero = run.play.player_handle();
    auto &bag = run.state.supplies.at(1);
    ASSERT_TRUE(bag.saved.unlocks & Rewards::strangeMatter);
    // Leave a rolled Ice Wand in another chest. The Hart must resolve the
    // shared unlock without a second item, new roll or extra coin award.
    trail::install(run.play, true, run.state, [](auto) { return 1U; });
    auto &rolls = run.state.rolls[1];
    rolls.draws[0] = {0, 2};
    run.play.teleport(trail::caches[4].at + Vec3{0, .05F, 0});
    ASSERT_TRUE(settle(run.play));
    trail::open(run.play, hero, bag, 4, rolls);
    ASSERT_TRUE(trail::take_loot(run.play, hero, run.state, 1, unsigned(LootItem::coins), bag.loot.serial));
    ASSERT_TRUE(trail::take_loot(run.play, hero, run.state, 1, unsigned(LootItem::healing), bag.loot.serial));
    ASSERT_EQ(bag.loot.remaining, loot_bit(LootItem::ice));
    ASSERT_TRUE(trail::take_loot(run.play, hero, run.state, 1, LootView::closed, bag.loot.serial));
    EXPECT_EQ(bag.emptyCaches, 0U);
    run.play.teleport(trail::hartChest.feet + Vec3{-1.5F, .05F, 0});
    ASSERT_TRUE(settle(run.play));
    ASSERT_TRUE(run.operate(kw::Use::ice));
    ASSERT_EQ(bag.loot.source, LootView::hart);
    ASSERT_EQ(bag.loot.remaining, loot_bit(LootItem::ice));
    EXPECT_FALSE(player.wand);
    EXPECT_FALSE(items.request_for_slot(run.play, 9));
    player.eligible = false;
    EXPECT_FALSE(trail::take_loot(run.play, hero, run.state, 1, 0, bag.loot.serial));
    ASSERT_TRUE(run.operate(kw::Use::ice));
    EXPECT_EQ(bag.loot.source, LootView::closed);
    EXPECT_FALSE(bag.saved.unlocks & Rewards::ice);
    player.eligible = true;
    ASSERT_TRUE(run.operate(kw::Use::ice));
    ASSERT_TRUE(trail::take_loot(run.play, hero, run.state, 1, unsigned(LootItem::ice), bag.loot.serial));
    EXPECT_TRUE(player.wand);
    EXPECT_TRUE(bag.saved.unlocks & Rewards::ice);
    EXPECT_EQ(bag.emptyCaches, 1U << 4);
    EXPECT_EQ(bag.saved.coins, 2U);
    EXPECT_EQ(bag.loot.source, LootView::closed);
    EXPECT_FALSE(trail::take_loot(run.play, hero, run.state, 1, 0, bag.loot.serial));
    ASSERT_TRUE(items.request_for_slot(run.play, 9));
    const auto count = run.play.owned_world_items(run.play.player_handle()).size();
    ASSERT_TRUE(run.operate(kw::Use::ice));
    EXPECT_EQ(bag.loot.source, LootView::closed);
    kw::claim_wand(run.play, run.play.player_handle(), player);
    EXPECT_EQ(run.play.owned_world_items(run.play.player_handle()).size(), count);
}

TEST(DungeonRewards, FarBankReleasesTheTrunkOnceWithoutLoadingTheCage) {
    ExpeditionFixture run;
    run.play.teleport(kw::logJam + Vec3{-1.6F, 0, 0});
    ASSERT_TRUE(settle(run.play));
    ASSERT_TRUE(run.operate(kw::Use::releaseTrunk));
    for (int i = 0; i < 1500 && !(run.state.view.openings & 2U); ++i) {
        run.step();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    ASSERT_NE(run.state.view.openings & 2U, 0);
    ASSERT_EQ(run.state.view.rig, 0);
    const auto revision = run.state.view.revision;
    ASSERT_TRUE(run.operate(kw::Use::releaseTrunk));
    for (int i = 0; i < 60; ++i)
        run.step();
    EXPECT_NE(run.state.view.openings & 2U, 0);
    EXPECT_EQ(run.state.view.revision, revision);
}

TEST(DungeonRewards, CounterweightSendsAnEmptyCageAndBringsTheFirstRiderUp) {
    ExpeditionFixture run;
    run.play.teleport(kw::chute+Vec3{-1.5F,0,0});
    ASSERT_TRUE(settle(run.play));
    ASSERT_TRUE(run.operate(kw::Use::load));
    ASSERT_TRUE(run.operate(kw::Use::load));
    for (int i=0;i<950 && !(run.state.view.rig & 2);++i) run.step();
    ASSERT_EQ(run.state.view.cage,kw::cageBottom);
    run.play.teleport(kw::skipBottom+Vec3{0,0,1.5F});
    ASSERT_TRUE(settle(run.play));
    ASSERT_TRUE(run.operate(kw::Use::recall));
    ASSERT_TRUE(run.play.mounted_on());
    ASSERT_TRUE(run.arrive(kw::skipTop)) << run.play.time() << " ticks, rider health " << run.play.health()
        << ", feet x " << run.play.position().x << ", cage x " << run.state.view.cage.x;
    for (int i=0;i<60 && run.play.mounted_on();++i) run.step();
    EXPECT_FALSE(run.play.mounted_on());
    EXPECT_EQ(run.state.view.cage,kw::cageTop);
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
    EXPECT_FALSE(arrow.onHit);
    ASSERT_TRUE(arrow.bowProcs);
    EXPECT_EQ(arrow.bowProcs->critical.basisPoints, HitProcChance::certain);
    EXPECT_FLOAT_EQ(arrow.arrowFlight.speed,57.F);
    EXPECT_EQ(arrow.arrowFlight.acceleration, Vec3{});
    EXPECT_TRUE(arrow.projectileLight);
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
