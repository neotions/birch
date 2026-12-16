#include "../games/dangerous_cavern/brook_skills.hpp"
#include "../games/dangerous_cavern/campaign_host.hpp"
#include "../games/dangerous_cavern/campaign_client.hpp"
#include "../games/dangerous_cavern/campaign_held_item.hpp"
#include "../games/dangerous_cavern/campaign_interpolation.hpp"
#include "../games/dangerous_cavern/campaign_nametag.hpp"
#include "../games/dangerous_cavern/campaign_prediction.hpp"
#include "../games/dangerous_cavern/campaign_protocol.hpp"
#include "../games/dangerous_cavern/campaign_wand_audio.hpp"
#include "../games/dangerous_cavern/dungeon_items.hpp"
#include "../games/dangerous_cavern/knockwater_layout.hpp"
#include "../games/dangerous_cavern/knockwater_enemy_data.hpp"
#include "../games/dangerous_cavern/orb_travel.hpp"
#include "../games/dangerous_cavern/progression.hpp"
#include "../games/dangerous_cavern/trail_rewards.hpp"
#include "../games/dangerous_cavern/world.hpp"
#include "../games/shared/identity/identity_provider.hpp"
#include "birch/net_loopback.hpp"
#include "birch/path.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <map>
#include <memory>
#include <stdexcept>
#include <string_view>
#include <thread>

namespace {
using namespace birch;
using namespace birch::net;
using namespace dangerous_cavern;
using namespace dangerous_cavern::campaign;

Aim aimed(Vec3 direction) {
    return {std::atan2(direction.x, direction.z),
            -std::atan2(direction.y, std::hypot(direction.x, direction.z))};
}

std::string private_test_argument(const char *key) {
#ifdef _WIN32
    char *value{};
    std::size_t size{};
    if (_dupenv_s(&value, &size, key) != 0)
        return {};
    const std::unique_ptr<char, decltype(&std::free)> entry(value, std::free);
    return entry ? std::string{entry.get()} : std::string{};
#else
    const auto *value = std::getenv(key);
    return value ? std::string{value} : std::string{};
#endif
}

class Client {
  public:
    void poll() {
        socket.pump_io();
        while (const auto frame = socket.poll_frame()) {
            if (frame->type == kMsgControlGrant) {
                grant = decode_control_grant(frame->body);
                if (grant) visit = grant->visit;
            } else if (frame->type == kMsgGameSnapshot) {
                const auto snapshot = decode_game_snapshot(frame->body);
                if (!snapshot || !grant) continue;
                auto publicView = decode_public(snapshot->publicPayload);
                auto ownerView = decode_owner(snapshot->privatePayload);
                if (!publicView || !ownerView || ownerView->actor != grant->actorId) continue;
                visit = snapshot->visit;
                shared = std::move(*publicView);
                own = std::move(*ownerView);
            } else if (frame->type == kMsgGameReceipt) {
                if (const auto receipt = decode_game_receipt(frame->body))
                    receipts.insert_or_assign(receipt->requestId, *receipt);
            }
        }
    }

    // Held motion; Drive sends it as one InputFrame per host tick, like the game client.
    bool move(Motion motion) {
        held = motion;
        return grant.has_value();
    }

    bool send_input() {
        if (!grant || !own.actor) return true;
        std::array frame{InputFrame::from(++sequence, held, false, false)};
        frame.front().life = own.life;
        return socket.enqueue_actor_input({grant->controlGeneration, visit, sequence, encode_inputs(frame)});
    }

    GameCommandEnvelope request(Intent intent) {
        intent.life = own.life;
        intent.generation = shared.expedition.generation;
        intent.attempt = shared.expedition.attempt;
        return {actionCommand, CommandRequestId{nextId++}, grant->controlGeneration, visit, encode(intent)};
    }

    [[nodiscard]] const PlayerView *self() const {
        const auto found = std::ranges::find(shared.players, own.actor, &PlayerView::actor);
        return found == shared.players.end() ? nullptr : &*found;
    }

    SessionLoopbackClient socket;
    std::optional<ControlGrant> grant;
    VisitId visit;
    PublicView shared;
    OwnerView own;
    std::map<CommandRequestId, GameCommandReceipt> receipts;
    Motion held{};
    std::uint32_t sequence{};
    std::uint64_t nextId{1};
};

class Drive {
  public:
    Client a, b;

    bool start(AdmissionMode mode = AdmissionMode::invites, std::optional<AccountProgress> saved = {}) {
        const auto inviteText = private_test_argument("CAVERN_CAMPAIGN_TEST_INVITE");
        std::uint16_t port{};
        std::uint64_t token{}, secondToken{};
        if (!inviteText.empty()) {
            const auto invite = birch::identity::decode_opaque_invite(inviteText);
            if (!invite || invite->host != "127.0.0.1") return false;
            port = invite->port;
            token = secondToken = invite->inviteToken;
            next_ = Clock::now();
            std::cout << "Pacing against the independent headless campaign host" << std::endl;
        } else {
            host_ = std::make_unique<LocalHost>(path_from_utf8(CAVERN_CAMPAIGN_PACK_DIR),
                                                path_from_utf8(CAVERN_CAMPAIGN_ASSETS), mode);
            const auto limit = Clock::now() + std::chrono::seconds(30);
            while (!host_->ready() && Clock::now() < limit) {
                host_->pump_loading();
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            if (!host_->ready() || !host_->listen(0)) return false;
            port = host_->port();
            if (mode == AdmissionMode::accountPipe) {
                const auto player = host_->issue_account_ticket(987654321012345678ULL, "Moon Brook", saved, false);
                const auto guest = host_->issue_account_ticket(0, "Stone");
                if (!player || !guest) return false;
                token = player->token;
                secondToken = guest->token;
            } else {
                token = secondToken = host_->issue_invite().token;
            }
        }
        port_ = port;
        return a.socket.connect_nonblocking("127.0.0.1", port_) &&
               b.socket.connect_nonblocking("127.0.0.1", port_) &&
               a.socket.enqueue_join(token, "Guest A") && b.socket.enqueue_join(secondToken, "Guest B") &&
               until([&] { return a.grant && b.grant && a.own.actor && b.own.actor; }, 120) &&
               a.shared.accountSession == (host_ && mode == AdmissionMode::accountPipe);
    }

    [[nodiscard]] std::uint16_t port() const noexcept { return port_; }
    std::vector<AccountProgressEvent> take_progress_events() {
        return host_ ? host_->take_progress_events() : std::vector<AccountProgressEvent>{};
    }

    void step(unsigned count = 1, bool sendFirstInput = true) {
        for (unsigned n = 0; n < count; ++n) {
            a.poll();
            b.poll();
            if ((sendFirstInput && !a.send_input()) || !b.send_input()) ADD_FAILURE() << "Could not queue movement input";
            a.socket.pump_io();
            b.socket.pump_io();
            if (host_) {
                host_->step();
            } else {
                constexpr auto period = std::chrono::duration_cast<Clock::duration>(
                    std::chrono::duration<double>{1.0 / kWorldTicksPerSecond});
                next_ += period;
                const auto now = Clock::now();
                if (now > next_ + period * 4) next_ = now;
                std::this_thread::sleep_until(next_);
            }
            a.poll();
            b.poll();
            if (host_ && ++ticks_ % 20 == 0)
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }

    template<class Match> bool until(Match match, unsigned limit) {
        for (unsigned n = 0; n < limit && !match(); ++n) step();
        return match();
    }

    std::optional<GameCommandReceipt> send(Client &client, GameCommandEnvelope request) {
        client.receipts.erase(request.requestId);
        if (!client.socket.enqueue_command(request) ||
            !until([&] { return client.receipts.contains(request.requestId); }, 120))
            return {};
        return client.receipts.at(request.requestId);
    }

    bool action(Client &client, Action action, Aim aim = {}, std::uint8_t slot = 0) {
        const auto receipt = send(client, client.request({action, aim, slot}));
        return receipt && receipt->status == CommandStatus::committed;
    }

    bool walk(Vec3 target, std::initializer_list<Client *> team, bool sprint = false, unsigned limit = 2300) {
        const auto near = [&](const Client &client) {
            if (const auto *player = client.self()) {
                const auto delta = target - player->feet;
                return std::hypot(delta.x, delta.z) < .28F && std::abs(delta.y) < .67F;
            }
            return false;
        };
        for (unsigned stepped = 0; stepped < limit; stepped += 6) {
            if (std::ranges::all_of(team, [&](const Client *client) { return near(*client); })) {
                for (auto *client : team)
                    if (!client->move({client->self()->aim})) return false;
                step(12);
                return true;
            }
            for (auto *client : team) {
                const auto *player = client->self();
                if (!player || client->own.health <= 0.F) return false;
                const auto delta = target - player->feet;
                const auto flat = Vec3{delta.x, 0.F, delta.z};
                const auto distance = length(flat);
                const auto aim = aimed(flat);
                if (!client->move({aim, near(*client) ? 0.F : std::clamp(distance * 2.F, .18F, 1.F),
                                   0.F, 0.F, sprint && distance > 2.F}))
                    return false;
            }
            step(6);
        }
        std::cerr << "Walk stalled at goal " << target.x << ',' << target.y << ',' << target.z << '\n';
        for (const auto *client : team) {
            if (const auto *player = client->self())
                std::cerr << "actor=" << player->actor << " feet=" << player->feet.x << ','
                          << player->feet.y << ',' << player->feet.z << " health=" << client->own.health << '\n';
        }
        return false;
    }

    bool use(Client &client, Vec3 point) { return action(client, Action::interact, aimed(point - client.own.eye)); }

  private:
    using Clock = std::chrono::steady_clock;
    std::unique_ptr<LocalHost> host_;
    Clock::time_point next_{};
    std::uint16_t port_{};
    std::uint64_t ticks_{};
};

TEST(CavernCampaignClient, RefusesInvalidInvitesAndAnAbsentLocalHost) {
    campaign::Client client;
    EXPECT_FALSE(client.connect("not an invite"));
    EXPECT_EQ(client.phase(), ClientPhase::failed);
    EXPECT_FALSE(client.send({Action::choose_discipline, {}, 2}));
    EXPECT_FALSE(client.connect("birch-invite://v0/127.0.0.1:38120/1"));
    EXPECT_FALSE(client.connect("birch-invite://v1/127.0.0.1:65536/1"));
    EXPECT_FALSE(client.connect("birch-invite://v1/0.0.0.0:38120/1"));
    EXPECT_FALSE(client.connect("birch-invite://v1/127.0.0.1:38120/0"));
    EXPECT_FALSE(client.connect("birch-invite://v1/example.invalid:38120/1"));
    EXPECT_FALSE(client.connect("birch-invite://v1/127.0.0.1:38120/ffffg"));
    EXPECT_EQ(client.phase(), ClientPhase::failed);

    std::uint16_t unusedPort{};
    {
        SessionScheduler scheduler({1, 1});
        SessionLoopbackServer listener(scheduler, {}, {});
        ASSERT_TRUE(listener.listen(0));
        unusedPort = listener.port();
    }
    (void)client.connect(birch::identity::encode_opaque_invite({"127.0.0.1", unusedPort, 1}));
    client.poll(campaign::Client::Clock::now() + std::chrono::seconds(12));
    EXPECT_EQ(client.phase(), ClientPhase::failed);
    EXPECT_NE(client.error().find("127.0.0.1:" + std::to_string(unusedPort)), std::string_view::npos);
    EXPECT_NE(client.error().find("only on the host PC"), std::string_view::npos);
    EXPECT_FALSE(client.public_view());
    EXPECT_FALSE(client.send({Action::interact}));
}

TEST(CavernCampaignClient, ReportsAdmissionReasonWithoutLeakingTheInvite) {
    for (const auto &[status, expected] : std::array{
             std::pair{AdmitStatus::rejected_invalid_invite, "rejected this invite"},
             std::pair{AdmitStatus::rejected_expired_invite, "expired"},
             std::pair{AdmitStatus::rejected_invite_exhausted, "use limit"},
             std::pair{AdmitStatus::rejected_session_full, "party is full"}}) {
        SessionScheduler scheduler({1, 1});
        SessionLoopbackServer listener(scheduler, [status](std::uint64_t, const std::string &) {
            return AdmitOutcome{status, std::nullopt};
        }, {});
        ASSERT_TRUE(listener.listen(0));
        campaign::Client client;
        ASSERT_TRUE(client.connect(birch::identity::encode_opaque_invite({"127.0.0.1", listener.port(), 0xabcdef})));
        for (unsigned n = 0; n < 500 && client.phase() == ClientPhase::connecting; ++n) {
            client.poll();
            listener.pump_and_step();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        ASSERT_EQ(client.phase(), ClientPhase::failed);
        EXPECT_NE(client.error().find(expected), std::string_view::npos) << client.error();
        EXPECT_EQ(client.error().find("abcdef"), std::string_view::npos);
    }
}

TEST(CavernCampaignClient, DistinguishesWorldDataTimeoutFromDroppedConnectionAfterAdmission) {
    for (const bool closePeer : {false, true}) {
        SessionScheduler scheduler({1, 1});
        const auto invite = scheduler.issue_invite();
        // Accept the player but withhold the first world snapshot.
        auto listener = std::make_unique<SessionLoopbackServer>(scheduler,
            [&](std::uint64_t token, const std::string &name) { return scheduler.admit_guest(token, name, 1); },
            SessionLoopbackServer::SnapshotBuilder{});
        ASSERT_TRUE(listener->listen(0));
        campaign::Client client;
        ASSERT_TRUE(client.connect(birch::identity::encode_opaque_invite({"127.0.0.1", listener->port(), invite.token})));
        for (unsigned n = 0; n < 500 && client.control_generation() == 0; ++n) {
            client.poll();
            listener->pump_and_step();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        ASSERT_GT(client.control_generation(), 0U);
        if (closePeer) {
            listener.reset();
            for (unsigned n = 0; n < 500 && client.phase() == ClientPhase::connecting; ++n) {
                client.poll();
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
        } else {
            client.poll(campaign::Client::Clock::now() + std::chrono::seconds(12));
        }
        ASSERT_EQ(client.phase(), ClientPhase::failed);
        EXPECT_NE(client.error().find(closePeer ? "ended before world data" : "timed out waiting for world data"),
                  std::string_view::npos) << client.error();
    }
}

TEST(CavernCampaignClient, JoinsAnExplicitNumericInterfaceWithAnAllowedPeer) {
    // Test a separate numeric interface without publishing an external port.
    // The same bind/advertise code accepts a routable address on a real host.
    EXPECT_TRUE(valid_ipv4_endpoint("192.0.2.1"));
    EXPECT_FALSE(valid_ipv4_endpoint("255.255.255.255"));
    EXPECT_FALSE(valid_ipv4_endpoint("224.0.0.1"));
    EXPECT_FALSE(valid_ipv4_endpoint(std::string_view{"127.0.0.1\0x", 11}));
    SessionScheduler scheduler({1, 1}), other({1, 1});
    const auto invite = scheduler.issue_invite();
    EXPECT_NE(invite.token, other.issue_invite().token);
    SessionLoopbackServer listener(scheduler,
        [&](std::uint64_t proof, const std::string &name) { return scheduler.admit_guest(proof, name, 1); },
        [&](SessionId) {
            return GameSnapshotWire{scheduler.snapshot_revision(), {1, 1},
                                    encode(PublicView{}), encode(OwnerView{.actor = 1})};
        });
    EXPECT_FALSE(listener.listen(0, "0.0.0.0"));
    EXPECT_FALSE(listener.listen(0, "127.0.0.2", "bad"));
    ASSERT_TRUE(listener.listen(0, "127.0.0.2", "127.0.0.1"));
    const auto address = birch::identity::encode_opaque_invite({"127.0.0.2", listener.port(), invite.token});
    campaign::Client client;
    ASSERT_TRUE(client.connect(address));
    for (unsigned n = 0; n < 500 && client.phase() == ClientPhase::connecting; ++n) {
        client.poll();
        listener.pump_and_step();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    ASSERT_EQ(client.phase(), ClientPhase::lobby) << client.error();
    ASSERT_TRUE(client.owner_view());
    EXPECT_EQ(client.owner_view()->actor, 1U);
    EXPECT_EQ(listener.connected_peer_count(), 1U);
    client.disconnect();
    for (unsigned n = 0; n < 500 && listener.connected_peer_count(); ++n) {
        listener.pump_and_step();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    EXPECT_EQ(listener.connected_peer_count(), 0U);
    EXPECT_GT(listener.total_bytes_in(), 0U);
    EXPECT_GT(listener.total_bytes_out(), 0U);
}

TEST(CavernCampaignClient, RejectsAnIncompatibleHostBaseline) {
    SessionScheduler scheduler({1, 1});
    const auto invite = scheduler.issue_invite();
    SessionLoopbackServer listener(scheduler,
        [&](std::uint64_t proof, const std::string &name) { return scheduler.admit_guest(proof, name, 1); },
        [&](SessionId) {
            return GameSnapshotWire{scheduler.snapshot_revision(), {1, 1}, {std::byte{1}}, {std::byte{1}}};
        });
    ASSERT_TRUE(listener.listen(0));
    campaign::Client client;
    ASSERT_TRUE(client.connect(birch::identity::encode_opaque_invite({"127.0.0.1", listener.port(), invite.token})));
    for (unsigned attempt = 0; attempt < 120 && client.phase() != ClientPhase::failed; ++attempt) {
        client.poll();
        listener.pump_and_step();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    EXPECT_EQ(client.phase(), ClientPhase::failed);
    EXPECT_FALSE(client.owner_view());
    EXPECT_FALSE(client.send({Action::choose_discipline, {}, 2}));
}

class ClockedCampaign : public testing::Test {
  protected:
    using Clock = campaign::Client::Clock;
    SessionScheduler scheduler{{1, 1}, {.defaultGraceTicks = 15 * kWorldTicksPerSecond}};
    std::vector<InputFrame> accepted;
    SessionId admittedSession{};
    SessionLoopbackServer listener{
        scheduler,
        [this](auto token, const auto &name) {
            auto result = scheduler.admit_guest(token, name, 1);
            if (result.grant)
                admittedSession = result.grant->session;
            return result;
        },
        [this](SessionId) {
            PublicView shared{.tick = scheduler.simulation_tick()};
            shared.players.push_back(
                {.actor = 1, .name = "Fixture", .connected = true, .discipline = 2});
            OwnerView owned{.actor = 1, .experience = 1371.75F, .discipline = 2};
            return GameSnapshotWire{
                scheduler.snapshot_revision(), {1, 1}, encode(shared), encode(owned)};
        },
        [this](SessionId, auto, auto bytes) {
            if (const auto frames = decode_inputs(bytes))
                accepted.insert(accepted.end(), frames->begin(), frames->end());
        }};
    campaign::Client client;
    Clock::time_point start;

    void SetUp() override {
        using namespace std::chrono_literals;
        ASSERT_TRUE(listener.listen(0));
        const auto address = birch::identity::encode_opaque_invite(
            {"127.0.0.1", listener.port(), scheduler.issue_invite().token});
        ASSERT_TRUE(client.connect(address));
        start = Clock::now();
        for (unsigned n = 0; n < 120 && client.phase() == ClientPhase::connecting; ++n) {
            client.pump_network(start);
            listener.pump_and_step();
            std::this_thread::sleep_for(1ms);
        }
        ASSERT_EQ(client.phase(), ClientPhase::playing) << client.error();
        client.set_controls(true);
        client.pump_inputs(start);
    }
};

TEST_F(ClockedCampaign, OrdersMotionByObservedTickAndPreservesAShortTap) {
    using namespace std::chrono_literals;
    // The first rendered frame arrives late. Only the edge's tick can pick
    // up the new motion; the two already elapsed ticks stay neutral.
    client.pump_network(start + 33ms);
    EXPECT_TRUE(client.take_inputs().empty());
    client.movement_edge(1, 0, true, start + 20ms);
    client.movement_edge(1, 0, false, start + 21ms);
    client.sample_motion({}, {}, start + 33ms);
    auto frames = client.take_inputs();
    ASSERT_EQ(frames.size(), 3U);
    EXPECT_EQ(frames[0].forward, 0);
    EXPECT_EQ(frames[1].forward, 0);
    EXPECT_GT(frames[2].forward, 0);
    client.pump_inputs(start + 42ms);
    auto released = client.take_inputs();
    ASSERT_EQ(released.size(), 2U);
    EXPECT_EQ(released[0].forward, 0);
    EXPECT_EQ(released[1].forward, 0);
    frames.insert(frames.end(), released.begin(), released.end());
    for (unsigned n = 0; n < 100 && accepted.size() < frames.size(); ++n) {
        listener.pump_and_step();
        std::this_thread::sleep_for(1ms);
    }
    EXPECT_EQ(encode_inputs(accepted), encode_inputs(frames));

    // A tap and one-shot action queued just before a focus change cannot
    // reappear when the game recaptures the keyboard.
    client.movement_edge(-1, 0, true, start + 43ms);
    client.movement_edge(-1, 0, false, start + 44ms);
    client.request_jump();
    client.set_controls(false);
    client.set_controls(true);
    client.pump_inputs(start + 51ms);
    released = client.take_inputs();
    ASSERT_EQ(released.size(), 1U);
    EXPECT_EQ(released.front().forward, 0);
    EXPECT_FALSE(released.front().jump);
}

TEST_F(ClockedCampaign, ReleaseAfterResumingControlsPreservesOnlyTheStick) {
    using namespace std::chrono_literals;
    client.set_controls(false);
    client.set_controls(true);
    client.sample_motion({.right = .6F}, {.forward = true, .right = true}, start + 1ms);
    client.movement_edge(1, 0, false, start + 2ms);
    client.movement_edge(0, 1, false, start + 3ms);
    client.sample_motion({.right = .6F}, {}, start + 20ms);
    const auto frames = client.take_inputs();
    ASSERT_EQ(frames.size(), 2U);
    for (const auto &frame : frames) {
        EXPECT_EQ(frame.forward, 0);
        EXPECT_NEAR(frame.motion().right, .6F, .01F);
    }
}

TEST_F(ClockedCampaign, SnapshotTimeoutResumesProgressWithFreshControl) {
    using namespace std::chrono_literals;
    const auto generation = client.control_generation();
    const auto last = client.last_snapshot_poll();
    client.set_motion({{}, 1.F});
    client.pump_network(last + 3s);
    EXPECT_EQ(client.phase(), ClientPhase::playing);
    client.pump_network(last + 3s + 1ms);
    ASSERT_EQ(client.phase(), ClientPhase::reconnecting);
    for (unsigned n = 0; n < 120 && client.phase() == ClientPhase::reconnecting; ++n) {
        listener.pump_and_step();
        client.poll(last + 3300ms + n * 1ms);
        std::this_thread::sleep_for(1ms);
    }
    ASSERT_EQ(client.phase(), ClientPhase::playing) << client.error();
    EXPECT_EQ(client.control_generation(), generation + 1);
    ASSERT_TRUE(client.owner_view());
    EXPECT_EQ(client.owner_view()->actor, 1U);
    EXPECT_FLOAT_EQ(client.owner_view()->experience, 1371.75F);
    client.pump_inputs(last + 3600ms);
    const auto fresh = client.take_inputs();
    ASSERT_FALSE(fresh.empty());
    EXPECT_EQ(fresh.front().sequence, 1U);
    EXPECT_TRUE(std::ranges::none_of(fresh, [](const auto &frame) { return frame.forward != 0; }));
}

TEST_F(ClockedCampaign, EstablishedResumeSurvivesSlowHostReply) {
    using namespace std::chrono_literals;
    const auto generation = client.control_generation();
    ASSERT_TRUE(client.reconnect());
    // The host consumes the proof before stepping the simulation. Hold
    // its reply in the send queue while advancing only the client clock.
    bool delayed = false;
    for (unsigned i = 0; i < 120 && !delayed; ++i) {
        client.pump_network(start + 250ms + i * 1ms);
        listener.pump_and_step([&](GrowthTick) {
            if (scheduler.session_control_generation(admittedSession) == generation + 1) {
                delayed = true;
                client.pump_network(start + 3350ms);
            }
        });
        std::this_thread::sleep_for(1ms);
    }
    ASSERT_TRUE(delayed);
    ASSERT_EQ(client.phase(), ClientPhase::reconnecting);
    for (unsigned i = 0; i < 120 && client.phase() == ClientPhase::reconnecting; ++i) {
        listener.pump_and_step();
        client.pump_network(start + 3351ms + i * 1ms);
        std::this_thread::sleep_for(1ms);
    }
    ASSERT_EQ(client.phase(), ClientPhase::playing) << client.error();
    EXPECT_EQ(client.control_generation(), generation + 1);
    ASSERT_TRUE(client.owner_view());
    EXPECT_EQ(client.owner_view()->actor, 1U);
    EXPECT_FLOAT_EQ(client.owner_view()->experience, 1371.75F);
}

TEST_F(ClockedCampaign, SilentReconnectStopsAtTenSeconds) {
    using namespace std::chrono_literals;
    ASSERT_TRUE(client.reconnect());
    // Do not pump the authoritative listener. The TCP handshake can succeed
    // but it cannot deliver a baseline from a stalled host.
    client.pump_network(start + 250ms);
    client.pump_network(start + 3250ms);
    client.pump_network(start + 6250ms);
    client.pump_network(start + 9999ms);
    EXPECT_EQ(client.phase(), ClientPhase::reconnecting);
    client.pump_network(start + 10s);
    EXPECT_EQ(client.phase(), ClientPhase::failed);
    EXPECT_FALSE(client.send({Action::attack}));
}

TEST(CavernCampaignTransport, KeepsCompleteGrantOnCloseAndCorrelatesWithoutAnIdentity) {
    using namespace std::chrono_literals;
    SessionScheduler scheduler({1, 1});
    const auto invite = scheduler.issue_invite();
    const auto admit = [&](auto token, const auto &name) {
        return scheduler.admit_guest(token, name, 1);
    };
    std::vector<ConnectionObservation> observed;
    auto server = std::make_unique<SessionLoopbackServer>(
        scheduler, admit, SessionLoopbackServer::SnapshotBuilder{},
        SessionLoopbackServer::InputCallback{},
        [&](const auto &event) { observed.push_back(event); });
    ASSERT_TRUE(server->listen(0));
    SessionLoopbackClient client;
    ASSERT_TRUE(client.connect_nonblocking("127.0.0.1", server->port()));
    constexpr std::uint64_t connection = 1834411;
    ASSERT_TRUE(client.enqueue_connection_number(connection));
    ASSERT_TRUE(client.enqueue_join(invite.token, "Private name"));
    for (unsigned n = 0; n < 100 && observed.empty(); ++n) {
        client.pump_io();
        server->pump_and_step();
        std::this_thread::sleep_for(1ms);
    }
    ASSERT_EQ(observed.size(), 1U);
    EXPECT_EQ(observed.front().number, connection);
    EXPECT_EQ(observed.front().event, ConnectionEvent::admitted);
    server.reset();
    for (unsigned n = 0; n < 100 && client.is_connected(); ++n) {
        client.pump_io();
        std::this_thread::sleep_for(1ms);
    }
    ASSERT_FALSE(client.is_connected());
    const auto frame = client.poll_frame();
    ASSERT_TRUE(frame);
    EXPECT_EQ(frame->type, kMsgControlGrant);
    const auto grant = decode_control_grant(frame->body);
    ASSERT_TRUE(grant);
    EXPECT_EQ(grant->actorId, 1U);
    EXPECT_FALSE(client.poll_frame());
}

TEST(CavernCampaignTransport, ResumeProofExpiresAfterFifteenHostSeconds) {
    constexpr auto grace = 15 * kWorldTicksPerSecond;
    for (const auto wait : {grace - 1, grace, grace + 1, grace + 2}) {
        SessionScheduler scheduler({1, 1}, {.defaultGraceTicks = grace});
        const auto admitted = scheduler.admit_guest(scheduler.issue_invite().token, "Fixture", 19);
        ASSERT_TRUE(admitted.grant);
        const auto grant = *admitted.grant;
        ASSERT_TRUE(scheduler.mark_disconnected(grant.session));
        for (GrowthTick tick = 0; tick < wait; ++tick)
            (void)scheduler.step_host_tick();
        const auto resumed = scheduler.resume_session(grant.session, grant.resumeProof.token);
        if (wait <= grace) {
            ASSERT_EQ(resumed.status, ResumeStatus::resumed);
            ASSERT_TRUE(resumed.grant);
            EXPECT_EQ(resumed.grant->actorId, grant.actorId);
            EXPECT_EQ(scheduler.resume_session(grant.session, grant.resumeProof.token).status,
                      ResumeStatus::rejected_unauthorized);
        } else {
            EXPECT_FALSE(resumed.grant);
            // At the first expired tick resume itself retires the session.
            // On the following tick the scheduler has already swept it.
            EXPECT_EQ(resumed.status, wait == grace + 1
                                          ? ResumeStatus::rejected_expired_grace
                                          : ResumeStatus::rejected_permanently_detached);
        }
    }
}

TEST(CavernCampaignClient, StopsOnFocusLossAndResumesTheSameActor) {
    using ProductionClient = campaign::Client;
    LocalHost host(path_from_utf8(CAVERN_CAMPAIGN_PACK_DIR), path_from_utf8(CAVERN_CAMPAIGN_ASSETS));
    const auto startLimit = ProductionClient::Clock::now() + std::chrono::seconds(30);
    while (!host.ready() && ProductionClient::Clock::now() < startLimit) {
        host.pump_loading();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    ASSERT_TRUE(host.listen(0));
    EXPECT_FALSE(host.issue_account_ticket(42, "Not an account"));
    const auto invite = birch::identity::encode_opaque_invite({"127.0.0.1", host.port(), host.issue_invite().token});
    ProductionClient a, b;
    ASSERT_TRUE(a.connect(invite, "Ash-4 T_7"));
    ASSERT_TRUE(b.connect(invite, "Broken\nName")); // A custom client can bypass the join form.
    auto clock = ProductionClient::Clock::now();
    const auto step = [&](unsigned count) {
        for (unsigned n = 0; n < count; ++n) {
            clock += std::chrono::microseconds(8333);
            a.poll(clock);
            b.poll(clock);
            host.step();
            a.poll(clock);
            b.poll(clock);
            if (n % 24 == 0) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    };
    step(48);
    ASSERT_EQ(a.phase(), ClientPhase::lobby) << a.error();
    ASSERT_EQ(b.phase(), ClientPhase::lobby) << b.error();
    const auto selection = a.send({Action::choose_discipline, {}, 2});
    ASSERT_TRUE(selection);
    ASSERT_TRUE(b.send({Action::choose_discipline, {}, 2}));
    step(48);
    ASSERT_EQ(a.phase(), ClientPhase::playing) << a.error();
    ASSERT_EQ(b.phase(), ClientPhase::playing) << b.error();
    ASSERT_NE(a.owner_view()->actor, b.owner_view()->actor);
    EXPECT_FALSE(a.public_view()->accountSession);
    const auto actor = a.owner_view()->actor;
    const auto generation = a.control_generation();
    const auto initial = a.owner_view()->eye;
    const Aim alongAisle{1.5707963F, 0.F};
    a.set_controls(true);
    a.set_motion({alongAisle, 1.F});
    step(32);
    ASSERT_GT(lengthSquared(a.owner_view()->eye - initial), .04F);
    a.set_controls(false);
    a.set_motion({alongAisle, 1.F});
    EXPECT_FALSE(a.send({Action::jump, alongAisle}));
    step(30);
    const auto stopped = a.owner_view()->eye;
    step(30);
    EXPECT_LT(lengthSquared(a.owner_view()->eye - stopped), .0025F);
    a.set_controls(true);
    step(18);
    EXPECT_LT(lengthSquared(a.owner_view()->eye - stopped), .0025F);
    a.set_motion({Aim{1.22F, .14F}});
    step(25);
    const auto other = std::ranges::find(b.public_view()->players, actor, &PlayerView::actor);
    ASSERT_NE(other, b.public_view()->players.end());
    EXPECT_EQ(other->name, "Ash-4 T_7");
    const auto guest = std::ranges::find(a.public_view()->players, b.owner_view()->actor, &PlayerView::actor);
    ASSERT_NE(guest, a.public_view()->players.end());
    EXPECT_EQ(guest->name, "Adventurer");
    EXPECT_NEAR(other->aim.yaw, 1.22F, .001F);
    EXPECT_NEAR(other->aim.pitch, .14F, .001F);
    ASSERT_TRUE(a.reconnect());
    EXPECT_EQ(a.phase(), ClientPhase::reconnecting);
    EXPECT_FALSE(a.send({Action::attack, alongAisle}));
    step(48);
    ASSERT_EQ(a.phase(), ClientPhase::playing) << a.error();
    EXPECT_EQ(a.owner_view()->actor, actor);
    EXPECT_GT(a.control_generation(), generation);
    const auto resumed = std::ranges::find(b.public_view()->players, actor, &PlayerView::actor);
    ASSERT_NE(resumed, b.public_view()->players.end());
    EXPECT_TRUE(resumed->connected);
    EXPECT_EQ(resumed->name, "Ash-4 T_7");
    ASSERT_TRUE(a.replay(*selection));
    step(20);
    ASSERT_TRUE(a.receipt(*selection));
    EXPECT_TRUE(a.receipt(*selection)->replayed);
    EXPECT_EQ(a.receipt(*selection)->status, CommandStatus::committed);
    EXPECT_EQ(a.owner_view()->items, std::vector<std::string>{"danger_wand"});
    EXPECT_EQ(b.phase(), ClientPhase::playing);
    EXPECT_EQ(host.connected_peers(), 2U);
    EXPECT_TRUE(host.take_progress_events().empty());

    // Unlike a lost connection, a return keeps sending input frames. They
    // must not let the owner steer or suspend the host's airborne motor.
    b.set_controls(true);
    b.request_jump();
    step(24);
    ASSERT_TRUE(b.owner_view()->motion);
    ASSERT_FALSE(b.owner_view()->motion->grounded);
    ASSERT_TRUE(b.send({Action::travel_orb, alongAisle}));
    step(18);
    ASSERT_TRUE(b.owner_view()->travelPending);
    (void)b.take_inputs();
    b.set_controls(true);
    b.set_motion({alongAisle, 1.F, 1.F, 1.F, true, true});
    b.request_jump();
    b.request_slide();
    step(72);
    const auto frames = b.take_inputs();
    ASSERT_FALSE(frames.empty());
    EXPECT_TRUE(std::ranges::all_of(frames, [](const InputFrame &f) {
        return !f.forward && !f.right && !f.vertical && !f.jump && !f.slide && !f.sprint && !f.sweepHeld;
    }));
    EXPECT_TRUE(b.owner_view()->travelPending);
    ASSERT_TRUE(b.owner_view()->motion);
    EXPECT_TRUE(b.owner_view()->motion->grounded);
    step(60);
    EXPECT_FALSE(b.owner_view()->travelPending);
    const auto returned = std::ranges::find(b.public_view()->players, b.owner_view()->actor, &PlayerView::actor);
    ASSERT_NE(returned, b.public_view()->players.end());
    EXPECT_NEAR(returned->aim.yaw, starterYaw, .001F);

    ProductionClient third;
    ASSERT_TRUE(third.connect(invite, "Three"));
    for (unsigned n = 0; n < 120 && third.phase() == ClientPhase::connecting; ++n) {
        third.poll();
        host.step();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    EXPECT_EQ(third.phase(), ClientPhase::failed);
    EXPECT_NE(third.error().find("party is full"), std::string_view::npos);
}

TEST(CavernCampaignClient, AccountHostAdmitsFiveIntoBrookAndRefusesSixth) {
    static_assert(maxAccountParty == 5 && maxParty == 2);
    LocalHost host(path_from_utf8(CAVERN_CAMPAIGN_PACK_DIR), path_from_utf8(CAVERN_CAMPAIGN_ASSETS),
                   AdmissionMode::accountPipe);
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(30);
    while (!host.ready() && std::chrono::steady_clock::now() < deadline) {
        host.pump_loading();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    ASSERT_TRUE(host.listen(0));
    std::array<campaign::Client, maxAccountParty> players;
    for (std::size_t i = 0; i < players.size(); ++i) {
        const auto ticket = host.issue_account_ticket(i % 2 ? 0 : 100 + i, "Caver " + std::to_string(i), {}, i==0);
        ASSERT_TRUE(ticket);
        ASSERT_TRUE(players[i].connect(birch::identity::encode_opaque_invite(
            {"127.0.0.1", host.port(), ticket->token}), "Ignored"));
    }
    const auto pump = [&] {
        for (auto &player : players) player.poll();
        host.step();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    };
    const auto all = [&](ClientPhase phase) {
        return std::ranges::all_of(players, [phase](const auto &p) { return p.phase() == phase; });
    };
    for (unsigned i = 0; i < 300 && !all(ClientPhase::lobby); ++i) pump();
    ASSERT_TRUE(all(ClientPhase::lobby));
    EXPECT_EQ(host.runtime_state().brook, 0U);
    EXPECT_EQ(host.runtime_state().cave, 0U);
    for (auto &player : players) ASSERT_TRUE(player.send({Action::choose_discipline, {}, 2}));
    for (unsigned i = 0; i < 300; ++i) {
        pump();
        if (all(ClientPhase::playing) && std::ranges::all_of(players, [](const auto &p) {
            return p.public_view()->players.size() == maxAccountParty;
        })) break;
    }
    ASSERT_TRUE(all(ClientPhase::playing));
    EXPECT_EQ(host.runtime_state().brook, maxAccountParty);
    EXPECT_EQ(host.runtime_state().cave, 0U);
    for (const auto &player : players) {
        const auto &view = *player.public_view();
        ASSERT_EQ(view.area, Area::brook);
        ASSERT_EQ(view.players.size(), maxAccountParty);
        for (std::size_t i = 0; i < players.size(); ++i) {
            const auto it = std::ranges::find(view.players, players[i].owner_view()->actor, &PlayerView::actor);
            ASSERT_NE(it, view.players.end());
            EXPECT_TRUE(it->connected);
            EXPECT_EQ(it->name, "Caver " + std::to_string(i));
            EXPECT_EQ(it->discordVerified, i % 2 == 0);
            for (const auto &peer : view.players)
                if (peer.actor != it->actor) EXPECT_GT(length(peer.feet - it->feet), .6F);
        }
    }
    const auto selected = host.take_progress_events();
    ASSERT_EQ(selected.size(), 3U);
    for (const auto &event : selected) {
        EXPECT_EQ(event.progress.discipline, 2U);
        EXPECT_EQ(event.progress.experience, 0.F);
        EXPECT_TRUE(valid_place(event.progress.place));
        EXPECT_EQ(event.progress.place.area, 1U);
    }
    EXPECT_FALSE(host.issue_account_ticket(0,"Guest",{},true));
    for (std::size_t i=0; i<players.size(); ++i) {
        const auto &owned = players[i].owner_view()->items;
        EXPECT_EQ(std::ranges::find(owned,magicWand.id)!=owned.end(), i==0);
        EXPECT_EQ(std::ranges::find(owned,dungeonWeaponIds[0]),owned.end());
        players[i].set_controls(true);
        ASSERT_TRUE(players[i].send({Action::select_slot,{},0}));
    }
    for (unsigned tick=0; tick<30; ++tick) pump();
    ASSERT_EQ(players[0].owner_view()->heldItem,magicWand.id);
    for (std::size_t i=1; i<players.size(); ++i)
        EXPECT_NE(players[i].owner_view()->heldItem,magicWand.id);
    const auto start = players[0].owner_view()->eye;
    const auto neighbor = players[1].owner_view()->eye;
    const auto mana = players[0].owner_view()->resourceCurrent;
    const auto health = players[0].owner_view()->health;
    ASSERT_TRUE(players[0].send({Action::attack,{0.F,.65F}}));
    for (unsigned tick=0; tick<110; ++tick) pump();
    EXPECT_GT(players[0].owner_view()->eye.z-start.z,1.F);
    EXPECT_LT(length(players[1].owner_view()->eye-neighbor),.05F);
    EXPECT_EQ(players[0].owner_view()->health,health);
    EXPECT_EQ(players[0].owner_view()->resourceCurrent,mana);
    const auto extra = host.issue_account_ticket(1000, "Six");
    ASSERT_TRUE(extra);
    campaign::Client sixth;
    ASSERT_TRUE(sixth.connect(birch::identity::encode_opaque_invite({"127.0.0.1", host.port(), extra->token})));
    for (unsigned i = 0; i < 300 && sixth.phase() == ClientPhase::connecting; ++i) {
        sixth.poll();
        pump();
    }
    EXPECT_EQ(sixth.phase(), ClientPhase::failed);
    EXPECT_NE(sixth.error().find("party is full"), std::string_view::npos);
    EXPECT_EQ(host.connected_peers(), maxAccountParty);
    EXPECT_TRUE(all(ClientPhase::playing));
}

TEST(CavernCampaignClient, ColdCaveLoginRestoresPoseAndExitAndSavesTheLastTurnOnDisconnect) {
    LocalHost host(path_from_utf8(CAVERN_CAMPAIGN_PACK_DIR), path_from_utf8(CAVERN_CAMPAIGN_ASSETS),
                   AdmissionMode::accountPipe);
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(30);
    while (!host.ready() && std::chrono::steady_clock::now() < deadline) {
        host.pump_loading();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    ASSERT_TRUE(host.ready() && host.listen(0));
    // Do not send any neutral input while waiting. The restored orientation
    // must come from the server, including when a remote column needs loading.
    const auto wait = [&](Client &client, auto ready) {
        for (unsigned n = 0; n < 1600; ++n) {
            client.poll();
            if (ready()) return true;
            host.step();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return false;
    };
    const auto login = [&](Client &client, std::uint64_t id, const AccountProgress &saved) {
        const auto ticket = host.issue_account_ticket(id, "Cave Scout", saved);
        return ticket && client.socket.connect_nonblocking("127.0.0.1", host.port()) &&
               client.socket.enqueue_join(ticket->token, "Ignored") && wait(client, [&] {
                   return client.self() && !client.own.travelPending && client.shared.area == Area::cave;
               });
    };
    const auto bank = starter_exit_waypoints()[1];
    const AccountProgress saved{2, 83.375F, {17, Rewards::bow, 1800000000},
                                {2, 1, knockwater::route[6], 1.25F, -.375F, bank, -.75F, .125F}};
    Client first;
    ASSERT_TRUE(login(first, 123, saved));
    const auto runtime = host.runtime_state();
    EXPECT_EQ(runtime.brook, 0U);
    EXPECT_EQ(runtime.cave, 1U);
    EXPECT_EQ(runtime.generation, first.shared.expedition.generation);
    EXPECT_EQ(runtime.attempt, first.shared.expedition.attempt);
    EXPECT_EQ(runtime.openings, first.shared.expedition.openings);
    EXPECT_EQ(runtime.phase, first.shared.expedition.phase);
    EXPECT_EQ(runtime.complete, first.shared.expedition.complete);
    EXPECT_TRUE(first.self()->discordVerified);
    EXPECT_EQ(first.own.discipline, saved.discipline);
    EXPECT_EQ(first.own.experience, saved.experience);
    EXPECT_EQ(first.own.bag.saved, saved.rewards);
    EXPECT_EQ(first.own.personal.checkpoint, 1U);
    EXPECT_LT(length(first.self()->feet - saved.place.feet), .01F);
    EXPECT_FLOAT_EQ(first.self()->aim.yaw, saved.place.yaw);
    EXPECT_FLOAT_EQ(first.self()->aim.pitch, saved.place.pitch);

    // Change only facing between the staggered five-second writes. A closed
    // socket must flush this change before the reconnect grace period ends.
    constexpr Aim turn{-.625F, .25F};
    ASSERT_TRUE(first.move({turn}) && first.send_input());
    ASSERT_TRUE(wait(first, [&] { return first.self() && first.self()->aim.yaw == turn.yaw; }));
    EXPECT_TRUE(host.take_progress_events().empty());
    first.socket.disconnect();
    for (unsigned i = 0; i < 120 && host.connected_peers(); ++i) {
        host.step();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    ASSERT_EQ(host.connected_peers(), 0U);
    EXPECT_EQ(host.runtime_state().cave, 0U);
    const auto events = host.take_progress_events();
    ASSERT_EQ(events.size(), 1U);
    EXPECT_EQ(events.front().discordId, 123U);
    const auto &logout = events.front().progress;
    EXPECT_EQ(logout.discipline, saved.discipline);
    EXPECT_EQ(logout.experience, saved.experience);
    EXPECT_EQ(logout.rewards, saved.rewards);
    auto turned = saved.place;
    turned.feet = first.self()->feet;
    turned.yaw = turn.yaw;
    turned.pitch = turn.pitch;
    EXPECT_EQ(logout.place, turned);

    // The Hanging Wood folds back toward the entrance. With all crossings
    // closed, the entrance is nearer here than the last accessible checkpoint.
    auto blocked = saved;
    blocked.place.feet = knockwater::route[39];
    blocked.place.checkpoint = 4;
    Client returningPlayer;
    ASSERT_TRUE(login(returningPlayer, 456, blocked));
    EXPECT_FALSE(returningPlayer.shared.expedition.openings);
    EXPECT_EQ(returningPlayer.own.personal.checkpoint, 0U);
    EXPECT_LT(length(returningPlayer.self()->feet - knockwater::spawn), .01F);
    EXPECT_FLOAT_EQ(returningPlayer.self()->aim.yaw, knockwater::spawnYaw);
    EXPECT_FLOAT_EQ(returningPlayer.self()->aim.pitch, 0.F);
    const auto exit = returningPlayer.request({Action::interact,
        aimed(knockwater::exit + Vec3{0.F, 1.23F, 0.F} - returningPlayer.own.eye)});
    ASSERT_TRUE(returningPlayer.socket.enqueue_command(exit));
    ASSERT_TRUE(wait(returningPlayer, [&] {
        return returningPlayer.shared.area == Area::brook && returningPlayer.self() && !returningPlayer.own.travelPending;
    }));
    EXPECT_LT(length(returningPlayer.self()->feet - bank), .01F);
    EXPECT_EQ(host.runtime_state().brook, 1U);
    EXPECT_EQ(host.runtime_state().cave, 0U);
    EXPECT_FLOAT_EQ(returningPlayer.self()->aim.yaw, saved.place.returnYaw);
    EXPECT_FLOAT_EQ(returningPlayer.self()->aim.pitch, saved.place.returnPitch);
    EXPECT_EQ(returningPlayer.own.experience, saved.experience);
    EXPECT_EQ(returningPlayer.own.bag.saved, saved.rewards);
    const auto returned = host.take_progress_events();
    ASSERT_EQ(returned.size(), 1U);
    EXPECT_EQ(returned.front().discordId, 456U);
    EXPECT_EQ(returned.front().progress.place.area, 1U);
    EXPECT_TRUE(valid_place(returned.front().progress.place));
    EXPECT_LT(length(returned.front().progress.place.feet - bank), .01F);

    // A character who logs out swimming in the Swallow must be able to
    // climb the downstream bank through ordinary network input on return.
    auto wet = saved;
    wet.place.feet = {97.5F, 157.2F, 105.66F};
    Client swimmer;
    ASSERT_TRUE(login(swimmer, 789, wet));
    EXPECT_EQ(host.runtime_state().brook, 1U);
    EXPECT_EQ(host.runtime_state().cave, 1U);
    ASSERT_LT(length(swimmer.self()->feet - wet.place.feet), .15F);
    ASSERT_TRUE(swimmer.move({.right = 1.F, .vertical = 1.F}));
    bool swam = false;
    for (int i = 0; i < 300; ++i) {
        ASSERT_TRUE(swimmer.send_input());
        swimmer.poll();
        host.step();
        if (i % 12 == 0) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        if (const auto &m = swimmer.own.motion) {
            swam |= m->water == static_cast<std::uint8_t>(WaterMovement::swimming);
            if (m->grounded && m->feet.x > 100.3F) break;
        }
    }
    ASSERT_TRUE(swimmer.own.motion);
    EXPECT_TRUE(swam);
    EXPECT_GT(swimmer.own.motion->feet.x, 100.3F);
    EXPECT_TRUE(swimmer.own.motion->grounded);
}

TEST(CavernCampaignClient, PackagedAccountPipeSavesConnectedPlayerAndRestoresOnRestart) {
    const auto invitation = private_test_argument("CAVERN_FIXTURE_INVITE");
    if (invitation.empty())
        GTEST_SKIP() << "Launched by the headless account-service fixture.";
    const auto invite = birch::identity::decode_opaque_invite(invitation);
    ASSERT_TRUE(invite.has_value());
    ASSERT_EQ(invite->host, "127.0.0.1");
    Client client;
    ASSERT_TRUE(client.socket.connect_nonblocking(invite->host, invite->port));
    ASSERT_TRUE(client.socket.enqueue_join(invite->inviteToken, "Fixture"));
    const auto started = std::chrono::steady_clock::now();
    const auto wait = [&](auto predicate) {
        while (std::chrono::steady_clock::now() - started < std::chrono::seconds(12)) {
            client.poll();
            if (predicate()) return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(3));
        }
        return false;
    };
    ASSERT_TRUE(wait([&] { return client.self() && !client.own.travelPending; }));
    EXPECT_TRUE(client.self()->discordVerified);
    EXPECT_EQ(client.own.discipline, 2U);
    EXPECT_FLOAT_EQ(client.own.experience, 83.375F);
    EXPECT_EQ(client.own.bag.saved.coins, 17U);
    EXPECT_EQ(client.shared.area, Area::brook);
    constexpr Aim fixtureTurn{-.625F, .25F};
    if (private_test_argument("CAVERN_FIXTURE_RESUME") == "1") {
        EXPECT_FLOAT_EQ(client.self()->aim.yaw, fixtureTurn.yaw);
        EXPECT_FLOAT_EQ(client.self()->aim.pitch, fixtureTurn.pitch);
        std::cout << "CAVERN_FIXTURE_RESTORED" << std::endl;
    } else {
        ASSERT_TRUE(client.move({fixtureTurn}) && client.send_input());
        ASSERT_TRUE(wait([&] { return client.self() && client.self()->aim.yaw == fixtureTurn.yaw; }));
        std::cout << "CAVERN_FIXTURE_MOVED" << std::endl;
    }
    // The account fixture sends STOP while this socket is still connected.
    EXPECT_TRUE(wait([&] { return !client.socket.is_connected(); }));
}

TEST(CavernCampaignClient, PrivateAccountTicketsAreSingleUseBoundedAndHoldTheSlotThroughGrace) {
    LocalHost host(path_from_utf8(CAVERN_CAMPAIGN_PACK_DIR), path_from_utf8(CAVERN_CAMPAIGN_ASSETS),
                   AdmissionMode::accountPipe);
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(30);
    while (!host.ready() && std::chrono::steady_clock::now() < deadline) {
        host.pump_loading();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    ASSERT_TRUE(host.ready());
    EXPECT_FALSE(host.listen(38120));
    EXPECT_FALSE(host.listen(0, "127.0.0.2"));
    EXPECT_FALSE(host.listen(0, "127.0.0.1", "127.0.0.1"));
    ASSERT_TRUE(host.listen(0));
    EXPECT_THROW((void)host.issue_invite(), std::logic_error);
    constexpr auto id = 123456789012345678ULL;
    EXPECT_FALSE(host.issue_account_ticket(id, "Bad\nName"));
    EXPECT_FALSE(host.issue_account_ticket(0, "Guest", AccountProgress{1, 50.F}));
    for (const auto invalid : std::array{
             AccountProgress{0, 0.F}, AccountProgress{4, 0.F}, AccountProgress{1, -1.F},
             AccountProgress{2, experienceRange.maximum + 1.F},
             AccountProgress{2, std::numeric_limits<float>::quiet_NaN()},
             AccountProgress{3, std::numeric_limits<float>::infinity()}})
        EXPECT_FALSE(host.issue_account_ticket(id, "Invalid", invalid));
    const auto ticket = host.issue_account_ticket(id, "Hearth 8");
    const auto sibling = host.issue_account_ticket(id, "Other");
    ASSERT_TRUE(ticket && sibling);
    EXPECT_EQ(ticket->maxUses, 1U);
    EXPECT_EQ(ticket->expiresAtTick, 30 * kWorldTicksPerSecond);
    const auto login = [&](campaign::Client &client, std::uint64_t token) {
        if (!client.connect(birch::identity::encode_opaque_invite({"127.0.0.1", host.port(), token}), "Imposter"))
            return ClientPhase::idle;
        for (unsigned n = 0; n < 200 && client.phase() == ClientPhase::connecting; ++n) {
            client.poll();
            host.step();
            if (n % 10 == 0) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return client.phase();
    };
    campaign::Client player, replay, race;
    ASSERT_EQ(login(player, ticket->token), ClientPhase::lobby);
    ASSERT_TRUE(player.public_view()->accountSession);
    ASSERT_EQ(login(replay, ticket->token), ClientPhase::failed);
    ASSERT_EQ(login(race, sibling->token), ClientPhase::failed);
    EXPECT_FALSE(host.issue_account_ticket(id, "Second login"));
    player.disconnect();
    for (unsigned i = 0; i < 120 && host.connected_peers(); ++i) {
        host.step();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    ASSERT_EQ(host.connected_peers(), 0U);
    EXPECT_FALSE(host.issue_account_ticket(id, "During grace"));
    const auto stale = host.issue_account_ticket(0, "Guest");
    ASSERT_TRUE(stale);
    for (unsigned i = 1; i < 32; ++i) ASSERT_TRUE(host.issue_account_ticket(0, "Guest"));
    EXPECT_FALSE(host.issue_account_ticket(0, "Limit"));
    for (unsigned i = 0; i <= 30 * kWorldTicksPerSecond; ++i) host.step();
    campaign::Client expired;
    EXPECT_EQ(login(expired, stale->token), ClientPhase::failed);
    EXPECT_TRUE(host.take_progress_events().empty()); // Left without selecting a class.

    // Restore before the first baseline. A zero-XP save is just as real as
    // one with fractional XP, and neither restoration is itself a reward.
    constexpr AccountProgress saved{3, 1371.75F, {17, Rewards::bow, 1800000000}};
    const auto returning = host.issue_account_ticket(id, "Fresh login", saved);
    const auto zero = host.issue_account_ticket(id + 1, "Ranger", AccountProgress{1, 0.F});
    ASSERT_TRUE(returning && zero);
    campaign::Client warrior, ranger;
    ASSERT_EQ(login(warrior, returning->token), ClientPhase::playing);
    ASSERT_EQ(warrior.public_view()->players.size(), 1U);
    EXPECT_TRUE(warrior.public_view()->players.front().discordVerified);
    EXPECT_EQ(warrior.owner_view()->discipline, saved.discipline);
    EXPECT_EQ(warrior.owner_view()->experience, saved.experience);
    EXPECT_EQ(warrior.owner_view()->items.size(), 2U);
    EXPECT_EQ(warrior.owner_view()->bag.saved, saved.rewards);
    EXPECT_EQ(warrior.owner_view()->health, warrior.owner_view()->maximumHealth);
    EXPECT_FALSE(warrior.send({Action::choose_discipline, {}, 1}));
    ASSERT_EQ(login(ranger, zero->token), ClientPhase::playing);
    EXPECT_EQ(ranger.owner_view()->experience, 0.F);
    EXPECT_EQ(ranger.owner_view()->discipline, 1U);
    EXPECT_EQ(ranger.owner_view()->items, std::vector<std::string>{"danger_bow"});
    // 1,371.75 saved XP now yields level 5 on the host and the client.
    EXPECT_EQ(progression(warrior.owner_view()->experience).level, 5U);
    EXPECT_FLOAT_EQ(warrior.owner_view()->maximumHealth, 121.F * 1.4F);
    EXPECT_FLOAT_EQ(ranger.owner_view()->maximumHealth, 110.F);
    EXPECT_TRUE(host.take_progress_events().empty());

    warrior.disconnect();
    ranger.disconnect();
    for (unsigned i = 0; i < 120 && host.connected_peers(); ++i) {
        host.step();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    ASSERT_EQ(host.connected_peers(), 0U);
    const auto migrated = host.take_progress_events();
    ASSERT_EQ(migrated.size(), 2U);
    const auto first = std::ranges::find(migrated, id, &AccountProgressEvent::discordId);
    const auto returningPlayer = std::ranges::find(migrated, id + 1, &AccountProgressEvent::discordId);
    ASSERT_NE(first, migrated.end());
    ASSERT_NE(returningPlayer, migrated.end());
    EXPECT_EQ(first->progress.discipline, saved.discipline);
    EXPECT_EQ(first->progress.experience, saved.experience);
    EXPECT_EQ(first->progress.rewards, saved.rewards);
    EXPECT_EQ(returningPlayer->progress.discipline, 1U);
    EXPECT_EQ(returningPlayer->progress.experience, 0.F);
    EXPECT_EQ(returningPlayer->progress.rewards, Rewards{});
    for (const auto &event : migrated) {
        EXPECT_EQ(event.progress.place.area, 1U);
        EXPECT_TRUE(valid_place(event.progress.place));
    }
    for (unsigned i = 0; i <= 15 * kWorldTicksPerSecond; ++i) host.step();
    EXPECT_FALSE(host.issue_account_ticket(id, "Wrong class", AccountProgress{1, 0.F}));
    const auto oldDisk = host.issue_account_ticket(id, "Rejoining", AccountProgress{3, 17.F});
    const auto capped = host.issue_account_ticket(id + 2, "Mage", AccountProgress{2, experienceRange.maximum});
    ASSERT_TRUE(oldDisk && capped);
    ASSERT_EQ(login(warrior, oldDisk->token), ClientPhase::playing);
    EXPECT_EQ(warrior.owner_view()->bag.saved, saved.rewards);
    EXPECT_EQ(warrior.owner_view()->items.size(), 2U);
    EXPECT_EQ(warrior.owner_view()->experience, saved.experience);
    campaign::Client mage;
    ASSERT_EQ(login(mage, capped->token), ClientPhase::playing);
    EXPECT_EQ(mage.owner_view()->experience, experienceRange.maximum);
    EXPECT_TRUE(host.take_progress_events().empty());
}

TEST(CavernCampaign, StrangeMatterIsAPersonalHartDropAndNeverResetsItsDeadline) {
    knockwater::ExpeditionState hunt;
    for (unsigned id = 1; id <= 5; ++id) {
        hunt.players[id].entered = true;
        hunt.supplies[id].saved.unlocks = Rewards::ice;
    }
    hunt.finish_hunt(false);
    for (auto &[id, p] : hunt.players) {
        EXPECT_FALSE(p.eligible);
        EXPECT_EQ(hunt.supplies.at(id).saved.unlocks, Rewards::ice);
        p.entered = id != 5;
    }
    hunt.finish_hunt(true);
    for (const auto &[id, p] : hunt.players) {
        EXPECT_EQ(p.eligible, id != 5);
        EXPECT_FALSE(p.entered);
        EXPECT_EQ(bool(hunt.supplies.at(id).saved.unlocks & Rewards::strangeMatter), id != 5);
    }
    auto &bag = hunt.supplies.at(1);
    using enum orbs::Kind;
    EXPECT_FALSE(orbs::permits(matter, bag, true, false, 100));
    EXPECT_FALSE(orbs::permits(matter, bag, false, true, 100));
    EXPECT_TRUE(orbs::permits(matter, bag, false, false, 100));
    orbs::arrived(matter, bag, 100);
    hunt.players.at(1).entered = true;
    hunt.finish_hunt(true);
    EXPECT_EQ(bag.saved.matterUntil, 1300U);
    EXPECT_TRUE(orbs::permits(home, bag, false, false, 1299));
    EXPECT_FALSE(orbs::permits(matter, bag, false, false, 1299));
    EXPECT_TRUE(orbs::permits(matter, bag, false, false, 1300));
    EXPECT_FALSE(decode_intent(encode(Intent{Action::travel_orb, {}, 2})));
}

TEST(CavernCampaign, BuriedReturnFromAnOlderCaveSaveRescuesTheSameCharacterAtTheHearth) {
    Drive game;
    AccountProgress saved{2, 81.375F, {7, Rewards::strangeMatter}};
    const auto home = dangerous_cavern::world()->spawn();
    saved.place = {2, 0, knockwater::spawn, knockwater::spawnYaw, 0.F, home - Vec3{0, 5, 0}};
    ASSERT_TRUE(valid_place(saved.place));
    ASSERT_TRUE(game.start(AdmissionMode::accountPipe, saved));
    auto &a = game.a;
    ASSERT_TRUE(game.until([&] { return a.shared.area == Area::cave && a.self() && !a.own.travelPending; }, 2000));
    const auto actor = a.own.actor;
    ASSERT_TRUE(game.use(a, knockwater::exit + Vec3{0.F, 1.23F, 0.F}));
    ASSERT_TRUE(game.until([&] { return a.shared.area == Area::brook && a.self() && !a.own.travelPending; }, 2300));
    EXPECT_LT(length(a.self()->feet - home), .5F);
    EXPECT_EQ(a.own.actor, actor);
    EXPECT_EQ(a.own.experience, saved.experience);
    EXPECT_EQ(a.own.bag.saved.coins, 7U);
    EXPECT_EQ(a.own.bag.saved.unlocks, Rewards::strangeMatter);
    EXPECT_EQ(a.own.bag.saved.returnUntil, 0U);
}

TEST(CavernCampaign, StrangeMatterTakesOnlyOwnerToUpfallThenHomeThroughPackedWorlds) {
    Drive game;
    ASSERT_TRUE(game.start(AdmissionMode::accountPipe, AccountProgress{2, 81.375F, {7, Rewards::strangeMatter}}));
    auto &a = game.a;
    auto &b = game.b;
    ASSERT_TRUE(game.action(b, Action::choose_discipline, {}, 1));
    EXPECT_FALSE(game.action(b, Action::travel_orb, {}, 1));
    ASSERT_TRUE(game.action(a, Action::travel_orb, {}, 1));
    ASSERT_TRUE(game.until([&] { return a.self() && a.self()->gather && a.own.travelPending; }, 90));
    EXPECT_FALSE(a.own.bag.saved.matterUntil);
    EXPECT_FALSE(game.action(a, Action::travel_orb, {}, 1));
    ASSERT_TRUE(game.until([&] { return a.shared.area == Area::cave && a.self() && !a.own.travelPending; }, 2000));
    EXPECT_LT(length(a.self()->feet - orbs::ledge()), .5F);
    EXPECT_FALSE(a.shared.expedition.cleared);
    EXPECT_FALSE(a.shared.expedition.complete);
    EXPECT_FALSE(a.own.personal.eligible);
    EXPECT_EQ(b.shared.area, Area::brook);
    EXPECT_EQ(b.own.bag.saved.matterUntil, 0U);
    EXPECT_FALSE(game.action(a, Action::travel_orb, {}, 1));
    const auto deadline = a.own.bag.saved.matterUntil;
    EXPECT_GT(deadline, reward_time() + 1100);
    ASSERT_TRUE(game.action(a, Action::travel_orb));
    ASSERT_TRUE(game.until([&] { return a.shared.area == Area::brook && a.self() && !a.own.travelPending; }, 2000));
    EXPECT_EQ(a.own.bag.saved.matterUntil, deadline);
    EXPECT_GT(a.own.bag.saved.returnUntil, reward_time() + 1100);
    EXPECT_EQ(a.own.bag.saved.coins, 7U);
    EXPECT_FLOAT_EQ(a.own.experience, 81.375F);
    EXPECT_FALSE(game.action(a, Action::travel_orb));
    ASSERT_TRUE(game.action(b, Action::travel_orb));
    ASSERT_TRUE(game.until([&] { return b.own.bag.saved.returnUntil > 0; }, 2000));
    EXPECT_EQ(b.own.life, 2U);
}

TEST(CavernCampaign, PortalRoutesOnlyTheJumperAndPreservesTravelTimers) {
    for (bool home : {false, true}) {
        Drive game;
        ASSERT_TRUE(game.start(AdmissionMode::accountPipe,
            AccountProgress{2, 81.375F, {7, Rewards::strangeMatter}}));
        auto &a=game.a;
        auto &b=game.b;
        ASSERT_TRUE(game.action(b,Action::choose_discipline,{},1));
        ASSERT_TRUE(game.until([&] {return a.self() && !a.own.travelPending;},2000));
        ASSERT_TRUE(game.action(a,Action::travel_orb,{},1));
        ASSERT_TRUE(game.until([&] {return a.self() && a.shared.area==Area::cave && !a.own.travelPending;},2000));
        const auto deadline=a.own.bag.saved.matterUntil;
        ASSERT_TRUE(game.walk({477,24,249},{&a}));
        ASSERT_TRUE(game.walk({477,24,245},{&a}));
        const auto forward=aimed({1,0,0});
        ASSERT_TRUE(a.move({forward,1.F}));
        ASSERT_TRUE(game.action(a,Action::jump,forward));
        ASSERT_TRUE(game.until([&] {return a.own.credits || a.shared.area==Area::dimension;},2000));
        ASSERT_TRUE(a.move({}));
        EXPECT_FALSE(a.own.credits);
        EXPECT_FALSE(b.own.credits);
        EXPECT_EQ(b.shared.area,Area::brook);
        ASSERT_EQ(a.shared.area,Area::dimension);
        EXPECT_TRUE(a.own.bag.saved.unlocks & Rewards::crossedUpfall);
        EXPECT_FALSE(b.own.bag.saved.unlocks & Rewards::crossedUpfall);
        if (home) {
            ASSERT_TRUE(game.action(a, Action::travel_orb));
            ASSERT_TRUE(game.until([&] { return a.shared.area==Area::brook && a.self(); },2000));
            EXPECT_GT(a.own.bag.saved.returnUntil,0U);
        } else {
            ASSERT_TRUE(a.move({aimed({0,0,-1}),1.F}));
            ASSERT_TRUE(game.until([&] {return a.shared.area==Area::cave && a.self();},2000));
            EXPECT_LT(length(a.self()->feet-orbs::ledge()),.5F);
            EXPECT_EQ(a.own.bag.saved.returnUntil,0U);
        }
        EXPECT_EQ(a.own.bag.saved.matterUntil,deadline);
        EXPECT_EQ(a.own.bag.saved.coins,7U);
        EXPECT_FALSE(a.own.personal.eligible);
    }
}

TEST(CavernCampaignWire, RealmAndPrivateCreditsRoundTrip) {
    PublicView shared{.area=Area::dimension,.dimensionSeed=0xacf73432U};
    const auto view=decode_public(encode(shared));
    ASSERT_TRUE(view);
    EXPECT_EQ(view->area,Area::dimension);
    EXPECT_EQ(view->dimensionSeed,shared.dimensionSeed);
    shared.area=static_cast<Area>(4);
    EXPECT_FALSE(decode_public(encode(shared)));
    OwnerView owner{.actor=7,.health=1.F,.maximumHealth=1.F};
    owner.travelPending=owner.credits=true;
    const auto credits=decode_owner(encode(owner));
    ASSERT_TRUE(credits);
    EXPECT_TRUE(credits->travelPending);
    EXPECT_TRUE(credits->credits);
    owner.credits=false;
    const auto ordinary=decode_owner(encode(owner));
    ASSERT_TRUE(ordinary);
    EXPECT_TRUE(ordinary->travelPending);
    EXPECT_FALSE(ordinary->credits);
}

TEST(CavernCampaignWire, RejectsOutOfRangeAndTrailingIntent) {
    const std::array frames{InputFrame::from(7, {.aim = {1.F, .2F}, .forward = 1.01F, .right = -.5F}, true, false),
                            InputFrame::from(8, {.aim = {1.F, .2F}, .sprint = true, .sweepHeld = true}, false, true)};
    const auto batch = decode_inputs(encode_inputs(frames));
    ASSERT_TRUE(batch);
    ASSERT_EQ(batch->size(), 2U);
    EXPECT_EQ((*batch)[0].sequence, 7U);
    EXPECT_EQ((*batch)[0].forward, 127); // Quantized and clamped before the client predicts with it.
    EXPECT_EQ((*batch)[0].right, -64);
    EXPECT_TRUE((*batch)[0].jump && !(*batch)[0].slide);
    EXPECT_EQ((*batch)[1].sequence, 8U);
    EXPECT_TRUE((*batch)[1].sprint && (*batch)[1].slide);
    EXPECT_FALSE((*batch)[0].motion().sweepHeld);
    EXPECT_TRUE((*batch)[1].motion().sweepHeld);
    auto unknownFlags = encode_inputs(frames);
    unknownFlags.back() |= std::byte{16};
    EXPECT_FALSE(decode_inputs(unknownFlags));
    EXPECT_FALSE(decode_inputs(encode_inputs(std::array{InputFrame{1, {.yaw = 4.F}}})));
    EXPECT_FALSE(decode_inputs(encode_inputs(std::array{InputFrame{0}})));
    auto trailing = encode_inputs(frames);
    trailing.push_back(std::byte{0});
    EXPECT_FALSE(decode_inputs(trailing));
    std::array<InputFrame, wire::maxInputBatch + 1> tooMany{};
    for (std::uint32_t i = 0; i < tooMany.size(); ++i) tooMany[i].sequence = i + 1;
    auto oversized = encode_inputs(tooMany);
    EXPECT_LE(oversized.size(), kMaxCommandPayloadBytes); // The encoder caps a batch.
    EXPECT_EQ(decode_inputs(oversized)->size(), wire::maxInputBatch);
    EXPECT_FALSE(decode_intent(encode(Intent{Action::choose_discipline, {}, 4})));
    auto payload = encode(Intent{Action::interact});
    payload.push_back(std::byte{1});
    EXPECT_FALSE(decode_intent(payload));
}

namespace held_item {
using birch_demo::DangerousItem;
constexpr auto wand = static_cast<std::uint8_t>(DangerousItem::wand);
constexpr auto potion = static_cast<std::uint8_t>(DangerousItem::healingPotion);
constexpr std::uint64_t snapshotTick = 1000;

OwnerView wand_charge(std::uint32_t elapsed) {
    OwnerView owner{.actor = 7, .health = 1.F, .maximumHealth = 1.F};
    owner.castLabel = "Arc Bolt";
    owner.castElapsed = elapsed;
    owner.castDuration = static_cast<std::uint32_t>(birch_demo::dangerous_item_detail::wandCastTicks);
    owner.held = {.kind = wand, .owned = true, .inHand = true, .castOnHeld = true};
    return owner;
}

bool same_hand(const birch_demo::DangerousHeldPose &pose, float phase) {
    const auto expected = birch_demo::dangerous_item_detail::hand_frame(pose.kind, phase);
    return length(pose.hand.position - expected.position) < 1e-5F && length(pose.hand.angles - expected.angles) < 1e-5F;
}

std::optional<birch_demo::DangerousHeldPose> pose(const HeldActionPresentation &presentation, const OwnerView &owner,
                                                 double presentTick) {
    const auto clock = presentation.clock(owner, snapshotTick, presentTick);
    return clock ? birch_demo::held_item_pose(*clock) : std::nullopt;
}
} // namespace held_item

TEST(CavernCampaignWire, OwnerViewCarriesHeldTimingAndRejectsBadValues) {
    auto owner = held_item::wand_charge(12);
    owner.held.lastUse = HeldActionView::Use{held_item::potion, 30, false, true};
    const auto decoded = decode_owner(encode(owner));
    ASSERT_TRUE(decoded);
    EXPECT_EQ(decoded->castElapsed, 12U);
    EXPECT_EQ(decoded->castDuration, 40U);
    EXPECT_TRUE(decoded->held.castOnHeld && decoded->held.inHand && decoded->held.owned);
    ASSERT_TRUE(decoded->held.lastUse);
    EXPECT_EQ(decoded->held.lastUse->kind, held_item::potion);
    EXPECT_EQ(decoded->held.lastUse->age, 30U);

    auto trailing = encode(owner);
    trailing.push_back(std::byte{0});
    EXPECT_FALSE(decode_owner(trailing));
    auto previous = encode(owner);
    previous[1] = std::byte{0x02}; // The v2 owner marker, 0x43440202.
    EXPECT_FALSE(decode_owner(previous));
    auto overrun = owner;
    overrun.castElapsed = 41;
    EXPECT_FALSE(decode_owner(encode(overrun)));
    overrun.castAwaitingRelease = true; // A drawn bow may be held past full draw.
    EXPECT_TRUE(decode_owner(encode(overrun)));
    auto unknown = owner;
    unknown.held.kind = wire::heldKindCount;
    EXPECT_FALSE(decode_owner(encode(unknown)));
    auto stale = owner;
    stale.held.lastUse->age = wire::maxUseAgeTicks + 1;
    EXPECT_FALSE(decode_owner(encode(stale)));

    owner.held.kind = held_item::potion;
    owner.heldServings = 1;
    owner.damageBoostTicks = 120;
    owner.swordDamageScale = 1.75F;
    owner.lastHurtTick = 20;
    owner.lastHurtDamage = 7.F;
    owner.lastHurtOrigin = Vec3{1.F, 2.F, 3.F};
    const auto effects = decode_owner(encode(owner));
    ASSERT_TRUE(effects);
    EXPECT_EQ(effects->heldServings, owner.heldServings);
    EXPECT_EQ(effects->damageBoostTicks, 120U);
    EXPECT_FLOAT_EQ(effects->swordDamageScale, 1.75F);
    ASSERT_TRUE(effects->lastHurtOrigin);
    EXPECT_FLOAT_EQ(effects->lastHurtOrigin->y, 2.F);
    owner.lastHurtTick = 0;
    EXPECT_FALSE(decode_owner(encode(owner)));
    owner.lastHurtOrigin.reset();
    owner.damageBoostTicks = 100000;
    EXPECT_FALSE(decode_owner(encode(owner)));
    owner.damageBoostTicks = 0;
    owner.held.kind = held_item::wand;
    EXPECT_FALSE(decode_owner(encode(owner)));
}

TEST(CavernCampaignPresentation, SlashPressCanPrecedeTheEquippedSlotSnapshot) {
    HeldSlashInput input;
    EXPECT_FALSE(input.sample(true, true)); // No fresh press after changing slots.
    input.press();
    EXPECT_FALSE(input.sample(true, false));
    EXPECT_TRUE(input.sample(true, true));
    EXPECT_FALSE(input.sample(false, true));
    EXPECT_FALSE(input.sample(true, true));
    input.press();
    input.cancel();
    EXPECT_FALSE(input.sample(true, true));
    input.press();
    EXPECT_FALSE(input.sample(false, false)); // Released before the confirmation.
    EXPECT_FALSE(input.sample(true, true));
}

TEST(CavernCampaignPresentation, ClockAdvancesBetweenSnapshotsWithoutRunningAheadOrBack) {
    PresentationClock clock;
    EXPECT_DOUBLE_EQ(clock.advance(100, 0.0, true), 100.0);
    EXPECT_DOUBLE_EQ(clock.advance(100, .025, false), 103.0);
    EXPECT_DOUBLE_EQ(clock.advance(100, 5.0, false), 100.0 + PresentationClock::maxLeadTicks);
    // A snapshot that lands earlier than predicted holds the pose instead of rewinding it.
    EXPECT_DOUBLE_EQ(clock.advance(106, 0.0, false), 112.0);
    EXPECT_DOUBLE_EQ(clock.advance(106, .1, false), 118.0);
    EXPECT_DOUBLE_EQ(clock.advance(50, 0.0, true), 50.0);
}

// The retired path posed the hand from castFraction, which only changed when
// a snapshot arrived and swept the full gesture during the charge.
TEST(CavernCampaignPresentation, WandChargeMovesEveryFrameAndStaysInItsWindup) {
    using namespace held_item;
    const auto owner = wand_charge(6);
    HeldActionPresentation presentation;
    presentation.observe(owner, snapshotTick, snapshotTick, true);
    std::optional<birch_demo::DangerousHeldPose> previous;
    for (int frame = 0; frame <= 6 * 12; ++frame) { // Six ticks between snapshots, sampled twelve times per tick.
        const double at = static_cast<double>(snapshotTick) + frame / 12.0;
        const auto current = pose(presentation, owner, at);
        ASSERT_TRUE(current);
        const float charge = static_cast<float>((6.0 + frame / 12.0) / 40.0);
        EXPECT_TRUE(same_hand(*current, .23F * charge)) << "frame " << frame;
        if (previous)
            EXPECT_GT(length(current->hand.position - previous->hand.position), 0.F) << "frame " << frame;
        previous = current;
    }
    const auto full = pose(presentation, wand_charge(40), static_cast<double>(snapshotTick) + 5.0);
    ASSERT_TRUE(full);
    EXPECT_TRUE(same_hand(*full, .23F));
    EXPECT_FALSE(same_hand(*full, .44F)); // The release thrust belongs after the host commits.
    EXPECT_FALSE(same_hand(*full, 1.F));
}

TEST(CavernCampaignPresentation, WandReleaseStartsWhenTheCommitIsSeen) {
    using namespace held_item;
    OwnerView owner{.actor = 7, .health = 1.F, .maximumHealth = 1.F};
    owner.held = {.kind = wand, .owned = true, .inHand = true, .lastUse = HeldActionView::Use{wand, 5, false, true}};
    const auto seen = static_cast<double>(snapshotTick) + .5;
    HeldActionPresentation presentation;
    presentation.observe(owner, snapshotTick, seen, false);
    const auto release = [&](double seconds) {
        return pose(presentation, owner, seen + seconds * static_cast<double>(kWorldTicksPerSecond));
    };
    const auto duration = birch_demo::dangerous_item_spec(DangerousItem::wand).seconds;
    ASSERT_TRUE(release(0.0));
    EXPECT_TRUE(same_hand(*release(0.0), .23F));
    EXPECT_TRUE(same_hand(*release(duration * .5), .23F + .77F * .5F));
    EXPECT_TRUE(same_hand(*release(duration + .01), 1.F));
    EXPECT_GT(release(0.0)->glow, release(.1)->glow);

    HeldActionPresentation resumed;
    resumed.observe(owner, snapshotTick, seen, true); // An older use isn't replayed after a resume.
    EXPECT_TRUE(same_hand(*pose(resumed, owner, seen), .23F + .77F * static_cast<float>(5.5 / 120.0 / duration)));
}

TEST(CavernCampaignPresentation, ASpentPotionFinishesItsDrink) {
    using namespace held_item;
    OwnerView owner{.actor = 7, .health = 1.F, .maximumHealth = 1.F};
    owner.held = {.kind = potion, .lastUse = HeldActionView::Use{potion, 0, false, true}};
    HeldActionPresentation presentation;
    presentation.observe(owner, snapshotTick, static_cast<double>(snapshotTick), false);
    const auto duration = birch_demo::dangerous_item_spec(DangerousItem::healingPotion).seconds;
    const auto at = [&](double seconds) {
        return pose(presentation, owner, static_cast<double>(snapshotTick) + seconds * kWorldTicksPerSecond);
    };
    EXPECT_TRUE(at(duration * .5));
    EXPECT_FALSE(at(duration + .01));
    owner.held.lastUse.reset();
    presentation.observe(owner, snapshotTick, static_cast<double>(snapshotTick), false);
    EXPECT_FALSE(pose(presentation, owner, static_cast<double>(snapshotTick)));
}

// Solo and the co-op client derive every ability display from AbilityView, so
// the view surviving the wire intact is what keeps the two modes identical.
TEST(CavernCampaignWire, AbilityViewSurvivesTheWireAndDrivesTheSharedDisplayMaths) {
    auto owner = held_item::wand_charge(0);
    owner.discipline = static_cast<std::uint8_t>(Discipline::magic);
    owner.ability.discipline = Discipline::magic;
    owner.ability.active = {0, 300, 0};
    owner.ability.cooldownRemaining = 900;
    owner.ability.wardAge = 20;
    const auto decoded = decode_owner(encode(owner));
    ASSERT_TRUE(decoded);
    EXPECT_EQ(decoded->ability, owner.ability);
    for (const double elapsed : {0.0, 12.5, 400.0}) {
        EXPECT_EQ(ability_armed(decoded->ability, elapsed), ability_armed(owner.ability, elapsed));
        EXPECT_EQ(ability_cooldown_fraction(decoded->ability, elapsed), ability_cooldown_fraction(owner.ability, elapsed));
        const auto a = ability_timers(decoded->ability, elapsed), b = ability_timers(owner.ability, elapsed);
        for (std::size_t i = 0; i < a.size(); ++i) EXPECT_EQ(a[i].remaining, b[i].remaining);
    }
    EXPECT_TRUE(ability_armed(owner.ability));
    EXPECT_FALSE(ability_armed(owner.ability, 300.0)); // It runs out as presentation time passes.
    EXPECT_NEAR(*ability_cooldown_fraction(owner.ability), 900.F / 1440.F, 1e-5F);
    EXPECT_GT(ability_ward_pulse(owner.ability, 0.F).gain, 0.F);
    EXPECT_EQ(ability_ward_pulse({}, 5.F).gain, 0.F);
    auto stale = owner;
    stale.ability.cooldownRemaining = wire::maxAbilityTicks + 1;
    EXPECT_FALSE(decode_owner(encode(stale)));
}

TEST(CavernCampaignWire, WandImpactsAreBoundedAndRejectStaleEvents) {
    PublicView view;
    for (std::uint32_t n = 0; n < 6; ++n)
        view.impacts.push_back({n, {1.F, 2.F, 3.F}, {0.F, 0.F, 1.F}, {.5F, .4F, 1.F, 1.F}});
    const auto decoded = decode_public(encode(view));
    ASSERT_TRUE(decoded);
    EXPECT_EQ(decoded->impacts.size(), wire::maxImpacts); // Cosmetic events are capped, not unbounded.
    EXPECT_EQ(decoded->impacts.front().point, (Vec3{1.F, 2.F, 3.F}));
    view.impacts = {{wire::maxImpactAgeTicks + 1, {}, {}, {}}};
    EXPECT_FALSE(decode_public(encode(view)));
}

namespace interpolation {
PublicView view(std::uint64_t tick, float x) {
    PublicView result;
    result.tick = tick;
    result.players.push_back({1, {x, 0.F, 0.F}, {}, "A", true, 2, "danger_wand"});
    return result;
}
} // namespace interpolation

// Other players are drawn between the two snapshots around a point slightly in
// the past. Motion is then continuous whatever the arrival jitter; a respawn or
// teleport must not be drawn as a glide across the map.
TEST(CavernCampaignPresentation, RemoteActorsInterpolateAndSnapOnTeleport) {
    SnapshotHistory history;
    // 2 m in 6 ticks (50 ms) is a fast sprint; anything beyond 4 m is a teleport.
    history.push(interpolation::view(100, 0.F));
    history.push(interpolation::view(106, 2.F));
    history.push(interpolation::view(90, -50.F)); // Older than the newest: ignored.
    EXPECT_NEAR(history.sample(103.0).players[0].feet.x, 1.F, 1e-5F);
    EXPECT_NEAR(history.sample(101.5).players[0].feet.x, .5F, 1e-5F);
    EXPECT_NEAR(history.sample(100.0).players[0].feet.x, 0.F, 1e-5F);
    EXPECT_NEAR(history.sample(500.0).players[0].feet.x, 2.F, 1e-5F); // Holds; never extrapolates a remote.
    history.push(interpolation::view(112, 200.F));
    EXPECT_NEAR(history.sample(109.0).players[0].feet.x, 200.F, 1e-5F); // Teleport snaps.
}

// A bolt or arrow is drawn on the exact path the host integrates, so it moves
// smoothly between snapshots instead of jumping the ~1.4 m a bolt covers per update.
TEST(CavernCampaignPresentation, ProjectilesFollowTheHostsIntegrationAndEndWhenGone) {
    ProjectileView arrow{9, {1.F, 2.F, 3.F}, {19.F, 4.F, 0.F}, {}, 1, {}, {0.F, -2.8F, 0.F}, 7};
    auto hostPosition = arrow.position;
    auto hostVelocity = arrow.velocity;
    constexpr float dt = kWorldFixedStep;
    for (int tick = 1; tick <= 60; ++tick) {
        // The same per-tick step WorldPlay applies to a launched projectile.
        hostPosition = hostPosition + hostVelocity * dt + arrow.acceleration * (.5F * dt * dt);
        hostVelocity = hostVelocity + arrow.acceleration * dt;
        const auto drawn = interpolation_detail::ballistic(arrow, tick * double{dt});
        EXPECT_LT(length(drawn.position - hostPosition), 1e-3F) << "tick " << tick;
    }
    PublicView earlier = interpolation::view(100, 0.F), later = interpolation::view(106, 0.F);
    earlier.projectiles = {arrow, ProjectileView{10, {}, {1.F, 0.F, 0.F}, {}, 0, {}, {}, 0}};
    // Six ticks later the host has moved shot 9 on; shot 10 is gone (it hit something or expired).
    later.projectiles = {interpolation_detail::ballistic(arrow, 6.0 * double{dt})};
    SnapshotHistory history;
    history.push(earlier);
    history.push(later);
    const auto others = history.projectiles(103.0, 103.0, 99); // Viewer 99 owns neither.
    ASSERT_EQ(others.size(), 1U);
    EXPECT_EQ(others[0].id, 9U);
    // The viewer's own shot is drawn at present time, others' at the delayed time,
    // so a shooter sees their bolt leave the wand without the remote delay:
    // three ticks further along at 19 m/s is about half a metre.
    const auto own = history.projectiles(106.0, 103.0, 7);
    ASSERT_EQ(own.size(), 1U);
    EXPECT_GT(own[0].position.x, others[0].position.x + .3F);
}

TEST(CavernCampaignWire, AccountVerificationUsesABoundedPublicBitmapAndSeparateGuestFormat) {
    PublicView shared;
    shared.players.push_back({1, {}, {}, "One", true, 1, "sword"});
    shared.players.push_back({2, {}, {}, "Two", true, 2, "wand"});
    const auto ordinary = encode(shared);
    EXPECT_EQ(wire::Reader{ordinary}.u32(), wire::publicViewV20);
    auto flatGreen = ordinary;
    flatGreen[1] = std::byte{0x0a};
    EXPECT_FALSE(decode_public(flatGreen));
    const auto legacy = decode_public(ordinary);
    ASSERT_TRUE(legacy);
    EXPECT_FALSE(legacy->accountSession || legacy->players[1].discordVerified);
    shared.accountSession = true;
    shared.players[1].discordVerified = true;
    shared.players[1].lit=true;
    auto accounts = encode(shared);
    ASSERT_EQ(accounts.size(), ordinary.size() + 1);
    EXPECT_EQ(wire::Reader{accounts}.u32(), wire::publicViewV21);
    flatGreen = accounts;
    flatGreen[1] = std::byte{0x0b};
    EXPECT_FALSE(decode_public(flatGreen));
    const auto decoded = decode_public(accounts);
    ASSERT_TRUE(decoded && decoded->accountSession && decoded->players.size() == 2);
    EXPECT_FALSE(decoded->players[0].discordVerified);
    EXPECT_TRUE(decoded->players[1].discordVerified);
    EXPECT_TRUE(decoded->players[1].lit);
    for (std::size_t i = 0; i < accounts.size(); ++i)
        EXPECT_FALSE(decode_public(std::span{accounts}.first(i)));
    constexpr std::size_t bitmap = 4 + 1 + 8 + 1; // version, area, tick, player count
    accounts[bitmap] = std::byte{4}; // A bit for a player who does not exist.
    EXPECT_FALSE(decode_public(accounts));
    accounts = encode(shared);
    accounts.push_back(std::byte{0});
    EXPECT_FALSE(decode_public(accounts));
    shared.players.clear();
    const auto lobby = decode_public(encode(shared));
    ASSERT_TRUE(lobby && lobby->accountSession && lobby->players.empty());
}

TEST(CavernCampaignWire, AnglingAndPrivateRewardsFitFivePlayers) {
    PublicView shared{.area=Area::brook};
    shared.accountSession=true;
    for(unsigned i=0;i<5;++i) {
        PlayerView player{i+1,{431,38,296},{},"Angler",true,2,"wand"};
        player.activity=Work::fight;
        player.bobber={431.F+i,37.F,302.F};
        shared.players.push_back(player);
    }
    auto packet=encode(shared);
    EXPECT_LE(packet.size(),4096U);
    auto view=decode_public(packet);
    ASSERT_TRUE(view);
    ASSERT_EQ(view->players.size(),5U);
    EXPECT_EQ(view->players.back().activity,Work::fight);
    EXPECT_EQ(view->players.back().bobber.x,435.F);
    OwnerView owner{.actor=1};
    owner.bag.saved.skills.grant(Skill::fishing,225);
    owner.bag.shoalActive=true;
    owner.stock[brook::slot(brook::Supply::trout)]=4;
    owner.stock[brook::slot(brook::Supply::silverfin)]=2;
    owner.bag.selectedFish=static_cast<std::uint8_t>(brook::Supply::silverfin);
    owner.bag.offerFrom="Angler";
    owner.bag.offerSerial=38;
    auto privateBytes=encode(owner);
    EXPECT_LE(privateBytes.size(),4096U);
    auto result=decode_owner(privateBytes);
    ASSERT_TRUE(result);
    EXPECT_EQ(result->bag.saved.skills.level(Skill::fishing),4U);
    EXPECT_TRUE(result->bag.shoalActive);
    EXPECT_EQ(result->stock,owner.stock);
    EXPECT_EQ(result->bag.selectedFish,owner.bag.selectedFish);
    EXPECT_EQ(result->bag.offerSerial,38U);
    owner.items.assign(wire::maxItems, std::string(48, 'x'));
    owner.stock.fill(brook::cap);
    const auto fullBag = encode(owner);
    EXPECT_LE(fullBag.size(),wire::payloadBytes);
    const auto fullResult = decode_owner(fullBag);
    ASSERT_TRUE(fullResult);
    EXPECT_EQ(fullResult->items,owner.items);
    EXPECT_EQ(fullResult->stock,owner.stock);
    owner.stock[brook::slot(brook::Supply::trout)]=brook::cap+1;
    EXPECT_FALSE(decode_owner(encode(owner)));
    Intent accept{Action::accept};
    EXPECT_FALSE(decode_intent(encode(accept)));
    accept.offerSerial=38;
    EXPECT_TRUE(decode_intent(encode(accept)));
    accept.slot=brook::supplyCount;
    EXPECT_FALSE(decode_intent(encode(accept)));
}

TEST(CavernCampaignWire, DialogueIsPrivateAndReplyRequiresAnExactOfferSerial) {
    OwnerView owner{.actor = 23};
    owner.bag.begin_talk({12, 3}, Talk::ned, Reply::fishery);
    owner.bag.fisheryAccepted = true;
    owner.items.assign(wire::maxItems, std::string(48, 'i'));
    const auto bytes = encode(owner);
    ASSERT_LE(bytes.size(), wire::payloadBytes);
    const auto decoded = decode_owner(bytes);
    ASSERT_TRUE(decoded);
    EXPECT_EQ(decoded->bag.talk, Talk::ned);
    EXPECT_EQ(decoded->bag.talkSerial, 1U);
    EXPECT_TRUE(decoded->bag.fisheryAccepted);
    EXPECT_EQ(decoded->bag.talkActor, EntityHandle{});
    EXPECT_EQ(decoded->bag.offeredReply, Reply::leave);
    owner.bag.talk = Talk::rail;
    ASSERT_TRUE(decode_owner(encode(owner)));
    owner.bag.talkSerial = 0;
    EXPECT_FALSE(decode_owner(encode(owner)));
    owner.bag.talkSerial = 1;
    owner.bag.talk = static_cast<Talk>(255);
    EXPECT_FALSE(decode_owner(encode(owner)));
    for (const auto answer : {Reply::highWater, Reply::manifest, Reply::fishery, Reply::supper, Reply::leave}) {
        Intent intent{.action = Action::reply, .slot = static_cast<std::uint8_t>(answer)};
        EXPECT_FALSE(decode_intent(encode(intent)));
        intent.offerSerial = 9;
        const auto parsed = decode_intent(encode(intent));
        ASSERT_TRUE(parsed);
        EXPECT_EQ(parsed->offerSerial, 9U);
        EXPECT_EQ(parsed->slot, intent.slot);
    }
    EXPECT_FALSE(decode_intent(encode(Intent{.action = Action::reply, .slot = 255, .offerSerial = 9})));
    EXPECT_FALSE(decode_intent(encode(Intent{.action = Action::interact, .offerSerial = 9})));
}

TEST(CavernCampaign, NellOnlyAcceptsCurrentPrivateRepliesAndCannotPayOutFromASecondSocket) {
    Drive game;
    const auto approach = trail::counter + Vec3{-1.5F, .05F, 0};
    ASSERT_TRUE(game.start(AdmissionMode::accountPipe, AccountProgress{2, 17.5F, {}, {1, 0, approach}}));
    auto &a = game.a;
    auto &b = game.b;
    ASSERT_TRUE(game.action(b, Action::choose_discipline, {}, 1));
    ASSERT_TRUE(game.until([&] { return a.self() && !a.own.travelPending; }, 3000));
    ASSERT_LT(length(a.self()->feet - approach), .2F);
    const auto target = trail::counter + Vec3{0, 1.05F, 0};
    const auto respond = [&](Client &owner, Reply choice, std::uint32_t serial, CommandStatus expected) {
        const Intent intent{.action = Action::reply, .slot = static_cast<std::uint8_t>(choice),
                            .offerSerial = serial};
        const auto receipt = game.send(owner, owner.request(intent));
        return receipt && receipt->status == expected;
    };
    ASSERT_TRUE(game.use(a, target));
    ASSERT_TRUE(game.until([&] { return a.own.bag.talk == Talk::nell; }, 120));
    const auto first = a.own.bag.talkSerial;
    EXPECT_EQ(a.own.bag.highWater, 0);
    EXPECT_EQ(b.own.bag.talk, Talk::none);
    EXPECT_EQ(b.own.bag.talkSerial, 0U);
    EXPECT_TRUE(respond(b, Reply::highWater, first, CommandStatus::rejected_actor_ineligible));
    EXPECT_TRUE(respond(a, Reply::manifest, first, CommandStatus::rejected_actor_ineligible));
    EXPECT_TRUE(respond(a, Reply::leave, first, CommandStatus::committed));
    ASSERT_TRUE(game.until([&] { return a.own.bag.talk == Talk::none; }, 120));
    EXPECT_EQ(a.own.bag.highWater, 0);
    ASSERT_TRUE(game.use(a, target));
    ASSERT_TRUE(game.until([&] { return a.own.bag.talk == Talk::nell; }, 120));
    const auto newOffer = a.own.bag.talkSerial;
    EXPECT_NE(first, newOffer);
    EXPECT_TRUE(respond(a, Reply::highWater, first, CommandStatus::rejected_actor_ineligible));
    ASSERT_TRUE(respond(a, Reply::highWater, newOffer, CommandStatus::committed));
    ASSERT_TRUE(game.until([&] { return a.own.bag.highWater == 1 && a.own.bag.talk == Talk::none; }, 120));
    EXPECT_TRUE(respond(a, Reply::highWater, newOffer, CommandStatus::rejected_actor_ineligible));
    EXPECT_EQ(a.own.bag.saved.unlocks, 0U);
    EXPECT_EQ(b.own.bag.highWater, 0);
}

TEST(CavernCampaignWire, RejectInvalidBagActionsBeforeDispatch) {
    EXPECT_TRUE(decode_intent(encode(Intent{Action::discard, {}, discardCount - 1})));
    EXPECT_FALSE(decode_intent(encode(Intent{Action::discard, {}, discardCount})));
    EXPECT_FALSE(decode_intent(encode(Intent{Action::share, {}, brook::supplyCount})));
    EXPECT_FALSE(decode_intent(encode(Intent{Action::loot})));
    EXPECT_FALSE(decode_intent(encode(Intent{.action = Action::loot, .slot = 9, .offerSerial = 1})));
    EXPECT_TRUE(decode_intent(encode(Intent{.action = Action::loot, .slot = LootView::closed, .offerSerial = 1})));
    EXPECT_TRUE(decode_intent(encode(Intent{Action::assign, {}, 99})));
    EXPECT_FALSE(decode_intent(encode(Intent{Action::assign, {}, 100})));
    for (const auto action : {Action::drink,Action::buy}) {
        EXPECT_TRUE(decode_intent(encode(Intent{action, {}, 1})));
        EXPECT_FALSE(decode_intent(encode(Intent{action, {}, 2})));
    }
    EXPECT_TRUE(decode_intent(encode(Intent{Action::choose_ingredient, {}, brook::fishCount - 1})));
    EXPECT_FALSE(decode_intent(encode(Intent{Action::choose_ingredient, {}, brook::fishCount})));
}

TEST(CavernCampaignWire, PrivateChestShowsOnlyTheActiveRemainder) {
    OwnerView owner{.actor = 7};
    owner.bag.emptyCaches = 2;
    owner.bag.loot = {17, 0, 0, loot_bit(LootItem::healing)};
    const auto decoded = decode_owner(encode(owner));
    ASSERT_TRUE(decoded);
    EXPECT_EQ(decoded->bag.loot, owner.bag.loot);
    EXPECT_EQ(decoded->bag.emptyCaches, 2);
    owner.bag.loot.coins = 4;
    EXPECT_FALSE(decode_owner(encode(owner)));
    owner.bag.loot = {17, LootView::closed, 0, loot_bit(LootItem::manifest)};
    EXPECT_FALSE(decode_owner(encode(owner)));
    owner.bag.loot = {17, LootView::hart, 0, loot_bit(LootItem::scimitar)};
    EXPECT_FALSE(decode_owner(encode(owner)));
}

template<class Scenario>
void with_reconnecting_players(Scenario scenario) {
    using namespace dangerous_cavern::brook;
    using namespace std::chrono_literals;
    LocalHost host(path_from_utf8(CAVERN_CAMPAIGN_PACK_DIR), path_from_utf8(CAVERN_CAMPAIGN_ASSETS),
                   AdmissionMode::accountPipe);
    auto deadline = std::chrono::steady_clock::now() + 30s;
    while (!host.ready() && std::chrono::steady_clock::now() < deadline) {
        host.pump_loading();
        std::this_thread::sleep_for(1ms);
    }
    ASSERT_TRUE(host.ready() && host.listen(0));
    Client angler, cook, returned;
    const auto step = [&] {
        for (auto *player : {&angler, &cook, &returned}) {
            player->poll();
            if (player->socket.is_connected() && player->grant)
                EXPECT_TRUE(player->send_input());
            player->socket.pump_io();
        }
        host.step();
        for (auto *player : {&angler, &cook, &returned})
            player->poll();
    };
    const auto until = [&](auto done, unsigned limit) {
        for (unsigned n = 0; n < limit; ++n) {
            if (done()) return true;
            step();
            if (n % 20 == 0) std::this_thread::sleep_for(1ms);
        }
        return done();
    };
    const auto login = [&](Client &client, std::uint64_t id, std::string_view name, Vec3 feet) {
        const AccountProgress progress{1, 0.F, {}, {1, 0, feet}};
        const auto ticket = host.issue_account_ticket(id, name, progress);
        return ticket && client.socket.connect_nonblocking("127.0.0.1", host.port()) &&
            client.socket.enqueue_join(ticket->token, "Ignored") && until([&] {
                return client.self() && client.own.discipline && !client.own.travelPending;
            }, 4000);
    };
    const auto action = [&](Client &client, Intent intent, bool committed = true) {
        const auto request = client.request(intent);
        return client.socket.enqueue_command(request) &&
            until([&] { return client.receipts.contains(request.requestId); }, 160) &&
            (client.receipts.at(request.requestId).status == CommandStatus::committed) == committed;
    };
    scenario(angler, cook, returned, login, action, until, step);
}

TEST(CavernCampaign, PersonalLootPersistsAcrossReconnectAndPotionDeletionOnlyAffectsTheOwner) {
    with_reconnecting_players([](Client &a, Client &b, Client &back, auto login, auto action, auto until, auto step) {
        const auto site = trail::caches[0].at;
        const auto feet = site + Vec3{0,.05F,1.65F};
        ASSERT_TRUE(login(a, 7123, "Visitor", feet));
        ASSERT_TRUE(login(b, 7124, "Neighbour", feet + Vec3{.85F,0,0}));
        const auto open = [&](Client &owner) {
            const auto target = aimed(site + Vec3{0,.48F,0} - owner.own.eye);
            return action(owner, {Action::interact, target}) &&
                   until([&]{return owner.own.bag.loot.source == 0;}, 160);
        };
        const auto request = [](const Client &owner, unsigned row) {
            return Intent{.action = Action::loot, .slot = static_cast<std::uint8_t>(row),
                          .offerSerial = owner.own.bag.loot.serial};
        };
        const auto potions = [](const Client &owner) {
            return std::ranges::count(owner.own.items, trail::potion(false));
        };
        ASSERT_TRUE(open(a));
        EXPECT_EQ(a.own.bag.saved.coins, 0U);
        EXPECT_EQ(b.own.bag.loot.source, LootView::closed);
        const auto coins = request(a, static_cast<unsigned>(LootItem::coins));
        EXPECT_TRUE(action(b, coins, false));
        ASSERT_TRUE(open(b));
        const auto original = potions(b);
        ASSERT_TRUE(action(a, coins));
        ASSERT_TRUE(until([&]{return a.own.bag.saved.coins == 2;}, 160));
        EXPECT_TRUE(action(a, coins, false));
        EXPECT_EQ(b.own.bag.saved.coins, 0U);
        EXPECT_EQ(b.own.bag.loot.coins, 2);
        ASSERT_TRUE(action(b, request(b, 0)));
        ASSERT_TRUE(until([&]{return potions(b) == original + 1 && b.own.bag.emptyCaches == 1;}, 160));
        EXPECT_EQ(potions(a), original);
        const auto prior = request(a, 0);
        a.socket.disconnect();
        for (unsigned tick = 0; tick < 15 * kWorldTicksPerSecond + 120; ++tick) step();
        ASSERT_TRUE(login(back, 7123, "Visitor", feet));
        EXPECT_EQ(back.own.bag.loot.source, LootView::closed);
        ASSERT_TRUE(open(back));
        EXPECT_EQ(back.own.bag.loot.remaining, loot_bit(LootItem::healing) | loot_bit(LootItem::clue));
        EXPECT_TRUE(action(back, prior, false));
        ASSERT_TRUE(action(back, request(back, 0)));
        ASSERT_TRUE(until([&]{return potions(back) == original + 1 && back.own.bag.emptyCaches == 1;}, 160));
        EXPECT_EQ(back.own.bag.saved.coins, 2U);
        ASSERT_TRUE(action(back, {Action::discard, {}, brook::supplyCount}));
        ASSERT_TRUE(until([&]{return potions(back) == original;}, 160));
        EXPECT_EQ(potions(b), original + 1);
        EXPECT_EQ(back.own.bag.saved.coins, 2U);
    });
}

TEST(CavernCampaign, BasketTroutTransfersToAnEmptyBagAndSurvivesReconnect) {
    using namespace dangerous_cavern::brook;
    with_reconnecting_players([](Client &angler, Client &cook, Client &returned, auto login, auto action,
                                  auto until, auto step) {
        constexpr auto fish = static_cast<std::uint8_t>(Supply::trout);
        ASSERT_TRUE(login(angler, 4135, "Brook Angler", at(1286, 113, 884)));
        constexpr auto counterApproach = at(1316, 123, 904);
        ASSERT_TRUE(login(cook, 4136, "Brook Cook", counterApproach));
        ASSERT_LT(length(cook.self()->feet - counterApproach), .10F);
        const auto basket = aimed(stations[1].feet + Vec3{0, .48F, 0} - angler.own.eye);
        angler.held.aim = basket;
        ASSERT_TRUE(action(angler, {Action::interact, basket}));
        ASSERT_TRUE(until([&] { return angler.own.bag.work.basket > 1U; }, 120));
        EXPECT_TRUE(action(angler, {Action::choose_ingredient, {}, fish}, false));
        ASSERT_TRUE(until([&] { return angler.own.bag.work.basket == 1U; }, basketTime + 32U));
        ASSERT_TRUE(action(angler, {Action::interact, basket}));
        ASSERT_TRUE(until([&] { return angler.own.stock[fish] == 1; }, 120));
        EXPECT_EQ(cook.own.stock[fish], 0);
        EXPECT_TRUE(action(angler, {Action::choose_ingredient, {}, fish}));
        for (const auto point : {at(1292, 113, 885), at(1317, 113, 885), at(1323, 113, 885),
                                 at(1323, 123, 904), at(1316, 123, 904)}) {
            ASSERT_TRUE(until([&] {
                const auto delta = point - angler.self()->feet;
                if (std::hypot(delta.x, delta.z) < .24F && std::abs(delta.y) < .45F) {
                    angler.held.forward = 0;
                    return true;
                }
                angler.held = {aimed({delta.x, 0.F, delta.z}), std::clamp(std::hypot(delta.x, delta.z)*2.F, .2F, 1.F)};
                return false;
            }, 1800)) << "Stalled while walking to the serving counter at " << point.x << ',' << point.y << ',' << point.z;
        }
        ASSERT_TRUE(action(angler, {Action::share, {}, fish}))
            << angler.own.bag.message << " angler eye distance "
            << length(angler.own.eye - stations[9].feet) << " cook eye distance "
            << length(cook.own.eye - stations[9].feet);
        ASSERT_TRUE(until([&] { return cook.own.bag.offerSerial != 0; }, 120));
        EXPECT_EQ(cook.own.bag.offerItem, fish);
        const Intent accept{.action=Action::accept, .slot=fish, .offerSerial=cook.own.bag.offerSerial};
        ASSERT_TRUE(action(cook, accept));
        ASSERT_TRUE(until([&] { return cook.own.stock[fish] == 1 && !angler.own.stock[fish]; }, 120));
        EXPECT_TRUE(action(cook, accept, false));
        EXPECT_EQ(cook.own.stock[fish], 1);

        cook.socket.disconnect();
        for (unsigned tick = 0; tick < 15 * kWorldTicksPerSecond + 120; ++tick)
            step();
        ASSERT_TRUE(login(returned, 4136, "Brook Cook", counterApproach));
        EXPECT_EQ(returned.own.stock[fish], 1);
        EXPECT_FALSE(returned.own.bag.offerSerial);
    });
}

TEST(CavernCampaignWire, FullKnockwaterSnapshotReservesAllThreatsBeforeCosmetics) {
    PublicView view{.area = Area::cave};
    for (std::uint64_t actor = 1; actor <= 2; ++actor)
        view.players.push_back({actor, {}, {}, std::string(kMaxWireStringBytes, 'x'), true, 2, std::string(48, 'i')});
    auto &expedition = view.expedition;
    expedition = {.cage = {1,2,3}, .generation = 8, .attempt = 27, .revision = 39,
                  .openings = 15, .fishery = 3, .snags = 3, .rig = 1, .phase = 3,
                  .cleared = true, .riding = true, .berries = 1025};
    for (std::uint32_t n = 1; n <= wire::maxHunters; ++n)
        expedition.enemies.push_back({n, n * 4, 37, static_cast<knockwater::Species>(n % 6),
            {9,20,1}, {1,2,3}, .14F, 15, 100, .7F, knockwater::loadRush, 3, n % 2 == 0});
    for (std::size_t n = 0; n < wire::maxPickups; ++n)
        view.pickups.push_back({n + 50U, std::string(48, 'i'), {}});
    for (std::size_t n = 0; n < wire::maxProjectiles; ++n)
        view.projectiles.push_back({n + 80U, {}, {}, {}, 1, PointLight{{}, 1.F, {1,1,1}}});
    view.impacts.resize(wire::maxImpacts);
    const auto bytes = encode(view);
    ASSERT_LE(bytes.size(), wire::payloadBytes);
    const auto decoded = decode_public(bytes);
    ASSERT_TRUE(decoded);
    const auto &state = decoded->expedition;
    EXPECT_EQ(state.generation, 8U);
    EXPECT_EQ(state.attempt, 27U);
    EXPECT_EQ(state.revision, 39U);
    EXPECT_EQ(state.openings, 15U);
    EXPECT_EQ(state.berries, 1025U);
    EXPECT_EQ(state.cage, expedition.cage);
    EXPECT_TRUE(state.cleared && state.riding);
    ASSERT_EQ(state.enemies.size(), wire::maxHunters);
    EXPECT_EQ(decoded->projectiles.size(), wire::maxProjectiles);
    EXPECT_LT(decoded->pickups.size(), wire::maxPickups);
    view.accountSession = true;
    view.tick = equipment_effect_duration(Discipline::magic);
    view.players.clear();
    for (std::uint64_t actor = 1; actor <= maxAccountParty; ++actor)
        view.players.push_back({actor, {}, {}, std::string(maxPlayerNameLength, 'x'), true, 2, std::string(48, 'i')});
    view.players.back().discordVerified = true;
    for (std::uint64_t i = 1; i <= wire::maxAccountWandReleases; ++i)
        view.wandReleases.push_back({i, 1, {}, SoundCue::gameAction1, 1});
    for (std::size_t i = 0; i < maxEquipmentEffects; ++i)
        view.equipmentEffects.push_back({{static_cast<float>(i), 2.F, 3.F}, Discipline::magic,
                                         static_cast<std::uint16_t>(equipment_effect_duration(Discipline::magic) - 1U)});
    const auto packed = encode(view);
    ASSERT_LE(packed.size(), wire::payloadBytes);
    const auto accounts = decode_public(packed);
    ASSERT_TRUE(accounts && accounts->players.size() == maxAccountParty && accounts->players.back().discordVerified);
    EXPECT_EQ(accounts->wandReleases.size(), wire::maxAccountWandReleases);
    EXPECT_EQ(accounts->equipmentEffects.size(), maxEquipmentEffects);
    EXPECT_EQ(accounts->projectiles.size(), wire::maxProjectiles);
    EXPECT_EQ(accounts->expedition.enemies.size(), wire::maxHunters);
    for (std::size_t n = 0; n < state.enemies.size(); ++n) {
        const auto &a = state.enemies[n], &b = expedition.enemies[n];
        EXPECT_EQ(a.species, b.species);
        EXPECT_EQ(a.locked, b.locked);
        EXPECT_EQ(a.serial, b.serial);
        EXPECT_EQ(a.phaseTick, b.phaseTick);
        EXPECT_EQ(a.frozen, b.frozen);
    }
    expedition.enemies[1].id = expedition.enemies[0].id;
    EXPECT_FALSE(decode_public(encode(view)));
    expedition.enemies.clear();
    expedition.openings = 32;
    EXPECT_FALSE(decode_public(encode(view)));
}

TEST(CavernCampaignWire, FluxBombAgeSurvivesTheFullGroundChargeAndBurst) {
    PublicView view{};
    view.tick = 1000;
    view.equipmentEffects.push_back({{1.F, 2.F, 3.F}, Discipline::magic, 0});
    for (auto age : {5U * second - 1U, 5U * second, 5U * second + equipmentBurstTicks - 1U}) {
        view.equipmentEffects.front().age = static_cast<std::uint16_t>(age);
        const auto decoded = decode_public(encode(view));
        ASSERT_TRUE(decoded);
        ASSERT_EQ(decoded->equipmentEffects.size(), 1U);
        EXPECT_EQ(decoded->equipmentEffects.front().age, age);
    }
    view.equipmentEffects.front().age = 5U * second + equipmentBurstTicks;
    EXPECT_FALSE(decode_public(encode(view)));
}

TEST(CavernCampaignWire, RespawnAndPersonalClaimsAreBoundToLife) {
    OwnerView view{.actor = 7};
    view.personal = {5, true, false, false, true, false, true};
    view.life = 19;
    view.breathTicks = 98;
    view.bag.saved = {32,11,1800000000};
    view.bag.claimed = 0xa1;
    view.bag.message = "Ice Wand unlocked";
    view.breathSubmerged = true;
    auto decoded = decode_owner(encode(view));
    ASSERT_TRUE(decoded);
    EXPECT_EQ(decoded->life, 19U);
    EXPECT_EQ(decoded->personal.checkpoint, 5U);
    EXPECT_TRUE(decoded->personal.entered && decoded->personal.eligible && decoded->personal.potion);
    EXPECT_FALSE(decoded->personal.wand || decoded->personal.supperTaken);
    EXPECT_TRUE(decoded->breathSubmerged);
    EXPECT_EQ(decoded->breathTicks, 98U);
    EXPECT_EQ(decoded->bag.saved,view.bag.saved);
    EXPECT_EQ(decoded->bag.claimed,0xa1U);
    EXPECT_EQ(decoded->bag.message,view.bag.message);
    view.personal.checkpoint = 6;
    EXPECT_FALSE(decode_owner(encode(view)));
    const auto intent = decode_intent(encode(Intent{Action::respawn, {}, 0, 19, 5, 7}));
    ASSERT_TRUE(intent);
    EXPECT_EQ(intent->action, Action::respawn);
    EXPECT_EQ(intent->attempt, 7U);
    EXPECT_EQ(intent->life, 19U);
    EXPECT_EQ(intent->generation, 5U);
    EXPECT_FALSE(decode_intent(encode(Intent{Action::respawn, {}, 0, 0})));
    const std::array mixed{InputFrame{1, {}, 0, 0, 0, false, false, false, 19}, InputFrame{2}};
    EXPECT_TRUE(encode_inputs(mixed).empty());
}

class PredictionStep final : public WorldSceneProvider {
  public:
    WorldBounds bounds() const noexcept override { return {{0,0,0}, {64,32,64}}; }
    SceneBiome biome() const noexcept override { return {"test_step", "Prediction Step"}; }
    const MaterialRegistry &materials() const noexcept override { return materials_; }
    Vec3 spawn() const noexcept override { return {6.F,1.01F,8.F}; }
    std::size_t plant_capacity() const noexcept override { return 8; }
    SceneColumnSample sample_column(std::int64_t x, std::int64_t z,
                                    std::span<MaterialId> cells) const override {
        if (!bounds().contains({x,0,z}))
            return {};
        std::fill_n(cells.begin(), height(x), ground_);
        return {.top = height(x)};
    }
    MaterialId material(CellCoord cell) const override {
        return bounds().contains(cell) && cell.y < height(cell.x) ? ground_ : 0;
    }
    DistantSurface navigation_surface(std::int64_t x, std::int64_t) const override {
        return {height(x), materials_[ground_].color};
    }

  private:
    static int height(std::int64_t x) {
        if (x == 39) return 12; // Beyond the step, a wall for nameplate visibility.
        return x < 30 ? 3 : 4;
    }
    MaterialRegistry materials_;
    MaterialId ground_ = materials_.add({"test:ground", {.30F,.25F,.25F,1.F}});
};

void load_prediction_scene(WorldPlay &play) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    while (!play.ready() && std::chrono::steady_clock::now() < deadline) {
        play.pump();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    ASSERT_TRUE(play.ready());
}

TEST(CavernCampaignPresentation, PredictedStepMatchesSoloAcrossFramesCorrectionsAndRespawn) {
    WorldPlay play{WorldDefinition{std::make_shared<PredictionStep>()}};
    ASSERT_NO_FATAL_FAILURE(load_prediction_scene(play));
    LocalMotionPrediction prediction;
    OwnerView owner{.actor = 1};
    owner.motion = MotionView{.feet = play.position(), .grounded = play.grounded()};
    prediction.reconcile(play, owner, true);
    ASSERT_TRUE(prediction.active());
    std::uint32_t step = 0;
    for (std::uint32_t i = 1; i <= 120; ++i) {
        const auto frame = InputFrame::from(i, {.right = 1.F, .sprint = true}, false, false);
        const auto oldFeet = play.position();
        const auto oldEye = play.eye();
        play.tick(motor_input(frame));
        prediction.apply(play, std::array{frame});
        ASSERT_TRUE(prediction.eye(play));
        EXPECT_NEAR(prediction.feet()->y, play.position().y, .001F);
        prediction.advance_presentation(0., .5);
        EXPECT_NEAR(prediction.eye(play)->y, (oldEye.y + play.eye().y) * .5F, .001F);
        prediction.advance_presentation(0., 1.);
        EXPECT_NEAR(prediction.eye(play)->y, play.eye().y, .001F);
        if (play.position().y - oldFeet.y > .25F) {
            EXPECT_LT(std::abs(prediction.eye(play)->y - oldEye.y), .06F);
            step = i;
            break;
        }
    }
    ASSERT_NE(step, 0U);
    // Repeated sideways server corrections replay the same unacknowledged
    // step. Let the visual correction decay, without advancing the motor.
    for (int i = 0; i < 3; ++i) {
        owner.motion->feet.z += .03F;
        prediction.reconcile(play, owner, false);
        prediction.advance_presentation(2., 1.);
        ASSERT_TRUE(prediction.eye(play));
        EXPECT_NEAR(prediction.eye(play)->y, play.eye().y, .002F);
    }
    EXPECT_EQ(prediction.corrections(), 3U);
    // Acknowledge the step, then correct the same ack with one input in
    // flight. Its replay starts from the camera state at the step.
    owner.inputAck = step;
    owner.motion = MotionView{.feet = *prediction.feet(), .grounded = true};
    prediction.reconcile(play, owner, false);
    ASSERT_TRUE(prediction.active());
    prediction.apply(play, std::array{InputFrame{step + 1}});
    prediction.advance_presentation(2., 1.);
    const auto rising = prediction.eye(play)->y;
    EXPECT_LT(rising, prediction.feet()->y + kWorldEyeOffset.y - .15F);
    owner.motion->feet.z += .03F;
    prediction.reconcile(play, owner, false);
    prediction.advance_presentation(2., 1.);
    ASSERT_TRUE(prediction.eye(play));
    EXPECT_NEAR(prediction.eye(play)->y, rising, .002F);
    prediction.discard(play);
    prediction.reconcile(play, owner, true);
    ASSERT_TRUE(prediction.eye(play));
    EXPECT_NEAR(prediction.eye(play)->y, owner.motion->feet.y + kWorldEyeOffset.y, .0001F);
}

TEST(CavernCampaignPresentation, PlayerNamesFitOneLineOfTheGameFont) {
    EXPECT_TRUE(valid_player_name("A"));
    EXPECT_TRUE(valid_player_name("Oak_2 Stone-Hart"));
    EXPECT_FALSE(valid_player_name("Oak_2 Stone-Harts"));
    EXPECT_FALSE(valid_player_name(""));
    EXPECT_FALSE(valid_player_name(" ___"));
    EXPECT_FALSE(valid_player_name("--_"));
    EXPECT_FALSE(valid_player_name(" A"));
    EXPECT_FALSE(valid_player_name("A "));
    EXPECT_FALSE(valid_player_name("A  B"));
    EXPECT_FALSE(valid_player_name("A\nB"));
    EXPECT_FALSE(valid_player_name(std::string_view{"A\0B", 3}));
    EXPECT_FALSE(valid_player_name("A\xFF"));
}

TEST(CavernCampaignPresentation, NametagRequiresVisibleConnectedPeer) {
    WorldPlay play{WorldDefinition{std::make_shared<PredictionStep>()}};
    ASSERT_NO_FATAL_FAILURE(load_prediction_scene(play));
    PlayerView peer{.actor = 2, .feet = {8.F,1.F,8.F}, .name = "Ember_7", .connected = true};
    const auto visible = [&] {
        return player_nametag_anchor(play.terrain(), peer, 1, play.eye());
    };
    ASSERT_TRUE(visible());
    EXPECT_GT(visible()->y, peer.feet.y + 1.64F);
    peer.actor = 1;
    EXPECT_FALSE(visible());
    peer.actor = 2;
    peer.connected = false;
    EXPECT_FALSE(visible());
    peer.connected = true;
    peer.name = "Two\nLines";
    EXPECT_FALSE(visible());
    peer.name = "Ember_7";
    peer.feet = {12.F,1.34F,8.F};
    EXPECT_TRUE(visible());
    peer.feet.x = 15.F; // x=13 is a solid wall taller than both players.
    EXPECT_FALSE(visible());
    peer.feet.x = 31.F;
    EXPECT_FALSE(visible());
}

TEST(CavernCampaignPresentation, LockedAttackSnapsWhileBodyInterpolates) {
    PublicView view{.area = Area::cave, .tick = 42};
    view.expedition.enemies.push_back({1, 5, 19, knockwater::Species::hart, {1,0,0}, {2,0,0}});
    SnapshotHistory samples;
    samples.push(view);
    auto &a = view.expedition.enemies.front();
    a.locked.x = 12.F;
    a.feet.x = 3.F;
    ++a.serial;
    view.tick += 2;
    samples.push(view);
    const auto commit = samples.sample(43.);
    EXPECT_EQ(commit.expedition.enemies.front().locked.x, 12.F);
    EXPECT_EQ(commit.expedition.enemies.front().feet.x, 3.F);
    ++a.phaseTick;
    a.feet.x = 4.F;
    view.tick += 2;
    samples.push(view);
    const auto during = samples.sample(45.);
    EXPECT_EQ(during.expedition.enemies.front().feet.x, 3.5F);
    EXPECT_EQ(during.expedition.enemies.front().locked.x, 12.F);
}

// R, end to end on the host. It is its own short test rather than a step in the
// long two-player walk below: that walk is a closed-loop controller on a narrow
// route and its outcome changes with the exact tick it starts on, so adding even
// a few ticks of unrelated work to it changes whether it passes.
TEST(CavernCampaign, SlotSwapsArePrivateAndRequireAnOwnedItem) {
    Drive game;
    ASSERT_TRUE(game.start());
    auto &a=game.a;
    auto &b=game.b;
    ASSERT_TRUE(game.action(a,Action::choose_discipline,{},2));
    ASSERT_TRUE(game.action(b,Action::choose_discipline,{},2));
    ASSERT_TRUE(game.action(a,Action::assign,{},20)); // Flux Wand from 3 to 1.
    ASSERT_TRUE(game.until([&] {return a.own.bag.saved.binding(0)==2;},120));
    EXPECT_EQ(a.own.bag.saved.binding(2),0U);
    EXPECT_EQ(b.own.bag.saved.layout,0U);
    EXPECT_FALSE(game.action(a,Action::assign,{},90)); // Unowned Ice Wand.
    EXPECT_FALSE(game.action(a,Action::buy,{},0));     // Outside shop.
    EXPECT_FALSE(game.action(a,Action::drink,{},1));   // No potions.
    EXPECT_EQ(a.own.bag.saved.binding(0),2U);
}

TEST(CavernCampaign, WandlightOnlyFillsTheCastersPrivateLightSlot) {
    Drive game;
    ASSERT_TRUE(game.start());
    auto &a = game.a;
    auto &b = game.b;
    ASSERT_TRUE(game.action(a, Action::choose_discipline, {}, 2));
    ASSERT_TRUE(game.action(b, Action::choose_discipline, {}, 2));
    ASSERT_TRUE(game.action(a, Action::secondary));
    ASSERT_TRUE(game.until([&] {
        const auto peer = std::ranges::find(b.shared.players, a.own.actor, &PlayerView::actor);
        return a.own.heldSpot && peer != b.shared.players.end() && peer->lit;
    }, 120));
    EXPECT_FLOAT_EQ(a.own.heldSpot->light.radius, 3.5F);
    EXPECT_FALSE(b.own.heldSpot);
    ASSERT_TRUE(game.action(b, Action::secondary));
    ASSERT_TRUE(game.until([&] { return b.own.held.lit && b.own.heldSpot; }, 120));
    ASSERT_TRUE(a.own.heldSpot);
    EXPECT_EQ(a.own.heldSpot->light.position, a.own.eye);
    EXPECT_EQ(b.own.heldSpot->light.position, b.own.eye);
    ASSERT_TRUE(game.action(a, Action::secondary));
    ASSERT_TRUE(game.until([&] { return !a.own.held.lit; }, 120));
    EXPECT_FALSE(a.own.heldSpot);
    EXPECT_TRUE(b.own.heldSpot);
}

TEST(CavernCampaign, LevelFiveFluxBombReplicatesOneBurstEvenWithAReplayedCommand) {
    LocalHost host(path_from_utf8(CAVERN_CAMPAIGN_PACK_DIR), path_from_utf8(CAVERN_CAMPAIGN_ASSETS),
                   AdmissionMode::accountPipe);
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(30);
    while (!host.ready() && std::chrono::steady_clock::now() < deadline) {
        host.pump_loading();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    ASSERT_TRUE(host.ready() && host.listen(0));
    const auto mageTicket = host.issue_account_ticket(501, "Mage",
        AccountProgress{2, levelThresholds[4]});
    const auto lowTicket = host.issue_account_ticket(502, "Ranger",
        AccountProgress{1, levelThresholds[4] - .5F});
    ASSERT_TRUE(mageTicket && lowTicket);
    Client mage, low;
    ASSERT_TRUE(mage.socket.connect_nonblocking("127.0.0.1", host.port()));
    ASSERT_TRUE(low.socket.connect_nonblocking("127.0.0.1", host.port()));
    ASSERT_TRUE(mage.socket.enqueue_join(mageTicket->token, "Mage"));
    ASSERT_TRUE(low.socket.enqueue_join(lowTicket->token, "Ranger"));
    const auto wait = [&](auto reached) {
        for (unsigned n = 0; n < fluxChargeTicks + 200U && !reached(); ++n) {
            mage.poll();
            low.poll();
            host.step();
            if (n % 10 == 0)
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return reached();
    };
    ASSERT_TRUE(wait([&] {
        return mage.grant && low.grant && mage.own.discipline == 2 && low.own.discipline == 1 &&
               mage.shared.players.size() == 2;
    }));
    const auto cast = [&](Client &client) {
        const auto request = client.request({Action::equipment, {0.F, 1.28F}});
        if (!client.socket.enqueue_command(request) ||
            !wait([&] { return client.receipts.contains(request.requestId); }))
            return CommandStatus::rejected_world_not_ready;
        return client.receipts.at(request.requestId).status;
    };
    EXPECT_EQ(cast(low), CommandStatus::rejected_actor_ineligible);
    ASSERT_TRUE(mage.shared.equipmentEffects.empty());
    const auto original = mage.request({Action::equipment, {0.F, 1.28F}});
    ASSERT_TRUE(mage.socket.enqueue_command(original));
    ASSERT_TRUE(wait([&] { return mage.receipts.contains(original.requestId); }));
    const auto receipt = mage.receipts.at(original.requestId);
    ASSERT_EQ(receipt.status, CommandStatus::committed);
    mage.receipts.erase(original.requestId);
    ASSERT_TRUE(mage.socket.enqueue_command(original));
    ASSERT_TRUE(wait([&] { return mage.receipts.contains(original.requestId); }));
    EXPECT_TRUE(mage.receipts.at(original.requestId).replayed);
    EXPECT_EQ(mage.receipts.at(original.requestId).committedTick, receipt.committedTick);
    EXPECT_EQ(cast(mage), CommandStatus::rejected_actor_ineligible);
    ASSERT_TRUE(wait([&] { return !mage.shared.equipmentEffects.empty() && !low.shared.equipmentEffects.empty(); }));
    ASSERT_EQ(mage.shared.equipmentEffects.size(), 1U);
    ASSERT_EQ(low.shared.equipmentEffects.size(), 1U);
    EXPECT_EQ(mage.shared.equipmentEffects.front().discipline, Discipline::magic);
    EXPECT_EQ(mage.shared.equipmentEffects.front().point, low.shared.equipmentEffects.front().point);
    EXPECT_GT(mage.own.equipmentCooldown, 15U * second);
    EXPECT_EQ(low.own.equipmentCooldown, 0);
    ASSERT_TRUE(wait([&] {
        return low.shared.equipmentEffects.size() == 1U && low.shared.equipmentEffects.front().age >= fluxChargeTicks;
    }));
    ASSERT_TRUE(wait([&] { return low.shared.equipmentEffects.empty() && mage.shared.equipmentEffects.empty(); }));
    EXPECT_GT(mage.own.equipmentCooldown, 9U * second);
    EXPECT_LE(mage.own.equipmentCooldown, 11U * second);
}

TEST(CavernCampaign, RCommitsOnTheHostSpendsManaAndArmsOnlyTheCaster) {
    Drive game;
    ASSERT_TRUE(game.start());
    auto &a = game.a;
    auto &b = game.b;
    ASSERT_TRUE(game.action(a, Action::choose_discipline, {}, 2)); // Mage: Flux Ward, 35 of 100 Mana.
    ASSERT_TRUE(game.action(b, Action::choose_discipline, {}, 2));
    ASSERT_TRUE(game.until([&] { return a.shared.players.size() == 2 && b.shared.players.size() == 2; }, 120));
    EXPECT_FALSE(ability_armed(a.own.ability));
    EXPECT_FALSE(game.action(a, Action::respawn)); // a late R cannot cast Flux Ward
    EXPECT_EQ(a.own.resourceCurrent, 100U);

    ASSERT_TRUE(game.action(a, Action::ability));
    ASSERT_TRUE(game.until([&] { return ability_armed(a.own.ability); }, 60));
    EXPECT_LE(a.own.resourceCurrent, 70U);
    EXPECT_TRUE(a.own.ability.wardAge);
    EXPECT_GT(a.own.ability.cooldownRemaining, 0U);
    // Only the caster's view changes; the other player's ability and mana don't.
    EXPECT_FALSE(ability_armed(b.own.ability));
    EXPECT_EQ(b.own.resourceCurrent, 100U);

    // Negative case: pressing R again while the ward is up is refused and costs nothing.
    const auto mana = a.own.resourceCurrent;
    EXPECT_FALSE(game.action(a, Action::ability));
    game.step(6);
    EXPECT_GE(a.own.resourceCurrent, mana);
}

TEST(CavernCampaign, TwoSocketsFightInKnockwaterAndKeepProgressAcrossWorlds) {
    Drive game;
    // The external harness supplies a normal reusable invite. Locally,
    // exercise the same route with a verified account and a named guest.
    ASSERT_TRUE(game.start(AdmissionMode::accountPipe));
    auto &a = game.a;
    auto &b = game.b;
    ASSERT_NE(a.grant->actorId, b.grant->actorId);
    const bool accounts = a.shared.accountSession;
    EXPECT_EQ(a.grant->displayName, accounts ? "Moon Brook" : "Guest A");
    EXPECT_EQ(b.grant->displayName, accounts ? "Stone" : "Guest B");
    std::cout << "Two independent loopback clients admitted to Birch Brook" << std::endl;
    ASSERT_TRUE(game.action(a, Action::choose_discipline, {}, 2));
    ASSERT_TRUE(game.action(b, Action::choose_discipline, {}, 2));
    ASSERT_TRUE(game.until([&] { return a.shared.players.size() == 2 && b.shared.players.size() == 2; }, 120));
    EXPECT_EQ(a.own.items, std::vector<std::string>{"danger_wand"});
    EXPECT_EQ(a.own.held.kind, held_item::wand);
    EXPECT_TRUE(a.own.held.owned && a.own.held.inHand);
    EXPECT_EQ(a.own.castDuration, 0U);
    EXPECT_EQ(a.own.experience, 0.F);
    EXPECT_EQ(b.own.experience, 0.F);
    if (accounts) {
        const auto selected = game.take_progress_events();
        ASSERT_EQ(selected.size(), 1U); // The other character is a guest.
        EXPECT_EQ(selected.front().discordId, 987654321012345678ULL);
        EXPECT_EQ(selected.front().progress.discipline, 2U);
        EXPECT_EQ(selected.front().progress.experience, 0.F);
        EXPECT_EQ(selected.front().progress.place.area, 1U);
        EXPECT_TRUE(valid_place(selected.front().progress.place));
        EXPECT_TRUE(game.take_progress_events().empty());
    }
    EXPECT_FALSE(game.action(a, Action::choose_discipline, {}, 3));
    EXPECT_FALSE(game.use(a, cave_waypoints().back()));

    for (const auto point : starter_exit_waypoints()) ASSERT_TRUE(game.walk(point, {&a, &b}));
    for (const auto point : trail_waypoints().subspan(1)) ASSERT_TRUE(game.walk(point, {&a, &b}, true));
    const auto cave = cave_waypoints();
    for (const auto point : cave.subspan(1, cave.size() - 2))
        ASSERT_TRUE(game.walk(point, {&a, &b}));
    const auto door = cave.back() + Vec3{0.F,1.23F,0.F};
    const auto approach = cave.back() - normalized(cave.back() - cave[cave.size()-2U]) * 1.2F;
    ASSERT_TRUE(game.walk(approach, {&a, &b}));
    const auto brookVisit = a.visit;
    ASSERT_TRUE(game.use(a, door));
    ASSERT_TRUE(game.until([&] { return a.shared.area == Area::cave; }, 1600));
    EXPECT_NE(a.visit, brookVisit);
    EXPECT_EQ(b.shared.area, Area::brook);
    const auto stale = a.request({Action::jump});
    auto wrong = stale;
    wrong.visit = brookVisit;
    const auto rejection = game.send(a, wrong);
    ASSERT_TRUE(rejection);
    EXPECT_EQ(rejection->status, CommandStatus::rejected_wrong_visit);
    ASSERT_TRUE(game.use(b, door));
    ASSERT_TRUE(game.until([&] {
        return b.shared.area == Area::cave && a.shared.players.size() == 2 && b.shared.players.size() == 2;
    }, 1600));
    ASSERT_TRUE(a.self() && b.self());
    EXPECT_EQ(a.self()->discordVerified, accounts);
    EXPECT_EQ(a.self()->name, a.grant->displayName);
    EXPECT_FALSE(b.self()->discordVerified);
    EXPECT_EQ(b.self()->name, b.grant->displayName);
    EXPECT_EQ(a.own.personal.checkpoint, 0U);
    EXPECT_EQ(a.own.breathTicks, kWorldBreathTicks);
    EXPECT_FALSE(a.shared.expedition.complete);
    EXPECT_FALSE(a.shared.expedition.openings);
    EXPECT_EQ(b.shared.expedition.generation, a.shared.expedition.generation);
    // Delayed packets from a previous life, hunt and boss attempt must be
    // refused even when the session and the current visit are still valid.
    for (const auto intent : std::array{
            Intent{Action::jump, {}, 0, a.own.life + 1U},
            Intent{Action::jump, {}, 0, a.own.life, a.shared.expedition.generation + 1U},
            Intent{Action::jump, {}, 0, a.own.life, a.shared.expedition.generation,
                   a.shared.expedition.attempt + 1U}}) {
        auto request = a.request(intent);
        request.payload = encode(intent);
        const auto receipt = game.send(a, request);
        ASSERT_TRUE(receipt);
        EXPECT_EQ(receipt->status, CommandStatus::rejected_actor_ineligible);
    }
    ASSERT_TRUE(game.walk(knockwater::route[1], {&a, &b}));
    // Walk within the collision-ready vicinity before checking for the camp.
    const auto lookout = lerp(knockwater::route[1], knockwater::route[2], .4F);
    ASSERT_TRUE(game.walk(lookout, {&a, &b}));
    const auto skipper = [](const Client &client) -> const knockwater::Enemy * {
        for (const auto &target : client.shared.expedition.enemies)
            if (target.species == knockwater::Species::skipper && target.health > 0.F &&
                length(target.feet - knockwater::camps[0]) < 48.F)
                return &target;
        return nullptr;
    };
    ASSERT_TRUE(game.until([&] { return skipper(a) && skipper(b); }, 240));
    EXPECT_EQ(skipper(a)->id, skipper(b)->id);
    // Enter together and attack through ordinary Arc Bolt casts. Resolve
    // damage and XP on the host rather than altering the fixture directly.
    ASSERT_TRUE(game.walk(knockwater::route[2], {&a, &b}));
    GameCommandEnvelope original{};
    bool sawCast = false;
    for (unsigned cast = 0; cast < 24 && skipper(a); ++cast) {
        const auto point = skipper(a)->feet + Vec3{0,.48F,0};
        const auto request = a.request({Action::attack, aimed(point - a.own.eye)});
        const auto result = game.send(a, request);
        ASSERT_TRUE(result);
        if (result->status == CommandStatus::committed) original = request;
        (void)game.action(b, Action::attack, aimed(point - b.own.eye));
        game.step(62);
        sawCast |= a.own.held.lastUse && a.own.held.lastUse->kind == held_item::wand &&
                   a.own.held.lastUse->matchesHeld;
    }
    EXPECT_TRUE(sawCast);
    ASSERT_TRUE(a.receipts.contains(original.requestId));
    const auto originalReceipt = a.receipts.at(original.requestId);
    ASSERT_FALSE(skipper(a));
    ASSERT_FALSE(skipper(b));
    EXPECT_GT(a.own.experience, 0.F);
    EXPECT_GT(b.own.experience, 0.F);
    EXPECT_GT(a.own.experience + b.own.experience, 52.F); // shared damage credit

    const auto xp = a.own.experience;
    if (accounts) {
        const auto earned = game.take_progress_events();
        ASSERT_EQ(earned.size(), 1U); // Coalesce multiple hits to the latest total.
        EXPECT_EQ(earned.front().discordId, 987654321012345678ULL);
        EXPECT_EQ(earned.front().progress.discipline, 2U);
        EXPECT_EQ(earned.front().progress.experience, xp);
        EXPECT_EQ(earned.front().progress.place.area, 2U);
        EXPECT_TRUE(valid_place(earned.front().progress.place));
    }
    const auto inventory = a.own.items;
    const auto prior = *a.grant;
    a.grant.reset();
    a.socket.disconnect();
    ASSERT_TRUE(game.until([&] {
        const auto actor = std::ranges::find(b.shared.players, prior.actorId, &PlayerView::actor);
        return actor != b.shared.players.end() && !actor->connected;
    }, 120));
    ASSERT_TRUE(a.socket.connect_nonblocking("127.0.0.1", game.port()));
    ASSERT_TRUE(a.socket.enqueue_resume(prior.session, prior.resumeProof.token));
    ASSERT_TRUE(game.until([&] { return a.grant && a.grant->controlGeneration > prior.controlGeneration; }, 120));
    EXPECT_EQ(a.grant->actorId, prior.actorId);
    EXPECT_EQ(a.grant->displayName, prior.displayName);
    ASSERT_TRUE(a.self());
    EXPECT_EQ(a.self()->discordVerified, accounts);
    const auto replay = game.send(a, original);
    ASSERT_TRUE(replay);
    EXPECT_TRUE(replay->replayed);
    EXPECT_EQ(replay->committedTick, originalReceipt.committedTick);
    EXPECT_EQ(replay->status, originalReceipt.status);
    EXPECT_EQ(a.own.experience, xp);
    EXPECT_EQ(a.own.items, inventory);
    ASSERT_TRUE(game.walk(knockwater::route[1], {&a, &b}));
    ASSERT_TRUE(game.walk(knockwater::spawn, {&a, &b}));
    ASSERT_TRUE(game.use(a, knockwater::exit + Vec3{0.F,1.23F,0.F}));
    ASSERT_TRUE(game.until([&] { return a.shared.area == Area::brook; }, 1600));
    ASSERT_TRUE(a.self());
    EXPECT_EQ(a.self()->discordVerified, accounts);
    EXPECT_EQ(a.own.experience, xp);
    EXPECT_EQ(b.shared.area, Area::cave);
    ASSERT_TRUE(game.use(a, door));
    ASSERT_TRUE(game.until([&] { return a.shared.area == Area::cave; }, 1600));
    ASSERT_TRUE(game.walk(knockwater::route[1], {&a, &b}));
    ASSERT_TRUE(game.walk(lookout, {&a, &b}));
    EXPECT_EQ(a.own.experience, xp);
    EXPECT_EQ(a.own.items, inventory);
    EXPECT_FALSE(skipper(a));
    EXPECT_FALSE(skipper(b));

    // Split up. Let the second camp's Night Shade kill A while B stays
    // behind. R restores the same actor and inventory, once, at dry feet.
    ASSERT_TRUE(game.walk(knockwater::route[2], {&a}, true));
    ASSERT_TRUE(game.walk(knockwater::route[3], {&a}, true));
    // The shade can land a lethal hit before the runner reaches the
    // camp center. Stop inside its approach and wait for the actual death.
    const auto secondCamp = knockwater::camps[1];
    const auto shadeApproach = lerp(knockwater::route[3], secondCamp, .72F);
    ASSERT_TRUE(game.walk(shadeApproach, {&a}, true));
    ASSERT_NE(a.self(), nullptr);
    ASSERT_LT(length(a.self()->feet - secondCamp), 12.F);
    const auto priorLife = a.own.life;
    ASSERT_TRUE(game.until([&] { return a.own.dead; }, 36U * kWorldTicksPerSecond));
    ASSERT_FALSE(b.own.dead);
    EXPECT_FALSE(game.action(a, Action::ability));
    const auto retry = a.request({Action::respawn});
    const auto revived = game.send(a, retry);
    ASSERT_TRUE(revived);
    ASSERT_EQ(revived->status, CommandStatus::committed);
    ASSERT_TRUE(game.until([&] { return !a.own.dead && a.own.life != priorLife; }, 1600));
    ASSERT_NE(a.self(), nullptr);
    EXPECT_EQ(a.own.life, priorLife + 1U);
    EXPECT_EQ(a.own.actor, prior.actorId);
    EXPECT_EQ(a.own.experience, xp);
    EXPECT_EQ(a.own.items, inventory);
    EXPECT_EQ(a.own.breathTicks, kWorldBreathTicks);
    EXPECT_LT(length(a.self()->feet - knockwater::spawn), 1.F);
    const auto duplicate = game.send(a, retry);
    ASSERT_TRUE(duplicate && duplicate->replayed);
    EXPECT_EQ(duplicate->committedTick, revived->committedTick);
    EXPECT_EQ(a.own.life, priorLife + 1U);
    EXPECT_FALSE(skipper(b));
    const auto moved = game.take_progress_events();
    if (accounts) {
        // The two transfers must persist even at identical XP. The final
        // position can come from the last periodic save before the retry.
        ASSERT_EQ(moved.size(), 1U);
        EXPECT_EQ(moved.front().discordId, 987654321012345678ULL);
        EXPECT_EQ(moved.front().progress.discipline, 2U);
        EXPECT_EQ(moved.front().progress.experience, xp);
        EXPECT_EQ(moved.front().progress.rewards, a.own.bag.saved);
        EXPECT_EQ(moved.front().progress.place.area, 2U);
        EXPECT_TRUE(valid_place(moved.front().progress.place));
    } else EXPECT_TRUE(moved.empty());
}

TEST(CavernCampaignWire, WandReleasesKeepTheLatestWindowAndRejectInvalidCuesOrAges) {
    PublicView view{.tick = 120};
    for (std::uint64_t serial = 1; serial <= wire::maxWandReleases + 1; ++serial)
        view.wandReleases.push_back({serial, 17, {1.F, 2.F, 3.F}, SoundCue::gameAction2, 3});
    const auto decoded = decode_public(encode(view));
    ASSERT_TRUE(decoded);
    ASSERT_EQ(decoded->wandReleases.size(), wire::maxWandReleases);
    EXPECT_EQ(decoded->wandReleases.front().serial, 2U);
    EXPECT_EQ(decoded->wandReleases.back().serial, wire::maxWandReleases + 1);
    EXPECT_EQ(decoded->wandReleases.front().cue, SoundCue::gameAction2);
    EXPECT_EQ(decoded->wandReleases.front().origin, (Vec3{1.F, 2.F, 3.F}));
    view.wandReleases.push_back(view.wandReleases.back());
    EXPECT_FALSE(decode_public(encode(view))); // Duplicate serial.
    auto &last = view.wandReleases.back();
    ++last.serial;
    last.cue = SoundCue::landing;
    EXPECT_FALSE(decode_public(encode(view)));
    last.cue = SoundCue::gameAction3;
    last.age = wire::maxWandAgeTicks + 1;
    EXPECT_FALSE(decode_public(encode(view)));
    last.age = 6;
    view.tick = 5;
    EXPECT_FALSE(decode_public(encode(view)));
}

TEST(CavernCampaignPresentation, WandReleasesPlayOncePerCasterAndRespectListenerChanges) {
    WandReleasePlayback playback;
    WorldSoundFacts facts{123};
    const Vec3 listener{5, 2, 1}, peer{8, 3, 1};
    PublicView view{.area = Area::cave, .tick = 90};
    view.wandReleases = {{5, 1, {}, SoundCue::gameAction2, 3}, {6, 2, peer, SoundCue::gameAction3, 3}};
    playback.observe(view, Area::brook, 1, listener, &facts);
    EXPECT_FALSE(facts.pop());
    playback.observe(view, Area::cave, 1, listener, &facts);
    playback.observe(view, Area::cave, 1, listener, &facts);
    const auto own = facts.pop(), nearby = facts.pop();
    ASSERT_TRUE(own && nearby);
    EXPECT_EQ(own->session, 123U);
    EXPECT_EQ(own->tick, 87U);
    EXPECT_EQ(nearby->tick, own->tick);
    EXPECT_NE(nearby->order, own->order);
    EXPECT_EQ(own->position, listener);
    EXPECT_EQ(own->cue, SoundCue::gameAction2);
    EXPECT_EQ(nearby->position, peer);
    EXPECT_EQ(nearby->cue, SoundCue::gameAction3);
    EXPECT_FALSE(facts.pop());

    view.wandReleases = {{7, 2, peer, SoundCue::gameAction3, 0}};
    playback.observe(view, Area::cave, 1, peer + Vec3{wandSoundRange + 1.F, 0, 0}, &facts);
    playback.observe(view, Area::cave, 1, listener, &facts);
    EXPECT_FALSE(facts.pop()); // Walking into earshot cannot replay a past release.
    view.wandReleases.front().serial = 8;
    playback.observe(view, Area::cave, 1, listener, nullptr);
    playback.observe(view, Area::cave, 1, listener, &facts);
    EXPECT_FALSE(facts.pop());

    view.wandReleases.front().serial = 9;
    playback.baseline(view); // A reconnect can arrive mid-volley.
    view.wandReleases.push_back({10, 2, peer, SoundCue::gameAction1, 0});
    playback.observe(view, Area::cave, 1, listener, &facts);
    const auto fresh = facts.pop();
    ASSERT_TRUE(fresh);
    EXPECT_EQ(fresh->cue, SoundCue::gameAction1);
    EXPECT_FALSE(facts.pop());
}

TEST(CavernCampaign, HeldScimitarUsesHostClockAndStopsWithoutFreshInput) {
    if (!private_test_argument("CAVERN_CAMPAIGN_TEST_INVITE").empty())
        GTEST_SKIP() << "The external invite cannot seed a returning character.";
    Drive game;
    ASSERT_TRUE(game.start(AdmissionMode::accountPipe, AccountProgress{3,0.F,{0,Rewards::blade}}));
    auto &a = game.a;
    const auto &blade = campaignWeaponVariants[static_cast<std::size_t>(DungeonWeapon::scimitar)];
    ASSERT_TRUE(game.action(a,Action::select_slot,{},static_cast<std::uint8_t>(blade.slot)));
    ASSERT_TRUE(game.until([&]{return a.own.heldItem == blade.id;},60));
    const auto last = [&]() -> std::uint64_t {
        return a.own.held.lastUse ? a.shared.tick - a.own.held.lastUse->age : 0;
    };
    ASSERT_TRUE(game.action(a,Action::attack));
    ASSERT_TRUE(game.until([&]{return a.own.castDuration == 10U;},20));
    EXPECT_EQ(a.own.castLabel,"Scimitar Slash");
    ASSERT_TRUE(game.until([&]{return last() != 0;},30));
    const auto tap = last();
    game.step(80);
    EXPECT_EQ(last(),tap);

    ASSERT_TRUE(game.action(a,Action::attack));
    ASSERT_TRUE(a.move({.sweepHeld = true}));
    ASSERT_TRUE(game.until([&]{return last() > tap;},30));
    auto contact = last();
    for (int n=0; n<2; ++n) {
        ASSERT_TRUE(game.until([&]{return last() > contact;},90));
        EXPECT_EQ(last() - contact,54U);
        contact = last();
    }
    ASSERT_TRUE(a.move({}));
    game.step(90);
    EXPECT_EQ(last(),contact);
    ASSERT_TRUE(game.action(a,Action::attack));
    ASSERT_TRUE(a.move({.sweepHeld = true}));
    ASSERT_TRUE(game.until([&]{return last() > contact;},30));
    contact = last();
    game.step(90,false);
    EXPECT_EQ(last(),contact);
    // Stale held input cannot auto-swing the regular sword after a slot change.
    constexpr auto sword = birch_demo::firstDangerousItemSlot +
        static_cast<std::size_t>(birch_demo::DangerousItem::sword);
    ASSERT_TRUE(game.action(a,Action::select_slot,{},static_cast<std::uint8_t>(sword)));
    game.step(90);
    EXPECT_EQ(a.own.heldItem,"danger_sword");
    EXPECT_EQ(last(),contact);
}

TEST(CavernCampaign, RestoredLongbowDrawAndArrowSpeedReachBothClients) {
    if (!private_test_argument("CAVERN_CAMPAIGN_TEST_INVITE").empty())
        GTEST_SKIP() << "The external invite cannot seed a returning character.";
    Drive game;
    ASSERT_TRUE(game.start(AdmissionMode::accountPipe, AccountProgress{1,0.F,{0,Rewards::bow}}));
    auto &a = game.a;
    auto &b = game.b;
    ASSERT_TRUE(game.action(b, Action::choose_discipline, {}, 1));
    ASSERT_TRUE(game.until([&] { return a.shared.players.size() == 2 && b.shared.players.size() == 2; },120));
    const auto &bow = campaignWeaponVariants[static_cast<std::size_t>(DungeonWeapon::longbow)];
    ASSERT_TRUE(game.action(a,Action::select_slot,{},static_cast<std::uint8_t>(bow.slot)));
    ASSERT_TRUE(game.until([&]{return a.own.heldItem == bow.id;},60));
    constexpr Aim aim{0.F,-.3F};
    ASSERT_TRUE(game.action(a,Action::attack,aim));
    ASSERT_TRUE(game.until([&]{return a.own.castDuration == 72U;},30));
    EXPECT_EQ(a.own.castLabel,bow.castLabel);
    game.step(74);
    EXPECT_TRUE(a.shared.projectiles.empty());
    ASSERT_TRUE(game.action(a,Action::release,aim));
    ASSERT_TRUE(game.until([&]{return !a.shared.projectiles.empty() && !b.shared.projectiles.empty();},60));
    for (const auto *player : {&a,&b}) {
        ASSERT_EQ(player->shared.projectiles.size(),1U);
        EXPECT_NEAR(length(player->shared.projectiles.front().velocity),28.5F,.5F);
    }
}

TEST(CavernCampaign, BullseyeIsOneFastLitArrowForBothPlayers) {
    Drive game;
    ASSERT_TRUE(game.start());
    auto &a = game.a;
    auto &b = game.b;
    ASSERT_TRUE(game.action(a, Action::choose_discipline, {}, 1));
    ASSERT_TRUE(game.action(b, Action::choose_discipline, {}, 1));
    ASSERT_TRUE(game.until([&] { return a.shared.players.size() == 2 && b.shared.players.size() == 2; },120));
    ASSERT_TRUE(game.action(a, Action::ability));
    ASSERT_TRUE(game.until([&] { return ability_armed(a.own.ability); },60));
    EXPECT_GE(a.own.resourceCurrent,20U);
    EXPECT_LT(a.own.resourceCurrent,30U);
    EXPECT_FALSE(ability_armed(b.own.ability));
    constexpr Aim aim{0.F,-.3F};
    ASSERT_TRUE(game.action(a,Action::attack,aim));
    ASSERT_TRUE(game.until([&]{return a.own.castDuration == 48U;},30));
    game.step(50);
    EXPECT_TRUE(a.shared.projectiles.empty());
    ASSERT_TRUE(game.action(a,Action::release,aim));
    ASSERT_TRUE(game.until([&]{return !a.shared.projectiles.empty() && !b.shared.projectiles.empty();},60));
    for (const auto *player : {&a,&b}) {
        ASSERT_EQ(player->shared.projectiles.size(),1U);
        const auto &shot = player->shared.projectiles.front();
        EXPECT_NEAR(length(shot.velocity),57.F,.5F);
        EXPECT_EQ(shot.acceleration, Vec3{});
        ASSERT_TRUE(shot.light);
        EXPECT_GT(shot.light->color.z,shot.light->color.x);
    }
    EXPECT_FALSE(ability_armed(a.own.ability));
    // No dodges or hits in the house. Both Rangers refill independently.
    ASSERT_TRUE(game.until([&]{return a.own.resourceCurrent >= 30U && b.own.resourceCurrent >= 60U;},
                           3U * kWorldTicksPerSecond));
}

TEST(CavernCampaign, WandReleaseReachesCasterAndPeerOnlyAfterLaunch) {
    Drive game;
    ASSERT_TRUE(game.start());
    auto &a = game.a;
    auto &b = game.b;
    ASSERT_TRUE(game.action(a, Action::choose_discipline, {}, 2));
    ASSERT_TRUE(game.action(b, Action::choose_discipline, {}, 2));
    ASSERT_TRUE(game.until([&] { return a.shared.players.size() == 2 && b.shared.players.size() == 2; }, 120));
    ASSERT_TRUE(game.action(a, Action::attack, {0.F, 1.F}));
    game.step(8);
    EXPECT_TRUE(a.shared.wandReleases.empty());
    EXPECT_TRUE(b.shared.wandReleases.empty());
    ASSERT_TRUE(game.until([&] { return !a.shared.wandReleases.empty() && !b.shared.wandReleases.empty(); }, 100));
    ASSERT_EQ(a.shared.wandReleases.size(), 1U);
    ASSERT_EQ(b.shared.wandReleases.size(), 1U);
    const auto release = a.shared.wandReleases.front();
    EXPECT_EQ(release.caster, a.own.actor);
    EXPECT_EQ(release.serial, b.shared.wandReleases.front().serial);
    EXPECT_EQ(release.cue, SoundCue::gameAction1);
    EXPECT_LT(a.own.resourceCurrent, 100U);
    WandReleasePlayback caster, peer;
    WorldSoundFacts casterAudio{41}, peerAudio{42};
    for (int frame = 0; frame < 3; ++frame) {
        caster.observe(a.shared, Area::brook, a.own.actor, a.own.eye, &casterAudio);
        peer.observe(b.shared, Area::brook, b.own.actor, b.own.eye, &peerAudio);
        game.step(6);
    }
    const auto own = casterAudio.pop(), nearby = peerAudio.pop();
    ASSERT_TRUE(own && nearby);
    EXPECT_EQ(own->tick, nearby->tick);
    EXPECT_EQ(own->cue, release.cue);
    EXPECT_EQ(nearby->cue, release.cue);
    EXPECT_EQ(nearby->position, release.origin);
    EXPECT_FALSE(casterAudio.pop());
    EXPECT_FALSE(peerAudio.pop());
    ASSERT_TRUE(game.until([&] { return a.shared.wandReleases.empty() && b.shared.wandReleases.empty(); }, 60));

    // Losing control during windup cancels a cast on the host. A command
    // receipt or cast animation alone must never make the other player hear it.
    ASSERT_TRUE(game.action(b, Action::attack, {0.F, 1.F}));
    ASSERT_TRUE(game.until([&] { return b.own.castDuration != 0; }, 24));
    const auto leaving = b.own.actor;
    b.grant.reset();
    b.socket.disconnect();
    ASSERT_TRUE(game.until([&] {
        const auto player = std::ranges::find(a.shared.players, leaving, &PlayerView::actor);
        return player != a.shared.players.end() && !player->connected;
    }, 24));
    for (unsigned tick = 0; tick < 60; ++tick) {
        game.step();
        ASSERT_TRUE(a.shared.wandReleases.empty());
    }
}

} // namespace
