#pragma once

#include "birch/net_session.hpp"

#include <filesystem>
#include <memory>

namespace dangerous_cavern::campaign {

// Owns both authored worlds and their fixed-tick session. All calls belong to
// the same owner thread. Constructor and loading never open a socket.
class LocalHost {
  public:
    LocalHost(const std::filesystem::path &packDirectory, const std::filesystem::path &assetRoot);
    ~LocalHost();
    LocalHost(const LocalHost &) = delete;
    LocalHost &operator=(const LocalHost &) = delete;

    void pump_loading();
    [[nodiscard]] bool ready() const noexcept;
    [[nodiscard]] bool listen(std::uint16_t port);
    [[nodiscard]] std::uint16_t port() const noexcept;
    [[nodiscard]] birch::net::GuestInvite issue_invite();
    void step();
    [[nodiscard]] birch::net::AuthorityMetricsSnapshot metrics() const;
    [[nodiscard]] std::size_t connected_peers() const noexcept;

  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace dangerous_cavern::campaign
