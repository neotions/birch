#include "../app/world_route.hpp"
#include "birch/garden.hpp"
#include "birch/world_scene.hpp"
#include <gtest/gtest.h>
#include <set>
#include <thread>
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

TEST(StarterRidge, WalksUpEmberRoadAndDownTheSouthernApproach) {
    WorldPlay play;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(15);
    while (!play.ready() && std::chrono::steady_clock::now() < deadline) {
        play.pump();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    ASSERT_TRUE(play.ready());
    std::set<std::string_view> crops;
    for (const auto &figure : play.figures())
        if (figure.gardenHalf)
            crops.insert(figure.name);
    EXPECT_EQ(crops.size(), 6u);
    std::set<Animal> animals;
    for (const auto &npc : play.definition().npcs())
        if (npc.animal != Animal::human)
            animals.insert(npc.animal);
    EXPECT_EQ(animals.size(), 5u);
    auto landmarks = play.definition().landmarks();
    std::vector<app::WorldRouteStop> stops;
    for (auto cell : landmarks[2].waypoints)
        stops.push_back({app::road_feet(cell), {}});
    auto back = landmarks.back().waypoints;
    for (auto i = back.rbegin(); i != back.rend(); ++i)
        stops.push_back({app::road_feet(*i), {}});
    app::WorldRoute route(stops);
    float peak = play.position().y;
    for (size_t i = 0; i < 20000 && !route.finished(); ++i) {
        play.pump();
        route.step(play);
        peak = std::max(peak, play.position().y);
        if (i % 4 == 0)
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    EXPECT_TRUE(route.finished());
    EXPECT_NEAR(peak - play.definition().spawn().y, 18.F, .5F);
    EXPECT_LT(length(play.position() - play.definition().spawn()), .4F);
}

TEST(BiomeRelief, OffRoadPatchesHaveDistinctSlopes) {
    WorldDefinition world;
    // Average absolute rise over eight cells in both directions across
    // 64-cell patches. Broad bands permit local detail and seed tuning.
    auto relief = [&](int west, int north) {
        int rise = 0;
        for (int z = north; z < north + 64; z += 4)
            for (int x = west; x < west + 64; x += 4) {
                const int h = world.ground_height(x, z);
                rise += std::abs(h - world.ground_height(x + 8, z)) +
                        std::abs(h - world.ground_height(x, z + 8));
            }
        return static_cast<float>(rise) / 512;
    };
    for (auto [x, z] : {std::pair{622, 822}, std::pair{772, 727}}) {
        EXPECT_GT(relief(x, z), 1.F);
        EXPECT_LT(relief(x, z), 3.F);
    }
    for (auto [x, z] : {std::pair{702, 1402}, std::pair{862, 1442}})
        EXPECT_LT(relief(x, z), .8F);
    for (auto [x, z] : {std::pair{1392, 932}, std::pair{1462, 822}})
        EXPECT_GT(relief(x, z), 3.F);
    EXPECT_EQ(world.pond_depth(978, 1183), 20);
    EXPECT_EQ(world.ground_height(925, 1183), kPondSurface);
    EXPECT_EQ(world.ground_height(1031, 1183), kPondSurface);
    EXPECT_GT(world.ground_height(1040, 1183), world.ground_height(916, 1183));
}

TEST(BiomeTraversal, ForestFenAndPondApproachesRemainWalkable) {
    WorldPlay play;
    const auto spawn = play.definition().spawn() / kWorldVoxelSize;
    EXPECT_LT(std::hypot(spawn.x - 1024.F, spawn.z - 1024.F), kColumnWidth);
    for (const auto index : {0u, 1u, 3u}) {
        const auto &landmark = play.definition().landmarks()[index];
        play.teleport(play.definition().spawn());
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(15);
        while (!play.ready() && std::chrono::steady_clock::now() < deadline) {
            play.pump();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        ASSERT_TRUE(play.ready());
        std::vector<app::WorldRouteStop> stops;
        for (const auto cell : landmark.waypoints)
            stops.push_back({app::road_feet(cell), {}});
        stops.back().landmark = landmark.name;
        app::WorldRoute route(std::move(stops));
        for (int tick = 0; tick < 16000 && !route.finished(); ++tick) {
            play.pump();
            route.step(play);
            if (tick % 4 == 0)
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        ASSERT_TRUE(route.finished()) << landmark.name;
    }
}
