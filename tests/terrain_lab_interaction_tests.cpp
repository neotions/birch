#include "../games/birch_demo/world_catalog.hpp"
#include "birch/world_play.hpp"
#include "../games/birch_demo/lab_burst.hpp"
#include <gtest/gtest.h>
#include <chrono>
#include <thread>

namespace {
using namespace birch;
using namespace birch_demo;
using namespace std::chrono_literals;
bool wait_here(WorldPlay &play) {
    const auto deadline = std::chrono::steady_clock::now() + 15s;
    while (!play.ready() && std::chrono::steady_clock::now() < deadline) {
        play.pump();
        std::this_thread::sleep_for(1ms);
    }
    return play.ready();
}

// This is the production fixed tick + Jolt, without a window or fake
// interaction handler. It doesn't claim to substitute for desktop input.
TEST(BirchDemoWorldCatalog, ThreeDefinitionsShareTheEngineMountAndKeepTheirContent) {
    const auto vista = mount_world(WorldMode::mountainVista);
    const auto peaceful = mount_world(WorldMode::peaceful);
    auto lab = mount_world(WorldMode::laboratory);
    EXPECT_EQ(vista.definition.biome()->id, "birch-demo:mountain-vista");
    EXPECT_EQ(peaceful.definition.biome()->id, "birch-demo:peaceful");
    EXPECT_EQ(lab.definition.biome()->id, "birch-demo:laboratory");
    EXPECT_FALSE(vista.playableWindow);
    EXPECT_FALSE(peaceful.playableWindow);
    EXPECT_FALSE(lab.playableWindow);

    const Vec3 feet = vista.definition.spawn();
    const CellCoord deck{static_cast<std::int64_t>(feet.x / kWorldVoxelSize),
                         static_cast<std::int64_t>(std::lround(feet.y / kWorldVoxelSize)) - 1,
                         static_cast<std::int64_t>(feet.z / kWorldVoxelSize)};
    EXPECT_EQ(vista.definition.materials()[vista.definition.material(deck)].name, "world:floorboard");
    EXPECT_FALSE(vista.definition.mountain_return().empty());
    const auto inlet = peaceful.definition.liquid_source();
    ASSERT_TRUE(inlet);
    EXPECT_TRUE(peaceful.definition.materials()[inlet->material].liquid);
    EXPECT_FALSE(peaceful.definition.pond_life().empty());

    EXPECT_EQ(lab.definition.laboratory_room(lab_burst::entrance), lab_burst::name);
    EXPECT_EQ(lab.definition.laboratory_room(lab_night_shade::viewer), lab_night_shade::name);
    WorldPlay play(std::move(lab.definition), nullptr, demo_streaming_config(WorldMode::laboratory));
    ASSERT_TRUE(wait_here(play));
    EXPECT_EQ(play.definition().laboratory_room(play.position()), "Central hall");
}

TEST(LaboratoryWorldAuthority, InteractingWithTheSeamControlCreatesAndRemovesRealCells) {
    DemoWorldPlay play(WorldMode::laboratory);
    ASSERT_TRUE(wait_here(play));
    const auto station = play.definition().laboratory_terrain_control();
    ASSERT_TRUE(station);
    const auto west = station->editBox.min;
    const CellCoord east{west.x + 1, west.y, west.z};
    ASSERT_NE(columnOf(west), columnOf(east));
    const CellCoord floor{66, west.y - 1, west.z};
    // Opt into the actual control fixture rather than mutating the runtime here.
    play.teleport(station->controlFeet + Vec3{1.4F, .05F, 0});
    ASSERT_TRUE(wait_here(play));
    for (int i = 0; i < 12; ++i) { play.pump(); play.tick({}); }
    const auto priorFloor = play.terrain().read_terrain(floor);
    ASSERT_EQ(priorFloor.status, CellStatus::resident);
    ASSERT_NE(priorFloor.material, 0);
    const auto material = play.definition().materials().find(station->material);
    ASSERT_TRUE(material);
    auto interact = [&](MaterialId expected) {
        const auto ray = station->controlFeet + Vec3{0, .30F, 0} - play.eye();
        const auto aim = play.hover(play.eye(), ray);
        ASSERT_TRUE(aim);
        ASSERT_EQ(aim->name, station->name);
        const auto before = play.terrain().terrain_revision();
        play.tick({}, ray);
        EXPECT_EQ(play.terrain().terrain_revision(), before);
        const auto until = std::chrono::steady_clock::now() + 15s;
        while (play.terrain().terrain_revision() == before && std::chrono::steady_clock::now() < until) {
            play.pump();
            play.tick({});
            std::this_thread::sleep_for(1ms);
        }
        ASSERT_EQ(play.terrain().terrain_revision(), before + 1);
        EXPECT_EQ(play.terrain().read_terrain(west).material, expected);
        EXPECT_EQ(play.terrain().read_terrain(east).material, expected);
        EXPECT_EQ(play.terrain().read_terrain(floor).material, priorFloor.material);
    };
    interact(*material);
    interact(0);
}

TEST(LaboratoryWorldAuthority, AuthoredBurstChamberAgreesAcrossTheSeamAndResetsOnlyWhenClear) {
    namespace burst = birch_demo::lab_burst;
    WorldPlay play(burst::definition(), nullptr, birch_demo::demo_streaming_config(WorldMode::laboratory), {});
    ASSERT_TRUE(burst::install(play));
    ASSERT_EQ(play.definition().laboratory_room(burst::entrance), burst::name);
    const auto genericLab = DemoWorldDefinition(WorldMode::laboratory);
    EXPECT_EQ(play.definition().laboratory_room(genericLab.spawn()), "Central hall");
    EXPECT_EQ(play.definition().landmarks().size(), genericLab.landmarks().size() + 1);
    EXPECT_EQ(play.definition().landmarks().back().name, burst::name);
    ASSERT_EQ(burst::stencil.size(), 74U);
    const CellCoord nearCell{burst::targetX, 14, burst::seamZ - 1};
    const CellCoord farCell{burst::targetX, 14, burst::seamZ};
    const CellCoord wall{burst::targetX, 17, 184};
    const CellCoord floor{burst::targetX, burst::floorY - 1, burst::centerZ};
    ASSERT_NE(columnOf(nearCell), columnOf(farCell));
    const auto panel = play.definition().material(nearCell);
    ASSERT_NE(panel, 0);
    // Verify the east boundary is a usable doorway but a real wall alongside.
    EXPECT_EQ(play.definition().material({110, 14, 193}), 0);
    EXPECT_TRUE(play.definition().materials()[play.definition().material({110, 14, 188})].solid);
    EXPECT_GT(play.definition().exterior_surface(110, 193).height,
              play.definition().navigation_surface(110, 193).height);
    EXPECT_EQ(play.definition().navigation_surface(110, 193).height, burst::floorY);
    EXPECT_EQ(play.definition().exterior_surface(110, 193).height, 35);
    play.teleport(burst::pos(114.F, burst::floorY, 193.5F));
    ASSERT_TRUE(wait_here(play));
    const auto step = [&](Vec3 move, int steps) {
        for (int n = 0; n < steps; ++n) {
            play.pump();
            play.tick({move});
        }
    };
    step({-1.F, 0, 0}, 90);
    EXPECT_EQ(play.definition().laboratory_room(play.position()), burst::name);
    play.teleport(burst::viewPosition);
    ASSERT_TRUE(wait_here(play));
    step({}, 12);
    const auto count = play.entities().size();
    const auto untouchedWall = play.terrain().read_terrain(wall).material;
    const auto untouchedFloor = play.terrain().read_terrain(floor).material;
    ASSERT_NE(untouchedWall, 0);
    ASSERT_NE(untouchedFloor, 0);
    const auto expect_stencil = [&](MaterialId expected) {
        for (const auto cell : burst::stencil) {
            const auto read = play.terrain().read_terrain(cell);
            EXPECT_EQ(read.status, CellStatus::resident);
            EXPECT_EQ(read.material, expected) << cell.x << ',' << cell.y << ',' << cell.z;
        }
        EXPECT_EQ(play.terrain().read_terrain(wall).material, untouchedWall);
        EXPECT_EQ(play.terrain().read_terrain(floor).material, untouchedFloor);
        EXPECT_EQ(play.entities().size(), count); // No items, fragments or new simulated bodies.
    };
    const auto press = [&](Vec3 point, std::string_view expected) {
        const auto ray = point + Vec3{0, .15F, 0} - play.eye();
        const auto target = play.hover(play.eye(), ray);
        ASSERT_TRUE(target);
        ASSERT_EQ(target->name, expected);
        ASSERT_TRUE(target->entity && play.entities().alive(*target->entity));
        play.tick({}, ray);
    };
    const auto settle = [&] {
        const auto ticket = play.terrain().terrain_edit_ticket();
        if (!ticket) return play.terrain().terrain_edit_status();
        const auto deadline = std::chrono::steady_clock::now() + 15s;
        auto result = play.terrain().terrain_edit_status(ticket);
        while ((result == TerrainEditStatus::preparing || result == TerrainEditStatus::ready) &&
               std::chrono::steady_clock::now() < deadline) {
            step({}, 1);
            std::this_thread::sleep_for(1ms);
            result = play.terrain().terrain_edit_status(ticket);
        }
        return result;
    };
    const auto revision = play.terrain().terrain_revision();
    // With Jolt and a real player capsule, the intact wall blocks the route.
    step({-1.F, 0, 0}, 130);
    EXPECT_GT(play.position().x, burst::pos(94.F, 0, 0).x);
    play.teleport(burst::viewPosition);
    ASSERT_TRUE(wait_here(play));
    press(burst::burstPosition, burst::burstLabel);
    EXPECT_EQ(play.terrain().terrain_revision(), revision);
    expect_stencil(panel); // No published hole while the worker is preparing.
    ASSERT_EQ(settle(), TerrainEditStatus::committed);
    expect_stencil(0);
    EXPECT_EQ(play.terrain().terrain_revision(), revision + 1);
    EXPECT_EQ(play.terrain().last_terrain_edit_columns().size(), 2U);
    press(burst::burstPosition, burst::burstLabel); // Extra press cannot issue a fresh receipt.
    EXPECT_EQ(play.terrain().terrain_edit_ticket(), 0U);
    EXPECT_EQ(play.terrain().terrain_revision(), revision + 1);

    step({-1.F, 0, 0}, 130);
    EXPECT_LT(play.position().x, burst::pos(92.F, 0, 0).x);
    play.teleport(burst::pos(93.F, burst::floorY, burst::centerZ + .5F));
    ASSERT_TRUE(wait_here(play));
    press(burst::resetPosition, burst::resetLabel);
    ASSERT_EQ(settle(), TerrainEditStatus::occupied);
    EXPECT_EQ(play.terrain().terrain_revision(), revision + 1);
    expect_stencil(0);
    const auto resetHint = play.hover(play.eye(), burst::resetPosition + Vec3{0, .15F, 0} - play.eye());
    ASSERT_TRUE(resetHint);
    EXPECT_NE(resetHint->detail.find("Opening occupied"), std::string::npos);

    play.teleport(burst::viewPosition);
    ASSERT_TRUE(wait_here(play));
    press(burst::resetPosition, burst::resetLabel);
    ASSERT_EQ(settle(), TerrainEditStatus::committed);
    EXPECT_EQ(play.terrain().terrain_revision(), revision + 2);
    expect_stencil(panel);
    step({-1.F, 0, 0}, 130);
    EXPECT_GT(play.position().x, burst::pos(94.F, 0, 0).x);
}
} // namespace

