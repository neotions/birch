#pragma once

#include "birch/save_slot.hpp"
#include "provisions.hpp"
#include <charconv>
#include <future>
#include <stdexcept>

namespace dangerous_cavern {
// A single outstanding CAS write. While it runs the game may continue to
// change its purse. Flush the latest value before returning to the menu.
class RewardsSave {
    birch::SaveSlot slot_;
    birch::SaveSlotRead read_;
    Rewards committed_{}, pending_{};
    std::future<birch::SaveSlotStatus> job_;
    bool failed_{};

    static birch::SaveSnapshot encode(Rewards r) {
        // Preserve the canonical representation of legacy purses until a travel field is needed.
        const bool travel = r.unlocks >= Rewards::strangeMatter || r.returnUntil || r.matterUntil;
        auto data = std::to_string(r.coins) + " " + std::to_string(r.unlocks) + " " + std::to_string(r.feastUntil);
        if (r.layout || r.skills.bits || travel)
            data += " " + std::to_string(r.layout);
        if (travel)
            data += " v3 " + std::to_string(r.skills.bits) + " " + std::to_string(r.returnUntil) +
                    " " + std::to_string(r.matterUntil);
        else if (r.skills.bits)
            data += " v2 " + std::to_string(r.skills.bits);
        return {1, std::move(data)};
    }
    void finish_write() {
        if (!job_.valid())
            return;
        try {
            failed_ = job_.get() != birch::SaveSlotStatus::ok;
            if (!failed_) {
                committed_ = pending_;
                read_ = {birch::SaveSlotStatus::ok, encode(committed_)};
            }
        } catch (...) {
            failed_ = true;
        }
    }

  public:
    explicit RewardsSave(std::filesystem::path path)
        : slot_(std::move(path)), read_(slot_.read(1)) {
        if (read_.status == birch::SaveSlotStatus::missing)
            return;
        if (read_.status == birch::SaveSlotStatus::ok) {
            std::string_view data(read_.snapshot->payload);
            const auto field = [&data](auto &out) {
                const auto *end = data.data() + data.size();
                const auto result = std::from_chars(data.data(), end, out);
                if (result.ec != std::errc{} || (result.ptr != end && *result.ptr != ' '))
                    return false;
                data.remove_prefix(static_cast<std::size_t>(result.ptr - data.data()) +
                                   (result.ptr != end));
                return true;
            };
            const auto extension = [&] {
                if (data.empty()) return true;
                const bool travel = data.starts_with("v3 ");
                if (!travel && !data.starts_with("v2 ")) return false;
                data.remove_prefix(3);
                return field(committed_.skills.bits) &&
                       (!travel || (field(committed_.returnUntil) && field(committed_.matterUntil)));
            };
            if (field(committed_.coins) && field(committed_.unlocks) &&
                field(committed_.feastUntil) && (data.empty() || field(committed_.layout)) &&
                extension() && committed_.valid() &&
                encode(committed_) == read_.snapshot)
                return;
        }
        throw std::runtime_error(
            "Your Birch Brook purse could not be read. The previous save was preserved.");
    }
    [[nodiscard]] Rewards initial(bool legacyHartVictory) const {
        auto rewards = committed_;
        if (legacyHartVictory)
            rewards.unlocks |= Rewards::ice | Rewards::strangeMatter;
        return rewards;
    }
    bool poll(Rewards current) {
        if (!current.valid()) return false;
        if (job_.valid() && job_.wait_for(std::chrono::seconds{0}) == std::future_status::ready)
            finish_write();
        if (!failed_ && !job_.valid() && current != committed_) {
            pending_ = current;
            try {
                job_ = std::async(std::launch::async,
                                  [slot = slot_, before = read_, next = encode(current)] {
                                      return slot.replace(before, next);
                                  });
            } catch (...) {
                failed_ = true;
            }
        }
        return !failed_;
    }
    bool flush(Rewards current) {
        finish_write();
        return current == committed_ || (current.valid() && slot_.replace(read_, encode(current)) ==
                                                                birch::SaveSlotStatus::ok);
    }
};
} // namespace dangerous_cavern
