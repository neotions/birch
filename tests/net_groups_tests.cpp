#include "birch/net_loopback.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <thread>

namespace {
using namespace birch::net;
constexpr auto changed = GroupResult::changed;

TEST(BirchGroups, ServerOwnsGroupsAcrossGraceAndRetiresEachMembershipExactlyOnce) {
    std::vector<GroupChange> events;
    SessionScheduler host({1, 1}, {.enableGroups = true, .onGroupChange = [&](GroupChange change) {
                                       events.push_back(change);
                                   }});
    const auto invite = host.issue_invite(3);
    const auto a = host.admit_guest(invite.token, "Scout", 1).grant;
    const auto b = host.admit_guest(invite.token, "Guest", 2).grant;
    ASSERT_TRUE(a && b);
    const auto secret = host.create_group();
    const auto party = host.create_group(GroupVisibility::members);
    ASSERT_TRUE(secret && party && secret != party);
    EXPECT_FALSE(host.create_group(static_cast<GroupVisibility>(99)));
    EXPECT_EQ(host.set_group_visibility(party, GroupVisibility::members), GroupResult::unchanged);
    EXPECT_EQ(host.set_group_visibility(party, static_cast<GroupVisibility>(99)),
              GroupResult::invalid_visibility);
    EXPECT_EQ(host.add_group_member(secret, {}), GroupResult::unknown_session);
    EXPECT_EQ(host.remove_group_member({}, a->session), GroupResult::unknown_group);
    EXPECT_EQ(host.add_group_member(secret, a->session), changed);
    EXPECT_EQ(host.group_revision(a->session), 1U);
    EXPECT_EQ(host.add_group_member(party, a->session), changed);
    EXPECT_EQ(host.add_group_member(party, a->session), GroupResult::unchanged);
    EXPECT_EQ(host.remove_group_member(party, b->session), GroupResult::unchanged);
    EXPECT_EQ(host.group_revision(b->session), 1U);
    EXPECT_EQ(host.memberships(a->session).size(), 2U);
    EXPECT_EQ(host.group_snapshot(a->session)->rosters.size(), 1U);
    EXPECT_TRUE(host.group_snapshot(b->session)->rosters.empty());
    ASSERT_TRUE(host.mark_disconnected(a->session, 5));
    EXPECT_EQ(host.memberships(a->session).size(), 2U);
    ASSERT_TRUE(host.resume_session(a->session, a->resumeProof.token).grant);
    EXPECT_EQ(events.size(), 2U);
    ASSERT_TRUE(host.mark_disconnected(a->session, 0));
    (void)host.step_host_tick();
    (void)host.step_host_tick();
    EXPECT_EQ(host.session_lifecycle(a->session), SessionLifecycle::detached);
    EXPECT_TRUE(host.memberships(a->session).empty());
    EXPECT_FALSE(host.group_snapshot(a->session));
    EXPECT_FALSE(host.detach_permanent(a->session));
    EXPECT_EQ(host.add_group_member(party, a->session), GroupResult::unknown_session);
    ASSERT_EQ(events.size(), 4U);
    EXPECT_EQ(
        std::ranges::count(events, GroupChange{secret, a->session, GroupChangeKind::detached}), 1);
    EXPECT_EQ(std::ranges::count(events, GroupChange{party, a->session, GroupChangeKind::detached}),
              1);
    const auto fresh = host.admit_guest(invite.token, "Scout", 1).grant;
    ASSERT_TRUE(fresh);
    EXPECT_NE(fresh->session, a->session);
    EXPECT_TRUE(host.memberships(fresh->session).empty());
    EXPECT_EQ(host.add_group_member(party, fresh->session), changed);
    EXPECT_EQ(host.add_group_member(party, b->session), changed);
    EXPECT_EQ(host.disband_group(party), changed);
    EXPECT_EQ(host.disband_group(party), GroupResult::unknown_group);
    EXPECT_FALSE(host.group_roster(party));
    EXPECT_TRUE(host.memberships(b->session).empty());
    ASSERT_EQ(events.size(), 8U);
    EXPECT_EQ(events[6], (GroupChange{party, b->session, GroupChangeKind::disbanded}));
    EXPECT_EQ(events[7], (GroupChange{party, fresh->session, GroupChangeKind::disbanded}));
}

TEST(BirchGroups, DisabledWireStaysUnchangedAndByteQueuesFailAtomicallyAtCapacity) {
    SessionScheduler host({1, 1});
    EXPECT_FALSE(host.create_group());
    EXPECT_EQ(host.add_group_member({1}, {1}), GroupResult::disabled);
    const auto join = encode_guest_join({1, "A"});
    EXPECT_EQ(join.size(), 11U);
    EXPECT_EQ(encode_guest_resume({{1}, 2}).size(), 16U);
    EXPECT_EQ(encode_game_snapshot({9, {1, 1}}).size(), 28U);
    FrameStreamReader rx(join.size());
    FrameStreamWriter tx(join.size());
    ASSERT_TRUE(rx.push_bytes(join));
    ASSERT_TRUE(tx.enqueue_frame(join));
    EXPECT_FALSE(rx.push_bytes(join));
    EXPECT_FALSE(tx.enqueue_frame(join));
    EXPECT_EQ(rx.buffered_bytes(), join.size());
    EXPECT_EQ(tx.queued_bytes(), join.size());
    EXPECT_EQ(tx.backpressure_drops(), 1U);
    EXPECT_FALSE(FrameStreamReader(1).push_bytes(join));
    EXPECT_FALSE(FrameStreamWriter(1).enqueue_frame(join));
}

TEST(BirchGroups, RejectsUnboundMalformedAndStaleSnapshotsWithoutChangingAnyRoster) {
    const GroupSnapshot old{{7}, 2, 30, {{{5}, GroupVisibility::members, {{3}, {7}}}}};
    const auto bytes = encode_group_snapshot(old);
    ASSERT_FALSE(bytes.empty());
    GroupSnapshot current{{7}, 2};
    ASSERT_EQ(apply_group_snapshot(current, bytes), GroupUpdate::applied);
    EXPECT_EQ(current, old);
    const GroupSnapshot cleared{{7}, 2, 31};
    ASSERT_EQ(apply_group_snapshot(current, encode_group_snapshot(cleared)), GroupUpdate::applied);
    EXPECT_EQ(apply_group_snapshot(current, bytes), GroupUpdate::stale);
    EXPECT_EQ(apply_group_snapshot(current, encode_group_snapshot(cleared)), GroupUpdate::stale);
    EXPECT_EQ(current, cleared);
    for (std::size_t size = 0; size < bytes.size(); ++size)
        EXPECT_EQ(apply_group_snapshot(current, std::span(bytes).first(size)),
                  GroupUpdate::invalid);
    auto longer = bytes;
    longer.push_back(std::byte{});
    EXPECT_EQ(apply_group_snapshot(current, longer), GroupUpdate::invalid);
    longer.resize(kMaxWireFrameBytes);
    EXPECT_EQ(apply_group_snapshot(current, longer), GroupUpdate::invalid);
    for (auto index : {0U, 1U, 9U, 25U, 34U, 35U, 44U}) {
        auto malformed = bytes;
        malformed.at(index) = std::byte{0xff};
        EXPECT_EQ(apply_group_snapshot(current, malformed), GroupUpdate::invalid) << index;
    }
    EXPECT_EQ(current, cleared);

    auto invalid = old;
    invalid.rosters.front().members = {{3}};
    EXPECT_TRUE(encode_group_snapshot(invalid).empty());
    invalid.rosters.front().members = {{7}, {7}};
    EXPECT_TRUE(encode_group_snapshot(invalid).empty());
    invalid.rosters.front().members = {{7}, {3}};
    EXPECT_TRUE(encode_group_snapshot(invalid).empty());
    invalid.rosters.front().members = {{7}};
    invalid.rosters.front().visibility = GroupVisibility::server_only;
    EXPECT_TRUE(encode_group_snapshot(invalid).empty());
    invalid.rosters.front().visibility = GroupVisibility::room;
    invalid.rosters.resize(kMaxGroups + 1);
    EXPECT_TRUE(encode_group_snapshot(invalid).empty());
    invalid.rosters.resize(1);
    invalid.rosters.front().members.resize(kMaxGroupMembers + 1);
    EXPECT_TRUE(encode_group_snapshot(invalid).empty());

    GroupSnapshot afterResume{{7}, 3};
    EXPECT_EQ(apply_group_snapshot(afterResume, bytes), GroupUpdate::invalid);
    EXPECT_EQ(afterResume.revision, 0U);
}

#if defined(_WIN32) || defined(__linux__)

// Pump the real TCP protocol with no extra threads. Game revisions stay at
// seven. Roster updates must work even when gameplay broadcasts are paused.
struct Peer {
    explicit Peer(GroupProtocol protocol = GroupProtocol::v1) : socket(protocol) {}
    SessionLoopbackClient socket;
    std::optional<ControlGrant> grant;
    std::optional<GameCommandReceipt> receipt;
    unsigned gameFrames{}, groupFrames{}, receipts{};

    bool connect(std::uint16_t port, std::uint64_t token) {
        return socket.connect_nonblocking("127.0.0.1", port) && socket.enqueue_join(token, "Guest");
    }

    bool resume(std::uint16_t port, const ControlGrant &prior) {
        return socket.connect_nonblocking("127.0.0.1", port) &&
               socket.enqueue_resume(prior.session, prior.resumeProof.token);
    }

    bool poll() {
        socket.pump_io();
        while (const auto msg = socket.poll_frame()) {
            if (msg->type == kMsgControlGrant) {
                grant = decode_control_grant(msg->body);
                if (!grant)
                    return false;
            } else if (msg->type == kMsgGameSnapshot) {
                const auto state = decode_game_snapshot(msg->body);
                if (!state || state->revision != 7 || state->publicPayload.size() != 4096 ||
                    state->privatePayload.size() != 4096 ||
                    state->privatePayload.back() != std::byte{42})
                    return false;
                ++gameFrames;
            } else if (msg->type == kMsgGroupSnapshot) {
                ++groupFrames;
            } else if (msg->type == kMsgGameReceipt) {
                receipt = decode_game_receipt(msg->body);
                if (!receipt)
                    return false;
                ++receipts;
            } else if (msg->type != kMsgSessionReject) {
                return false;
            }
        }
        return socket.is_connected() || socket.is_connecting();
    }

    bool ready() const {
        return grant && gameFrames && groupFrames;
    }

    bool action(std::uint64_t request, std::byte choice) {
        return grant && socket.enqueue_command(
                            {1, {request}, grant->controlGeneration, grant->visit, {choice}});
    }

    const GroupSnapshot &view() const {
        return socket.group_snapshot();
    }
};

struct Room {
    explicit Room(bool enabled = true)
        : host({1, 1}, {.maxSessions = kMaxGroupMembers + 1,
                        .enableGroups = enabled,
                        .onGroupChange = [this](GroupChange event) { events.push_back(event); }}),
          server(
              host,
              [this](std::uint64_t token, const std::string &name) {
                  return host.admit_guest(token, name, ++actor);
              },
              [](SessionId) {
                  return GameSnapshotWire{7,
                                          {1, 1},
                                          std::vector<std::byte>(4096),
                                          std::vector<std::byte>(4096, std::byte{42})};
              }) {}

    std::uint64_t actor{};
    std::vector<GroupChange> events;
    SessionScheduler host;
    SessionLoopbackServer server;

    template <class Done> bool wait(std::initializer_list<Peer *> peers, Done done) {
        using namespace std::chrono_literals;
        const auto end = std::chrono::steady_clock::now() + 3s;
        while (!done()) {
            if (std::chrono::steady_clock::now() >= end)
                return false;
            server.pump_and_step({}, false);
            for (auto *peer : peers)
                if (!peer->poll())
                    return false;
            std::this_thread::sleep_for(1ms);
        }
        return true;
    }
};

TEST(BirchGroupNetwork, GameActionsOverlapVisibleGroupsWithoutExposingPrivateChanges) {
    Room room;
    ASSERT_TRUE(room.server.listen());
    Peer a, b, c;
    const auto token = room.host.issue_invite(3).token;
    for (Peer *peer : {&a, &b, &c})
        ASSERT_TRUE(peer->connect(room.server.port(), token));
    const auto everyone = {&a, &b, &c};
    ASSERT_TRUE(room.wait(everyone, [&] { return a.ready() && b.ready() && c.ready(); }));
    const auto party = room.host.create_group(GroupVisibility::members);
    const auto team = room.host.create_group(GroupVisibility::room);
    const auto secret = room.host.create_group();
    ASSERT_TRUE(team && party && secret);
    ASSERT_EQ(room.host.add_group_member(team, a.grant->session), changed);
    ASSERT_EQ(room.host.add_group_member(team, b.grant->session), changed);
    ASSERT_EQ(room.host.add_group_member(secret, a.grant->session), changed);
    ASSERT_TRUE(room.wait(everyone, [&] {
        return a.view().rosters.size() == 1 && b.view().rosters.size() == 1 &&
               c.view().rosters.size() == 1;
    }));
    const auto publicView = c.view();
    EXPECT_EQ(publicView.rosters.front().id, team);
    EXPECT_EQ(publicView.rosters.front().members.size(), 2U);
    EXPECT_EQ(c.groupFrames, 2U);
    ASSERT_EQ(room.host.add_group_member(party, b.grant->session), changed);

    // Only the game decides who can join. The client sends one action byte.
    ASSERT_TRUE(room.host.register_command<std::byte>(
        1, ProjectionAudience::owner_private,
        [](std::span<const std::byte> data) -> std::optional<std::byte> {
            if (data.size() != 1)
                return std::nullopt;
            return data.front();
        },
        [&](const GameCommandContext &ctx, std::byte choice) -> GameCommandOutcome {
            if (ctx.session != a.grant->session)
                return {CommandStatus::rejected_actor_ineligible};
            const auto result = choice == std::byte{1}
                                    ? room.host.add_group_member(party, ctx.session)
                                    : room.host.remove_group_member(party, ctx.session);
            return {result == changed ? CommandStatus::committed
                                      : CommandStatus::rejected_invalid_payload};
        }));
    ASSERT_TRUE(c.action(1, std::byte{1}));
    ASSERT_TRUE(a.action(1, std::byte{1}));
    ASSERT_TRUE(room.wait(everyone, [&] {
        return c.receipt && a.receipt && a.view().rosters.size() == 2 &&
               b.view().rosters.size() == 2 &&
               b.view() == room.host.group_snapshot(b.grant->session);
    }));
    EXPECT_EQ(a.receipt->status, CommandStatus::committed);
    EXPECT_EQ(c.receipt->status, CommandStatus::rejected_actor_ineligible);
    EXPECT_EQ(room.events.size(), 5U);
    EXPECT_EQ(room.host.memberships(a.grant->session).size(), 3U);
    ASSERT_TRUE(a.action(1, std::byte{1}));
    ASSERT_TRUE(room.wait(everyone, [&] { return a.receipts == 2; }));
    EXPECT_TRUE(a.receipt->replayed);
    EXPECT_EQ(room.events.size(), 5U);
    ASSERT_TRUE(a.action(2, std::byte{}));
    ASSERT_TRUE(room.wait(everyone, [&] {
        return a.receipts == 3 && a.view().rosters.size() == 1 &&
               b.view() == room.host.group_snapshot(b.grant->session);
    }));
    EXPECT_EQ(a.view().rosters.front().id, team);
    EXPECT_EQ(c.view(), publicView);
    EXPECT_EQ(c.groupFrames, 2U);
    EXPECT_EQ(room.events.size(), 6U);
    EXPECT_EQ(room.events.back(), (GroupChange{party, a.grant->session, GroupChangeKind::removed}));
    ASSERT_EQ(room.host.set_group_visibility(team, GroupVisibility::members), changed);
    ASSERT_TRUE(room.wait(everyone, [&] { return c.view().rosters.empty(); }));
    ASSERT_EQ(room.host.set_group_visibility(team, GroupVisibility::server_only), changed);
    ASSERT_TRUE(room.wait(
        everyone, [&] { return a.view().rosters.empty() && b.view().rosters.size() == 1; }));
    ASSERT_EQ(room.host.set_group_visibility(team, GroupVisibility::room), changed);
    ASSERT_TRUE(room.wait(everyone, [&] { return c.view().rosters == publicView.rosters; }));
    EXPECT_EQ(room.events.size(), 6U);
    EXPECT_EQ(a.gameFrames, 1U);
}

TEST(BirchGroupNetwork, ResumePublishesAnEmptyViewAfterOfflineRemovalAndRejectsWrongProtocol) {
    Room room;
    ASSERT_TRUE(room.server.listen());
    const auto port = room.server.port();
    Peer a, wrong(GroupProtocol::disabled);
    const auto token = room.host.issue_invite().token;
    ASSERT_TRUE(wrong.connect(port, token));
    ASSERT_TRUE(room.wait({&wrong}, [&] { return wrong.socket.group_protocol_mismatch(); }));
    EXPECT_EQ(room.actor, 0U);
    ASSERT_TRUE(a.connect(port, token));
    ASSERT_TRUE(room.wait({&a}, [&] { return a.ready(); }));
    const auto party = room.host.create_group(GroupVisibility::members);
    ASSERT_EQ(room.host.add_group_member(party, a.grant->session), changed);
    ASSERT_TRUE(room.wait({&a}, [&] { return a.view().rosters.size() == 1; }));
    const auto prior = *a.grant;
    const auto oldView = a.view();
    a.socket.disconnect();
    EXPECT_EQ(a.view().revision, 0U);
    ASSERT_TRUE(room.wait({}, [&] {
        return room.host.session_lifecycle(prior.session) == SessionLifecycle::disconnected_grace;
    }));
    ASSERT_EQ(room.host.remove_group_member(party, prior.session), changed);
    ASSERT_TRUE(wrong.resume(port, prior));
    ASSERT_TRUE(room.wait({&wrong}, [&] { return wrong.socket.group_protocol_mismatch(); }));
    ASSERT_TRUE(a.resume(port, prior));
    ASSERT_TRUE(room.wait({&a}, [&] { return a.groupFrames == 3 && a.gameFrames == 2; }));
    EXPECT_EQ(a.grant->session, prior.session);
    EXPECT_GT(a.view().controlGeneration, oldView.controlGeneration);
    EXPECT_GT(a.view().revision, oldView.revision);
    EXPECT_TRUE(a.view().rosters.empty());
    EXPECT_EQ(room.events.size(), 2U);

    Room other;
    ASSERT_TRUE(other.server.listen());
    ASSERT_TRUE(a.connect(other.server.port(), other.host.issue_invite().token));
    ASSERT_TRUE(room.host.group_roster(party));
    ASSERT_TRUE(other.wait({&a}, [&] { return a.groupFrames == 4; }));
    EXPECT_TRUE(a.view().rosters.empty());
    EXPECT_EQ(a.view().revision, 1U);
    EXPECT_FALSE(other.host.group_roster(party));
}

TEST(BirchGroupNetwork, DisabledGameRejectsAnEnabledPeerThenAdmitsAnUnmodifiedOne) {
    Room room(false);
    ASSERT_TRUE(room.server.listen());
    const auto token = room.host.issue_invite().token;
    Peer active, original(GroupProtocol::disabled);
    ASSERT_TRUE(active.connect(room.server.port(), token));
    ASSERT_TRUE(room.wait({&active}, [&] { return active.socket.group_protocol_mismatch(); }));
    ASSERT_TRUE(original.connect(room.server.port(), token));
    ASSERT_TRUE(room.wait({&original}, [&] { return original.grant && original.gameFrames; }));
    EXPECT_EQ(original.groupFrames, 0U);
    EXPECT_EQ(original.view().revision, 0U);
    EXPECT_FALSE(room.host.group_snapshot(original.grant->session));
}

TEST(BirchGroupNetwork, ReplacingAControllerGetsTheSameRosterWithoutAnotherJoin) {
    Room room;
    ASSERT_TRUE(room.server.listen());
    Peer first, next;
    ASSERT_TRUE(first.connect(room.server.port(), room.host.issue_invite().token));
    ASSERT_TRUE(room.wait({&first}, [&] { return first.ready(); }));
    const auto party = room.host.create_group(GroupVisibility::members);
    ASSERT_EQ(room.host.add_group_member(party, first.grant->session), changed);
    ASSERT_TRUE(room.wait({&first}, [&] { return first.view().rosters.size() == 1; }));
    const auto prior = first.view();
    EXPECT_FALSE(first.socket.recv_frame(10));
    ASSERT_TRUE(first.socket.is_connected());
    EXPECT_EQ(first.view().rosters, prior.rosters);
    ASSERT_TRUE(next.resume(room.server.port(), *first.grant));
    ASSERT_TRUE(room.wait({&next}, [&] { return next.ready(); }));
    // No pump on the replaced client. The blocking reader must revoke its own view.
    EXPECT_FALSE(first.socket.recv_frame(1000));
    EXPECT_FALSE(first.socket.is_connected());
    EXPECT_TRUE(first.view().rosters.empty());
    EXPECT_NE(first.socket.close_reason(), ConnectionClose::none);
    EXPECT_EQ(next.view().rosters, prior.rosters);
    EXPECT_EQ(next.view().revision, prior.revision);
    EXPECT_GT(next.view().controlGeneration, prior.controlGeneration);
    EXPECT_EQ(room.events.size(), 1U);
    EXPECT_EQ(room.server.connected_peer_count(), 1U);
    ASSERT_EQ(room.host.disband_group(party), changed);
    ASSERT_TRUE(room.wait({&next}, [&] { return next.view().rosters.empty(); }));
    EXPECT_EQ(room.events.size(), 2U);
    EXPECT_EQ(next.gameFrames, 1U);
}

TEST(BirchGroupNetwork, FullOccupancyAndMaximumOverlappingGroupsFitOneFrameAlongsideFullGameData) {
    Room room;
    ASSERT_TRUE(room.server.listen());
    std::vector<SessionId> players;
    const auto invite = room.host.issue_invite(static_cast<std::uint32_t>(kMaxGroupMembers + 1));
    for (std::size_t i = 0; i < kMaxGroupMembers; ++i) {
        const auto player = room.host.admit_guest(invite.token, "Scout", 100 + i).grant;
        ASSERT_TRUE(player);
        players.push_back(player->session);
    }
    for (std::size_t i = 0; i < kMaxGroups; ++i) {
        const auto group = room.host.create_group(GroupVisibility::room);
        ASSERT_TRUE(group);
        for (const auto player : players)
            ASSERT_EQ(room.host.add_group_member(group, player), changed);
    }
    EXPECT_FALSE(room.host.create_group());
    Peer observer;
    ASSERT_TRUE(observer.connect(room.server.port(), invite.token));
    ASSERT_TRUE(room.wait({&observer}, [&] { return observer.ready(); }));
    const auto &full = observer.view();
    ASSERT_EQ(full.rosters.size(), kMaxGroups);
    for (const auto &roster : full.rosters)
        EXPECT_EQ(roster.members, players);
    const auto bytes = encode_group_snapshot(full);
    EXPECT_GT(bytes.size(), 8192U);
    EXPECT_LE(bytes.size() + kWireHeaderBytes, kMaxWireFrameBytes);
    EXPECT_EQ(room.host.add_group_member(full.rosters.front().id, observer.grant->session),
              GroupResult::full);
    EXPECT_EQ(room.events.size(), kMaxGroups * kMaxGroupMembers);
    EXPECT_EQ(room.host.group_snapshot(observer.grant->session), full);
}
#endif

} // namespace
