#include "../app/world_map.hpp"

#include <gtest/gtest.h>

#include <atomic>
#include <semaphore>
#include <thread>

namespace birch::app {
namespace {

struct CountingMapSource {
    mutable int reads{};

    WorldBounds bounds() const { return {{0, 0, 0}, {1024, 64, 1024}}; }
    ExteriorCoverage exterior_coverage() const { return ExteriorCoverage::baseTerrainAndWater; }
    CellRead base_cell(CellCoord) const { return {}; }
    ExteriorSample exterior(std::int64_t, std::int64_t) const { return {}; }

    void map_tile(CartographicLayer layer, const MapTileRequest &request,
                  std::span<CartographicSample> out) const {
        ++reads;
        EXPECT_EQ(layer, CartographicLayer::navigation);
        EXPECT_EQ(request.columns, WorldMap::tiles);
        EXPECT_EQ(request.rows, WorldMap::tiles);
        std::ranges::fill(out, CartographicSample{12, {.28F, .34F, .23F, 1.F}});
    }
};

Vec3 at_cells(float x, float z) { return {x * kWorldVoxelSize, 0, z * kWorldVoxelSize}; }

TEST(WorldMapObjectives, FullAndLocalViewsShareNavigationCacheButNotStaleObjectiveState) {
    CountingMapSource source;
    const auto terrain = TerrainViews::from_source(source);
    const auto feet = at_cells(512, 512);
    constexpr Vec3 north{0, 0, -1};
    WorldMap map;
    const std::array landmarks{SceneLandmark{"Test", "Bridge", at_cells(500, 500), {}}};
    map.refresh(terrain, terrain.bounds(), feet, 256, landmarks);
    ASSERT_EQ(source.reads, 1);
    EXPECT_EQ(map.tile(0, 0).elevation, 12.F);

    const std::array first{WorldMapObjective{at_cells(530, 520), "Collect berry"}};
    const auto firstView = map.view(feet, north, first);
    ASSERT_EQ(firstView.markers.size(), 2u);
    EXPECT_EQ(firstView.markers[0].label, "Collect berry");
    EXPECT_EQ(firstView.markers[0].position, map.region().fraction(first[0].position));
    EXPECT_EQ(firstView.markers[1].label, "Bridge");
    DrawList before;
    map.draw_minimap(before, {640, 480}, feet, north, first);
    ASSERT_FALSE(before.vertices.empty());

    // The next objective appears immediately, independent of when terrain refreshes.
    const std::array second{WorldMapObjective{at_cells(900, 512), "Reach the far camp"}};
    const auto secondView = map.view(feet, north, second);
    ASSERT_EQ(secondView.markers.size(), 2u);
    EXPECT_EQ(secondView.markers[0].label, "Reach the far camp");
    EXPECT_GT(secondView.markers[0].position.x, .90F);
    EXPECT_LT(secondView.markers[0].position.x, 1.F);
    EXPECT_NEAR(secondView.markers[0].position.y, .50F, .001F);
    DrawList after;
    map.draw_minimap(after, {640, 480}, feet, north, second);
    // An off-map objective emits one additional diamond to hollow the icon.
    EXPECT_EQ(after.vertices.size(), before.vertices.size() + 6u);
    EXPECT_EQ(map.view(feet, north).markers.size(), 1u);
    EXPECT_EQ(source.reads, 1);

    for (int step = 1; step < 16; ++step)
        map.refresh(terrain, terrain.bounds(), at_cells(512.F + static_cast<float>(step), 512), 256, landmarks);
    EXPECT_EQ(source.reads, 1);
    map.refresh(terrain, terrain.bounds(), at_cells(550, 512), 256, landmarks);
    EXPECT_EQ(source.reads, 2);
}

TEST(WorldMapObjectives, WiderMinimapBringsDistantObjectiveInsideSameHudCard) {
    CountingMapSource source;
    const auto terrain = TerrainViews::from_source(source);
    const auto feet = at_cells(512, 512);
    WorldMap map;
    map.refresh(terrain, terrain.bounds(), feet, 240, {});
    const auto draw = [&](float distance) {
        DrawList ui;
        const std::array targets{WorldMapObjective{at_cells(512 + distance, 512), "Bank"}};
        const auto bottom = map.draw_minimap(ui, {640, 480}, feet, {0, 0, -1}, targets, 2.5F);
        EXPECT_EQ(bottom, 246.F);
        return ui.vertices.size();
    };
    EXPECT_EQ(draw(90), draw(20));
    EXPECT_EQ(draw(145), draw(20) + 6U);
    EXPECT_EQ(source.reads, 1);
}

TEST(WorldMapObjectives, PendingPackedReadKeepsOldMapAndDiscardsWrongAreaAfterTeleport) {
    struct GatedMapSource : CountingMapSource {
        mutable std::atomic<int> requests{0};
        mutable std::binary_semaphore firstReplacementStarted{0}, releaseFirstReplacement{0};

        void map_tile(CartographicLayer, const MapTileRequest &request,
                      std::span<CartographicSample> out) const {
            if (requests.fetch_add(1) == 1) {
                firstReplacementStarted.release();
                (void)releaseFirstReplacement.try_acquire_for(std::chrono::seconds{5});
            }
            std::ranges::fill(out, CartographicSample{
                static_cast<int>(request.x), {.28F, .34F, .23F, 1.F}});
        }
    } source;
    const auto terrain = TerrainViews::from_source(source);
    const auto start = at_cells(128, 128);
    const auto moved = at_cells(320, 128);
    const auto teleported = at_cells(900, 128);
    WorldMap map;
    map.refresh(terrain, terrain.bounds(), start, 256, {});
    map.refresh_background(terrain, terrain.bounds(), moved, 256, {});
    const bool started = source.firstReplacementStarted.try_acquire_for(std::chrono::seconds{2});
    // No fatal assertion while the worker owns the gate: release it even if
    // an expectation fails so the test cannot strand a session on teardown.
    EXPECT_TRUE(started);
    map.refresh_background(terrain, terrain.bounds(), teleported, 256, {});
    EXPECT_EQ(map.region().x, 0);
    EXPECT_EQ(map.tile(0, 0).elevation, 0.F);
    EXPECT_EQ(source.requests.load(), 2);
    source.releaseFirstReplacement.release();

    const auto expected = map_region(terrain.bounds(), teleported, 256);
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds{2};
    while (map.region().x != expected.x && std::chrono::steady_clock::now() < deadline) {
        map.refresh_background(terrain, terrain.bounds(), teleported, 256, {});
        EXPECT_TRUE(map.region().x == 0 || map.region().x == expected.x);
        std::this_thread::sleep_for(std::chrono::milliseconds{1});
    }
    EXPECT_EQ(map.region().x, expected.x);
    EXPECT_EQ(map.tile(0, 0).elevation, static_cast<float>(expected.x));
    EXPECT_EQ(source.requests.load(), 3);
}

TEST(WorldMapObjectives, EdgeProjectionPreservesBearing) {
    const auto nw = map_objective_point({.5F, .5F, 0}, {-2.F, -2.F, 0});
    ASSERT_TRUE(nw);
    EXPECT_TRUE(nw->atEdge);
    EXPECT_NEAR(nw->position.x, nw->position.y, .0001F);
    EXPECT_GT(nw->position.x, 0.F);
    EXPECT_LT(nw->position.x, .1F);

    const auto southeast = map_objective_point({.45F, .4F, 0}, {.72F, .83F, 0});
    ASSERT_TRUE(southeast);
    EXPECT_FALSE(southeast->atEdge);
    EXPECT_EQ(southeast->position, (Vec3{.72F, .83F, 0}));
}

TEST(WorldMapObjectives, MinimapArrowLooksNorthAndFitsAboveHotbarAtSmallSize) {
    CountingMapSource source;
    const auto terrain = TerrainViews::from_source(source);
    const auto feet = at_cells(512, 512);
    WorldMap map;
    map.refresh(terrain, terrain.bounds(), feet, 1024, {});
    DrawList draw;
    draw.text_style = DrawList::TextStyle::modern;
    const auto bottom = map.draw_minimap(draw, {400, 300}, feet, {0, 0, -1});
    ASSERT_TRUE(bottom);
    EXPECT_FLOAT_EQ(*bottom, 204.F);
    EXPECT_TRUE(std::ranges::none_of(draw.vertices, [](const auto &vertex) { return vertex.normal.z == -2.F; }));
    ASSERT_GE(draw.vertices.size(), 16u * 16u * 6u);
    for (const auto &vertex : draw.vertices) {
        EXPECT_GT(vertex.position.x, 222.F); // right of health/attribute cards
        EXPECT_LT(vertex.position.x, 400.F);
        EXPECT_GT(vertex.position.y, 72.F); // below the Map and Bag buttons
        EXPECT_LT(vertex.position.y, 230.F); // leaves a bottom strip for the action bar
    }
    auto arrow = std::span(draw.vertices).last<3>();
    EXPECT_LT(arrow[0].position.y, arrow[1].position.y);
    EXPECT_LT(arrow[0].position.y, arrow[2].position.y);
    DrawList tiny;
    map.draw_minimap(tiny, {300, 220}, feet, {0, 0, -1});
    EXPECT_TRUE(tiny.vertices.empty());
}

} // namespace
} // namespace birch::app
