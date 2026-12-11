#include "birch/net_authority.hpp"
#include "games/birch_demo/demo_world_play.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <memory>
#include <thread>

namespace {

using namespace birch;
using namespace birch::net;

struct PickupFixture {
    std::unique_ptr<birch_demo::DemoWorldPlay> world;
    std::shared_ptr<const ItemAttributeSchema> schema;
    unsigned pickupFacts{0};
    EntityHandle lastFactActor{};
    EntityHandle lastFactItem{};

    PickupFixture() {
        world = std::make_unique<birch_demo::DemoWorldPlay>(
            birch_demo::WorldMode::mini, nullptr,
            birch_demo::demo_streaming_config(birch_demo::WorldMode::mini));
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(15);
        while (!world->ready() && std::chrono::steady_clock::now() < deadline) {
            world->pump();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        EXPECT_TRUE(world->ready());
        constexpr ItemAttributeId charge{1};
        schema = ItemAttributeSchema::create(
            {ItemAttributeSpec::scalar(charge, "net_test:charge", {0, 10, 10}, 0, true)});

        WorldItemDefinition relic;
        relic.id = "net_test:relic";
        relic.name = "Relic";
        relic.schema = schema;
        relic.action = [](ItemInstanceAttributes &, WorldItemAction) noexcept { return true; };
        relic.pickupHalf = {0.35F, 0.35F, 0.35F};
        EXPECT_TRUE(world->register_world_item(std::move(relic)));

        world->on_world_item_picked_up(
            [this](const EntityRegistry &, const WorldItemPickedUp &ev, GameplayRules::Commands &) {
                ++pickupFacts;
                lastFactActor = ev.actor;
                lastFactItem = ev.item;
            });
    }

    EntityHandle spawn_actor(Vec3 offset) {
        const auto h = world->spawn_mortal_entity(world->position() + offset, {0.F, 100.F, 100.F});
        EXPECT_TRUE(h.has_value());
        return *h;
    }

    EntityHandle spawn_relic(Vec3 offset) {
        const auto h = world->spawn_world_item("net_test:relic", world->position() + offset);
        EXPECT_TRUE(h.has_value());
        return *h;
    }
};

TEST(BirchNetGateA, SinglePlayerAndMultiActorShareExactSamePickupRule) {
    PickupFixture fx;
    const EntityHandle singleItem = fx.spawn_relic({1.5F, 0.5F, 0.0F});

    // Direct single-player pickup through the shared actor-scoped rule.
    EXPECT_EQ(fx.world->take_world_item(fx.world->player_handle(), singleItem),
              WorldItemPickupStatus::committed);
    fx.world->tick({});
    EXPECT_TRUE(fx.world->owns_world_item(singleItem));
    EXPECT_EQ(fx.pickupFacts, 1U);
    EXPECT_EQ(fx.lastFactActor, fx.world->player_handle());
    EXPECT_EQ(fx.lastFactItem, singleItem);

    // Second actor in the exact same WorldPlay executes the exact same rule via AuthoritativeHost.
    AuthoritativeHost host(*fx.world, VisitId{1, 1});
    ASSERT_TRUE(register_birch_pickup_command(host));
    const EntityHandle actorB = fx.spawn_actor({2.0F, 0.0F, 0.0F});
    const auto sessB = host.attach_session(actorB);
    ASSERT_TRUE(sessB.has_value());

    const EntityHandle sharedItem = fx.spawn_relic({2.5F, 0.5F, 0.0F});
    const NetEntityId sharedNetId = host.track_entity(sharedItem);

    const auto adm = host.submit(*sessB, {CommandKind::pickup, CommandRequestId{1}, VisitId{1, 1},
                                          encode_pickup_payload({sharedNetId})});
    EXPECT_EQ(adm.status, AdmissionStatus::admitted);
    const auto receipts = host.step_tick();
    ASSERT_EQ(receipts.size(), 1U);
    EXPECT_EQ(receipts[0].status, CommandStatus::committed);
    EXPECT_EQ(receipts[0].target, sharedNetId);
    EXPECT_EQ(receipts[0].itemId, "net_test:relic");
    EXPECT_TRUE(fx.world->owns_world_item(actorB, sharedItem));
    EXPECT_FALSE(fx.world->owns_world_item(fx.world->player_handle(), sharedItem));
    EXPECT_EQ(fx.pickupFacts, 2U);
    EXPECT_EQ(fx.lastFactActor, actorB);
    EXPECT_EQ(fx.lastFactItem, sharedItem);
}

TEST(BirchNetGateA, SameTickContestedPickupHasSingleWinnerAndRotatingFairness) {
    PickupFixture fx;
    AuthorityConfig cfg;
    cfg.tieBreakSeed = 0;
    AuthoritativeHost host(*fx.world, VisitId{1, 1}, cfg);
    ASSERT_TRUE(register_birch_pickup_command(host));

    const EntityHandle actorA = fx.spawn_actor({0.0F, 0.0F, 0.0F});
    const EntityHandle actorB = fx.spawn_actor({0.5F, 0.0F, 0.0F});
    const auto sessA = host.attach_session(actorA);
    const auto sessB = host.attach_session(actorB);
    ASSERT_TRUE(sessA && sessB);

    unsigned winsA = 0;
    unsigned winsB = 0;
    // Run 6 contested rounds on consecutive ticks so rotating tie-break gives each peer 3 wins.
    for (std::uint64_t round = 1; round <= 6; ++round) {
        const EntityHandle item = fx.spawn_relic({0.25F, 0.5F, 0.0F});
        const NetEntityId netId = host.track_entity(item);
        const auto factsBefore = fx.pickupFacts;

        const auto admA = host.submit(*sessA, {CommandKind::pickup, CommandRequestId{round}, VisitId{1, 1},
                                               encode_pickup_payload({netId})});
        const auto admB = host.submit(*sessB, {CommandKind::pickup, CommandRequestId{round}, VisitId{1, 1},
                                               encode_pickup_payload({netId})});
        EXPECT_EQ(admA.status, AdmissionStatus::admitted);
        EXPECT_EQ(admB.status, AdmissionStatus::admitted);

        const auto receipts = host.step_tick();
        ASSERT_EQ(receipts.size(), 2U);
        unsigned committedCount = 0;
        unsigned alreadyOwnedCount = 0;
        SessionId winner{};
        for (const auto &r : receipts) {
            if (r.status == CommandStatus::committed) {
                ++committedCount;
                winner = r.session;
            } else if (r.status == CommandStatus::rejected_already_owned) {
                ++alreadyOwnedCount;
            }
        }
        EXPECT_EQ(committedCount, 1U);
        EXPECT_EQ(alreadyOwnedCount, 1U);
        EXPECT_EQ(fx.pickupFacts, factsBefore + 1U);

        // Public projection must no longer list the contested item.
        const auto pub = host.project_public();
        for (const auto &wi : pub.worldItems)
            EXPECT_NE(wi.netId, netId);

        // Private projection shows the item ONLY to the winner.
        const auto privA = host.project_private(*sessA);
        const auto privB = host.project_private(*sessB);
        ASSERT_TRUE(privA && privB);
        const auto hasItem = [&](const PrivateActorProjection &p) {
            return std::ranges::any_of(p.ownedItems, [&](const auto &i) { return i.netId == netId; });
        };
        if (winner == *sessA) {
            ++winsA;
            EXPECT_TRUE(hasItem(*privA));
            EXPECT_FALSE(hasItem(*privB));
        } else {
            ++winsB;
            EXPECT_FALSE(hasItem(*privA));
            EXPECT_TRUE(hasItem(*privB));
        }
    }
    EXPECT_EQ(winsA, 3U);
    EXPECT_EQ(winsB, 3U);
}

TEST(BirchNetGateA, StaleTargetAfterDespawnRejectedWithoutMutation) {
    PickupFixture fx;
    AuthoritativeHost host(*fx.world, VisitId{1, 1});
    ASSERT_TRUE(register_birch_pickup_command(host));
    const EntityHandle actorA = fx.spawn_actor({0.0F, 0.0F, 0.0F});
    const auto sessA = host.attach_session(actorA);
    ASSERT_TRUE(sessA);

    const EntityHandle item = fx.spawn_relic({1.0F, 0.5F, 0.0F});
    const NetEntityId staleNetId = host.track_entity(item);
    ASSERT_TRUE(fx.world->destroy_world_item(item));
    // Spawn a replacement item (which may recycle the local entity slot index).
    const EntityHandle replacement = fx.spawn_relic({1.0F, 0.5F, 0.0F});
    const NetEntityId replacementNetId = host.track_entity(replacement);
    EXPECT_NE(staleNetId, replacementNetId);

    const auto adm = host.submit(*sessA, {CommandKind::pickup, CommandRequestId{1}, VisitId{1, 1},
                                          encode_pickup_payload({staleNetId})});
    EXPECT_EQ(adm.status, AdmissionStatus::admitted);
    const auto receipts = host.step_tick();
    ASSERT_EQ(receipts.size(), 1U);
    EXPECT_EQ(receipts[0].status, CommandStatus::rejected_target_missing);
    EXPECT_EQ(fx.pickupFacts, 0U);
    // Replacement item must remain untouched on the ground.
    EXPECT_FALSE(fx.world->world_item_owner(replacement).has_value());
}

TEST(BirchNetGateA, OutOfRangeRequestRejectedWithoutMutation) {
    PickupFixture fx;
    AuthoritativeHost host(*fx.world, VisitId{1, 1});
    ASSERT_TRUE(register_birch_pickup_command(host));
    const EntityHandle actorA = fx.spawn_actor({0.0F, 0.0F, 0.0F});
    const auto sessA = host.attach_session(actorA);
    ASSERT_TRUE(sessA);

    // 10m away exceeds kWorldInteractionReach (6.0m).
    const EntityHandle farItem = fx.spawn_relic({10.0F, 0.5F, 0.0F});
    const NetEntityId farNetId = host.track_entity(farItem);

    const auto adm = host.submit(*sessA, {CommandKind::pickup, CommandRequestId{1}, VisitId{1, 1},
                                          encode_pickup_payload({farNetId})});
    EXPECT_EQ(adm.status, AdmissionStatus::admitted);
    const auto receipts = host.step_tick();
    ASSERT_EQ(receipts.size(), 1U);
    EXPECT_EQ(receipts[0].status, CommandStatus::rejected_out_of_range);
    EXPECT_EQ(fx.pickupFacts, 0U);
    EXPECT_FALSE(fx.world->world_item_owner(farItem).has_value());
}

TEST(BirchNetGateA, WrongVisitRejectedWhileAlreadyCommittedRetryStillReplays) {
    PickupFixture fx;
    AuthoritativeHost host(*fx.world, VisitId{1, 1});
    ASSERT_TRUE(register_birch_pickup_command(host));
    const EntityHandle actorA = fx.spawn_actor({0.0F, 0.0F, 0.0F});
    const auto sessA = host.attach_session(actorA, VisitId{1, 1});
    ASSERT_TRUE(sessA);

    const EntityHandle item = fx.spawn_relic({1.0F, 0.5F, 0.0F});
    const NetEntityId netId = host.track_entity(item);

    // 1. Wrong visit on a fresh command is rejected without mutation.
    const auto badAdm = host.submit(*sessA, {CommandKind::pickup, CommandRequestId{1}, VisitId{1, 99},
                                             encode_pickup_payload({netId})});
    EXPECT_EQ(badAdm.status, AdmissionStatus::admitted);
    auto receipts = host.step_tick();
    ASSERT_EQ(receipts.size(), 1U);
    EXPECT_EQ(receipts[0].status, CommandStatus::rejected_wrong_visit);
    EXPECT_EQ(fx.pickupFacts, 0U);

    // 2. Valid visit commits once.
    const auto okAdm = host.submit(*sessA, {CommandKind::pickup, CommandRequestId{2}, VisitId{1, 1},
                                            encode_pickup_payload({netId})});
    EXPECT_EQ(okAdm.status, AdmissionStatus::admitted);
    receipts = host.step_tick();
    ASSERT_EQ(receipts.size(), 1U);
    EXPECT_EQ(receipts[0].status, CommandStatus::committed);
    EXPECT_EQ(fx.pickupFacts, 1U);

    // 3. Transition host + session to a new visit incarnation; retrying requestId=2 still replays
    //    its original committed receipt without mutating or re-executing in the new visit.
    host.set_visit(VisitId{1, 2});
    ASSERT_TRUE(host.set_session_visit(*sessA, VisitId{1, 2}));
    const auto replayAdm = host.submit(*sessA, {CommandKind::pickup, CommandRequestId{2}, VisitId{1, 1},
                                                encode_pickup_payload({netId})});
    EXPECT_EQ(replayAdm.status, AdmissionStatus::replayed_receipt);
    ASSERT_TRUE(replayAdm.immediateReceipt.has_value());
    EXPECT_TRUE(replayAdm.immediateReceipt->replayed);
    EXPECT_EQ(replayAdm.immediateReceipt->status, CommandStatus::committed);
    EXPECT_EQ(fx.pickupFacts, 1U);
}

TEST(BirchNetGateA, LostAckRetryReplaysOriginalReceiptAndRejectsPayloadMismatch) {
    PickupFixture fx;
    AuthoritativeHost host(*fx.world, VisitId{1, 1});
    ASSERT_TRUE(register_birch_pickup_command(host));
    const EntityHandle actorA = fx.spawn_actor({0.0F, 0.0F, 0.0F});
    const auto sessA = host.attach_session(actorA);
    ASSERT_TRUE(sessA);

    const EntityHandle item1 = fx.spawn_relic({1.0F, 0.5F, 0.0F});
    const EntityHandle item2 = fx.spawn_relic({1.5F, 0.5F, 0.0F});
    const NetEntityId netId1 = host.track_entity(item1);
    const NetEntityId netId2 = host.track_entity(item2);

    ASSERT_EQ(host.submit(*sessA, {CommandKind::pickup, CommandRequestId{10}, VisitId{1, 1},
                                   encode_pickup_payload({netId1})})
                  .status,
              AdmissionStatus::admitted);
    const auto receipts = host.step_tick();
    ASSERT_EQ(receipts.size(), 1U);
    EXPECT_EQ(receipts[0].status, CommandStatus::committed);
    EXPECT_EQ(fx.pickupFacts, 1U);

    // Simulated lost reply: client retries requestId=10 with exact same payload.
    const auto retry = host.submit(*sessA, {CommandKind::pickup, CommandRequestId{10}, VisitId{1, 1},
                                            encode_pickup_payload({netId1})});
    EXPECT_EQ(retry.status, AdmissionStatus::replayed_receipt);
    ASSERT_TRUE(retry.immediateReceipt.has_value());
    EXPECT_TRUE(retry.immediateReceipt->replayed);
    EXPECT_EQ(retry.immediateReceipt->status, CommandStatus::committed);
    EXPECT_EQ(retry.immediateReceipt->target, netId1);
    EXPECT_EQ(fx.pickupFacts, 1U); // Never double-applied.

    // Reusing requestId=10 with a DIFFERENT payload is rejected as mismatch.
    const auto mismatch = host.submit(*sessA, {CommandKind::pickup, CommandRequestId{10}, VisitId{1, 1},
                                               encode_pickup_payload({netId2})});
    EXPECT_EQ(mismatch.status, AdmissionStatus::rejected_payload_mismatch);
    ASSERT_TRUE(mismatch.immediateReceipt.has_value());
    EXPECT_EQ(mismatch.immediateReceipt->status, CommandStatus::rejected_payload_mismatch);
    EXPECT_FALSE(fx.world->world_item_owner(item2).has_value());
}

TEST(BirchNetGateA, ExpiredReceiptReturnsExplicitResyncWithoutReExecuting) {
    PickupFixture fx;
    AuthorityConfig cfg;
    cfg.receiptCachePerPeer = 2; // Tiny cache to test monotonic retirement.
    AuthoritativeHost host(*fx.world, VisitId{1, 1}, cfg);
    ASSERT_TRUE(register_birch_pickup_command(host));
    const EntityHandle actorA = fx.spawn_actor({0.0F, 0.0F, 0.0F});
    const auto sessA = host.attach_session(actorA);
    ASSERT_TRUE(sessA);

    const EntityHandle item1 = fx.spawn_relic({1.0F, 0.5F, 0.0F});
    const EntityHandle item2 = fx.spawn_relic({1.5F, 0.5F, 0.0F});
    const EntityHandle item3 = fx.spawn_relic({2.0F, 0.5F, 0.0F});
    const NetEntityId id1 = host.track_entity(item1);
    const NetEntityId id2 = host.track_entity(item2);
    const NetEntityId id3 = host.track_entity(item3);

    for (const auto &[req, id] :
         std::array{std::pair{1ULL, id1}, std::pair{2ULL, id2}, std::pair{3ULL, id3}}) {
        ASSERT_EQ(host.submit(*sessA, {CommandKind::pickup, CommandRequestId{req}, VisitId{1, 1},
                                       encode_pickup_payload({id})})
                      .status,
                  AdmissionStatus::admitted);
        (void)host.step_tick();
    }
    EXPECT_EQ(fx.pickupFacts, 3U);

    // requestId=1 was evicted (retiredThrough >= 1); re-sending returns expired_resync_required.
    const auto expired = host.submit(*sessA, {CommandKind::pickup, CommandRequestId{1}, VisitId{1, 1},
                                              encode_pickup_payload({id1})});
    EXPECT_EQ(expired.status, AdmissionStatus::expired_resync_required);
    ASSERT_TRUE(expired.immediateReceipt.has_value());
    EXPECT_EQ(expired.immediateReceipt->status, CommandStatus::expired_resync_required);
    EXPECT_EQ(fx.pickupFacts, 3U);
}

TEST(BirchNetGateA, LateJoinReconstructsCurrentStateWithoutReplayingRewards) {
    PickupFixture fx;
    AuthoritativeHost host(*fx.world, VisitId{1, 1});
    ASSERT_TRUE(register_birch_pickup_command(host));
    const EntityHandle actorA = fx.spawn_actor({0.0F, 0.0F, 0.0F});
    const auto sessA = host.attach_session(actorA);
    ASSERT_TRUE(sessA);

    const EntityHandle takenItem = fx.spawn_relic({1.0F, 0.5F, 0.0F});
    const EntityHandle remainingItem = fx.spawn_relic({2.0F, 0.5F, 0.0F});
    const NetEntityId takenId = host.track_entity(takenItem);
    const NetEntityId remainingId = host.track_entity(remainingItem);

    ASSERT_EQ(host.submit(*sessA, {CommandKind::pickup, CommandRequestId{1}, VisitId{1, 1},
                                   encode_pickup_payload({takenId})})
                  .status,
              AdmissionStatus::admitted);
    (void)host.step_tick();
    EXPECT_EQ(fx.pickupFacts, 1U);

    // Late joiner connects AFTER the pickup committed.
    const EntityHandle actorLate = fx.spawn_actor({1.0F, 0.0F, 0.0F});
    const auto sessLate = host.attach_session(actorLate);
    ASSERT_TRUE(sessLate);
    const auto join = host.build_join_snapshot(*sessLate);
    ASSERT_TRUE(join.has_value());

    // Public state has ONLY remainingItem; private state is empty; no reward events replayed.
    ASSERT_EQ(join->publicState.worldItems.size(), 1U);
    EXPECT_EQ(join->publicState.worldItems[0].netId, remainingId);
    EXPECT_TRUE(join->privateState.ownedItems.empty());
    EXPECT_EQ(fx.pickupFacts, 1U);
}

TEST(BirchNetGateA, BoundedQueueEnforcesOverloadAndPerPeerFifo) {
    PickupFixture fx;
    AuthorityConfig cfg;
    cfg.maxQueuedPerPeer = 2;
    cfg.maxCommandsPerTick = 2;
    AuthoritativeHost host(*fx.world, VisitId{1, 1}, cfg);
    ASSERT_TRUE(register_birch_pickup_command(host));
    const EntityHandle actorA = fx.spawn_actor({0.0F, 0.0F, 0.0F});
    const auto sessA = host.attach_session(actorA);
    ASSERT_TRUE(sessA);

    const NetEntityId id1 = host.track_entity(fx.spawn_relic({1.0F, 0.5F, 0.0F}));
    const NetEntityId id2 = host.track_entity(fx.spawn_relic({1.5F, 0.5F, 0.0F}));
    const NetEntityId id3 = host.track_entity(fx.spawn_relic({2.0F, 0.5F, 0.0F}));

    EXPECT_EQ(host.submit(*sessA, {CommandKind::pickup, CommandRequestId{1}, VisitId{1, 1},
                                   encode_pickup_payload({id1})})
                  .status,
              AdmissionStatus::admitted);
    EXPECT_EQ(host.submit(*sessA, {CommandKind::pickup, CommandRequestId{2}, VisitId{1, 1},
                                   encode_pickup_payload({id2})})
                  .status,
              AdmissionStatus::admitted);
    EXPECT_EQ(host.submit(*sessA, {CommandKind::pickup, CommandRequestId{3}, VisitId{1, 1},
                                   encode_pickup_payload({id3})})
                  .status,
              AdmissionStatus::rejected_overload);

    const auto receipts = host.step_tick();
    ASSERT_EQ(receipts.size(), 2U);
    EXPECT_EQ(receipts[0].requestId.value, 1U);
    EXPECT_EQ(receipts[1].requestId.value, 2U);
    EXPECT_EQ(host.metrics().overloadRejections, 1U);
}

} // namespace
