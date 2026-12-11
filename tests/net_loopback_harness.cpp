#include "birch/net_authority.hpp"
#include "birch/net_wire.hpp"
#include "games/birch_demo/demo_world_play.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace {

using namespace birch;
using namespace birch::net;
using Clock = std::chrono::steady_clock;

struct WsaGuard {
    WsaGuard() {
        WSADATA data{};
        if (WSAStartup(MAKEWORD(2, 2), &data) != 0) {
            std::cerr << "WSAStartup failed\n";
            std::exit(2);
        }
    }
    ~WsaGuard() { WSACleanup(); }
};

void set_nonblocking(SOCKET s) {
    u_long mode = 1;
    ioctlsocket(s, FIONBIO, &mode);
    BOOL nodelay = TRUE;
    setsockopt(s, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char *>(&nodelay), sizeof(nodelay));
}

bool send_all_blocking(SOCKET s, std::span<const std::byte> data) {
    std::size_t sent = 0;
    while (sent < data.size()) {
        const int n = send(s, reinterpret_cast<const char *>(data.data() + sent),
                           static_cast<int>(data.size() - sent), 0);
        if (n <= 0)
            return false;
        sent += static_cast<std::size_t>(n);
    }
    return true;
}

bool recv_frame_blocking(SOCKET s, FrameStreamReader &reader, WireFrame &out, int timeoutMs = 4000) {
    const auto deadline = Clock::now() + std::chrono::milliseconds(timeoutMs);
    while (Clock::now() < deadline) {
        const auto status = reader.pop_frame(out);
        if (status == FrameDecodeStatus::complete)
            return true;
        if (status == FrameDecodeStatus::protocol_error)
            return false;
        fd_set rfds;
        FD_ZERO(&rfds);
        FD_SET(s, &rfds);
        timeval tv{0, 10000}; // 10ms
        const int ready = select(0, &rfds, nullptr, nullptr, &tv);
        if (ready < 0)
            return false;
        if (ready == 0)
            continue;
        std::byte buf[4096];
        const int n = recv(s, reinterpret_cast<char *>(buf), sizeof(buf), 0);
        if (n <= 0)
            return false;
        if (!reader.push_bytes(std::span<const std::byte>(buf, static_cast<std::size_t>(n))))
            return false;
    }
    return false;
}

// ============================================================================
// Client process role (--role client --port <P> --mode <M> --peer <id>)
// ============================================================================
int run_client_process(std::uint16_t port, std::string_view mode, int peerIndex) {
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET)
        return 10;
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);
    if (connect(s, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) != 0) {
        closesocket(s);
        return 11;
    }

    // 1. Send ClientHello
    const auto hello = encode_wire_frame(WireMessageType::client_hello, encode_client_hello(static_cast<std::uint32_t>(peerIndex + 100)));
    if (!send_all_blocking(s, hello)) {
        closesocket(s);
        return 12;
    }

    FrameStreamReader reader;
    WireFrame frame;
    if (!recv_frame_blocking(s, reader, frame) || frame.type != WireMessageType::server_welcome) {
        closesocket(s);
        return 13;
    }
    const auto welcome = decode_server_welcome(frame.body);
    if (!welcome) {
        closesocket(s);
        return 14;
    }

    if (!recv_frame_blocking(s, reader, frame) || frame.type != WireMessageType::server_snapshot) {
        closesocket(s);
        return 15;
    }
    const auto joinSnap = decode_join_snapshot(frame.body);
    if (!joinSnap) {
        closesocket(s);
        return 16;
    }

    int exitCode = 0;

    if (mode == "late_join") {
        // Verify late join received exactly 1 remaining public relic and 0 private items.
        if (joinSnap->publicState.worldItems.size() != 1U || !joinSnap->privateState.ownedItems.empty())
            exitCode = 20;
    } else if (mode == "slow_consumer" && peerIndex == 0) {
        // Deliberately stop reading to force server-side tx backpressure on this peer only.
        std::this_thread::sleep_for(std::chrono::milliseconds(180));
    } else if (mode == "partial_frame" && peerIndex == 0) {
        // Send ONLY the first 5 bytes of a valid pickup frame, sleep 70ms, then send the rest.
        if (joinSnap->publicState.worldItems.empty()) {
            exitCode = 21;
        } else {
            const auto target = joinSnap->publicState.worldItems.front().netId;
            const auto cmdFrame = encode_wire_frame(
                WireMessageType::client_command,
                encode_client_command({CommandKind::pickup, CommandRequestId{1}, welcome->visit,
                                       encode_pickup_payload({target})}));
            if (!send_all_blocking(s, std::span<const std::byte>(cmdFrame.data(), 5)))
                exitCode = 22;
            std::this_thread::sleep_for(std::chrono::milliseconds(70));
            if (exitCode == 0 && !send_all_blocking(s, std::span<const std::byte>(cmdFrame.data() + 5, cmdFrame.size() - 5)))
                exitCode = 23;
            if (exitCode == 0 && (!recv_frame_blocking(s, reader, frame) || frame.type != WireMessageType::server_receipt))
                exitCode = 24;
        }
    } else if (mode == "lost_reply") {
        // Send requestId=1; wait 45ms for reply (host drops first reply), then retry requestId=1.
        if (joinSnap->publicState.worldItems.empty()) {
            exitCode = 25;
        } else {
            const auto target = joinSnap->publicState.worldItems.front().netId;
            const auto cmdFrame = encode_wire_frame(
                WireMessageType::client_command,
                encode_client_command({CommandKind::pickup, CommandRequestId{1}, welcome->visit,
                                       encode_pickup_payload({target})}));
            if (!send_all_blocking(s, cmdFrame))
                exitCode = 26;
            else if (recv_frame_blocking(s, reader, frame, 45))
                exitCode = 27; // Expected modeled drop of first reply.
            else {
                // Retry exact same requestId=1; must receive replayed committed receipt!
                if (!send_all_blocking(s, cmdFrame))
                    exitCode = 28;
                else if (!recv_frame_blocking(s, reader, frame, 2000) || frame.type != WireMessageType::server_receipt)
                    exitCode = 29;
                else {
                    const auto r = decode_command_receipt(frame.body);
                    if (!r || !r->replayed || r->status != CommandStatus::committed)
                        exitCode = 30;
                }
            }
        }
    } else if (mode == "host_pause") {
        // Send requestId=1 and an immediate duplicate retry while host is paused.
        if (joinSnap->publicState.worldItems.empty()) {
            exitCode = 31;
        } else {
            const auto target = joinSnap->publicState.worldItems.front().netId;
            const auto cmdFrame = encode_wire_frame(
                WireMessageType::client_command,
                encode_client_command({CommandKind::pickup, CommandRequestId{1}, welcome->visit,
                                       encode_pickup_payload({target})}));
            if (!send_all_blocking(s, cmdFrame) || !send_all_blocking(s, cmdFrame))
                exitCode = 32;
            else if (!recv_frame_blocking(s, reader, frame, 2500) || frame.type != WireMessageType::server_receipt)
                exitCode = 33;
        }
    } else {
        // Standard contested / asymmetric_delay / healthy peer in partial_frame or slow_consumer.
        if (mode == "asymmetric_delay" && peerIndex == 0)
            std::this_thread::sleep_for(std::chrono::milliseconds(25));
        std::uint64_t reqId = 1;
        for (const auto &item : joinSnap->publicState.worldItems) {
            const auto cmdFrame = encode_wire_frame(
                WireMessageType::client_command,
                encode_client_command({CommandKind::pickup, CommandRequestId{reqId++}, welcome->visit,
                                       encode_pickup_payload({item.netId})}));
            if (!send_all_blocking(s, cmdFrame)) {
                exitCode = 40;
                break;
            }
            if (!recv_frame_blocking(s, reader, frame, 2500) || frame.type != WireMessageType::server_receipt) {
                exitCode = 41;
                break;
            }
            const auto r = decode_command_receipt(frame.body);
            if (!r || (r->status != CommandStatus::committed && r->status != CommandStatus::rejected_already_owned)) {
                exitCode = 42;
                break;
            }
        }
    }

    closesocket(s);
    return exitCode;
}

// ============================================================================
// Host loopback server + OS child process launcher
// ============================================================================
struct LoopbackPeer {
    SOCKET sock{INVALID_SOCKET};
    std::optional<SessionId> session{};
    FrameStreamReader rx{kMaxPeerRxBytes};
    FrameStreamWriter tx{kMaxPeerTxBytes};
    std::uint64_t bytesIn{0};
    std::uint64_t bytesOut{0};
    bool dropNextReceipt{false};
    bool closed{false};
};

struct ChildProc {
    HANDLE process{nullptr};
    HANDLE thread{nullptr};

    int wait_exit(DWORD timeoutMs = 6000) {
        if (!process)
            return -1;
        WaitForSingleObject(process, timeoutMs);
        DWORD code = 99;
        GetExitCodeProcess(process, &code);
        CloseHandle(process);
        CloseHandle(thread);
        process = nullptr;
        thread = nullptr;
        return static_cast<int>(code);
    }

    ~ChildProc() {
        if (process) {
            TerminateProcess(process, 98);
            CloseHandle(process);
            CloseHandle(thread);
        }
    }
};

ChildProc spawn_client_child(const std::string &exePath, std::uint16_t port, std::string_view mode, int peerIndex) {
    std::string cmd = "\"" + exePath + "\" --role client --port " + std::to_string(port) +
                      " --mode " + std::string(mode) + " --peer " + std::to_string(peerIndex);
    STARTUPINFOA si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    if (!CreateProcessA(nullptr, cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
        std::cerr << "CreateProcessA failed: " << GetLastError() << '\n';
        return {};
    }
    return ChildProc{pi.hProcess, pi.hThread};
}

struct ScenarioHost {
    std::unique_ptr<birch_demo::DemoWorldPlay> world;
    std::unique_ptr<AuthoritativeHost> host;
    std::shared_ptr<const ItemAttributeSchema> schema;
    SOCKET listenSock{INVALID_SOCKET};
    std::uint16_t port{0};
    unsigned pickupFacts{0};
    std::vector<LoopbackPeer> peers;

    explicit ScenarioHost(std::size_t peerTxCap = kMaxPeerTxBytes) {
        world = std::make_unique<birch_demo::DemoWorldPlay>(
            birch_demo::WorldMode::mini, nullptr,
            birch_demo::demo_streaming_config(birch_demo::WorldMode::mini));
        const auto deadline = Clock::now() + std::chrono::seconds(15);
        while (!world->ready() && Clock::now() < deadline) {
            world->pump();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        constexpr ItemAttributeId charge{1};
        schema = ItemAttributeSchema::create(
            {ItemAttributeSpec::scalar(charge, "net_loop:charge", {0, 10, 10}, 0, true)});
        WorldItemDefinition relic;
        relic.id = "net_loop:relic";
        relic.name = "Loopback Relic";
        relic.schema = schema;
        relic.action = [](ItemInstanceAttributes &, WorldItemAction) noexcept { return true; };
        relic.pickupHalf = {0.35F, 0.35F, 0.35F};
        world->register_world_item(std::move(relic));
        world->on_world_item_picked_up(
            [this](const EntityRegistry &, const WorldItemPickedUp &, GameplayRules::Commands &) { ++pickupFacts; });

        host = std::make_unique<AuthoritativeHost>(*world, VisitId{1, 1});
        register_birch_pickup_command(*host);
        peerTxCap_ = peerTxCap;

        listenSock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        addr.sin_port = 0; // Ephemeral port
        bind(listenSock, reinterpret_cast<sockaddr *>(&addr), sizeof(addr));
        listen(listenSock, 8);
        set_nonblocking(listenSock);
        int len = sizeof(addr);
        getsockname(listenSock, reinterpret_cast<sockaddr *>(&addr), &len);
        port = ntohs(addr.sin_port);
    }

    ~ScenarioHost() {
        for (auto &p : peers)
            if (p.sock != INVALID_SOCKET)
                closesocket(p.sock);
        if (listenSock != INVALID_SOCKET)
            closesocket(listenSock);
    }

    NetEntityId spawn_relic(Vec3 offset) {
        const auto h = world->spawn_world_item("net_loop:relic", world->position() + offset);
        return host->track_entity(*h);
    }

    void pump_network_and_tick(bool allowDropFirstReceipt = false) {
        // 1. Accept any waiting connections without blocking.
        while (true) {
            SOCKET c = accept(listenSock, nullptr, nullptr);
            if (c == INVALID_SOCKET)
                break;
            set_nonblocking(c);
            LoopbackPeer p;
            p.sock = c;
            p.tx = FrameStreamWriter{peerTxCap_};
            p.dropNextReceipt = allowDropFirstReceipt && peers.empty();
            peers.push_back(std::move(p));
        }

        // 2. Non-blocking per-peer reads + framing + command submission.
        for (auto &p : peers) {
            if (p.closed)
                continue;
            std::byte buf[4096];
            while (true) {
                const int n = recv(p.sock, reinterpret_cast<char *>(buf), sizeof(buf), 0);
                if (n > 0) {
                    p.bytesIn += static_cast<std::uint64_t>(n);
                    if (!p.rx.push_bytes(std::span<const std::byte>(buf, static_cast<std::size_t>(n)))) {
                        p.closed = true;
                        break;
                    }
                } else if (n == 0) {
                    p.closed = true;
                    break;
                } else {
                    if (WSAGetLastError() != WSAEWOULDBLOCK)
                        p.closed = true;
                    break;
                }
            }
            WireFrame frame;
            while (!p.closed) {
                const auto st = p.rx.pop_frame(frame);
                if (st == FrameDecodeStatus::need_more_bytes)
                    break;
                if (st == FrameDecodeStatus::protocol_error) {
                    p.closed = true;
                    break;
                }
                if (frame.type == WireMessageType::client_hello && !p.session) {
                    const auto actor = world->spawn_mortal_entity(world->position() + Vec3{0.2F, 0.F, 0.F},
                                                                  {0.F, 100.F, 100.F});
                    p.session = host->attach_session(*actor);
                    const auto snap = host->build_join_snapshot(*p.session);
                    const ServerWelcome w{*p.session, snap->privateState.actorNetId, host->visit()};
                    (void)p.tx.enqueue_frame(
                        encode_wire_frame(WireMessageType::server_welcome, encode_server_welcome(w)));
                    (void)p.tx.enqueue_frame(
                        encode_wire_frame(WireMessageType::server_snapshot, encode_join_snapshot(*snap)));
                } else if (frame.type == WireMessageType::client_command && p.session) {
                    if (const auto env = decode_client_command(frame.body)) {
                        const auto adm = host->submit(*p.session, *env);
                        if (adm.immediateReceipt) {
                            (void)p.tx.enqueue_frame(encode_wire_frame(
                                WireMessageType::server_receipt, encode_command_receipt(*adm.immediateReceipt)));
                        }
                    }
                }
            }
        }

        // 3. Step one authoritative host tick.
        const auto receipts = host->step_tick();
        for (const auto &r : receipts) {
            for (auto &p : peers) {
                if (p.session == r.session && !p.closed) {
                    if (p.dropNextReceipt) {
                        p.dropNextReceipt = false; // Modeled lost reply impairment.
                    } else {
                        (void)p.tx.enqueue_frame(
                            encode_wire_frame(WireMessageType::server_receipt, encode_command_receipt(r)));
                    }
                }
            }
        }

        // 4. Non-blocking per-peer writes.
        for (auto &p : peers) {
            if (p.closed)
                continue;
            while (p.tx.queued_bytes() > 0) {
                const auto chunk = p.tx.pending_chunk();
                const int n = send(p.sock, reinterpret_cast<const char *>(chunk.data()),
                                   static_cast<int>(chunk.size()), 0);
                if (n > 0) {
                    p.bytesOut += static_cast<std::uint64_t>(n);
                    p.tx.consume(static_cast<std::size_t>(n));
                } else {
                    if (WSAGetLastError() != WSAEWOULDBLOCK)
                        p.closed = true;
                    break;
                }
            }
        }
    }

  private:
    std::size_t peerTxCap_{kMaxPeerTxBytes};
};

bool check(bool cond, const char *label) {
    if (!cond)
        std::cerr << "FAIL: " << label << '\n';
    return cond;
}

int run_suite(const std::string &exePath) {
    int failures = 0;

    // 1. Baseline two-process contested pickup (6 relics)
    {
        ScenarioHost sh;
        for (int i = 0; i < 6; ++i)
            (void)sh.spawn_relic({0.4F + 0.15F * static_cast<float>(i), 0.5F, 0.0F});
        auto c0 = spawn_client_child(exePath, sh.port, "contested", 0);
        auto c1 = spawn_client_child(exePath, sh.port, "contested", 1);
        const auto end = Clock::now() + std::chrono::seconds(4);
        while (Clock::now() < end && (sh.peers.size() < 2 || !sh.peers[0].closed || !sh.peers[1].closed)) {
            sh.pump_network_and_tick();
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        const int e0 = c0.wait_exit();
        const int e1 = c1.wait_exit();
        const auto m = sh.host->metrics();
        const bool ok = check(e0 == 0 && e1 == 0, "contested children exit 0") &&
                        check(sh.pickupFacts == 6U, "contested exact 6 pickup facts") &&
                        check(m.commandsCommitted == 6U, "contested exact 6 commits") &&
                        check(sh.host->project_public().worldItems.empty(), "contested all items left public world");
        if (!ok) ++failures;
        std::cout << "[Loopback Transport] contested: " << (ok ? "PASS" : "FAIL")
                  << " | commits=" << m.commandsCommitted << " rejected=" << m.commandsRejected
                  << " p95_tick_us=" << m.p95TickMicros << " p99_tick_us=" << m.p99TickMicros
                  << " p95_confirm_us=" << m.p95ConfirmMicros << " oldest_q_age=" << m.oldestQueueAgeTicks
                  << " peer0_in/out=" << sh.peers[0].bytesIn << "/" << sh.peers[0].bytesOut
                  << " peer1_in/out=" << sh.peers[1].bytesIn << "/" << sh.peers[1].bytesOut << '\n';
    }

    // 2. Partial TCP frame isolation (Modeled impairment: peer 0 sends 5 bytes, stalls 70ms)
    {
        ScenarioHost sh;
        (void)sh.spawn_relic({0.5F, 0.5F, 0.0F});
        auto c0 = spawn_client_child(exePath, sh.port, "partial_frame", 0);
        auto c1 = spawn_client_child(exePath, sh.port, "partial_frame", 1);
        bool peer1CommittedWhilePeer0Partial = false;
        const auto end = Clock::now() + std::chrono::seconds(4);
        while (Clock::now() < end && (sh.peers.size() < 2 || !sh.peers[0].closed || !sh.peers[1].closed)) {
            sh.pump_network_and_tick();
            if (sh.peers.size() >= 2 && sh.peers[0].rx.buffered_bytes() > 0 && sh.host->metrics().commandsCommitted == 1U)
                peer1CommittedWhilePeer0Partial = true;
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        const int e0 = c0.wait_exit();
        const int e1 = c1.wait_exit();
        const bool ok = check(e0 == 0 && e1 == 0, "partial_frame children exit 0") &&
                        check(sh.pickupFacts == 1U, "partial_frame exactly 1 pickup") &&
                        check(peer1CommittedWhilePeer0Partial, "partial_frame peer1 committed without waiting for peer0");
        if (!ok) ++failures;
        std::cout << "[Modeled Impairment + Loopback] partial_frame: " << (ok ? "PASS" : "FAIL")
                  << " | peer1_unblocked=" << peer1CommittedWhilePeer0Partial << '\n';
    }

    // 3. Slow consumer isolation (Modeled impairment: peer 0 stops reading, small tx cap)
    {
        ScenarioHost sh(512); // Small 512B tx cap to exercise explicit backpressure quickly.
        (void)sh.spawn_relic({0.5F, 0.5F, 0.0F});
        auto c0 = spawn_client_child(exePath, sh.port, "slow_consumer", 0);
        auto c1 = spawn_client_child(exePath, sh.port, "slow_consumer", 1);
        const auto end = Clock::now() + std::chrono::seconds(4);
        int extraPumps = 0;
        while (Clock::now() < end && (sh.peers.size() < 2 || !sh.peers[1].closed || extraPumps < 25)) {
            sh.pump_network_and_tick();
            if (sh.peers.size() >= 1 && sh.peers[0].session && extraPumps < 25) {
                const auto snap = sh.host->build_join_snapshot(*sh.peers[0].session);
                (void)sh.peers[0].tx.enqueue_frame(
                    encode_wire_frame(WireMessageType::server_snapshot, encode_join_snapshot(*snap)));
                ++extraPumps;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        const int e0 = c0.wait_exit();
        const int e1 = c1.wait_exit();
        const bool ok = check(e0 == 0 && e1 == 0, "slow_consumer children exit 0") &&
                        check(sh.pickupFacts == 1U, "slow_consumer healthy peer committed") &&
                        check(sh.peers[0].tx.backpressure_drops() > 0U, "slow_consumer recorded backpressure drops");
        if (!ok) ++failures;
        std::cout << "[Modeled Impairment + Loopback] slow_consumer: " << (ok ? "PASS" : "FAIL")
                  << " | peer0_tx_drops=" << sh.peers[0].tx.backpressure_drops() << '\n';
    }

    // 4. Lost reply + retry replay (Modeled impairment: host drops first receipt)
    {
        ScenarioHost sh;
        (void)sh.spawn_relic({0.5F, 0.5F, 0.0F});
        auto c0 = spawn_client_child(exePath, sh.port, "lost_reply", 0);
        const auto end = Clock::now() + std::chrono::seconds(4);
        while (Clock::now() < end && (sh.peers.empty() || !sh.peers[0].closed)) {
            sh.pump_network_and_tick(/*allowDropFirstReceipt=*/true);
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        const int e0 = c0.wait_exit();
        const auto m = sh.host->metrics();
        const bool ok = check(e0 == 0, "lost_reply child received replayed committed receipt") &&
                        check(sh.pickupFacts == 1U, "lost_reply zero double-application") &&
                        check(m.receiptsReplayed >= 1U, "lost_reply receipt replay counted");
        if (!ok) ++failures;
        std::cout << "[Modeled Impairment + Loopback] lost_reply: " << (ok ? "PASS" : "FAIL")
                  << " | replayed=" << m.receiptsReplayed << " commits=" << m.commandsCommitted << '\n';
    }

    // 5. Asymmetric delay (Modeled impairment: peer 0 delayed 25ms)
    {
        ScenarioHost sh;
        (void)sh.spawn_relic({0.5F, 0.5F, 0.0F});
        auto c0 = spawn_client_child(exePath, sh.port, "asymmetric_delay", 0);
        auto c1 = spawn_client_child(exePath, sh.port, "asymmetric_delay", 1);
        const auto end = Clock::now() + std::chrono::seconds(4);
        while (Clock::now() < end && (sh.peers.size() < 2 || !sh.peers[0].closed || !sh.peers[1].closed)) {
            sh.pump_network_and_tick();
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        const int e0 = c0.wait_exit();
        const int e1 = c1.wait_exit();
        const bool ok = check(e0 == 0 && e1 == 0, "asymmetric_delay children exit 0") &&
                        check(sh.pickupFacts == 1U, "asymmetric_delay single winner");
        if (!ok) ++failures;
        std::cout << "[Modeled Impairment + Loopback] asymmetric_delay: " << (ok ? "PASS" : "FAIL")
                  << " | single_winner=1 (arrival-order bias documented)\n";
    }

    // 6. Artificial host pause recovery (Modeled impairment: 50ms host stall + dupes)
    {
        ScenarioHost sh;
        (void)sh.spawn_relic({0.5F, 0.5F, 0.0F});
        auto c0 = spawn_client_child(exePath, sh.port, "host_pause", 0);
        auto c1 = spawn_client_child(exePath, sh.port, "host_pause", 1);
        // Pump until both peers complete handshake, then simulate a 50ms host pause.
        const auto handshakeEnd = Clock::now() + std::chrono::seconds(2);
        while (Clock::now() < handshakeEnd &&
               (sh.peers.size() < 2 || !sh.peers[0].session || !sh.peers[1].session)) {
            sh.pump_network_and_tick();
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        const auto end = Clock::now() + std::chrono::seconds(4);
        while (Clock::now() < end && (!sh.peers[0].closed || !sh.peers[1].closed)) {
            sh.pump_network_and_tick();
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        const int e0 = c0.wait_exit();
        const int e1 = c1.wait_exit();
        const auto m = sh.host->metrics();
        const bool ok = check(e0 == 0 && e1 == 0, "host_pause children exit 0") &&
                        check(sh.pickupFacts == 1U, "host_pause zero duplicate commits");
        if (!ok) ++failures;
        std::cout << "[Modeled Impairment + Loopback] host_pause: " << (ok ? "PASS" : "FAIL")
                  << " | commits=" << m.commandsCommitted << " oldest_q_age=" << m.oldestQueueAgeTicks
                  << " p99_confirm_us=" << m.p99ConfirmMicros << '\n';
    }

    // 7. Late-join OS child process
    {
        ScenarioHost sh;
        const auto taken = sh.spawn_relic({0.5F, 0.5F, 0.0F});
        (void)sh.spawn_relic({1.0F, 0.5F, 0.0F}); // Remaining relic
        // Commit first relic via authoritative host before late-join process connects.
        const auto actor0 = sh.world->spawn_mortal_entity(sh.world->position(), {0.F, 100.F, 100.F});
        const auto s0 = sh.host->attach_session(*actor0);
        (void)sh.host->submit(*s0, {CommandKind::pickup, CommandRequestId{1}, VisitId{1, 1},
                                    encode_pickup_payload({taken})});
        (void)sh.host->step_tick();

        auto late = spawn_client_child(exePath, sh.port, "late_join", 2);
        const auto end = Clock::now() + std::chrono::seconds(4);
        while (Clock::now() < end && (sh.peers.empty() || !sh.peers[0].closed)) {
            sh.pump_network_and_tick();
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        const int eLate = late.wait_exit();
        const bool ok = check(eLate == 0, "late_join process saw current committed public state & empty private state") &&
                        check(sh.pickupFacts == 1U, "late_join no reward replay");
        if (!ok) ++failures;
        std::cout << "[Loopback Transport] late_join: " << (ok ? "PASS" : "FAIL") << '\n';
    }

    std::cout << "Gate A Loopback Suite: " << (failures == 0 ? "ALL 7 SCENARIOS PASSED" : "FAILED") << '\n';
    return failures == 0 ? 0 : 1;
}

} // namespace

int main(int argc, char **argv) {
    WsaGuard wsa;
    std::string role = "suite";
    std::uint16_t port = 0;
    std::string mode = "contested";
    int peer = 0;
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg(argv[i]);
        if (arg == "--role" && i + 1 < argc) role = argv[++i];
        else if (arg == "--port" && i + 1 < argc) port = static_cast<std::uint16_t>(std::stoi(argv[++i]));
        else if (arg == "--mode" && i + 1 < argc) mode = argv[++i];
        else if (arg == "--peer" && i + 1 < argc) peer = std::stoi(argv[++i]);
    }
    if (role == "client")
        return run_client_process(port, mode, peer);
    return run_suite(argv[0]);
}
