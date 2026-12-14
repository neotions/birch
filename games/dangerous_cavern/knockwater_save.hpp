#pragma once

#include "birch/save_slot.hpp"

#include <chrono>
#include <future>
#include <stdexcept>

namespace dangerous_cavern::knockwater {
// The three permanent benefits are one monotonic fact. Neither the mutable
// world nor individual copies of the wand are serialized in this record.
class ExpeditionSave {
  public:
    explicit ExpeditionSave(std::filesystem::path file) : slot_(std::move(file)) {
        const auto read = slot_.read(version);
        if (read.status == birch::SaveSlotStatus::missing)
            return;
        if (read.status != birch::SaveSlotStatus::ok || read.snapshot != victory())
            throw std::runtime_error(
                "Knockwater Cave progress could not be read. Your save was not changed.");
        saved_ = true;
    }
    [[nodiscard]] bool saved() const noexcept {
        return saved_;
    }

    // Launch exactly once on victory. Never block a simulation tick on storage.
    bool poll(bool cleared) {
        if (saved_ || !cleared)
            return true;
        if (!started_) {
            started_ = true;
            try {
                job_ = std::async(std::launch::async, write, slot_);
            } catch (const std::exception &) {
                return false;
            }
        }
        if (job_.valid() && job_.wait_for(std::chrono::seconds{0}) == std::future_status::ready)
            saved_ = job_.get();
        return saved_;
    }
    bool finish(bool cleared) {
        if (!cleared || saved_)
            return true;
        if (job_.valid())
            saved_ = job_.get();
        if (!saved_)
            saved_ = write(slot_);
        return saved_;
    }

  private:
    static constexpr std::uint32_t version = 1;
    static birch::SaveSnapshot victory() {
        return {version, "knockwater:hart-defeated"};
    }
    static bool write(const birch::SaveSlot &slot) noexcept {
        try {
            const auto result = slot.replace({birch::SaveSlotStatus::missing}, victory());
            if (result == birch::SaveSlotStatus::ok)
                return true;
            const auto current = slot.read(version);
            return current.status == birch::SaveSlotStatus::ok && current.snapshot == victory();
        } catch (...) {
            return false;
        }
    }
    birch::SaveSlot slot_;
    std::future<bool> job_;
    bool saved_{}, started_{};
};
} // namespace dangerous_cavern::knockwater
