#include "../app/world_route.hpp"
#include "birch/terrain_views.hpp"
#include "birch/world_scene.hpp"

#include <gtest/gtest.h>
#include <numbers>
#include <set>
#include <thread>

namespace {
using namespace birch;

TEST(MountainVista, HasItsOwnFiniteBoundsAndSharedTerrainSamples) {
    const WorldDefinition vista(WorldMode::mountainVista), peaceful, mini(WorldMode::mini),
        xtreme(WorldMode::xtreme);
    const TerrainViews terrain{vista};
    EXPECT_EQ(vista.bounds().max, (CellCoord{4096, 1024, 4096}));
    EXPECT_EQ(peaceful.bounds().max, kWorldSceneBounds.max);
    EXPECT_EQ(mini.bounds().max, kWorldSceneBounds.max);
    EXPECT_EQ(xtreme.bounds().max, kXtremeBounds.max);
    EXPECT_TRUE(peaceful.has_garden());
    EXPECT_TRUE(mini.has_garden());
    EXPECT_FALSE(xtreme.has_garden());
    EXPECT_FALSE(vista.has_garden());
    EXPECT_FALSE(vista.amplified());
    ASSERT_EQ(vista.landmarks().size(), 3U);
    const auto ascent = vista.landmarks()[1].waypoints;
    const auto descent = vista.mountain_return();
    ASSERT_GT(ascent.size(), 2U);
    ASSERT_GT(descent.size(), 2U);
    EXPECT_EQ(ascent.front(), descent.back());
    EXPECT_EQ(ascent.back(), descent.front());
    EXPECT_GT((ascent.back().y - ascent.front().y) * kWorldVoxelSize, 150.F);
    EXPECT_EQ(vista.ground_height(4096, 10), 0);
    EXPECT_EQ(vista.pond_depth(ascent.front().x, ascent.front().z), 0);
    // The saddle must be an open pass, not a trench the width of its tread.
    const auto saddle = vista.landmarks().front().waypoints.back();
    for (const auto offset : {-32, 32})
        EXPECT_LT(std::abs(vista.ground_height(saddle.x + offset, saddle.z) - saddle.y), 15);
    for (const auto route : {ascent, descent, vista.landmarks()[2].waypoints})
        for (const auto cell : route) {
            EXPECT_EQ(vista.ground_height(cell.x, cell.z), cell.y) << cell.x << ',' << cell.z;
            EXPECT_EQ(terrain.exterior(cell.x, cell.z).height, cell.y);
            EXPECT_TRUE(vista.materials()[vista.material({cell.x, cell.y - 1, cell.z})].solid);
            EXPECT_FALSE(vista.materials()[vista.material(cell)].solid);
        }
}

TEST(MountainVista, RootsOwnPlantsAndSummitHasNoTrees) {
    const WorldDefinition vista(WorldMode::mountainVista);
    const auto ascent = vista.landmarks()[1].waypoints;
    const auto start = columnOf(ascent.front());
    std::set<CellCoord> roots;
    bool foundSpruce = false, foundFlower = false;
    for (const auto offset : {ColumnCoord{0, 0}, ColumnCoord{-1, 0}, ColumnCoord{0, -1}}) {
        const auto key = ColumnCoord{start.x + offset.x, start.z + offset.z};
        const auto chunk = build_column(vista, key, 24U * 1024U * 1024U);
        EXPECT_LT(chunk.storage_bytes(), 8U * 1024U * 1024U);
        for (const auto &plant : chunk.plants) {
            EXPECT_EQ(columnOf(plant.root), key);
            EXPECT_TRUE(roots.insert(plant.root).second);
            const auto material = chunk.material_at(plant.root);
            EXPECT_EQ(vista.material(plant.root), material);
            EXPECT_EQ(vista.plant_owner(plant.root, material), plant.root);
            foundSpruce |= plant.name == "Spruce tree";
            foundFlower |= plant.name == "Heather";
        }
    }
    EXPECT_TRUE(foundSpruce);
    EXPECT_TRUE(foundFlower);
    const auto summit = build_column(vista, columnOf(ascent.back()), 24U * 1024U * 1024U);
    EXPECT_LT(summit.storage_bytes(), 8U * 1024U * 1024U);
    EXPECT_TRUE(summit.plants.empty());
    const CellCoord granite{ascent.back().x, ascent.back().y, ascent.back().z - 45};
    const auto h = vista.ground_height(granite.x, granite.z);
    EXPECT_EQ(vista.materials()[vista.material({granite.x, h - 1, granite.z})].name,
              "world:vista-granite");
}

TEST(MountainVista, JoltCharacterDescendsAndToursTheGraniteHighlands) {
    WorldPlay play(WorldMode::mountainVista);
    auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(90);
    while (!play.ready() && std::chrono::steady_clock::now() < deadline) {
        play.pump();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    ASSERT_TRUE(play.ready());
    EXPECT_FALSE(play.plot_visible());
    const auto home = play.position();
    auto peak = home.y;
    auto valley = home.y;
    app::WorldRoute route(app::landmark_route(play.definition()), true);
    std::size_t stale = 0;
    while (!route.finished() && std::chrono::steady_clock::now() < deadline) {
        const auto before = play.position();
        play.pump();
        for (int i = 0; i < 4 && !route.finished(); ++i)
            route.step(play);
        peak = std::max(peak, play.position().y);
        valley = std::min(valley, play.position().y);
        if (lengthSquared(play.position() - before) < .000001F) {
            ++stale;
            // Yield to generation as fast fixed-tick replay reaches the streaming boundary.
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        } else
            stale = 0;
        ASSERT_LT(stale, 2800U) << "stop " << route.stop() << " position " << play.position().x
                                << ',' << play.position().y << ',' << play.position().z;
    }
    ASSERT_TRUE(route.finished()) << "stop " << route.stop() << '/' << route.size();
    ASSERT_EQ(route.visited().size(), 3U);
    EXPECT_EQ(route.visited()[0], "Valley Trailhead");
    EXPECT_EQ(route.visited()[1], "Granite Saddle");
    EXPECT_EQ(route.visited()[2], "Summit Cairn");
    EXPECT_GT(peak - valley, 150.F);
    EXPECT_GT(home.y - valley, 65.F);
    EXPECT_LT(length(play.position() - home), .5F);
}

TEST(MountainVista, DeckHasARealHorizonInEveryCompassSector) {
    const WorldDefinition vista(WorldMode::mountainVista);
    const auto eye = (vista.spawn() + kWorldEyeOffset) / kWorldVoxelSize;
    const auto rise = [&](float angle, int distance) {
        const auto x = std::lround(eye.x + std::sin(angle) * static_cast<float>(distance));
        const auto z = std::lround(eye.z + std::cos(angle) * static_cast<float>(distance));
        return (static_cast<float>(vista.ground_height(x, z)) - eye.y) /
               static_cast<float>(distance);
    };
    for (int sector = 0; sector < 8; ++sector) {
        const auto angle = std::numbers::pi_v<float> * static_cast<float>(sector) / 4;
        float foreground = -.1F, skyline = -.1F;
        for (int distance = 24; distance <= 240; distance += 8)
            foreground = std::max(foreground, rise(angle, distance));
        // The actual Standard visual range is 450 m at one third metre per cell.
        for (int distance = 248; distance < 1290; distance += 8)
            skyline = std::max(skyline, rise(angle, distance));
        EXPECT_GT(skyline, std::max(.065F, foreground + .035F)) << "sector " << sector;
    }
}

TEST(MountainVista, DeckSpawnsGroundedAndRailStopsTheMotor) {
    WorldPlay play(WorldMode::mountainVista);
    auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(15);
    while (!play.ready() && std::chrono::steady_clock::now() < deadline) {
        play.pump();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    ASSERT_TRUE(play.ready());
    const auto home = play.definition().spawn();
    for (int i = 0; i < 180; ++i)
        play.tick({});
    ASSERT_TRUE(play.grounded());
    EXPECT_NEAR(length(play.position() - home), 0.F, .03F);
    const auto &world = play.definition();
    const auto floor = world.objects().back().bounds;
    EXPECT_GT(home.y - kWorldVoxelSize * world.ground_height(
                      std::lround(home.x / kWorldVoxelSize - .5F),
                      std::lround(home.z / kWorldVoxelSize - .5F)), 1.F);
    const CellCoord pier{2192, 293, 2708};
    EXPECT_EQ(world.materials()[world.material({pier.x, pier.y - 1, pier.z})].name, "world:trim");
    EXPECT_EQ(world.materials()[world.material({pier.x, world.ground_height(pier.x, pier.z),
                                               pier.z})].name, "world:trim");
    for (int i = 0; i < 600; ++i)
        play.tick({{0, 0, -1}});
    ASSERT_TRUE(play.grounded());
    EXPECT_GT(play.position().z, floor.min.z);
    EXPECT_LT(play.position().z, floor.min.z + 1.F);
    EXPECT_NEAR(play.position().y, home.y, .03F);
}

TEST(MountainVista, RegularWalkUsesTheDeckGapAndReturnsFromTheValley) {
    WorldPlay play(WorldMode::mountainVista);
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(45);
    while (!play.ready() && std::chrono::steady_clock::now() < deadline) {
        play.pump();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    ASSERT_TRUE(play.ready());
    const auto route = play.definition().landmarks()[2].waypoints;
    const auto home = play.definition().spawn();
    std::vector<app::WorldRouteStop> stops;
    for (auto cell : route)
        stops.push_back({app::road_feet(cell), {}, cell == route.back() ? "Valley Trailhead" : ""});
    for (auto cell : route | std::views::reverse | std::views::drop(1))
        stops.push_back({app::road_feet(cell), {}});
    stops.push_back({home, {}, "Observation Deck"});
    app::WorldRoute walk(std::move(stops));
    int ungroundedTicks = 0, longestAir = 0;
    while (!walk.finished() && std::chrono::steady_clock::now() < deadline) {
        const auto before = play.position();
        play.pump();
        for (int i = 0; i < 6 && !walk.finished(); ++i) {
            walk.step(play);
            ungroundedTicks = play.grounded() ? 0 : ungroundedTicks + 1;
            longestAir = std::max(longestAir, ungroundedTicks);
        }
        if (lengthSquared(play.position() - before) < .000001F)
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    ASSERT_TRUE(walk.finished()) << "stop " << walk.stop() << " at " << play.position().x << ','
                                 << play.position().y << ',' << play.position().z;
    ASSERT_EQ(walk.visited().size(), 2U);
    EXPECT_EQ(walk.visited()[0], "Valley Trailhead");
    EXPECT_EQ(walk.visited()[1], "Observation Deck");
    EXPECT_NEAR(length(play.position() - home), 0.F, .36F);
    EXPECT_LT(longestAir, 45) << "the route needs no sustained falls";
}
} // namespace
