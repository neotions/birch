#include "../games/birch_demo/demo_world_play.hpp"
#include "../games/birch_demo/berry_objective.hpp"
#include "../games/birch_demo/flashlight_item.hpp"
#include "../games/birch_demo/hazardous_realm.hpp"
#include "birch/script.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <gtest/gtest.h>
#include <thread>

namespace {
using namespace birch;
using namespace birch_demo;
using namespace birch_demo;
using namespace std::chrono_literals;

Vec3 feet(CellCoord cell) {
    constexpr float scale = kWorldVoxelSize;
    return {(static_cast<float>(cell.x) + .5F) * scale,
            static_cast<float>(cell.y) * scale,
            (static_cast<float>(cell.z) + .5F) * scale};
}

TEST(BerryObjective, AuthoredPathHasContinuousDryFootingAcrossTheRainforest) {
    const WorldDefinition world{hazardous_realm()};
    const auto route = hazardous_berry_route();
    ASSERT_GE(route.size(), 3U);
    EXPECT_EQ(route.front().x, kBerryPickupCell.x);
    EXPECT_EQ(route.front().z, kBerryPickupCell.z);
    EXPECT_EQ(route.back().x, kBerryFinishCell.x);
    EXPECT_EQ(route.back().z, kBerryFinishCell.z);
    EXPECT_GT(route.back().z - route.front().z, 3 * world.bounds().max.z / 4);
    const auto trail = world.materials().find("hazardous:dry_trail");
    ASSERT_TRUE(trail);

    auto priorGround = route.front().y;
    for (std::size_t leg = 1; leg < route.size(); ++leg) {
        const auto from = route[leg - 1], to = route[leg];
        ASSERT_LT(from.z, to.z);
        for (auto z = from.z; z < to.z; ++z) {
            const auto t = static_cast<float>(z - from.z) / static_cast<float>(to.z - from.z);
            const auto x = std::lround(std::lerp(static_cast<float>(from.x),
                                                static_cast<float>(to.x), t));
            const auto y = world.ground_height(x, z);
            SCOPED_TRACE(::testing::Message{} << "trail cell " << x << ',' << y << ',' << z);
            EXPECT_LE(std::abs(y - priorGround), 1);
            EXPECT_EQ(world.material({x, y - 1, z}), *trail);
            priorGround = y;
            // A narrow but generous dry corridor for the physics capsule.
            for (int dx = -1; dx <= 1; ++dx) {
                EXPECT_TRUE(world.materials()[world.material({x + dx, y - 1, z})].solid);
                for (int dy = 0; dy <= 5; ++dy) {
                    const auto &mat = world.materials()[world.material({x + dx, y + dy, z})];
                    EXPECT_FALSE(mat.solid || mat.liquid);
                }
            }
        }
    }
    EXPECT_LE(std::abs(route.back().y - priorGround), 1);
}

class NativeBerryRun {
  public:
    NativeBerryRun(WorldPlay &scene, BerryObjective &quest)
        : play{scene}, objective{quest}, deadline{std::chrono::steady_clock::now() + 90s} {}

    void tick(MotorInput input = {}, const std::optional<Vec3> &interact = {}) {
        if (std::chrono::steady_clock::now() >= deadline)
            throw std::runtime_error("Rainforest run exceeded its live-physics deadline");
        while (!play.ready()) {
            play.pump();
            if (std::chrono::steady_clock::now() >= deadline)
                throw std::runtime_error("Rainforest columns did not stream in for the test");
            if (!play.ready())
                std::this_thread::sleep_for(1ms);
        }
        play.pump();
        play.tick(input, interact);
        for (const auto &fact : play.last_tick_facts()) {
            if (const auto *picked = std::get_if<WorldItemPickedUp>(&fact);
                picked && picked->item == objective.berry())
                ++pickups;
            if (const auto *change = std::get_if<ObjectiveChanged>(&fact);
                change && change->objective == objective.handle() &&
                change->change == ObjectiveChange::state_changed &&
                change->after == ObjectiveState::completed)
                ++completions;
        }
        objective.update(play);
    }

    void stage(Vec3 location) {
        play.teleport(location);
        for (int i = 0; i < 5; ++i)
            tick();
    }

    void pickup() {
        // Approach from the actual route and cast the same ray used by F.
        auto cell = kBerryPickupCell;
        --cell.x;
        cell.z += 4;
        cell.y = play.definition().ground_height(cell.x, cell.z);
        stage(feet(cell));
        const auto aim = normalized(objective.pickup_position() - play.eye());
        const auto hit = play.hover(play.eye(), aim);
        if (!hit || hit->entity != objective.berry() || hit->name != kSurveyBerryName)
            throw std::runtime_error("Survey Berry couldn't be targeted from the trail");
        tick({}, aim);
        if (!play.owns_world_item(objective.berry()))
            throw std::runtime_error("F did not pick up the Survey Berry");
    }

    void walk_to(CellCoord cell) {
        const auto target = feet(cell);
        for (int i = 0; i < 13000; ++i) {
            auto delta = target - play.position();
            delta.y = 0.F;
            if (lengthSquared(delta) <= .09F)
                return;
            const auto before = play.position();
            tick({normalized(delta) * std::min(1.F, .45F + length(delta))});
            // A rushed, simulated walk can outpace a dense-column worker.
            // Let streaming catch up without using teleport or rewriting terrain.
            if (lengthSquared(play.position() - before) < 1.e-7F && i % 4 == 0)
                std::this_thread::sleep_for(1ms);
        }
        throw std::runtime_error("Motor stalled before survey waypoint " + std::to_string(cell.x) +
                                 ',' + std::to_string(cell.z) + " at " +
                                 std::to_string(play.position().x / kWorldVoxelSize) + ',' +
                                 std::to_string(play.position().z / kWorldVoxelSize));
    }

    std::size_t pickups{}, completions{};

  private:
    WorldPlay &play;
    BerryObjective &objective;
    std::chrono::steady_clock::time_point deadline;
};

TEST(BerryObjective, NativePickupWalkTurnInAndRepeatLeaveWorldAndPlayerIntact) {
    const auto content = load_player_content(std::filesystem::path{BIRCH_SOURCE_DIR} /
                                             "games/birch_demo/hazardous_content.lua");
    const WorldDefinition world{hazardous_realm()};
    auto config = birch_demo::demo_streaming_config(WorldMode::peaceful);
    config.column_bytes = kHazardousColumnWorkerBytes;
    config.spawn_visual_radius = config.radii.ready;
    WorldPlay play{world, nullptr, config, content};
    BerryObjective objective{play};
    NativeBerryRun run{play, objective};
    const auto snapshot = [&]() -> const ObjectiveSnapshot & {
        return *play.objectives().get(objective.handle());
    };
    ASSERT_TRUE(snapshot().marker);
    EXPECT_EQ(snapshot().marker->position, objective.pickup_position());
    EXPECT_EQ(snapshot().state, ObjectiveState::active);

    ASSERT_NO_THROW(run.stage(objective.finish_position()));
    EXPECT_EQ(objective.completion_count(), 0U); // Empty hands never count.
    EXPECT_EQ(snapshot().marker->position, objective.pickup_position());

    const auto first = objective.berry();
    ASSERT_NO_THROW(run.pickup());
    EXPECT_EQ(run.pickups, 1U);
    EXPECT_EQ(snapshot().marker->position, objective.finish_position());
    EXPECT_TRUE(play.owns_world_item(first));

    const auto route = hazardous_berry_route();
    for (const auto cell : route.subspan(1))
        ASSERT_NO_THROW(run.walk_to(cell));

    ASSERT_NO_THROW(run.tick());
    EXPECT_EQ(run.completions, 1U);
    EXPECT_EQ(snapshot().state, ObjectiveState::completed);
    EXPECT_EQ(objective.completion_count(), 1U);
    EXPECT_FALSE(play.owns_world_item(first));
    for (int settle = 0; settle < 20; ++settle)
        ASSERT_NO_THROW(run.tick());
    const auto atFinish = play.position();
    for (unsigned i = 0; i < kWorldTicksPerSecond * 3U; ++i)
        ASSERT_NO_THROW(run.tick());
    EXPECT_NE(objective.berry(), first);
    ASSERT_TRUE(snapshot().marker);
    EXPECT_EQ(snapshot().marker->position, objective.pickup_position());
    EXPECT_EQ(snapshot().state, ObjectiveState::active);
    EXPECT_NEAR(play.position().x, atFinish.x, .03F);
    EXPECT_NEAR(play.position().z, atFinish.z, .03F);
    EXPECT_EQ(objective.completion_count(), 1U);
    EXPECT_EQ(run.completions, 1U);

    // Stage the second cycle at its two endpoints; the first run above used
    // only movement input after picking up the item.
    ASSERT_NO_THROW(run.pickup());
    ASSERT_NO_THROW(run.stage(objective.finish_position()));
    EXPECT_EQ(objective.completion_count(), 2U);
    EXPECT_EQ(run.pickups, 2U);
    EXPECT_EQ(run.completions, 2U);
}

} // namespace
