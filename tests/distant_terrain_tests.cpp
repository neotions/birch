#include "birch/distant_terrain.hpp"

#include <gtest/gtest.h>

#include <cmath>

namespace {
using namespace birch;

struct PatchRecorder final : DistantTerrainSink {
    std::map<ColumnCoord, std::vector<DistantDrawRange>> active;
    std::map<ColumnCoord, std::vector<DrawVertex>> meshes;
    std::map<ColumnCoord, std::size_t> counts;
    std::size_t uploads{}, retirements{};
    bool stockOnly{true}, keepMeshes{};
    std::optional<ColumnCoord> lastUpload;
    void upload_distant(ColumnCoord key, std::span<const DrawVertex> vertices, Aabb bounds) override {
        if (stockOnly) {
            EXPECT_EQ(vertices.size(), kDistantColumnsPerPatch * kDistantColumnVertices);
            EXPECT_FALSE(active.contains(key));
        }
        EXPECT_LT(bounds.min.x, bounds.max.x);
        EXPECT_LT(bounds.min.z, bounds.max.z);
        for (const auto &v : vertices) {
            EXPECT_TRUE(finite(v.position));
            if (stockOnly)
                EXPECT_GT(v.normal.y, 0);
        }
        if (keepMeshes)
            meshes[key].assign(vertices.begin(), vertices.end());
        counts[key] = vertices.size();
        active[key] = {};
        lastUpload = key;
        ++uploads;
    }
    void draw_distant_ranges(ColumnCoord key, std::span<const DistantDrawRange> ranges) override {
        std::uint32_t last = 0;
        EXPECT_LE(ranges.size(), kDistantMaxDrawRanges);
        for (const auto range : ranges) {
            EXPECT_GT(range.count, 0u);
            EXPECT_GE(range.first, last);
            last = range.first + range.count;
            EXPECT_LE(last, counts.at(key));
        }
        active.at(key).assign(ranges.begin(), ranges.end());
    }
    void remove_distant(ColumnCoord key) noexcept override {
        active.erase(key);
        counts.erase(key);
        meshes.erase(key);
        ++retirements;
    }
    bool includes(ColumnCoord patch, std::uint32_t vertex) const {
        for (const auto range : active.at(patch))
            if (vertex >= range.first && vertex < range.first + range.count)
                return true;
        return false;
    }
};

constexpr int patchCells = kDistantPatchSide * kColumnWidth;
constexpr int fineVertices = kDistantColumnsPerPatch * kDistantColumnVertices * 4;
int voxel(float metres) { return static_cast<int>(std::lround(metres / kWorldVoxelSize)); }

ColumnCoord containing_patch(Vec3 eye) {
    return {static_cast<std::int64_t>(std::floor(eye.x / (patchCells * kWorldVoxelSize))) *
                kDistantPatchSide,
            static_cast<std::int64_t>(std::floor(eye.z / (patchCells * kWorldVoxelSize))) *
                kDistantPatchSide};
}

void settle(const WorldDefinition &world, DistantTerrain &range, PatchRecorder &sink, Vec3 eye,
            int metres) {
    for (int i = 0; i < 100; ++i) {
        const auto before = sink.uploads;
        range.update(world, eye, metres);
        EXPECT_LE(sink.uploads - before, 1u);
        EXPECT_LE(range.stats().refined_patches, 9u);
    }
}

TEST(DistantTerrain, KeepsTheFootprintUntilDetailPublishesAndRestoresItOnRemoval) {
    const WorldDefinition world;
    PatchRecorder sink;
    DistantTerrain range(sink);
    const auto eye = world.spawn();
    range.update(world, eye, 450);
    ASSERT_EQ(sink.active.size(), 1u);
    const auto patch = sink.active.begin()->first;
    const ColumnCoord delayed{patch.x + 1, patch.z + 1};
    constexpr auto offset = (kDistantPatchSide + 1) * kDistantColumnVertices;
    EXPECT_TRUE(sink.includes(patch, offset));

    // Starting a ticket, receiving the CPU result, and uploading only some
    // sections never call publication. The distant footprint stays drawable.
    range.update(world, eye, 450);
    range.update(world, eye, 450);
    EXPECT_TRUE(sink.includes(patch, offset));
    const auto priorUploads = sink.uploads;
    range.detail_published(delayed);
    EXPECT_FALSE(sink.includes(patch, offset));
    EXPECT_TRUE(sink.includes(patch, offset - 1));
    EXPECT_TRUE(sink.includes(patch, offset + kDistantColumnVertices));
    range.detail_removed(delayed);
    EXPECT_TRUE(sink.includes(patch, offset));
    EXPECT_EQ(sink.uploads, priorUploads);
}

TEST(DistantTerrain, HigherRangePublishesGeometryBeyondOldCap) {
    const WorldDefinition world(WorldMode::xtreme);
    PatchRecorder sink;
    DistantTerrain range(sink);
    const auto eye = world.spawn();
    const auto distant = containing_patch({eye.x + 3200.F, eye.y, eye.z});
    for (int i = 0; i < 700; ++i)
        range.update(world, eye, 2048);
    const auto originalCount = range.patch_count();
    ASSERT_FALSE(sink.active.contains(distant));
    for (int i = 0; i < 2000 && !sink.active.contains(distant); ++i)
        range.update(world, eye, kMaxTerrainDrawDistance);
    ASSERT_TRUE(sink.active.contains(distant));
    EXPECT_FALSE(sink.active.at(distant).empty());
    EXPECT_GT(range.patch_count(), originalCount);
}

TEST(DistantTerrain, ExpansionAndContractionHaveBoundedWork) {
    const WorldDefinition world;
    PatchRecorder sink;
    DistantTerrain range(sink);
    const auto eye = world.spawn();
    for (int i = 0; i < 100; ++i)
        range.update(world, eye, 24);
    const auto shortCount = range.patch_count();
    EXPECT_GE(shortCount, 1u);
    EXPECT_LE(shortCount, 4u);
    for (int i = 0; i < 100; ++i) {
        const auto before = sink.uploads;
        range.update(world, eye, 450);
        EXPECT_LE(sink.uploads - before, 1u);
    }
    const auto longCount = range.patch_count();
    EXPECT_GT(longCount, shortCount);
    EXPECT_LE(longCount, 64u);
    for (int i = 0; i < 100; ++i) {
        const auto before = sink.retirements;
        range.update(world, eye, 24);
        EXPECT_LE(sink.retirements - before, 8u);
    }
    EXPECT_EQ(range.patch_count(), shortCount);
}

TEST(DistantTerrain, FinePatchEdgesMatchAlphaAtMixedResolution) {
    const WorldDefinition world;
    const auto eye = world.spawn();
    const auto center = containing_patch(eye);
    const ColumnCoord refined{center.x + kDistantPatchSide, center.z};
    const ColumnCoord alpha{refined.x + kDistantPatchSide, refined.z};
    const auto boundary = static_cast<int>(alpha.x) * kColumnWidth;
    const auto edge = [&](const std::vector<DrawVertex> &vertices) {
        std::map<int, DrawVertex> edgeVertices;
        for (const auto &v : vertices)
            if (voxel(v.position.x) == boundary)
                edgeVertices[voxel(v.position.z)] = v;
        return edgeVertices;
    };

    for (const auto lod : {DistantLod::fine, DistantLod::stepped}) {
        PatchRecorder sink;
        sink.stockOnly = false;
        sink.keepMeshes = true;
        DistantTerrain range(sink, lod);
        settle(world, range, sink, eye, 450);
        ASSERT_EQ(range.stats().refined_patches, 9u);
        ASSERT_TRUE(sink.meshes.contains(refined));
        ASSERT_TRUE(sink.meshes.contains(alpha));
        EXPECT_EQ(sink.meshes.at(alpha).size(), kDistantColumnsPerPatch * kDistantColumnVertices);
        const auto nearEdge = edge(sink.meshes.at(refined));
        const auto farEdge = edge(sink.meshes.at(alpha));
        EXPECT_EQ(nearEdge.size(), 33u);
        EXPECT_EQ(farEdge.size(), 17u);
        for (auto it = farEdge.begin(); it != farEdge.end(); ++it) {
            ASSERT_TRUE(nearEdge.contains(it->first));
            const auto &v = nearEdge.at(it->first);
            EXPECT_FLOAT_EQ(v.position.y, it->second.position.y);
            EXPECT_FLOAT_EQ(v.color.r, it->second.color.r);
            const auto next = std::next(it);
            if (next == farEdge.end())
                continue;
            const auto mid = (it->first + next->first) / 2;
            ASSERT_TRUE(nearEdge.contains(mid));
            EXPECT_FLOAT_EQ(nearEdge.at(mid).position.y,
                            (it->second.position.y + next->second.position.y) * .5F);
        }
    }
}

TEST(DistantTerrain, SteppedRiserIsGatedByBothColumnsAndRestoredAfterEviction) {
    const WorldDefinition world(WorldMode::xtreme);
    const auto eye = world.spawn();
    PatchRecorder sink;
    sink.stockOnly = false;
    sink.keepMeshes = true;
    DistantTerrain range(sink, DistantLod::stepped);
    range.update(world, eye, 450);
    ASSERT_TRUE(sink.lastUpload);
    const auto patch = *sink.lastUpload;
    const auto &vertices = sink.meshes.at(patch);
    ASSERT_GT(vertices.size(), static_cast<std::size_t>(fineVertices));
    std::optional<std::uint32_t> crossColumnRiser;
    ColumnCoord left{}, right{};
    const auto originX = static_cast<int>(patch.x * kColumnWidth);
    const auto originZ = static_cast<int>(patch.z * kColumnWidth);
    bool flatCap = false;
    for (std::uint32_t n = 0; n < vertices.size(); n += 3) {
        const auto &a = vertices[n];
        const auto &b = vertices[n + 1];
        const auto &c = vertices[n + 2];
        EXPECT_GT(dot(cross(b.position - a.position, c.position - a.position), a.normal), 0.F);
        flatCap |= a.normal.y == 1 && a.position.y == b.position.y && a.position.y == c.position.y;
        if (std::abs(a.normal.x) != 1 || a.normal.y != 0)
            continue;
        const int x = voxel(a.position.x) - originX;
        if (!(x > 0 && x < patchCells && x % kColumnWidth == 0))
            continue;
        const int z = std::min({voxel(a.position.z), voxel(b.position.z), voxel(c.position.z)}) -
                      originZ;
        crossColumnRiser = n;
        left = {patch.x + x / kColumnWidth - 1, patch.z + z / kColumnWidth};
        right = {left.x + 1, left.z};
    }
    EXPECT_TRUE(flatCap);
    ASSERT_TRUE(crossColumnRiser) << "fixture must cross a non-flat column boundary";
    const auto riser = *crossColumnRiser;
    for (const auto [publishFirst, publishSecond] : {std::pair{left, right}, std::pair{right, left}}) {
        EXPECT_TRUE(sink.includes(patch, riser));
        range.detail_published(publishFirst);
        EXPECT_FALSE(sink.includes(patch, riser));
        range.detail_published(publishSecond);
        range.detail_removed(publishFirst);
        EXPECT_FALSE(sink.includes(patch, riser));
        range.detail_removed(publishSecond);
        EXPECT_TRUE(sink.includes(patch, riser));
    }
    EXPECT_EQ(sink.uploads, 1u);

    // A column can remain detailed while its distant patch is evicted, then
    // return after streamed presentation moves back into the patch window.
    range.detail_published(right);
    settle(world, range, sink, eye + Vec3{800, 0, 0}, 24);
    EXPECT_FALSE(sink.meshes.contains(patch));
    settle(world, range, sink, eye, 450);
    ASSERT_TRUE(sink.meshes.contains(patch));
    EXPECT_FALSE(sink.includes(patch, riser));
    range.detail_removed(right);
    EXPECT_TRUE(sink.includes(patch, riser));
}

TEST(DistantTerrain, MovingRefinedRingDoesNotGrowThePayloadBudget) {
    const WorldDefinition world;
    const auto start = world.spawn();
    PatchRecorder sink;
    sink.stockOnly = false;
    DistantTerrain range(sink, DistantLod::fine);
    settle(world, range, sink, start, 450);
    ASSERT_EQ(range.stats().refined_patches, 9u);
    const auto oldCenter = containing_patch(start);
    const ColumnCoord oldWest{oldCenter.x - kDistantPatchSide, oldCenter.z};
    ASSERT_EQ(sink.counts.at(oldWest), fineVertices);
    const auto before = range.stats().uploaded_bytes;
    const auto shifted = start + Vec3{patchCells * kWorldVoxelSize, 0, 0};
    settle(world, range, sink, shifted, 450);
    ASSERT_EQ(range.stats().refined_patches, 9u);
    ASSERT_EQ(sink.counts.at(oldWest), kDistantColumnsPerPatch * kDistantColumnVertices);
    const auto newCenter = containing_patch(shifted);
    const ColumnCoord newEast{newCenter.x + kDistantPatchSide, newCenter.z};
    EXPECT_EQ(sink.counts.at(newEast), fineVertices);
    const auto &stats = range.stats();
    EXPECT_GT(stats.uploaded_bytes, before);
    EXPECT_EQ(stats.max_upload_bytes, fineVertices * sizeof(DrawVertex));
    std::size_t meshBytes = 0;
    for (const auto &[_, count] : sink.counts)
        meshBytes += count * sizeof(DrawVertex);
    EXPECT_EQ(stats.resident_bytes, meshBytes);
    EXPECT_GE(stats.peak_resident_bytes, stats.resident_bytes);
}

TEST(DistantTerrain, DetailedEdgeBridgeFollowsPublishedOwnershipAcrossPatchBoundary) {
    const WorldDefinition world;
    const auto eye = world.landmarks()[2].position;
    const auto patch = containing_patch(eye);
    const ColumnCoord near{patch.x + kDistantPatchSide - 1, patch.z + 2};
    const ColumnCoord far{near.x + 1, near.z};
    const auto edgeX = far.x * kColumnWidth;
    const auto edgeZ = near.z * kColumnWidth;
    for (const auto lod : {DistantLod::alpha, DistantLod::stepped}) {
        PatchRecorder sink;
        sink.stockOnly = false;
        DistantTerrain range(sink, lod);
        settle(world, range, sink, eye, 450);
        const auto count_edge = [&] {
            const auto bridges = range.detail_bridges(world);
            return std::count_if(bridges.begin(), bridges.end(), [&](const auto &v) {
                return voxel(v.position.x) == edgeX && voxel(v.position.z) > edgeZ &&
                       voxel(v.position.z) < edgeZ + kColumnWidth;
            });
        };
        ASSERT_EQ(count_edge(), 0);
        range.detail_published(near);
        const auto first = count_edge();
        EXPECT_GT(first, 0);
        EXPECT_EQ(count_edge(), first);
        range.detail_published(far);
        EXPECT_EQ(count_edge(), 0);
        range.detail_removed(far);
        EXPECT_EQ(count_edge(), first);
        range.detail_removed(near);
        EXPECT_EQ(count_edge(), 0);
    }
}

TEST(DistantTerrain, ThePondUsesWaterSurfaceNotBedElevation) {
    const WorldDefinition world;
    const auto offset = kWorldSceneCenter - 2048;
    const auto x = 2002 + offset, z = 2207 + offset;
    ASSERT_GT(world.pond_depth(x, z), 0);
    const auto surface = world.distant_surface(x, z);
    EXPECT_EQ(surface.height, kPondSurface);
    EXPECT_GT(surface.height, world.ground_height(x, z));
}
} // namespace
