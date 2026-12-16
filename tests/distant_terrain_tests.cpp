#include "../games/birch_demo/demo_worlds.hpp"
#include "birch/distant_terrain.hpp"
#include "birch/world_scene.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>

namespace {
using namespace birch;
using namespace birch_demo;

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

void settle(const TerrainViews &terrain, DistantTerrain &range, PatchRecorder &sink, Vec3 eye,
            int metres, std::size_t refinementLimit = 9) {
    for (int i = 0; i < 100; ++i) {
        const auto before = sink.uploads;
        range.update(terrain, eye, metres);
        EXPECT_LE(sink.uploads - before, 1u);
        EXPECT_LE(range.stats().refined_patches, refinementLimit);
    }
}

TEST(DistantTerrain, KeepsTheFootprintUntilDetailPublishesAndRestoresItOnRemoval) {
    const DemoWorldDefinition world;
    const TerrainViews terrain{world};
    PatchRecorder sink;
    DistantTerrain range(sink);
    const auto eye = world.spawn();
    range.update(terrain, eye, 450);
    ASSERT_EQ(sink.active.size(), 1u);
    const auto patch = sink.active.begin()->first;
    const ColumnCoord delayed{patch.x + 1, patch.z + 1};
    constexpr auto offset = (kDistantPatchSide + 1) * kDistantColumnVertices;
    EXPECT_TRUE(sink.includes(patch, offset));

    // Starting a ticket, receiving the CPU result, and uploading only some
    // sections never call publication. The distant footprint stays drawable.
    range.update(terrain, eye, 450);
    range.update(terrain, eye, 450);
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

TEST(DistantTerrain, SessionDestructionRetiresEveryUploadedPatch) {
    const DemoWorldDefinition world;
    const TerrainViews terrain{world};
    PatchRecorder sink;
    {
        DistantTerrain range(sink);
        for (int i = 0; i < 4; ++i)
            range.update(terrain, world.spawn(), 450);
        ASSERT_EQ(sink.active.size(), 4u);
    }
    EXPECT_TRUE(sink.active.empty());
    EXPECT_EQ(sink.retirements, sink.uploads);
}

TEST(DistantTerrain, HigherRangePublishesGeometryBeyondOldCap) {
    const DemoWorldDefinition world(WorldMode::xtreme);
    const TerrainViews terrain{world};
    PatchRecorder sink;
    DistantTerrain range(sink);
    const auto eye = world.spawn();
    const auto distant = containing_patch({eye.x + 5200.F, eye.y, eye.z});
    for (int i = 0; i < 700; ++i)
        range.update(terrain, eye, 4096);
    const auto originalCount = range.patch_count();
    ASSERT_FALSE(sink.active.contains(distant));
    for (int i = 0; i < 6000 && !sink.active.contains(distant); ++i) {
        const auto before = sink.uploads;
        range.update(terrain, eye, kMaxTerrainDrawDistance);
        EXPECT_LE(sink.uploads - before, 4u);
    }
    ASSERT_TRUE(sink.active.contains(distant));
    EXPECT_FALSE(sink.active.at(distant).empty());
    EXPECT_GT(range.patch_count(), originalCount);
}

TEST(DistantTerrain, ExpansionAndContractionHaveBoundedWork) {
    const DemoWorldDefinition world;
    const TerrainViews terrain{world};
    PatchRecorder sink;
    DistantTerrain range(sink);
    const auto eye = world.spawn();
    for (int i = 0; i < 100; ++i)
        range.update(terrain, eye, 24);
    const auto shortCount = range.patch_count();
    EXPECT_GE(shortCount, 1u);
    EXPECT_LE(shortCount, 4u);
    for (int i = 0; i < 100; ++i) {
        const auto before = sink.uploads;
        range.update(terrain, eye, 450);
        EXPECT_LE(sink.uploads - before, 1u);
    }
    const auto longCount = range.patch_count();
    EXPECT_GT(longCount, shortCount);
    EXPECT_LE(longCount, 64u);
    for (int i = 0; i < 100; ++i) {
        const auto before = sink.retirements;
        range.update(terrain, eye, 24);
        EXPECT_LE(sink.retirements - before, 8u);
    }
    EXPECT_EQ(range.patch_count(), shortCount);
}

TEST(DistantTerrain, FinePatchEdgesMatchAlphaAtMixedResolution) {
    const DemoWorldDefinition world;
    const TerrainViews terrain{world};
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
        settle(terrain, range, sink, eye, 450);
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
    const DemoWorldDefinition world(WorldMode::xtreme);
    const TerrainViews terrain{world};
    const auto eye = world.spawn();
    PatchRecorder sink;
    sink.stockOnly = false;
    sink.keepMeshes = true;
    DistantTerrain range(sink, DistantLod::stepped);
    range.update(terrain, eye, 450);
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
    settle(terrain, range, sink, eye + Vec3{800, 0, 0}, 24);
    EXPECT_FALSE(sink.meshes.contains(patch));
    settle(terrain, range, sink, eye, 450);
    ASSERT_TRUE(sink.meshes.contains(patch));
    EXPECT_FALSE(sink.includes(patch, riser));
    range.detail_removed(right);
    EXPECT_TRUE(sink.includes(patch, riser));
}

TEST(DistantTerrain, MovingRefinedRingDoesNotGrowThePayloadBudget) {
    const DemoWorldDefinition world;
    const TerrainViews terrain{world};
    const auto start = world.spawn();
    PatchRecorder sink;
    sink.stockOnly = false;
    DistantTerrain range(sink, DistantLod::fine);
    settle(terrain, range, sink, start, 450);
    ASSERT_EQ(range.stats().refined_patches, 9u);
    const auto oldCenter = containing_patch(start);
    const ColumnCoord oldWest{oldCenter.x - kDistantPatchSide, oldCenter.z};
    ASSERT_EQ(sink.counts.at(oldWest), fineVertices);
    const auto before = range.stats().uploaded_bytes;
    const auto shifted = start + Vec3{patchCells * kWorldVoxelSize, 0, 0};
    settle(terrain, range, sink, shifted, 450);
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
    const DemoWorldDefinition world;
    const TerrainViews terrain{world};
    const auto eye = world.landmarks()[2].position;
    const auto patch = containing_patch(eye);
    const ColumnCoord near{patch.x + kDistantPatchSide - 1, patch.z + 2};
    const ColumnCoord far{near.x + 1, near.z};
    const auto edgeX = far.x * kColumnWidth;
    const auto edgeZ = near.z * kColumnWidth;
    for (const auto lod : {DistantLod::alpha, DistantLod::stepped, DistantLod::relief}) {
        PatchRecorder sink;
        sink.stockOnly = false;
        DistantTerrain range(sink, lod);
        settle(terrain, range, sink, eye, 450, lod == DistantLod::relief ? 16 : 9);
        const auto count_edge = [&] {
            const auto bridges = range.detail_bridges(terrain);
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
    const DemoWorldDefinition world;
    const TerrainViews terrain{world};
    const auto offset = kWorldSceneCenter - 2048;
    const auto x = 2002 + offset, z = 2207 + offset;
    ASSERT_GT(world.pond_depth(x, z), 0);
    const auto surface = terrain.exterior(x, z);
    EXPECT_EQ(surface.height, kPondSurface);
    EXPECT_GT(surface.height, world.ground_height(x, z));
}

TEST(DistantTerrain, LaboratoryRoofIsExteriorAndThePartialPatchStopsAtTheAssetEdge) {
    const DemoWorldDefinition lab{WorldMode::laboratory};
    const TerrainViews terrain{lab};
    PatchRecorder sink;
    sink.stockOnly = false;
    sink.keepMeshes = true;
    DistantTerrain range(sink);
    range.update(terrain, lab.spawn(), 450);
    ASSERT_EQ(sink.meshes.size(), 1u);
    const auto &vertices = sink.meshes.begin()->second;
    ASSERT_EQ(vertices.size(), 16u * kDistantColumnVertices);
    std::array<CartographicSample, 1> map{};
    terrain.map_tile(CartographicLayer::navigation, {96, 64, 1, 1, 1, 1}, map);
    EXPECT_EQ(map.front().height, 11);
    bool foundRoof = false;
    for (const auto &v : vertices) {
        EXPECT_GE(voxel(v.position.x), 0);
        EXPECT_GE(voxel(v.position.z), 0);
        EXPECT_LE(voxel(v.position.x), lab.bounds().max.x);
        EXPECT_LE(voxel(v.position.z), lab.bounds().max.z);
        if (voxel(v.position.x) != 96 || voxel(v.position.z) != 64)
            continue;
        EXPECT_EQ(voxel(v.position.y), 35);
        foundRoof = true;
    }
    EXPECT_TRUE(foundRoof);
}

struct ElevatedPlot {
    WorldBounds bounds() const { return {{-19, 0, -21}, {37, 16, 41}}; }
    ExteriorCoverage exterior_coverage() const { return ExteriorCoverage::baseTerrainAndWater; }
    CellRead base_cell(CellCoord cell) const {
        return {CellStatus::resident, static_cast<MaterialId>(cell.y < 6)};
    }
    void map_tile(CartographicLayer, const MapTileRequest &,
                  std::span<CartographicSample> out) const {
        std::fill(out.begin(), out.end(), CartographicSample{6, {}});
    }
    ExteriorSample exterior(std::int64_t, std::int64_t) const { return {6, {}}; }
};

struct ReliefPlot : ElevatedPlot {
    WorldBounds bounds() const { return {{-2048, 0, -2048}, {2048, 512, 2048}}; }
    mutable int reads{}, offGrid{};
    bool boundary{};
    ExteriorSample exterior(std::int64_t x, std::int64_t z) const {
        ++reads;
        // A point between Fine samples is sufficient to promote its column.
        // Sampling midway between the baked points would trigger column I/O.
        if (x % 8 || z % 8)
            ++offGrid;
        return {z == 88 && x == (boundary ? 64 : 88) ? 96 : 6, {1, 1, 1, 1}};
    }
};

TEST(DistantTerrain, ReliefUsesThePeakAndKeepsItsSelectionDuringSmallHeightChanges) {
    ReliefPlot plot;
    const auto terrain = TerrainViews::from_source(plot);
    PatchRecorder sink;
    sink.stockOnly = false;
    sink.keepMeshes = true;
    DistantTerrain range(sink, DistantLod::relief);
    const auto at = [&](float height) { range.update(terrain, {80, height, 80}, 24); };
    at(9); // 32 m crest, 23 m above the camera
    EXPECT_EQ(range.stats().raised_columns, 0u);
    EXPECT_EQ(sink.meshes.at({0, 0}).size(), fineVertices);
    at(7);
    EXPECT_EQ(range.stats().raised_columns, 1u);
    const auto &mesh = sink.meshes.at({0, 0});
    EXPECT_GT(mesh.size(), static_cast<std::size_t>(fineVertices));
    EXPECT_TRUE(std::ranges::any_of(mesh, [](const DrawVertex &v) {
        return voxel(v.position.y) == 96 && v.normal.y == 0;
    }));
    const auto reads = plot.reads;
    at(9);
    at(14);
    EXPECT_EQ(sink.uploads, 2u);
    EXPECT_EQ(plot.reads, reads);
    EXPECT_EQ(plot.offGrid, 0);
    range.detail_published({1, 1});
    EXPECT_FALSE(sink.includes({0, 0}, 9 * fineVertices / kDistantColumnsPerPatch));
    at(17);
    EXPECT_EQ(range.stats().raised_columns, 0u);
    EXPECT_EQ(sink.meshes.at({0, 0}).size(), fineVertices);
    EXPECT_FALSE(sink.includes({0, 0}, 9 * fineVertices / kDistantColumnsPerPatch));
    range.detail_removed({1, 1});
    EXPECT_TRUE(sink.includes({0, 0}, 9 * fineVertices / kDistantColumnsPerPatch));
    at(12);
    EXPECT_EQ(sink.uploads, 3u);
    at(7);
    EXPECT_EQ(range.stats().raised_columns, 1u);
}

TEST(DistantTerrain, ReliefPromotesBothSidesOfACrestAndDropsThemOnEviction) {
    ReliefPlot plot;
    plot.boundary = true;
    const auto terrain = TerrainViews::from_source(plot);
    PatchRecorder sink;
    sink.stockOnly = false;
    DistantTerrain range(sink, DistantLod::relief);
    range.update(terrain, {80, 0, 80}, 24);
    EXPECT_EQ(range.stats().raised_columns, 2u);
    range.update(terrain, {-80, 0, -80}, 24);
    EXPECT_EQ(range.stats().raised_columns, 0u);
    EXPECT_EQ(range.stats().resident_bytes, fineVertices * sizeof(DrawVertex));
    EXPECT_EQ(sink.retirements, 1u);
}

TEST(DistantTerrain, ReliefJoinsAllQuarterPointsToCoarseNeighborsAndStaysBounded) {
    struct Cliff : ElevatedPlot {
        WorldBounds bounds() const { return {{-4096, 0, -4096}, {4096, 512, 4096}}; }
        ExteriorSample exterior(std::int64_t, std::int64_t z) const {
            const int rise = static_cast<int>(floorMod(z, 64));
            return {100 + rise, {rise / 64.F, 0, 0, 1}};
        }
    } cliff;
    const auto terrain = TerrainViews::from_source(cliff);
    PatchRecorder sink;
    sink.stockOnly = false;
    sink.keepMeshes = true;
    DistantTerrain range(sink, DistantLod::relief);
    settle(terrain, range, sink, {1, 0, 1}, 395, 16);
    ASSERT_EQ(range.stats().refined_patches, 16u);
    ASSERT_EQ(range.stats().raised_columns, 16u * kDistantColumnsPerPatch);
    const auto &vertices = sink.meshes.at({kDistantPatchSide, 0});
    std::map<int, float> edge;
    for (const auto &v : vertices)
        if (voxel(v.position.x) == 2 * patchCells)
            edge[voxel(v.position.z)] = v.position.y;
    ASSERT_EQ(edge.size(), 65u);
    for (int z = 0; z < patchCells; z += 32)
        for (int dz : {8, 16, 24})
            EXPECT_NEAR(edge.at(z + dz), std::lerp(edge.at(z), edge.at(z + 32), dz / 32.F), .0001F);
    settle(terrain, range, sink, {220, 0, 0}, 395, 16);
    EXPECT_EQ(range.stats().raised_columns, 16u * kDistantColumnsPerPatch);
    std::size_t bytes = 0;
    for (const auto &[key, size] : sink.counts)
        bytes += size * sizeof(DrawVertex);
    EXPECT_EQ(range.stats().resident_bytes, bytes);
}

TEST(DistantTerrain, AStructureReplacesTheSpikeAndFollowsIndividualColumnPublication) {
    ReliefPlot plot;
    plot.boundary = true;
    const auto terrain = TerrainViews::from_source(plot);
    DistantStructure model{{{60, 6, 84}, {68, 96, 92}}, {}, {}};
    const ColumnCoord left{0, 1}, right{1, 1};
    for (const auto key : {left, right}) {
        const float x = key == left ? 21.F : 22.F;
        for (Vec3 p : {Vec3{x, 2, 29}, Vec3{x, 32, 29}, Vec3{x, 2, 30}})
            model.columns[key].push_back({p, {1, 0, 0}, {1, 0, 0, 1}});
    }
    PatchRecorder sink;
    sink.stockOnly = false;
    sink.keepMeshes = true;
    DistantTerrain range(sink, DistantLod::relief, {&model, 1});
    range.update(terrain, {80, 0, 80}, 24);
    EXPECT_EQ(range.stats().raised_columns, 0u);
    const auto &mesh = sink.meshes.at({0, 0});
    ASSERT_EQ(mesh.size(), fineVertices + 6u);
    const auto visibleTops = [&] {
        int count = 0;
        for (std::uint32_t i = 0; i < mesh.size(); ++i)
            if (mesh[i].position.y > 2 && sink.includes({0, 0}, i))
                ++count;
        return count;
    };
    EXPECT_EQ(visibleTops(), 2);
    EXPECT_EQ(plot.offGrid, 0);
    range.detail_published(right);
    EXPECT_EQ(visibleTops(), 1);
    EXPECT_TRUE(range.detail_bridges(terrain).empty());
    EXPECT_GT(plot.offGrid, 0); // Published borders use exact, one-cell ground profiles.
    range.detail_published(left);
    EXPECT_EQ(visibleTops(), 0);
    range.detail_removed(right);
    EXPECT_EQ(visibleTops(), 1);
    range.detail_removed(left);
    EXPECT_EQ(visibleTops(), 2);
    EXPECT_EQ(sink.uploads, 1u);
}

TEST(DistantTerrain, RebuildsOnlyNewExactEdgesAndKeepsCurrentCoarseOwnership) {
    struct CountingPlot : ElevatedPlot {
        mutable std::size_t exteriorReads{};
        WorldBounds bounds() const { return {{0, 0, 0}, {4096, 128, 4096}}; }
        ExteriorSample exterior(std::int64_t x, std::int64_t z) const {
            ++exteriorReads;
            return {16 + static_cast<int>((x % 31 + z % 29) / 2), {.4F, .5F, .3F, 1.F}};
        }
    } plot;
    const auto terrain = TerrainViews::from_source(plot);
    PatchRecorder sink;
    sink.stockOnly = false;
    DistantTerrain range(sink, DistantLod::fine);
    constexpr ColumnCoord left{19, 19}, right{20, 19};
    const Vec3 eye{(19 * kColumnWidth + 4) * kWorldVoxelSize, 10.F,
                   (19 * kColumnWidth + 4) * kWorldVoxelSize};
    const auto patch = containing_patch(eye);
    settle(terrain, range, sink, eye, 1800);
    ASSERT_EQ(sink.counts.at(patch), fineVertices);

    const auto rebuild = [&](std::size_t expectedReads) {
        const auto before = plot.exteriorReads;
        const auto mesh = range.detail_bridges(terrain);
        EXPECT_EQ(plot.exteriorReads - before, expectedReads);
        const auto x = right.x * kColumnWidth;
        const auto z = right.z * kColumnWidth;
        return std::count_if(mesh.begin(), mesh.end(), [&](const auto &vertex) {
            return voxel(vertex.position.x) == x && voxel(vertex.position.z) > z &&
                   voxel(vertex.position.z) < z + kColumnWidth;
        });
    };

    range.detail_published(left);
    EXPECT_GT(rebuild(4 * kColumnWidth), 0);
    range.detail_published(right);
    EXPECT_EQ(rebuild(3 * kColumnWidth), 0); // No wall between two detailed columns.
    range.detail_removed(right);
    EXPECT_GT(rebuild(0), 0); // Restore the edge without rereading immutable terrain.

    const auto shifted = eye + Vec3{2 * patchCells * kWorldVoxelSize, 0, 0};
    settle(terrain, range, sink, shifted, 1800);
    ASSERT_EQ(sink.counts.at(patch), kDistantColumnsPerPatch * kDistantColumnVertices);
    EXPECT_GT(rebuild(0), 0); // Same patch key, new coarse representation.

    range.detail_removed(left);
    EXPECT_TRUE(range.detail_bridges(terrain).empty());
    range.detail_published(left);
    EXPECT_GT(rebuild(4 * kColumnWidth), 0); // Eviction releases all four profiles.
}

TEST(DistantTerrain, AlternateProviderRendersSignedAssetWithClippedPartialColumns) {
    const ElevatedPlot plot;
    const auto terrain = TerrainViews::from_source(plot);
    PatchRecorder sink;
    sink.stockOnly = false;
    sink.keepMeshes = true;
    DistantTerrain range(sink, DistantLod::fine);
    settle(terrain, range, sink, {}, 24);
    ASSERT_EQ(sink.meshes.size(), 4u);
    const auto bounds = plot.bounds();
    for (const auto &[key, vertices] : sink.meshes) {
        ASSERT_FALSE(vertices.empty());
        EXPECT_FALSE(sink.active.at(key).empty());
        for (const auto &v : vertices) {
            EXPECT_GE(voxel(v.position.x), bounds.min.x);
            EXPECT_GE(voxel(v.position.z), bounds.min.z);
            EXPECT_LE(voxel(v.position.x), bounds.max.x);
            EXPECT_LE(voxel(v.position.z), bounds.max.z);
            EXPECT_EQ(voxel(v.position.y), 6);
            EXPECT_GT(v.normal.y, 0.F);
        }
    }
}
} // namespace
