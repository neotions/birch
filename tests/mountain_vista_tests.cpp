#include "../games/birch_demo/demo_world_play.hpp"
#include "../games/birch_demo/mountain_vista_zipline_layout.hpp"
#include "../games/birch_demo/mountain_vista_airfield_layout.hpp"
#include "../app/world_route.hpp"
#include "birch/terrain_views.hpp"
#include "birch/world_scene.hpp"

#include <gtest/gtest.h>
#include <numbers>
#include <set>
#include <thread>

namespace {
using namespace birch;
using namespace birch_demo;

TEST(MountainVista, HasItsOwnFiniteBoundsAndSharedTerrainSamples) {
    const DemoWorldDefinition vista(WorldMode::mountainVista), peaceful, mini(WorldMode::mini),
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
    EXPECT_FALSE(birch_demo::is_xtreme(vista));
    ASSERT_EQ(vista.landmarks().size(), 7U);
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

TEST(MountainVista, MeadowCabinAndAirfieldHaveWalkableGradeAndClearRunway) {
    const DemoWorldDefinition vista(WorldMode::mountainVista);
    const auto solid = [&](CellCoord cell) { return vista.materials()[vista.material(cell)].solid; };
    const auto name = [&](CellCoord cell) { return vista.materials()[vista.material(cell)].name; };
    EXPECT_EQ(vista.landmarks()[3].name,"Meadow Cabin");
    EXPECT_EQ(vista.landmarks()[4].name,"Meadow Runway");
    EXPECT_EQ(vista.landmarks()[5].name,"Ravine Crossing");
    // A person can enter through the front and stand fully under the gable.
    for (int z = 2643; z >= 2619; --z)
        for (int dy = 0; dy <= 5; ++dy)
            EXPECT_FALSE(solid({2158,294+dy,z})) << z << ' ' << dy;
    EXPECT_EQ(name({2158,293,2619}),"world:floorboard");
    EXPECT_EQ(name({2135,299,2621}),"world:glass");
    EXPECT_EQ(name({2158,314,2620}),"world:roof");
    const auto lo = vista_airfield::runwayMin, hi = vista_airfield::runwayMax;
    EXPECT_GT(static_cast<float>(hi.z-lo.z) * kWorldVoxelSize, 120.F);
    // Ground is flat across the full graded runway. Verify beyond the old strip.
    for (auto z = lo.z; z < hi.z; z += 3)
        for (auto x = lo.x; x < hi.x; x += 3) {
            EXPECT_EQ(vista.ground_height(x,z),294);
            EXPECT_TRUE(solid({x,293,z}));
            for (int y = 294; y < 308; ++y)
                EXPECT_FALSE(solid({x,y,z})) << x << ' ' << y << ' ' << z;
        }
    EXPECT_EQ(name({2254,293,lo.z+4}),"world:vista-scree");
    EXPECT_EQ(name({2246,293,2496}),"world:vista-trail");
    EXPECT_EQ(name({2218,293,2496}),"world:ground");
}

TEST(MountainVista, SouthDepartureHasClearTerrainForAGentleClimb) {
    const DemoWorldDefinition vista(WorldMode::mountainVista);
    const auto park = vista_airfield::parkingFeet;
    const auto threshold = vista_airfield::runwayMax.z;
    EXPECT_NEAR(vista_airfield::parkingHeading, std::numbers::pi_v<float>, .001F);
    for (auto z = threshold; z <= park.z + 540; z += 6) {
        const auto width = std::min<std::int64_t>(60, 10 + (z - threshold) / 4);
        const auto y = park.y + 16 + (z - threshold) / 14; // 5.3m at the runway lip, ~6% climb.
        for (auto x = park.x - width; x <= park.x + width; x += 3) {
            EXPECT_LT(vista.ground_height(x,z), y - 4) << x << ',' << z;
            for (auto dy = -2; dy <= 3; ++dy) {
                const auto m = vista.material({x,y+dy,z});
                EXPECT_FALSE(vista.materials()[m].solid) << x << ',' << (y+dy) << ',' << z;
            }
        }
    }
    EXPECT_LT(vista.ground_height(park.x,threshold+105), park.y-30);
}

TEST(MountainVista, HighlandsHaveWetAndDryHabitatsAndStreamableWildlife) {
    const DemoWorldDefinition vista(WorldMode::mountainVista);
    const auto at = [&](CellCoord p) { return vista.materials()[vista.material(p)]; };
    const TerrainViews terrain{vista};
    constexpr CellCoord tarn{2250,107,3410};
    EXPECT_LT(vista.ground_height(tarn.x,tarn.z), 83);
    EXPECT_GT(vista.pond_depth(tarn.x,tarn.z), 24);
    EXPECT_TRUE(at({tarn.x,tarn.y-1,tarn.z}).liquid);
    EXPECT_FALSE(at(tarn).liquid);
    EXPECT_EQ(terrain.exterior(tarn.x,tarn.z).height, tarn.y);
    EXPECT_EQ(vista.navigation_surface(tarn.x,tarn.z).height, tarn.y);
    ASSERT_GE(vista.residents().size(), 100U);
    std::set<std::string_view> species;
    for (const auto &resident : vista.residents()) {
        species.insert(resident.name);
        EXPECT_TRUE(vista.bounds().contains(resident.home));
        EXPECT_TRUE(vista.bounds().contains(resident.destination));
        EXPECT_FALSE(resident.model.empty());
        EXPECT_FALSE(at(resident.home).solid);
        if (resident.name == "Brook trout") {
            EXPECT_TRUE(at(resident.home).liquid);
            EXPECT_TRUE(at(resident.destination).liquid);
        }
    }
    for (const auto name : {"White-tailed deer","Red squirrel","Snowshoe hare","Spruce grouse",
                            "Common raven","Brook trout","Moose"})
        EXPECT_TRUE(species.contains(name)) << name;
    RecordProperty("wildlife_authored", static_cast<int>(vista.residents().size()));

    // Twelve separated columns sample the cool forest slope, hardwood valley
    // and rocky alpine transition. All representations share the exact root.
    std::set<std::string_view> flora;
    std::size_t roots = 0, peak = 0;
    for (const auto p : {CellCoord{1700,0,3170},CellCoord{1850,0,3400},CellCoord{1920,0,3550},
             CellCoord{2090,0,3200},CellCoord{2010,0,3560},CellCoord{2460,0,3320},
             CellCoord{2540,0,3540},CellCoord{1880,0,2700},CellCoord{2110,0,2950},
             CellCoord{1720,0,2850},CellCoord{2680,0,2850},CellCoord{2860,0,2950}}) {
        const auto key = columnOf(p);
        const auto chunk = build_column(vista,key,24U * 1024U * 1024U);
        EXPECT_LE(chunk.plants.size(),vista.plant_capacity());
        roots += chunk.plants.size();
        peak = std::max(peak,chunk.plants.size());
        for (const auto &plant : chunk.plants) {
            flora.insert(plant.name);
            EXPECT_EQ(columnOf(plant.root), key);
            const auto material = chunk.material_at(plant.root);
            EXPECT_EQ(vista.plant_owner(plant.root,material),plant.root);
        }
    }
    EXPECT_GT(roots,300U);
    EXPECT_GE(flora.size(),6U);
    EXPECT_TRUE(flora.contains("Spruce tree"));
    EXPECT_TRUE(flora.contains("Yellow birch"));
    RecordProperty("sampled_flora_roots",static_cast<int>(roots));
    RecordProperty("sampled_peak_roots_per_column",static_cast<int>(peak));
}
TEST(MountainVista, RavineReallyDropsBetweenTheCablePlatforms) {
    using namespace vista_zipline;
    const DemoWorldDefinition vista(WorldMode::mountainVista);
    const auto solid = [&](CellCoord cell) { return vista.materials()[vista.material(cell)].solid; };
    for (const auto feet : {boardingFeet,exitFeet}) {
        EXPECT_EQ(vista.ground_height(feet.x,feet.z),feet.y);
        EXPECT_TRUE(solid({feet.x,feet.y-1,feet.z}));
        for (int y = 0; y <= 6; ++y)
            EXPECT_FALSE(solid({feet.x,feet.y+y,feet.z}));
    }
    const auto displacement = world_position(landingAnchor)-world_position(launchAnchor);
    EXPECT_NEAR(length(displacement),83.6F,.15F);
    EXPECT_GT(displacement.x,80.F);
    EXPECT_GT(-displacement.y,12.F);
    const auto center = (launchAnchor.x+landingAnchor.x)/2;
    EXPECT_LT(vista.ground_height(center,launchAnchor.z),landingAnchor.y-88);
    for (auto x = launchAnchor.x+1; x < landingAnchor.x; ++x) {
        const auto t = static_cast<float>(x-launchAnchor.x) /
                       static_cast<float>(landingAnchor.x-launchAnchor.x);
        const auto y = static_cast<int>(std::floor(std::lerp(static_cast<float>(launchAnchor.y),
            static_cast<float>(landingAnchor.y),t)-8.F-12.F*t*(1.F-t)));
        for (int dz = -1; dz <= 1; ++dz)
            EXPECT_FALSE(solid({x,y,launchAnchor.z+dz})) << x << ' ' << y;
    }
    const auto &returnTrail = vista.landmarks()[6];
    ASSERT_EQ(returnTrail.name,"East Cliff Trail");
    ASSERT_GT(returnTrail.waypoints.size(),4U);
    for (const auto p : returnTrail.waypoints) {
        EXPECT_EQ(vista.ground_height(p.x,p.z),p.y);
        EXPECT_FALSE(solid(p));
    }
}

TEST(MountainVista, RootsOwnPlantsAndSummitHasNoTrees) {
    const DemoWorldDefinition vista(WorldMode::mountainVista);
    const auto ascent = vista.landmarks()[1].waypoints;
    const auto start = columnOf(ascent.front());
    const auto columnBudget = demo_streaming_config(WorldMode::mountainVista).column_bytes;
    std::set<CellCoord> roots;
    bool foundTree = false, foundFlower = false;
    for (const auto offset : {ColumnCoord{0, 0}, ColumnCoord{-1, 0}, ColumnCoord{0, -1}}) {
        const auto key = ColumnCoord{start.x + offset.x, start.z + offset.z};
        const auto chunk = build_column(vista, key, 24U * 1024U * 1024U);
        EXPECT_LT(chunk.storage_bytes(), columnBudget);
        for (const auto &plant : chunk.plants) {
            EXPECT_EQ(columnOf(plant.root), key);
            EXPECT_TRUE(roots.insert(plant.root).second);
            const auto material = chunk.material_at(plant.root);
            EXPECT_EQ(vista.material(plant.root), material);
            EXPECT_EQ(vista.plant_owner(plant.root, material), plant.root);
            foundTree |= plant.name == "Spruce tree" || plant.name == "Yellow birch";
            foundFlower |= plant.name == "Wood fern" || plant.name == "Fireweed" ||
                           plant.name == "Wood sorrel";
        }
    }
    EXPECT_TRUE(foundTree);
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
    DemoWorldPlay play(WorldMode::mountainVista);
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
        if (stale == 160U) {
            const auto data = play.terrain().stats();
            const auto position = play.position();
            const auto target = route.target();
            auto direction = target - position;
            direction.y = 0.F;
            direction = normalized(direction);
            std::cerr << "Vista route awaiting " << route.stop() << ": ";
            for (int i = -4; i <= 12; ++i) {
                const auto q = (position + direction * (static_cast<float>(i) * kWorldVoxelSize))
                               / kWorldVoxelSize;
                const auto x = std::int64_t{static_cast<int>(std::floor(q.x))};
                const auto z = std::int64_t{static_cast<int>(std::floor(q.z))};
                std::cerr << " [" << x << ',' << z << ":"
                          << play.definition().ground_height(x,z) << "/"
                          << play.terrain().collision_ready(columnOf({x,0,z})) << ']';
            }
            std::cerr << " target " << target.x << ',' << target.y << ',' << target.z
                      << " stalls=" << data.collision_stalls << " pending=" << data.pending_jobs
                      << " cpu=" << data.resident_bytes << std::endl;
        }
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
    const DemoWorldDefinition vista(WorldMode::mountainVista);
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
    DemoWorldPlay play(WorldMode::mountainVista);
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

TEST(MountainVista, WalksFromDeckThroughCabinDoorAndOntoTheRunway) {
    DemoWorldPlay play(WorldMode::mountainVista);
    const auto deadline = std::chrono::steady_clock::now()+std::chrono::seconds(25);
    while (!play.ready() && std::chrono::steady_clock::now() < deadline) {
        play.pump();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    ASSERT_TRUE(play.ready());
    std::vector<app::WorldRouteStop> stops;
    const std::array<CellCoord,8> route{{{2220,294,2711},{2220,294,2690},{2212,294,2670},
        {2158,294,2642},{2158,294,2620},{2158,294,2642},{2202,294,2657},{2247,294,2657}}};
    for (const auto p : route)
        stops.push_back({app::road_feet(p),{},p == route[4] ? "Cabin interior" : ""});
    app::WorldRoute walk(std::move(stops));
    while (!walk.finished() && std::chrono::steady_clock::now() < deadline) {
        const auto before = play.position();
        play.pump();
        for (int i = 0; i < 6 && !walk.finished(); ++i)
            walk.step(play);
        if (lengthSquared(play.position()-before) < .000001F)
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    ASSERT_TRUE(walk.finished()) << "stop " << walk.stop() << ", feet " << play.position().x << ' '
                                 << play.position().y << ' ' << play.position().z;
    ASSERT_EQ(walk.visited().size(),1U);
    EXPECT_EQ(walk.visited().front(),"Cabin interior");
    EXPECT_LT(length(play.position()-app::road_feet(route.back())),.45F);
}

TEST(MountainVista, RegularWalkUsesTheDeckGapAndReturnsFromTheValley) {
    DemoWorldPlay play(WorldMode::mountainVista);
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
