#include "games/dangerous_cavern/coop_session.hpp"
#include "games/shared/identity/discord_oauth.hpp"

#include <gtest/gtest.h>

namespace {

using namespace birch::net;
using namespace birch::identity;
using namespace dangerous_cavern;

// Find a deterministic seed where Room 0 has a guaranteed bonus weapon.
std::uint64_t find_bonus_seed() {
    for (std::uint64_t seed = 1; seed < 256; ++seed) {
        DungeonRewards r(seed);
        r.clear(0);
        r.open(0);
        if (r.chest(0)->weapon.has_value())
            return seed;
    }
    return 1;
}

TEST(CavernCoopPackageC, FullCoopLoopTravelCombatChestReconnectAndReenterPreservesRun) {
    const std::uint64_t bonusSeed = find_bonus_seed();
    CavernCoopSession coop(bonusSeed, /*guardianMaxHp=*/60.F);

    // Modular outside-engine identity (Guest default; Discord optional).
    GuestIdentityProvider guestA("Alice", 1);
    GuestIdentityProvider guestB("Bob", 2);
    const auto invite = coop.issue_party_invite(/*maxUses=*/2);

    // Opaque invite round-trip works identically whether shared manually or via Discord invite adapter.
    const auto opaque = encode_opaque_invite({"127.0.0.1", 49500, invite.token});
    const auto decodedInvite = decode_opaque_invite(opaque);
    ASSERT_TRUE(decodedInvite.has_value());

    const auto admA = coop.join_party(decodedInvite->inviteToken, *guestA.current_identity(), /*bagCap=*/0); // Full bag!
    const auto admB = coop.join_party(decodedInvite->inviteToken, *guestB.current_identity(), /*bagCap=*/4);
    ASSERT_EQ(admA.status, AdmitStatus::admitted);
    ASSERT_EQ(admB.status, AdmitStatus::admitted);

    const auto sidA = admA.grant->session;
    const auto sidB = admB.grant->session;
    auto genA = admA.grant->controlGeneration;
    auto genB = admB.grant->controlGeneration;
    auto visit = admA.grant->visit;

    // 1. Failed destination readiness keeps BOTH players in Birch Brook with original visit.
    coop.set_destination_ready(CoopZone::wrens_shelf, false);
    ASSERT_EQ(coop.scheduler()
                  .submit(sidA, {static_cast<std::uint16_t>(CoopCommand::opt_in_travel), CommandRequestId{1}, genA,
                                 visit, encode_travel_payload(CoopZone::wrens_shelf)})
                  .status,
              AdmissionStatus::admitted);
    ASSERT_EQ(coop.scheduler()
                  .submit(sidB, {static_cast<std::uint16_t>(CoopCommand::opt_in_travel), CommandRequestId{1}, genB,
                                 visit, encode_travel_payload(CoopZone::wrens_shelf)})
                  .status,
              AdmissionStatus::admitted);
    const auto failTravel = coop.step_tick();
    ASSERT_EQ(failTravel.size(), 2U);
    EXPECT_EQ(coop.zone(), CoopZone::birch_brook);
    EXPECT_EQ(coop.scheduler().visit(), visit);

    // 2. Destination ready -> coordinated opt-in party travel succeeds atomically!
    coop.set_destination_ready(CoopZone::wrens_shelf, true);
    ASSERT_EQ(coop.scheduler()
                  .submit(sidA, {static_cast<std::uint16_t>(CoopCommand::opt_in_travel), CommandRequestId{2}, genA,
                                 visit, encode_travel_payload(CoopZone::wrens_shelf)})
                  .status,
              AdmissionStatus::admitted);
    ASSERT_EQ(coop.scheduler()
                  .submit(sidB, {static_cast<std::uint16_t>(CoopCommand::opt_in_travel), CommandRequestId{2}, genB,
                                 visit, encode_travel_payload(CoopZone::wrens_shelf)})
                  .status,
              AdmissionStatus::admitted);
    (void)coop.step_tick();
    EXPECT_EQ(coop.zone(), CoopZone::wrens_shelf);
    const auto oldVisit = visit;
    visit = coop.scheduler().visit();
    EXPECT_NE(visit, oldVisit);

    // Stale-visit command after travel is rejected without mutating guardian!
    ASSERT_EQ(coop.scheduler()
                  .submit(sidA, {static_cast<std::uint16_t>(CoopCommand::attack_guardian), CommandRequestId{3}, genA,
                                 oldVisit, encode_attack_payload(10.F)})
                  .status,
              AdmissionStatus::admitted);
    const auto staleRes = coop.step_tick();
    ASSERT_EQ(staleRes.size(), 1U);
    EXPECT_EQ(staleRes[0].status, CommandStatus::rejected_wrong_visit);
    EXPECT_FLOAT_EQ(coop.project_public().guardianHp, 60.F);

    // 3. Shared combat: Alice deals 35 damage, Bob deals 40 damage (overkill-clamped to 25!).
    ASSERT_EQ(coop.scheduler()
                  .submit(sidA, {static_cast<std::uint16_t>(CoopCommand::attack_guardian), CommandRequestId{4}, genA,
                                 visit, encode_attack_payload(35.F)})
                  .status,
              AdmissionStatus::admitted);
    (void)coop.step_tick();
    ASSERT_EQ(coop.scheduler()
                  .submit(sidB, {static_cast<std::uint16_t>(CoopCommand::attack_guardian), CommandRequestId{3}, genB,
                                 visit, encode_attack_payload(40.F)})
                  .status,
              AdmissionStatus::admitted);
    (void)coop.step_tick();

    const auto pubAfterFight = coop.project_public();
    EXPECT_FALSE(pubAfterFight.guardianAlive);
    EXPECT_TRUE(pubAfterFight.roomClear);
    const auto privA = coop.project_private(sidA);
    const auto privB = coop.project_private(sidB);
    ASSERT_TRUE(privA && privB);
    EXPECT_FLOAT_EQ(privA->xp, 35.F);
    EXPECT_FLOAT_EQ(privB->xp, 25.F); // Overkill-clamped!

    // 4. Contested chest open: both submit open_chest on same tick -> 1 key granted once!
    ASSERT_EQ(coop.scheduler()
                  .submit(sidA, {static_cast<std::uint16_t>(CoopCommand::open_chest), CommandRequestId{5}, genA,
                                 visit, encode_chest_payload(0)})
                  .status,
              AdmissionStatus::admitted);
    ASSERT_EQ(coop.scheduler()
                  .submit(sidB, {static_cast<std::uint16_t>(CoopCommand::open_chest), CommandRequestId{4}, genB,
                                 visit, encode_chest_payload(0)})
                  .status,
              AdmissionStatus::admitted);
    const auto openReceipts = coop.step_tick();
    ASSERT_EQ(openReceipts.size(), 2U);
    EXPECT_EQ(coop.project_public().partyKeys, 1U);
    EXPECT_TRUE(coop.project_public().chestOpened);
    EXPECT_FALSE(coop.project_public().chestClaimed);
    EXPECT_TRUE(coop.project_public().visibleBonusWeapon.has_value());

    // Alice's bag is FULL (cap 0): claim fails cleanly WITHOUT consuming the bonus!
    ASSERT_EQ(coop.scheduler()
                  .submit(sidA, {static_cast<std::uint16_t>(CoopCommand::claim_chest_bonus), CommandRequestId{6}, genA,
                                 visit, encode_chest_payload(0)})
                  .status,
              AdmissionStatus::admitted);
    const auto fullBagRes = coop.step_tick();
    ASSERT_EQ(fullBagRes.size(), 1U);
    EXPECT_EQ(fullBagRes[0].status, CommandStatus::rejected_actor_ineligible);
    EXPECT_EQ(fullBagRes[0].detail, "bag_full");
    EXPECT_FALSE(coop.project_public().chestClaimed);
    EXPECT_EQ(coop.project_public().partyKeys, 1U);

    // Bob claims the bonus; simulate lost reply + Bob disconnect + rotating resume + retry!
    ASSERT_EQ(coop.scheduler()
                  .submit(sidB, {static_cast<std::uint16_t>(CoopCommand::claim_chest_bonus), CommandRequestId{5}, genB,
                                 visit, encode_chest_payload(0)})
                  .status,
              AdmissionStatus::admitted);
    const auto claimRes = coop.step_tick();
    ASSERT_EQ(claimRes.size(), 1U);
    EXPECT_EQ(claimRes[0].status, CommandStatus::committed);
    EXPECT_TRUE(coop.project_public().chestClaimed);

    // Zero private bag leakage: Alice's private bag is empty; Bob has exactly 1 weapon.
    EXPECT_TRUE(coop.project_private(sidA)->bagItems.empty());
    ASSERT_EQ(coop.project_private(sidB)->bagItems.size(), 1U);

    // Bob disconnects, reconnects with rotating ResumeProof, retries requestId=5 -> replayed!
    ASSERT_TRUE(coop.scheduler().mark_disconnected(sidB));
    const auto resumedB = coop.scheduler().resume_session(sidB, admB.grant->resumeProof.token);
    ASSERT_EQ(resumedB.status, ResumeStatus::resumed);
    genB = resumedB.grant->controlGeneration;
    const auto replayClaim = coop.scheduler().submit(
        sidB, {static_cast<std::uint16_t>(CoopCommand::claim_chest_bonus), CommandRequestId{5}, genB, visit,
               encode_chest_payload(0)});
    EXPECT_EQ(replayClaim.status, AdmissionStatus::replayed_receipt);
    ASSERT_TRUE(replayClaim.immediateReceipt.has_value());
    EXPECT_TRUE(replayClaim.immediateReceipt->replayed);
    EXPECT_EQ(replayClaim.immediateReceipt->status, CommandStatus::committed);
    EXPECT_EQ(coop.project_private(sidB)->bagItems.size(), 1U); // No duplicate weapon!

    // 5. Return to Birch Brook and re-enter Wren's Shelf -> live run state preserved (no reset!).
    for (const CoopZone targetZone : {CoopZone::birch_brook, CoopZone::wrens_shelf}) {
        static std::uint64_t nextReqA = 10, nextReqB = 10;
        ASSERT_EQ(coop.scheduler()
                      .submit(sidA, {static_cast<std::uint16_t>(CoopCommand::opt_in_travel),
                                     CommandRequestId{nextReqA++}, genA, visit, encode_travel_payload(targetZone)})
                      .status,
                  AdmissionStatus::admitted);
        ASSERT_EQ(coop.scheduler()
                      .submit(sidB, {static_cast<std::uint16_t>(CoopCommand::opt_in_travel),
                                     CommandRequestId{nextReqB++}, genB, visit, encode_travel_payload(targetZone)})
                      .status,
                  AdmissionStatus::admitted);
        (void)coop.step_tick();
        visit = coop.scheduler().visit();
        EXPECT_EQ(coop.zone(), targetZone);
    }
    const auto pubReentered = coop.project_public();
    EXPECT_FALSE(pubReentered.guardianAlive);
    EXPECT_TRUE(pubReentered.roomClear);
    EXPECT_TRUE(pubReentered.chestOpened);
    EXPECT_TRUE(pubReentered.chestClaimed);
    EXPECT_EQ(pubReentered.partyKeys, 1U);
}

} // namespace
