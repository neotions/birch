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
constexpr int reliefStep = refinedStep / 2;
// Relative to the camera. Keep a selected ridge through jumps and small
// changes in the path's elevation, even when it straddles a patch boundary.
constexpr float promoteHeight = 24.F;
constexpr float demoteHeight = 16.F;
constexpr float patchMetres = patchCells * kWorldVoxelSize;
// Bound the full square of coarse geometry, including both edge patches.
constexpr auto maxPatchSide = static_cast<std::size_t>(
    2.F * kMaxTerrainDrawDistance / patchMetres) + 2;
constexpr auto maxPatches = maxPatchSide * maxPatchSide;
constexpr int regularSide = 3, reliefSide = 4;
constexpr int retirementsPerFrame = 8;
constexpr std::array sides{ColumnCoord{-1, 0}, ColumnCoord{1, 0},
                           ColumnCoord{0, -1}, ColumnCoord{0, 1}};
auto edge_index(int column, int side, int sample, int samplesPerEdge) {
    return static_cast<std::size_t>((column * 4 + side) * samplesPerEdge + sample);
}
static_assert(kColumnWidth % kDistantSampleStep == 0);
static_assert(kDistantSampleStep % refinedStep == 0);
static_assert(kColumnWidth % reliefStep == 0);
constexpr int column(int x, int z) { return x + z * kDistantPatchSide; }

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

ExteriorSample DistantTerrain::ground(const TerrainViews &terrain, std::int64_t x, std::int64_t z) const {
    for (const auto &model : structures_)
        if (model.footprint.contains({x, model.footprint.min.y, z}))
            return {static_cast<int>(model.footprint.min.y), model.ground};
    return terrain.exterior(x, z);
}

void DistantTerrain::adopt(const TerrainViews &terrain, ColumnCoord key, DistantLod lod, float eyeHeight) {
    const auto started = Clock::now();
    const bool relief = lod == DistantLod::relief;
    const bool stepped = relief || lod == DistantLod::stepped;
    const int step = lod == DistantLod::alpha ? kDistantSampleStep : relief ? reliefStep : refinedStep;
    const int ratio = kDistantSampleStep / step;
    const int side = patchCells / step;
    const int perColumn = kColumnWidth / step;
    const auto x0 = key.x * kColumnWidth, z0 = key.z * kColumnWidth;
    const auto bounds = terrain.bounds();
    float low = static_cast<float>(bounds.max.y) * kWorldVoxelSize;
    float high = static_cast<float>(bounds.min.y) * kWorldVoxelSize;
    Patch patch;
    std::vector<SurfaceVertex> grid((side + 1) * (side + 1));
    const auto at = [&](int x, int z) -> SurfaceVertex & {
        return grid[static_cast<std::size_t>(x + z * (side + 1))];
    };
    const auto sample = [&](int x, int z) {
        // Keep an outer vertex at the asset edge, but sample the last valid
        // cell, not the half-open maximum. Internal patch anchors share a lattice.
        const auto wx = std::clamp(x0 + x, bounds.min.x, bounds.max.x);
        const auto wz = std::clamp(z0 + z, bounds.min.z, bounds.max.z);
        const auto surface = ground(terrain, std::min(wx, bounds.max.x - 1),
                                    std::min(wz, bounds.max.z - 1));
        const float height = static_cast<float>(surface.height) * kWorldVoxelSize;
        low = std::min(low, height);
        high = std::max(high, height);
        return SurfaceVertex{{static_cast<float>(wx) * kWorldVoxelSize, height,
                              static_cast<float>(wz) * kWorldVoxelSize},
                             surface.color};
    };
    // A relief sample must stay on the pack's 8-cell projection lattice.
    // A half-cell read at this density would synchronously decode terrain.
    for (int z = 0; z <= side; ++z)
        for (int x = 0; x <= side; ++x) {
            if (!relief && (((z == 0 || z == side) && x % ratio) ||
                            ((x == 0 || x == side) && z % ratio)))
                continue;
            at(x, z) = sample(x * step, z * step);
        }
    const auto previous = patches_.find(key);
    if (relief) {
        for (int cz = 0; cz < kDistantPatchSide; ++cz)
            for (int cx = 0; cx < kDistantPatchSide; ++cx) {
                const int x = cx * perColumn, z = cz * perColumn;
                if (x0 + x * step >= bounds.max.x || x0 + x * step + kColumnWidth <= bounds.min.x ||
                    z0 + z * step >= bounds.max.z || z0 + z * step + kColumnWidth <= bounds.min.z)
                    continue;
                float peak = -std::numeric_limits<float>::infinity();
                // Include the rim so both sides of a crest can qualify.
                for (int dz = 0; dz <= perColumn; ++dz)
                    for (int dx = 0; dx <= perColumn; ++dx)
                        peak = std::max(peak, at(x + dx, z + dz).position.y);
                const auto id = column(cx, cz);
                const bool wasRaised = previous != patches_.end() && previous->second.raised[id];
                if (eyeHeight <= peak - (wasRaised ? demoteHeight : promoteHeight)) {
                    patch.raised.set(id);
                    patch.demoteAbove = std::min(patch.demoteAbove, peak - demoteHeight);
                } else {
                    patch.promoteBelow = std::max(patch.promoteBelow, peak - promoteHeight);
                }
            }
    }

    // Match every intermediate vertex to the coarser polyline. This covers
    // 4:1 patch boundaries, 2:1 column boundaries and clipped world edges.
    const auto matchEdge = [&](bool alongX, int fixed, int start, int end, int stride) {
        const auto vertex = [&](int i) -> SurfaceVertex & { return alongX ? at(i, fixed) : at(fixed, i); };
        const auto origin = alongX ? x0 : z0;
        const auto lower = alongX ? bounds.min.x : bounds.min.z;
        const auto upper = alongX ? bounds.max.x : bounds.max.z;
        for (int i = start; i < end; i += stride)
            for (int j = 1; j < stride; ++j) {
                const auto t = clipped_fraction(origin + (i + j) * step, origin + i * step,
                                                origin + (i + stride) * step, lower, upper);
                vertex(i + j) = interpolate_edge(vertex(i), vertex(i + stride), t);
            }
    };
    if (ratio > 1)
        for (int edge : {0, side}) {
            matchEdge(true, edge, 0, side, ratio);
            matchEdge(false, edge, 0, side, ratio);
        }
    if (relief)
        for (int cz = 0; cz < kDistantPatchSide; ++cz)
            for (int cx = 0; cx < kDistantPatchSide; ++cx) {
                const auto id = column(cx, cz);
                const int x = cx * perColumn, z = cz * perColumn;
                if (cx && (!patch.raised[id] || !patch.raised[id - 1]))
                    matchEdge(false, x, z, z + perColumn, 2);
                if (cz && (!patch.raised[id] || !patch.raised[id - kDistantPatchSide]))
                    matchEdge(true, z, x, x + perColumn, 2);
            }

    // A sloped apron keeps the outer perimeter joined during replacement.
    const auto isCap = [&](int x, int z) {
        return stepped && x > 0 && z > 0 && x < side - 1 && z < side - 1 &&
               (!relief || patch.raised[column(x / perColumn, z / perColumn)]);
    };
    std::vector<SurfaceVertex> caps;
    const auto capAt = [&](int x, int z) -> SurfaceVertex & {
        return caps[static_cast<std::size_t>(x + z * side)];
    };
    if (lod == DistantLod::stepped) {
        caps.resize(side * side);
        for (int z = 1; z < side - 1; ++z)
            for (int x = 1; x < side - 1; ++x)
                capAt(x, z) = sample(x * step + step / 2, z * step + step / 2);
    }
    const auto overlaps = [&](int x, int z, int stride = 1) {
        return x0 + x * step < bounds.max.x && x0 + (x + stride) * step > bounds.min.x &&
               z0 + z * step < bounds.max.z && z0 + (z + stride) * step > bounds.min.z;
    };
    const auto quad = [&](int x, int z, int stride = 1) {
        auto q = SurfaceQuad{at(x, z), at(x, z + stride), at(x + stride, z), at(x + stride, z + stride)};
        if (isCap(x, z)) {
            // Keep the authored material on a distinct ledge instead of
            // blending rock, snow and ice across one smooth triangle.
            const auto &cap = relief ? q.a : capAt(x, z);
            for (auto *v : {&q.a, &q.b, &q.c, &q.d}) {
                v->position.y = cap.position.y;
                v->color = cap.color;
            }
        }
        return q;
    };

    patch.lod = lod;
    patch.edge_step = step;
    patch.edge_heights.resize(static_cast<std::size_t>(kDistantColumnsPerPatch * 4 * perColumn));
    std::vector<DrawVertex> vertices;
    const auto tiles = relief ? (kDistantColumnsPerPatch - patch.raised.count()) * 16 +
                                patch.raised.count() * 64 * 3
                              : static_cast<std::size_t>(side * side * (stepped ? 3 : 1));
    vertices.reserve(tiles * 6);
    auto first = [&] { return static_cast<std::uint32_t>(vertices.size()); };
    auto span = [&](std::uint32_t begin) { return DistantDrawRange{begin, first() - begin}; };
    const auto triangle = [&](SurfaceVertex a, SurfaceVertex b, SurfaceVertex c) {
        const auto normal = normalized(cross(b.position - a.position, c.position - a.position));
        for (const auto &v : {a, b, c})
            vertices.push_back({v.position, normal, v.color});
    };
    const auto east = [&](SurfaceQuad here, SurfaceQuad there) {
        add_riser({here.c, here.d}, {there.a, there.b}, {1, 0, 0}, vertices);
    };
    const auto south = [&](SurfaceQuad here, SurfaceQuad there) {
        add_riser({here.b, here.d}, {there.a, there.c}, {0, 0, 1}, vertices);
    };
    for (int cz = 0; cz < kDistantPatchSide; ++cz)
        for (int cx = 0; cx < kDistantPatchSide; ++cx) {
            const auto begin = first();
            const int id = column(cx, cz);
            const int stride = relief && !patch.raised[id] ? 2 : 1;
            for (int dz = 0; dz < perColumn; dz += stride)
                for (int dx = 0; dx < perColumn; dx += stride) {
                    const int x = cx * perColumn + dx, z = cz * perColumn + dz;
                    if (!overlaps(x, z, stride))
                        continue;
                    const auto q = quad(x, z, stride);
                    triangle(q.a, q.b, q.c);
                    triangle(q.c, q.b, q.d);
                    const auto edge = [&](int face, int t, SurfaceVertex a, SurfaceVertex b) {
                        const auto index = edge_index(id, face, t, perColumn);
                        if (stride == 1) {
                            patch.edge_heights[index] = {a.position.y, b.position.y};
                        } else {
                            const auto mid = face < 2 ? at(x + (face == 1 ? stride : 0), z + 1)
                                                      : at(x + 1, z + (face == 3 ? stride : 0));
                            patch.edge_heights[index] = {a.position.y, mid.position.y};
                            patch.edge_heights[index + 1] = {mid.position.y, b.position.y};
                        }
                    };
                    if (dx == 0) edge(0, dz, q.a, q.b);
                    if (dx == perColumn - stride) edge(1, dz, q.c, q.d);
                    if (dz == 0) edge(2, dx, q.a, q.c);
                    if (dz == perColumn - stride) edge(3, dx, q.b, q.d);
                    if (stepped && stride == 1 && dx + 1 < perColumn && overlaps(x + 1, z))
                        east(q, quad(x + 1, z));
                    if (stepped && stride == 1 && dz + 1 < perColumn && overlaps(x, z + 1))
                        south(q, quad(x, z + 1));
                }
            // Put each piece in its owner's range. Publishing either real
            // column hides precisely that piece, including during eviction.
            for (const auto &model : structures_) {
                const auto part = model.columns.find({key.x + cx, key.z + cz});
                if (part == model.columns.end())
                    continue;
                low = std::min(low, static_cast<float>(model.footprint.min.y) * kWorldVoxelSize);
                high = std::max(high, static_cast<float>(model.footprint.max.y) * kWorldVoxelSize);
                vertices.insert(vertices.end(), part->second.begin(), part->second.end());
            }
            patch.columns[static_cast<std::size_t>(id)] = span(begin);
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
        stats_.raised_columns -= existing->second.raised.count();
        if (existing->second.lod != DistantLod::alpha)
            --stats_.refined_patches;
    }
    if (lod != DistantLod::alpha)
        ++stats_.refined_patches;
    stats_.raised_columns += patch.raised.count();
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
            stats_.raised_columns -= it->second.raised.count();
            if (it->second.lod != DistantLod::alpha)
                --stats_.refined_patches;
            it = patches_.erase(it);
            bridges_dirty_ = true;
            ++retired;
        }
    }
    // Center the relief window on the closest patch intersection. With
    // four patches per axis it reaches at least 256 m in every direction.
    const bool relief = lod_ == DistantLod::relief;
    const auto center = relief ? patch_at(eye.x + patchMetres * .5F, eye.z + patchMetres * .5F) : observer;
    const int width = relief ? reliefSide : regularSide;
    const auto maxRefined = static_cast<std::size_t>(width * width);
    const int west = -(width / 2) * kDistantPatchSide;
    const int east = west + (width - 1) * kDistantPatchSide;
    const Window refined{{center.x + west, center.z + west}, {center.x + east, center.z + east}};
    const auto refine = [&](ColumnCoord key) {
        return lod_ != DistantLod::alpha && refined.contains(key);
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
            adopt(terrain, key, fine ? lod_ : DistantLod::alpha, eye.y);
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
                adopt(terrain, key, DistantLod::alpha, eye.y);
                return;
            }
    }
    std::optional<ColumnCoord> best;
    for (int z = west; z <= east; z += kDistantPatchSide)
        for (int x = west; x <= east; x += kDistantPatchSide) {
            const ColumnCoord key{center.x + x, center.z + z};
            if (!desired.contains(key))
                continue;
            const auto it = patches_.find(key);
            if (it == patches_.end())
                continue;
            const auto &patch = it->second;
            const bool upgrade = patch.lod != lod_ && stats_.refined_patches < maxRefined;
            const bool reclassify = patch.lod == DistantLod::relief &&
                (eye.y <= patch.promoteBelow || eye.y > patch.demoteAbove);
            if ((upgrade || reclassify) && (!best || distance_key(key, observer) < distance_key(*best, observer)))
                best = key;
        }
    if (best)
        adopt(terrain, *best, lod_, eye.y);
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
                        samples[static_cast<std::size_t>(i)] = ground(terrain, x, z);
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
