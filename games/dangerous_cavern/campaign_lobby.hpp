#pragma once

#ifdef _WIN32

#include "campaign_client.hpp"
#include "disciplines.hpp"
#include "local_coop_host.hpp"

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace dangerous_cavern::campaign {

enum class LobbyAction { hostLocal, joinInvite, copyInvite, stopHost, back, closeWindow };
enum class LobbyPhase { idle, startingHost, connecting, chooseClass, entering, playing, failed };

// UI and headless verification both dispatch the title's Host Local and Join
// Invite actions here. A dedicated child publishes an invite and joins through
// the same client login and class-selection path as a pasted invite.
class Lobby {
  public:
    [[nodiscard]] bool begin(LobbyAction action, std::string_view invite = {}) {
        cancel();
        error_.clear();
        if (action == LobbyAction::joinInvite)
            return connect(invite, "Guest");
        if (action != LobbyAction::hostLocal)
            return false;
        if (host_.running() && !localInvite_.empty())
            return connect(localInvite_, "Host");
        localInvite_.clear();
        if (!host_.start(error_)) {
            phase_ = LobbyPhase::failed;
            return false;
        }
        phase_ = LobbyPhase::startingHost;
        return true;
    }

    void poll() {
        if (phase_ == LobbyPhase::startingHost) {
            host_.poll_start(localInvite_, error_);
            if (!error_.empty()) {
                phase_ = LobbyPhase::failed;
            } else if (!localInvite_.empty()) {
                publishedInvite_ = true;
                (void)connect(localInvite_, "Host");
            }
            return;
        }
        if (phase_ != LobbyPhase::connecting && phase_ != LobbyPhase::chooseClass && phase_ != LobbyPhase::entering)
            return;

        client_.poll();
        if (client_.phase() == ClientPhase::failed) {
            fail_client("Connection to the Cavern host failed.");
        } else if (phase_ == LobbyPhase::connecting && client_.phase() == ClientPhase::lobby) {
            phase_ = LobbyPhase::chooseClass;
        } else if (phase_ == LobbyPhase::entering && client_.phase() == ClientPhase::playing) {
            phase_ = LobbyPhase::playing;
            classRequest_.reset();
        } else if (phase_ == LobbyPhase::entering && classRequest_) {
            const auto *receipt = client_.receipt(*classRequest_);
            if (receipt && receipt->status != birch::net::CommandStatus::committed) {
                fail_client("The host could not place this character in Birch Brook. Try joining again.");
                return;
            }
            if (Clock::now() >= deadline_)
                fail_client("Timed out placing this character in Birch Brook.");
        } else if ((phase_ == LobbyPhase::connecting || phase_ == LobbyPhase::entering) &&
                   Clock::now() >= deadline_) {
            fail_client(phase_ == LobbyPhase::entering ? "The host could not place this character in Birch Brook."
                                                       : "Timed out waiting for the Cavern host.");
        }
    }

    [[nodiscard]] bool choose(Discipline discipline) {
        if (phase_ != LobbyPhase::chooseClass || client_.phase() != ClientPhase::lobby)
            return false;
        classRequest_ = client_.send({Action::choose_discipline, {}, static_cast<std::uint8_t>(discipline)});
        if (!classRequest_) {
            fail_client("Could not submit the chosen class.");
            return false;
        }
        phase_ = LobbyPhase::entering;
        deadline_ = Clock::now() + std::chrono::seconds(12);
        return true;
    }

    void cancel() {
        client_.disconnect();
        host_.cancel_start();
        classRequest_.reset();
        phase_ = LobbyPhase::idle;
        publishedInvite_ = false;
    }

    void stop_host() {
        cancel();
        host_.stop();
        localInvite_.clear();
        publishedInvite_ = false;
    }

    [[nodiscard]] LobbyPhase phase() const noexcept { return phase_; }
    [[nodiscard]] std::string_view error() const noexcept { return error_; }
    [[nodiscard]] Client &client() noexcept { return client_; }
    [[nodiscard]] bool owns_host() const noexcept { return host_.running() && !localInvite_.empty(); }
    [[nodiscard]] std::string_view local_invite() const noexcept { return localInvite_; }
    [[nodiscard]] std::uint32_t host_pid() const noexcept { return host_.process_id(); }
    [[nodiscard]] bool take_invite_published() noexcept { return std::exchange(publishedInvite_, false); }

  private:
    using Clock = std::chrono::steady_clock;

    bool connect(std::string_view invite, std::string_view name) {
        if (!client_.connect(invite, name)) {
            fail_client("Could not use this Cavern invite.");
            return false;
        }
        phase_ = LobbyPhase::connecting;
        deadline_ = Clock::now() + std::chrono::seconds(12);
        return true;
    }

    void fail_client(std::string_view fallback) {
        const auto detail = client_.error();
        error_ = detail.empty() ? fallback : detail;
        client_.disconnect();
        phase_ = LobbyPhase::failed;
    }

    LocalCoopHostProcess host_;
    Client client_;
    LobbyPhase phase_{LobbyPhase::idle};
    Clock::time_point deadline_{};
    std::optional<birch::net::CommandRequestId> classRequest_;
    std::string localInvite_, error_;
    bool publishedInvite_{};
};

} // namespace dangerous_cavern::campaign

#endif
