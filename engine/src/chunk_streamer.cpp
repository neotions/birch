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

const ChunkStreamer::Entry *ChunkStreamer::find(ColumnCoord c) const {
    const auto it = std::find_if(entries_.begin(), entries_.end(),
                                 [c](const Entry &entry) { return entry.column == c; });
    return it == entries_.end() ? nullptr : &*it;
}

std::optional<ColumnWindow> ChunkStreamer::prefetch_window() const noexcept {
    if (!observer_) return std::nullopt;
    const auto r = radii_.prefetch;
    return ColumnWindow{
        {std::max(min_.x, observer_->x - r), std::max(min_.z, observer_->z - r)},
        {std::min(max_.x, observer_->x + r) + 1, std::min(max_.z, observer_->z + r) + 1}};
}

std::vector<ColumnCoord> ChunkStreamer::moveObserver(CellCoord cell, std::span<const ColumnCoord> additional) {
    const ColumnCoord next = columnOf(cell);
    if (!valid(next))
        throw std::out_of_range("chunk observer is outside world columns");
    if (additional.size() > maxAdditionalObservers || std::ranges::any_of(additional, [&](auto c){return !valid(c);}))
        throw std::invalid_argument("invalid additional stream observers");
    if (observer_ == next && std::ranges::equal(additional,additional_)) return {};
    observer_ = next;
    additional_.assign(additional.begin(),additional.end());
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
    const auto window = *prefetch_window();
    for (auto z = window.min.z; z < window.max.z; ++z)
        for (auto x = window.min.x; x < window.max.x; ++x) {
            const ColumnCoord wanted{x, z};
            if (!find(wanted))
                entries_.push_back({wanted});
        }
    for (const auto o : additional_) {
        const auto r = radii_.prefetch;
        for (auto z = std::max(min_.z,o.z-r); z <= std::min(max_.z,o.z+r); ++z)
            for (auto x = std::max(min_.x,o.x-r); x <= std::min(max_.x,o.x+r); ++x)
                if (!find({x,z})) entries_.push_back({{x,z}});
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
        return std::tuple{distance(e.column) > radii_.ready, squared_distance(e.column), e.column};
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

bool ChunkStreamer::defer_optional(ColumnCoord column, int protectedRadius) {
    if (!observer_ || distance(column) <= std::max(radii_.ready, protectedRadius))
        return false;
    return std::erase_if(entries_, [column](const Entry &entry) {
        return entry.column == column;
    }) != 0;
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
