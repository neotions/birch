#include "../games/birch_demo/demo_worlds.hpp"
#include "../engine/src/terrain_column_input.hpp"

#include <gtest/gtest.h>
#include <cmath>

// An alternate bulk producer, not another WorldMode. A narrow bridge crossing
// two columns exercises the exact same mesh/collider compiler as all demos.
namespace {
using namespace birch;
using namespace birch_demo;
constexpr WorldBounds domain{{0, 0, 0}, {128, 128, 64}};
constexpr CellCoord left{63, 17, 11}, right{64, 17, 11}, sentinel{66, 17, 11};
CellRead bridge(CellCoord p) {
    if (!domain.contains(p)) return {CellStatus::outsideWorld, 0};
    return {CellStatus::resident, static_cast<MaterialId>(p.y < 8 ||
            (p.y == 17 && p.z == 11 && p.x >= 61 && p.x <= 68) ? 1 : 0)};
}
BuiltColumn compile_bridge(ColumnCoord key, const TerrainDeltaSnapshot &snapshot) {
    const auto materials = MaterialRegistry::defaults();
    const auto fill = [&](detail::ColumnField &f, std::vector<ScenePlant> &) {
        f.highest = 18;
        f.uniformBelow = 0;
        for (int z = 0; z < f.side; ++z)
            for (int x = 0; x < f.side; ++x) {
                for (int y = 0; y < f.highest; ++y) {
                    const CellCoord p{f.origin.x + x - 1, y, f.origin.z + z - 1};
                    f.cells[f.index(x, y, z)] = bridge(p).material;
                }
            }
    };
    const auto tint = [&](const detail::ColumnField &, CellCoord, MaterialId m) { return materials[m].color; };
    return detail::compile_column(key, 128, 32, 1, 0, materials, snapshot, 8U << 20,
                                  fill, tint, [](const auto &, SectionMesh &, std::size_t){});
}

// Count the two triangles of the named vertical collar on the old bridge.
// An edit ONLY at x=64 must expose x=63's right face in both output products.
unsigned edge_triangles(const BuiltColumn &col, bool collision) {
    unsigned result = 0;
    const float x = 64 * kWorldVoxelSize;
    for (const auto &section : col.sections) {
        const auto &ids = collision ? section.collisionIndices : section.indices;
        for (std::size_t i = 0; i < ids.size(); i += 3) {
            std::array<Vec3, 3> p;
            for (int j = 0; j < 3; ++j)
                p[j] = section.origin + (collision ? section.collisionVertices.at(ids[i+j])
                                                   : section.vertices.at(ids[i+j]).position);
            const auto center = (p[0] + p[1] + p[2]) * (1.F / 3.F);
            if (std::abs(x-p[0].x) < .0001F && std::abs(x-p[1].x) < .0001F &&
                std::abs(x-p[2].x) < .0001F && center.y > 17*kWorldVoxelSize &&
                center.y < 18*kWorldVoxelSize && center.z > 11*kWorldVoxelSize &&
                center.z < 12*kWorldVoxelSize)
                ++result;
        }
    }
    return result;
}

TEST(BulkTerrainCompiler, NeighborOnlyChangeExposesBothVisibleAndContactFaces) {
    const auto palette = MaterialRegistry::defaults();
    TerrainDeltaSnapshot base;
    const std::array cut{VoxelEdit{right, 0, 1}};
    const auto edited = stage_terrain_edits(base, domain, palette, cut, bridge);
    ASSERT_TRUE(edited);
    const auto before = compile_bridge({0,0}, base);
    const auto after = compile_bridge({0,0}, edited.snapshot);
    EXPECT_EQ(before.material_at(left), 1);
    EXPECT_EQ(after.material_at(left), 1);
    EXPECT_EQ(edge_triangles(before, false), 0U);
    EXPECT_EQ(edge_triangles(before, true), 0U);
    EXPECT_EQ(edge_triangles(after, false), 2U);
    EXPECT_EQ(edge_triangles(after, true), 2U);
    const auto other = compile_bridge({1,0}, edited.snapshot);
    EXPECT_EQ(other.material_at(right), 0);
    EXPECT_EQ(other.material_at(sentinel), 1);
}

TEST(BulkTerrainCompiler, TombstoneAndAHighEditExtendTheSampleEnvelopeWithoutHollowingTheBase) {
    const auto palette = MaterialRegistry::defaults();
    const std::array edits{VoxelEdit{left,0,1}, VoxelEdit{right,0,1}, VoxelEdit{{65,64,11},3,0}};
    const auto stage = stage_terrain_edits({}, domain, palette, edits, bridge);
    ASSERT_TRUE(stage);
    const auto west = compile_bridge({0,0}, stage.snapshot);
    const auto east = compile_bridge({1,0}, stage.snapshot);
    EXPECT_EQ(west.material_at(left), 0);
    EXPECT_EQ(east.material_at(right), 0);
    EXPECT_EQ(east.material_at(sentinel), 1);
    EXPECT_EQ(east.material_at({65,64,11}), 3);
    EXPECT_EQ(east.material_at({65,7,11}), 1);
    EXPECT_EQ(east.material_at({65,80,11}), 0);
}
} // namespace

