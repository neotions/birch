#include "birch/distant_terrain.hpp"
#include "birch/world_scene.hpp" // kWorldVoxelSize

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <tuple>

namespace birch {
namespace {
constexpr int patchCells = kDistantPatchSide * kColumnWidth;
constexpr int refinedStep = kDistantSampleStep / 2;
constexpr int maxGrid = patchCells / refinedStep + 1;
constexpr float patchMetres = patchCells * kWorldVoxelSize;
// Bound the full square of coarse geometry, including both edge patches.
constexpr auto maxPatchSide = static_cast<std::size_t>(
    2.F * kMaxTerrainDrawDistance / patchMetres) + 2;
constexpr auto maxPatches = maxPatchSide * maxPatchSide;
constexpr std::size_t maxRefined = 9;
constexpr int retirementsPerFrame = 8;
constexpr std::array sides{ColumnCoord{-1, 0}, ColumnCoord{1, 0},
                           ColumnCoord{0, -1}, ColumnCoord{0, 1}};
auto edge_index(int column, int side, int sample, int samplesPerEdge) {
    return static_cast<std::size_t>((column * 4 + side) * samplesPerEdge + sample);
}
static_assert(kColumnWidth % kDistantSampleStep == 0);
static_assert(kDistantSampleStep % refinedStep == 0);

using Clock = std::chrono::steady_clock;

double elapsed_ms(Clock::time_point start) {
    return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
}

ColumnCoord patch_origin(ColumnCoord c) {
    return {floorDiv(c.x, kDistantPatchSide) * kDistantPatchSide,
            floorDiv(c.z, kDistantPatchSide) * kDistantPatchSide};
}

ColumnCoord patch_at(float x, float z) {
    return {static_cast<std::int64_t>(std::floor(x / patchMetres)) * kDistantPatchSide,
            static_cast<std::int64_t>(std::floor(z / patchMetres)) * kDistantPatchSide};
}

auto distance_key(ColumnCoord key, ColumnCoord observer) {
    const auto dx = key.x - observer.x, dz = key.z - observer.z;
    return std::tuple{dx * dx + dz * dz, key};
}

struct SurfaceVertex {
    Vec3 position;
    Color color;
};

float clipped_fraction(std::int64_t p, std::int64_t first, std::int64_t limit,
                       std::int64_t min, std::int64_t max) {
    const auto lo = std::max(first, min);
    const auto hi = std::min(limit, max);
    return lo < hi ? static_cast<float>(std::clamp(p, lo, hi) - lo) /
                         static_cast<float>(hi - lo)
                   : 0.F;
}

SurfaceVertex interpolate_edge(SurfaceVertex a, SurfaceVertex b, float t) {
    // Preserve original midpoint arithmetic for an uncut patch.
    const auto p = t == .5F ? (a.position + b.position) * .5F : lerp(a.position, b.position, t);
    return {p, {std::lerp(a.color.r, b.color.r, t), std::lerp(a.color.g, b.color.g, t),
                std::lerp(a.color.b, b.color.b, t), std::lerp(a.color.a, b.color.a, t)}};
}

struct SurfaceQuad {
    SurfaceVertex a, b, c, d;
};

struct Edge {
    SurfaceVertex a, b;
};

// Profiles at an edge may cross where the interpolated perimeter meets a
// step. Split at that intersection instead of emitting a bow-tie quad.
void add_riser(Edge here, Edge there, Vec3 across, std::vector<DrawVertex> &out) {
    const float da = here.a.position.y - there.a.position.y;
    const float db = here.b.position.y - there.b.position.y;
    if (da == 0 && db == 0)
        return;
    const auto emit = [&](SurfaceVertex a, SurfaceVertex b, SurfaceVertex c, Vec3 normal) {
        if (dot(cross(b.position - a.position, c.position - a.position), normal) < 0)
            std::swap(b, c);
        for (const auto &v : {a, b, c})
            out.push_back({v.position, normal, v.color});
    };
    if ((da < 0 && db > 0) || (da > 0 && db < 0)) {
        const float t = da / (da - db);
        const auto pos = here.a.position + (here.b.position - here.a.position) * t;
        const Vec3 aNormal = across * (da > 0 ? 1.F : -1.F);
        const bool highHereAtA = da > 0;
        const auto aColor = highHereAtA ? here.a.color : there.a.color;
        const auto bColor = highHereAtA ? there.b.color : here.b.color;
        emit({here.a.position, aColor}, {there.a.position, aColor}, {pos, aColor}, aNormal);
        emit({here.b.position, bColor}, {there.b.position, bColor}, {pos, bColor}, aNormal * -1.F);
        return;
    }
    const bool highHere = da > 0 || db > 0;
    const auto high = highHere ? here : there;
    const auto low = highHere ? there : here;
    const Vec3 normal = across * (highHere ? 1.F : -1.F);
    if (da != 0)
        emit(high.a, high.b, {low.a.position, high.a.color}, normal);
    if (db != 0)
        emit(high.b, {low.b.position, high.b.color}, {low.a.position, high.a.color}, normal);
}
} // namespace

void DistantTerrain::adopt(const TerrainViews &terrain, ColumnCoord key, DistantLod lod) {
    const auto started = Clock::now();
    const int step = lod == DistantLod::alpha ? kDistantSampleStep : refinedStep;
    const int side = patchCells / step;
    const int perColumn = kColumnWidth / step;
    const auto x0 = key.x * kColumnWidth, z0 = key.z * kColumnWidth;
    const auto bounds = terrain.bounds();
    float low = static_cast<float>(bounds.max.y) * kWorldVoxelSize;
    float high = static_cast<float>(bounds.min.y) * kWorldVoxelSize;
    std::array<SurfaceVertex, maxGrid * maxGrid> grid{};
    const auto at = [&](int x, int z) -> SurfaceVertex & {
        return grid[static_cast<std::size_t>(x + z * maxGrid)];
    };
    const auto sample = [&](int x, int z) {
        // Keep an outer vertex at the asset edge, but sample the last valid
        // cell, not the half-open maximum. Internal patch anchors share a lattice.
        const auto wx = std::clamp(x0 + x, bounds.min.x, bounds.max.x);
        const auto wz = std::clamp(z0 + z, bounds.min.z, bounds.max.z);
        const auto surface = terrain.exterior(std::min(wx, bounds.max.x - 1),
                                              std::min(wz, bounds.max.z - 1));
        const float height = static_cast<float>(surface.height) * kWorldVoxelSize;
        low = std::min(low, height);
        high = std::max(high, height);
        return SurfaceVertex{{static_cast<float>(wx) * kWorldVoxelSize, height,
                              static_cast<float>(wz) * kWorldVoxelSize},
                             surface.color};
    };
    for (int z = 0; z <= side; ++z)
        for (int x = 0; x <= side; ++x) {
            // Perimeter anchors are exactly Alpha's. Its midpoint is
            // reconstructed below, not independently sampled at finer LOD.
            if (lod != DistantLod::alpha &&
                (((z == 0 || z == side) && x % 2) || ((x == 0 || x == side) && z % 2)))
                continue;
            at(x, z) = sample(x * step, z * step);
        }
    if (lod != DistantLod::alpha)
        for (int i = 1; i < side; i += 2) {
            const auto wx = x0 + i * step, wz = z0 + i * step;
            const auto tx = clipped_fraction(wx, wx - step, wx + step, bounds.min.x, bounds.max.x);
            const auto tz = clipped_fraction(wz, wz - step, wz + step, bounds.min.z, bounds.max.z);
            at(i, 0) = interpolate_edge(at(i - 1, 0), at(i + 1, 0), tx);
            at(i, side) = interpolate_edge(at(i - 1, side), at(i + 1, side), tx);
            at(0, i) = interpolate_edge(at(0, i - 1), at(0, i + 1), tz);
            at(side, i) = interpolate_edge(at(side, i - 1), at(side, i + 1), tz);
        }

    // The single-cell sloped apron gives both refined formats a watertight
    // perimeter against an Alpha neighbor, including while patches upgrade.
    const auto isCap = [&](int x, int z) {
        return lod == DistantLod::stepped && x > 0 && z > 0 && x < side - 1 && z < side - 1;
    };
    std::array<SurfaceVertex, (maxGrid - 1) * (maxGrid - 1)> caps{};
    const auto capAt = [&](int x, int z) -> SurfaceVertex & {
        return caps[static_cast<std::size_t>(x + z * (maxGrid - 1))];
    };
    if (lod == DistantLod::stepped)
        for (int z = 1; z < side - 1; ++z)
            for (int x = 1; x < side - 1; ++x)
                capAt(x, z) = sample(x * step + step / 2, z * step + step / 2);
    const auto overlaps = [&](int x, int z) {
        return x0 + x * step < bounds.max.x && x0 + (x + 1) * step > bounds.min.x &&
               z0 + z * step < bounds.max.z && z0 + (z + 1) * step > bounds.min.z;
    };
    const auto quad = [&](int x, int z) {
        auto q = SurfaceQuad{at(x, z), at(x, z + 1), at(x + 1, z), at(x + 1, z + 1)};
        if (isCap(x, z)) {
            const auto cap = capAt(x, z);
            for (auto *v : {&q.a, &q.b, &q.c, &q.d}) {
                v->position.y = cap.position.y;
                v->color = cap.color;
            }
        }
        return q;
    };

    Patch patch;
    patch.lod = lod;
    patch.edge_step = step;
    patch.edge_heights.resize(static_cast<std::size_t>(kDistantColumnsPerPatch * 4 * perColumn));
    std::vector<DrawVertex> vertices;
    vertices.reserve(static_cast<std::size_t>(side * side * 6 * (lod == DistantLod::stepped ? 3 : 1)));
    auto first = [&] { return static_cast<std::uint32_t>(vertices.size()); };
    auto span = [&](std::uint32_t begin) { return DistantDrawRange{begin, first() - begin}; };
    const auto triangle = [&](SurfaceVertex a, SurfaceVertex b, SurfaceVertex c) {
        const auto normal = normalized(cross(b.position - a.position, c.position - a.position));
        for (const auto &v : {a, b, c})
            vertices.push_back({v.position, normal, v.color});
    };
    const auto column = [](int x, int z) { return x + z * kDistantPatchSide; };
    const bool stepped = lod == DistantLod::stepped;
    const auto east = [&](SurfaceQuad here, SurfaceQuad there) {
        add_riser({here.c, here.d}, {there.a, there.b}, {1, 0, 0}, vertices);
    };
    const auto south = [&](SurfaceQuad here, SurfaceQuad there) {
        add_riser({here.b, here.d}, {there.a, there.c}, {0, 0, 1}, vertices);
    };
    for (int cz = 0; cz < kDistantPatchSide; ++cz)
        for (int cx = 0; cx < kDistantPatchSide; ++cx) {
            const auto begin = first();
            for (int dz = 0; dz < perColumn; ++dz)
                for (int dx = 0; dx < perColumn; ++dx) {
                    const int x = cx * perColumn + dx, z = cz * perColumn + dz;
                    if (!overlaps(x, z))
                        continue;
                    const auto q = quad(x, z);
                    triangle(q.a, q.b, q.c);
                    triangle(q.c, q.b, q.d);
                    const int id = column(cx, cz);
                    const auto edge = [&](int face, int t, SurfaceVertex a, SurfaceVertex b) {
                        patch.edge_heights[edge_index(id, face, t, perColumn)] =
                            {a.position.y, b.position.y};
                    };
                    if (dx == 0) edge(0, dz, q.a, q.b);
                    if (dx == perColumn - 1) edge(1, dz, q.c, q.d);
                    if (dz == 0) edge(2, dx, q.a, q.c);
                    if (dz == perColumn - 1) edge(3, dx, q.b, q.d);
                    if (stepped && dx + 1 < perColumn && overlaps(x + 1, z))
                        east(q, quad(x + 1, z));
                    if (stepped && dz + 1 < perColumn && overlaps(x, z + 1))
                        south(q, quad(x, z + 1));
                }
            patch.columns[static_cast<std::size_t>(column(cx, cz))] = span(begin);
        }
    if (stepped) {
        patch.seams.reserve(kDistantSeamsPerPatch);
        for (int cz = 0; cz < kDistantPatchSide; ++cz)
            for (int cx = 0; cx < kDistantPatchSide; ++cx) {
                const auto add = [&](std::uint32_t begin, int nx, int nz) {
                    if (const auto draw = span(begin); draw.count)
                        patch.seams.push_back({draw, column(cx, cz), column(nx, nz)});
                };
                if (cx + 1 < kDistantPatchSide) {
                    const auto begin = first();
                    const int x = (cx + 1) * perColumn - 1;
                    for (int z = cz * perColumn; z < (cz + 1) * perColumn; ++z)
                        if (overlaps(x, z) && overlaps(x + 1, z))
                            east(quad(x, z), quad(x + 1, z));
                    add(begin, cx + 1, cz);
                }
                if (cz + 1 < kDistantPatchSide) {
                    const auto begin = first();
                    const int z = (cz + 1) * perColumn - 1;
                    for (int x = cx * perColumn; x < (cx + 1) * perColumn; ++x)
                        if (overlaps(x, z) && overlaps(x, z + 1))
                            south(quad(x, z), quad(x, z + 1));
                    add(begin, cx, cz + 1);
                }
            }
    }
    patch.bytes = vertices.size() * sizeof(DrawVertex);
    stats_.max_build_ms = std::max(stats_.max_build_ms, elapsed_ms(started));
    const auto uploadStarted = Clock::now();
    sink_.upload_distant(key, vertices,
                         {{static_cast<float>(std::max(x0, bounds.min.x)) * kWorldVoxelSize, low,
                           static_cast<float>(std::max(z0, bounds.min.z)) * kWorldVoxelSize},
                          {static_cast<float>(std::min(x0 + patchCells, bounds.max.x)) * kWorldVoxelSize,
                           high,
                           static_cast<float>(std::min(z0 + patchCells, bounds.max.z)) * kWorldVoxelSize}});
    stats_.max_upload_ms = std::max(stats_.max_upload_ms, elapsed_ms(uploadStarted));
    // Account live mesh payload, excluding driver-deferred older allocations
    // and CPU staging. A replacement's byte cost remains visible in uploads.
    if (const auto existing = patches_.find(key); existing != patches_.end()) {
        stats_.resident_bytes -= existing->second.bytes;
        if (existing->second.lod != DistantLod::alpha)
            --stats_.refined_patches;
    }
    if (lod != DistantLod::alpha)
        ++stats_.refined_patches;
    stats_.resident_bytes += patch.bytes;
    stats_.uploaded_bytes += patch.bytes;
    stats_.max_upload_bytes = std::max(stats_.max_upload_bytes, patch.bytes);
    stats_.peak_resident_bytes = std::max(stats_.peak_resident_bytes, stats_.resident_bytes);
    patches_.insert_or_assign(key, std::move(patch));
    // A far-only patch cannot affect a detailed-to-coarse transition.
    for (const auto detailed : detailed_)
        if (detailed.x >= key.x - 1 && detailed.x <= key.x + kDistantPatchSide &&
            detailed.z >= key.z - 1 && detailed.z <= key.z + kDistantPatchSide) {
            bridges_dirty_ = true;
            break;
        }
    refresh_ranges(key);
}

DistantTerrain::~DistantTerrain() {
    for (const auto &[key, patch] : patches_)
        sink_.remove_distant(key);
}

void DistantTerrain::update(const TerrainViews &terrain, Vec3 eye, int distanceMetres) {
    const float range = static_cast<float>(std::clamp(distanceMetres, kMinTerrainDrawDistance,
                                                     kMaxTerrainDrawDistance));
    auto lo = patch_at(eye.x - range, eye.z - range);
    auto hi = patch_at(eye.x + range, eye.z + range);
    const auto bounds = terrain.bounds();
    const auto first = patch_origin(columnOf(bounds.min));
    const auto last = patch_origin(columnOf({bounds.max.x - 1, 0, bounds.max.z - 1}));
    lo.x = std::clamp(lo.x, first.x, last.x);
    lo.z = std::clamp(lo.z, first.z, last.z);
    hi.x = std::clamp(hi.x, first.x, last.x);
    hi.z = std::clamp(hi.z, first.z, last.z);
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
        std::sort(pending_.begin(), pending_.end(), [&](ColumnCoord a, ColumnCoord b) {
            return distance_key(a, observer) < distance_key(b, observer);
        });
    }
    int retired = 0;
    for (auto it = patches_.begin(); it != patches_.end() && retired < retirementsPerFrame;) {
        if (desired.contains(it->first)) {
            ++it;
        } else {
            sink_.remove_distant(it->first);
            stats_.resident_bytes -= it->second.bytes;
            if (it->second.lod != DistantLod::alpha)
                --stats_.refined_patches;
            it = patches_.erase(it);
            bridges_dirty_ = true;
            ++retired;
        }
    }
    const auto refine = [&](ColumnCoord key) {
        return lod_ != DistantLod::alpha &&
               std::abs(key.x - observer.x) <= kDistantPatchSide &&
               std::abs(key.z - observer.z) <= kDistantPatchSide;
    };
    // Fill uncovered terrain first. For the longer range, allow a bounded
    // batch of coarse patches, with fine uploads still limited to one.
    if (next_ < pending_.size() && patches_.size() < maxPatches) {
        constexpr auto extendedBudget = std::chrono::microseconds(1600);
        const auto deadline = Clock::now() + extendedBudget;
        const int limit = range > 4096.F ? 4 : 1;
        for (int i = 0; i < limit && next_ < pending_.size() && patches_.size() < maxPatches; ++i) {
            const auto key = pending_[next_];
            const bool fine = refine(key) && stats_.refined_patches < maxRefined;
            if (i > 0 && (fine || Clock::now() >= deadline))
                break;
            adopt(terrain, key, fine ? lod_ : DistantLod::alpha);
            ++next_;
            if (fine)
                break;
        }
        return;
    }
    if (lod_ == DistantLod::alpha)
        return;
    if (stats_.refined_patches) {
        for (const auto &[key, patch] : patches_)
            if (patch.lod != DistantLod::alpha && !refine(key)) {
                adopt(terrain, key, DistantLod::alpha);
                return;
            }
    }
    std::optional<ColumnCoord> best;
    for (int z = -kDistantPatchSide; z <= kDistantPatchSide; z += kDistantPatchSide)
        for (int x = -kDistantPatchSide; x <= kDistantPatchSide; x += kDistantPatchSide) {
            const ColumnCoord key{observer.x + x, observer.z + z};
            if (!desired.contains(key))
                continue;
            const auto it = patches_.find(key);
            if (it != patches_.end() && it->second.lod != lod_ &&
                (!best || distance_key(key, observer) < distance_key(*best, observer)))
                best = key;
        }
    if (best && stats_.refined_patches < maxRefined)
        adopt(terrain, *best, lod_);
}

void DistantTerrain::detail_published(ColumnCoord key) {
    if (detailed_.insert(key).second) {
        bridges_dirty_ = true;
        refresh_ranges(patch_origin(key));
    }
}

void DistantTerrain::detail_removed(ColumnCoord key) {
    if (detailed_.erase(key)) {
        for (int direction = 0; direction < static_cast<int>(sides.size()); ++direction)
            detail_profiles_.erase({key, direction});
        bridges_dirty_ = true;
        refresh_ranges(patch_origin(key));
    }
}

std::span<const DrawVertex> DistantTerrain::detail_bridges(const TerrainViews &terrain) {
    if (!bridges_dirty_)
        return bridges_;
    bridges_dirty_ = false;
    bridges_.clear();
    const auto bounds = terrain.bounds();
    for (const auto detail : detailed_) {
        for (int direction = 0; direction < static_cast<int>(sides.size()); ++direction) {
            const auto offset = sides[static_cast<std::size_t>(direction)];
            const ColumnCoord coarse{detail.x + offset.x, detail.z + offset.z};
            if (detailed_.contains(coarse))
                continue;
            const auto origin = patch_origin(coarse);
            const auto found = patches_.find(origin);
            if (found == patches_.end())
                continue;
            const auto &patch = found->second;
            const int face = direction ^ 1; // Face of the coarse column pointing toward detail.
            const auto reverse = sides[static_cast<std::size_t>(face)];
            const int id = static_cast<int>((coarse.z - origin.z) * kDistantPatchSide +
                                            coarse.x - origin.x);
            if (!patch.columns[static_cast<std::size_t>(id)].count)
                continue;
            const int perColumn = kColumnWidth / patch.edge_step;
            const auto x0 = coarse.x * kColumnWidth + (face == 1 ? kColumnWidth : 0);
            const auto z0 = coarse.z * kColumnWidth + (face == 3 ? kColumnWidth : 0);
            const bool alongZ = face < 2;
            const Vec3 across{static_cast<float>(reverse.x), 0, static_cast<float>(reverse.z)};
            const auto edgeKey = std::pair{detail, direction};
            auto profile = detail_profiles_.find(edgeKey);
            if (profile == detail_profiles_.end()) {
                EdgeProfile samples{};
                for (int i = 0; i < kColumnWidth; ++i) {
                    const auto x = x0 + (alongZ ? 0 : i) + std::min<std::int64_t>(0, reverse.x);
                    const auto z = z0 + (alongZ ? i : 0) + std::min<std::int64_t>(0, reverse.z);
                    if (bounds.contains({x, bounds.min.y, z}))
                        samples[static_cast<std::size_t>(i)] = terrain.exterior(x, z);
                }
                // Insert only after the complete edge has been sampled.
                profile = detail_profiles_.emplace(edgeKey, std::move(samples)).first;
            }
            for (int i = 0; i < kColumnWidth; ++i) {
                const auto x = x0 + (alongZ ? 0 : i);
                const auto z = z0 + (alongZ ? i : 0);
                const auto sx = x + std::min<std::int64_t>(0, reverse.x);
                const auto sz = z + std::min<std::int64_t>(0, reverse.z);
                if (!bounds.contains({sx, bounds.min.y, sz}))
                    continue;
                // Join the immutable exact side against the current patch's
                // actual rendered endpoints, even after a same-key LOD change.
                const auto &precise = profile->second[static_cast<std::size_t>(i)];
                const float height = static_cast<float>(precise.height) * kWorldVoxelSize;
                const auto endpoint = [&](int i1, float y) {
                    return SurfaceVertex{{static_cast<float>(x + (alongZ ? 0 : i1)) * kWorldVoxelSize,
                                          y,
                                          static_cast<float>(z + (alongZ ? i1 : 0)) * kWorldVoxelSize},
                                         precise.color};
                };
                const auto &edge = patch.edge_heights[
                    edge_index(id, face, i / patch.edge_step, perColumn)];
                const auto along = alongZ ? z : x;
                const auto segment = along - (i % patch.edge_step);
                const auto limit = segment + patch.edge_step;
                const auto min = alongZ ? bounds.min.z : bounds.min.x;
                const auto max = alongZ ? bounds.max.z : bounds.max.x;
                const float t0 = clipped_fraction(along, segment, limit, min, max);
                const float t1 = clipped_fraction(along + 1, segment, limit, min, max);
                add_riser({endpoint(0, std::lerp(edge[0], edge[1], t0)),
                           endpoint(1, std::lerp(edge[0], edge[1], t1))},
                          {endpoint(0, height), endpoint(1, height)}, across, bridges_);
            }
        }
    }
    return bridges_;
}

void DistantTerrain::refresh_ranges(ColumnCoord first) {
    const auto it = patches_.find(first);
    if (it == patches_.end())
        return;
    std::array<DistantDrawRange, kDistantMaxDrawRanges> ranges{};
    std::array<bool, kDistantColumnsPerPatch> visible{};
    std::size_t count = 0;
    const auto append = [&](DistantDrawRange range) {
        if (!range.count)
            return;
        if (count && ranges[count - 1].first + ranges[count - 1].count == range.first)
            ranges[count - 1].count += range.count;
        else
            ranges[count++] = range;
    };
    const auto &patch = it->second;
    for (int z = 0; z < kDistantPatchSide; ++z)
        for (int x = 0; x < kDistantPatchSide; ++x) {
            const auto index = static_cast<std::size_t>(x + z * kDistantPatchSide);
            visible[index] = !detailed_.contains({first.x + x, first.z + z});
            if (visible[index])
                append(patch.columns[index]);
        }
    // A crude wall is representation geometry, not a retained wall in the
    // real world. Stop drawing it as soon as either facing column publishes.
    for (const auto &seam : patch.seams)
        if (visible[static_cast<std::size_t>(seam.firstColumn)] &&
            visible[static_cast<std::size_t>(seam.secondColumn)])
            append(seam.draw);
    sink_.draw_distant_ranges(first, std::span<const DistantDrawRange>{ranges.data(), count});
}

} // namespace birch
