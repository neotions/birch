#pragma once

#include "knockwater_layout.hpp"
#include "world.hpp"
#include "rogues_den.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <limits>
#include <optional>
#include <string>
#include <string_view>

namespace dangerous_cavern {

// Positions are in metres at the sole, with the live input angles in radians.
// A cave save carries both ends of the trip, even after a cold launch.
struct LastPlace {
    std::uint8_t area{}, checkpoint{};
    birch::Vec3 feet{};
    float yaw{}, pitch{};
    birch::Vec3 returnFeet{};
    float returnYaw{}, returnPitch{};
    bool operator==(const LastPlace &) const = default;
};

inline bool valid_place(const LastPlace &p) {
    const auto pose = [](birch::Vec3 v, float yaw, float pitch, birch::WorldBounds b) {
        const auto in = [](float m, auto lo, auto hi) {
            return m >= static_cast<float>(lo) * birch::kWorldVoxelSize &&
                   m < static_cast<float>(hi) * birch::kWorldVoxelSize;
        };
        return in(v.x, b.min.x, b.max.x) && in(v.y, b.min.y, b.max.y) &&
               in(v.z, b.min.z, b.max.z) && std::isfinite(yaw) && std::abs(pitch) <= 1.58F;
    };
    if (p.area == 1)
        return !p.checkpoint && pose(p.feet, p.yaw, p.pitch, playable_bounds()) &&
               p.returnFeet == birch::Vec3{} && !p.returnYaw && !p.returnPitch;
    return p.area == 2 && p.checkpoint < knockwater::checkpoints.size() &&
           pose(p.feet, p.yaw, p.pitch, knockwater::bounds) &&
           pose(p.returnFeet, p.returnYaw, p.returnPitch, playable_bounds());
}

inline std::string encode_place(const LastPlace &p) {
    std::string text;
    auto append = [&](auto field) {
        char buf[48];
        const auto end = std::to_chars(buf, buf + sizeof(buf), field);
        if (!text.empty())
            text += ' ';
        text.append(buf, end.ptr);
    };
    append(p.area);
    append(p.checkpoint);
    for (float n : {p.feet.x, p.feet.y, p.feet.z, p.yaw, p.pitch, p.returnFeet.x, p.returnFeet.y,
                    p.returnFeet.z, p.returnYaw, p.returnPitch})
        append(n);
    return text;
}

// The private host protocol appends a display name. Consume just the pose.
inline std::optional<LastPlace> take_place(std::string_view &s) {
    auto take = [&](auto &field) {
        if (s.empty())
            return false;
        const auto end = s.find(' ');
        auto word = s.substr(0, end);
        const auto value = std::from_chars(word.data(), word.data() + word.size(), field);
        if (value.ec != std::errc{} || value.ptr != word.data() + word.size())
            return false;
        s.remove_prefix(end == s.npos ? s.size() : end + 1);
        return true;
    };
    LastPlace p;
    if (!take(p.area) || !take(p.checkpoint) || !take(p.feet.x) || !take(p.feet.y) ||
        !take(p.feet.z) || !take(p.yaw) || !take(p.pitch) || !take(p.returnFeet.x) ||
        !take(p.returnFeet.y) || !take(p.returnFeet.z) || !take(p.returnYaw) ||
        !take(p.returnPitch) || !valid_place(p))
        return {};
    return p;
}

inline std::optional<LastPlace> decode_place(std::string_view s) {
    auto result = take_place(s);
    return s.empty() ? result : std::nullopt;
}

inline LastPlace reachable_place(LastPlace p, unsigned openings, bool cleared, bool complete,
                                 bool ownsMatter = false) {
    if (!valid_place(p))
        return {};
    // A saved position is never consent to a duel. Resume on the
    // spectator approach, even when returning from a cave save.
    auto &surface = p.area == 1 ? p.feet : p.returnFeet;
    if (den_combat::inside(surface))
        surface = flume_waypoints().back();
    if (p.area == 1)
        return p;
    using namespace knockwater;
    // Use the nearest segment in 3D. Checkpoint proximity alone confuses
    // stacked galleries, and backtracking can leave a later checkpoint set.
    std::size_t segment{};
    float best = std::numeric_limits<float>::max();
    for (std::size_t i = 0; i + 1 < route.size(); ++i) {
        const auto leg = route[i + 1] - route[i];
        const auto t = std::clamp(dot(p.feet - route[i], leg) / lengthSquared(leg), 0.F, 1.F);
        const auto d = lengthSquared(p.feet - (route[i] + leg * t));
        if (d < best) {
            best = d;
            segment = i;
        }
    }
    // The four crossings intersect the route mid-segment. The arena
    // requires a completed hunt. The Upfall also has a direct return door.
    const bool arena = p.feet.x > 370.F && p.feet.y < 48.F && p.feet.z < 261.F;
    const bool upfall = arena && p.feet.x >= 436.F;
    const std::array past{
        segment > 12 || (segment == 12 && p.feet.x >= 338.F),
        segment > 27 ||
            (segment == 27 && p.feet.z >= static_cast<float>(spanStart.z) * birch::kWorldVoxelSize),
        segment > 36 || (segment == 36 && p.feet.x <= 135.F),
        segment > 46 || (segment == 46 && p.feet.x >= 256.F)};
    std::uint8_t last = 1;
    bool blocked = arena && !complete;
    for (std::size_t i = 0; i < past.size(); ++i) {
        if (!(openings & (1U << i))) {
            blocked |= past[i];
            break;
        }
        ++last;
    }
    p.checkpoint = std::min(p.checkpoint, last);
    // Finishing a hunt opens the gate from the Upfall side as well,
    // including when a solo character resumes with the other gates reset.
    if (upfall || (arena && complete && cleared))
        blocked = !cleared && !(upfall && ownsMatter);
    if (blocked) {
        auto nearest =
            std::ranges::min_element(checkpoints.begin(), checkpoints.begin() + last + 1, {},
                                     [&](auto v) { return lengthSquared(p.feet - v); });
        // Whalefall lies directly above the arena but has no path down
        // to it. With all four crossings open the short way back into
        // the fight is the overlook on the Tarn approach.
        if (arena && last == checkpoints.size() - 1)
            nearest = checkpoints.end() - 1;
        p.feet = *nearest;
        p.checkpoint = static_cast<std::uint8_t>(nearest - checkpoints.begin());
        p.yaw = spawnYaw;
        p.pitch = 0.F;
    }
    return p;
}
} // namespace dangerous_cavern
