#include "birch/garden.hpp"
#include "birch/world_scene.hpp"
#include <gtest/gtest.h>
using namespace birch;

TEST(WorldBoundary, FourMiniColumnsAndLastFullColumn) {
    const auto mini = scene_bounds(true);
    EXPECT_EQ(mini.max.x - mini.min.x, 2 * kColumnWidth);
    EXPECT_EQ(mini.max.z - mini.min.z, 2 * kColumnWidth);
    EXPECT_TRUE(kWorldSceneBounds.contains({2047, 127, 2047}));
    EXPECT_FALSE(kWorldSceneBounds.contains({2048, 0, 0}));
    WorldDefinition world;
    const CellCoord edge{2047, 5, 2047};
    EXPECT_EQ(build_column(world, columnOf(edge)).material_at(edge), world.material(edge));
}

TEST(GardenReturn, EvictionPreservesEveryFixedPointGrowthValue) {
    ChunkStreamer stream(scene_bounds(false), {0, 0, 0});
    auto arrive = [&](CellCoord cell) {
        auto retired = stream.moveObserver(cell);
        auto request = stream.takeRequest();
        EXPECT_TRUE(request && stream.markResident(*request));
        return retired;
    };
    const CellCoord home{528, 32, 534};
    arrive(home);
    GardenPlot live({1, 3, 1200, 8}, 6, 0), away = live;
    for (auto *plot : {&live, &away})
        plot->setWatered(0, true, 60);
    EXPECT_EQ(arrive({576, 32, 534}), std::vector<ColumnCoord>{columnOf(home)});
    for (GrowthTick tick = 61; tick <= 1800; ++tick)
        live.advanceTo(tick);
    arrive(home);
    away.advanceTo(1800);
    for (size_t half = 0; half < 2; ++half)
        for (size_t plant = 0; plant < 6; ++plant)
            EXPECT_EQ(away.growthUnits(half, plant), live.growthUnits(half, plant));
    EXPECT_GT(away.stage(0, 0), away.stage(1, 0));
}
