#include "../games/birch_demo/tideglass_atoll.hpp"
#include "../games/birch_demo/tideglass_atoll_play.hpp"
#include "../games/birch_demo/world_packs.hpp"
#include "birch/packed_world.hpp"
#include "birch/terrain_views.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <thread>

namespace {

using namespace birch;
using namespace birch_demo;

ColumnRuntimeConfig test_streaming_config(int readyRadius = 2, int prefetchRadius = 4) {
    ColumnRuntimeConfig config{};
    config.radii = {readyRadius, prefetchRadius, prefetchRadius + 1};
    config.workers = 2;
    config.pending_columns = 4;
    config.column_bytes = 16U * 1024U * 1024U;
    config.resident_bytes = 256U * 1024U * 1024U;
    config.gpu_bytes = 256U * 1024U * 1024U;
    config.spawn_visual_radius = prefetchRadius;
    return config;
}

void pump_until_ready(WorldPlay &play, int maxIterations = 600) {
    for (int i = 0; i < maxIterations; ++i) {
        play.pump();
        if (play.ready() && play.terrain().stats().pending_jobs == 0)
            return;
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    FAIL() << "Timed out waiting for Tideglass Atoll terrain to become ready";
}

void pump_until_column_ready(WorldPlay &play, ColumnCoord column, int maxIterations = 600) {
    for (int i = 0; i < maxIterations; ++i) {
        play.pump();
        // A target column can still be loaded from before the teleport.
        // The player cannot interact until the entire arrival has committed.
        if (play.ready() && play.terrain().collision_ready(column))
            return;
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    FAIL() << "Timed out waiting for column (" << column.x << ", " << column.z << ") collision";
}

TEST(TideglassAtoll, TerrainWaterCaveLighthouseAndViewsAreCoherent) {
    const WorldDefinition world{tideglass_atoll()};
    EXPECT_EQ(world.bounds().min, (CellCoord{0, 0, 0}));
    EXPECT_EQ(world.bounds().max, (CellCoord{256, 128, 256}));

    const auto &materials = world.materials();
    const auto water = materials.find("tideglass:lagoon_water");
    const auto glass = materials.find("tideglass:sea_glass");
    const auto runeGlow = materials.find("tideglass:rune_glow");
    ASSERT_TRUE(water.has_value());
    ASSERT_TRUE(glass.has_value());
    ASSERT_TRUE(runeGlow.has_value());
    EXPECT_TRUE(materials[*water].liquid);
    EXPECT_TRUE(materials[*water].translucent());
    EXPECT_TRUE(materials[*glass].solid);
    EXPECT_TRUE(materials[*glass].translucent());

    // Open lagoon under the Sea Arch contains liquid water with air clearance above.
    EXPECT_EQ(world.material({132, kTideglassWaterLevel - 1, 126}), *water);
    EXPECT_EQ(world.material({132, kTideglassWaterLevel + 4, 126}), MaterialId{0});
    // Sea Arch bridge spans overhead at y=41..42.
    EXPECT_NE(world.material({132, 41, 126}), MaterialId{0});
    EXPECT_TRUE(materials[world.material({132, 41, 126})].solid);

    // Submerged east dive tunnel into the Sea Cave is underwater below kTideglassWaterLevel.
    EXPECT_EQ(world.material({90, 16, 72}), *water);
    EXPECT_TRUE(materials[world.material({90, 24, 72})].solid);

    // Lighthouse lantern room has translucent sea glass walls.
    bool sawSeaGlass = false;
    for (int dz = -6; dz <= 6; ++dz) {
        for (int dx = -6; dx <= 6; ++dx) {
            if (world.material({196 + dx, 78, 72 + dz}) == *glass)
                sawSeaGlass = true;
        }
    }
    EXPECT_TRUE(sawSeaGlass);

    // TerrainViews separates the Sea Cave roof (exterior) from the grotto interior (navigation).
    const TerrainViews views{world};
    const auto ext = views.exterior(66, 72);
    std::array<CartographicSample, 1> navSample{};
    views.map_tile(CartographicLayer::navigation, {66, 72, 1, 1, 1, 1}, navSample);
    EXPECT_GT(ext.height, navSample[0].height + 6);

    // Every one of the 16 columns builds cleanly within budget and has plant roots within capacity.
    std::size_t totalPlants = 0;
    for (int cz = 0; cz < 4; ++cz) {
        for (int cx = 0; cx < 4; ++cx) {
            const auto built = build_column(world, {cx, cz}, 16U * 1024U * 1024U);
            EXPECT_LE(built.plants.size(), world.plant_capacity());
            totalPlants += built.plants.size();
        }
    }
    EXPECT_GT(totalPlants, 25U);
}

TEST(TideglassAtoll, PlantsAndWildlifeHaveRealEntityIdentity) {
    const WorldDefinition world{tideglass_atoll()};
    WorldPlay play(world, nullptr, test_streaming_config(2, 4));
    pump_until_ready(play);

    std::size_t livePlantEntities = 0;
    bool checkedOverhangOwner = false;
    const auto pineNeedles = world.materials().find("tideglass:pine_needles");
    ASSERT_TRUE(pineNeedles.has_value());

    for (const auto column : play.terrain().resident_columns()) {
        for (const auto &plant : play.wild_plants(column)) {
            EXPECT_TRUE(play.entities().alive(plant.handle));
            EXPECT_FALSE(plant.definition.name.empty());
            ++livePlantEntities;

            if (!checkedOverhangOwner && plant.definition.name == "Coastal Pine") {
                const auto root = plant.definition.root;
                for (int dy = 4; dy <= 12 && !checkedOverhangOwner; ++dy) {
                    for (int dx = -2; dx <= 2 && !checkedOverhangOwner; ++dx) {
                        const CellCoord probe{root.x + dx, root.y + dy, root.z};
                        if (world.material(probe) == *pineNeedles) {
                            const auto owner = world.plant_owner(probe, *pineNeedles);
                            ASSERT_TRUE(owner.has_value());
                            EXPECT_EQ(*owner, root);
                            checkedOverhangOwner = true;
                        }
                    }
                }
            }
        }
    }
    EXPECT_GT(livePlantEntities, 20U);
    EXPECT_TRUE(checkedOverhangOwner);

    // Coastal wildlife residents spawn as real inspectable figures with live entity handles.
    play.tick({});
    const auto figures = play.figures();
    bool sawWildlife = false;
    for (const auto &fig : figures) {
        if (fig.name == "Lagoon Turtle" || fig.name == "Reef Parrotfish" ||
            fig.name == "Atoll Puffin") {
            ASSERT_TRUE(fig.entity.has_value());
            EXPECT_TRUE(play.entities().alive(*fig.entity));
            sawWildlife = true;
        }
    }
    EXPECT_TRUE(sawWildlife);
}

TEST(TideglassAtoll, AncientRuneStoneEasterEggIsInspectableInGrotto) {
    const WorldDefinition world{tideglass_atoll()};
    WorldPlay play(world, nullptr, test_streaming_config(2, 4));
    pump_until_ready(play);

    const auto runeGlow = world.materials().find("tideglass:rune_glow");
    ASSERT_TRUE(runeGlow.has_value());
    EXPECT_EQ(world.material({kTideglassRuneCell.x, 30, kTideglassRuneCell.z + 1}), *runeGlow);

    // Stand on the dry Sea Cave shrine terrace facing the Ancient Rune Stone.
    const Vec3 shrineFeet = Vec3{60.5F, 25.1F, 72.5F} * kWorldVoxelSize;
    play.teleport(shrineFeet);
    pump_until_column_ready(play, columnOf(kTideglassRuneCell));
    play.tick({});

    const Vec3 runeCenter =
        Vec3{static_cast<float>(kTideglassRuneCell.x) + .5F,
             static_cast<float>(kTideglassRuneCell.y) + 3.0F,
             static_cast<float>(kTideglassRuneCell.z) + 1.0F} *
        kWorldVoxelSize;
    const auto aim = normalized(runeCenter - play.eye());
    const auto hovered = play.hover(play.eye(), aim);
    ASSERT_TRUE(hovered.has_value());
    EXPECT_EQ(hovered->name, kTideglassRuneName);
    EXPECT_EQ(hovered->detail, kTideglassRuneInscription);
}

TEST(TideglassAtoll, SunstoneTorchLightsAndCompletesThreeBeaconObjective) {
    const WorldDefinition world{tideglass_atoll()};
    WorldPlay play(world, nullptr, test_streaming_config(2, 4));
    TideglassAtollPlay atoll(play);
    pump_until_ready(play);
    play.tick({});

    ASSERT_FALSE(atoll.owns_torch(play));
    ASSERT_EQ(atoll.lit_count(), 0U);
    {
        const auto *obj = play.objectives().get(atoll.objective());
        ASSERT_NE(obj, nullptr);
        EXPECT_EQ(obj->state, ObjectiveState::active);
        ASSERT_TRUE(obj->marker.has_value());
        EXPECT_EQ(obj->marker->caption, "Pick up Sunstone Torch");
    }

    // Move next to the Harbor Pier torch pedestal and pick up the Sunstone Torch via F interact.
    play.teleport(Vec3{81.5F, 25.1F, 186.5F} * kWorldVoxelSize);
    pump_until_column_ready(play, columnOf(kTideglassTorchCell));
    play.tick({});
    const Vec3 toTorch = normalized(kTideglassTorchPickup - play.eye());
    play.tick({}, toTorch);
    atoll.step(play);
    ASSERT_TRUE(atoll.owns_torch(play));
    ASSERT_TRUE(play.set_equipped_world_item(atoll.torch_handle()));

    // Objective marker switches automatically to the nearest unlit Signal Beacon.
    {
        const auto *obj = play.objectives().get(atoll.objective());
        ASSERT_NE(obj, nullptr);
        ASSERT_TRUE(obj->marker.has_value());
        EXPECT_NE(obj->marker->caption, "Pick up Sunstone Torch");
    }

    // Toggle the Sunstone Torch on and verify LightEmitters produces a live spotlight + charge drain.
    const auto toggleReq = atoll.primary_use(play, play.eye(), {0.F, 0.F, -1.F});
    ASSERT_TRUE(toggleReq.has_value());
    play.tick({}, std::nullopt, toggleReq);
    EXPECT_TRUE(atoll.torch_lit(play));
    const auto spot = play.world_spotlight(play.eye(), {0.F, 0.F, -1.F});
    ASSERT_TRUE(spot.has_value());
    EXPECT_GT(spot->light.radius, 10.F);

    // Ignite all 3 Signal Beacons and confirm objective completion + beacon dynamic lighting.
    for (std::size_t i = 0; i < kTideglassBeacons.size(); ++i) {
        const auto &spec = kTideglassBeacons[i];
        // The lantern room's five-cell doorway is lower than the standing
        // capsule. Walk from the southeast stair landing onto the gallery
        // and light the beacon through the opening, as a player can.
        const auto gallery = i == 1;
        const Vec3 standPos = gallery ? Vec3{199.5F, 75.1F, 80.5F} * kWorldVoxelSize
                                      : spec.world_position() + Vec3{0.F, .05F, 1.4F};
        play.teleport(standPos);
        pump_until_column_ready(play, columnOf(spec.cell));
        play.tick({});
        if (gallery) {
            const auto goal = Vec3{197.5F, 75.F, 79.5F} * kWorldVoxelSize;
            for (int step = 0; step < 90; ++step) {
                const auto offset = goal - play.position();
                play.tick({.direction = normalized(offset) * std::min(.45F, length(offset) * 3.F)});
            }
            ASSERT_TRUE(play.grounded());
            ASSERT_LT(length(play.position() - goal), .1F);
        }
        const auto delta = spec.world_position() + Vec3{0.F, .45F, 0.F} - play.eye();
        const Vec3 aim = normalized(delta);
        if (gallery) {
            const auto sight = play.terrain().solid_ray(play.eye(), aim, length(delta));
            ASSERT_EQ(sight.status, QueryStatus::complete);
            ASSERT_FALSE(sight.hit);
        }
        const auto req = atoll.primary_use(play, play.eye(), aim);
        play.tick({}, std::nullopt, req);
        atoll.step(play);
        EXPECT_TRUE(atoll.beacons_lit()[i]);
        EXPECT_EQ(atoll.lit_count(), i + 1U);
    }

    EXPECT_TRUE(atoll.all_beacons_lit());
    const auto *completed = play.objectives().get(atoll.objective());
    ASSERT_NE(completed, nullptr);
    EXPECT_EQ(completed->state, ObjectiveState::completed);

    const auto lights = tideglass_lighting(kTideglassBeacons[0].world_position(), atoll.beacons_lit());
    EXPECT_GT(lights.lights[1].radius, 15.F);
}

TEST(TideglassAtoll, GliderBoardsLaunchesGlidesAndRespectsStreamingReadiness) {
    const WorldDefinition world{tideglass_atoll()};
    WorldPlay play(world, nullptr, test_streaming_config(2, 4));
    TideglassAtollPlay atoll(play);
    pump_until_ready(play);

    // Stand beside the Lighthouse Cliff Launch Deck and board the Tideglass Glider.
    const Vec3 deckFeet =
        Vec3{static_cast<float>(kTideglassGliderCell.x) + 3.5F,
             static_cast<float>(kTideglassGliderCell.y) + .1F,
             static_cast<float>(kTideglassGliderCell.z) - 3.5F} *
        kWorldVoxelSize;
    play.teleport(deckFeet);
    pump_until_column_ready(play, columnOf(kTideglassGliderCell));
    play.tick({});

    const auto startPose = atoll.glider().pose();
    const auto boardAim = normalized(startPose.position - play.eye());
    ASSERT_TRUE(atoll.interact(play, play.eye(), boardAim));
    ASSERT_TRUE(atoll.glider().riding(play));

    // Power down the SW launch ramp and sustain glide over the open lagoon.
    int airborneTicks = 0;
    for (int tick = 0; tick < 360; ++tick) {
        TideglassGlider::Input input{.power = tick < 180 ? 1.F : 0.F,
                                     .pitch = tick > 80 && tick < 200 ? .18F : 0.F};
        atoll.glider().step(play, input);
        play.tick({});
        if (!atoll.glider().pose().grounded)
            ++airborneTicks;
        const auto pose = atoll.glider().pose();
        ASSERT_NE(pose.blocked, TideglassGlider::Blocked::terrain)
            << "tick " << tick << " at " << pose.position.x << "," << pose.position.y << ","
            << pose.position.z << " speed " << pose.speed << " airborne ticks " << airborneTicks;
    }
    const auto endPose = atoll.glider().pose();
    EXPECT_GT(airborneTicks, 120);
    EXPECT_GT(length(endPose.position - startPose.position), 14.F);

    // Return to spawn detaches rider and resets an airborne glider back to its launch deck.
    play.return_to_spawn();
    pump_until_ready(play);
    atoll.glider().step(play, {});
    EXPECT_FALSE(atoll.glider().riding(play));
    EXPECT_TRUE(atoll.glider().pose().grounded);
    EXPECT_LT(length(atoll.glider().pose().position - TideglassGlider::parking_pose()), .05F);
}

TEST(TideglassAtoll, GliderRefusesUnloadedStreamingColumn) {
    const WorldDefinition world{tideglass_atoll()};
    // Ready radius 0 loads only the observer's single column, leaving neighboring columns unready.
    WorldPlay play(world, nullptr, test_streaming_config(0, 1));
    TideglassAtollPlay atoll(play);

    // The normal harbor spawn straddles the z=192 column boundary. Set
    // the initial destination before pumping this single-column fixture.
    const Vec3 deckFeet =
        Vec3{static_cast<float>(kTideglassGliderCell.x) + 3.5F,
             static_cast<float>(kTideglassGliderCell.y) + .1F,
             static_cast<float>(kTideglassGliderCell.z) - 3.5F} *
        kWorldVoxelSize;
    play.teleport(deckFeet);
    pump_until_column_ready(play, columnOf(kTideglassGliderCell));
    play.tick({});

    ASSERT_TRUE(atoll.interact(play, play.eye(), normalized(atoll.glider().pose().position - play.eye())));
    ASSERT_TRUE(atoll.glider().riding(play));

    // Fly southwest until approaching an unready column boundary; glider must block safely.
    bool blockedByStreaming = false;
    for (int tick = 0; tick < 480; ++tick) {
        atoll.glider().step(play, {.power = 1.F, .pitch = .10F});
        play.tick({});
        if (atoll.glider().pose().blocked == TideglassGlider::Blocked::streaming) {
            blockedByStreaming = true;
            break;
        }
    }
    EXPECT_TRUE(blockedByStreaming);
}

TEST(TideglassAtoll, CompletePackRoundTripsWithExactParity) {
    const auto tempDir = std::filesystem::temp_directory_path() / "birch_tideglass_pack_test";
    std::error_code ec;
    std::filesystem::remove_all(tempDir, ec);
    bake_demo_world_pack(tempDir, "tideglass-atoll");
    EXPECT_NO_THROW(verify_demo_world_pack(tempDir, "tideglass-atoll"));
    const auto info = inspect_world_pack(tempDir / "tideglass-atoll.birchpack");
    EXPECT_EQ(info.coverage, PackedCoverage::complete);
    EXPECT_EQ(info.columns, 16U);
    EXPECT_EQ(info.revision, 0x00050603ULL);
    std::filesystem::remove_all(tempDir, ec);
}

} // namespace
