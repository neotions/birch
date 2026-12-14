#pragma once

#ifdef _WIN32

#include "campaign_client.hpp"
#include "campaign_name.hpp"
#include "disciplines.hpp"
#include "local_coop_host.hpp"
#include "account_join.hpp"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace dangerous_cavern::campaign {

enum class LobbyAction { hostLocal, joinInvite, back, closeWindow };
enum class LobbyPhase { idle, startingHost, joiningParty, waitingDiscord, connecting, chooseClass, entering, playing, failed };

// The title uses the configured server. Headless checks also exercise the
// local host and direct transport through the same class and gameplay flow.
class Lobby {
  public:
    [[nodiscard]] bool begin(LobbyAction action, std::string_view invite, std::string_view name,
                             PartyLogin login = PartyLogin::none) {
        cancel();
        error_.clear();
        if (!valid_player_name(name)) {
            error_ = "Enter a valid player name.";
            phase_ = LobbyPhase::failed;
            return false;
        }
        playerName_ = name;
        if (action == LobbyAction::joinInvite && login != PartyLogin::none) {
            if (!party_.start(login, invite, playerName_, error_)) {
                phase_ = LobbyPhase::failed;
                return false;
            }
            phase_ = LobbyPhase::joiningParty;
            return true;
        }
        if (action == LobbyAction::joinInvite)
            return connect(invite);
        if (action != LobbyAction::hostLocal)
            return false;
        if (host_.running() && !localInvite_.empty())
            return connect(localInvite_);
        localInvite_.clear();
        if (!host_.start(error_)) {
            phase_ = LobbyPhase::failed;
            return false;
        }
        phase_ = LobbyPhase::startingHost;
        return true;
    }

    void poll(bool (*openBrowser)(const char *) = nullptr) {
        if (phase_ == LobbyPhase::joiningParty || phase_ == LobbyPhase::waitingDiscord) {
            std::string url, ticket;
            party_.poll(url, ticket, error_);
            if (!url.empty()) {
                if (openBrowser && openBrowser(url.c_str()))
                    phase_ = LobbyPhase::waitingDiscord;
                else
                    error_ = "Could not open Discord in your browser. Try joining again.";
            }
            if (!error_.empty()) {
                party_.stop();
                phase_ = LobbyPhase::failed;
            } else if (!ticket.empty()) {
                (void)connect(ticket);
            }
            return;
        }
        if (phase_ == LobbyPhase::startingHost) {
            host_.poll_start(localInvite_, error_);
            if (!error_.empty()) {
                phase_ = LobbyPhase::failed;
            } else if (!localInvite_.empty()) {
                (void)connect(localInvite_);
            }
            return;
        }
        if (phase_ != LobbyPhase::connecting && phase_ != LobbyPhase::chooseClass && phase_ != LobbyPhase::entering)
            return;
        if (party_.active() && !party_.running()) {
            fail_client("The server connection closed. Try joining again.");
            return;
        }

        client_.poll();
        if (client_.phase() == ClientPhase::failed) {
            fail_client("Connection to the Cavern host failed.");
        } else if (phase_ == LobbyPhase::connecting && client_.phase() == ClientPhase::lobby) {
            phase_ = LobbyPhase::chooseClass;
        } else if (phase_ == LobbyPhase::connecting && client_.phase() == ClientPhase::playing) {
            // The client has already matched the area to the granted visit.
            // Returning accounts can start in either world, including at a
            // fallback checkpoint after a hunt reset.
            const auto *shared = client_.public_view();
            const auto *owner = client_.owner_view();
            if (!shared || !owner || !shared->accountSession ||
                !std::ranges::any_of(shared->players, [&](const PlayerView &player) {
                    return player.actor == owner->actor && player.connected && player.discordVerified &&
                           player.discipline == owner->discipline;
                })) {
                fail_client("The host could not confirm your returning character.");
                return;
            }
            phase_ = LobbyPhase::playing;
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
        party_.stop();
        host_.cancel_start();
        classRequest_.reset();
        phase_ = LobbyPhase::idle;
    }

    void stop_host() {
        cancel();
        host_.stop();
        localInvite_.clear();
    }

    [[nodiscard]] LobbyPhase phase() const noexcept { return phase_; }
    [[nodiscard]] bool waiting() const noexcept {
        return phase_ != LobbyPhase::idle && phase_ != LobbyPhase::failed &&
               phase_ != LobbyPhase::chooseClass && phase_ != LobbyPhase::playing;
    }
    [[nodiscard]] std::string_view error() const noexcept { return error_; }
    [[nodiscard]] Client &client() noexcept { return client_; }
    [[nodiscard]] bool owns_host() const noexcept { return host_.running() && !localInvite_.empty(); }
    [[nodiscard]] std::string_view local_invite() const noexcept { return localInvite_; }
    [[nodiscard]] std::uint32_t host_pid() const noexcept { return host_.process_id(); }

  private:
    using Clock = std::chrono::steady_clock;

    bool connect(std::string_view invite) {
        if (!client_.connect(invite, playerName_)) {
            fail_client("Could not connect to the server.");
            return false;
        }
        phase_ = LobbyPhase::connecting;
        deadline_ = Clock::now() + std::chrono::seconds(12);
        return true;
    }

    void fail_client(std::string_view fallback) {
        const auto detail = client_.error();
        // The local tunnel's endpoint and short-lived ticket are private
        // implementation details, irrelevant to a signed-in player.
        const bool privateDetail = party_.active() && (detail.find("invite") != detail.npos ||
                                                      detail.find("127.0.0.1:") != detail.npos);
        error_ = detail.empty() || privateDetail ? fallback : detail;
        client_.disconnect();
        party_.stop();
        phase_ = LobbyPhase::failed;
    }

    LocalCoopHostProcess host_;
    AccountJoin party_;
    Client client_;
    LobbyPhase phase_{LobbyPhase::idle};
    Clock::time_point deadline_{};
    std::optional<birch::net::CommandRequestId> classRequest_;
    std::string localInvite_, playerName_, error_;
};

} // namespace dangerous_cavern::campaign

#endif
