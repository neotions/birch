#include "../games/birch_demo/demo_world_play.hpp"
#include "../app/world_route.hpp"
#include "birch/garden.hpp"
#include "birch/world_scene.hpp"
#include <gtest/gtest.h>
#include <iostream>
#include <map>
#include <set>
#include <thread>
using namespace birch;
using namespace birch_demo;
namespace {
constexpr int kAuthorOffset = kWorldSceneCenter - 2048;
constexpr int kLastCell = kWorldSceneExtent - 1;
constexpr int kLastColumn = kLastCell / kColumnWidth;
constexpr int kCornerSpawn = kLastCell - 3;

bool wait_for_world(WorldPlay &play) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(15);
    while (!play.ready() && std::chrono::steady_clock::now() < deadline) {
        play.pump();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return play.ready();
}
} // namespace

TEST(BirchPond, WalksWadesSwimsDivesAndWalksOutAtBothBanks) {
    DemoWorldPlay play;
    const auto start = play.definition().landmarks()[3].position;
    play.teleport(start);
    ASSERT_TRUE(wait_for_world(play));
    auto move_until = [&](MotorInput input, auto reached) {
        for (int i = 0; i < 2600; ++i) {
            play.pump();
            const auto before = play.position();
            play.tick(input);
            if (reached())
                return true;
            if (i % 4 == 0 && lengthSquared(play.position() - before) < .000001F)
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return false;
    };
    const MotorInput south{{0, 0, 1}};
    const MotorInput north{{0, 0, -1}};
    auto wading = [&] { return play.water_movement() == WaterMovement::wading; };
    auto swimming = [&] { return play.water_movement() == WaterMovement::swimming; };
    auto dry = [&] { return play.water_movement() == WaterMovement::dry && play.grounded(); };
    ASSERT_TRUE(move_until(south, wading));
    ASSERT_TRUE(move_until(south, swimming));
    ASSERT_TRUE(move_until(south, [&] { return play.position().z > start.z + 13.F; }));
    EXPECT_FALSE(play.camera_underwater());

    constexpr float surface = kPondSurface * kWorldVoxelSize;
    ASSERT_TRUE(move_until({{}, false, false, -1.F}, [&] { return play.camera_underwater(); }));
    EXPECT_NEAR(play.eye().y, surface - .07F, .04F);
    for (int i = 0; i < 480; ++i) {
        play.tick({{}, false, false, -1.F});
        ASSERT_TRUE(swimming() && play.camera_underwater());
    }
    EXPECT_LT(play.eye().y, surface - 5.F);
    ASSERT_TRUE(move_until({{}, false, false, 1.F}, [&] { return !play.camera_underwater(); }));
    EXPECT_NEAR(play.eye().y, surface + .05F, .04F);
    for (int i = 0; i < 240; ++i) {
        play.tick({{}, false, false, 1.F});
        ASSERT_TRUE(swimming() && !play.camera_underwater());
    }
    EXPECT_GT(play.eye().y, surface + .6F);

    ASSERT_TRUE(move_until(south, wading)) << play.position().y << ", " << play.position().z;
    ASSERT_TRUE(move_until(south, dry)) << play.position().y << ", " << play.position().z;
    EXPECT_GT(play.position().z, start.z + 28.F);
    ASSERT_TRUE(move_until(north, wading));
    ASSERT_TRUE(move_until(north, swimming));
    ASSERT_TRUE(move_until(north, wading)) << play.position().y << ", " << play.position().z;
    ASSERT_TRUE(move_until(north, dry));
    EXPECT_NEAR(play.position().z, start.z, 1.5F);
    EXPECT_FALSE(play.camera_underwater());
}

TEST(BirchPond, LoonDivesAndResurfacesOnBothLegs) {
    DemoWorldPlay play;
    play.teleport(play.definition().landmarks()[3].position);
    ASSERT_TRUE(wait_for_world(play));
    constexpr float surface = kPondSurface * kWorldVoxelSize;
    int completeDives = 0;
    bool submerged = false;
    for (int tick = 0; tick < 2950; ++tick) {
        play.tick({});
        if (tick % 12 != 0)
            continue;
        play.pump();
        const auto figures = play.figures();
        const auto loon = std::ranges::find(figures, std::string_view{"Loon"}, &WorldFigure::name);
        ASSERT_NE(loon, figures.end());
        for (const float x : {loon->bounds.min.x, loon->bounds.max.x})
            for (const float z : {loon->bounds.min.z, loon->bounds.max.z}) {
                const auto cx = static_cast<std::int64_t>(std::floor(x / kWorldVoxelSize));
                const auto cz = static_cast<std::int64_t>(std::floor(z / kWorldVoxelSize));
                ASSERT_GT(play.definition().pond_depth(cx, cz), 0);
                EXPECT_GE(loon->bounds.min.y,
                          play.definition().ground_height(cx, cz) * kWorldVoxelSize + .08F);
            }
        if (loon->bounds.max.y < surface)
            submerged = true;
        if (submerged && loon->bounds.min.y >= surface - .001F) {
            ++completeDives;
            submerged = false;
        }
    }
    EXPECT_EQ(completeDives, 2);
}

TEST(BirchPond, InletLeavesCrossroadsAndPondApproachDry) {
    const DemoWorldDefinition world;
    const DemoWorldDefinition mini(WorldMode::mini);
    ASSERT_TRUE(world.liquid_source());
    EXPECT_FALSE(mini.liquid_source());
    const auto spawn = world.spawn() / kWorldVoxelSize;
    EXPECT_EQ(world.liquid_space({static_cast<std::int64_t>(spawn.x),
                                  static_cast<std::int64_t>(spawn.y),
                                  static_cast<std::int64_t>(spawn.z)}), LiquidSpace::blocked);
    for (const auto index : {1u, 3u}) {
        const auto road = world.landmarks()[index].waypoints;
        for (std::size_t i = 1; i < road.size(); ++i) {
            const auto a = road[i - 1], b = road[i];
            const auto steps = std::max(std::abs(b.x - a.x), std::abs(b.z - a.z));
            for (std::int64_t j = 0; j <= steps; ++j) {
                const auto x = a.x + (b.x - a.x) * j / steps;
                const auto z = a.z + (b.z - a.z) * j / steps;
                const auto y = world.ground_height(x, z);
                EXPECT_EQ(world.liquid_space({x, y, z}), LiquidSpace::blocked);
            }
        }
    }
}

TEST(BirchPond, ResidentLifeKeepsHandlesAndUsesAuthoredHabitat) {
    DemoWorldPlay play;
    const auto shore = play.definition().landmarks()[3].position;
    play.teleport(shore);
    ASSERT_TRUE(wait_for_world(play));
    for (const auto mode : {WorldMode::mini, WorldMode::xtreme, WorldMode::mountainVista})
        EXPECT_TRUE(DemoWorldDefinition(mode).pond_life().empty());
    for (const auto &resident : play.definition().pond_life()) {
        const auto homeDepth = play.definition().pond_depth(resident.home.x, resident.home.z);
        if (resident.name == "Lily pad" || resident.name == "Loon" || resident.name == "Yellow perch")
            EXPECT_GT(homeDepth, 0) << resident.name;
        else
            EXPECT_EQ(homeDepth, 0) << resident.name;
        if (resident.travelTicks > 0) {
            EXPECT_EQ(columnOf(resident.home), columnOf(resident.destination));
            EXPECT_GT(play.definition().pond_depth(resident.destination.x, resident.destination.z),
                      0);
        }
    }
    auto find = [&](std::string_view name) -> const WorldFigure * {
        const auto figures = play.figures();
        const auto found = std::ranges::find(figures, name, &WorldFigure::name);
        return found == figures.end() ? nullptr : &*found;
    };
    const auto *lily = find("Lily pad");
    const auto *sedge = find("Sedge");
    const auto *frog = find("Frog");
    const auto *loon = find("Loon");
    ASSERT_TRUE(lily && sedge && frog && loon);
    ASSERT_TRUE(lily->entity && sedge->entity && frog->entity && loon->entity);
    const auto lilyHandle = *lily->entity;
    const auto frogHandle = *frog->entity;
    const auto loonHandle = *loon->entity;
    EXPECT_EQ(play.entities().get(lilyHandle)->tags, kWorldPlantTag);
    EXPECT_EQ(play.entities().get(*sedge->entity)->tags, kWorldPlantTag);

    const auto center = (lily->bounds.min + lily->bounds.max) * .5F;
    const Vec3 approach{0, .8F, -.4F};
    const auto inspected = play.hover(center + approach, -approach);
    ASSERT_TRUE(inspected);
    EXPECT_EQ(inspected->name, "Lily pad");
    EXPECT_EQ(inspected->entity, lilyHandle);

    const auto frogStart = play.entities().get(frogHandle)->position;
    const auto loonStart = play.entities().get(loonHandle)->position;
    for (int tick = 0; tick < 344; ++tick) {
        play.pump();
        play.tick({});
    }
    play.pump();
    ASSERT_TRUE(play.entities().alive(frogHandle) && play.entities().alive(loonHandle));
    EXPECT_GT(play.entities().get(frogHandle)->position.y, frogStart.y + .4F);
    EXPECT_GT(play.entities().get(loonHandle)->position.x, loonStart.x + .6F);
    EXPECT_NEAR(play.entities().get(loonHandle)->position.y, loonStart.y, .001F);

    const auto corner = play.definition().ground_height(kCornerSpawn, kCornerSpawn);
    play.teleport(app::road_feet({kCornerSpawn, corner, kCornerSpawn}));
    ASSERT_TRUE(wait_for_world(play));
    EXPECT_FALSE(play.entities().alive(lilyHandle));
    EXPECT_FALSE(play.entities().alive(frogHandle));
    EXPECT_FALSE(play.entities().alive(loonHandle));
    play.teleport(shore);
    ASSERT_TRUE(wait_for_world(play));
    ASSERT_NE(find("Lily pad"), nullptr);
    EXPECT_NE(find("Lily pad")->entity, lilyHandle);
}

TEST(CoveCats, MiniAndPeacefulShareInspectableCatsWithSafeWalkAndIdleLoops) {
    constexpr std::array<std::string_view, 2> names{"Echo", "Pixel"};
    constexpr std::array eyes{Color{1.F, .45F, .075F, 1.F}, Color{.44F, .88F, .19F, 1.F}};
    for (const auto mode : {WorldMode::mini, WorldMode::peaceful}) {
        SCOPED_TRACE(static_cast<int>(mode));
        DemoWorldPlay play(mode);
        ASSERT_TRUE(wait_for_world(play));
        const auto &world = play.definition();
        const auto spawn = world.spawn();
        const auto find_cat = [&](std::string_view name) -> const WorldFigure * {
            const auto figures = play.figures();
            const auto found = std::ranges::find(figures, name, &WorldFigure::name);
            return found == figures.end() ? nullptr : &*found;
        };
        std::array<EntityHandle, 2> handles{};
        std::array<Vec3, 2> previous{};
        for (std::size_t i = 0; i < names.size(); ++i) {
            const auto *cat = find_cat(names[i]);
            ASSERT_TRUE(cat && cat->entity);
            handles[i] = *cat->entity;
            ASSERT_TRUE(play.entities().alive(handles[i]));
            previous[i] = play.entities().get(handles[i])->position;
            EXPECT_EQ(std::ranges::count(play.figures(), names[i], &WorldFigure::name), 1);
            EXPECT_EQ(std::ranges::count(cat->model, eyes[i], &SceneBox::color), 2);
            EXPECT_EQ(std::ranges::count(cat->model, eyes[1 - i], &SceneBox::color), 0);
            for (const auto &part : cat->model)
                if (part.color != eyes[i])
                    EXPECT_LT(std::max({part.color.r, part.color.g, part.color.b}), .12F);
            const auto target = (cat->bounds.min + cat->bounds.max) * .5F;
            const Vec3 towardPlayer{0, 1.4F, .55F};
            const auto hover = play.hover(target + towardPlayer, -towardPlayer);
            ASSERT_TRUE(hover);
            EXPECT_EQ(hover->name, names[i]);
            EXPECT_EQ(hover->entity, handles[i]);
            EXPECT_TRUE(hover->showPrompt);
            EXPECT_TRUE(hover->detail.empty());
        }
        EXPECT_NE(handles[0], handles[1]);

        std::array<bool, 2> walked{}, rested{}, returned{}, striding{};
        std::array<float, 2> priorDirection{};
        for (int tick = 0; tick < 1100; ++tick) {
            play.tick({});
            if (tick % 10 != 0)
                continue;
            play.pump();
            for (std::size_t i = 0; i < names.size(); ++i) {
                const auto *cat = find_cat(names[i]);
                ASSERT_TRUE(cat && cat->entity);
                EXPECT_EQ(*cat->entity, handles[i]);
                const auto at = play.entities().get(handles[i])->position;
                const auto movement = std::abs(at.x - previous[i].x);
                walked[i] |= movement > .02F;
                rested[i] |= walked[i] && movement == 0.F && cat->stride == 0.F;
                returned[i] |= walked[i] && cat->facing.x * priorDirection[i] < 0.F;
                striding[i] |= movement > .02F && std::abs(cat->stride) > .10F;
                previous[i] = at;
                priorDirection[i] = cat->facing.x;
                EXPECT_LT(lengthSquared(at - spawn), 16.F);
                EXPECT_TRUE(cat->bounds.max.x < spawn.x - .55F || cat->bounds.min.x > spawn.x + .55F);

                const auto feet = static_cast<std::int64_t>(std::lround(at.y / kWorldVoxelSize));
                // Cover the rotated model's footprint, including the tail and paw swing.
                for (const float x : {cat->bounds.min.x, at.x, cat->bounds.max.x})
                    for (const float z : {at.z - .13F, at.z + .13F}) {
                        const auto cellX = static_cast<std::int64_t>(std::floor(x / kWorldVoxelSize));
                        const auto cellZ = static_cast<std::int64_t>(std::floor(z / kWorldVoxelSize));
                        const auto floor = play.terrain().resident_material({cellX, feet - 1, cellZ});
                        ASSERT_TRUE(floor && world.materials()[*floor].solid);
                        EXPECT_EQ(world.materials()[*floor].name, "world:ground");                        for (int y = 0; y < 2; ++y) {
                            const auto voxel = play.terrain().resident_material({cellX, feet + y, cellZ});
                            ASSERT_TRUE(voxel && !world.materials()[*voxel].solid &&
                                        !world.materials()[*voxel].liquid);
                        }
                    }
            }
        }
        for (std::size_t i = 0; i < names.size(); ++i)
            EXPECT_TRUE(walked[i] && rested[i] && striding[i] && returned[i]) << names[i];
    }
    EXPECT_TRUE(DemoWorldDefinition(WorldMode::xtreme).residents().empty());
    // Mountain Vista has its own wildlife. Neither Cove cat belongs there.
    const DemoWorldDefinition vista(WorldMode::mountainVista);
    for (auto name : names)
        EXPECT_EQ(std::ranges::count(vista.residents(), name, &SceneResident::name), 0) << name;
}

TEST(CoveHouse, BothRealmsHaveTransparentSolidWindowPanes) {
    const CellCoord pane{2057 + kAuthorOffset, 37, 2065 + kAuthorOffset};
    for (const auto mode : {WorldMode::mini, WorldMode::peaceful}) {
        const DemoWorldDefinition world(mode);
        const auto glass = world.materials().find("world:glass");
        ASSERT_TRUE(glass);
        const auto &material = world.materials()[*glass];
        EXPECT_TRUE(material.solid && material.visible && material.translucent());
        EXPECT_FALSE(material.liquid);
        const auto column = build_column(world, columnOf(pane));
        EXPECT_EQ(column.material_at(pane), *glass);
        std::size_t paneVertices = 0;
        PhysicsWorld physics;
        for (const auto &section : column.sections) {
            ASSERT_TRUE(physics.set_section_mesh(section.section, section));
            for (const auto &vertex : section.vertices)
                if (vertex.material == *glass) {
                    ++paneVertices;
                    EXPECT_EQ(vertex.color.a, material.color.a);
                    EXPECT_NEAR(lengthSquared(vertex.normal), .25F, .0001F);
                }
        }
        EXPECT_GT(paneVertices, 0U);
        const auto outside = app::road_feet(pane) + Vec3{0, .16F, 1.F};
        const auto contact = physics.raycast(outside, {0, 0, -2.F});
        ASSERT_TRUE(contact);
        EXPECT_NEAR(contact->position.z, (pane.z + 1) * kWorldVoxelSize, .005F);
    }
}

TEST(CoveGrass, RootedTuftsUseSparseSubcellsWithoutChangingTerrain) {
    DemoWorldPlay mini(WorldMode::mini);
    ASSERT_TRUE(wait_for_world(mini));
    const auto &world = mini.definition();
    const auto column = build_column(world, kMiniColumn);
    const auto peaceful = build_column(DemoWorldDefinition{}, kMiniColumn);
    const auto plazaTufts = [](const BuiltColumn &built) {
        std::vector<CellCoord> roots;
        for (const auto &plant : built.plants)
            if (plant.name == "Grass tuft" && plant.root.x < 2075 + kAuthorOffset &&
                plant.root.z < 2079 + kAuthorOffset)
                roots.push_back(plant.root);
        return roots;
    };
    EXPECT_EQ(plazaTufts(column), plazaTufts(peaceful));
    const auto blades = world.materials().find("world:grass-blades");
    ASSERT_TRUE(blades);
    std::map<std::pair<std::int64_t, std::int64_t>, CellCoord> roots;
    for (const auto &plant : column.plants) {
        if (plant.name != "Grass tuft")
            continue;
        const auto root = plant.root;
        EXPECT_TRUE(roots.emplace(std::pair{root.x, root.z}, root).second);
        EXPECT_EQ(column.material_at(root), 0);
        EXPECT_EQ(world.materials()[column.material_at({root.x, root.y - 1, root.z})].name,
                  "world:ground");
        const auto *resident = mini.plant_at_root(root);
        ASSERT_TRUE(resident && mini.entities().alive(resident->handle));
        EXPECT_EQ(mini.entities().get(resident->handle)->tags, kWorldPlantTag);
    }
    EXPECT_GT(roots.size(), 45U);
    EXPECT_LT(roots.size(), kMaxGrassTuftsPerColumn);
    std::map<CellCoord, std::set<std::pair<int, int>>> subcells;
    std::map<CellCoord, std::size_t> bladeVertices;
    std::set<int> heights;
    for (const auto &section : column.sections)
        for (const auto &vertex : section.vertices) {
            if (vertex.material != *blades)
                continue;
            const auto at = (vertex.position + section.origin) / kWorldVoxelSize;
            const auto x = static_cast<std::int64_t>(std::floor(at.x));
            const auto z = static_cast<std::int64_t>(std::floor(at.z));
            const auto found = roots.find({x, z});
            ASSERT_NE(found, roots.end());
            const auto root = found->second;
            ++bladeVertices[root];
            subcells[root].emplace(static_cast<int>((at.x - x) * 4.F),
                                   static_cast<int>((at.z - z) * 4.F));
            const auto height = (at.y - root.y) * kWorldVoxelSize;
            EXPECT_GE(height, -.002F);
            EXPECT_LE(height, kGrassBladeHeightLimit);
            heights.insert(static_cast<int>(std::round(height * 1000.F)));
        }
    EXPECT_EQ(subcells.size(), roots.size());
    for (const auto &[root, cells] : subcells) {
        EXPECT_TRUE(cells.size() == 3 || cells.size() == 4) << root.x << ',' << root.z;
        EXPECT_EQ(bladeVertices[root], cells.size() * 20U); // Five quads per blade, once.
    }
    EXPECT_GT(heights.size(), 8U);
}

TEST(CoveGrass, TuftOwnersFollowBatchedVisualThroughEvictionAndReload) {
    struct Witness final : ColumnVisuals {
        void begin_terrain_column(ColumnCoord column, std::size_t count) override {
            if (column != kMiniColumn)
                return;
            EXPECT_FALSE(staged || visible);
            staged = true;
            announced = count;
            uploaded = 0;
        }
        void upload_terrain_section(ColumnCoord column, std::span<const DrawVertex> vertices,
                                    Vec3, float) override {
            if (column != kMiniColumn)
                return;
            EXPECT_TRUE(staged && !visible);
            uploaded += vertices.size();
        }
        void publish_terrain_column(ColumnCoord column) override {
            if (column != kMiniColumn)
                return;
            EXPECT_TRUE(staged && !visible);
            EXPECT_EQ(uploaded, announced);
            staged = false;
            visible = true;
            ++publications;
        }
        void remove_terrain_column(ColumnCoord column) noexcept override {
            if (column == kMiniColumn) {
                staged = visible = false;
            } else if (delayRetirement) {
                // Make a real commit budget run out before reaching the watched column.
                std::this_thread::sleep_for(std::chrono::milliseconds(3));
            }
        }
        bool staged{}, visible{}, delayRetirement{};
        std::size_t announced{}, uploaded{}, publications{};
    } visuals;

    DemoWorldPlay play(WorldMode::peaceful, &visuals);
    ASSERT_TRUE(wait_for_world(play));
    ASSERT_TRUE(visuals.visible);
    EXPECT_EQ(visuals.publications, 1U);
    const auto baked = build_column(play.definition(), kMiniColumn);
    std::size_t vertices = 0;
    for (const auto &section : baked.sections)
        vertices += section.indices.size();
    ASSERT_GT(vertices, 0U);
    EXPECT_EQ(visuals.uploaded, vertices);

    std::map<CellCoord, EntityHandle> tufts;
    std::set<EntityHandle> handles;
    for (const auto &plant : play.wild_plants(kMiniColumn)) {
        if (plant.definition.name != "Grass tuft")
            continue;
        EXPECT_TRUE(tufts.emplace(plant.definition.root, plant.handle).second);
        EXPECT_TRUE(handles.insert(plant.handle).second);
    }
    ASSERT_GT(tufts.size(), 45U);
    for (const auto &figure : play.figures())
        EXPECT_FALSE(figure.entity && handles.contains(*figure.entity));

    const auto spawn = play.definition().spawn();
    const CellCoord far{kCornerSpawn,
                        play.definition().ground_height(kCornerSpawn, kCornerSpawn),
                        kCornerSpawn};
    visuals.delayRetirement = true;
    play.teleport(app::road_feet(far));
    EXPECT_FALSE(play.terrain().resident(kMiniColumn));
    play.pump();
    ASSERT_TRUE(visuals.visible);
    for (const auto &[root, handle] : tufts) {
        const auto *plant = play.plant_at_root(root);
        ASSERT_NE(plant, nullptr);
        EXPECT_EQ(plant->handle, handle);
        EXPECT_TRUE(play.entities().alive(handle));
    }
    ASSERT_TRUE(wait_for_world(play));
    visuals.delayRetirement = false;
    EXPECT_FALSE(visuals.visible || visuals.staged);
    EXPECT_TRUE(play.wild_plants(kMiniColumn).empty());
    for (const auto &[root, handle] : tufts) {
        EXPECT_EQ(play.plant_at_root(root), nullptr);
        EXPECT_FALSE(play.entities().alive(handle));
    }

    play.teleport(spawn);
    ASSERT_TRUE(wait_for_world(play));
    EXPECT_TRUE(visuals.visible && !visuals.staged);
    EXPECT_EQ(visuals.publications, 2U);
    EXPECT_EQ(visuals.uploaded, vertices);
    std::set<CellCoord> returned;
    for (const auto &plant : play.wild_plants(kMiniColumn)) {
        if (plant.definition.name != "Grass tuft")
            continue;
        EXPECT_TRUE(returned.insert(plant.definition.root).second);
        const auto old = tufts.find(plant.definition.root);
        ASSERT_NE(old, tufts.end());
        EXPECT_NE(plant.handle, old->second);
        EXPECT_TRUE(play.entities().alive(plant.handle));
    }
    EXPECT_EQ(returned.size(), tufts.size());
}

TEST(BirchPond, YellowPerchStaysSubmergedAndInspectableOverBothLegs) {
    DemoWorldPlay play;
    play.teleport(play.definition().landmarks()[3].position);
    ASSERT_TRUE(wait_for_world(play));
    const auto find = [&]() -> const WorldFigure * {
        const auto figures = play.figures();
        const auto fish = std::ranges::find(figures, "Yellow perch", &WorldFigure::name);
        return fish == figures.end() ? nullptr : &*fish;
    };
    const auto *perch = find();
    ASSERT_TRUE(perch && perch->entity);
    const auto handle = *perch->entity;
    const auto start = (perch->bounds.min + perch->bounds.max) * .5F;
    const Vec3 vantage{0.F, .12F, .85F};
    const auto aimed = play.hover(start + vantage, -vantage);
    ASSERT_TRUE(aimed);
    EXPECT_EQ(aimed->name, "Yellow perch");
    EXPECT_EQ(aimed->entity, handle);
    float furthest = start.x;
    for (int tick = 0; tick <= 2240; ++tick) {
        if (tick % 40 == 0) {
            play.pump();
            perch = find();
            ASSERT_TRUE(perch);
            EXPECT_EQ(perch->entity, handle);
            EXPECT_LT(perch->bounds.max.y, kPondSurface * kWorldVoxelSize - .15F);
            for (float x : {perch->bounds.min.x, perch->bounds.max.x})
                for (float z : {perch->bounds.min.z, perch->bounds.max.z}) {
                    const auto depth = play.definition().pond_depth(
                        static_cast<std::int64_t>(std::floor(x / kWorldVoxelSize)),
                        static_cast<std::int64_t>(std::floor(z / kWorldVoxelSize)));
                    EXPECT_GE(depth, 5);
                    EXPECT_GT(perch->bounds.min.y, (kPondSurface - depth) * kWorldVoxelSize + .15F);
                }
            furthest = std::max(furthest, play.entities().get(handle)->position.x);
        }
        play.tick({});
    }
    EXPECT_GT(furthest - start.x, 5.F);
    EXPECT_NEAR(play.entities().get(handle)->position.x, start.x, .02F);
}

TEST(WorldMovement, SlowsTheNormalWalkAndRetainsFullSprint) {
    for (const bool sprint : {false, true}) {
        DemoWorldPlay play(WorldMode::mini);
        ASSERT_TRUE(wait_for_world(play));
        for (int t = 0; t < 48; ++t)
            play.tick({{1.F, 0.F, 0.F}, false, sprint});
        const auto before = play.position();
        for (int t = 0; t < 12; ++t)
            play.tick({{1.F, 0.F, 0.F}, false, sprint});
        const float seconds = 12.F * kWorldFixedStep;
        EXPECT_NEAR((play.position().x - before.x) / seconds, sprint ? 10.15F : 5.6F, .12F);
    }
}

TEST(WorldWeather, CalendarStartsAtEightAndRollsDaysAndYearsWithoutWallTime) {
    const auto start = world_calendar(0);
    EXPECT_EQ(start.year, 1U);
    EXPECT_EQ(start.day, 1U);
    EXPECT_EQ(start.hour, 8U);
    EXPECT_EQ(start.minute, 0U);
    const auto beforeMidnight = world_calendar(16 * kWorldTicksPerHour - 1);
    EXPECT_EQ(beforeMidnight.hour, 23U);
    EXPECT_EQ(beforeMidnight.minute, 59U);
    const auto midnight = world_calendar(16 * kWorldTicksPerHour);
    EXPECT_EQ(midnight.day, 2U);
    EXPECT_EQ(midnight.hour, 0U);
    const auto beforeYear = world_calendar(kWorldDaysPerYear * kWorldTicksPerDay -
                                           8 * kWorldTicksPerHour - 1);
    EXPECT_EQ(beforeYear.year, 1U);
    EXPECT_EQ(beforeYear.day, 365U);
    const auto nextYear = world_calendar(kWorldDaysPerYear * kWorldTicksPerDay -
                                         8 * kWorldTicksPerHour);
    EXPECT_EQ(nextYear.year, 2U);
    EXPECT_EQ(nextYear.day, 1U);
    EXPECT_EQ(nextYear.hour, 0U);
    const auto late = world_calendar(std::numeric_limits<std::uint64_t>::max());
    EXPECT_LE(late.day, kWorldDaysPerYear);
    EXPECT_LT(late.hour, 24U);

    DemoWorldPlay play(WorldMode::mini);
    ASSERT_TRUE(wait_for_world(play));
    for (int step = 0; step < 9; ++step)
        play.pump();
    EXPECT_EQ(play.calendar().solarHour, 8.F);
    for (int step = 0; step < 120; ++step)
        play.tick({});
    EXPECT_EQ(play.calendar().minute, 1U);
    EXPECT_GT(play.calendar().solarHour, 8.F);
    DemoWorldPlay fresh(WorldMode::mini);
    EXPECT_EQ(fresh.calendar().solarHour, 8.F);
}

TEST(WorldWeather, CloudMeshesUseTwoAlignedScalesAndStableBoundedPlacements) {
    const WeatherState weather{337, {1.F, 1.F, 1.F}};
    const auto low = sample_cloud(weather, CloudType::cumulus, 1, -1);
    const auto middle = sample_cloud(weather, CloudType::stratus, 1, -1);
    const auto high = sample_cloud(weather, CloudType::cirrus, 1, -1);
    EXPECT_TRUE(low.present && middle.present && high.present);
    EXPECT_EQ(low.cellSize, middle.cellSize);
    EXPECT_EQ(low.cellSize, 2 * high.cellSize);
    EXPECT_LT(low.origin.y, middle.origin.y);
    EXPECT_LT(middle.origin.y, high.origin.y);
    for (const auto sample : {low, middle, high})
        for (const auto axis : {sample.origin.x, sample.origin.y, sample.origin.z})
            EXPECT_EQ(std::fmod(axis, sample.cellSize), 0.F);
    EXPECT_EQ(low.origin, sample_cloud(weather, CloudType::cumulus, 1, -1).origin);
    const auto adjacent = sample_cloud(weather, CloudType::stratus, 2, -1);
    EXPECT_GT(adjacent.origin.x - middle.origin.x, 576.F);

    CloudLayer clouds(weather);
    std::vector<DrawVertex> a, b, large;
    const Vec3 eye{630.F, 30.F, 300.F};
    const Vec3 aim{.15F, 1.F, .35F};
    clouds.append(a, eye, aim, 450.F);
    ASSERT_FALSE(a.empty());
    clouds.append(large, eye, aim, 20000.F);
    std::cout << "Cloud geometry at 8,192 m, full coverage: " << large.size() << " vertices\n";
    EXPECT_LT(large.size(), 300000U);
    clouds.append(b, eye, aim, 450.F);
    const auto sameVertex = [](const DrawVertex &x, const DrawVertex &y) {
        return x.position == y.position && x.normal == y.normal && x.color == y.color;
    };
    EXPECT_TRUE(std::ranges::equal(a, b, sameVertex));
    std::array<bool, 3> visible{};
    float priorDepth = std::numeric_limits<float>::max();
    for (std::size_t i = 0; i + 5 < a.size(); i += 6) {
        const auto &v = a[i];
        const auto center = (a[i].position + a[i + 2].position) * .5F;
        const float depth = dot(center - eye, normalize(aim));
        EXPECT_LE(depth, priorDepth);
        priorDepth = depth;
        const auto kind = v.position.y >= 672 ? 2U : (v.position.y >= 544 ? 1U : 0U);
        visible[kind] = true;
        const auto size = kind == 2 ? 16.F : 32.F;
        EXPECT_EQ(std::fmod(v.position.x, size), 0.F);
        EXPECT_EQ(std::fmod(v.position.y, size), 0.F);
        EXPECT_EQ(std::fmod(v.position.z, size), 0.F);
        EXPECT_LT(dot(center - eye, v.normal), 0.F);
    }
    EXPECT_TRUE(visible[0] && visible[1] && visible[2]);
}

TEST(WorldSession, ANewMiniSessionResetsPositionAndEveryGardenPlant) {
    {
        DemoWorldPlay mini(WorldMode::mini);
        ASSERT_TRUE(wait_for_world(mini));
        const auto spawn = mini.position();
        app::WorldRoute route(app::garden_route(mini.definition(), true, true));
        for (int i = 0; i < 1800 && !route.watered(); ++i) {
            mini.pump();
            route.step(mini);
        }
        ASSERT_TRUE(route.watered());
        ASSERT_GT(length(mini.position() - spawn), 1.F);
        for (int i = 0; i < 24; ++i)
            mini.tick({});
        ASSERT_GT(mini.garden().growthUnits(0, 0), mini.garden().growthUnits(1, 0));
    }
    DemoWorldPlay mini(WorldMode::mini);
    ASSERT_TRUE(wait_for_world(mini));
    EXPECT_EQ(mini.position(), mini.definition().spawn());
    EXPECT_EQ(mini.time(), 0u);
    EXPECT_EQ(mini.water_movement(), WaterMovement::dry);
    EXPECT_FALSE(mini.camera_underwater());
    EXPECT_EQ(mini.terrain().stats().resident_columns, 4u);
    for (std::size_t half = 0; half < 2; ++half)
        for (std::size_t i = 0; i < 6; ++i)
            EXPECT_EQ(mini.garden().growthUnits(half, i), 0u);
}

TEST(WorldBoundary, FourMiniColumnsAndLastFullColumn) {
    const auto mini = scene_bounds(true);
    EXPECT_EQ(mini.max.x - mini.min.x, 2 * kColumnWidth);
    EXPECT_EQ(mini.max.z - mini.min.z, 2 * kColumnWidth);
    EXPECT_EQ(mini.max.y, kWorldSceneBounds.max.y);
    EXPECT_TRUE(kWorldSceneBounds.contains({kLastCell, 255, kLastCell}));
    EXPECT_FALSE(kWorldSceneBounds.contains({kWorldSceneExtent, 0, 0}));
    EXPECT_FALSE(kWorldSceneBounds.contains({kWorldSceneCenter, 256, kWorldSceneCenter}));
    DemoWorldDefinition world;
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
    DemoWorldPlay play;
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
    DemoWorldDefinition world;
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
    EXPECT_EQ(world.pond_depth(2002 + kAuthorOffset, 2207 + kAuthorOffset), kPondMaxDepth);
    auto height = [&](int x, int z) {
        return world.ground_height(x + kAuthorOffset, z + kAuthorOffset);
    };
    EXPECT_EQ(height(1949, 2207), kPondSurface);
    EXPECT_EQ(height(2055, 2207), kPondSurface);
    EXPECT_GT(height(2064, 2207), height(1940, 2207));
}

TEST(BiomeTraversal, ForestFenPondAndSpruceApproachesRemainWalkable) {
    DemoWorldPlay play;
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
    DemoWorldDefinition definition;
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
    DemoWorldPlay play;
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
    DemoWorldPlay play;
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
    DemoWorldDefinition world, second;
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
    DemoWorldDefinition world;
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
    DemoWorldPlay play(WorldMode::xtreme);
    const auto &world = play.definition();
    ASSERT_TRUE(world.bounds().contains({65535, 511, 65535}));
    ASSERT_FALSE(world.bounds().contains({65536, 0, 65535}));
    ASSERT_TRUE(world.npcs().empty());
    const DemoWorldDefinition second(WorldMode::xtreme);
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
