#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>

namespace dangerous_cavern::dimension {

// One immutable cross-section per voxel row. Both banks meet on level shelves,
// so either branch can be followed back without a jump or a one-way drop.
struct Passage {
    static constexpr int start = 206, span = 88, count = 3, roomLength = 64;
    static constexpr int stride = span + roomLength, end = start + stride * count;
    enum class Kind { pool, grove, spires };
    struct Room {
        Kind kind;
        int x, z;
        static constexpr int half = roomLength / 2;

        // Stay on dry ground around the central landmark. Both walks meet
        // the axis again inside the narrow mouths at either end.
        int detour(int dz) const {
            return std::clamp(half - 6 - std::abs(dz), 0,
                              kind == Kind::pool ? 17 : kind == Kind::spires ? 12 : 0);
        }
    };
    std::array<Room, count> rooms{};
    struct Track {
        int x, y, width;
    };
    struct Row {
        Track low, high;
        bool split;
        int cavern;
    };
    std::array<Row, end - start + 1> rows{};
    std::uint32_t seed;

    explicit Passage(std::uint32_t key) : seed(key) {
        // Fixed integer stream, consumed only here, independent of column load order.
        auto state = key;
        auto pick = [&](int n) {
            state += 0x9e3779b9U;
            auto v = state;
            v = (v ^ (v >> 16)) * 0x7feb352dU;
            v = (v ^ (v >> 15)) * 0x846ca68bU;
            return int((v ^ (v >> 16)) % unsigned(n));
        };
        const int single = pick(count);
        int from = 127;
        for (int i = 0; i < count; ++i) {
            const bool split = single != i;
            const int to = 107 + pick(41);
            const int side = pick(2) ? 1 : -1;
            const int bend = 21 + pick(15), other = 21 + pick(13);
            const int rise = 7 + pick(7), width = 6 + pick(5);
            for (int t = 0; t <= span; ++t) {
                const int axis = (from * (span - t) + to * t + span / 2) / span;
                const int u = std::min(t, span - t);
                const int shelf = std::max(0, 16 - u);
                const auto curve = [t](int distance) {
                    return (4 * t * (span - t) * distance + span * span / 2) / (span * span);
                };
                const int climb = std::clamp((u - 18) / 2, 0, rise);
                const Track low{axis + side * curve(bend), 24 + (split ? 0 : climb), width + shelf};
                const Track high{axis - side * curve(other), 24 + climb, 6 + shelf};
                rows[i * stride + t] = {low, split ? high : low, split, i};
            }
            from = to;
        }
        // Shuffle after the bends so a given seed retains its original paths.
        std::array order{Kind::pool, Kind::grove, Kind::spires};
        for (int i = count - 1; i > 0; --i)
            std::swap(order[i], order[pick(i + 1)]);
        for (int i = 0; i < count; ++i) {
            const int entry = i * stride + span;
            const Room room{order[i], rows[entry].low.x, start + entry + Room::half};
            rooms[i] = room;
            for (int t = 0; t < roomLength; ++t) {
                const int d = room.detour(t - Room::half);
                rows[entry + t] = {{room.x - d, 24, 5}, {room.x + d, 24, 5}, d > 0, i};
            }
        }
        rows.back() = rows[rows.size() - 2];
    }

    const Room *room_at(int z) const {
        if (z < start || z > end) return nullptr;
        const auto &room = rooms[at(z).cavern];
        return z >= room.z - Room::half ? &room : nullptr;
    }

    const Row &at(int z) const {
        return rows[std::clamp(z, start, end) - start];
    }
};
} // namespace dangerous_cavern::dimension
