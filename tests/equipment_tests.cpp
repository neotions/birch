#include "birch/world_play.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <thread>

namespace {
using namespace birch;

class EquipmentRoom final : public WorldSceneProvider {
  public:
    WorldBounds bounds() const noexcept override { return {{0, 0, 0}, {64, 32, 64}}; }
    SceneBiome biome() const noexcept override { return {"equipment_test", "Equipment Test"}; }
    const MaterialRegistry &materials() const noexcept override { return materials_; }
    Vec3 spawn() const noexcept override { return {6.F, .34F, 5.F}; }
    std::size_t plant_capacity() const noexcept override { return 0; }
    SceneColumnSample sample_column(std::int64_t x, std::int64_t z,
                                    std::span<MaterialId> cells) const override {
        if (!bounds().contains({x, 0, z}))
            return {};
        cells.front() = ground_;
        return {.top = 1};
    }
    MaterialId material(CellCoord cell) const override {
        return bounds().contains(cell) && cell.y == 0 ? ground_ : 0;
    }
    DistantSurface navigation_surface(std::int64_t, std::int64_t) const override {
        return {1, {.30F, .25F, .25F, 1.F}};
    }

  private:
    MaterialRegistry materials_;
    MaterialId ground_ = materials_.add({"test:ground", {.30F, .25F, .25F, 1.F}});
};

constexpr ItemAttributeId enabled{1};
constexpr Vec3 forward{0.F, 0.F, 1.F};
constexpr auto mainHand = EquipmentSlot::main_hand;
constexpr auto offHand = EquipmentSlot::off_hand;

WorldItemDefinition item_definition(std::string id,
    EquipmentSlotMask slots = equipment_slot_bit(mainHand)) {
    return {.id = std::move(id), .name = "Test item",
        .schema = ItemAttributeSchema::create({ItemAttributeSpec::boolean(enabled, "test:enabled", false)}),
        .action = [](ItemInstanceAttributes &state, WorldItemAction) noexcept {
            return state.set(enabled, !state.base<bool>(enabled).value_or(false));
        },
        .stow = [](ItemInstanceAttributes &state) noexcept { (void)state.set(enabled, false); },
        .emitter = {}, .equipmentSlots = slots};
}

class Equipment : public testing::Test {
  protected:
    WorldPlay play{WorldDefinition{std::make_shared<EquipmentRoom>()}};

    void SetUp() override {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
        while (!play.ready() && std::chrono::steady_clock::now() < deadline) {
            play.pump();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        ASSERT_TRUE(play.ready());
    }

    std::optional<EntityHandle> spawn(std::string_view id) {
        auto item = play.spawn_world_item(id, play.eye() + forward * 1.6F);
        play.pump();
        return item;
    }

    void collect(EntityHandle item) {
        const auto aim = play.hover(play.eye(), forward);
        ASSERT_TRUE(aim);
        ASSERT_EQ(aim->entity, item);
        play.tick({}, forward);
        ASSERT_TRUE(play.owns_world_item(item));
    }

    bool active(EntityHandle item) const {
        const auto *attributes = play.world_item_attributes(item);
        return attributes && attributes->base<bool>(enabled).value_or(false);
    }

    std::size_t uses(EntityHandle item, WorldItemAction action) const {
        return static_cast<std::size_t>(std::ranges::count_if(play.last_tick_facts(), [&](const GameplayFact &fact) {
            const auto *used = std::get_if<ItemUsed>(&fact);
            return used && used->item == item && used->action == action && used->actor == play.player_handle();
        }));
    }
};

TEST_F(Equipment, SlotsRejectUnownedWrongSlotAndDuplicateWithoutStowingValidItems) {
    ASSERT_TRUE(play.register_world_item(item_definition("main")));
    ASSERT_TRUE(play.register_world_item(item_definition("off", equipment_slot_bit(offHand))));
    ASSERT_TRUE(play.register_world_item(item_definition("hybrid",
        equipment_slot_bit(offHand) | equipment_slot_bit(EquipmentSlot::torso))));
    EXPECT_FALSE(play.register_world_item(item_definition("invalid", 0x8000U)));

    const auto main = spawn("main");
    ASSERT_TRUE(main);
    EXPECT_FALSE(play.set_equipped_world_item(*main));
    ASSERT_NO_FATAL_FAILURE(collect(*main));
    ASSERT_TRUE(play.set_equipped_world_item(*main));

    const auto off = spawn("off");
    ASSERT_TRUE(off);
    EXPECT_FALSE(play.set_equipped_world_item(offHand, off));
    ASSERT_NO_FATAL_FAILURE(collect(*off));
    EXPECT_FALSE(play.set_equipped_world_item(*off));
    ASSERT_TRUE(play.set_equipped_world_item(offHand, off));
    EXPECT_EQ(play.equipped_world_item(), main);
    EXPECT_EQ(play.equipped_world_item(offHand), off);
    EXPECT_FALSE(play.set_equipped_world_item(EquipmentSlot::count, off));
    EXPECT_FALSE(play.equipped_world_item(EquipmentSlot::count));

    play.tick({}, {}, ItemUseRequest{*off, {}, WorldItemAction::secondary});
    EXPECT_EQ(uses(*off, WorldItemAction::secondary), 0U);
    EXPECT_FALSE(active(*off));
    play.tick({}, {}, ItemUseRequest{*off, {}, WorldItemAction::secondary, ItemInputPhase::activate, offHand});
    EXPECT_TRUE(active(*off));
    EXPECT_EQ(uses(*off, WorldItemAction::secondary), 1U);
    play.tick({}, {}, ItemUseRequest{*main});
    EXPECT_TRUE(active(*main));
    EXPECT_EQ(uses(*main, WorldItemAction::primary), 1U);

    const auto hybrid = spawn("hybrid");
    ASSERT_TRUE(hybrid);
    ASSERT_NO_FATAL_FAILURE(collect(*hybrid));
    ASSERT_TRUE(play.set_equipped_world_item(EquipmentSlot::torso, hybrid));
    EXPECT_FALSE(play.set_equipped_world_item(offHand, hybrid));
    EXPECT_EQ(play.equipped_world_item(offHand), off);
    EXPECT_TRUE(active(*off));
    ASSERT_TRUE(play.set_equipped_world_item(EquipmentSlot::torso, {}));
    ASSERT_TRUE(play.set_equipped_world_item(offHand, hybrid));
    EXPECT_FALSE(active(*off)); // The existing stow rule ran for the displaced slot only.
    EXPECT_TRUE(active(*main));
    EXPECT_TRUE(play.owns_world_item(*off)); // Stowing does not transfer or consume the item.
}

TEST_F(Equipment, SlotRetirementRejectsReusedHandlesAndDeathClearsBothHands) {
    ASSERT_TRUE(play.register_world_item(item_definition("main")));
    ASSERT_TRUE(play.register_world_item(item_definition("off", equipment_slot_bit(offHand))));
    const auto main = spawn("main");
    ASSERT_TRUE(main);
    ASSERT_NO_FATAL_FAILURE(collect(*main));
    ASSERT_TRUE(play.set_equipped_world_item(main));
    const auto off = spawn("off");
    ASSERT_TRUE(off);
    ASSERT_NO_FATAL_FAILURE(collect(*off));
    ASSERT_TRUE(play.set_equipped_world_item(offHand, off));

    ASSERT_TRUE(play.destroy_world_item(*off));
    EXPECT_FALSE(play.equipped_world_item(offHand));
    EXPECT_EQ(play.equipped_world_item(), main);
    const auto replacement = spawn("off");
    ASSERT_TRUE(replacement);
    EXPECT_EQ(replacement->index, off->index);
    EXPECT_NE(replacement->generation, off->generation);
    ASSERT_NO_FATAL_FAILURE(collect(*replacement));
    EXPECT_FALSE(play.set_equipped_world_item(offHand, off));
    ASSERT_TRUE(play.set_equipped_world_item(offHand, replacement));
    ASSERT_TRUE(play.change_entity_health(play.player_handle(), -play.maximum_health()));
    play.tick({});
    ASSERT_TRUE(play.player_dead());
    EXPECT_FALSE(play.equipped_world_item());
    EXPECT_FALSE(play.equipped_world_item(offHand));
    EXPECT_FALSE(play.set_equipped_world_item(offHand, replacement));
    play.tick({});
    EXPECT_TRUE(play.owns_world_item(*main));
    EXPECT_TRUE(play.owns_world_item(*replacement));
}

TEST_F(Equipment, PrimaryAndSecondaryUseIndependentAimWindupAndReleasePolicies) {
    auto mainDefinition = item_definition("main");
    mainDefinition.requiresAim = true;
    mainDefinition.castLabel = "Draw";
    mainDefinition.castTicks = 4;
    mainDefinition.releasePrimary = true;
    mainDefinition.secondaryAction = ItemSecondaryAction{"Switch", 0, false};
    ASSERT_TRUE(play.register_world_item(std::move(mainDefinition)));
    auto offDefinition = item_definition("off", equipment_slot_bit(offHand));
    offDefinition.secondaryAction = ItemSecondaryAction{"Raise", 4, true};
    ASSERT_TRUE(play.register_world_item(std::move(offDefinition)));

    const auto main = spawn("main");
    ASSERT_TRUE(main);
    ASSERT_NO_FATAL_FAILURE(collect(*main));
    ASSERT_TRUE(play.set_equipped_world_item(main));
    const auto off = spawn("off");
    ASSERT_TRUE(off);
    ASSERT_NO_FATAL_FAILURE(collect(*off));
    ASSERT_TRUE(play.set_equipped_world_item(offHand, off));

    // No aim for the primary is invalid. Secondary can commit immediately
    // with no aim, although primary needs both aim and a later release.
    play.tick({}, {}, ItemUseRequest{*main, {}, WorldItemAction::primary, ItemInputPhase::press});
    EXPECT_FALSE(play.item_cast());
    play.tick({}, {}, ItemUseRequest{*main, {}, WorldItemAction::secondary});
    EXPECT_EQ(uses(*main, WorldItemAction::secondary), 1U);
    EXPECT_TRUE(active(*main));
    EXPECT_FALSE(play.item_cast());

    play.tick({}, {}, ItemUseRequest{*main, forward, WorldItemAction::primary, ItemInputPhase::press});
    ASSERT_TRUE(play.item_cast());
    EXPECT_EQ(play.item_cast()->label, "Draw");
    ASSERT_TRUE(play.item_cast()->awaiting_release);
    EXPECT_EQ(play.item_cast()->action, WorldItemAction::primary);
    EXPECT_EQ(play.item_cast()->slot, mainHand);
    ASSERT_TRUE(play.set_equipped_world_item(offHand, {}));
    ASSERT_TRUE(play.item_cast()); // Clearing another slot does not cancel the draw.
    ASSERT_TRUE(play.set_equipped_world_item(offHand, off));
    for (int n = 0; n < 4; ++n)
        play.tick({});
    play.tick({}, {}, ItemUseRequest{*main, forward, WorldItemAction::primary, ItemInputPhase::release, offHand});
    ASSERT_TRUE(play.item_cast()); // A mismatched slot cannot consume a valid release.
    EXPECT_EQ(uses(*main, WorldItemAction::primary), 0U);
    play.tick({}, {}, ItemUseRequest{*main, forward, WorldItemAction::primary, ItemInputPhase::release});
    EXPECT_EQ(uses(*main, WorldItemAction::primary), 1U);
    EXPECT_FALSE(active(*main));
    EXPECT_FALSE(play.item_cast());

    play.tick({}, {}, ItemUseRequest{*off, {}, WorldItemAction::secondary, ItemInputPhase::activate, offHand});
    EXPECT_FALSE(play.item_cast());
    const ItemUseRequest raise{*off, forward, WorldItemAction::secondary, ItemInputPhase::activate, offHand};
    play.tick({}, {}, raise);
    ASSERT_TRUE(play.item_cast());
    EXPECT_EQ(play.item_cast()->label, "Raise");
    EXPECT_EQ(play.item_cast()->action, WorldItemAction::secondary);
    EXPECT_EQ(play.item_cast()->slot, offHand);
    EXPECT_EQ(play.item_cast()->completes - play.item_cast()->started, 4U);
    EXPECT_FALSE(play.item_cast()->awaiting_release);
    EXPECT_FALSE(active(*off));
    ASSERT_TRUE(play.set_equipped_world_item(offHand, {}));
    EXPECT_FALSE(play.item_cast());
    ASSERT_TRUE(play.set_equipped_world_item(offHand, off));
    for (int n = 0; n < 4; ++n)
        play.tick({});
    EXPECT_FALSE(active(*off)); // Re-equipping doesn't revive a canceled windup.
    play.tick({}, {}, raise);
    for (int n = 0; n < 2; ++n) {
        play.tick({});
        EXPECT_EQ(uses(*off, WorldItemAction::secondary), 0U);
    }
    play.tick({});
    EXPECT_EQ(uses(*off, WorldItemAction::secondary), 1U);
    EXPECT_TRUE(active(*off));
    EXPECT_FALSE(play.item_cast());
}

TEST_F(Equipment, LitWornItemUsesItsPoseAndStopsIlluminatingWhenStowed) {
    auto wearable = item_definition("lamp", equipment_slot_bit(EquipmentSlot::head));
    wearable.emitter = SpotEmitter{{}, forward, 6.F, {.8F, .5F, .3F}};
    wearable.light = [](const ItemInstanceAttributes &state, SpotEmitter emitter) noexcept {
        emitter.enabled = state.base<bool>(enabled).value_or(false);
        return emitter;
    };
    ASSERT_TRUE(play.register_world_item(std::move(wearable)));
    const auto lamp = spawn("lamp");
    ASSERT_TRUE(lamp);
    ASSERT_NO_FATAL_FAILURE(collect(*lamp));
    ASSERT_TRUE(play.set_equipped_world_item(EquipmentSlot::head, lamp));
    play.tick({}, {}, ItemUseRequest{*lamp, {}, WorldItemAction::secondary,
                                      ItemInputPhase::activate, EquipmentSlot::head});
    const LightAttachmentPose pose{*lamp, play.eye() + Vec3{0.F, .2F, 0.F}, forward};
    ASSERT_TRUE(play.world_spotlight(play.eye(), forward, pose));
    EXPECT_EQ(play.world_spotlight(play.eye(), forward, pose)->light.position, pose.origin);
    ASSERT_TRUE(play.set_equipped_world_item(EquipmentSlot::head, {}));
    EXPECT_FALSE(active(*lamp));
    EXPECT_FALSE(play.world_spotlight(play.eye(), forward, pose));
}
} // namespace
