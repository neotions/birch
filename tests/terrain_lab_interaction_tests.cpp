#include "birch/world_play.hpp"
#include <gtest/gtest.h>
#include <chrono>
#include <thread>

namespace {
using namespace birch;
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
TEST(LaboratoryWorldAuthority, InteractingWithTheSeamControlCreatesAndRemovesRealCells) {
    WorldPlay play(WorldMode::laboratory);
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
} // namespace

