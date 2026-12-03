#include "birch/distant_terrain.hpp"

#include <gtest/gtest.h>
#include <cmath>

namespace {
using namespace birch;

struct PatchRecorder final : DistantTerrainSink {
    std::map<ColumnCoord, std::vector<DistantDrawRange>> active;
    std::size_t uploads{}, retirements{};
    void upload_distant(ColumnCoord key, std::span<const DrawVertex> vertices, Aabb bounds) override {
        EXPECT_EQ(vertices.size(), kDistantPatchSide * kDistantPatchSide * kDistantColumnVertices);
        EXPECT_LT(bounds.min.x, bounds.max.x);
        EXPECT_LT(bounds.min.z, bounds.max.z);
        for (const auto &v : vertices) {
            EXPECT_TRUE(finite(v.position));
            EXPECT_GT(v.normal.y, 0);
        }
        EXPECT_FALSE(active.contains(key));
        active[key] = {};
        ++uploads;
    }
    void draw_distant_ranges(ColumnCoord key, std::span<const DistantDrawRange> ranges) override {
        active.at(key).assign(ranges.begin(), ranges.end());
    }
    void remove_distant(ColumnCoord key) noexcept override {
        active.erase(key);
        ++retirements;
    }
    bool includes(ColumnCoord patch, std::uint32_t vertex) const {
        for (const auto range : active.at(patch))
            if (vertex >= range.first && vertex < range.first + range.count)
                return true;
        return false;
    }
};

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
