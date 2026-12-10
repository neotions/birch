#include "../games/birch_demo/demo_world_play.hpp"
#include "birch/gameplay_rules.hpp"

#include <chrono>
#include <gtest/gtest.h>
#include <thread>

namespace {
using namespace birch;
using namespace birch_demo;

bool wait_for_world(WorldPlay &play) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    while (!play.ready() && std::chrono::steady_clock::now() < deadline) {
        play.pump();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return play.ready();
}

TEST(Abilities, AuthoritativeTickRequiresGrantAndDispatchesOneCommitPerCooldown) {
    DemoWorldPlay play(WorldMode::mini);
    constexpr AbilityId ability{42}, missing{13};
    const auto player = play.player_handle();
    const AbilityRequest request{player, ability};
    const auto press = [&](AbilityRequest input) {
        play.tick({}, {}, {}, {}, WorldInteractionFallback::none, input);
    };
    EXPECT_FALSE(play.register_ability({{}, 3}));
    EXPECT_TRUE(play.register_ability({ability, 3}));
    EXPECT_FALSE(play.register_ability({ability, 99}));
    EXPECT_FALSE(play.grant_ability(player, missing));
    EXPECT_FALSE(play.grant_ability({}, ability));
    const auto other = play.spawn_passive_entity(play.definition().spawn());
    ASSERT_TRUE(other);
    EXPECT_TRUE(play.grant_ability(*other, ability));
    std::vector<AbilityCommitted> observed;
    play.on_ability_committed([&](const EntityRegistry &registry, const AbilityCommitted &event,
                                 GameplayRules::Commands &commands) {
        EXPECT_EQ(event.actor, player);
        EXPECT_EQ(event.id, ability);
        EXPECT_EQ(registry.hit_absorb_remaining(event.actor), 0U);
        commands.emplace_back([&, event](EntityRegistry &write) {
            EXPECT_TRUE(write.grant_hit_absorb(event.actor, 1));
            observed.push_back(event);
        });
    });

    press(request);
    ASSERT_TRUE(wait_for_world(play));
    press(request); // Ungranted player.
    press({*other, ability}); // Another actor owns a grant; input may not impersonate them.
    EXPECT_TRUE(observed.empty());
    EXPECT_TRUE(play.grant_ability(player, ability));
    EXPECT_FALSE(play.grant_ability(player, ability));
    ASSERT_TRUE(play.ability_status(player, ability));
    EXPECT_EQ(play.ability_status(player, ability)->remainingTicks, 0U);

    press(request);
    ASSERT_EQ(observed.size(), 1U);
    const auto committedTick = play.time();
    EXPECT_EQ(observed.front().tick, committedTick);
    EXPECT_EQ(play.entities().hit_absorb_remaining(player), 1U);
    EXPECT_EQ(play.ability_status(player, ability)->remainingTicks, 3U);
    press(request);
    EXPECT_EQ(play.ability_status(player, ability)->remainingTicks, 2U);
    press(request);
    EXPECT_EQ(observed.size(), 1U);
    press(request);
    ASSERT_EQ(observed.size(), 2U);
    EXPECT_EQ(observed.back().tick, committedTick + 3U);

    EXPECT_TRUE(play.revoke_ability(player, ability));
    EXPECT_FALSE(play.revoke_ability(player, ability));
    EXPECT_FALSE(play.ability_status(player, ability));
    press(request);
    EXPECT_EQ(observed.size(), 2U);

    EXPECT_TRUE(play.despawn_game_actor(*other));
    const auto replacement = play.spawn_passive_entity(play.position());
    ASSERT_TRUE(replacement);
    EXPECT_EQ(replacement->index, other->index);
    EXPECT_FALSE(play.ability_status(*replacement, ability));
    EXPECT_FALSE(play.grant_ability(*other, ability));
}

TEST(Abilities, OnlyAValidCommitSpendsFromTheActorsNamedPool) {
    DemoWorldPlay play(WorldMode::mini);
    const auto actor = play.player_handle();
    constexpr AbilityId ability{43};
    constexpr AbilityResourceId focus{1}, wrong{2};
    ASSERT_TRUE(play.register_ability({ability, 3, AbilityCost{focus, 4}}));
    ASSERT_TRUE(play.grant_ability(actor, ability));
    ASSERT_TRUE(play.attach_ability_resource(actor, wrong, {20, 20}));
    ASSERT_TRUE(wait_for_world(play));
    const auto press = [&] { play.tick({}, {}, {}, {}, WorldInteractionFallback::none, AbilityRequest{actor, ability}); };
    const auto remaining = [&] { return play.ability_status(actor, ability)->remainingTicks; };
    int accepted = 0;
    play.on_ability_committed([&](const EntityRegistry &, const AbilityCommitted &, GameplayRules::Commands &) {
        ++accepted;
        const auto pool = play.ability_resource(actor, focus);
        EXPECT_TRUE(pool);
        if (pool)
            EXPECT_EQ(pool->current, 0U);
    });
    press();
    EXPECT_EQ(accepted, 0);
    EXPECT_EQ(remaining(), 0U);
    EXPECT_EQ(play.ability_resource(actor, wrong)->current, 20U);
    ASSERT_TRUE(play.attach_ability_resource(actor, focus, {3, 4}));
    EXPECT_FALSE(play.attach_ability_resource(actor, focus, {4, 4}));
    press(); // One point short: no spend, cooldown or event.
    EXPECT_EQ(accepted, 0);
    EXPECT_EQ(remaining(), 0U);
    EXPECT_EQ(play.ability_resource(actor, focus)->current, 3U);
    ASSERT_TRUE(play.restore_ability_resource(actor, focus, std::numeric_limits<std::uint32_t>::max()));
    EXPECT_EQ(play.ability_resource(actor, focus)->current, 4U);
    press(); // Exactly the cost is allowed.
    EXPECT_EQ(accepted, 1);
    EXPECT_EQ(remaining(), 3U);
    ASSERT_TRUE(play.restore_ability_resource(actor, focus, 4));
    press();
    EXPECT_EQ(accepted, 1);
    EXPECT_EQ(remaining(), 2U);
    EXPECT_EQ(play.ability_resource(actor, focus)->current, 4U);

    const auto owner = play.spawn_passive_entity(play.position());
    ASSERT_TRUE(owner);
    ASSERT_TRUE(play.attach_ability_resource(*owner, focus, {4, 4}));
    ASSERT_TRUE(play.despawn_game_actor(*owner));
    const auto replacement = play.spawn_passive_entity(play.position());
    ASSERT_TRUE(replacement);
    EXPECT_EQ(replacement->index, owner->index);
    EXPECT_FALSE(play.ability_resource(*owner, focus));
    EXPECT_FALSE(play.ability_resource(*replacement, focus));
}

TEST(Abilities, DeadPlayerDoesNotCommitEvenFromGrantedInput) {
    DemoWorldPlay play(WorldMode::mini);
    constexpr AbilityId id{21};
    const auto player = play.player_handle();
    ASSERT_TRUE(wait_for_world(play));
    ASSERT_TRUE(play.register_ability({id}));
    ASSERT_TRUE(play.grant_ability(player, id));
    ASSERT_TRUE(play.change_entity_health(player, -play.health()));
    play.tick({}, {}, {}, {}, WorldInteractionFallback::none, AbilityRequest{player, id});
    for (const auto &fact : play.last_tick_facts())
        EXPECT_FALSE(std::holds_alternative<AbilityCommitted>(fact));
    EXPECT_TRUE(play.player_dead());
    EXPECT_FALSE(play.ability_status(player, id));
}

TEST(HitAbsorption, ConsumesOnlyOneIncomingDamageHitAndLeavesDamageFactsAccurate) {
    EntityRegistry registry;
    const auto attacker = registry.spawn({});
    const auto target = registry.spawn({});
    ASSERT_TRUE(registry.attachHealth(target, {0.F, 100.F, 90.F}));
    ASSERT_TRUE(registry.attachAttribute(target, Attribute::wet, {0.F, 2.F, 0.F}));
    EXPECT_FALSE(registry.grant_hit_absorb(attacker, 10));
    EXPECT_FALSE(registry.grant_hit_absorb(target, 0));
    ASSERT_TRUE(registry.grant_hit_absorb(target, 9));
    EXPECT_FALSE(registry.grant_hit_absorb(target, 9));
    EXPECT_FALSE(registry.applyHit({}, target, Attribute::health, -10.F));
    EXPECT_FALSE(registry.applyHit(target, target, Attribute::health, -10.F));
    EXPECT_TRUE(registry.applyHit(attacker, target, Attribute::wet, 1.F));
    EXPECT_TRUE(registry.applyHit(attacker, target, Attribute::health, 5.F));
    registry.changeHealth(target, -3.F); // Environmental damage is not a hit.
    EXPECT_EQ(registry.hit_absorb_remaining(target), 9U);
    EXPECT_EQ(registry.health(target), 92.F);
    std::vector<GameplayFact> facts;
    registry.drainFacts(facts);
    EXPECT_TRUE(registry.applyHit(attacker, target, Attribute::health, -10.F, {{10000}}));
    registry.drainFacts(facts);
    ASSERT_EQ(facts.size(), 1U);
    const auto *blocked = std::get_if<HitAbsorbed>(&facts.front());
    ASSERT_TRUE(blocked);
    EXPECT_EQ(blocked->actor, attacker);
    EXPECT_EQ(blocked->target, target);
    EXPECT_EQ(registry.health(target), 92.F);
    EXPECT_EQ(registry.hit_absorb_remaining(target), 0U);

    EXPECT_TRUE(registry.applyHit(attacker, target, Attribute::health, -10.F, {{10000}}));
    registry.drainFacts(facts);
    ASSERT_EQ(facts.size(), 2U);
    const auto *hit = std::get_if<EntityHitConfirmed>(&facts.back());
    ASSERT_TRUE(hit);
    EXPECT_EQ(hit->proc, HitProc::critical);
    EXPECT_EQ(hit->appliedDelta, -15.F);
    EXPECT_EQ(registry.health(target), 77.F);
}

TEST(HitAbsorption, ExpiryAndSlotReuseDoNotProtectLaterHits) {
    EntityRegistry registry;
    const auto attacker = registry.spawn({});
    const auto target = registry.spawn({});
    ASSERT_TRUE(registry.attachHealth(target, {0.F, 30.F, 30.F}));
    ASSERT_TRUE(registry.grant_hit_absorb(target, 3));
    registry.advanceEffects(2);
    EXPECT_EQ(registry.hit_absorb_remaining(target), 1U);
    registry.advanceEffects(3);
    EXPECT_EQ(registry.hit_absorb_remaining(target), 0U);
    EXPECT_TRUE(registry.applyHit(attacker, target, Attribute::health, -10.F));
    EXPECT_EQ(registry.health(target), 20.F);
    ASSERT_TRUE(registry.grant_hit_absorb(target, 3));
    registry.clearEffects(target);
    EXPECT_EQ(registry.hit_absorb_remaining(target), 0U);

    ASSERT_TRUE(registry.grant_hit_absorb(target, 3));
    ASSERT_TRUE(registry.destroy(target));
    const auto next = registry.spawn({});
    EXPECT_EQ(next.index, target.index);
    EXPECT_NE(next.generation, target.generation);
    ASSERT_TRUE(registry.attachHealth(next, {0.F, 30.F, 30.F}));
    EXPECT_EQ(registry.hit_absorb_remaining(next), 0U);
    EXPECT_TRUE(registry.applyHit(attacker, next, Attribute::health, -10.F));
    EXPECT_EQ(registry.health(next), 20.F);
}

TEST(HitAbsorption, BlockedAttackDoesNotAdvanceTheCriticalRoll) {
    const auto exercise = [](bool block) {
        EntityRegistry registry(4, 577);
        const auto attacker = registry.spawn({});
        const auto target = registry.spawn({});
        EXPECT_TRUE(registry.attachHealth(target, {0.F, 1000.F, 1000.F}));
        std::vector<GameplayFact> facts;
        constexpr HitProcs chance{{5000}};
        if (block) {
            EXPECT_TRUE(registry.grant_hit_absorb(target, 1));
            EXPECT_TRUE(registry.applyHit(attacker, target, Attribute::health, -1.F, chance));
        }
        std::vector<HitProc> rolls;
        for (int i = 0; i < 24; ++i) {
            EXPECT_TRUE(registry.applyHit(attacker, target, Attribute::health, -1.F, chance));
            registry.drainFacts(facts);
            rolls.push_back(std::get<EntityHitConfirmed>(facts.back()).proc);
        }
        return rolls;
    };
    EXPECT_EQ(exercise(true), exercise(false));
}

} // namespace
