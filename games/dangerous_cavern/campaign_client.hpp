#pragma once

#include "campaign_protocol.hpp"
#include "birch/net_loopback.hpp"

#include <chrono>
#include <memory>
#include <optional>
#include <string_view>

namespace dangerous_cavern::campaign {

enum class ClientPhase { idle, connecting, lobby, playing, reconnecting, failed };

// Render-thread friendly active controller for one host. A fresh validated
// grant and matching game snapshot are required before input can leave it.
class Client {
  public:
    using Clock = std::chrono::steady_clock;

    Client();
    ~Client();
    Client(const Client &) = delete;
    Client &operator=(const Client &) = delete;

    [[nodiscard]] bool connect(std::string_view invite, std::string_view name = "Adventurer");
    void disconnect();
    [[nodiscard]] bool reconnect();
    void poll(Clock::time_point now = Clock::now());

    [[nodiscard]] ClientPhase phase() const noexcept;
    [[nodiscard]] std::string_view error() const noexcept;
    [[nodiscard]] const PublicView *public_view() const noexcept;
    [[nodiscard]] const OwnerView *owner_view() const noexcept;
    // Poll timestamp and lifetime count of validated snapshots, including any
    // coalesced into a single presented frame. Reset on a fresh connection.
    [[nodiscard]] Clock::time_point last_snapshot_poll() const noexcept;
    [[nodiscard]] std::uint64_t snapshots_received() const noexcept;
    [[nodiscard]] birch::net::VisitId visit() const noexcept;
    [[nodiscard]] std::uint64_t control_generation() const noexcept;

    // Call false on loss of focus, leaving the scene, or entry into a menu.
    // True permits fresh input until the next focus loss, transfer or resume.
    void set_controls(bool enabled);
    void set_motion(Motion motion);
    [[nodiscard]] std::optional<birch::net::CommandRequestId> send(Intent);
    // Focused bags/action bars may select equipment while locomotion is
    // suppressed. Callers must still check window focus.
    [[nodiscard]] std::optional<birch::net::CommandRequestId> send_ui(Intent);
    [[nodiscard]] const birch::net::GameCommandReceipt *receipt(birch::net::CommandRequestId) const noexcept;
    [[nodiscard]] const birch::net::GameCommandReceipt *latest_receipt() const noexcept;
    // Retries a retained request without changing its identity, generation or visit.
    [[nodiscard]] bool replay(birch::net::CommandRequestId);

  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace dangerous_cavern::campaign
