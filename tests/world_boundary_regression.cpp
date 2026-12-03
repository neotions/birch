#include "../app/world_route.hpp"
#include "birch/garden.hpp"
#include "birch/world_scene.hpp"
#include <gtest/gtest.h>
#include <set>
#include <thread>
using namespace birch;
namespace {
constexpr int kAuthorOffset = kWorldSceneCenter - 2048;
constexpr int kLastCell = kWorldSceneExtent - 1;
constexpr int kLastColumn = kLastCell / kColumnWidth;
constexpr int kCornerSpawn = kLastCell - 3;
} // namespace

TEST(WorldBoundary, FourMiniColumnsAndLastFullColumn) {
    const auto mini = scene_bounds(true);
    EXPECT_EQ(mini.max.x - mini.min.x, 2 * kColumnWidth);
    EXPECT_EQ(mini.max.z - mini.min.z, 2 * kColumnWidth);
    EXPECT_EQ(mini.max.y, kWorldSceneBounds.max.y);
    EXPECT_TRUE(kWorldSceneBounds.contains({kLastCell, 255, kLastCell}));
    EXPECT_FALSE(kWorldSceneBounds.contains({kWorldSceneExtent, 0, 0}));
    EXPECT_FALSE(kWorldSceneBounds.contains({kWorldSceneCenter, 256, kWorldSceneCenter}));
    WorldDefinition world;
    const CellCoord edge{kLastCell, 5, kLastCell};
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
    EXPECT_EQ(animals.size(), 8u);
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
        const auto before = play.position();
        route.step(play);
        peak = std::max(peak, play.position().y);
        if (i % 4 == 0 && lengthSquared(play.position() - before) < .000001F)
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
        west += kAuthorOffset;
        north += kAuthorOffset;
        int rise = 0;
        for (int z = north; z < north + 64; z += 4)
            for (int x = west; x < west + 64; x += 4) {
                const int h = world.ground_height(x, z);
                rise += std::abs(h - world.ground_height(x + 8, z)) +
                        std::abs(h - world.ground_height(x, z + 8));
            }
        return static_cast<float>(rise) / 512;
    };
    for (auto [x, z] : {std::pair{1100, 1500}, std::pair{1400, 1340}, std::pair{800, 1240}}) {
        EXPECT_GT(relief(x, z), .8F) << x << ',' << z;
        EXPECT_LT(relief(x, z), 3.F);
    }
    for (auto [x, z] : {std::pair{1840, 3020}, std::pair{2020, 3160}, std::pair{1800, 2880}})
        EXPECT_LT(relief(x, z), .8F);
    // The sheltered southern approach has gentler relief than the exposed faces.
    EXPECT_GT(relief(3060, 1830), 1.F);
    EXPECT_LT(relief(3060, 1830), 2.5F);
    for (auto [x, z] : {std::pair{3270, 1350}, std::pair{2872, 1432}})
        EXPECT_GT(relief(x, z), 2.5F);
    EXPECT_EQ(world.pond_depth(2002 + kAuthorOffset, 2207 + kAuthorOffset), 20);
    auto height = [&](int x, int z) {
        return world.ground_height(x + kAuthorOffset, z + kAuthorOffset);
    };
    EXPECT_EQ(height(1949, 2207), kPondSurface);
    EXPECT_EQ(height(2055, 2207), kPondSurface);
    EXPECT_GT(height(2064, 2207), height(1940, 2207));
}

TEST(BiomeTraversal, ForestFenPondAndSpruceApproachesRemainWalkable) {
    WorldPlay play;
    const auto spawn = play.definition().spawn() / kWorldVoxelSize;
    EXPECT_LT(std::hypot(spawn.x - kWorldSceneCenter, spawn.z - kWorldSceneCenter), kColumnWidth);
    for (const auto index : {0u, 1u, 3u, 4u}) {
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
        for (int tick = 0; tick < 26400 && !route.finished(); ++tick) {
            play.pump();
            const auto before = play.position();
            route.step(play);
            if (tick % 4 == 0 && lengthSquared(play.position() - before) < .000001F)
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        ASSERT_TRUE(route.finished()) << landmark.name;
    }
}

TEST(WorldBoundary, FourCornerColumnsBuildAndStream) {
    WorldDefinition definition;
    for (const int x : {0, kLastColumn})
        for (const int z : {0, kLastColumn}) {
            const ColumnCoord column{x, z};
            const auto a = build_column(definition, column), b = build_column(definition, column);
            ASSERT_EQ(a.sections.size(), b.sections.size());
            for (size_t i = 0; i < a.sections.size(); ++i) {
                EXPECT_EQ(a.sections[i].indices, b.sections[i].indices);
                ASSERT_EQ(a.sections[i].vertices.size(), b.sections[i].vertices.size());
                for (size_t j = 0; j < a.sections[i].vertices.size(); ++j) {
                    const auto &v = a.sections[i].vertices[j];
                    ASSERT_EQ(v.position, b.sections[i].vertices[j].position);
                    ASSERT_EQ(v.color, b.sections[i].vertices[j].color);
                }
            }
            CellCoord edge{x ? kLastCell : 0, 0, z ? kLastCell : 0};
            EXPECT_EQ(a.material_at(edge), definition.material(edge));
            ChunkStreamer policy(scene_bounds(false), ColumnRuntimeConfig{}.radii);
            (void)policy.moveObserver(edge);
            EXPECT_EQ(policy.pendingCount(), 9u);
            auto first = policy.takeRequest();
            ASSERT_TRUE(first);
            EXPECT_EQ(first->column, column);
        }
    EXPECT_THROW((void)build_column(definition, {kLastColumn + 1, 0}), std::out_of_range);
    EXPECT_THROW((void)build_column(definition, {-1, 0}), std::out_of_range);
}

TEST(BiomeTraversal, SaddleReturnsFromBirchwoodViaFen) {
    WorldPlay play;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(15);
    while (!play.ready() && std::chrono::steady_clock::now() < deadline) {
        play.pump();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    ASSERT_TRUE(play.ready());
    const auto roads = play.definition().landmarks();
    auto saddle = play.definition().saddle_route();
    std::vector<app::WorldRouteStop> stops;
    for (auto cell : roads[0].waypoints) {
        stops.push_back({app::road_feet(cell), {}});
        if (cell == saddle.front())
            break;
    }
    for (auto cell : saddle.subspan(1))
        stops.push_back({app::road_feet(cell), {}});
    auto fen = roads[1].waypoints;
    auto junction = std::find(fen.begin(), fen.end(), saddle.back());
    ASSERT_NE(junction, fen.end());
    while (junction != fen.begin())
        stops.push_back({app::road_feet(*--junction), {}});
    app::WorldRoute route(std::move(stops));
    bool evicted = false;
    for (int i = 0; i < 24000 && !route.finished(); ++i) {
        play.pump();
        const auto before = play.position();
        route.step(play);
        evicted |= !play.plot_visible();
        ASSERT_GT(play.position().y, 5.F);
        if (i % 4 == 0 && lengthSquared(play.position() - before) < .000001F)
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    EXPECT_TRUE(route.finished());
    EXPECT_TRUE(evicted && play.plot_visible());
    EXPECT_LT(length(play.position() - play.definition().spawn()), .4F);
}

TEST(WorldBoundary, MotorSpawnsOnFarGroundAndReturnsToCrossroads) {
    WorldPlay play;
    auto settle = [&] {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(15);
        while (!play.ready() && std::chrono::steady_clock::now() < deadline) {
            play.pump();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        if (!play.ready())
            return false;
        for (int i = 0; i < 60; ++i) {
            play.pump();
            play.tick({});
        }
        return play.grounded();
    };
    ASSERT_TRUE(settle());
    const auto spawn = play.definition().spawn();
    const CellCoord treeRoot{2075 + kAuthorOffset, 32, 2075 + kAuthorOffset};
    const auto *tree = play.plant_at_root(treeRoot);
    ASSERT_NE(tree, nullptr);
    const auto treeHandle = tree->handle;
    EXPECT_EQ(tree->definition.name, "Birch tree");
    const auto aimed = play.hover(app::road_feet(treeRoot) + Vec3{0, 2.F, -1.F}, {0, 0, 1});
    ASSERT_TRUE(aimed);
    EXPECT_EQ(aimed->entity, treeHandle);
    EXPECT_FALSE(aimed->showPrompt);
    EntityHandle cropHandle;
    for (const auto &figure : play.figures())
        if (figure.gardenHalf) {
            ASSERT_TRUE(figure.entity);
            EXPECT_EQ(play.entities().get(*figure.entity)->tags, kWorldPlantTag);
            if (cropHandle == EntityHandle{})
                cropHandle = *figure.entity;
        }
    ASSERT_TRUE(play.entities().alive(cropHandle));
    const CellCoord last{kCornerSpawn, play.definition().ground_height(kCornerSpawn, kCornerSpawn),
                         kCornerSpawn};
    play.teleport(app::road_feet(last));
    ASSERT_TRUE(settle());
    ASSERT_FALSE(play.plot_visible());
    EXPECT_EQ(play.plant_at_root(treeRoot), nullptr);
    EXPECT_FALSE(play.entities().alive(treeHandle));
    EXPECT_TRUE(play.entities().alive(cropHandle));
    EXPECT_TRUE(play.terrain().collision_ready({kLastColumn, kLastColumn}));
    EXPECT_LT(std::abs(play.position().y - app::road_feet(last).y), .10F);
    play.teleport(spawn);
    ASSERT_TRUE(settle());
    EXPECT_TRUE(play.plot_visible());
    EXPECT_LT(length(play.position() - spawn), .10F);
    tree = play.plant_at_root(treeRoot);
    ASSERT_NE(tree, nullptr);
    EXPECT_EQ(tree->definition.root, treeRoot);
    EXPECT_NE(tree->handle, treeHandle);
    EXPECT_TRUE(play.entities().alive(tree->handle));
    EXPECT_TRUE(play.entities().alive(cropHandle));
}

TEST(WorldLife, WildPlantsAreBoundedAndSeparateFromGarden) {
    WorldDefinition world, second;
    const auto &materials = world.materials();
    std::set<std::string> species;
    std::set<CellCoord> roots;
    // The transition bands are intentionally spared by habitat-specific planting.
    // Sample sizable interior patches in each established habitat.
    for (const auto &[west, north] : {std::pair{1100, 1520}, std::pair{1830, 2960},
                                      std::pair{3250, 1370}, std::pair{1250, -500}}) {
        for (int z = north; z < north + 128; ++z)
            for (int x = west; x < west + 128; ++x) {
                const auto wx = x + kAuthorOffset, wz = z + kAuthorOffset;
                const int height = world.ground_height(wx, wz);
                for (int y = height; y < height + 2; ++y) {
                    const auto id = world.material({wx, y, wz});
                    const auto &material = materials[id];
                    if (!material.name.starts_with("world:wild-"))
                        continue;
                    EXPECT_FALSE(material.solid);
                    EXPECT_EQ(second.material({wx, y, wz}), id);
                    const auto owner = world.plant_owner({wx, y, wz}, id);
                    EXPECT_EQ(owner, (CellCoord{wx, height, wz}));
                    if (owner)
                        roots.insert(*owner);
                    species.insert(material.name);
                }
            }
    }
    EXPECT_EQ(species.size(), 10u);
    EXPECT_LE(roots.size(), 112u); // Four 128 x 128 habitat patches; no flower carpet.
    ASSERT_FALSE(roots.empty());
    const auto root = *roots.begin();
    const auto column = build_column(world, columnOf(root));
    const auto duplicate = build_column(second, columnOf(root));
    EXPECT_EQ(column.plants, duplicate.plants);
    EXPECT_EQ(std::count_if(column.plants.begin(), column.plants.end(),
                            [root](const auto &p) { return p.root == root; }), 1);
    for (const auto &plot : world.plant_positions())
        for (const auto p : plot) {
            const CellCoord feet{
                static_cast<std::int64_t>(p.x / kWorldVoxelSize),
                static_cast<std::int64_t>(std::round(p.y / kWorldVoxelSize)),
                static_cast<std::int64_t>(p.z / kWorldVoxelSize),
            };
            EXPECT_EQ(world.material(feet), MaterialId{0});
        }
}

TEST(WorldLife, FiveNewStructuresHaveSolidFootprints) {
    WorldDefinition world;
    ASSERT_EQ(world.objects().size(), 10u);
    for (const auto &object : world.objects().subspan(5)) {
        const auto point = (object.bounds.min + object.bounds.max) * .5F;
        const CellCoord floor{
            static_cast<std::int64_t>(std::floor(point.x / kWorldVoxelSize)),
            static_cast<std::int64_t>(std::round(object.bounds.min.y / kWorldVoxelSize)),
            static_cast<std::int64_t>(std::floor(point.z / kWorldVoxelSize)),
        };
        EXPECT_TRUE(world.materials()[world.material(floor)].solid) << object.name;
        EXPECT_EQ(build_column(world, columnOf(floor)).material_at(floor), world.material(floor));
    }
}

TEST(WorldBoundary, XtremeUsesTheSameStreamAtFullHeightAndExtent) {
    WorldPlay play(WorldMode::xtreme);
    const auto &world = play.definition();
    ASSERT_TRUE(world.bounds().contains({65535, 511, 65535}));
    ASSERT_FALSE(world.bounds().contains({65536, 0, 65535}));
    ASSERT_TRUE(world.npcs().empty());
    const WorldDefinition second(WorldMode::xtreme);
    int high = 0, low = 512;
    for (int z = 32000; z <= 33024; z += 256)
        for (int x = 32000; x <= 33024; x += 256) {
            const int h = world.ground_height(x, z);
            EXPECT_EQ(h, second.ground_height(x, z));
            high = std::max(h, high);
            low = std::min(h, low);
        }
    EXPECT_GT(high - low, 300);
    for (auto cell : {CellCoord{32768, 0, 32768}, CellCoord{65531, 0, 65531}}) {
        cell.y = world.ground_height(cell.x, cell.z);
        play.teleport(app::road_feet(cell));
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(20);
        while (!play.ready() && std::chrono::steady_clock::now() < deadline) {
            play.pump();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        ASSERT_TRUE(play.ready());
        for (int i = 0; i < 60; ++i)
            play.tick({});
        EXPECT_TRUE(play.grounded());
        EXPECT_FALSE(play.plot_visible());
        auto ray = play.terrain().visible_ray(play.eye(), {0, -1, 0}, 4);
        EXPECT_TRUE(ray.hit);
        --cell.y;
        EXPECT_EQ(play.terrain().resident_material(cell), world.material(cell));
    }
}
