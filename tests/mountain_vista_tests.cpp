#include "../app/world_route.hpp"
#include "birch/world_scene.hpp"

#include <gtest/gtest.h>
#include <thread>
#include <set>

namespace {
using namespace birch;

TEST(MountainVista, HasItsOwnFiniteBoundsAndSharedTerrainSamples) {
    const WorldDefinition vista(WorldMode::mountainVista), peaceful, mini(WorldMode::mini),
        xtreme(WorldMode::xtreme);
    EXPECT_EQ(vista.bounds().max, (CellCoord{4096, 1024, 4096}));
    EXPECT_EQ(peaceful.bounds().max, kWorldSceneBounds.max);
    EXPECT_EQ(mini.bounds().max, kWorldSceneBounds.max);
    EXPECT_EQ(xtreme.bounds().max, kXtremeBounds.max);
    EXPECT_TRUE(peaceful.has_garden());
    EXPECT_TRUE(mini.has_garden());
    EXPECT_FALSE(xtreme.has_garden());
    EXPECT_FALSE(vista.has_garden());
    EXPECT_FALSE(vista.amplified());
    ASSERT_EQ(vista.landmarks().size(), 2U);
    const auto ascent = vista.landmarks().back().waypoints;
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
    for (const auto route : {ascent, descent})
        for (const auto cell : route) {
            EXPECT_EQ(vista.ground_height(cell.x, cell.z), cell.y) << cell.x << ',' << cell.z;
            EXPECT_EQ(vista.distant_surface(cell.x, cell.z).height, cell.y);
            EXPECT_TRUE(vista.materials()[vista.material({cell.x, cell.y - 1, cell.z})].solid);
            EXPECT_FALSE(vista.materials()[vista.material(cell)].solid);
        }
}

TEST(MountainVista, RootsOwnPlantsAndSummitHasNoTrees) {
    const WorldDefinition vista(WorldMode::mountainVista);
    const auto ascent = vista.landmarks().back().waypoints;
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

TEST(MountainVista, JoltCharacterWalksUpAndReturnsByDifferentTrail) {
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
    app::WorldRoute route(app::landmark_route(play.definition()), true);
    std::size_t stale = 0;
    while (!route.finished() && std::chrono::steady_clock::now() < deadline) {
        const auto before = play.position();
        play.pump();
        for (int i = 0; i < 4 && !route.finished(); ++i)
            route.step(play);
        peak = std::max(peak, play.position().y);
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
    ASSERT_EQ(route.visited().size(), 2U);
    EXPECT_EQ(route.visited().front(), "Granite Saddle");
    EXPECT_EQ(route.visited().back(), "Summit Cairn");
    EXPECT_GT(peak - home.y, 150.F);
    EXPECT_LT(length(play.position() - home), .5F);
}
} // namespace
