#include "birch/chunk_streamer.hpp"

#include <cstdlib>
#include <limits>
#include <tuple>

namespace birch {

ChunkStreamer::ChunkStreamer(WorldBounds bounds, StreamRadii radii) : radii_(radii) {
    // Match World's supported domain and cap the policy window before allocating.
    if (bounds.min.x >= bounds.max.x || bounds.min.z >= bounds.max.z || bounds.min.x < -1048576 ||
        bounds.min.z < -1048576 || bounds.max.x > 1048576 || bounds.max.z > 1048576 ||
        radii.ready < 0 || radii.ready > radii.prefetch || radii.prefetch > radii.retain ||
        radii.retain > 16)
        throw std::invalid_argument("invalid chunk stream bounds or radii");
    min_ = columnOf(bounds.min);
    max_ = columnOf({bounds.max.x - 1, 0, bounds.max.z - 1});
    const auto side = static_cast<std::size_t>(2 * radii.retain + 1);
    entries_.reserve(side * side);
}

bool ChunkStreamer::valid(ColumnCoord c) const {
    return c.x >= min_.x && c.x <= max_.x && c.z >= min_.z && c.z <= max_.z;
}

std::int64_t ChunkStreamer::distance(ColumnCoord c) const {
    return std::max(std::abs(c.x - observer_->x), std::abs(c.z - observer_->z));
}

const ChunkStreamer::Entry *ChunkStreamer::find(ColumnCoord c) const {
    const auto it = std::find_if(entries_.begin(), entries_.end(),
                                 [c](const Entry &entry) { return entry.column == c; });
    return it == entries_.end() ? nullptr : &*it;
}

std::vector<ColumnCoord> ChunkStreamer::moveObserver(CellCoord cell) {
    const ColumnCoord next = columnOf(cell);
    if (!valid(next))
        throw std::out_of_range("chunk observer is outside world columns");
    if (observer_ == next)
        return {};
    observer_ = next;
    std::vector<ColumnCoord> retired;
    retired.reserve(entries_.size());
    std::erase_if(entries_, [&](const Entry &entry) {
        // Keep resident columns and work already in progress through the
        // retention ring. Drop requests that have never been dispatched.
        const auto d = distance(entry.column);
        if (entry.resident && d > radii_.retain)
            retired.push_back(entry.column);
        return d > ((entry.resident || entry.ticket != 0) ? radii_.retain : radii_.prefetch);
    });
    for (auto z = next.z - radii_.prefetch; z <= next.z + radii_.prefetch; ++z)
        for (auto x = next.x - radii_.prefetch; x <= next.x + radii_.prefetch; ++x) {
            const ColumnCoord wanted{x, z};
            if (valid(wanted) && !find(wanted))
                entries_.push_back({wanted});
        }
    std::sort(retired.begin(), retired.end());
    return retired;
}

std::uint64_t ChunkStreamer::reserveTicket() {
    if (nextTicket_ == std::numeric_limits<std::uint64_t>::max())
        throw std::overflow_error("chunk ticket space exhausted");
    return nextTicket_++;
}

std::optional<ChunkRequest> ChunkStreamer::takeRequest(std::span<const ColumnCoord> held) {
    Entry *best = nullptr;
    const auto order = [&](const Entry &e) {
        const auto dx = e.column.x - observer_->x, dz = e.column.z - observer_->z;
        return std::tuple{distance(e.column) > radii_.ready, dx * dx + dz * dz, e.column};
    };
    for (auto &e : entries_)
        if (!e.resident && e.ticket == 0 && !std::binary_search(held.begin(), held.end(), e.column) &&
            (!best || order(e) < order(*best)))
            best = &e;
    if (!best)
        return std::nullopt;
    best->ticket = reserveTicket();
    return ChunkRequest{best->column, best->ticket};
}

bool ChunkStreamer::accepts(ChunkRequest request) const {
    const auto *e = find(request.column);
    return e && !e->resident && request.ticket != 0 && e->ticket == request.ticket;
}

bool ChunkStreamer::markResident(ChunkRequest request) {
    if (!accepts(request))
        return false;
    for (auto &e : entries_)
        if (e.column == request.column) {
            e.resident = true;
            return true;
        }
    return false;
}

void ChunkStreamer::abandon(ChunkRequest request) {
    if (!accepts(request))
        return;
    if (distance(request.column) > radii_.prefetch) {
        std::erase_if(entries_, [&](const Entry &e) { return e.column == request.column; });
        return;
    }
    for (auto &e : entries_)
        if (e.column == request.column)
            e.ticket = 0;
}

bool ChunkStreamer::resident(ColumnCoord column) const {
    const auto *e = find(column);
    return e && e->resident;
}

std::size_t ChunkStreamer::pendingCount() const {
    return static_cast<std::size_t>(std::count_if(entries_.begin(), entries_.end(),
                                                  [](const Entry &e) { return !e.resident; }));
}

} // namespace birch
