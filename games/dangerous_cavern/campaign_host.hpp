#pragma once

#include "birch/net_session.hpp"
#include "provisions.hpp"
#include "last_place.hpp"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string_view>
#include <vector>

namespace dangerous_cavern::campaign {

enum class AdmissionMode { invites, accountPipe };

// Private launcher data, never accepted from the game client. Experience is
// total earned XP, including fractions, independent of the level curve.
struct AccountProgress {
    std::uint8_t discipline{};
    float experience{};
    Rewards rewards{};
    LastPlace place{};
};

struct AccountProgressEvent {
    std::uint64_t discordId{};
    AccountProgress progress;
};

// Aggregate only. A lobby peer, a staged login or a disconnected actor
// retained for reconnect does not count as playing in either world.
struct RuntimeState {
    std::size_t brook{}, cave{};
    std::uint32_t generation{}, attempt{};
    std::uint8_t openings{}, phase{};
    bool complete{};
};

// Owns both authored worlds and their fixed-tick session. All calls belong to
// the same owner thread. Constructor and loading never open a socket.
class LocalHost {
  public:
    LocalHost(const std::filesystem::path &packDirectory, const std::filesystem::path &assetRoot,
              AdmissionMode mode = AdmissionMode::invites);
    ~LocalHost();
    LocalHost(const LocalHost &) = delete;
    LocalHost &operator=(const LocalHost &) = delete;

    void pump_loading();
    [[nodiscard]] bool ready() const noexcept;
    [[nodiscard]] bool listen(std::uint16_t port, std::string_view bindAddress = "127.0.0.1",
                              std::optional<std::string_view> allowedPeer = {});
    [[nodiscard]] std::uint16_t port() const noexcept;
    [[nodiscard]] birch::net::GuestInvite issue_invite();
    // For the private account pipe only. The parent authenticates the
    // account and chooses the label. An ID of zero authorizes a guest.
    [[nodiscard]] std::optional<birch::net::GuestInvite> issue_account_ticket(
        std::uint64_t discordId, std::string_view approvedName, std::optional<AccountProgress> saved = {},
        bool wandOwner = false, bool realmAccess = false);
    // The launcher drains these after step() and owns durable persistence.
    // Multiple changes before a drain produce one latest value per account.
    [[nodiscard]] std::vector<AccountProgressEvent> take_progress_events();
    void flush_progress();
    void step();
    [[nodiscard]] birch::net::AuthorityMetricsSnapshot metrics() const;
    [[nodiscard]] RuntimeState runtime_state() const noexcept;
    [[nodiscard]] std::size_t connected_peers() const noexcept;

  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace dangerous_cavern::campaign
