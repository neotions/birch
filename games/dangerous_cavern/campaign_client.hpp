#pragma once

#include "campaign_protocol.hpp"
#include "birch/net_loopback.hpp"

#include <chrono>
#include <memory>
#include <optional>
#include <string_view>
#include <vector>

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
    // Read authority state before draining window events. Movement is advanced
    // separately, with the event and sample timestamps, before prediction.
    void pump_network(Clock::time_point now = Clock::now());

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
    // Held movement for the fixed-tick input stream; ignored and neutral while
    // controls are off.
    void set_motion(Motion motion);
    struct DirectionKeys {
        bool forward{}, back{}, right{}, left{};
    };
    // The two horizontal axes in this sample contain only the stick. Keep
    // the physical keys separate to preserve release edges after saturation.
    void sample_motion(Motion stick, DirectionKeys held, Clock::time_point when = Clock::now());
    void movement_edge(int forward, int right, bool pressed, Clock::time_point when);
    // One-shot edges carried by the next generated input frame.
    void request_jump();
    void request_slide();
    // Generates and sends one InputFrame per elapsed 120 Hz tick while playing.
    // poll() calls it too; the window calls it after draining input events.
    void pump_inputs(Clock::time_point now = Clock::now());
    // Frames generated since the last call, for a local predictor to apply
    // in the same order the host will.
    [[nodiscard]] std::vector<InputFrame> take_inputs();
    // Fraction of the next input tick already elapsed, in [0, 1).
    [[nodiscard]] double input_phase() const noexcept;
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
