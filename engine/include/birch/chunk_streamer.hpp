#pragma once

#include "birch/world.hpp"
#include <map>
#include <set>
#include <tuple>

namespace birch {

struct ColumnCoord {
    std::int64_t x{}, z{};
    friend constexpr auto operator<=>(ColumnCoord, ColumnCoord) = default;
};

inline constexpr int kColumnWidth = 2 * kChunkSize;

constexpr ColumnCoord columnOf(CellCoord cell) {
    return {floorDiv(cell.x, kColumnWidth), floorDiv(cell.z, kColumnWidth)};
}

struct ColumnWindow {
    // Half-open column coordinates. This is demand, not guaranteed residency.
    ColumnCoord min, max;
};

struct StreamRadii {
    int ready = 2, prefetch = 4, retain = 5;
    // Horizontal demand granularity. Packs, tickets, edits and colliders still use kColumnWidth.
    int regionCells = kColumnWidth;
    static constexpr int maxRetain = 72;
    [[nodiscard]] int padding() const noexcept { return regionCells / kColumnWidth - 1; }
};

struct ChunkRequest {
    ColumnCoord column;
    std::uint64_t ticket{};
    friend constexpr bool operator==(ChunkRequest, ChunkRequest) = default;
};

// Single-owner residency policy. The caller owns an executor and any resources;
// this class is usable in a deterministic replay without threads, SDL or Jolt.
class ChunkStreamer {
  public:
    explicit ChunkStreamer(WorldBounds bounds, StreamRadii radii = {});
    static constexpr std::size_t maxAdditionalObservers = 10;
    [[nodiscard]] std::vector<ColumnCoord> moveObserver(CellCoord cell,
        std::span<const ColumnCoord> additional = {}, int warmupRadius = 0);
    [[nodiscard]] std::int64_t distance(ColumnCoord column) const;
    [[nodiscard]] std::int64_t squared_distance(ColumnCoord column) const;
    [[nodiscard]] std::optional<ChunkRequest> takeRequest(std::span<const ColumnCoord> held = {});
    // Initial-load and replacement generations share one local ticket space.
    [[nodiscard]] std::uint64_t reserveTicket();
    [[nodiscard]] bool accepts(ChunkRequest request) const;
    [[nodiscard]] bool markResident(ChunkRequest request);
    void abandon(ChunkRequest request);
    // Under memory pressure omit an outer-ring entry until demand changes.
    // The runtime owns retirement of any corresponding visual and collider.
    [[nodiscard]] bool defer_optional(ColumnCoord column, int protectedRadius);
    [[nodiscard]] bool resident(ColumnCoord column) const;
    [[nodiscard]] std::size_t pendingCount() const;
    [[nodiscard]] std::optional<ColumnWindow> prefetch_window() const noexcept;

  private:
    struct Entry {
        std::uint64_t ticket{}; // Zero means queued, not submitted.
        bool resident{};
    };
    [[nodiscard]] bool valid(ColumnCoord column) const;
    [[nodiscard]] ColumnWindow window(ColumnCoord observer, int radius) const noexcept;
    [[nodiscard]] bool wanted(ColumnCoord key, int radius) const noexcept;
    using Priority = std::tuple<bool, std::int64_t, ColumnCoord>;
    [[nodiscard]] Priority priority(ColumnCoord key) const;

    ColumnCoord min_, max_;
    StreamRadii radii_;
    std::optional<ColumnCoord> observer_;
    std::vector<ColumnCoord> additional_;
    std::map<ColumnCoord, Entry> entries_;
    std::set<Priority> queued_;
    std::uint64_t nextTicket_ = 1;
};

} // namespace birch
