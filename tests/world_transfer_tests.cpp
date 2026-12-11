#include "birch/world_play.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <limits>
#include <thread>

namespace {
using namespace birch;

class TransferRoom final : public WorldSceneProvider {
  public:
    WorldBounds bounds() const noexcept override { return {{0,0,0}, {64,32,64}}; }
    SceneBiome biome() const noexcept override { return {"transfer_test", "Transfer Room"}; }
    const MaterialRegistry &materials() const noexcept override { return materials_; }
    Vec3 spawn() const noexcept override { return {6.F,.34F,5.F}; }
    std::size_t plant_capacity() const noexcept override { return 8; }
    SceneColumnSample sample_column(std::int64_t x, std::int64_t z,
                                    std::span<MaterialId> cells) const override {
        if (!bounds().contains({x,0,z}))
            return {};
        cells.front() = ground_;
        return {.top = 1};
    }
    MaterialId material(CellCoord cell) const override {
        return bounds().contains(cell) && cell.y == 0 ? ground_ : 0;
    }
    DistantSurface navigation_surface(std::int64_t, std::int64_t) const override {
        return {1, {.30F,.25F,.25F,1.F}};
    }

  private:
    MaterialRegistry materials_;
    MaterialId ground_ = materials_.add({"test:ground", {.30F,.25F,.25F,1.F}});
};

constexpr ItemAttributeId active{1}, remaining{2};
constexpr AbilityResourceId energy{1};
constexpr AbilityId special{5};
constexpr auto off = EquipmentSlot::off_hand;
constexpr auto main = EquipmentSlot::main_hand;

WorldItemDefinition make_item(std::string id, EquipmentSlot slot = main, std::int32_t maximum = 12) {
    return {.id=std::move(id), .name="Travel Test Item",
        .schema=ItemAttributeSchema::create({
            ItemAttributeSpec::boolean(active,"test:active",false),
            ItemAttributeSpec::scalar(remaining,"test:remaining",{0,maximum,maximum},0,true)}),
        .action=[](ItemInstanceAttributes &values, WorldItemAction) noexcept {
            return values.spend(remaining,3);
        }, .emitter={}, .equipmentSlots=equipment_slot_bit(slot)};
}

PlayerContent content() {
    PlayerContent c;
    c.experience = AttributeRange{0.F,10000.F,0.F};
    c.effects.push_back({"test:sapped","Sapped",Attribute::health,1.F,90,-4.F,30});
    return c;
}

class WorldTransfer : public testing::Test {
  protected:
    WorldPlay from{WorldDefinition{std::make_shared<TransferRoom>()}, nullptr, {}, content()};
    WorldPlay to{WorldDefinition{std::make_shared<TransferRoom>()}, nullptr, {}, content()};

    static void await_ready(WorldPlay &world) {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
        while (!world.ready() && std::chrono::steady_clock::now() < deadline) {
            world.pump();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        ASSERT_TRUE(world.ready());
    }
    void SetUp() override {
        ASSERT_NO_FATAL_FAILURE(await_ready(from));
        ASSERT_NO_FATAL_FAILURE(await_ready(to));
    }
};

TEST_F(WorldTransfer, RoundTripMovesOwnedStateAndCannotRecreateAConsumedItem) {
    for (auto *world : {&from,&to}) {
        ASSERT_TRUE(world->register_world_item(make_item("tool")));
        ASSERT_TRUE(world->register_world_item(make_item("shield",off)));
        ASSERT_TRUE(world->register_world_item(make_item("potion")));
        ASSERT_TRUE(world->attach_ability_resource(world->player_handle(),energy,{30,30}));
        ASSERT_TRUE(world->register_ability({special,90,AbilityCost{energy,7}}));
        ASSERT_TRUE(world->grant_ability(world->player_handle(),special));
    }
    const auto tool = from.grant_world_item("tool");
    const auto shield = from.grant_world_item("shield");
    const auto potion = from.grant_world_item("potion");
    ASSERT_TRUE(tool && shield && potion);
    ASSERT_TRUE(from.set_equipped_world_item(tool));
    ASSERT_TRUE(from.set_equipped_world_item(off,shield));
    from.tick({}, {}, ItemUseRequest{*tool}, {}, WorldInteractionFallback::none,
              AbilityRequest{from.player_handle(),special});
    ASSERT_TRUE(from.override_world_item(*tool,active,true,90));
    ASSERT_TRUE(from.grant_player_experience(83));
    ASSERT_TRUE(from.change_entity_health(from.player_handle(),-23.F));
    from.tick({});
    const auto actor = to.spawn_mortal_entity({7.F,.34F,7.F},{0.F,15.F,15.F});
    ASSERT_TRUE(actor);
    ASSERT_TRUE(to.change_entity_health(*actor,-2.F));
    for (int i = 0; i < 150; ++i)
        to.tick({});
    auto oldCooldown = from.ability_status(from.player_handle(),special);
    ASSERT_TRUE(oldCooldown);

    EXPECT_EQ(from.transfer_player_to(to),PlayerTransferResult::success);
    EXPECT_TRUE(from.owned_world_items().empty());
    EXPECT_FALSE(from.equipped_world_item(main));
    EXPECT_FALSE(from.owns_world_item(*tool));
    EXPECT_FALSE(from.grant_world_item("potion"));
    const auto parkedTick = from.time();
    from.tick({});
    EXPECT_EQ(from.time(),parkedTick);
    ASSERT_EQ(to.owned_world_items().size(),3U);
    const auto equipped = to.equipped_world_item(main);
    const auto offhand = to.equipped_world_item(off);
    ASSERT_TRUE(equipped && offhand);
    EXPECT_EQ(to.world_item_id(*equipped),"tool");
    EXPECT_EQ(to.world_item_id(*offhand),"shield");
    EXPECT_EQ(to.world_item_attributes(*equipped)->base<ItemScalar>(remaining),ItemScalar{9});
    EXPECT_TRUE(to.world_item_attributes(*equipped)->effective<bool>(active).value_or(false));
    EXPECT_EQ(to.entities().health(*actor),13.F);
    EXPECT_EQ(to.health(),from.maximum_health() - 23.F);
    EXPECT_EQ(to.entities().attribute(to.player_handle(),Attribute::experience),83.F);
    EXPECT_EQ(to.ability_resource(to.player_handle(),energy)->current,23U);
    EXPECT_EQ(to.ability_status(to.player_handle(),special)->remainingTicks,oldCooldown->remainingTicks);
    const auto potionRequest = to.world_item_request("potion");
    ASSERT_TRUE(potionRequest);
    ASSERT_TRUE(to.destroy_world_item(potionRequest->item));
    for (int i = 0; i < 91; ++i)
        to.tick({});
    ASSERT_FALSE(to.world_item_attributes(*equipped)->effective<bool>(active).value_or(true));
    EXPECT_EQ(to.transfer_player_to(from),PlayerTransferResult::success);
    EXPECT_TRUE(to.owned_world_items().empty());
    EXPECT_EQ(from.owned_world_items().size(),2U);
    EXPECT_FALSE(from.world_item_request("potion"));
    EXPECT_EQ(from.world_item_attributes(*from.equipped_world_item())->base<ItemScalar>(remaining),ItemScalar{9});
    EXPECT_EQ(from.ability_status(from.player_handle(),special)->remainingTicks,0U);
    EXPECT_EQ(to.entities().health(*actor),13.F); // Resident run state did not reset.
}

TEST_F(WorldTransfer, PeriodicEffectRetainsTimeToNextPulseAcrossClocks) {
    for (int i = 0; i < 10; ++i)
        from.tick({});
    for (int i = 0; i < 200; ++i)
        to.tick({});
    ASSERT_TRUE(from.apply_player_effect("test:sapped"));
    for (int i = 0; i < 20; ++i)
        from.tick({});
    ASSERT_EQ(from.health(),from.maximum_health());
    ASSERT_EQ(from.transfer_player_to(to),PlayerTransferResult::success);
    ASSERT_EQ(to.player_effects().size(),1U);
    EXPECT_EQ(to.player_effects()[0].remaining,70U);
    for (int i = 0; i < 9; ++i)
        to.tick({});
    EXPECT_EQ(to.health(),to.maximum_health());
    to.tick({});
    EXPECT_EQ(to.health(),to.maximum_health() - 4.F);
    for (int i = 0; i < 60; ++i)
        to.tick({});
    EXPECT_EQ(to.health(),to.maximum_health() - 12.F);
    EXPECT_TRUE(to.player_effects().empty());
}

TEST_F(WorldTransfer, FinalStagingFailureRollsBackEarlierItems) {
    const SpotEmitter light{.radius=5.F, .color={.8F,.6F,.4F}, .enabled=true};
    for (auto *world : {&from,&to}) {
        ASSERT_TRUE(world->register_world_item(make_item("tool")));
        auto lamp = make_item("lamp");
        lamp.emitter = light;
        ASSERT_TRUE(world->register_world_item(std::move(lamp)));
    }
    const auto tool = from.grant_world_item("tool");
    ASSERT_TRUE(tool);
    ASSERT_TRUE(from.set_equipped_world_item(tool));
    ASSERT_TRUE(from.grant_world_item("lamp"));
    for (std::size_t i = 0; i < LightEmitters::capacity; ++i) {
        const auto actor = to.spawn_passive_entity({7.F,.34F,7.F});
        ASSERT_TRUE(actor && to.light_emitters().attach(*actor,light));
    }
    EXPECT_EQ(from.transfer_player_to(to),PlayerTransferResult::capacity);
    EXPECT_TRUE(to.owned_world_items().empty());
    EXPECT_EQ(from.owned_world_items().size(),2U);
    EXPECT_EQ(from.equipped_world_item(),tool);
}

TEST_F(WorldTransfer, CatalogMismatchOrUnreadyDestinationLeavesSourceUntouched) {
    ASSERT_TRUE(from.register_world_item(make_item("first")));
    ASSERT_TRUE(from.register_world_item(make_item("second")));
    ASSERT_TRUE(to.register_world_item(make_item("first")));
    ASSERT_TRUE(to.register_world_item(make_item("second",main,18)));
    const auto first = from.grant_world_item("first");
    const auto second = from.grant_world_item("second");
    ASSERT_TRUE(first && second && from.set_equipped_world_item(second));
    EXPECT_EQ(from.transfer_player_to(to),PlayerTransferResult::incompatible);
    EXPECT_TRUE(to.owned_world_items().empty());
    EXPECT_EQ(from.equipped_world_item(),second);
    EXPECT_TRUE(from.owns_world_item(*first));
    EXPECT_TRUE(from.owns_world_item(*second));
    to.teleport({7.F,.34F,7.F});
    EXPECT_EQ(from.transfer_player_to(to),PlayerTransferResult::not_ready);
    EXPECT_EQ(from.equipped_world_item(),second);
}

TEST_F(WorldTransfer, RefusesToOverwriteTheDestinationInventory) {
    ASSERT_TRUE(from.register_world_item(make_item("tool")));
    ASSERT_TRUE(to.register_world_item(make_item("tool")));
    const auto original = from.grant_world_item("tool");
    const auto existing = to.grant_world_item("tool");
    ASSERT_TRUE(original && existing);
    EXPECT_EQ(from.transfer_player_to(to),PlayerTransferResult::unsupported_state);
    EXPECT_TRUE(from.owns_world_item(*original));
    EXPECT_TRUE(to.owns_world_item(*existing));
}

TEST_F(WorldTransfer, LiveHealthCapacityTransfersWithWoundsWithoutHealing) {
    ASSERT_TRUE(from.change_entity_health(from.player_handle(),-23.F));
    ASSERT_TRUE(from.set_player_maximum_health(120.F));
    EXPECT_FLOAT_EQ(from.health(),97.F);
    EXPECT_FLOAT_EQ(from.maximum_health(),120.F);
    ASSERT_TRUE(from.set_player_maximum_health(120.F));
    EXPECT_FLOAT_EQ(from.health(),97.F);
    EXPECT_FLOAT_EQ(to.maximum_health(),100.F);
    ASSERT_EQ(from.transfer_player_to(to),PlayerTransferResult::success);
    EXPECT_FLOAT_EQ(to.maximum_health(),120.F);
    EXPECT_FLOAT_EQ(to.health(),97.F);

    ASSERT_TRUE(to.change_entity_health(to.player_handle(),-5.F));
    ASSERT_TRUE(to.set_player_maximum_health(130.F));
    ASSERT_EQ(to.transfer_player_to(from),PlayerTransferResult::success);
    EXPECT_FLOAT_EQ(from.maximum_health(),130.F);
    EXPECT_FLOAT_EQ(from.health(),102.F);
}

TEST_F(WorldTransfer, MaxHealthValidationAndSchemaMismatchDoNotMutateEitherPlayer) {
    ASSERT_TRUE(from.change_entity_health(from.player_handle(),-23.F));
    EXPECT_FALSE(from.set_player_maximum_health(23.F));
    EXPECT_FALSE(from.set_player_maximum_health(std::numeric_limits<float>::infinity()));
    EXPECT_FALSE(from.set_player_maximum_health(std::numeric_limits<float>::quiet_NaN()));
    EXPECT_FLOAT_EQ(from.maximum_health(),100.F);
    EXPECT_FLOAT_EQ(from.health(),77.F);
    ASSERT_TRUE(from.set_player_maximum_health(84.F));
    EXPECT_FLOAT_EQ(from.health(),61.F);
    auto wrong=content();
    wrong.health={0.F,84.F,84.F};
    WorldPlay other{WorldDefinition{std::make_shared<TransferRoom>()},nullptr,{},wrong};
    ASSERT_NO_FATAL_FAILURE(await_ready(other));
    EXPECT_EQ(from.transfer_player_to(other),PlayerTransferResult::incompatible);
    EXPECT_FLOAT_EQ(from.health(),61.F);
    EXPECT_FLOAT_EQ(other.health(),84.F);
}

TEST_F(WorldTransfer, ActorUseAndTransferKeepOwnershipAndPortableProgressionSeparate) {
    auto tool = make_item("actor_tool");
    tool.castTicks = 4;
    tool.requiresAim = true;
    ASSERT_TRUE(from.register_world_item(tool));
    ASSERT_TRUE(to.register_world_item(tool));
    const auto actor = from.spawn_mortal_entity({6.F, .34F, 6.F}, {0.F, 100.F, 100.F});
    const auto partner = from.spawn_mortal_entity({7.F, .34F, 6.F}, {0.F, 100.F, 100.F});
    const auto arrival = to.spawn_mortal_entity({8.F, .34F, 6.F}, {0.F, 100.F, 100.F});
    ASSERT_TRUE(actor && partner && arrival);
    ASSERT_TRUE(from.attach_actor_experience(*actor, {0.F, 1000.F, 83.F}));
    ASSERT_TRUE(to.attach_actor_experience(*arrival, {0.F, 1000.F, 0.F}));
    for (const auto &[world, owner] : {std::pair{&from, *actor}, std::pair{&to, *arrival}}) {
        ASSERT_TRUE(world->attach_ability_resource(owner, energy, {30, 30}));
        ASSERT_TRUE(world->register_ability({special, 90, AbilityCost{energy, 7}}));
        ASSERT_TRUE(world->grant_ability(owner, special));
    }
    const auto held = from.grant_world_item(*actor, "actor_tool");
    const auto other = from.grant_world_item(*partner, "actor_tool");
    ASSERT_TRUE(held && other);
    EXPECT_FALSE(from.set_equipped_world_item(*partner, main, held));
    ASSERT_TRUE(from.set_equipped_world_item(*actor, main, held));
    ASSERT_TRUE(from.set_equipped_world_item(*partner, main, other));
    EXPECT_FALSE(from.use_world_item(*partner, {*held, Vec3{1.F, 0.F, 0.F}}));
    ASSERT_TRUE(from.use_world_item(*actor, {*held, Vec3{1.F, 0.F, 0.F}}));
    EXPECT_TRUE(from.item_cast(*actor));
    EXPECT_FALSE(from.item_cast(*partner));
    std::optional<ItemAim> committedAim;
    from.on_item_used([&](const auto &, const ItemUsed &fact, auto &) {
        EXPECT_EQ(fact.actor, *actor);
        committedAim = fact.aim;
    });
    for (int tick = 0; tick < 4; ++tick)
        from.tick({});
    ASSERT_TRUE(committedAim && from.actor_eye(*actor));
    EXPECT_EQ(committedAim->origin, *from.actor_eye(*actor));
    ASSERT_TRUE(from.override_world_item(*held, active, true, 90));
    ASSERT_TRUE(from.use_ability({*actor, special}));
    from.tick({});
    ASSERT_TRUE(from.change_entity_health(*actor, -19.F));
    ASSERT_TRUE(from.set_actor_maximum_health(*actor, 120.F));
    for (int tick = 0; tick < 95; ++tick)
        to.tick({});
    const auto cooldown = from.ability_status(*actor, special);
    ASSERT_TRUE(cooldown);

    ASSERT_EQ(from.transfer_actor_to(*actor, to, *arrival), PlayerTransferResult::success);
    EXPECT_FALSE(from.entity_alive(*actor));
    EXPECT_FALSE(from.entity_alive(*held));
    EXPECT_TRUE(from.owns_world_item(*partner, *other));
    EXPECT_EQ(from.equipped_world_item(*partner, main), other);
    EXPECT_EQ(from.transfer_actor_to(*actor, to, *arrival), PlayerTransferResult::unsupported_state);
    const auto arrived = to.equipped_world_item(*arrival, main);
    ASSERT_TRUE(arrived);
    EXPECT_EQ(to.world_item_owner(*arrived), arrival);
    EXPECT_EQ(to.world_item_attributes(*arrived)->base<ItemScalar>(remaining), ItemScalar{9});
    EXPECT_TRUE(to.world_item_attributes(*arrived)->effective<bool>(active).value_or(false));
    EXPECT_EQ(to.entities().health(*arrival), 101.F);
    EXPECT_EQ(to.entities().attribute(*arrival, Attribute::experience), 83.F);
    EXPECT_EQ(to.ability_resource(*arrival, energy)->current, 23U);
    EXPECT_EQ(to.ability_status(*arrival, special)->remainingTicks, cooldown->remainingTicks);
    EXPECT_TRUE(to.owned_world_items().empty());
}


} // namespace

TEST(WorldRespawn, RestoresVitalsAfterArrivalWithoutResettingProgressOrActors) {
    using namespace birch;
    WorldPlay world{WorldDefinition{std::make_shared<TransferRoom>()},nullptr,{},content()};
    const auto wait=[&] {
        const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);
        while (!world.ready() && std::chrono::steady_clock::now()<deadline) {
            world.pump();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return world.ready();
    };
    ASSERT_TRUE(wait());
    ASSERT_TRUE(world.register_world_item(make_item("keeper")));
    const auto item=world.grant_world_item("keeper");
    const auto guardian=world.spawn_mortal_entity({7.F,.34F,7.F},{0.F,50.F,50.F});
    ASSERT_TRUE(item && guardian);
    ASSERT_TRUE(world.set_equipped_world_item(item));
    ASSERT_TRUE(world.grant_player_experience(41.F));
    EXPECT_FALSE(world.request_player_respawn(world.definition().spawn()));
    ASSERT_TRUE(world.change_entity_health(*guardian,-25.F));
    ASSERT_TRUE(world.change_entity_health(world.player_handle(),-1000.F));
    world.tick({});
    ASSERT_TRUE(world.player_dead());
    ASSERT_TRUE(world.set_player_maximum_health(145.2F));
    EXPECT_TRUE(world.player_dead());
    EXPECT_FLOAT_EQ(world.health(),0.F);
    EXPECT_FLOAT_EQ(world.maximum_health(),145.2F);
    EXPECT_FALSE(world.request_player_respawn({9000.F,0.F,0.F}));
    ASSERT_TRUE(world.request_player_respawn(world.definition().spawn()));
    EXPECT_TRUE(world.player_dead());
    ASSERT_TRUE(wait());
    world.tick({});
    EXPECT_FALSE(world.player_dead());
    EXPECT_EQ(world.health(),world.maximum_health());
    EXPECT_EQ(world.equipped_world_item(),item);
    EXPECT_EQ(world.entities().health(*guardian),25.F);
    EXPECT_EQ(world.entities().attribute(world.player_handle(),Attribute::experience,world.time()),41.F);
}
