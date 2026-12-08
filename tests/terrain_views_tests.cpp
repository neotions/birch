#include "../games/birch_demo/demo_worlds.hpp"
#include "birch/terrain_views.hpp"
#include "birch/world_scene.hpp"

#include <array>
#include <gtest/gtest.h>
#include <limits>

namespace birch {
namespace {
using namespace birch_demo;

TEST(TerrainViewsTest, LaboratoryBasinHasSeparateNavigationRoofAndExactReads) {
    const DemoWorldDefinition lab{WorldMode::laboratory};
    const TerrainViews terrain{lab};
    std::array<CartographicSample, 1> tile{};
    terrain.map_tile(CartographicLayer::navigation, {90, 54, 1, 1, 1, 1}, tile);

    EXPECT_EQ(terrain.exterior_coverage(), ExteriorCoverage::baseTerrainWaterAndShell);
    EXPECT_EQ(tile[0].height, 11);
    EXPECT_EQ(terrain.exterior(90, 54).height, 35);
    const auto at = [&](int y) { return terrain.base_cell({90, y, 54}); };
    EXPECT_EQ(at(3).status, CellStatus::resident);
    EXPECT_TRUE(lab.materials()[at(3).material].solid);
    EXPECT_TRUE(lab.materials()[at(4).material].liquid);
    EXPECT_TRUE(lab.materials()[at(10).material].liquid);
    EXPECT_EQ(at(11).material, 0);
    EXPECT_EQ(at(33).material, 0);
    EXPECT_TRUE(lab.materials()[at(34).material].solid);
    EXPECT_EQ(terrain.exterior(90, 54).color, lab.materials()[at(34).material].color);
    EXPECT_EQ(at(35).status, CellStatus::resident);
    EXPECT_EQ(at(35).material, 0);
    EXPECT_EQ(at(64).status, CellStatus::outsideWorld);
    // Under the movable partition, terrain is air even when its separate
    // dynamic shape is closed. This API is not a sweep or a contact query.
    const auto partitionHole = terrain.base_cell({96, 15, 100});
    EXPECT_EQ(partitionHole.status, CellStatus::resident);
    EXPECT_EQ(partitionHole.material, 0);
    // Outside the lab shell its base is a bare floor, not an infinite roof.
    EXPECT_EQ(terrain.exterior(1, 1).height, 12);
}

TEST(TerrainViewsTest, OutdoorNavigationTilePreservesSamplePositionsAndAuthoredColor) {
    const DemoWorldDefinition peaceful{WorldMode::peaceful};
    const TerrainViews terrain{peaceful};
    const MapTileRequest request{kWorldSceneCenter - 28, kWorldSceneCenter + 97, 53, 69, 7, 5};
    std::array<CartographicSample, 35> tile{};
    terrain.map_tile(CartographicLayer::navigation, request, tile);
    EXPECT_EQ(terrain.exterior_coverage(), ExteriorCoverage::baseTerrainAndWater);
    for (int z = 0; z < 5; ++z)
        for (int x = 0; x < 7; ++x) {
            const auto wx = request.x + ((2 * x + 1) * 53) / 14;
            const auto wz = request.z + ((2 * z + 1) * 69) / 10;
            const auto author = peaceful.navigation_surface(wx, wz);
            const auto &actual = tile[static_cast<std::size_t>(z * 7 + x)];
            EXPECT_EQ(actual.height, author.height);
            EXPECT_EQ(actual.color, author.color);
            EXPECT_EQ(terrain.exterior(wx, wz).height, author.height);
        }
}

// New authored source using the very same reader available to the renderer:
// point the recipe at a different X and the overhang moves. No WorldMode value.
struct RiverBridge {
    int bridgeX;
    mutable int tileReads{}; // Single-threaded fixture.
    WorldBounds bounds() const { return {{-8, 0, -4}, {8, 16, 4}}; }
    ExteriorCoverage exterior_coverage() const { return ExteriorCoverage::baseTerrainWaterAndShell; }
    CellRead base_cell(CellCoord cell) const {
        if (cell.x == 7 && cell.z == 3)
            return {CellStatus::unloaded, {}}; // Even though a separate overview exists.
        const bool solid = cell.y == 0 || (cell.x == bridgeX && cell.y == 5);
        const MaterialId material = solid ? 1 : cell.y < 3 ? 2 : 0;
        return {CellStatus::resident, material};
    }
    void map_tile(CartographicLayer, const MapTileRequest &tile,
                  std::span<CartographicSample> out) const {
        ++tileReads;
        std::fill(out.begin(), out.end(), CartographicSample{3, {0, .2F, .4F, 1}});
        EXPECT_EQ(out.size(), static_cast<std::size_t>(tile.columns * tile.rows));
    }
    ExteriorSample exterior(std::int64_t x, std::int64_t) const {
        return x == bridgeX ? ExteriorSample{6, {.4F, .3F, .2F, 1}}
                            : ExteriorSample{3, {0, .2F, .4F, 1}};
    }
};

TEST(TerrainViewsTest, ShiftAuthoredBridgeWithoutChangingTheReaderOrRenderer) {
    for (int x : {-3, 2}) {
        const RiverBridge fixture{x};
        const auto terrain = TerrainViews::from_source(fixture);
        std::array<CartographicSample, 16> map{};
        terrain.map_tile(CartographicLayer::navigation, {-8, -4, 16, 8, 4, 4}, map);
        EXPECT_EQ(fixture.tileReads, 1);
        EXPECT_EQ(map[0].height, 3);
        EXPECT_EQ(terrain.exterior(x, 1).height, 6);
        EXPECT_EQ(terrain.exterior(x + 1, 1).height, 3);
        EXPECT_EQ(terrain.base_cell({x, 2, 1}).material, 2);
        EXPECT_EQ(terrain.base_cell({x, 4, 1}).material, 0);
        EXPECT_EQ(terrain.base_cell({x, 5, 1}).material, 1);
        EXPECT_EQ(terrain.base_cell({x + 1, 5, 1}).material, 0);
        EXPECT_EQ(terrain.base_cell({7, 5, 3}).status, CellStatus::unloaded);
        EXPECT_EQ(terrain.base_cell({8, 5, 3}).status, CellStatus::outsideWorld);
    }
}

TEST(TerrainViewsTest, RejectInvalidOrOutsideRequestsBeforeWriting) {
    const RiverBridge fixture{0};
    const auto terrain = TerrainViews::from_source(fixture);
    std::array<CartographicSample, 1> tile{{{77, {}}}};
    const auto read = [&](MapTileRequest request) {
        terrain.map_tile(CartographicLayer::navigation, request, tile);
    };
    EXPECT_THROW(read({7, 0, 2, 1, 1, 1}), std::out_of_range);
    EXPECT_THROW(read({0, 0, std::numeric_limits<std::int64_t>::max(), 1, 1, 1}), std::out_of_range);
    EXPECT_THROW(read({0, 0, 1, 1, 2, 2}), std::invalid_argument);
    EXPECT_THROW(read({0, 0, 1, 1, 0, 1}), std::invalid_argument);
    EXPECT_THROW(static_cast<void>(terrain.exterior(-9, 0)), std::out_of_range);
    EXPECT_EQ(fixture.tileReads, 0);
    EXPECT_EQ(tile[0].height, 77);
    read({7, 3, 1, 1, 1, 1});
    EXPECT_EQ(fixture.tileReads, 1);
}

} // namespace
} // namespace birch
