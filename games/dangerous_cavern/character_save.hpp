#pragma once

#include "launch.hpp"
#include "birch/save_slot.hpp"

#include <charconv>
#include <cmath>
#include <limits>
#include <utility>

namespace dangerous_cavern {

// The slot has no knowledge of XP or levels. This adapter defines the game's
// v1 character payload: a locale-independent, round-trippable float.
class CharacterSave {
  public:
    explicit CharacterSave(std::filesystem::path file)
        : slot_(std::move(file)), last_(slot_.read(schemaVersion)) {
        if (last_.status != birch::SaveSlotStatus::ok)
            return;
        const auto &payload = last_.snapshot->payload;
        const auto result = std::from_chars(payload.data(), payload.data() + payload.size(), initialXp_);
        if (result.ec != std::errc{} || result.ptr != payload.data() + payload.size() || !valid(initialXp_)) {
            initialXp_ = 0.F;
            last_ = {birch::SaveSlotStatus::corrupt};
        }
    }

    [[nodiscard]] birch::SaveSlotStatus status() const noexcept { return last_.status; }

    [[nodiscard]] birch::AttributeRange experience() const noexcept {
        return {experienceRange.minimum, experienceRange.maximum, initialXp_};
    }

    [[nodiscard]] birch::SaveSlotStatus save(float experience) {
        using birch::SaveSlotStatus;
        if (last_.status != SaveSlotStatus::missing && last_.status != SaveSlotStatus::ok)
            return last_.status;
        if (!valid(experience))
            return SaveSlotStatus::corrupt;
        if (last_.status == SaveSlotStatus::ok && initialXp_ == experience)
            return SaveSlotStatus::ok;
        char bytes[64]{};
        const auto encoded = std::to_chars(bytes, bytes + sizeof(bytes), experience,
                                           std::chars_format::general, std::numeric_limits<float>::max_digits10);
        if (encoded.ec != std::errc{})
            return SaveSlotStatus::io_error;
        birch::SaveSnapshot next{schemaVersion, std::string(bytes, encoded.ptr)};
        const auto status = slot_.replace(last_, next);
        if (status == SaveSlotStatus::ok) {
            last_ = {status, std::move(next)};
            initialXp_ = experience;
        }
        return status;
    }

    static constexpr std::uint32_t schemaVersion = 1;

  private:
    static bool valid(float xp) noexcept {
        return std::isfinite(xp) && xp >= experienceRange.minimum && xp <= experienceRange.maximum;
    }
    birch::SaveSlot slot_;
    birch::SaveSlotRead last_;
    float initialXp_{};
};

} // namespace dangerous_cavern
