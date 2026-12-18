#pragma once

#include "birch/net_authority.hpp"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace birch::net {

inline constexpr std::size_t kMaxLobbyPlayers = 32;
inline constexpr std::size_t kMaxLobbyNameBytes = 32;
inline constexpr std::size_t kMaxLobbyInvites = 64;

enum class LobbyPhase { closed, waiting, started };
enum class LobbyClientState { idle, joining, joined, disconnected, reconnecting, leaving, failed };
enum class LobbyError {
    none,
    invalid_config,
    invalid_state,
    invalid_name,
    invalid_invite,
    expired_invite,
    exhausted_invite,
    full,
    not_ready,
    already_started,
    resume_rejected,
    command_rejected,
    busy,
    connection,
    timeout,
    protocol
};

struct LobbyConfig {
    std::size_t minPlayers{2};
    std::size_t capacity{8};
    std::uint32_t inviteLifetimeTicks{3600};
    std::uint32_t reconnectGraceTicks{600};
    bool joinInProgress{};
};

// Private bearer credential. Share it only with the intended guests.
struct LobbyInvite {
    std::string address;
    std::uint16_t port{};
    std::uint64_t token{};
    [[nodiscard]] explicit operator bool() const noexcept {
        return !address.empty() && port && token;
    }
};

struct LobbyMember {
    std::uint64_t id{};
    std::string name;
    bool connected{};
    bool ready{};
    bool operator==(const LobbyMember &) const = default;
};

struct LobbyStart {
    VisitId room{};
    GrowthTick hostTick{};
    std::vector<LobbyMember> members;
    bool operator==(const LobbyStart &) const = default;
};

struct LobbySnapshot {
    VisitId room{};
    std::uint64_t revision{};
    std::size_t minPlayers{};
    std::size_t capacity{};
    std::vector<LobbyMember> members;
    // Frozen at the start tick, even if the live roster changes afterwards.
    std::optional<LobbyStart> start;
    bool joinInProgress{};
    // For embedded game hosts using their own authenticated scheduler.
    [[nodiscard]] bool accepts_member() const noexcept;
    [[nodiscard]] LobbyError begin(GrowthTick tick);

    [[nodiscard]] LobbyPhase phase() const noexcept {
        return !room ? LobbyPhase::closed : start ? LobbyPhase::started : LobbyPhase::waiting;
    }
    [[nodiscard]] bool can_start() const noexcept;
    bool operator==(const LobbySnapshot &) const = default;
};

#if defined(_WIN32) || defined(__linux__)
// Single owner thread per object. Snapshot references are borrowed until the
// next mutating call. Copy the start result before closing the room.
class LobbyHost {
  public:
    LobbyHost();
    ~LobbyHost();
    LobbyHost(const LobbyHost &) = delete;
    LobbyHost &operator=(const LobbyHost &) = delete;

    [[nodiscard]] LobbyError create(LobbyConfig config = {}, std::string_view address = "127.0.0.1",
                                    std::uint16_t port = 0);
    // Zero uses selects the room capacity. An empty invite means issuance is unavailable.
    [[nodiscard]] LobbyInvite issue_invite(std::uint32_t maxUses = 0);
    // Queue a start for the current roster. pump() rechecks it after ingress
    // and returns not_ready if membership or readiness changed in that tick.
    [[nodiscard]] LobbyError start();
    [[nodiscard]] LobbyError pump();
    [[nodiscard]] const LobbySnapshot &snapshot() const noexcept;
    void close() noexcept;

  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

class LobbyClient {
  public:
    using Clock = std::chrono::steady_clock;
    LobbyClient();
    ~LobbyClient();
    LobbyClient(const LobbyClient &) = delete;
    LobbyClient &operator=(const LobbyClient &) = delete;

    // Requests are nonblocking. Only the host's snapshot confirms readiness.
    [[nodiscard]] LobbyError join(const LobbyInvite &invite, std::string_view name);
    [[nodiscard]] LobbyError poll(Clock::time_point now = Clock::now());
    [[nodiscard]] LobbyError set_ready(bool ready);
    // Disconnect retains the private resume proof. For a permanent departure,
    // call leave() and keep polling until idle.
    void disconnect() noexcept;
    [[nodiscard]] LobbyError reconnect();
    [[nodiscard]] LobbyError leave();
    [[nodiscard]] LobbyClientState state() const noexcept;
    [[nodiscard]] std::uint64_t member_id() const noexcept;
    [[nodiscard]] const LobbySnapshot &snapshot() const noexcept;

  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
#endif

} // namespace birch::net
