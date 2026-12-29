#include "games/bittitan/pilot_coop.hpp"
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
using namespace bittitan;
using Clock = std::chrono::steady_clock;

std::optional<GameCommandReceipt> wait_receipt(SessionLoopbackClient &client, int timeoutMs = 2000) {
    const auto deadline = Clock::now() + std::chrono::milliseconds(timeoutMs);
    while (Clock::now() < deadline) {
        const auto frame = client.recv_frame(100);
        if (!frame) continue;
        if (frame->type == kMsgGameReceipt)
            return decode_game_receipt(frame->body);
    }
    return std::nullopt;
}

std::optional<std::pair<BitTitanPublicProjection, BitTitanPrivateProjection>>
wait_snapshot(SessionLoopbackClient &client, int timeoutMs = 2000) {
    const auto deadline = Clock::now() + std::chrono::milliseconds(timeoutMs);
    while (Clock::now() < deadline) {
        const auto frame = client.recv_frame(100);
        if (!frame) continue;
        if (frame->type == kMsgGameSnapshot) {
            const auto wire = decode_game_snapshot(frame->body);
            if (!wire) return std::nullopt;
            const auto pub = decode_bittitan_public(wire->publicPayload);
            const auto priv = decode_bittitan_private(wire->privatePayload);
            if (!pub || !priv) return std::nullopt;
            return std::pair{*pub, *priv};
        }
    }
    return std::nullopt;
}

// Child process role: connects to the BitTitanPilotCoopHost over 127.0.0.1.
int run_client_child(std::uint16_t port, std::uint64_t inviteToken, int peerIndex) {
    SessionLoopbackClient client;
    if (!client.connect_to("127.0.0.1", port))
        return 10;
    const auto grant = client.join(inviteToken, peerIndex == 0 ? "PilotA" : "PilotB");
    if (!grant)
        return 11;
    auto initSnap = wait_snapshot(client);
    if (!initSnap)
        return 12;

    const auto sid = grant->session;
    auto gen = grant->controlGeneration;
    auto resumeTok = grant->resumeProof.token;
    const auto visit = grant->visit;

    if (peerIndex == 0) {
        // Pilot A:
        // 1. Open menu -> host must NOT pause; rejected shot while menu open consumes 0 rounds.
        if (!client.send_command({static_cast<std::uint16_t>(PilotCommand::move_input), CommandRequestId{1}, gen,
                                  visit, encode_pilot_move({1.F, 0.F, 0.F, 0.F, /*menuOpen=*/true})}))
            return 20;
        if (!wait_receipt(client))
            return 21;
        if (!client.send_command({static_cast<std::uint16_t>(PilotCommand::fire_ar), CommandRequestId{2}, gen, visit,
                                  encode_pilot_fire({0.F, -1.F, 0.F})}))
            return 22;
        const auto rej = wait_receipt(client);
        if (!rej || rej->status != CommandStatus::rejected_actor_ineligible)
            return 23;

        // 2. Close menu and shoot downward into the test arena floor and cover -> consumes 1 round, 0 defender dmg!
        if (!client.send_command({static_cast<std::uint16_t>(PilotCommand::move_input), CommandRequestId{3}, gen,
                                  visit, encode_pilot_move({0.F, 0.F, 0.F, 0.F, false})}))
            return 24;
        if (!wait_receipt(client))
            return 25;
        if (!client.send_command({static_cast<std::uint16_t>(PilotCommand::fire_ar), CommandRequestId{4}, gen, visit,
                                  encode_pilot_fire({0.F, -1.F, 0.F})}))
            return 26;
        const auto coverShot = wait_receipt(client);
        if (!coverShot || coverShot->status != CommandStatus::committed || coverShot->detail != "hit_cover")
            return 27;

        // 3. Immediate cooldown shot rejected -> consumes 0 rounds!
        if (!client.send_command({static_cast<std::uint16_t>(PilotCommand::fire_ar), CommandRequestId{5}, gen, visit,
                                  encode_pilot_fire({0.F, -1.F, 0.F})}))
            return 28;
        const auto cdRej = wait_receipt(client);
        if (!cdRej || cdRej->status != CommandStatus::rejected_actor_ineligible)
            return 29;

        std::this_thread::sleep_for(std::chrono::milliseconds(150));
        return 0;
    }

    // Pilot B (flank with clear LOS to the test arena defender):
    // 1. Move independently while Pilot A has menu open.
    if (!client.send_command({static_cast<std::uint16_t>(PilotCommand::move_input), CommandRequestId{1}, gen, visit,
                              encode_pilot_move({1.F, 0.F, 0.F, 0.F, false})}))
        return 30;
    if (!wait_receipt(client))
        return 31;

    // Aim at the real defender's chest from Pilot B's current position.
    const auto defPos = initSnap->first.defenderFeet;
    birch::Vec3 pilotPos{defPos.x, defPos.y, defPos.z + 10.F};
    for (const auto &p : initSnap->first.pilots)
        if (p.actorId == grant->actorId)
            pilotPos = p.position;
    const birch::Vec3 aimAtDef{defPos.x - pilotPos.x, (defPos.y + 1.1F) - (pilotPos.y + 1.44F),
                               defPos.z - pilotPos.z};

    // 2. Fire shot 1 (host drops reply as modeled impairment) -> disconnect -> rotating resume -> retry!
    if (!client.send_command({static_cast<std::uint16_t>(PilotCommand::fire_ar), CommandRequestId{2}, gen, visit,
                              encode_pilot_fire(aimAtDef)}))
        return 32;
    if (wait_receipt(client, 80).has_value())
        return 33; // Expected modeled dropped reply!

    // Disconnect and reconnect with rotating ResumeProof on a brand new TCP socket!
    const auto oldGen = gen;
    client.disconnect();
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    if (!client.connect_to("127.0.0.1", port))
        return 34;
    const auto resumed = client.resume(sid, resumeTok);
    if (!resumed || resumed->controlGeneration != oldGen + 1)
        return 35;
    gen = resumed->controlGeneration;
    if (!wait_snapshot(client))
        return 36;

    // Retry requestId=2 after reconnect -> must replay original committed receipt without double damage/ammo!
    if (!client.send_command({static_cast<std::uint16_t>(PilotCommand::fire_ar), CommandRequestId{2}, gen, visit,
                              encode_pilot_fire(aimAtDef)}))
        return 37;
    const auto replay = wait_receipt(client);
    if (!replay || !replay->replayed || replay->status != CommandStatus::committed)
        return 38;

    // Stale controlGeneration rejected!
    if (!client.send_command({static_cast<std::uint16_t>(PilotCommand::fire_ar), CommandRequestId{3}, oldGen, visit,
                              encode_pilot_fire(aimAtDef)}))
        return 39;
    const auto stale = wait_receipt(client);
    if (!stale || stale->detail != "stale_control_generation")
        return 40;

    // Host ticks can lag wall time on a busy runner. A cooldown rejection
    // spends no ammo, but the next request still needs a fresh ID.
    const auto fireDeadline = Clock::now() + std::chrono::seconds(5);
    std::uint64_t request = 10;
    int committed = 0;
    while (committed < 12 && Clock::now() < fireDeadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds(35));
        if (!client.send_command({static_cast<std::uint16_t>(PilotCommand::fire_ar), CommandRequestId{request++}, gen,
                                  visit, encode_pilot_fire(aimAtDef)}))
            return 41;
        const auto r = wait_receipt(client);
        if (!r) return 42;
        if (r->status == CommandStatus::rejected_actor_ineligible && r->detail == "weapon_not_ready")
            continue;
        if (r->status != CommandStatus::committed || r->replayed)
            return 44;
        ++committed;
        if (r->detail == "defender_defeated")
            return 0;
    }
    return 43;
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

    // Real two-process Windows loopback BitTitan 0.5.0 Package D acceptance suite.
    BitTitanPilotCoopHost host;
    const auto invite = host.issue_match_invite(2, 7200);
    const auto initialDefHp = host.project_public().defenderHp;
    std::optional<SessionId> sidA, sidB;
    bool droppedShot1 = false;

    SessionLoopbackServer server(
        host.scheduler(),
        [&](std::uint64_t tok, const std::string &name) {
            const auto out = host.join_pilot(tok, name);
            if (out.status == AdmitStatus::admitted && out.grant) {
                if (name == "PilotA") sidA = out.grant->session;
                if (name == "PilotB") sidB = out.grant->session;
            }
            return out;
        },
        [&](SessionId sid) { return host.build_wire_snapshot(sid); });

    if (!server.listen(0)) {
        std::cerr << "FAIL: BitTitan loopback server failed to listen\n";
        return 1;
    }

    auto c0 = spawn_child(argv[0], server.port(), invite.token, 0);
    auto c1 = spawn_child(argv[0], server.port(), invite.token, 1);

    const auto deadline = Clock::now() + std::chrono::seconds(8);
    while (Clock::now() < deadline) {
        if (!droppedShot1 && sidB && host.scheduler().metrics().commandsCommitted >= 2U) {
            server.drop_next_receipt_for(*sidB);
            droppedShot1 = true;
        }
        server.pump_and_step([&](birch::GrowthTick) {
            const_cast<Game &>(host.game()).step_coop_60hz();
        });
        if (WaitForSingleObject(c0.proc, 0) == WAIT_OBJECT_0 &&
            WaitForSingleObject(c1.proc, 0) == WAIT_OBJECT_0)
            break;
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }

    const int e0 = c0.wait();
    const int e1 = c1.wait();
    const auto pub = host.project_public();
    const auto privA = sidA ? host.project_private(*sidA) : std::nullopt;
    const auto privB = sidB ? host.project_private(*sidB) : std::nullopt;
    const auto m = host.scheduler().metrics();

    const bool ok = (e0 == 0) && (e1 == 0) && initialDefHp > 0.F && !pub.defenderAlive &&
                    privA.has_value() && privA->ammo == kPilotArMagSize - 1 &&
                    privB.has_value() && privB->ammo < kPilotArMagSize &&
                    m.receiptsReplayed >= 1U &&
                    (host.scheduler().simulation_tick() * 2 <= host.scheduler().host_tick() + 1);

    std::cout << "[Two-Process Loopback + Modeled Drop] BitTitan 0.5.0 Package D: " << (ok ? "PASS" : "FAIL")
              << " | childA=" << e0 << " childB=" << e1
              << " defender_alive=" << pub.defenderAlive
              << " ammoA=" << (privA ? privA->ammo : 999) << " ammoB=" << (privB ? privB->ammo : 999)
              << " replayed=" << m.receiptsReplayed
              << " p95_tick_us=" << m.p95TickMicros << " p99_tick_us=" << m.p99TickMicros
              << " bytes_in=" << server.total_bytes_in() << " bytes_out=" << server.total_bytes_out() << '\n';
    return ok ? 0 : 1;
}
