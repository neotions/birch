#include "birch/distant_terrain.hpp"

#include <algorithm>
#include <array>
#include <tuple>

namespace birch {
namespace {
constexpr auto patchCells = kDistantPatchSide * kColumnWidth;
constexpr auto samples = patchCells / kDistantSampleStep + 1;
constexpr float patchMetres = patchCells * kWorldVoxelSize;
constexpr std::size_t maxPatches = 625; // 2,048 m radius at 170.67 m per patch.
constexpr int uploadsPerFrame = 1, retirementsPerFrame = 8;
static_assert(kColumnWidth % kDistantSampleStep == 0);
static_assert(kWorldSceneExtent % patchCells == 0 && kXtremeBounds.max.x % patchCells == 0);

ColumnCoord patch_origin(ColumnCoord c) {
    return {floorDiv(c.x, kDistantPatchSide) * kDistantPatchSide,
            floorDiv(c.z, kDistantPatchSide) * kDistantPatchSide};
}

ColumnCoord patch_at(float x, float z) {
    return {static_cast<std::int64_t>(std::floor(x / patchMetres)) * kDistantPatchSide,
            static_cast<std::int64_t>(std::floor(z / patchMetres)) * kDistantPatchSide};
}

struct SurfaceVertex {
    Vec3 position;
    Color color;
};

void upload_patch(DistantTerrainSink &sink, const WorldDefinition &world, ColumnCoord key) {
    std::array<SurfaceVertex, samples * samples> grid{};
    const auto x0 = key.x * kColumnWidth, z0 = key.z * kColumnWidth;
    const auto max = world.bounds().max;
    float low = static_cast<float>(max.y) * kWorldVoxelSize, high = 0;
    for (int z = 0; z < samples; ++z) {
        for (int x = 0; x < samples; ++x) {
            const auto wx = x0 + x * kDistantSampleStep, wz = z0 + z * kDistantSampleStep;
            // Boundary vertices stay on the lattice; sample the last valid cell.
            const auto surface = world.distant_surface(std::min(wx, max.x - 1),
                                                       std::min(wz, max.z - 1));
            const float height = static_cast<float>(surface.height) * kWorldVoxelSize;
            low = std::min(low, height);
            high = std::max(high, height);
            grid[static_cast<std::size_t>(x + z * samples)] = {
                {static_cast<float>(wx) * kWorldVoxelSize, height,
                 static_cast<float>(wz) * kWorldVoxelSize},
                surface.color};
        }
    }
    const auto at = [&](int x, int z) { return grid[static_cast<std::size_t>(x + z * samples)]; };
    std::array<DrawVertex, kDistantPatchSide * kDistantPatchSide * kDistantColumnVertices> vertices{};
    std::size_t written = 0;
    auto triangle = [&](SurfaceVertex a, SurfaceVertex b, SurfaceVertex c) {
        const auto normal = normalized(cross(b.position - a.position, c.position - a.position));
        for (const auto &v : {a, b, c})
            vertices[written++] = {v.position, normal, v.color};
    };
    constexpr int perColumn = kColumnWidth / kDistantSampleStep;
    for (int cz = 0; cz < kDistantPatchSide; ++cz)
        for (int cx = 0; cx < kDistantPatchSide; ++cx)
            for (int dz = 0; dz < perColumn; ++dz)
                for (int dx = 0; dx < perColumn; ++dx) {
                    const int x = cx * perColumn + dx, z = cz * perColumn + dz;
                    const auto a = at(x, z), b = at(x, z + 1), c = at(x + 1, z);
                    const auto d = at(x + 1, z + 1);
                    triangle(a, b, c);
                    triangle(c, b, d);
                }
    sink.upload_distant(key, std::span<const DrawVertex>{vertices.data(), written},
                        {{static_cast<float>(x0) * kWorldVoxelSize, low,
                          static_cast<float>(z0) * kWorldVoxelSize},
                         {static_cast<float>(x0 + patchCells) * kWorldVoxelSize, high,
                          static_cast<float>(z0 + patchCells) * kWorldVoxelSize}});
}
} // namespace

void DistantTerrain::update(const WorldDefinition &world, Vec3 eye, int distanceMetres) {
    const float range = static_cast<float>(std::clamp(distanceMetres, 24, 2048));
    auto lo = patch_at(eye.x - range, eye.z - range);
    auto hi = patch_at(eye.x + range, eye.z + range);
    const auto max = world.bounds().max;
    const auto last = patch_origin(columnOf({max.x - 1, 0, max.z - 1}));
    lo.x = std::clamp(lo.x, std::int64_t{0}, last.x);
    lo.z = std::clamp(lo.z, std::int64_t{0}, last.z);
    hi.x = std::clamp(hi.x, std::int64_t{0}, last.x);
    hi.z = std::clamp(hi.z, std::int64_t{0}, last.z);
    const Window desired{lo, hi};
    const auto observer = patch_at(eye.x, eye.z);
    if (window_ != desired || observerPatch_ != observer) {
        window_ = desired;
        observerPatch_ = observer;
        next_ = 0;
        pending_.clear();
        for (auto z = lo.z; z <= hi.z; z += kDistantPatchSide)
            for (auto x = lo.x; x <= hi.x; x += kDistantPatchSide)
                if (!patches_.contains({x, z}))
                    pending_.push_back({x, z});
        const auto priority = [&](ColumnCoord key) {
            const auto dx = key.x - observer.x, dz = key.z - observer.z;
            return std::tuple{dx * dx + dz * dz, key};
        };
        std::sort(pending_.begin(), pending_.end(),
                  [&](ColumnCoord a, ColumnCoord b) { return priority(a) < priority(b); });
    }
    int retired = 0;
    for (auto it = patches_.begin(); it != patches_.end() && retired < retirementsPerFrame;) {
        if (desired.contains(*it)) {
            ++it;
        } else {
            sink_.remove_distant(*it);
            it = patches_.erase(it);
            ++retired;
        }
    }
    for (int i = 0; i < uploadsPerFrame && next_ < pending_.size() && patches_.size() < maxPatches;
         ++i) {
        const auto first = pending_[next_++];
        upload_patch(sink_, world, first);
        patches_.insert(first);
        refresh_ranges(first);
    }
}

void DistantTerrain::detail_published(ColumnCoord key) {
    if (detailed_.insert(key).second)
        refresh_ranges(patch_origin(key));
}

void DistantTerrain::detail_removed(ColumnCoord key) {
    if (detailed_.erase(key))
        refresh_ranges(patch_origin(key));
}

void DistantTerrain::refresh_ranges(ColumnCoord first) {
    if (!patches_.contains(first))
        return;
    std::array<DistantDrawRange, kDistantPatchSide * kDistantPatchSide> ranges{};
    std::size_t count = 0;
    std::uint32_t offset = 0;
    for (int z = 0; z < kDistantPatchSide; ++z)
        for (int x = 0; x < kDistantPatchSide; ++x, offset += kDistantColumnVertices) {
            if (detailed_.contains({first.x + x, first.z + z}))
                continue;
            if (count && ranges[count - 1].first + ranges[count - 1].count == offset)
                ranges[count - 1].count += kDistantColumnVertices;
            else
                ranges[count++] = {offset, kDistantColumnVertices};
        }
    sink_.draw_distant_ranges(first, std::span<const DistantDrawRange>{ranges.data(), count});
}

} // namespace birch
