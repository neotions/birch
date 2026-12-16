#include "birch/chunk_streamer.hpp"

#include <algorithm>
#include <cstdlib>
#include <limits>
#include <tuple>

namespace birch {

ChunkStreamer::ChunkStreamer(WorldBounds bounds, StreamRadii radii) : radii_(radii) {
    // Match World's supported domain and cap the policy window before allocating.
    if (bounds.min.x >= bounds.max.x || bounds.min.z >= bounds.max.z || bounds.min.x < -1048576 ||
        bounds.min.z < -1048576 || bounds.max.x > 1048576 || bounds.max.z > 1048576 ||
        radii.ready < 0 || radii.ready > radii.prefetch || radii.prefetch > radii.retain ||
        radii.retain > StreamRadii::maxRetain ||
        (radii.regionCells != 64 && radii.regionCells != 128 && radii.regionCells != 256))
        throw std::invalid_argument("invalid chunk stream bounds or radii");
    min_ = columnOf(bounds.min);
    max_ = columnOf({bounds.max.x - 1, 0, bounds.max.z - 1});
}

bool ChunkStreamer::valid(ColumnCoord c) const {
    return c.x >= min_.x && c.x <= max_.x && c.z >= min_.z && c.z <= max_.z;
}

std::int64_t ChunkStreamer::distance(ColumnCoord c) const {
    auto metric = [&](ColumnCoord o) { return std::max(std::abs(c.x-o.x),std::abs(c.z-o.z)); };
    auto d = metric(observer_.value());
    for (auto o : additional_) d = std::min(d,metric(o));
    return d;
}

std::int64_t ChunkStreamer::squared_distance(ColumnCoord c) const {
    auto metric = [&](ColumnCoord o) { auto x=c.x-o.x, z=c.z-o.z; return x*x+z*z; };
    auto d = metric(observer_.value());
    for (auto o : additional_) d = std::min(d,metric(o));
    return d;
}

ColumnWindow ChunkStreamer::window(ColumnCoord origin, int radius) const noexcept {
    // Move the window on region crossings. Keep at least radius columns of
    // coverage from every position in the region, including negative coords.
    const auto n = radii_.regionCells / kColumnWidth;
    const auto x = floorDiv(origin.x, n) * n, z = floorDiv(origin.z, n) * n;
    return {{std::max(min_.x, x - radius), std::max(min_.z, z - radius)},
            {std::min(max_.x + 1, x + n + radius), std::min(max_.z + 1, z + n + radius)}};
}

bool ChunkStreamer::wanted(ColumnCoord key, int radius) const noexcept {
    const auto contains = [&](ColumnCoord origin) {
        const auto area = window(origin, radius);
        return key.x >= area.min.x && key.z >= area.min.z && key.x < area.max.x && key.z < area.max.z;
    };
    return contains(*observer_) || std::ranges::any_of(additional_, contains);
}

std::optional<ColumnWindow> ChunkStreamer::prefetch_window() const noexcept {
    if (!observer_) return std::nullopt;
    return window(*observer_, radii_.prefetch);
}

ChunkStreamer::Priority ChunkStreamer::priority(ColumnCoord key) const {
    return {distance(key) > radii_.ready, squared_distance(key), key};
}

std::vector<ColumnCoord> ChunkStreamer::moveObserver(CellCoord cell, std::span<const ColumnCoord> additional,
                                                      int warmupRadius) {
    const ColumnCoord next = columnOf(cell);
    if (!valid(next))
        throw std::out_of_range("chunk observer is outside world columns");
    if (additional.size() > maxAdditionalObservers || std::ranges::any_of(additional, [&](auto c){return !valid(c);}))
        throw std::invalid_argument("invalid additional stream observers");
    if (observer_ == next && std::ranges::equal(additional,additional_)) return {};
    // Even inside a region the mandatory 3x3 (or configured ready ring)
    // follows the observer immediately. Re-rank only outstanding demand.
    const auto n = radii_.regionCells / kColumnWidth;
    const auto sameRegion = [n](ColumnCoord a, ColumnCoord b) {
        return floorDiv(a.x, n) == floorDiv(b.x, n) && floorDiv(a.z, n) == floorDiv(b.z, n);
    };
    const bool unchanged = observer_ && sameRegion(next, *observer_) &&
                           std::ranges::equal(additional, additional_, sameRegion);
    observer_ = next;
    additional_.assign(additional.begin(), additional.end());
    std::vector<ColumnCoord> retired;
    queued_.clear();
    if (!unchanged) {
        std::erase_if(entries_, [&](const auto &pair) {
            const auto &[key, entry] = pair;
            if (wanted(key, entry.resident || entry.ticket ? radii_.retain : radii_.prefetch))
                return false;
            if (entry.resident) retired.push_back(key);
            return true;
        });
        const auto demand = [&](ColumnCoord origin) {
            const auto area = window(origin, radii_.prefetch);
            for (auto z = area.min.z; z < area.max.z; ++z)
                for (auto x = area.min.x; x < area.max.x; ++x)
                    entries_.try_emplace(ColumnCoord{x, z});
        };
        demand(next);
        for (auto o : additional_) demand(o);
    } else {
        // Pressure can drop an optional column. Restore collision and visual
        // warmup on relocation so ready_around cannot wait on missing demand.
        const auto restore = [&](ColumnCoord o) {
            const auto r = std::clamp(warmupRadius, radii_.ready, radii_.prefetch);
            for (auto z = o.z - r; z <= o.z + r; ++z)
                for (auto x = o.x - r; x <= o.x + r; ++x)
                    if (valid({x, z})) entries_.try_emplace(ColumnCoord{x, z});
        };
        restore(next);
        for (auto o : additional_) restore(o);
    }
    for (const auto &[key, entry] : entries_)
        if (!entry.resident && !entry.ticket) queued_.insert(priority(key));
    return retired;
}

std::uint64_t ChunkStreamer::reserveTicket() {
    if (nextTicket_ == std::numeric_limits<std::uint64_t>::max())
        throw std::overflow_error("chunk ticket space exhausted");
    return nextTicket_++;
}

std::optional<ChunkRequest> ChunkStreamer::takeRequest(std::span<const ColumnCoord> held) {
    for (auto it = queued_.begin(); it != queued_.end(); ++it) {
        const auto key = std::get<2>(*it);
        if (std::binary_search(held.begin(), held.end(), key)) continue;
        auto &entry = entries_.at(key);
        entry.ticket = reserveTicket();
        queued_.erase(it);
        return ChunkRequest{key, entry.ticket};
    }
    return std::nullopt;
}

bool ChunkStreamer::accepts(ChunkRequest request) const {
    const auto it = entries_.find(request.column);
    return it != entries_.end() && !it->second.resident && request.ticket &&
           it->second.ticket == request.ticket;
}

bool ChunkStreamer::markResident(ChunkRequest request) {
    if (!accepts(request)) return false;
    entries_.at(request.column).resident = true;
    return true;
}

void ChunkStreamer::abandon(ChunkRequest request) {
    if (!accepts(request)) return;
    if (!wanted(request.column, radii_.prefetch)) {
        entries_.erase(request.column);
        return;
    }
    entries_.at(request.column).ticket = 0;
    queued_.insert(priority(request.column));
}

bool ChunkStreamer::defer_optional(ColumnCoord column, int protectedRadius) {
    if (!observer_ || distance(column) <= std::max(radii_.ready, protectedRadius)) return false;
    queued_.erase(priority(column));
    return entries_.erase(column) != 0;
}

bool ChunkStreamer::resident(ColumnCoord column) const {
    const auto it = entries_.find(column);
    return it != entries_.end() && it->second.resident;
}

std::size_t ChunkStreamer::pendingCount() const {
    return static_cast<std::size_t>(std::count_if(entries_.begin(), entries_.end(),
                                                  [](const auto &item) { return !item.second.resident; }));
}

} // namespace birch
