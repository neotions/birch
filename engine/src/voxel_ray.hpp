#pragma once

#include "birch/world.hpp"

#include <limits>

namespace birch::detail {

// Storage and occlusion policy stay with the caller. Both queries traverse
// identical half-open cells and stop at the first nonresident sample.
template <class Read, class Blocks>
RayQuery ray_cells(Vec3 origin, Vec3 direction, float maxDistance, float voxelSize,
                   CellCoord initial, Read read, Blocks blocks) noexcept {
    if (!finite(origin) || !finite(direction) || !std::isfinite(maxDistance) || maxDistance < 0 ||
        maxDistance > 8192.0F)
        return {QueryStatus::invalid, {}};
    const Vec3 dir = normalized(direction);
    if (lengthSquared(dir) < 0.5F)
        return {QueryStatus::invalid, {}};
    // Work is bounded independently of voxel size or a near-zero component.
    if (static_cast<double>(maxDistance) / voxelSize > 32768.0)
        return {QueryStatus::invalid, {}};
    CellCoord cell = initial;
    const double o[3] = {origin.x, origin.y, origin.z};
    const double d[3] = {dir.x, dir.y, dir.z};
    std::int64_t coordinates[3] = {cell.x, cell.y, cell.z};
    int step[3]{};
    double next[3]{}, delta[3]{};
    for (int a = 0; a < 3; ++a) {
        if (d[a] == 0) {
            next[a] = delta[a] = std::numeric_limits<double>::infinity();
            continue;
        }
        step[a] = d[a] > 0 ? 1 : -1;
        const double boundary =
            static_cast<double>(coordinates[a] + (step[a] > 0 ? 1 : 0)) * voxelSize;
        next[a] = std::max(0.0, (boundary - o[a]) / d[a]);
        delta[a] = static_cast<double>(voxelSize) / std::abs(d[a]);
    }
    double distance = 0;
    Vec3 normal{};
    // DDA uses half-open cells; simultaneous face crossings advance all tied axes.
    for (std::size_t iteration = 0; iteration < 100000; ++iteration) {
        const auto sample = read(cell);
        if (sample.status != CellStatus::resident)
            return {QueryStatus::missingWorld, {}, static_cast<float>(distance), sample.status == CellStatus::outsideWorld};
        if (blocks(sample.material)) {
            const float t = static_cast<float>(distance);
            return {QueryStatus::complete,
                    RayHit{cell, origin + dir * t, normal, t, sample.material}};
        }
        const double t = std::min({next[0], next[1], next[2]});
        if (t > maxDistance)
            return {};
        normal = {};
        bool first = true;
        for (int a = 0; a < 3; ++a)
            if (next[a] <= t + 1.0e-10) {
                coordinates[a] += step[a];
                next[a] += delta[a];
                if (first) {
                    if (a == 0)
                        normal.x = static_cast<float>(-step[a]);
                    if (a == 1)
                        normal.y = static_cast<float>(-step[a]);
                    if (a == 2)
                        normal.z = static_cast<float>(-step[a]);
                    first = false;
                }
            }
        cell = {coordinates[0], coordinates[1], coordinates[2]};
        distance = t;
    }
    return {QueryStatus::invalid, {}};
}

} // namespace birch::detail
