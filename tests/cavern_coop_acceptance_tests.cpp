#include "games/dangerous_cavern/coop_session.hpp"
#include "games/birch_demo/demo_world_play.hpp"
#include "games/shared/identity/discord_oauth.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <chrono>
#include <cmath>
#include <iostream>
#include <optional>
#include <string>
#include <string_view>
#include <thread>

namespace {

using namespace birch::net;
using namespace birch::identity;
using namespace dangerous_cavern;
using Clock = std::chrono::steady_clock;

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

std::optional<GameCommandReceipt> wait_receipt(SessionLoopbackClient &c, int timeoutMs = 2500) {
    const auto dl = Clock::now() + std::chrono::milliseconds(timeoutMs);
    while (Clock::now() < dl) {
        const auto f = c.recv_frame(100);
        if (!f) continue;
        if (f->type == kMsgGameReceipt)
            return decode_game_receipt(f->body);
    }
    return std::nullopt;
}

std::optional<std::pair<CavernPublicProjection, CavernPrivateProjection>>
wait_snapshot(SessionLoopbackClient &c, int timeoutMs = 2500) {
    const auto dl = Clock::now() + std::chrono::milliseconds(timeoutMs);
    while (Clock::now() < dl) {
        const auto f = c.recv_frame(100);
        if (!f) continue;
        if (f->type == kMsgGameSnapshot) {
            const auto wire = decode_game_snapshot(f->body);
            if (!wire) return std::nullopt;
            auto pub = decode_cavern_public(wire->publicPayload);
            const auto priv = decode_cavern_private(wire->privatePayload);
            if (!pub || !priv) return std::nullopt;
            pub->visit = wire->visit;
            pub->snapshotRevision = wire->revision;
            return std::pair{*pub, *priv};
        }
    }
    return std::nullopt;
}

std::optional<std::pair<CavernPublicProjection, CavernPrivateProjection>>
wait_zone_snapshot(SessionLoopbackClient &c, CoopZone expectedZone, int timeoutMs = 3000) {
    const auto dl = Clock::now() + std::chrono::milliseconds(timeoutMs);
    while (Clock::now() < dl) {
        const auto snap = wait_snapshot(c, 150);
        if (snap && snap->first.zone == expectedZone)
            return snap;
    }
    return std::nullopt;
}

// Child process role: two independent OS client processes driving Dangerous Cavern 0.2.0 co-op over 127.0.0.1.
int run_client_child(std::uint16_t port, std::uint64_t inviteToken, int peerIndex) {
    SessionLoopbackClient client;
    if (!client.connect_to("127.0.0.1", port))
        return 10;
    const auto grant = client.join(inviteToken, peerIndex == 0 ? "Alice" : "Bob");
    if (!grant)
        return 11;
    auto snap = wait_snapshot(client);
    if (!snap)
        return 12;

    const auto sid = grant->session;
    auto gen = grant->controlGeneration;
    auto resumeTok = grant->resumeProof.token;
    auto visit = grant->visit;

    // 1. Verify non-blocking actor movement & menu neutralization in Birch Brook before travel!
    if (peerIndex == 0) {
        (void)client.set_nonblocking(true);
        (void)client.enqueue_actor_input({gen, visit, 1, encode_cavern_move_input({1.F, 0.F, 0.F, 0.F, false})});
        (void)client.enqueue_actor_input({gen, visit, 2, encode_cavern_move_input({1.F, 0.F, 0.F, 0.F, true})});
        client.pump_io();
        (void)client.set_nonblocking(false);
    }

    // 2. Attempt party travel before Wren's Shelf is staged -> destination_not_ready rollback!
    if (!client.send_command({static_cast<std::uint16_t>(CoopCommand::opt_in_travel), CommandRequestId{1}, gen, visit,
                              encode_travel_payload(CoopZone::wrens_shelf)}))
        return 13;
    const auto t1 = wait_receipt(client);
    if (!t1 || (t1->detail != "travel_vote_recorded" && t1->status != CommandStatus::rejected_world_not_ready))
        return 14;

    // Give host a moment to stage Wren's Shelf WorldPlay, then opt into travel again!
    std::this_thread::sleep_for(std::chrono::milliseconds(120));
    if (!client.send_command({static_cast<std::uint16_t>(CoopCommand::opt_in_travel), CommandRequestId{2}, gen, visit,
                              encode_travel_payload(CoopZone::wrens_shelf)}))
        return 15;
    if (!wait_receipt(client))
        return 16;

    const auto wrensSnap = wait_zone_snapshot(client, CoopZone::wrens_shelf);
    if (!wrensSnap)
        return 17;
    const auto oldVisit = visit;
    visit = wrensSnap->first.visit;
    std::uint32_t inputSeq = 3;
    auto ownFeet = [&](const CavernPublicProjection &pub) {
        const auto it = std::ranges::find(pub.actors, grant->actorId, &CavernPublicActor::actorId);
        if (it == pub.actors.end()) throw std::runtime_error("missing local actor");
        return it->position;
    };
    birch::Vec3 feet = ownFeet(wrensSnap->first);
    const auto guardian = wrensSnap->first.guardianPos;
    const auto chest = wrensSnap->first.chestPos;
    const auto attack = [&](CoopWeaponKind weapon, bool reverse = false) {
        const auto d = guardian + birch::Vec3{0,1.15F,0} - (feet + birch::kWorldEyeOffset);
        return encode_attack_intent(weapon, std::atan2(d.x, -d.z) + (reverse ? 3.14159F : 0.F),
                                    std::atan2(d.y, std::hypot(d.x,d.z)));
    };
    auto approach = [&](birch::Vec3 dest) {
        const auto until = Clock::now() + std::chrono::seconds(3);
        while (Clock::now() < until) {
            const auto state = wait_snapshot(client, 200);
            if (!state) continue;
            feet = ownFeet(state->first);
            const auto d = dest - feet;
            const bool arrived = std::hypot(d.x,d.z) <= 1.45F;
            if (!client.set_nonblocking(true) || !client.enqueue_actor_input({gen,visit,++inputSeq,
                    encode_cavern_move_input({arrived ? 0.F : 1.F, 0.F, std::atan2(d.x,-d.z),0.F,false})})) return false;
            client.pump_io();
            if (!client.set_nonblocking(false)) return false;
            if (arrived) return true;
        }
        std::cerr << "approach timeout at " << feet.x << ',' << feet.y << ',' << feet.z << " destination " << dest.x << ',' << dest.z << '\n';
        return false;
    };
    const auto waitPublic = [&](auto pred) {
        const auto until = Clock::now() + std::chrono::seconds(3);
        while (Clock::now() < until) if (auto s = wait_snapshot(client,200); s && pred(s->first)) return true;
        return false;
    };

    auto approachChest = [&] {
        return approach(dungeon::aqueductRoute[0]) && approach(dungeon::aqueductRoute[1]) && approach(chest);
    };
    if (peerIndex == 0) {
        // Alice: verify stale-visit attack is rejected over the wire!
        if (!client.send_command({static_cast<std::uint16_t>(CoopCommand::attack_guardian), CommandRequestId{3}, gen,
                                  oldVisit, attack(CoopWeaponKind::cleaver)}))
            return 20;
        const auto stale = wait_receipt(client);
        if (!stale || stale->status != CommandStatus::rejected_wrong_visit)
            return 21;

        auto rejected = [&](CoopCommand cmd, unsigned id, std::vector<std::byte> payload) {
            if (!client.send_command({static_cast<std::uint16_t>(cmd), CommandRequestId{id},gen,visit,payload})) return false;
            const auto r = wait_receipt(client);
            return r && r->status == CommandStatus::rejected_out_of_range;
        };
        if (!rejected(CoopCommand::attack_guardian, 91, attack(CoopWeaponKind::cleaver)) ||
            !rejected(CoopCommand::open_chest, 92, encode_chest_payload(0))) return 61;
        if (!approach(guardian)) return 62;
        if (!rejected(CoopCommand::attack_guardian, 93, attack(CoopWeaponKind::cleaver,true))) return 63;
        // Alice deals authoritative cleaver swing (35.0 confirmed XP).
        if (!client.send_command({static_cast<std::uint16_t>(CoopCommand::attack_guardian), CommandRequestId{4}, gen,
                                  visit, attack(CoopWeaponKind::cleaver)}))
            return 22;
        const auto hitA = wait_receipt(client);
        if (!hitA || hitA->status != CommandStatus::committed)
            return 23;

        // Wait for Bob's killing blow + room clear, then open chest & try claiming with FULL bag (cap=0)!
        if (!approachChest() || !waitPublic([](const auto &s){return !s.guardianAlive;})) return 64;
        if (!client.send_command({static_cast<std::uint16_t>(CoopCommand::open_chest), CommandRequestId{5}, gen, visit,
                                  encode_chest_payload(0)}))
            return 24;
        if (!wait_receipt(client))
            return 25;
        if (!client.send_command({static_cast<std::uint16_t>(CoopCommand::claim_chest_bonus), CommandRequestId{6}, gen,
                                  visit, encode_chest_payload(0)}))
            return 26;
        const auto fullBag = wait_receipt(client);
        if (!fullBag || fullBag->status != CommandStatus::rejected_actor_ineligible || fullBag->detail != "bag_full")
            return 27;

        // Wait for Bob's bonus claim + reconnect replay, then coordinate Return -> Re-enter!
        std::this_thread::sleep_for(std::chrono::milliseconds(220));
        if (!client.send_command({static_cast<std::uint16_t>(CoopCommand::opt_in_travel), CommandRequestId{7}, gen,
                                  visit, encode_travel_payload(CoopZone::birch_brook)}))
            return 28;
        if (!wait_receipt(client))
            return 29;
        const auto brookSnap = wait_zone_snapshot(client, CoopZone::birch_brook);
        if (!brookSnap)
            return 30;
        visit = brookSnap->first.visit;

        if (!client.send_command({static_cast<std::uint16_t>(CoopCommand::opt_in_travel), CommandRequestId{8}, gen,
                                  visit, encode_travel_payload(CoopZone::wrens_shelf)}))
            return 31;
        if (!wait_receipt(client))
            return 32;
        const auto reentered = wait_zone_snapshot(client, CoopZone::wrens_shelf);
        if (!reentered || reentered->first.guardianAlive || !reentered->first.chestClaimed ||
            reentered->first.partyKeys != 1U || reentered->second.bagCount != 0U)
            return 33;
        return 0;
    }

    // Bob: wait slightly so Alice swings first, then deal authoritative ember_wand (40 -> clamped to 25 XP!).
    if (!waitPublic([](const auto &s){return s.guardianHp < 60.F;})) return 66;
    if (!client.send_command({static_cast<std::uint16_t>(CoopCommand::attack_guardian), CommandRequestId{3}, gen, visit,
                              attack(CoopWeaponKind::ember_wand)}))
        return 40;
    const auto hitB = wait_receipt(client);
    if (!hitB || hitB->status != CommandStatus::committed)
        return 41;

    if (!approachChest() || !waitPublic([](const auto &s){return s.chestOpened;})) return 65;
    if (!client.send_command({static_cast<std::uint16_t>(CoopCommand::claim_chest_bonus), CommandRequestId{4}, gen,
                              visit, encode_chest_payload(0)}))
        return 42;
    if (wait_receipt(client, 70).has_value())
        return 43; // Expected modeled dropped reply!

    // Disconnect and reconnect on a new TCP socket with rotating ResumeProof, then retry requestId=4!
    client.disconnect();
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    if (!client.connect_to("127.0.0.1", port))
        return 44;
    const auto resumed = client.resume(sid, resumeTok);
    if (!resumed || resumed->controlGeneration != gen + 1)
        return 45;
    gen = resumed->controlGeneration;
    if (!wait_snapshot(client))
        return 46;

    if (!client.send_command({static_cast<std::uint16_t>(CoopCommand::claim_chest_bonus), CommandRequestId{4}, gen,
                              visit, encode_chest_payload(0)}))
        return 47;
    const auto replay = wait_receipt(client);
    if (!replay || !replay->replayed || replay->status != CommandStatus::committed)
        return 48;

    // Coordinate Return to Birch Brook -> Re-enter Wren's Shelf!
    if (!client.send_command({static_cast<std::uint16_t>(CoopCommand::opt_in_travel), CommandRequestId{5}, gen, visit,
                              encode_travel_payload(CoopZone::birch_brook)}))
        return 49;
    if (!wait_receipt(client))
        return 50;
    const auto brookSnap = wait_zone_snapshot(client, CoopZone::birch_brook);
    if (!brookSnap)
        return 51;
    visit = brookSnap->first.visit;

    if (!client.send_command({static_cast<std::uint16_t>(CoopCommand::opt_in_travel), CommandRequestId{6}, gen, visit,
                              encode_travel_payload(CoopZone::wrens_shelf)}))
        return 52;
    if (!wait_receipt(client))
        return 53;
    const auto reentered = wait_zone_snapshot(client, CoopZone::wrens_shelf);
    if (!reentered || reentered->first.guardianAlive || !reentered->first.chestClaimed ||
        reentered->first.partyKeys != 1U || reentered->second.bagCount != 1U)
        return 54;
    return 0;
}

struct Child {
    HANDLE proc{nullptr};
    HANDLE thr{nullptr};
    int wait(DWORD ms = 8000) {
        if (!proc) return -1;
        WaitForSingleObject(proc, ms);
        DWORD code = 99;
        GetExitCodeProcess(proc, &code);
        CloseHandle(proc);
        CloseHandle(thr);
        proc = thr = nullptr;
        return static_cast<int>(code);
    }
    ~Child() {
        if (proc) {
            TerminateProcess(proc, 98);
            CloseHandle(proc);
            CloseHandle(thr);
        }
    }
};

Child spawn_child(const std::string &exe, std::uint16_t port, std::uint64_t inv, int peer) {
    std::string cmd = "\"" + exe + "\" --role client --port " + std::to_string(port) +
                      " --invite " + std::to_string(inv) + " --peer " + std::to_string(peer);
    STARTUPINFOA si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    if (!CreateProcessA(nullptr, cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi))
        return {};
    return {pi.hProcess, pi.hThread};
}

void await_ready(birch::WorldPlay &w) {
    const auto dl = Clock::now() + std::chrono::seconds(15);
    while (!w.ready() && Clock::now() < dl) {
        w.pump();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
}

} // namespace

int main(int argc, char **argv) {
    std::string role = "suite";
    std::uint16_t port = 0;
    std::uint64_t inv = 0;
    int peer = 0;
    for (int i = 1; i < argc; ++i) {
        const std::string_view a(argv[i]);
        if (a == "--role" && i + 1 < argc) role = argv[++i];
        else if (a == "--port" && i + 1 < argc) port = static_cast<std::uint16_t>(std::stoi(argv[++i]));
        else if (a == "--invite" && i + 1 < argc) inv = std::stoull(argv[++i]);
        else if (a == "--peer" && i + 1 < argc) peer = std::stoi(argv[++i]);
    }
    if (role == "client")
        return run_client_child(port, inv, peer);

    // Dedicated focused test: non-blocking connect/poll_frame, actual movement displacement,
    // out-of-order / stale-visit / stale-gen input rejection, menu neutralization, and fixed zoneOrigin!
    {
        birch_demo::DemoWorldPlay brookNb(birch_demo::WorldMode::mini, nullptr,
                                          birch_demo::demo_streaming_config(birch_demo::WorldMode::mini));
        await_ready(brookNb);
        CavernCoopSession nbCoop(brookNb, nullptr, find_bonus_seed());
        const auto nbInv = nbCoop.issue_party_invite(2, 7200);
        SessionLoopbackServer nbServer(
            nbCoop.scheduler(),
            [&](std::uint64_t tok, const std::string &name) { return nbCoop.join_party(tok, name); },
            [&](SessionId sid) { return nbCoop.build_wire_snapshot(sid); },
            [&](SessionId sid, std::uint32_t seq, std::span<const std::byte> p) {
                nbCoop.apply_actor_input(sid, seq, p);
            });
        if (!nbServer.listen(0)) {
            std::cerr << "FAIL: non-blocking test server listen\n";
            return 1;
        }

        SessionLoopbackClient nbA, nbB;
        if (!nbA.connect_nonblocking("127.0.0.1", nbServer.port()) ||
            !nbB.connect_nonblocking("127.0.0.1", nbServer.port()) ||
            !nbA.enqueue_join(nbInv.token, "AliceNB") ||
            !nbB.enqueue_join(nbInv.token, "BobNB")) {
            std::cerr << "FAIL: non-blocking connect/enqueue_join\n";
            return 1;
        }

        std::optional<ControlGrant> gA, gB;
        std::optional<CavernPublicProjection> snapA;
        const auto pumpBoth = [&](int steps) {
            for (int i = 0; i < steps; ++i) {
                nbA.pump_io();
                nbB.pump_io();
                nbServer.pump_and_step([&](birch::GrowthTick) { nbCoop.step_worlds(); }, true, true);
                nbA.pump_io();
                nbB.pump_io();
                while (auto f = nbA.poll_frame()) {
                    if (f->type == kMsgControlGrant) gA = decode_control_grant(f->body);
                    else if (f->type == kMsgGameSnapshot) {
                        if (auto w = decode_game_snapshot(f->body))
                            snapA = decode_cavern_public(w->publicPayload);
                    }
                }
                while (auto f = nbB.poll_frame()) {
                    if (f->type == kMsgControlGrant) gB = decode_control_grant(f->body);
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
        };

        pumpBoth(40);
        if (!gA || !gB || !snapA || snapA->actors.size() != 2U) {
            std::cerr << "FAIL: non-blocking handshake/2-actor pose replication\n";
            return 1;
        }
        const auto originBefore = snapA->zoneOrigin;
        birch::Vec3 posBefore{};
        for (const auto &a : snapA->actors)
            if (a.actorId == gA->actorId) posBefore = a.position;

        // 1. Move forward (yaw=0 -> -Z) and verify actual authoritative displacement + fixed zoneOrigin!
        (void)nbA.enqueue_actor_input({gA->controlGeneration, gA->visit, 1,
                                       encode_cavern_move_input({1.F, 0.F, 0.F, 0.F, false})});
        pumpBoth(25);
        birch::Vec3 posMoved{};
        for (const auto &a : snapA->actors)
            if (a.actorId == gA->actorId) posMoved = a.position;
        if (!(posMoved.z < posBefore.z - 0.2F) ||
            std::abs(snapA->zoneOrigin.x - originBefore.x) > 1.e-4F ||
            std::abs(snapA->zoneOrigin.z - originBefore.z) > 1.e-4F) {
            std::cerr << "FAIL: expected authoritative -Z displacement & fixed zoneOrigin\n";
            return 1;
        }

        // 2. Neutralize via menuOpen=true (even with forward=1.F!) + send stale seq/visit/gen inputs.
        (void)nbA.enqueue_actor_input({gA->controlGeneration, gA->visit, 2,
                                       encode_cavern_move_input({1.F, 0.F, 0.F, 0.F, true})});
        // Out-of-order seq=1, stale visit, and stale controlGeneration must be ignored!
        (void)nbA.enqueue_actor_input({gA->controlGeneration, gA->visit, 1,
                                       encode_cavern_move_input({1.F, 0.F, 0.F, 0.F, false})});
        (void)nbA.enqueue_actor_input({gA->controlGeneration, VisitId{99, 99}, 3,
                                       encode_cavern_move_input({1.F, 0.F, 0.F, 0.F, false})});
        (void)nbA.enqueue_actor_input({gA->controlGeneration + 99, gA->visit, 4,
                                       encode_cavern_move_input({1.F, 0.F, 0.F, 0.F, false})});
        // Released intent brakes through the same physical motor as single player;
        // check for continued drift after braking, before the 60-tick timeout.
        pumpBoth(30);
        birch::Vec3 posNeutralStart{};
        for (const auto &a : snapA->actors)
            if (a.actorId == gA->actorId) posNeutralStart = a.position;
        pumpBoth(20);
        birch::Vec3 posNeutralEnd{};
        for (const auto &a : snapA->actors)
            if (a.actorId == gA->actorId) posNeutralEnd = a.position;
        if (std::abs(posNeutralEnd.z - posNeutralStart.z) > 1.e-4F) {
            std::cerr << "FAIL: menuOpen/stale-input neutralization failed\n";
            return 1;
        }
        const auto jump = encode_cavern_move_input({0.F, 0.F, 0.F, 0.F, false, true});
        if (!nbA.enqueue_actor_input({gA->controlGeneration, gA->visit, 5, jump})) return 1;
        pumpBoth(16);
        const auto jumper = std::ranges::find(snapA->actors, gA->actorId, &CavernPublicActor::actorId);
        if (jumper == snapA->actors.end() || jumper->position.y < posNeutralEnd.y + .15F) {
            std::cerr << "FAIL: replicated actor did not jump from terrain\n";
            return 1;
        }
        std::cout << "[Non-Blocking Client + Movement/Coalescing] PASS | dz=" << (posMoved.z - posBefore.z)
                  << " menu_drift=" << std::abs(posNeutralEnd.z - posNeutralStart.z) << '\n';
    }

    // Real two-process Windows loopback Dangerous Cavern 0.2.0 Package C acceptance suite!
    birch_demo::DemoWorldPlay brookWorld(birch_demo::WorldMode::mini, nullptr,
                                         birch_demo::demo_streaming_config(birch_demo::WorldMode::mini));
    auto shelfCfg = birch_demo::demo_streaming_config(birch_demo::WorldMode::mountainVista);
    shelfCfg.radii = {3, 3, 4};
    birch::WorldPlay wrensWorld(birch::WorldDefinition{dungeon::scene()}, nullptr, shelfCfg);
    await_ready(brookWorld);
    await_ready(wrensWorld);

    // Start with wrensShelf UNSTAGED (nullptr) to verify real pre-commit readiness rollback!
    CavernCoopSession coop(brookWorld, nullptr, find_bonus_seed(), /*guardianMaxHp=*/60.F);
    const auto invite = coop.issue_party_invite(2, 7200);
    std::optional<SessionId> sidA, sidB;
    bool wrensStaged = false;
    bool droppedBobClaim = false;

    SessionLoopbackServer server(
        coop.scheduler(),
        [&](std::uint64_t tok, const std::string &name) {
            const std::size_t bagCap = (name == "Alice") ? 0U : 4U; // Alice has full bag!
            const auto out = coop.join_party(tok, name, bagCap);
            if (out.status == AdmitStatus::admitted && out.grant) {
                if (name == "Alice") sidA = out.grant->session;
                if (name == "Bob") sidB = out.grant->session;
            }
            return out;
        },
        [&](SessionId sid) { return coop.build_wire_snapshot(sid); },
        [&](SessionId sid, std::uint32_t seq, std::span<const std::byte> payload) {
            coop.apply_actor_input(sid, seq, payload);
        });

    if (!server.listen(0)) {
        std::cerr << "FAIL: Cavern loopback server failed to listen\n";
        return 1;
    }

    auto c0 = spawn_child(argv[0], server.port(), invite.token, 0);
    auto c1 = spawn_child(argv[0], server.port(), invite.token, 1);

    const auto start = Clock::now();
    const auto deadline = start + std::chrono::seconds(8);
    while (Clock::now() < deadline) {
        // Stage real Wren's Shelf WorldPlay after the initial readiness rejection!
        if (!wrensStaged && coop.scheduler().metrics().commandsRejected >= 1U) {
            coop.bind_wrens_shelf(&wrensWorld);
            wrensStaged = true;
        }
        // Arm modeled dropped reply for Bob's chest bonus claim once chest is opened!
        if (!droppedBobClaim && sidB && coop.project_public().chestOpened) {
            server.drop_next_receipt_for(*sidB);
            droppedBobClaim = true;
        }
        server.pump_and_step([&](birch::GrowthTick) { coop.step_worlds(); }, true,
                             coop.scheduler().simulation_tick() % 6U == 0);
        if (WaitForSingleObject(c0.proc, 0) == WAIT_OBJECT_0 &&
            WaitForSingleObject(c1.proc, 0) == WAIT_OBJECT_0)
            break;
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }

    const int e0 = c0.wait();
    const int e1 = c1.wait();
    const auto pub = coop.project_public();
    const auto privA = sidA ? coop.project_private(*sidA) : std::nullopt;
    const auto privB = sidB ? coop.project_private(*sidB) : std::nullopt;
    const auto m = coop.scheduler().metrics();

    const bool ok = (e0 == 0) && (e1 == 0) &&
                    pub.zone == CoopZone::wrens_shelf && !pub.guardianAlive && pub.roomClear &&
                    pub.chestOpened && pub.chestClaimed && pub.partyKeys == 1U &&
                    privA.has_value() && std::abs(privA->xp - 35.F) < 0.01F && privA->bagCount == 0U &&
                    privA->lastAckedInputSeq >= 2U &&
                    privB.has_value() && std::abs(privB->xp - 25.F) < 0.01F && privB->bagCount == 1U &&
                    m.receiptsReplayed >= 1U;

    std::cout << "[Two-Process Loopback + Modeled Drop] Dangerous Cavern 0.2.0 Package C: "
              << (ok ? "PASS" : "FAIL")
              << " | childA=" << e0 << " childB=" << e1
              << " xpA=" << (privA ? privA->xp : -1.F) << " xpB=" << (privB ? privB->xp : -1.F)
              << " bagA=" << (privA ? privA->bagCount : 99) << " bagB=" << (privB ? privB->bagCount : 99)
              << " keys=" << pub.partyKeys << " replayed=" << m.receiptsReplayed
              << " p95_tick_us=" << m.p95TickMicros << " p99_tick_us=" << m.p99TickMicros
              << " bytes_in=" << server.total_bytes_in() << " bytes_out=" << server.total_bytes_out() << '\n';
    return ok ? 0 : 1;
}
