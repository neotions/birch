#include "birch/net_session.hpp"

#include <gtest/gtest.h>
#include <set>

namespace {

using namespace birch;
using namespace birch::net;

struct SimpleActionPayload {
    std::uint64_t target{};
};

std::vector<std::byte> encode_simple(SimpleActionPayload p) {
    return encode_pickup_payload({NetEntityId{p.target}});
}

std::optional<SimpleActionPayload> decode_simple(std::span<const std::byte> b) {
    const auto parsed = decode_pickup_payload(b);
    return parsed ? std::optional{SimpleActionPayload{parsed->target.value}} : std::nullopt;
}

TEST(BirchNetPackageB, IndependentRoomsIssueDistinctInvitesAndResumeProofs) {
    std::set<std::uint64_t> issued;
    for (unsigned room = 1; room <= 2; ++room) {
        SessionScheduler scheduler(VisitId{1, room});
        const auto invite = scheduler.issue_invite(1, 120 * 15);
        ASSERT_NE(invite.token, 0U);
        ASSERT_TRUE(issued.insert(invite.token).second);
        const auto joined = scheduler.admit_guest(invite.token, "Pilot", 1);
        ASSERT_TRUE(joined.grant);
        const auto proof = joined.grant->resumeProof.token;
        ASSERT_NE(proof, 0U);
        ASSERT_TRUE(issued.insert(proof).second);
        ASSERT_TRUE(scheduler.mark_disconnected(joined.grant->session, 600));
        const auto resumed = scheduler.resume_session(joined.grant->session, proof);
        ASSERT_TRUE(resumed.grant);
        ASSERT_NE(resumed.grant->resumeProof.token, 0U);
        ASSERT_TRUE(issued.insert(resumed.grant->resumeProof.token).second);
    }
}

TEST(BirchNetPackageB, GuestInviteEnforcesValidityUsesAndExpiry) {
    SessionScheduler sched(VisitId{1, 1});
    const auto inv = sched.issue_invite(/*maxUses=*/1, /*ttlTicks=*/5);

    // Invalid token rejected.
    EXPECT_EQ(sched.admit_guest(inv.token ^ 0xFFU, "Rogue", 100).status, AdmitStatus::rejected_invalid_invite);

    // First valid admission succeeds and issues a separate resume proof.
    const auto ok = sched.admit_guest(inv.token, "Alice", 101);
    ASSERT_EQ(ok.status, AdmitStatus::admitted);
    ASSERT_TRUE(ok.grant.has_value());
    EXPECT_EQ(ok.grant->actorId, 101U);
    EXPECT_EQ(ok.grant->controlGeneration, 1U);
    EXPECT_NE(ok.grant->resumeProof.token, 0U);
    EXPECT_NE(ok.grant->resumeProof.token, inv.token);

    // Second use of a 1-use invite is rejected.
    EXPECT_EQ(sched.admit_guest(inv.token, "Bob", 102).status, AdmitStatus::rejected_invite_exhausted);

    // Expired invite is rejected.
    const auto expiring = sched.issue_invite(2, 2);
    for (int i = 0; i < 4; ++i)
        (void)sched.step_host_tick();
    EXPECT_EQ(sched.admit_guest(expiring.token, "Late", 103).status, AdmitStatus::rejected_expired_invite);
}

TEST(BirchNetPackageB, ReclaimsExpiredInvitesAndDetachedSessionsAcrossThousandsOfJoins) {
    SessionScheduler scheduler(VisitId{1, 1});
    const auto initial = scheduler.issue_invite();
    const auto first = scheduler.admit_guest(initial.token, "Scout", 1);
    ASSERT_TRUE(first.grant);
    ASSERT_TRUE(scheduler.detach_permanent(first.grant->session));
    const auto unredeemed = scheduler.issue_invite(1, 0);
    for (unsigned i = 0; i < 4100; ++i) {
        const auto invite = scheduler.issue_invite(1, 1);
        const auto admitted = scheduler.admit_guest(invite.token, "Scout", 2 + i);
        ASSERT_TRUE(admitted.grant) << i;
        ASSERT_TRUE(scheduler.mark_disconnected(admitted.grant->session, 0));
        (void)scheduler.step_host_tick();
        (void)scheduler.step_host_tick();
        ASSERT_EQ(scheduler.session_lifecycle(admitted.grant->session), SessionLifecycle::detached);
    }
    EXPECT_EQ(scheduler.admit_guest(initial.token, "Stale", 100).status, AdmitStatus::rejected_invalid_invite);
    EXPECT_EQ(scheduler.admit_guest(unredeemed.token, "Stale", 100).status, AdmitStatus::rejected_invalid_invite);
    EXPECT_FALSE(scheduler.session_lifecycle(first.grant->session));
    EXPECT_TRUE(scheduler.admit_guest(scheduler.issue_invite().token, "Returning", 10000).grant);
}

TEST(BirchNetPackageB, RotatingResumeRejectsTakeoverPreservesReceiptsAndBlocksStaleController) {
    SessionScheduler sched(VisitId{1, 1});
    unsigned mutations = 0;
    ASSERT_TRUE(sched.register_command<SimpleActionPayload>(
        1, ProjectionAudience::public_world, decode_simple,
        [&](const GameCommandContext &, const SimpleActionPayload &p) -> GameCommandOutcome {
            ++mutations;
            return {CommandStatus::committed, p.target, "ok", ProjectionAudience::public_world};
        }));

    const auto inv = sched.issue_invite(1, 100);
    const auto adm = sched.admit_guest(inv.token, "Alice", 501);
    ASSERT_EQ(adm.status, AdmitStatus::admitted);
    const auto sid = adm.grant->session;
    const auto gen1 = adm.grant->controlGeneration;
    const auto resume1 = adm.grant->resumeProof.token;

    // Commit requestId=1 while connected; simulate reply lost before disconnect.
    ASSERT_EQ(sched.submit(sid, {1, CommandRequestId{1}, gen1, VisitId{1, 1}, encode_simple({77})}).status,
              AdmissionStatus::admitted);
    const auto r1 = sched.step_host_tick();
    ASSERT_EQ(r1.size(), 1U);
    EXPECT_EQ(r1[0].status, CommandStatus::committed);
    EXPECT_EQ(mutations, 1U);

    // Disconnect with bounded grace period.
    ASSERT_TRUE(sched.mark_disconnected(sid, 20));
    EXPECT_EQ(sched.session_lifecycle(sid), SessionLifecycle::disconnected_grace);

    // Unauthorized second controller cannot take over without the rotating resume proof.
    EXPECT_EQ(sched.resume_session(sid, resume1 ^ 1U).status, ResumeStatus::rejected_unauthorized);

    // Authorized resume succeeds, increments controlGeneration, rotates resume proof, bumps snapshotRevision.
    const auto revBefore = sched.snapshot_revision();
    const auto res = sched.resume_session(sid, resume1);
    ASSERT_EQ(res.status, ResumeStatus::resumed);
    ASSERT_TRUE(res.grant.has_value());
    EXPECT_EQ(res.grant->controlGeneration, gen1 + 1);
    EXPECT_NE(res.grant->resumeProof.token, resume1);
    EXPECT_GT(res.grant->snapshotRevision, revBefore);

    // Reusing old rotated resume token fails.
    EXPECT_EQ(sched.resume_session(sid, resume1).status, ResumeStatus::rejected_unauthorized);

    // Retrying requestId=1 after reconnect replays original committed receipt WITHOUT re-executing!
    const auto replay = sched.submit(sid, {1, CommandRequestId{1}, res.grant->controlGeneration,
                                           VisitId{1, 1}, encode_simple({77})});
    EXPECT_EQ(replay.status, AdmissionStatus::replayed_receipt);
    ASSERT_TRUE(replay.immediateReceipt.has_value());
    EXPECT_TRUE(replay.immediateReceipt->replayed);
    EXPECT_EQ(replay.immediateReceipt->status, CommandStatus::committed);
    EXPECT_EQ(mutations, 1U);

    // Old controller (stale controlGeneration=1) attempting a NEW command is rejected!
    const auto stale = sched.submit(sid, {1, CommandRequestId{2}, gen1, VisitId{1, 1}, encode_simple({88})});
    EXPECT_EQ(stale.status, AdmissionStatus::rejected_invalid);
    ASSERT_TRUE(stale.immediateReceipt.has_value());
    EXPECT_EQ(stale.immediateReceipt->detail, "stale_control_generation");
    EXPECT_EQ(mutations, 1U);

    // Disconnect and let grace expire -> permanent detach; resume rejected.
    ASSERT_TRUE(sched.mark_disconnected(sid, 2));
    for (int i = 0; i < 4; ++i)
        (void)sched.step_host_tick();
    EXPECT_EQ(sched.session_lifecycle(sid), SessionLifecycle::detached);
    EXPECT_EQ(sched.resume_session(sid, res.grant->resumeProof.token).status,
              ResumeStatus::rejected_permanently_detached);
}

TEST(BirchNetPackageB, IndependentVisitsAcceptEachCurrentInstance) {
    SchedulerConfig cfg;
    cfg.independentVisits = true;
    SessionScheduler scheduler({1, 1}, cfg);
    const auto invite = scheduler.issue_invite(2);
    const auto a = scheduler.admit_guest(invite.token, "A", 1).grant;
    const auto b = scheduler.admit_guest(invite.token, "B", 2).grant;
    ASSERT_TRUE(a);
    ASSERT_TRUE(b);
    ASSERT_TRUE(scheduler.set_session_visit(b->session, {2, 2}));
    unsigned actions{};
    ASSERT_TRUE(scheduler.register_command<SimpleActionPayload>(
        1, ProjectionAudience::owner_private, decode_simple,
        [&](const GameCommandContext &, const SimpleActionPayload &) -> GameCommandOutcome {
            ++actions;
            return {CommandStatus::committed};
        }));
    auto queue = [&](const ControlGrant &grant, std::uint64_t request, VisitId visit) {
        return scheduler.submit(grant.session, {1, CommandRequestId{request},
            grant.controlGeneration, visit, encode_simple({77})});
    };
    EXPECT_EQ(queue(*a, 1, a->visit).status, AdmissionStatus::admitted);
    EXPECT_EQ(queue(*b, 1, {2, 2}).status, AdmissionStatus::admitted);
    EXPECT_EQ(scheduler.step_host_tick().size(), 2U);
    EXPECT_EQ(actions, 2U);

    EXPECT_EQ(queue(*b, 2, {2, 2}).status, AdmissionStatus::admitted);
    ASSERT_TRUE(scheduler.set_session_visit(b->session, {1, 3}));
    const auto rejected = scheduler.step_host_tick();
    ASSERT_EQ(rejected.size(), 1U);
    EXPECT_EQ(rejected.front().status, CommandStatus::rejected_wrong_visit);
    EXPECT_EQ(actions, 2U);
}

TEST(BirchNetPackageB, SixtyHzGameOwnedSimulationAdvancesOncePerTwoHostTicks) {
    SchedulerConfig cfg;
    cfg.tickDivisor = 2; // 60 Hz game loop driven from a 120 Hz host scheduler.
    SessionScheduler sched(VisitId{2, 1}, cfg);

    const auto inv = sched.issue_invite(2, 100);
    ASSERT_EQ(sched.admit_guest(inv.token, "PilotA", 1).status, AdmitStatus::admitted);
    ASSERT_EQ(sched.admit_guest(inv.token, "PilotB", 2).status, AdmitStatus::admitted);

    unsigned simSteps = 0;
    for (int hostStep = 0; hostStep < 20; ++hostStep)
        (void)sched.step_host_tick([&](GrowthTick) { ++simSteps; });

    // 20 host ticks at divisor 2 -> exactly 10 simulation steps (NOT 20 or 20*2 peers).
    EXPECT_EQ(simSteps, 10U);
    EXPECT_EQ(sched.simulation_tick(), 10U);
}

} // namespace
