#include "games/bittitan/pilot_coop.hpp"
#include "games/shared/identity/discord_oauth.hpp"

#include <gtest/gtest.h>

namespace {

using namespace birch::net;
using namespace birch::identity;
using namespace bittitan;

TEST(BitTitanCoopPackageD, SixtyHzTwoPilotsCoverMenuReconnectAndDefenderDefeat) {
    BitTitanPilotCoopMatch match(/*defenderMaxHp=*/56.F);

    GuestIdentityProvider idA("PilotA", 1);
    GuestIdentityProvider idB("PilotB", 2);
    const auto inv = match.issue_match_invite(2);

    // Pilot A spawns directly behind cover (x=0, z=0); Pilot B spawns on clear flank (x=5, z=0).
    const auto admA = match.join_pilot(inv.token, *idA.current_identity(), {0.F, 0.F, 0.F});
    const auto admB = match.join_pilot(inv.token, *idB.current_identity(), {5.F, 0.F, 0.F});
    ASSERT_EQ(admA.status, AdmitStatus::admitted);
    ASSERT_EQ(admB.status, AdmitStatus::admitted);

    const auto sidA = admA.grant->session;
    const auto sidB = admB.grant->session;
    auto genA = admA.grant->controlGeneration;
    auto genB = admB.grant->controlGeneration;
    const auto visit = admA.grant->visit;

    // Helper: advance 2 host ticks = 1 BitTitan 60 Hz simulation step.
    const auto step60Hz = [&] {
        auto r0 = match.step_host_tick();
        auto r1 = match.step_host_tick();
        r0.insert(r0.end(), r1.begin(), r1.end());
        return r0;
    };

    // 1. Pilot A opens menu -> host does NOT pause; Pilot B moves independently!
    ASSERT_EQ(match.scheduler()
                  .submit(sidA, {static_cast<std::uint16_t>(PilotCommand::move_input), CommandRequestId{1}, genA,
                                 visit, encode_pilot_move({1.F, 0.F, 0.F, 0.F, /*menuOpen=*/true})})
                  .status,
              AdmissionStatus::admitted);
    ASSERT_EQ(match.scheduler()
                  .submit(sidB, {static_cast<std::uint16_t>(PilotCommand::move_input), CommandRequestId{1}, genB,
                                 visit, encode_pilot_move({1.F, 0.F, 0.F, 0.F, /*menuOpen=*/false})})
                  .status,
              AdmissionStatus::admitted);
    (void)step60Hz();
    const auto pubMoved = match.project_public();
    ASSERT_EQ(pubMoved.pilots.size(), 2U);
    EXPECT_FLOAT_EQ(pubMoved.pilots[0].position.z, 0.F); // Menu open -> no movement.
    EXPECT_LT(pubMoved.pilots[1].position.z, 0.F);       // Pilot B moved forward!

    // Rejected shot while menu is open consumes 0 rounds and 0 recoil.
    ASSERT_EQ(match.scheduler()
                  .submit(sidA, {static_cast<std::uint16_t>(PilotCommand::fire_ar), CommandRequestId{2}, genA,
                                 visit, encode_pilot_fire({0.F, 0.F, -1.F})})
                  .status,
              AdmissionStatus::admitted);
    const auto rejMenu = step60Hz();
    ASSERT_EQ(rejMenu.size(), 1U);
    EXPECT_EQ(rejMenu[0].status, CommandStatus::rejected_actor_ineligible);
    EXPECT_EQ(match.project_private(sidA)->ammo, kPilotArMagSize);
    EXPECT_FLOAT_EQ(match.project_private(sidA)->recoilPitch, 0.F);

    // 2. Pilot A closes menu and shoots straight into cover -> consumes 1 round, 0 defender damage!
    ASSERT_EQ(match.scheduler()
                  .submit(sidA, {static_cast<std::uint16_t>(PilotCommand::move_input), CommandRequestId{3}, genA,
                                 visit, encode_pilot_move({0.F, 0.F, 0.F, 0.F, false})})
                  .status,
              AdmissionStatus::admitted);
    ASSERT_EQ(match.scheduler()
                  .submit(sidA, {static_cast<std::uint16_t>(PilotCommand::fire_ar), CommandRequestId{4}, genA,
                                 visit, encode_pilot_fire({0.F, 0.F, -1.F})})
                  .status,
              AdmissionStatus::admitted);
    const auto coverRes = step60Hz();
    ASSERT_EQ(coverRes.size(), 2U);
    EXPECT_EQ(coverRes[1].status, CommandStatus::committed);
    EXPECT_EQ(coverRes[1].detail, "hit_cover");
    EXPECT_EQ(match.project_private(sidA)->ammo, kPilotArMagSize - 1);
    EXPECT_FLOAT_EQ(match.project_public().defenderHp, 56.F);

    // Immediate second shot on cooldown is rejected and consumes 0 rounds!
    ASSERT_EQ(match.scheduler()
                  .submit(sidA, {static_cast<std::uint16_t>(PilotCommand::fire_ar), CommandRequestId{5}, genA,
                                 visit, encode_pilot_fire({0.F, 0.F, -1.F})})
                  .status,
              AdmissionStatus::admitted);
    const auto cdRes = step60Hz();
    ASSERT_EQ(cdRes.size(), 1U);
    EXPECT_EQ(cdRes[0].status, CommandStatus::rejected_actor_ineligible);
    EXPECT_EQ(match.project_private(sidA)->ammo, kPilotArMagSize - 1);

    // 3. Pilot B has clear line of sight from flank (x=5, z~0 -> defender center (0, 1.55, -15)):
    //    aim vector = (-5, 0, -15). Drop reply -> disconnect -> rotating resume -> retry -> applied ONCE!
    const birch::Vec3 aimAtDefender{-5.F, 0.F, -15.F};
    ASSERT_EQ(match.scheduler()
                  .submit(sidB, {static_cast<std::uint16_t>(PilotCommand::fire_ar), CommandRequestId{2}, genB,
                                 visit, encode_pilot_fire(aimAtDefender)})
                  .status,
              AdmissionStatus::admitted);
    const auto shot1 = step60Hz();
    ASSERT_EQ(shot1.size(), 1U);
    EXPECT_EQ(shot1[0].status, CommandStatus::committed);
    EXPECT_EQ(shot1[0].detail, "hit_defender");
    EXPECT_FLOAT_EQ(match.project_public().defenderHp, 42.F);
    EXPECT_EQ(match.project_private(sidB)->ammo, kPilotArMagSize - 1);

    // Pilot B disconnects, reconnects with rotating ResumeProof, retries requestId=2 -> replayed!
    const auto oldGenB = genB;
    ASSERT_TRUE(match.scheduler().mark_disconnected(sidB));
    const auto resumedB = match.scheduler().resume_session(sidB, admB.grant->resumeProof.token);
    ASSERT_EQ(resumedB.status, ResumeStatus::resumed);
    genB = resumedB.grant->controlGeneration;
    // Reconnect NEVER resets defender HP!
    EXPECT_FLOAT_EQ(match.project_public().defenderHp, 42.F);

    const auto retryB = match.scheduler().submit(
        sidB, {static_cast<std::uint16_t>(PilotCommand::fire_ar), CommandRequestId{2}, genB, visit,
               encode_pilot_fire(aimAtDefender)});
    EXPECT_EQ(retryB.status, AdmissionStatus::replayed_receipt);
    ASSERT_TRUE(retryB.immediateReceipt.has_value());
    EXPECT_TRUE(retryB.immediateReceipt->replayed);
    EXPECT_FLOAT_EQ(match.project_public().defenderHp, 42.F);        // Applied ONCE!
    EXPECT_EQ(match.project_private(sidB)->ammo, kPilotArMagSize - 1); // Applied ONCE!

    // Stale control generation from disconnected controller cannot fire!
    const auto staleFire = match.scheduler().submit(
        sidB, {static_cast<std::uint16_t>(PilotCommand::fire_ar), CommandRequestId{3}, oldGenB, visit,
               encode_pilot_fire(aimAtDefender)});
    EXPECT_EQ(staleFire.status, AdmissionStatus::rejected_invalid);
    EXPECT_EQ(match.project_private(sidB)->ammo, kPilotArMagSize - 1);

    // 4. Pilot B fires 3 more shots (respecting 7-tick 60 Hz cooldown) -> defender defeated!
    for (std::uint64_t shotIdx = 0; shotIdx < 3; ++shotIdx) {
        for (int wait = 0; wait < 8; ++wait)
            (void)step60Hz();
        ASSERT_EQ(match.scheduler()
                      .submit(sidB, {static_cast<std::uint16_t>(PilotCommand::fire_ar),
                                     CommandRequestId{10 + shotIdx}, genB, visit,
                                     encode_pilot_fire(aimAtDefender)})
                      .status,
                  AdmissionStatus::admitted);
        (void)step60Hz();
    }
    const auto finalPub = match.project_public();
    EXPECT_FALSE(finalPub.defenderAlive);
    EXPECT_FLOAT_EQ(finalPub.defenderHp, 0.F);
    EXPECT_EQ(match.project_private(sidB)->ammo, kPilotArMagSize - 4);
    EXPECT_EQ(match.project_private(sidA)->ammo, kPilotArMagSize - 1);
}

} // namespace
