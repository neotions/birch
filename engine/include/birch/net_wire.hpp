#pragma once

#include "birch/net_authority.hpp"

#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <span>
#include <vector>

namespace birch::net {

inline constexpr std::uint16_t kWireMagic = 0xB106U;
inline constexpr std::size_t kWireHeaderBytes = 8;
inline constexpr std::size_t kMaxWireFrameBytes = 16384;
inline constexpr std::size_t kMaxWireStringBytes = 128;
inline constexpr std::size_t kMaxWireItems = 256;
inline constexpr std::size_t kMaxPeerRxBytes = 32768;
inline constexpr std::size_t kMaxPeerTxBytes = 65536;

enum class WireMessageType : std::uint16_t {
    client_hello = 1,
    server_welcome = 2,
    client_command = 3,
    server_receipt = 4,
    server_snapshot = 5,
    client_resync_request = 6,
};

struct WireFrame {
    WireMessageType type{};
    std::vector<std::byte> body{};
};

struct ServerWelcome {
    SessionId session{};
    NetEntityId actorNetId{};
    VisitId visit{};
};

enum class FrameDecodeStatus : std::uint8_t {
    need_more_bytes = 0,
    complete = 1,
    protocol_error = 2,
};

// Explicit little-endian, versioned, bounded wire encoders/decoders (no raw struct dumps).
[[nodiscard]] std::vector<std::byte> encode_wire_frame(WireMessageType type, std::span<const std::byte> body);

[[nodiscard]] std::vector<std::byte> encode_client_hello(std::uint32_t clientNonce);
[[nodiscard]] std::optional<std::uint32_t> decode_client_hello(std::span<const std::byte> body);

[[nodiscard]] std::vector<std::byte> encode_server_welcome(const ServerWelcome &welcome);
[[nodiscard]] std::optional<ServerWelcome> decode_server_welcome(std::span<const std::byte> body);

[[nodiscard]] std::vector<std::byte> encode_client_command(const ClientCommandEnvelope &env);
[[nodiscard]] std::optional<ClientCommandEnvelope> decode_client_command(std::span<const std::byte> body);

[[nodiscard]] std::vector<std::byte> encode_command_receipt(const CommandReceipt &receipt);
[[nodiscard]] std::optional<CommandReceipt> decode_command_receipt(std::span<const std::byte> body);

[[nodiscard]] std::vector<std::byte> encode_join_snapshot(const JoinSnapshot &snapshot);
[[nodiscard]] std::optional<JoinSnapshot> decode_join_snapshot(std::span<const std::byte> body);

// Non-blocking bounded per-peer byte stream framer. Partial reads on one peer
// never stall another peer or the simulation tick.
class FrameStreamReader {
  public:
    explicit FrameStreamReader(std::size_t maxBufferBytes = kMaxPeerRxBytes) noexcept
        : maxBufferBytes_(maxBufferBytes) {}

    [[nodiscard]] bool push_bytes(std::span<const std::byte> chunk);
    [[nodiscard]] FrameDecodeStatus pop_frame(WireFrame &out);
    [[nodiscard]] std::size_t buffered_bytes() const noexcept { return buffer_.size() - readOffset_; }

  private:
    std::size_t maxBufferBytes_{kMaxPeerRxBytes};
    std::vector<std::byte> buffer_{};
    std::size_t readOffset_{0};
};

// Bounded per-peer outgoing byte queue with explicit backpressure detection.
class FrameStreamWriter {
  public:
    explicit FrameStreamWriter(std::size_t maxBufferBytes = kMaxPeerTxBytes) noexcept
        : maxBufferBytes_(maxBufferBytes) {}

    [[nodiscard]] bool enqueue_frame(std::span<const std::byte> encodedFrame);
    [[nodiscard]] std::span<const std::byte> pending_chunk() const noexcept;
    void consume(std::size_t bytes) noexcept;
    [[nodiscard]] std::size_t queued_bytes() const noexcept { return totalBytes_; }
    [[nodiscard]] std::uint64_t backpressure_drops() const noexcept { return drops_; }

  private:
    std::size_t maxBufferBytes_{kMaxPeerTxBytes};
    std::deque<std::vector<std::byte>> queue_{};
    std::size_t headOffset_{0};
    std::size_t totalBytes_{0};
    std::uint64_t drops_{0};
};

} // namespace birch::net
