#include "../engine/src/net_lobby_protocol.hpp"
#include "birch/net_lobby.hpp"
#include "birch/net_loopback.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <thread>

namespace {
using namespace birch::net;
using namespace std::chrono_literals;
constexpr auto ok = LobbyError::none;

// Each step drives the production nonblocking TCP path. Bound wall time even
// when exercising deliberately missing replies or invalid credentials.
template <class Step, class Done> bool until(Step step, Done done) {
    const auto deadline = LobbyClient::Clock::now() + 3s;
    while (!done()) {
        if (LobbyClient::Clock::now() >= deadline || !step())
            return false;
        std::this_thread::sleep_for(1ms);
    }
    return true;
}

class LobbyTest : public testing::Test {
  protected:
    LobbyHost host;
    LobbyClient a, b;

    bool pump() {
        return host.pump() == ok && a.poll() == ok && b.poll() == ok;
    }

    template <class Done> bool wait(Done done) {
        return until([&] { return pump(); }, done);
    }

    bool agree() const {
        return a.snapshot() == host.snapshot() && b.snapshot() == host.snapshot();
    }

    bool pair(LobbyConfig config = {}) {
        if (host.create(config) != ok)
            return false;
        const auto invite = host.issue_invite();
        return a.join(invite, "Alice") == ok && b.join(invite, "Bob") == ok &&
               wait([&] { return agree() && host.snapshot().members.size() == 2; });
    }

    bool ready() {
        return a.set_ready(true) == ok && b.set_ready(true) == ok &&
               wait([&] { return agree() && host.snapshot().can_start(); });
    }

    LobbyError join_error(const LobbyInvite &invite) {
        LobbyClient extra;
        auto result = extra.join(invite, "Guest");
        if (!until(
                [&] {
                    if (!pump())
                        return false;
                    result = extra.poll();
                    return true;
                },
                [&] { return result != ok || extra.state() == LobbyClientState::joined; }))
            return LobbyError::timeout;
        return result;
    }
};

TEST_F(LobbyTest, OptInAdmissionAfterStartRetainsInitialRoster) {
    ASSERT_TRUE(pair({.capacity=3,.joinInProgress=true}));
    ASSERT_TRUE(ready());
    ASSERT_EQ(host.start(),ok);
    ASSERT_TRUE(wait([&]{return host.snapshot().start && agree();}));
    const auto start=*host.snapshot().start;
    LobbyClient late;
    ASSERT_EQ(late.join(host.issue_invite(1),"Casey"),ok);
    ASSERT_TRUE(until([&]{return pump() && late.poll()==ok;},
                     [&]{return agree() && host.snapshot().members.size()==3 &&
                         late.snapshot()==host.snapshot();}));
    EXPECT_EQ(late.snapshot().start,start);
    EXPECT_FALSE(host.snapshot().accepts_member());
}

TEST_F(LobbyTest, StartIsExplicitAndFreezesOneAuthoritativeRoster) {
    ASSERT_TRUE(pair());
    const auto late = host.issue_invite();
    EXPECT_NE(a.member_id(), b.member_id());
    EXPECT_EQ(host.start(), LobbyError::not_ready);
    ASSERT_EQ(a.set_ready(true), ok);
    EXPECT_EQ(a.set_ready(false), LobbyError::busy);
    ASSERT_TRUE(wait([&] {
        return agree() &&
               std::ranges::count(host.snapshot().members, true, &LobbyMember::ready) == 1;
    }));
    EXPECT_EQ(host.start(), LobbyError::not_ready);
    ASSERT_EQ(a.set_ready(false), ok);
    ASSERT_TRUE(wait([&] {
        return agree() && std::ranges::none_of(host.snapshot().members, &LobbyMember::ready);
    }));
    ASSERT_TRUE(ready());
    const auto before = host.snapshot();
    EXPECT_EQ(before.phase(), LobbyPhase::waiting);
    ASSERT_EQ(host.start(), ok);
    EXPECT_EQ(host.start(), LobbyError::busy);
    EXPECT_EQ(host.snapshot(), before);
    ASSERT_TRUE(wait([&] { return host.snapshot().start && agree(); }));
    const auto started = *a.snapshot().start;
    EXPECT_EQ(started.room, before.room);
    EXPECT_EQ(started.members, before.members);
    EXPECT_GT(started.hostTick, 0U);
    EXPECT_GT(host.snapshot().revision, before.revision);
    EXPECT_EQ(host.start(), LobbyError::already_started);
    EXPECT_EQ(a.set_ready(false), LobbyError::already_started);
    EXPECT_FALSE(host.issue_invite());
    EXPECT_EQ(join_error(late), LobbyError::invalid_invite);
    ASSERT_EQ(b.leave(), ok);
    ASSERT_TRUE(wait([&] {
        return b.state() == LobbyClientState::idle && a.snapshot() == host.snapshot() &&
               a.snapshot().members.size() == 1;
    }));
    EXPECT_EQ(a.snapshot().start, started);
    EXPECT_EQ(b.reconnect(), LobbyError::invalid_state);
}

TEST_F(LobbyTest, ValidatesConfigurationAndBothEndsOfAdmission) {
    EXPECT_EQ(host.create({.minPlayers = 3, .capacity = 2}), LobbyError::invalid_config);
    EXPECT_EQ(host.create({.capacity = kMaxLobbyPlayers + 1}), LobbyError::invalid_config);
    EXPECT_EQ(host.create({.inviteLifetimeTicks = 0}), LobbyError::invalid_config);
    EXPECT_EQ(host.create({}, "0.0.0.0"), LobbyError::invalid_config);
    EXPECT_FALSE(host.issue_invite());
    EXPECT_EQ(host.start(), LobbyError::invalid_state);
    ASSERT_EQ(host.create({.inviteLifetimeTicks = 4}), ok);
    const auto firstRoom = host.snapshot().room;
    EXPECT_EQ(host.create(), LobbyError::invalid_state);
    const auto expired = host.issue_invite();
    EXPECT_EQ(a.join({}, "Alice"), LobbyError::invalid_invite);
    EXPECT_EQ(a.join(expired, "bad\nname"), LobbyError::invalid_name);
    EXPECT_EQ(a.join(expired, std::string(kMaxLobbyNameBytes + 1, 'x')), LobbyError::invalid_name);
    for (int i = 0; i < 6; ++i)
        ASSERT_TRUE(pump());
    EXPECT_EQ(join_error(expired), LobbyError::expired_invite);
    auto invalid = host.issue_invite();
    invalid.token ^= 1;
    EXPECT_EQ(join_error(invalid), LobbyError::invalid_invite);
    EXPECT_TRUE(host.snapshot().members.empty());
    const auto single = host.issue_invite(1);
    ASSERT_EQ(a.join(single, "Alice"), ok);
    ASSERT_TRUE(wait([&] { return a.state() == LobbyClientState::joined; }));
    EXPECT_EQ(join_error(single), LobbyError::exhausted_invite);
    EXPECT_EQ(host.snapshot().members.size(), 1U);
    host.close();
    EXPECT_EQ(host.snapshot().phase(), LobbyPhase::closed);
    LobbyError lost{};
    ASSERT_TRUE(until(
        [&] {
            lost = a.poll();
            return true;
        },
        [&] { return lost != ok; }));
    EXPECT_EQ(lost, LobbyError::connection);
    ASSERT_EQ(host.create(), ok);
    EXPECT_NE(host.snapshot().room, firstRoom);
}

TEST_F(LobbyTest, InviteBudgetReturnsOnRedemptionAndExpiry) {
    ASSERT_EQ(host.create({.inviteLifetimeTicks = 60}), ok);
    const auto one = host.issue_invite(1);
    for (std::size_t i = 1; i < kMaxLobbyInvites; ++i)
        ASSERT_TRUE(host.issue_invite());
    EXPECT_FALSE(host.issue_invite());
    ASSERT_EQ(a.join(one, "Alice"), ok);
    ASSERT_TRUE(wait([&] { return a.state() == LobbyClientState::joined; }));
    EXPECT_TRUE(host.issue_invite());
    EXPECT_FALSE(host.issue_invite());
    for (int i = 0; i < 62; ++i)
        ASSERT_TRUE(pump());
    EXPECT_TRUE(host.issue_invite());
    EXPECT_EQ(host.snapshot().members.size(), 1U);
}

TEST_F(LobbyTest, DisconnectReservesSlotResumeClearsReadinessAndLeaveReleasesImmediately) {
    ASSERT_TRUE(pair({.capacity = 2}));
    ASSERT_TRUE(ready());
    const auto invite = host.issue_invite(1);
    EXPECT_EQ(join_error(invite), LobbyError::full);
    const auto original = b.member_id();
    const auto revision = a.snapshot().revision;
    b.disconnect();
    ASSERT_TRUE(wait([&] {
        const auto &view = a.snapshot();
        const auto it = std::ranges::find(view.members, original, &LobbyMember::id);
        return view == host.snapshot() && view.revision > revision && it != view.members.end() &&
               !it->connected && !it->ready;
    }));
    EXPECT_EQ(host.start(), LobbyError::not_ready);
    EXPECT_EQ(join_error(invite), LobbyError::full);
    ASSERT_EQ(b.reconnect(), ok);
    ASSERT_TRUE(wait([&] { return agree(); }));
    EXPECT_EQ(b.member_id(), original);
    EXPECT_FALSE(a.snapshot().can_start());
    ASSERT_EQ(b.set_ready(true), ok);
    ASSERT_TRUE(wait([&] { return agree() && host.snapshot().can_start(); }));
    ASSERT_EQ(b.leave(), ok);
    ASSERT_TRUE(wait([&] {
        return b.state() == LobbyClientState::idle && a.snapshot().members.size() == 1 &&
               a.snapshot() == host.snapshot();
    }));
    // The earlier full-room rejections must not consume this single-use invite.
    ASSERT_EQ(b.join(invite, "Bob"), ok);
    ASSERT_TRUE(wait([&] { return agree(); }));
    EXPECT_NE(b.member_id(), original);
    EXPECT_FALSE(host.snapshot().can_start());
}

TEST_F(LobbyTest, ExpiredResumeCannotControlAReplacementWithTheSameName) {
    ASSERT_TRUE(pair({.capacity = 2, .reconnectGraceTicks = 3}));
    const auto original = b.member_id();
    b.disconnect();
    ASSERT_TRUE(wait([&] { return a.snapshot().members.size() == 1; }));
    ASSERT_EQ(b.reconnect(), ok);
    LobbyError result{};
    ASSERT_TRUE(until(
        [&] {
            result = b.poll();
            return host.pump() == ok && a.poll() == ok;
        },
        [&] { return result != ok; }));
    EXPECT_EQ(result, LobbyError::resume_rejected);
    EXPECT_EQ(b.set_ready(true), LobbyError::invalid_state);
    ASSERT_EQ(b.join(host.issue_invite(), "Bob"), ok);
    ASSERT_TRUE(wait([&] { return agree(); }));
    EXPECT_NE(b.member_id(), original);
}

TEST_F(LobbyTest, ChangedRosterCancelsPendingStart) {
    ASSERT_TRUE(pair());
    ASSERT_TRUE(ready());
    // Reconnect before the next host tick. The two TCP connections can overlap,
    // so the host must check generation even when it sees no gap.
    b.disconnect();
    ASSERT_EQ(b.reconnect(), ok);
    ASSERT_TRUE(wait([&] { return agree(); }));
    EXPECT_FALSE(host.snapshot().can_start());
    ASSERT_EQ(b.set_ready(true), ok);
    ASSERT_TRUE(wait([&] { return agree() && host.snapshot().can_start(); }));
    ASSERT_EQ(host.start(), ok);
    ASSERT_EQ(b.set_ready(false), ok);
    ASSERT_EQ(b.poll(), ok);
    std::this_thread::sleep_for(10ms);
    EXPECT_EQ(host.pump(), LobbyError::not_ready);
    ASSERT_TRUE(wait([&] { return agree(); }));
    EXPECT_FALSE(host.snapshot().start);
    EXPECT_FALSE(host.snapshot().can_start());
}

TEST_F(LobbyTest, NoHostProgressTimesOutAndJoinCanBeCancelled) {
    ASSERT_EQ(host.create(), ok);
    const auto invite = host.issue_invite();
    ASSERT_EQ(a.join(invite, "Alice"), ok);
    EXPECT_EQ(a.leave(), ok);
    EXPECT_EQ(a.state(), LobbyClientState::idle);
    ASSERT_EQ(a.join(invite, "Alice"), ok);
    EXPECT_EQ(a.poll(LobbyClient::Clock::now() + 10s), LobbyError::timeout);
    EXPECT_EQ(a.state(), LobbyClientState::failed);
    EXPECT_TRUE(a.snapshot().members.empty());
    EXPECT_TRUE(host.snapshot().members.empty());
}

TEST_F(LobbyTest, OnlyCurrentControllersCanVoteAndNoClientCanStart) {
    ASSERT_EQ(host.create({.minPlayers = 1}), ok);
    const auto invite = host.issue_invite();
    SessionLoopbackClient peer;
    std::optional<ControlGrant> grant;
    std::optional<GameCommandReceipt> receipt;
    const auto advance = [&] {
        peer.pump_io();
        if (host.pump() != ok)
            return false;
        peer.pump_io();
        while (auto frame = peer.poll_frame()) {
            if (frame->type == kMsgControlGrant)
                grant = decode_control_grant(frame->body);
            if (frame->type == kMsgGameReceipt)
                receipt = decode_game_receipt(frame->body);
        }
        return true;
    };
    ASSERT_TRUE(peer.connect_nonblocking(invite.address, invite.port));
    ASSERT_TRUE(peer.enqueue_join(invite.token, "Pilot"));
    ASSERT_TRUE(until(advance, [&] { return grant.has_value(); }));
    using namespace lobby_detail;
    const auto send = [&](GameCommandEnvelope command) {
        receipt.reset();
        return peer.enqueue_command(command) && until(advance, [&] { return receipt.has_value(); });
    };
    GameCommandEnvelope vote{commandType,
                             {1},
                             grant->controlGeneration,
                             grant->visit,
                             {static_cast<std::byte>(Action::ready)}};
    ASSERT_TRUE(send(vote));
    EXPECT_EQ(receipt->status, CommandStatus::committed);
    const auto original = *receipt;
    const auto first = *grant;
    peer.disconnect();
    ASSERT_TRUE(peer.connect_nonblocking(invite.address, invite.port));
    ASSERT_TRUE(peer.enqueue_resume(first.session, first.resumeProof.token));
    ASSERT_TRUE(until(advance,
                      [&] { return grant && grant->controlGeneration > first.controlGeneration; }));
    const auto after = host.snapshot();
    EXPECT_FALSE(after.can_start());
    ASSERT_TRUE(send(vote));
    EXPECT_TRUE(receipt->replayed);
    EXPECT_EQ(receipt->committedTick, original.committedTick);
    EXPECT_EQ(receipt->status, CommandStatus::committed);
    vote.requestId = {2};
    ASSERT_TRUE(send(vote));
    EXPECT_EQ(receipt->status, CommandStatus::rejected_actor_ineligible);
    vote.controlGeneration = grant->controlGeneration;
    vote.requestId = {3};
    ++vote.visit.incarnation;
    ASSERT_TRUE(send(vote));
    EXPECT_EQ(receipt->status, CommandStatus::rejected_wrong_visit);
    vote.visit = grant->visit;
    vote.requestId = {4};
    vote.payload.push_back(std::byte{1}); // No targeting another player's ID.
    ASSERT_TRUE(send(vote));
    EXPECT_EQ(receipt->status, CommandStatus::rejected_invalid_payload);
    vote.requestId = {5};
    vote.payload = {std::byte{3}}; // Start is never a remote action.
    ASSERT_TRUE(send(vote));
    EXPECT_EQ(receipt->status, CommandStatus::rejected_invalid_payload);
    EXPECT_EQ(host.snapshot(), after);
}

TEST(LobbyProtocol, MaximumRosterFitsAndMalformedDataIsRejected) {
    using namespace lobby_detail;
    LobbySnapshot view;
    view.room = {roomInstance, 1};
    view.revision = 1;
    view.capacity = kMaxLobbyPlayers;
    view.minPlayers = 2;
    for (std::size_t i = 1; i <= view.capacity; ++i)
        view.members.push_back({i, std::string(kMaxLobbyNameBytes, 'A'), true, true});
    view.start = LobbyStart{view.room, 42, view.members};
    const auto wire = encode(view);
    EXPECT_LE(wire.publicPayload.size(), 4096U);
    EXPECT_TRUE(wire.privatePayload.empty());
    const auto frame = decode_game_snapshot(encode_game_snapshot(wire));
    ASSERT_TRUE(frame);
    EXPECT_EQ(decode(*frame), view);
    auto bad = wire;
    bad.publicPayload.pop_back();
    EXPECT_FALSE(decode(bad));
    bad = wire;
    bad.publicPayload.push_back(std::byte{0});
    EXPECT_FALSE(decode(bad));
    bad = wire;
    bad.publicPayload[0] = std::byte{0xff};
    EXPECT_FALSE(decode(bad));
    bad = wire;
    bad.publicPayload[4] = std::byte{0xff};
    EXPECT_FALSE(decode(bad));
    view.members[0].connected = false;
    EXPECT_FALSE(decode(encode(view)));
    view.members[0] = view.members[1];
    EXPECT_FALSE(decode(encode(view)));
}

TEST(LobbyProtocol, AGrantAloneOrAnUnrelatedRosterCannotAdmitTheClient) {
    SessionScheduler scheduler({lobby_detail::roomInstance, 7});
    const auto invite = scheduler.issue_invite();
    SessionLoopbackServer server(
        scheduler,
        [&](auto token, const auto &name) { return scheduler.admit_guest(token, name, 1); },
        [&](SessionId) {
            LobbySnapshot wrong;
            wrong.room = scheduler.visit();
            wrong.revision = scheduler.snapshot_revision();
            wrong.minPlayers = 1;
            wrong.capacity = 2;
            wrong.members.push_back({2, "Other", true, false});
            return lobby_detail::encode(wrong);
        });
    ASSERT_TRUE(server.listen());
    LobbyClient client;
    ASSERT_EQ(client.join({"127.0.0.1", server.port(), invite.token}, "Alice"), ok);
    LobbyError result{};
    ASSERT_TRUE(until(
        [&] {
            server.pump_and_step();
            result = client.poll();
            return true;
        },
        [&] { return result != ok; }));
    EXPECT_EQ(result, LobbyError::protocol);
    EXPECT_EQ(client.state(), LobbyClientState::failed);
    EXPECT_TRUE(client.snapshot().members.empty());
}
} // namespace
