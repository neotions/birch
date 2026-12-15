#pragma once
#ifdef _WIN32
#include "account_join.hpp"
#include "activity.hpp"
#include "birch/save_slot.hpp"

namespace dangerous_cavern::campaign {

// The title owns this for the lifetime of interactive play. No account or
// network login is required. The helper does all Discord I/O out of process.
class DiscordPresence final : public ActivitySink {
    using Clock = std::chrono::steady_clock;
    birch::SaveSlot slot_;
    AccountProcess process_;
    std::optional<CavernActivity> sent_;
    Clock::time_point next_{};
    bool enabled_{}, realmAccess_{};

  public:
    explicit DiscordPresence(const std::filesystem::path &profile)
        : slot_(profile.empty() ? profile : profile / "discord-presence.sqlite3") {
        const auto read = slot_.read(1);
        enabled_ = read.snapshot && read.snapshot->payload == "on";
    }
    [[nodiscard]] bool enabled() const noexcept {
        return enabled_;
    }
    // This opt-in desktop signal is local to solo play. The account host
    // makes its own decision from the verified provider response.
    bool solo_realm_access() {
        if (!enabled_ || !process_.running()) return false;
        std::string error;
        while (const auto line = process_.read_line(error))
            realmAccess_ = *line == "REALM 1";
        return error.empty() && realmAccess_;
    }
    void toggle() {
        realmAccess_ = false;
        enabled_ = !enabled_;
        if (!enabled_)
            process_.stop();
        sent_.reset();
        next_ = {};
        const auto read = slot_.read(1);
        if (read.status == birch::SaveSlotStatus::missing || read.snapshot)
            (void)slot_.replace(read, {1, enabled_ ? "on" : "off"});
    }

    void observe(CavernActivity view) override {
        if (!enabled_)
            return;
        const auto now = Clock::now();
        if (now < next_ && view.level)
            return;
        if (now < next_ && !sent_)
            return;
        next_ = now + std::chrono::seconds(1);
        if (!process_.running()) {
            realmAccess_ = false;
            process_.stop();
            sent_.reset();
            if (!process_.launch(AccountProcess::Command::presence)) {
                next_ = now + std::chrono::seconds(30);
                return;
            }
        }
        if (sent_ == view)
            return;
        const auto line = std::to_string(GetCurrentProcessId()) + "\t" + view.details() + "\t" +
                          view.state() + "\t" + std::to_string(view.areaPlayers) + "\n";
        if (process_.write_request(line))
            sent_ = view;
        else {
            process_.stop();
            sent_.reset();
            next_ = now + std::chrono::seconds(30);
        }
    }
};
} // namespace dangerous_cavern::campaign
#endif
