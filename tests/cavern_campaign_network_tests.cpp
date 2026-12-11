#include "../games/dangerous_cavern/campaign_host.hpp"
#include "../games/dangerous_cavern/campaign_client.hpp"
#include "../games/dangerous_cavern/campaign_protocol.hpp"
#include "../games/dangerous_cavern/opening_study.hpp"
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
#include <map>
#include <memory>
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

    bool move(Motion motion) {
        return socket.enqueue_actor_input({grant->controlGeneration, visit, ++sequence, encode(motion)});
    }

    GameCommandEnvelope request(Intent intent) {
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
    std::uint32_t sequence{};
    std::uint64_t nextId{1};
};

class Drive {
  public:
    Client a, b;

    bool start() {
        char *value{};
        std::size_t size{};
        if (_dupenv_s(&value, &size, "CAVERN_CAMPAIGN_TEST_INVITE") != 0) return false;
        const std::unique_ptr<char, decltype(&std::free)> external(value, std::free);
        std::uint16_t port{};
        std::uint64_t token{};
        if (external) {
            const auto invite = birch::identity::decode_opaque_invite(external.get());
            if (!invite || invite->host != "127.0.0.1") return false;
            port = invite->port;
            token = invite->inviteToken;
            next_ = Clock::now();
            std::cout << "Pacing against the independent headless campaign host" << std::endl;
        } else {
            host_ = std::make_unique<LocalHost>(path_from_utf8(CAVERN_CAMPAIGN_PACK_DIR),
                                                path_from_utf8(CAVERN_CAMPAIGN_ASSETS));
            const auto limit = Clock::now() + std::chrono::seconds(30);
            while (!host_->ready() && Clock::now() < limit) {
                host_->pump_loading();
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            if (!host_->ready() || !host_->listen(0)) return false;
            port = host_->port();
            token = host_->issue_invite().token;
        }
        port_ = port;
        return a.socket.connect_nonblocking("127.0.0.1", port_) &&
               b.socket.connect_nonblocking("127.0.0.1", port_) &&
               a.socket.enqueue_join(token, "Guest A") && b.socket.enqueue_join(token, "Guest B") &&
               until([&] { return a.grant && b.grant && a.own.actor && b.own.actor; }, 120);
    }

    [[nodiscard]] std::uint16_t port() const noexcept { return port_; }

    void step(unsigned count = 1) {
        for (unsigned n = 0; n < count; ++n) {
            a.poll();
            b.poll();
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
    EXPECT_FALSE(client.connect(birch::identity::encode_opaque_invite({"192.0.2.1", 12000, 1})));
    EXPECT_EQ(client.phase(), ClientPhase::failed);

    std::uint16_t unusedPort{};
    {
        SessionScheduler scheduler({1, 1});
        SessionLoopbackServer listener(scheduler, {}, {});
        ASSERT_TRUE(listener.listen(0));
        unusedPort = listener.port();
    }
    (void)client.connect(birch::identity::encode_opaque_invite({"127.0.0.1", unusedPort, 1}));
    client.poll(campaign::Client::Clock::now() + std::chrono::seconds(5));
    EXPECT_EQ(client.phase(), ClientPhase::failed);
    EXPECT_FALSE(client.public_view());
    EXPECT_FALSE(client.send({Action::interact}));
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

TEST(CavernCampaignClient, StopsOnFocusLossAndResumesTheSameActor) {
    using ProductionClient = campaign::Client;
    LocalHost host(path_from_utf8(CAVERN_CAMPAIGN_PACK_DIR), path_from_utf8(CAVERN_CAMPAIGN_ASSETS));
    const auto startLimit = ProductionClient::Clock::now() + std::chrono::seconds(30);
    while (!host.ready() && ProductionClient::Clock::now() < startLimit) {
        host.pump_loading();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    ASSERT_TRUE(host.listen(0));
    const auto invite = birch::identity::encode_opaque_invite({"127.0.0.1", host.port(), host.issue_invite().token});
    ProductionClient a, b;
    ASSERT_TRUE(a.connect(invite, "A"));
    ASSERT_TRUE(b.connect(invite, "B"));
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
    EXPECT_NEAR(other->aim.yaw, 1.22F, .001F);
    EXPECT_NEAR(other->aim.pitch, .14F, .001F);
    ASSERT_TRUE(a.reconnect());
    EXPECT_EQ(a.phase(), ClientPhase::reconnecting);
    EXPECT_FALSE(a.send({Action::attack, alongAisle}));
    step(48);
    ASSERT_EQ(a.phase(), ClientPhase::playing) << a.error();
    EXPECT_EQ(a.owner_view()->actor, actor);
    EXPECT_GT(a.control_generation(), generation);
    ASSERT_TRUE(a.replay(*selection));
    step(20);
    ASSERT_TRUE(a.receipt(*selection));
    EXPECT_TRUE(a.receipt(*selection)->replayed);
    EXPECT_EQ(a.receipt(*selection)->status, CommandStatus::committed);
    EXPECT_EQ(a.owner_view()->items, std::vector<std::string>{"danger_wand"});
    EXPECT_EQ(b.phase(), ClientPhase::playing);
    EXPECT_EQ(host.connected_peers(), 2U);
}

TEST(CavernCampaignWire, RejectsOutOfRangeAndTrailingIntent) {
    EXPECT_FALSE(decode_motion(encode(Motion{.forward = 1.01F})));
    EXPECT_FALSE(decode_motion(encode(Motion{.aim = {.yaw = 4.F}})));
    EXPECT_FALSE(decode_intent(encode(Intent{Action::choose_discipline, {}, 4})));
    auto payload = encode(Intent{Action::interact});
    payload.push_back(std::byte{1});
    EXPECT_FALSE(decode_intent(payload));
}

TEST(CavernCampaignWire, AllNineModelsSurviveAFullDescentProjection) {
    PublicView view{.area = Area::descent};
    for (std::uint64_t actor = 1; actor <= 2; ++actor)
        view.players.push_back({actor, {}, {}, std::string(kMaxWireStringBytes, 'x'), true, 2, "danger_wand"});
    constexpr std::array models{EnemyModel::nightShade, EnemyModel::cavernGlassback, EnemyModel::seamCrab,
        EnemyModel::cavernLanternShade, EnemyModel::seamCrab, EnemyModel::cavernGiant,
        EnemyModel::cavernPrismShade, EnemyModel::cavernSporeBell, EnemyModel::seamCrab};
    for (std::size_t n = 0; n < models.size(); ++n)
        view.enemies.push_back({n + 10U, 0, {}, {}, 1.F, std::string(48, 'm'), 2.F, true,
            EnemyPose{.model = models[n], .windingUp = true}});
    for (std::size_t n = 0; n < wire::maxPickups; ++n)
        view.pickups.push_back({n + 50U, std::string(48, 'i'), {}});
    for (std::size_t n = 0; n < wire::maxProjectiles; ++n)
        view.projectiles.push_back({n + 80U, {}, {}, {}, 1, PointLight{{}, 1.F, {1,1,1}}});
    const auto bytes = encode(view);
    ASSERT_LE(bytes.size(), wire::payloadBytes);
    const auto decoded = decode_public(bytes);
    ASSERT_TRUE(decoded);
    ASSERT_EQ(decoded->enemies.size(), 9U);
    EXPECT_EQ(decoded->pickups.size(), wire::maxPickups);
    for (std::size_t n = 0; n < models.size(); ++n)
        EXPECT_EQ(decoded->enemies[n].pose.model, models[n]);
}

TEST(CavernCampaign, TwoSocketsUseTheAuthoredDescentAndKeepItsProgress) {
    Drive game;
    ASSERT_TRUE(game.start());
    auto &a = game.a;
    auto &b = game.b;
    ASSERT_NE(a.grant->actorId, b.grant->actorId);
    std::cout << "Two independent loopback clients admitted to Birch Brook" << std::endl;
    ASSERT_TRUE(game.action(a, Action::choose_discipline, {}, 2));
    ASSERT_TRUE(game.action(b, Action::choose_discipline, {}, 2));
    ASSERT_TRUE(game.until([&] { return a.shared.players.size() == 2 && b.shared.players.size() == 2; }, 120));
    EXPECT_EQ(a.own.items, std::vector<std::string>{"danger_wand"});
    EXPECT_EQ(a.own.experience, 0.F);
    EXPECT_EQ(b.own.experience, 0.F);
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
    ASSERT_TRUE(game.until([&] { return a.shared.area == Area::descent; }, 1600));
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
        return b.shared.area == Area::descent && a.shared.players.size() == 2 && b.shared.players.size() == 2;
    }, 1600));
    EXPECT_EQ(a.shared.enemies.size(), 9U);
    EXPECT_EQ(a.shared.rooms[0].guardsRemaining, 2U);
    EXPECT_EQ(a.shared.rooms[1].guardsRemaining, 3U);
    EXPECT_EQ(a.shared.rooms[2].guardsRemaining, 4U);
    EXPECT_EQ(a.shared.keys, 0U);
    EXPECT_FALSE(a.shared.sealOpen);
    std::cout << "Two actors reached the authored Descent through the Birch Brook entrance\n";

    for (const auto point : std::array{dungeon::at(36,73,88), dungeon::at(49,73,93), opening::overlook})
        ASSERT_TRUE(game.walk(point, {&a, &b}));

    const auto clear = [&](std::uint8_t room, unsigned maxCasts) {
        const auto report = [&] {
            std::cerr << "Room " << unsigned(room) << " still has " << unsigned(a.shared.rooms[room].guardsRemaining)
                      << " guardians; health " << a.own.health << ',' << b.own.health
                      << " XP " << a.own.experience << ',' << b.own.experience << '\n';
            for (const auto &enemy : a.shared.enemies)
                if (enemy.room == room && enemy.health > 0.F)
                    std::cerr << "  guard=" << enemy.id << " hp=" << enemy.health << " feet="
                              << enemy.feet.x << ',' << enemy.feet.y << ',' << enemy.feet.z << '\n';
        };
        for (unsigned cast = 0; cast < maxCasts; ++cast) {
            std::vector<Vec3> visibleRoster;
            for (const auto &view : a.shared.enemies)
                if (view.room == room && view.health > 0.F) visibleRoster.push_back(view.aimPoint);
            if (visibleRoster.empty()) return true;
            // Both actual Arc Bolts are aimed using the last shared enemy box.
            // Let the ordinary cast, projectile, and confirmed hit ticks run.
            const auto point = visibleRoster[cast % visibleRoster.size()];
            if (a.own.health <= 0.F || b.own.health <= 0.F) {
                report();
                return false;
            }
            (void)game.action(a, Action::attack, aimed(point - a.own.eye));
            (void)game.action(b, Action::attack, aimed(point - b.own.eye));
            game.step(62);
        }
        report();
        return a.shared.rooms[room].guardsRemaining == 0;
    };
    const auto chest = [&](std::size_t room) { return descent::rooms[room].chest + Vec3{0.F,.42F,0.F}; };
    const auto claim = [&](unsigned room, GameCommandEnvelope *record = nullptr) {
        const auto aRequest = a.request({Action::interact, aimed(chest(room) - a.own.eye)});
        const auto bRequest = b.request({Action::interact, aimed(chest(room) - b.own.eye)});
        if (!a.socket.enqueue_command(aRequest) || !b.socket.enqueue_command(bRequest)) return false;
        if (record) *record = aRequest;
        game.step(14);
        return a.shared.keys == room + 1U && b.shared.keys == room + 1U &&
               a.shared.rooms[room].opened && b.shared.rooms[room].opened &&
               a.receipts.contains(aRequest.requestId) && b.receipts.contains(bRequest.requestId) &&
               a.receipts.at(aRequest.requestId).status == CommandStatus::committed &&
               b.receipts.at(bRequest.requestId).status == CommandStatus::committed;
    };

    constexpr auto route = descent::routes;
    ASSERT_TRUE(game.walk(route[0], {&a, &b}));
    ASSERT_TRUE(game.use(a, chest(0)));
    game.step(14);
    EXPECT_EQ(a.shared.keys, 0U);
    ASSERT_TRUE(clear(0, 64));
    GameCommandEnvelope original;
    ASSERT_TRUE(claim(0, &original));
    const auto originalReceipt = a.receipts.at(original.requestId);
    EXPECT_GT(a.own.experience, 0.F);
    EXPECT_GT(b.own.experience, 0.F);

    const auto xp = a.own.experience;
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
    const auto replay = game.send(a, original);
    ASSERT_TRUE(replay);
    EXPECT_TRUE(replay->replayed);
    EXPECT_EQ(replay->committedTick, originalReceipt.committedTick);
    EXPECT_EQ(replay->status, originalReceipt.status);
    EXPECT_EQ(a.shared.keys, 1U);
    EXPECT_EQ(a.own.experience, xp);
    EXPECT_EQ(a.own.items, inventory);

    // Use the dry approach before walking to each active formation's chest.
    for (std::size_t i = 1; i <= 5; ++i) ASSERT_TRUE(game.walk(route[i], {&a, &b}));
    ASSERT_TRUE(clear(1, 100));
    for (std::size_t i = 6; i <= 7; ++i) ASSERT_TRUE(game.walk(route[i], {&a, &b}));
    ASSERT_TRUE(claim(1));
    for (std::size_t i = 8; i <= 10; ++i) ASSERT_TRUE(game.walk(route[i], {&a, &b}));
    ASSERT_TRUE(game.walk(dungeon::at(139,33,119), {&a, &b}));
    ASSERT_TRUE(clear(2, 140));
    ASSERT_TRUE(game.walk(route[11], {&a, &b}));
    ASSERT_TRUE(game.walk(dungeon::at(151,30,106), {&a, &b}));
    ASSERT_TRUE(claim(2));
    std::cout << "Three real chests awarded three keys with actor XP "
              << a.own.experience << ',' << b.own.experience << '\n';

    for (const auto point : std::array{dungeon::at(141,30,101), dungeon::at(138,30,99)})
        ASSERT_TRUE(game.walk(point, {&a, &b}));
    ASSERT_TRUE(game.use(a, descent::wheel + Vec3{0.F,1.08F,0.F}));
    ASSERT_TRUE(game.until([&] { return a.shared.spillwayOpen && b.shared.spillwayReceiverWet; }, 1600));
    ASSERT_TRUE(game.walk(route[11], {&a, &b}));
    for (std::size_t i = 12; i <= 17; ++i) ASSERT_TRUE(game.walk(route[i], {&a, &b}));
    ASSERT_FALSE(a.shared.sealOpen);
    ASSERT_TRUE(game.use(a, descent::seal + Vec3{.19F,1.20F,0.F}));
    ASSERT_TRUE(game.until([&] { return a.shared.sealOpen && b.shared.sealOpen; }, 1200));
    ASSERT_TRUE(game.walk(route[18], {&a, &b}));
    ASSERT_TRUE(game.walk(route[19], {&a, &b}));
    ASSERT_TRUE(game.walk(route[20], {&a, &b}));
    EXPECT_EQ(a.shared.enemies.size(), 9U);

    const auto returnStone = descent::bossReturn + Vec3{0.F,.55F,0.F};
    const auto endXp = a.own.experience;
    ASSERT_TRUE(game.use(a, returnStone));
    ASSERT_TRUE(game.until([&] { return a.shared.area == Area::brook; }, 1600));
    EXPECT_EQ(a.own.experience, endXp);
    EXPECT_EQ(b.shared.area, Area::descent);
    ASSERT_TRUE(game.use(a, door));
    ASSERT_TRUE(game.until([&] { return a.shared.area == Area::descent; }, 1600));
    EXPECT_EQ(a.shared.keys, 3U);
    EXPECT_EQ(a.own.experience, endXp);
    EXPECT_TRUE(a.shared.spillwayOpen);
    EXPECT_TRUE(a.shared.sealOpen);
    EXPECT_TRUE(std::ranges::all_of(a.shared.rooms, [](const RoomView &room) {
        return room.opened && room.guardsRemaining == 0;
    }));
}

} // namespace
