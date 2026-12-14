#pragma once

#include "last_place.hpp"
#include "birch/save_slot.hpp"

#include <utility>

namespace dangerous_cavern {

// This slot is independent of XP. A character can walk home without earning a
// single point. Keep both ends of the trip in one compare-and-swap snapshot.
class SoloPlaceSave {
    static constexpr std::uint32_t version = 1;
    birch::SaveSlot slot_;
    birch::SaveSlotRead read_;
    LastPlace place_{};
    bool observed_{};

  public:
    explicit SoloPlaceSave(std::filesystem::path file)
        : slot_(std::move(file)), read_(slot_.read(version)) {
        if (read_.status == birch::SaveSlotStatus::ok) {
            if (const auto decoded = decode_place(read_.snapshot->payload))
                place_ = *decoded;
            else
                read_.status = birch::SaveSlotStatus::corrupt;
        }
    }

    [[nodiscard]] bool readable() const noexcept {
        return read_.status == birch::SaveSlotStatus::missing || read_.status == birch::SaveSlotStatus::ok;
    }
    [[nodiscard]] const LastPlace &place() const noexcept { return place_; }

    void observe_brook(birch::Vec3 feet, float yaw, float pitch) {
        const LastPlace next{1, 0, feet, yaw, pitch};
        if (valid_place(next)) {
            observed_ = true;
            place_ = next;
        }
    }

    void observe_cave(birch::Vec3 feet, float yaw, float pitch, std::uint8_t checkpoint) {
        if (!place_.area)
            return;
        LastPlace next{2, checkpoint, feet, yaw, pitch};
        const bool entering = place_.area == 1;
        next.returnFeet = entering ? place_.feet : place_.returnFeet;
        next.returnYaw = entering ? place_.yaw : place_.returnYaw;
        next.returnPitch = entering ? place_.pitch : place_.returnPitch;
        if (valid_place(next)) {
            observed_ = true;
            place_ = next;
        }
    }

    [[nodiscard]] bool finish() const {
        if (!observed_)
            return true;
        if (!readable())
            return false;
        const birch::SaveSnapshot next{version, encode_place(place_)};
        return read_.snapshot == next || slot_.replace(read_, next) == birch::SaveSlotStatus::ok;
    }
};
} // namespace dangerous_cavern
