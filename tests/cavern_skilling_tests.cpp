#include "../games/dangerous_cavern/brook_skills.hpp"
#include "../games/dangerous_cavern/class_picker.hpp"
#include "../games/dangerous_cavern/discard.hpp"
#include "../games/dangerous_cavern/field_bag.hpp"
#include "../app/world_gamepad.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <thread>

namespace {
using namespace birch;
using namespace dangerous_cavern;
using namespace dangerous_cavern::brook;

// Holds the real skill sites on one level bank for deterministic input tests.
// The landing recipe and approach paths have separate packed-world coverage.
class BrookWaterFixture final : public WorldSceneProvider {
    MaterialRegistry materials_;
    const MaterialId rock_ =
        materials_.add({"test:rock", {.4F, .4F, .4F, 1.F}, true, true, false, 0});
    const MaterialId water_ =
        materials_.add({"test:water", {.1F, .4F, .6F, .7F}, false, true, true, 0});
    const bool wall_;

  public:
    explicit BrookWaterFixture(bool wall = false) : wall_(wall) {}
    WorldBounds bounds() const noexcept override {
        return {{1216, 0, 832}, {1344, 192, 960}};
    }
    SceneBiome biome() const noexcept override {
        return {"test", "Brook fishing fixture"};
    }
    Vec3 spawn() const noexcept override {
        return stations[0].feet + Vec3{0, .04F, 0};
    }
    const MaterialRegistry &materials() const noexcept override {
        return materials_;
    }
    bool water_motion() const noexcept override {
        return true;
    }
    Vec3 liquid_current(Vec3) const noexcept override {
        return {.4F, .12F, .1F};
    }
    MaterialId material(CellCoord p) const override {
        if (!bounds().contains(p))
            return {};
        if (wall_ && p.z == 892 && p.y < 124)
            return rock_;
        const bool wet = p.x >= 1275 && p.x <= 1305 && p.z >= 891 && p.z <= 928;
        if (p.y < (wet ? 106 : 113))
            return rock_;
        if (wet && p.y < 111)
            return water_;
        return {};
    }
    SceneColumnSample sample_column(std::int64_t x, std::int64_t z,
                                    std::span<MaterialId> cells) const override {
        int top{};
        for (std::size_t y = 0; y < cells.size(); ++y) {
            cells[y] = material({x, static_cast<std::int64_t>(y), z});
            if (cells[y])
                top = static_cast<int>(y) + 1;
        }
        return {top, {}};
    }
    DistantSurface navigation_surface(std::int64_t, std::int64_t) const override {
        return {113, {.4F, .4F, .4F, 1.F}};
    }
};

bool settle(WorldPlay &play) {
    const auto end = std::chrono::steady_clock::now() + std::chrono::seconds{12};
    do {
        play.pump();
        if (play.ready()) {
            register_supplies(play);
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds{2});
    } while (std::chrono::steady_clock::now() < end);
    return false;
}

TEST(CavernSkilling, OpenCastDriftsAndAwardsOnlyOneFish) {
    WorldPlay play{WorldDefinition{std::make_shared<BrookWaterFixture>()}};
    ASSERT_TRUE(settle(play));
    const auto actor = play.player_handle();
    Provisions p;
    std::uint32_t shoal{};
    constexpr Vec3 aim{0, 0, 1};
    station(play, actor, p, 0);
    ASSERT_TRUE(input(play, actor, p, Input::press, aim));
    for (int i = 0; i < 68; ++i)
        tick(play, actor, p, true, shoal);
    ASSERT_TRUE(input(play, actor, p, Input::release, aim));
    ASSERT_EQ(p.work.mode, Work::drift);
    EXPECT_NEAR(p.work.y, 37.F, .001F);
    const auto castX = p.work.x;
    for (int i = 0; i < 440 && p.work.mode == Work::drift; ++i)
        tick(play, actor, p, true, shoal);
    EXPECT_GT(p.work.x, castX + .12F);
    ASSERT_EQ(p.work.mode, Work::bite);
    ASSERT_TRUE(input(play, actor, p, Input::press, aim));
    ASSERT_TRUE(input(play, actor, p, Input::alternate, aim));
    ASSERT_TRUE(p.work.cool);
    for (int i = 0; i < 1600 && p.work.mode == Work::fight; ++i)
        tick(play, actor, p, true, shoal);
    EXPECT_EQ(p.work.mode, Work::rod);
    EXPECT_EQ(quantity(play, actor, Supply::trout), 1U) << p.message;
    EXPECT_EQ(p.saved.skills.xp(Skill::fishing), 10U);
    EXPECT_GT(p.saved.skills.record(0), 0U);
    EXPECT_EQ(p.saved.skills.xp(Skill::cutting), 0U);
    for (int i = 0; i < 35; ++i)
        tick(play, actor, p, true, shoal);
    EXPECT_EQ(quantity(play, actor, Supply::trout), 1U);
}

TEST(CavernSkilling, CastCannotGoThroughWallOrLookStraightUp) {
    WorldPlay play{WorldDefinition{std::make_shared<BrookWaterFixture>(true)}};
    ASSERT_TRUE(settle(play));
    Workshop castState{.mode = Work::casting, .age = 62};
    EXPECT_FALSE(cast_target(play.terrain(), castState, play.eye(), {0, 0, 1}, 1));
    EXPECT_FALSE(cast_target(play.terrain(), castState, play.eye(), {0, 1, 0}, 1));
}

TEST(CavernSkilling, FullStackAndIdleRetriesPreserveThePendingCatch) {
    WorldPlay play{WorldDefinition{std::make_shared<BrookWaterFixture>()}};
    ASSERT_TRUE(settle(play));
    const auto actor = play.player_handle();
    Provisions p;
    std::uint32_t shoal{};
    auto &w = p.work;
    station(play, actor, p, 1);
    const auto remaining = w.basket;
    ASSERT_GT(remaining, 1U);
    station(play, actor, p, 1);
    EXPECT_EQ(w.basket, remaining);
    EXPECT_EQ(quantity(play, actor, Supply::trout), 0U);
    w.basket = 1;
    ASSERT_TRUE(adjust(play, actor, Supply::trout, cap));
    station(play, actor, p, 1);
    EXPECT_EQ(w.basket, 1U);
    EXPECT_EQ(p.saved.skills.xp(Skill::fishing), 0U);
    ASSERT_TRUE(adjust(play, actor, Supply::trout, -1));
    station(play, actor, p, 1);
    EXPECT_EQ(w.basket, 0U);
    EXPECT_EQ(quantity(play, actor, Supply::trout), cap);
    EXPECT_EQ(p.saved.skills.xp(Skill::fishing), 3U);
    station(play, actor, p, 1);
    EXPECT_EQ(w.basket, basketTime);
    EXPECT_EQ(p.saved.skills.xp(Skill::fishing), 3U);
    w.mode = Work::fight;
    finish_fish(play, actor, p, shoal);
    EXPECT_EQ(w.mode, Work::rod);
    EXPECT_EQ(quantity(play, actor, Supply::trout), cap);
    EXPECT_EQ(p.saved.skills.xp(Skill::fishing), 3U);
    EXPECT_EQ(p.saved.skills.record(0), 0U);
}

TEST(CavernSkilling, CookingCommitsIngredientsAndPortionsTogether) {
    WorldPlay play{WorldDefinition{std::make_shared<BrookWaterFixture>()}};
    play.teleport({stations[5].feet.x, 113 / 3.F + .04F, stations[5].feet.z});
    ASSERT_TRUE(settle(play));
    const auto actor = play.player_handle();
    Provisions p;
    auto &w = p.work;
    p.saved.skills.grant(Skill::cooking, 125);
    ASSERT_TRUE(adjust(play, actor, Supply::trout, 1));
    ASSERT_TRUE(adjust(play, actor, Supply::silverfin, 2));
    ASSERT_TRUE(choose_ingredient(play, actor, p, slot(Supply::silverfin)));
    EXPECT_FALSE(choose_ingredient(play, actor, p, slot(Supply::charFish)));
    station(play, actor, p, 5);
    ASSERT_EQ(w.panFish, slot(Supply::silverfin));
    w.heat = panGold;
    ASSERT_TRUE(input(play, actor, p, Input::press, {}));
    EXPECT_TRUE(w.turned);
    EXPECT_EQ(quantity(play, actor, Supply::silverfin), 2U);
    ASSERT_TRUE(input(play, actor, p, Input::cancel, {}));
    EXPECT_EQ(quantity(play, actor, Supply::silverfin), 2U);
    EXPECT_EQ(quantity(play, actor, Supply::pan), 0U);
    EXPECT_EQ(p.saved.skills.xp(Skill::cooking), 125U);

    station(play, actor, p, 5);
    w.heat = panGold;
    ASSERT_TRUE(input(play, actor, p, Input::press, {}));
    w.heat = panGold;
    ASSERT_TRUE(adjust(play, actor, Supply::pan, cap - 1));
    ASSERT_TRUE(input(play, actor, p, Input::press, {}));
    EXPECT_TRUE(w.held);
    EXPECT_EQ(quantity(play, actor, Supply::silverfin), 2U);
    ASSERT_TRUE(input(play, actor, p, Input::cancel, {})); // The co-op Bag releases controls.
    EXPECT_EQ(w.mode, Work::pan);
    EXPECT_TRUE(w.held);
    EXPECT_EQ(quantity(play, actor, Supply::pan), cap - 1U);
    EXPECT_FALSE(discard(play, actor, p, supplyCount));
    EXPECT_TRUE(discard_one(play, actor, p, slot(Supply::pan)));
    ASSERT_TRUE(input(play, actor, p, Input::press, {}));
    EXPECT_EQ(w.mode, Work::idle);
    EXPECT_EQ(quantity(play, actor, Supply::trout), 1U);
    EXPECT_EQ(quantity(play, actor, Supply::silverfin), 1U);
    EXPECT_EQ(quantity(play, actor, Supply::pan), cap);
    EXPECT_EQ(p.saved.skills.xp(Skill::cooking), 140U);
    EXPECT_FALSE(input(play, actor, p, Input::press, {}));
    EXPECT_EQ(p.saved.skills.xp(Skill::cooking), 140U);

    ASSERT_TRUE(discard_one(play, actor, p, slot(Supply::pan)));
    ASSERT_TRUE(choose_ingredient(play, actor, p, slot(Supply::trout)));
    station(play, actor, p, 5);
    w.heat = panGold;
    ASSERT_TRUE(input(play, actor, p, Input::press, {}));
    w.heat = .39F; // Ordinary portions use the same name as the Bag result.
    ASSERT_TRUE(input(play, actor, p, Input::press, {}));
    EXPECT_EQ(quantity(play, actor, Supply::trout), 0U);
    EXPECT_EQ(quantity(play, actor, Supply::pan), cap);
    EXPECT_NE(p.message.find("Pan fish added to the Bag"), std::string::npos);
}

TEST(CavernSkilling, SmokingRequiresSuppliesAndCommitsTheBatchOnce) {
    WorldPlay play{WorldDefinition{std::make_shared<BrookWaterFixture>()}};
    ASSERT_TRUE(settle(play));
    const auto actor = play.player_handle();
    Provisions p;
    auto &w = p.work;
    station(play, actor, p, 6);
    EXPECT_EQ(w.smoker, 0U);
    p.saved.skills.grant(Skill::cooking, 375);
    ASSERT_TRUE(adjust(play, actor, Supply::charFish, 1));
    ASSERT_TRUE(adjust(play, actor, Supply::trout, 1));
    ASSERT_TRUE(choose_ingredient(play, actor, p, slot(Supply::charFish)));
    station(play, actor, p, 6);
    EXPECT_EQ(w.smoker, 0U);
    EXPECT_EQ(quantity(play, actor, Supply::charFish), 1U);
    ASSERT_TRUE(adjust(play, actor, Supply::kindling, 1));
    station(play, actor, p, 6);
    EXPECT_GT(w.smoker, 1U);
    EXPECT_EQ(quantity(play, actor, Supply::charFish), 0U);
    EXPECT_EQ(quantity(play, actor, Supply::trout), 1U);
    EXPECT_EQ(quantity(play, actor, Supply::kindling), 0U);
    w.smoker = 1;
    ASSERT_TRUE(adjust(play, actor, Supply::smoked, cap));
    station(play, actor, p, 6);
    EXPECT_EQ(w.smoker, 1U);
    ASSERT_TRUE(adjust(play, actor, Supply::smoked, -1));
    station(play, actor, p, 6);
    EXPECT_EQ(w.smoker, 0U);
    EXPECT_EQ(quantity(play, actor, Supply::smoked), cap);
    station(play, actor, p, 6);
    EXPECT_EQ(p.saved.skills.xp(Skill::cooking), 378U);
}

TEST(CavernSkilling, OneSplitAndOnePermanentFloatCostOneInputEach) {
    WorldPlay play{WorldDefinition{std::make_shared<BrookWaterFixture>()}};
    play.teleport(stations[3].feet + Vec3{0, .04F, 0});
    ASSERT_TRUE(settle(play));
    const auto actor = play.player_handle();
    Provisions p;
    auto &w = p.work;
    station(play, actor, p, 3);
    EXPECT_EQ(w.mode, Work::idle);
    ASSERT_TRUE(adjust(play, actor, Supply::timber, 1));
    p.saved.skills.grant(Skill::cutting, 125U);
    station(play, actor, p, 3);
    ASSERT_EQ(w.mode, Work::split);
    w.age = 36;
    while (std::abs(grain(w) - .5F) > .04F)
        ++w.age;
    EXPECT_TRUE(input(play, actor, p, Input::press, {}));
    EXPECT_FALSE(input(play, actor, p, Input::press, {}));
    EXPECT_EQ(quantity(play, actor, Supply::timber), 0U);
    EXPECT_EQ(quantity(play, actor, Supply::stock), 1U);
    EXPECT_EQ(p.saved.skills.xp(Skill::cutting), 140U);
    station(play, actor, p, 4);
    EXPECT_EQ(quantity(play, actor, Supply::stock), 0U);
    EXPECT_TRUE(p.saved.skills.bits & SkillProgress::floatKit);
    ASSERT_TRUE(adjust(play, actor, Supply::stock, 1));
    station(play, actor, p, 4);
    EXPECT_EQ(quantity(play, actor, Supply::stock), 1U);
}

TEST(CavernSkilling, CatchesOfDifferentSpeciesShareAStackOnlyWithTheirOwnKind) {
    WorldPlay play{WorldDefinition{std::make_shared<BrookWaterFixture>()}};
    ASSERT_TRUE(settle(play));
    const auto actor = play.player_handle();
    Provisions p;
    std::uint32_t shoal{};
    for (auto species : {Supply::silverfin, Supply::trout, Supply::silverfin, Supply::charFish}) {
        p.work.mode = Work::fight;
        p.work.species = static_cast<std::uint8_t>(species);
        finish_fish(play, actor, p, shoal);
        ASSERT_TRUE(p.work.turned);
    }
    const auto owned = play.owned_world_items(actor);
    ASSERT_EQ(owned.size(), 3U);
    EXPECT_EQ(quantity(play, actor, Supply::silverfin), 2U);
    EXPECT_EQ(quantity(play, actor, Supply::trout), 1U);
    EXPECT_EQ(quantity(play, actor, Supply::charFish), 1U);
    EXPECT_EQ(p.saved.skills.xp(Skill::fishing), 70U);
    const auto silverfin = play.world_item_request(actor, supply(Supply::silverfin).id);
    ASSERT_TRUE(silverfin);
    EXPECT_FALSE(play.set_equipped_world_item(actor, EquipmentSlot::main_hand, silverfin->item));
    EXPECT_FALSE(play.spawn_world_item(supply(Supply::silverfin).id, play.position()));
}

TEST(CavernSkilling, TransferAndUseKeepTheSameCountAcrossActorsAndWorlds) {
    WorldPlay brook{WorldDefinition{std::make_shared<BrookWaterFixture>()}};
    WorldPlay cave{WorldDefinition{std::make_shared<BrookWaterFixture>()}};
    ASSERT_TRUE(settle(brook));
    ASSERT_TRUE(settle(cave));
    const auto a = brook.player_handle(), b = cave.player_handle();
    const auto peer = brook.spawn_mortal_entity(brook.position(), {0.F, 100.F, 100.F});
    ASSERT_TRUE(peer);
    ASSERT_TRUE(adjust(brook, a, Supply::silverfin, 2));
    ASSERT_TRUE(adjust(brook, *peer, Supply::silverfin, cap));

    const auto id = supply(Supply::silverfin).id;
    EXPECT_FALSE(brook.transfer_world_item_stack(a, *peer, id, 1));
    EXPECT_EQ(quantity(brook, a, Supply::silverfin), 2U);
    EXPECT_EQ(quantity(brook, *peer, Supply::silverfin), cap);
    ASSERT_TRUE(adjust(brook, *peer, Supply::silverfin, -cap));
    EXPECT_TRUE(brook.transfer_world_item_stack(a, *peer, id, 1));
    EXPECT_EQ(quantity(brook, *peer, Supply::silverfin), 1U);
    EXPECT_EQ(quantity(brook, a, Supply::silverfin), 1U);
    EXPECT_FALSE(brook.transfer_world_item_stack(a, *peer, id, 2));
    EXPECT_EQ(quantity(brook, *peer, Supply::silverfin), 1U);
    EXPECT_EQ(quantity(brook, a, Supply::silverfin), 1U);

    ASSERT_TRUE(adjust(brook, a, Supply::pan, 2));
    ASSERT_EQ(brook.transfer_player_to(cave), PlayerTransferResult::success);
    EXPECT_EQ(quantity(cave, b, Supply::silverfin), 1U);
    EXPECT_EQ(quantity(cave, b, Supply::pan), 2U);
    EXPECT_TRUE(brook.owned_world_items(a).empty());
    Provisions p;
    EXPECT_FALSE(eat(cave, b, p, 0));
    EXPECT_EQ(quantity(cave, b, Supply::pan), 2U);
    ASSERT_TRUE(cave.change_entity_health(b, -20.F));
    p.work.lockout = 1;
    EXPECT_FALSE(eat(cave, b, p, 0));
    EXPECT_EQ(quantity(cave, b, Supply::pan), 2U);
    p.work.lockout = 0;
    const auto before = cave.entity_health(b);
    ASSERT_TRUE(before);
    EXPECT_TRUE(eat(cave, b, p, 0));
    EXPECT_EQ(quantity(cave, b, Supply::pan), 1U);
    EXPECT_FLOAT_EQ(cave.entity_health(b).value_or(0.F), *before + 19.F);
}

TEST(CavernSkilling, DeletionRemovesOneOwnedItemWithoutUsingItOrChangingRewards) {
    using birch_demo::DangerousItems;
    WorldPlay play{WorldDefinition{std::make_shared<BrookWaterFixture>()}};
    ASSERT_TRUE(settle(play));
    const DangerousItems gear{play, DangerousItems::Placements{}, {},   {},
                              true, dungeonWeaponVariants,        false};
    const auto actor = play.player_handle();
    const auto peer = play.spawn_mortal_entity(play.position(), {0.F, 100.F, 100.F});
    ASSERT_TRUE(peer);
    Provisions p;
    p.saved.unlocks = Rewards::blade | Rewards::strangeMatter;
    ASSERT_TRUE(p.saved.assign(3, 6));
    const auto saved = p.saved;
    const auto starter = play.grant_world_item(actor, "danger_sword");
    const auto prize = play.grant_world_item(actor, dungeonWeaponIds[1]);
    const auto other = play.grant_world_item(*peer, trail::potion(true));
    ASSERT_TRUE(starter && prize && other);
    ASSERT_TRUE(play.change_entity_health(actor, -25.F));
    const auto health = play.entity_health(actor);
    for (const auto damage : {false, true}) {
        const auto index = supplyCount + (damage ? 1U : 0U);
        const auto held = play.grant_world_item(actor, trail::potion(damage));
        const auto spare = play.grant_world_item(actor, trail::potion(damage));
        ASSERT_TRUE(held && spare);
        ASSERT_TRUE(play.set_equipped_world_item(held));
        ASSERT_TRUE(discard_one(play, actor, p, index));
        EXPECT_FALSE(play.owns_world_item(actor, *spare));
        EXPECT_EQ(play.equipped_world_item(), held);
        ASSERT_TRUE(discard_one(play, actor, p, index));
        EXPECT_FALSE(play.equipped_world_item());
        EXPECT_FALSE(discard_one(play, actor, p, index));
        EXPECT_TRUE(play.owns_world_item(*peer, *other));
    }
    play.tick({});
    EXPECT_EQ(play.entity_health(actor), health);
    EXPECT_EQ(gear.damage_boost_seconds(play), 0.F);

    const auto torch = play.grant_world_item(actor, "danger_torch");
    const auto extra = play.grant_world_item(actor, "danger_torch");
    ASSERT_TRUE(torch && extra);
    ASSERT_TRUE(play.set_equipped_world_item(torch));
    EXPECT_TRUE(discard_one(play, actor, p, supplyCount + 2));
    EXPECT_FALSE(play.owns_world_item(actor, *extra));
    p.message.clear();
    for (unsigned i = 0; i <= discardCount; ++i)
        EXPECT_FALSE(discard_one(play, actor, p, i));
    EXPECT_TRUE(p.message.empty());
    EXPECT_EQ(play.equipped_world_item(), torch);
    EXPECT_TRUE(play.owns_world_item(actor, *starter));
    EXPECT_TRUE(play.owns_world_item(actor, *prize));
    EXPECT_EQ(p.saved, saved);
}

TEST(CavernSkilling, BagDeleteButtonRequiresConfirmationAndPreservesOtherActions) {
    FieldBag bag;
    Provisions p;
    using Event = std::pair<BagIntent, unsigned>;
    std::vector<Event> events;
    const auto submit = [&](BagIntent intent, unsigned index) {
        events.emplace_back(intent, index);
    };
    const std::array<std::string_view, 5> items{trail::potion(false), trail::potion(true),
                                                "danger_torch", "danger_torch", StarterShield::id};
    Stock stock{};
    stock[slot(Supply::timber)] = 2;
    bag.sync(p, {}, false, false, std::span{items}.first(4), submit, {}, stock);
    bag.open(false);
    DrawList draw;
    bag.draw(draw, 760, 552);
    EXPECT_TRUE(std::ranges::any_of(draw.vertices, [](const DrawVertex &v) {
        constexpr auto card = birch::ui::panelBackground;
        return v.color.r == card.r && v.color.g == card.g && v.color.b == card.b && v.color.a == card.a;
    }));
    // Text in the clickable secondary row, even without a wooden shield.
    EXPECT_TRUE(std::ranges::any_of(draw.vertices, [](const DrawVertex &v) {
        return v.normal.z == -2.F && v.position.x > 435.F && v.position.x < 705.F &&
               v.position.y > 304.F && v.position.y < 330.F;
    }));
    SDL_Event mouse{};
    mouse.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    mouse.button.button = SDL_BUTTON_LEFT;
    const auto click = [&](float x, float y) {
        bag.input(mouse, SDL_SCANCODE_UNKNOWN, {20 + x, 18 + y, 0});
    };
    const auto key = [&](SDL_Scancode code) { bag.input({}, code, {}); };

    click(277, 105); // Healing Potion
    click(550, 298); // Delete one
    bag.draw(draw, 760, 552);
    click(550, 298); // Cancel at the same position
    EXPECT_TRUE(events.empty());
    bag.sync(p, {}, false, false, items, submit, {}, stock);
    click(550, 270);
    EXPECT_EQ(events, (std::vector<Event>{{BagIntent::shield, 0}}));
    events.clear();
    click(550, 298);
    EXPECT_TRUE(events.empty());
    click(550, 237); // Confirm deletion
    EXPECT_EQ(events, (std::vector<Event>{{BagIntent::discard, supplyCount}}));
    events.clear();
    key(SDL_SCANCODE_DELETE);
    click(210, 498); // Footer confirmation requires the same pending decision.
    EXPECT_EQ(events, (std::vector<Event>{{BagIntent::discard, supplyCount}}));
    events.clear();
    key(SDL_SCANCODE_DELETE);
    key(SDL_SCANCODE_BACKSPACE);
    key(SDL_SCANCODE_RETURN);
    EXPECT_EQ(events, (std::vector<Event>{{BagIntent::drink, 0}}));
    events.clear();
    key(SDL_SCANCODE_DELETE);
    key(SDL_SCANCODE_1); // A hotbar shortcut cannot confirm deletion.
    EXPECT_TRUE(events.empty());
    key(SDL_SCANCODE_1);
    EXPECT_EQ(events, (std::vector<Event>{{BagIntent::assign, 30}}));
    events.clear();

    click(133, 169); // Damage Potion
    key(SDL_SCANCODE_DELETE);
    EXPECT_TRUE(events.empty());
    key(SDL_SCANCODE_KP_ENTER);
    EXPECT_EQ(events, (std::vector<Event>{{BagIntent::discard, supplyCount + 1}}));
    events.clear();
    click(277, 233); // Cut timber, which has no default action.
    click(550, 298);
    click(550, 237);
    EXPECT_EQ(events, (std::vector<Event>{{BagIntent::discard, slot(Supply::timber)}}));
    events.clear();
    click(61, 169); // Torch
    key(SDL_SCANCODE_BACKSPACE);
    key(SDL_SCANCODE_RETURN);
    EXPECT_EQ(events, (std::vector<Event>{{BagIntent::discard, supplyCount + 2}}));
    events.clear();
    key(SDL_SCANCODE_DELETE);
    bag.sync(p, {}, false, false, std::array{"danger_torch"}, submit); // No longer a spare.
    key(SDL_SCANCODE_RETURN);
    EXPECT_TRUE(events.empty());
    EXPECT_EQ(bag.equip, 5U);
    click(635, 499);
    EXPECT_TRUE(bag.requestClose);
}

TEST(CavernSkilling, MainBagDrawsTheCatchAndAcceptsAnOfferWithNoMatchingItem) {
    FieldBag bag;
    Provisions provisions;
    using Event = std::pair<BagIntent, unsigned>;
    std::vector<Event> events;
    const auto submit = [&](BagIntent intent, unsigned slot) { events.emplace_back(intent, slot); };
    const auto fish = slot(Supply::silverfin);
    const std::array owned{OwnedWorldItem{{}, supply(Supply::silverfin).id, 2}};
    bag.sync(provisions, {}, false, false, owned, submit);
    bag.open(false);
    DrawList draw;
    bag.draw(draw, 760.F, 552.F);
    const auto tint = supply(Supply::silverfin).color;
    EXPECT_TRUE(std::ranges::any_of(draw.vertices, [&](const DrawVertex &vertex) {
        return vertex.color == tint &&
               vertex.position.x > 120.F && vertex.position.x < 190.F &&
               vertex.position.y > 220.F && vertex.position.y < 274.F;
    }));
    bag.input({}, SDL_SCANCODE_RETURN, {});
    EXPECT_EQ(events, (std::vector<Event>{{BagIntent::ingredient, fish}}));
    bag.input({}, SDL_SCANCODE_1, {});
    bag.input({}, SDL_SCANCODE_BACKSPACE, {});
    ASSERT_EQ(events.size(), 1U);
    bag.input({}, SDL_SCANCODE_RETURN, {});
    EXPECT_EQ(events.back(), (Event{BagIntent::discard, fish}));
    bag.input({}, SDL_SCANCODE_X, {});
    EXPECT_EQ(events.back(), (Event{BagIntent::share, fish}));

    const std::vector<std::string> clientGear{};
    provisions.offerItem = static_cast<std::uint8_t>(fish);
    provisions.offerSerial = 34;
    provisions.offerFrom = "Brook Angler";
    events.clear();
    bag.sync(provisions, {}, false, false, clientGear, submit);
    bag.open(false);
    bag.input({}, SDL_SCANCODE_RETURN, {});
    EXPECT_EQ(events, (std::vector<Event>{{BagIntent::accept, fish}}));
    events.clear();
    bag.input({}, SDL_SCANCODE_Y, {});
    EXPECT_EQ(events, (std::vector<Event>{{BagIntent::accept, fish}}));
}

TEST(CavernSkilling, BagOffersReturningBeforeTheHartAndKeepsTravelTimersSeparate) {
    FieldBag bag;
    Provisions provisions;
    using Event = std::pair<BagIntent, unsigned>;
    std::vector<Event> events;
    const auto sync = [&] {
        bag.sync(provisions, {}, false, false, std::vector<std::string>{},
                 [&](BagIntent intent, unsigned slot) { events.emplace_back(intent, slot); });
    };
    sync();
    bag.open(false);
    bag.input({}, SDL_SCANCODE_LEFT, {}); // No Strange Matter yet, wrap to home.
    bag.input({}, SDL_SCANCODE_RETURN, {});
    ASSERT_TRUE(bag.requestClose);
    bag.input({}, SDL_SCANCODE_RETURN, {}); // More input in the same frame.
    EXPECT_EQ(events, (std::vector<Event>{{BagIntent::travel, 0}}));

    bag.requestClose = false;
    provisions.saved.returnUntil = reward_time() + 100;
    provisions.saved.unlocks |= Rewards::strangeMatter;
    sync();
    bag.open(false);
    bag.input({}, SDL_SCANCODE_RETURN, {});
    EXPECT_FALSE(bag.requestClose);
    EXPECT_EQ(events.size(), 1U);
    bag.input({}, app::gamepad_key(SDL_GAMEPAD_BUTTON_DPAD_DOWN, true), {});
    bag.input({}, SDL_SCANCODE_1, {});
    bag.input({}, SDL_SCANCODE_X, {});
    bag.input({}, SDL_SCANCODE_BACKSPACE, {});
    bag.input({}, app::gamepad_key(SDL_GAMEPAD_BUTTON_SOUTH, true), {});
    EXPECT_TRUE(bag.requestClose);
    EXPECT_FALSE(bag.equip.has_value());
    EXPECT_EQ(events, (std::vector<Event>{{BagIntent::travel, 0}, {BagIntent::travel, 1}}));
}

TEST(CavernSkilling, FullBagCanSelectAndUseStrangeMatterByMouse) {
    FieldBag bag;
    Provisions provisions;
    provisions.saved.unlocks |= Rewards::strangeMatter;
    provisions.saved.matterUntil = reward_time() + 100;
    std::vector<std::string> items;
    for (const auto &spec : birch_demo::dangerousItemSpecs) items.emplace_back(spec.id);
    for (const auto &spec : dungeonWeaponVariants) items.emplace_back(spec.id);
    Stock stock;
    stock.fill(1);
    using Event = std::pair<BagIntent, unsigned>;
    std::vector<Event> events;
    const auto sync = [&] {
        bag.sync(provisions, {}, true, false, items,
                 [&](BagIntent intent, unsigned slot) { events.emplace_back(intent, slot); }, {}, stock);
    };
    sync();
    bag.open(false);
    DrawList draw;
    bag.draw(draw, 760.F, 552.F);
    SDL_Event click{};
    click.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    click.button.button = SDL_BUTTON_LEFT;
    bag.input(click, SDL_SCANCODE_UNKNOWN, {361, 312, 0}); // Last grid cell.
    bag.draw(draw, 760.F, 552.F);
    EXPECT_TRUE(std::ranges::any_of(draw.vertices, [](const DrawVertex &v) {
        return v.color == travel_art::pigment('v') && v.position.x > 530 && v.position.x < 610;
    }));
    bag.input(click, SDL_SCANCODE_UNKNOWN, {480, 250, 0});
    EXPECT_FALSE(bag.requestClose);
    EXPECT_TRUE(events.empty());
    provisions.saved.matterUntil = reward_time() - 1;
    sync();
    bag.input(click, SDL_SCANCODE_UNKNOWN, {480, 250, 0});
    EXPECT_TRUE(bag.requestClose);
    EXPECT_EQ(events, (std::vector<Event>{{BagIntent::travel, 1}}));
}

TEST(CavernInterface, ClassCardsAndWeaponsSelectWithoutStartingUntilConfirmed) {
    for (const auto &[w,h] : std::array{std::pair{800.F,600.F},std::pair{1280.F,720.F},
                                      std::pair{1490.F,1261.F},std::pair{2560.F,1369.F}}) {
        const picker::Layout layout(w,h);
        auto choice=picker::form();
        ASSERT_TRUE(choice.valid());
        for (std::size_t i=0;i<3;++i) {
            const auto card=layout.card(i);
            const auto x=card.x+card.width*.5F;
            ASSERT_EQ(layout.hit(x,card.y+1.F),i);
            ASSERT_EQ(layout.hit(x,card.y-80.F*layout.scale),i);
            choice.activate(i);
            EXPECT_EQ(choice.selection(),i);
            EXPECT_FALSE(choice.result());
            EXPECT_GT(card.x,0);
            EXPECT_LT(card.x+card.width,w);
            DrawList model;
            portraits::draw(model,portraits::starterSlots[i],x,layout.top+171.F*layout.scale,151.F*layout.scale);
            ASSERT_FALSE(model.vertices.empty());
            for (const auto &v:model.vertices) {
                EXPECT_TRUE(finite(v.position));
                EXPECT_LT(v.position.y,card.y);
                EXPECT_GT(v.position.x,card.x);
                EXPECT_LT(v.position.x,card.x+card.width);
            }
        }
        const auto confirm=layout.control(picker::confirm);
        ASSERT_LT(confirm.y+confirm.height,h);
        ASSERT_EQ(layout.hit(confirm.x+1,confirm.y+1),picker::confirm);
        choice.activate(picker::confirm);
        ASSERT_TRUE(choice.result());
        EXPECT_EQ(choice.result()->value,3U);
    }
    auto choice=picker::form();
    picker::key(choice,SDL_SCANCODE_LEFT,SDL_KMOD_NONE);
    EXPECT_EQ(choice.selection(),0U);
    picker::key(choice,app::gamepad_key(SDL_GAMEPAD_BUTTON_EAST,true),SDL_KMOD_NONE);
    EXPECT_EQ(choice.status(),ui::ChoiceFormStatus::cancelled);
    EXPECT_FALSE(choice.result());
    auto confirmed=picker::form();
    picker::key(confirmed,SDL_SCANCODE_3,SDL_KMOD_NONE);
    picker::key(confirmed,app::gamepad_key(SDL_GAMEPAD_BUTTON_SOUTH,true),SDL_KMOD_NONE);
    ASSERT_TRUE(confirmed.result());
    EXPECT_EQ(confirmed.result()->value,3U);
}

TEST(CavernInterface, StatsUseRealNumbersAndRetainBagFocusAfterCyclingPages) {
    FieldStats stats;
    stats.xp=1499.F;
    stats.health=123.F;
    stats.maximum=140.F;
    stats.heldSlot=FieldStats::slot("danger_wand");
    stats.resource=AbilityResource{34,100};
    stats.serverSeconds=1000;
    EXPECT_EQ(stats.ability_status(Discipline::magic),"Need 35 Flux");
    stats.ability.cooldownRemaining=121;
    EXPECT_EQ(stats.ability_status(Discipline::magic),"2 s");
    ASSERT_EQ(stats.heldSlot,2U);
    Provisions p;
    p.saved.unlocks=Rewards::strangeMatter|Rewards::touchedRail;
    EXPECT_EQ(stats.damage(*stats.heldSlot,p.saved,false),"12 base   /   16.8 before potions");
    p.saved.feastUntil=1400;
    stats.boostSeconds=6.F;
    EXPECT_EQ(stats.damage(*stats.heldSlot,p.saved,false),"12 base   /   29.0 damage");
    FieldBag bag;
    std::vector<unsigned> trips;
    const auto sync=[&] {
        bag.sync(p,{},false,false,std::vector<std::string>{"danger_wand"},[&](BagIntent intent,unsigned slotId) {
            if (intent==BagIntent::travel) trips.push_back(slotId);
        },ClassEquipmentBagView{Discipline::magic,true,"E"},{},stats);
    };
    sync();
    bag.open(false);
    bag.input({},SDL_SCANCODE_LEFT,{}); // Strange Matter
    bag.input({},SDL_SCANCODE_TAB,{}); // Stats
    DrawList ui;
    bag.draw(ui,1280,720);
    EXPECT_FALSE(ui.vertices.empty());
    bag.input({},SDL_SCANCODE_RETURN,{});
    EXPECT_TRUE(trips.empty());
    bag.input({},SDL_SCANCODE_TAB,{}); // Journal
    bag.input({},SDL_SCANCODE_LEFT,{}); // Between Two Flecks
    bag.input({},SDL_SCANCODE_RETURN,{});
    DrawList hint;
    bag.hud(hint,1280,720);
    EXPECT_FALSE(hint.vertices.empty());
    p.saved.unlocks|=Rewards::turnedRail;
    sync();
    hint.vertices.clear();
    bag.hud(hint,1280,720);
    EXPECT_TRUE(hint.vertices.empty());
    bag.input({},SDL_SCANCODE_TAB,{}); // Bag
    bag.input({},SDL_SCANCODE_RETURN,{});
    EXPECT_EQ(trips,std::vector<unsigned>{1});
}

TEST(CavernInterface, MouseFollowsVisibleTabsAndCompactedQuestRows) {
    FieldBag bag;
    Provisions p;
    p.saved.unlocks=Rewards::touchedRail;
    const auto sync=[&] {
        bag.sync(p,{},false,false,std::vector<std::string>{},[](BagIntent,unsigned) {});
    };
    sync();
    bag.open(false);
    DrawList screen;
    bag.draw(screen,760,552);
    SDL_Event event{};
    event.type=SDL_EVENT_MOUSE_BUTTON_DOWN;
    event.button.button=SDL_BUTTON_LEFT;
    const auto click=[&](float x,float y) {
        bag.input(event,SDL_SCANCODE_UNKNOWN,{20+x,18+y,0});
    };
    click(190,30); // Stats
    click(550,235);
    EXPECT_FALSE(bag.requestClose);
    click(350,30); // Objectives
    bag.draw(screen,760,552);
    click(170,307); // Between Two Flecks is second, despite having ID 5.
    bag.draw(screen,760,552);
    click(140,378); // Track objective in the expanded journal footer.
    DrawList hint;
    bag.hud(hint,760,552);
    ASSERT_FALSE(hint.vertices.empty());
    p.saved.unlocks|=Rewards::turnedRail;
    sync();
    hint.vertices.clear();
    bag.hud(hint,760,552);
    EXPECT_TRUE(hint.vertices.empty());
}

TEST(CavernInterface, AcceptanceTracksWithoutOpeningOrChangingQuestState) {
    using Quest=FieldBag::Quest;
    FieldBag bag;
    Provisions p;
    knockwater::ExpeditionView cave{};
    cave.openings=1;
    int commands{};
    const auto sync=[&] {
        bag.sync(p,cave,false,false,std::vector<std::string>{},[&](BagIntent,unsigned){++commands;});
    };
    const auto tracking=[&] {
        DrawList hud;
        bag.hud(hud,1280,720);
        return !hud.vertices.empty();
    };
    sync();
    EXPECT_FALSE(bag.track_accepted(Quest::highWater));
    EXPECT_FALSE(bag.show_quest(Quest::fishery));
    EXPECT_FALSE(bag.show_quest(Quest::flecks));
    EXPECT_FALSE(tracking());
    p.highWater=1;
    sync();
    EXPECT_TRUE(bag.track_accepted(Quest::highWater));
    EXPECT_FALSE(bag.requestOpen);
    EXPECT_TRUE(tracking());
    EXPECT_NE(journal_ui::high_water(p).task.find("cabin"),std::string_view::npos);
    p.claimed=1;
    EXPECT_EQ(journal_ui::high_water(p).area,"Flooded Prospect");
    p.claimed|=4;
    EXPECT_EQ(journal_ui::high_water(p).area,"Waterfall Grotto");
    p.claimed|=8;
    sync();
    EXPECT_NE(journal_ui::high_water(p).task.find("Nell"),std::string_view::npos);
    EXPECT_TRUE(tracking());
    p.saved.unlocks|=Rewards::discount;
    sync();
    EXPECT_FALSE(tracking());
    EXPECT_FALSE(bag.track_accepted(Quest::highWater));
    EXPECT_TRUE(bag.show_quest(Quest::highWater));
    EXPECT_TRUE(bag.requestOpen);
    bag.input({},SDL_SCANCODE_F,{});
    EXPECT_FALSE(tracking());
    p.fisheryAccepted=true;
    sync();
    EXPECT_TRUE(bag.show_quest(Quest::fishery));
    bag.input({},SDL_SCANCODE_F,{});
    EXPECT_TRUE(tracking());
    bag.input({},SDL_SCANCODE_F,{});
    EXPECT_FALSE(tracking());
    bag.input({},SDL_SCANCODE_J,{});
    EXPECT_TRUE(bag.requestClose);
    EXPECT_EQ(commands,0);
}

TEST(CavernInterface, JournalReflowsAndKeepsEveryRowSelectable) {
    knockwater::ExpeditionView cave{};
    constexpr std::array areas{"The Flutes","Sunken Cathedral","Whalefall","Hanging Wood","The Tarn"};
    for (unsigned i=0;i<areas.size();++i) {
        cave.openings=static_cast<std::uint8_t>((1U<<i)-1U);
        EXPECT_EQ(journal_ui::passage(cave,true).area,areas[i]);
    }
    Provisions p;
    p.claimed=1;
    journal_ui::Rows rows{};
    for (auto &row:rows) row={true,false,journal_ui::high_water(p)};
    for (const auto &[width,height]: std::array{std::pair{760.F,552.F},std::pair{1280.F,720.F},
                                               std::pair{2560.F,1369.F}}) {
        for (int focus=0;focus<static_cast<int>(rows.size());++focus) {
            DrawList ui;
            const auto layout=journal_ui::book(ui,width,height,rows,focus,1,"F");
            float previous{};
            for (const auto &hit:layout.rows) {
                EXPECT_GT(hit.y,previous);
                EXPECT_GT(hit.x,0);
                EXPECT_LT(hit.x+hit.w,width);
                previous=hit.y+hit.h;
            }
            EXPECT_GT(layout.toggle.y,previous);
            EXPECT_GT(layout.close.x,layout.toggle.x+layout.toggle.w);
            EXPECT_LT(layout.close.y+layout.close.h,height);
        }
    }
}
} // namespace
