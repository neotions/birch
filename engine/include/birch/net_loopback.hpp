#pragma once

#include "birch/net_session.hpp"
#include "birch/net_wire.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace birch::net {

// Extended wire message types for Package B/C/D SessionScheduler loopback transport.
inline constexpr WireMessageType kMsgGuestJoin = static_cast<WireMessageType>(10);
inline constexpr WireMessageType kMsgGuestResume = static_cast<WireMessageType>(11);
inline constexpr WireMessageType kMsgControlGrant = static_cast<WireMessageType>(12);
inline constexpr WireMessageType kMsgSessionReject = static_cast<WireMessageType>(13);
inline constexpr WireMessageType kMsgGameCommand = static_cast<WireMessageType>(14);
inline constexpr WireMessageType kMsgGameReceipt = static_cast<WireMessageType>(15);
inline constexpr WireMessageType kMsgGameSnapshot = static_cast<WireMessageType>(16);
inline constexpr WireMessageType kMsgActorInput = static_cast<WireMessageType>(17);
inline constexpr WireMessageType kMsgConnectionNumber = static_cast<WireMessageType>(18);
inline constexpr WireMessageType kMsgGroupSnapshot = static_cast<WireMessageType>(19);

// An enabled client and server must agree at join and resume. Disabled peers
// use the original handshake and never exchange group frames.
enum class GroupProtocol : std::uint8_t { disabled = 0, v1 = 1 };
enum class GroupUpdate { applied, stale, invalid };
// Common transport rejection before either admission or resume is attempted.
inline constexpr std::uint8_t kGroupProtocolMismatch = 0xfe;

enum class ConnectionClose { none, eof, read, write, connect, protocol, timeout, replaced };
enum class ConnectionEvent { admitted, resumed, join_rejected, resume_rejected, closed };
struct ConnectionObservation {
    std::uint64_t number{}; // Optional, untrusted correlation only. Never authenticates a peer.
    ConnectionEvent event{};
    ConnectionClose close{};
    std::uint8_t rejection{};
    std::optional<std::uint64_t> actor{}; // In-process lookup before the session is detached.
    std::size_t queuedBytes{};
    std::uint64_t backpressureDrops{};
};

struct ActorInputWire {
    std::uint64_t controlGeneration{};
    VisitId visit{};
    std::uint32_t sequence{};
    std::vector<std::byte> payload{};
};

struct GuestJoinWire {
    std::uint64_t inviteToken{};
    std::string displayName{};
    GroupProtocol groups{};
};

struct GuestResumeWire {
    SessionId session{};
    std::uint64_t resumeToken{};
    GroupProtocol groups{};
};

struct GameSnapshotWire {
    std::uint64_t revision{};
    VisitId visit{};
    std::vector<std::byte> publicPayload{};
    std::vector<std::byte> privatePayload{};
};

[[nodiscard]] std::vector<std::byte> encode_guest_join(const GuestJoinWire &msg);
[[nodiscard]] std::optional<GuestJoinWire> decode_guest_join(std::span<const std::byte> body);

[[nodiscard]] std::vector<std::byte> encode_guest_resume(const GuestResumeWire &msg);
[[nodiscard]] std::optional<GuestResumeWire> decode_guest_resume(std::span<const std::byte> body);

[[nodiscard]] std::vector<std::byte> encode_control_grant(const ControlGrant &grant);
[[nodiscard]] std::optional<ControlGrant> decode_control_grant(std::span<const std::byte> body);

[[nodiscard]] std::vector<std::byte> encode_game_command(const GameCommandEnvelope &env);
[[nodiscard]] std::optional<GameCommandEnvelope> decode_game_command(std::span<const std::byte> body);

[[nodiscard]] std::vector<std::byte> encode_game_receipt(const GameCommandReceipt &receipt);
[[nodiscard]] std::optional<GameCommandReceipt> decode_game_receipt(std::span<const std::byte> body);

[[nodiscard]] std::vector<std::byte> encode_game_snapshot(const GameSnapshotWire &snap);
[[nodiscard]] std::optional<GameSnapshotWire> decode_game_snapshot(std::span<const std::byte> body);

// Full replacement in its own bounded frame. No truncation. Initialize the
// receiving snapshot from the viewer and generation on each control grant.
[[nodiscard]] std::vector<std::byte> encode_group_snapshot(const GroupSnapshot &snapshot);
[[nodiscard]] GroupUpdate apply_group_snapshot(GroupSnapshot &current, std::span<const std::byte> body);

[[nodiscard]] std::vector<std::byte> encode_actor_input(const ActorInputWire &input);
[[nodiscard]] std::optional<ActorInputWire> decode_actor_input(std::span<const std::byte> body);

#if defined(_WIN32) || defined(__linux__)

// Numeric unicast IPv4 only, including loopback and private interfaces.
// This interface never resolves names or accepts wildcard binds.
[[nodiscard]] bool valid_ipv4_endpoint(std::string_view host);

// Non-blocking per-peer Windows TCP server. The default remains loopback.
// The wire is plaintext. Callers choose when and where to expose a listener.
class SessionLoopbackServer {
  public:
    using AdmitCallback = std::function<AdmitOutcome(std::uint64_t inviteToken, const std::string &displayName)>;
    using SnapshotBuilder = std::function<GameSnapshotWire(SessionId session)>;
    using InputCallback = std::function<void(SessionId session, std::uint32_t sequence, std::span<const std::byte>)>;
    using ConnectionObserver = std::function<void(const ConnectionObservation &)>;

    SessionLoopbackServer(SessionScheduler &scheduler, AdmitCallback onAdmit, SnapshotBuilder onSnapshot,
                          InputCallback onInput = {}, ConnectionObserver observe = {});
    ~SessionLoopbackServer();

    SessionLoopbackServer(const SessionLoopbackServer &) = delete;
    SessionLoopbackServer &operator=(const SessionLoopbackServer &) = delete;

    // An allowed peer restricts remote connections to that source address.
    // A same-machine connection from the bound interface is still permitted.
    [[nodiscard]] bool listen(std::uint16_t port = 0, std::string_view bindAddress = "127.0.0.1",
                              std::optional<std::string_view> allowedPeer = {});
    [[nodiscard]] std::uint16_t port() const noexcept { return port_; }

    // Optional modeled impairment: drop the next outgoing GameCommandReceipt for a session.
    void drop_next_receipt_for(SessionId session);

    // Pump non-blocking accept/recv/framing/submit, run one host tick, send receipts & snapshots.
    // When forceSnapshot is true (e.g. 20 Hz pose broadcast), sends a snapshot even if revision is unchanged.
    void pump_and_step(const SessionScheduler::StepCallback &stepSim = {}, bool pushSnapshots = true,
                       bool forceSnapshot = false);

    [[nodiscard]] std::size_t connected_peer_count() const noexcept;
    [[nodiscard]] std::uint64_t total_bytes_in() const noexcept;
    [[nodiscard]] std::uint64_t total_bytes_out() const noexcept;

  private:
    struct Impl;
    Impl *impl_{nullptr};
    std::uint16_t port_{0};
};

// TCP client speaking the SessionScheduler wire protocol.
class SessionLoopbackClient {
  public:
    SessionLoopbackClient();
    explicit SessionLoopbackClient(GroupProtocol groups);
    ~SessionLoopbackClient();

    SessionLoopbackClient(const SessionLoopbackClient &) = delete;
    SessionLoopbackClient &operator=(const SessionLoopbackClient &) = delete;

    [[nodiscard]] bool connect_to(std::string_view host, std::uint16_t port);
    void disconnect();

    [[nodiscard]] std::optional<ControlGrant> join(std::uint64_t inviteToken, std::string_view displayName,
                                                   int timeoutMs = 4000);
    [[nodiscard]] std::optional<ControlGrant> resume(SessionId session, std::uint64_t resumeToken,
                                                     int timeoutMs = 4000);
    [[nodiscard]] bool send_command(const GameCommandEnvelope &env);
    [[nodiscard]] std::optional<WireFrame> recv_frame(int timeoutMs = 2000);

    // Non-blocking client seam for interactive SDL/Vulkan render loops (never blocks).
    [[nodiscard]] bool connect_nonblocking(std::string_view host, std::uint16_t port);
    [[nodiscard]] bool set_nonblocking(bool enabled);
    [[nodiscard]] bool enqueue_connection_number(std::uint64_t number);
    [[nodiscard]] bool enqueue_join(std::uint64_t inviteToken, std::string_view displayName);
    [[nodiscard]] bool enqueue_resume(SessionId session, std::uint64_t resumeToken);
    [[nodiscard]] bool enqueue_command(const GameCommandEnvelope &env);
    [[nodiscard]] bool enqueue_actor_input(const ActorInputWire &input);
    void pump_io();
    [[nodiscard]] std::optional<WireFrame> poll_frame();
    [[nodiscard]] bool is_connected() const noexcept;
    [[nodiscard]] bool is_connecting() const noexcept;
    [[nodiscard]] ConnectionClose close_reason() const noexcept;
    [[nodiscard]] std::size_t pending_tx_bytes() const noexcept;
    [[nodiscard]] std::size_t pending_rx_frames() const noexcept;
    // Updated independently of game snapshot revisions by pump_io/recv_frame.
    // Borrow until the next I/O call. A zero revision means no baseline yet.
    [[nodiscard]] const GroupSnapshot &group_snapshot() const noexcept;
    [[nodiscard]] bool group_protocol_mismatch() const noexcept;

  private:
    struct Impl;
    Impl *impl_{nullptr};
};

#endif

} // namespace birch::net
