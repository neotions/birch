#include "../games/birch_demo/demo_world_play.hpp"
#include "birch/content.hpp"
#include "birch/physics.hpp"
#include <gtest/gtest.h>
using namespace birch;
using namespace birch_demo;
TEST(Sprint, FasterGroundTravelStillStopsAtUnreadyBoundary) {
    World world;
    std::vector<VoxelEdit> floor;
    for (int x = 0; x < 30; ++x)
        for (int z = 0; z < 4; ++z)
            floor.push_back({{x, 0, z}, MaterialId{1}, {}});
    ASSERT_TRUE(world.edit(floor).ok);
    PhysicsWorld physics;
    for (const auto &[key, mesh] : world.meshes())
        ASSERT_TRUE(physics.set_section_mesh(key, mesh));
    auto travel = [&](bool sprint, bool guard) {
        CharacterMotor motor(physics, MotorConfig{}, {2, 1, 2});
        const MotorMovementGuard edge{
            nullptr, [](void *, Vec3, Vec3 dest, float radius) { return dest.x + radius < 8; }};
        for (int i = 0; i < 120; ++i)
            motor.fixed_step({{1, 0, 0}, false, sprint}, 1.F / 120,
                             guard ? edge : MotorMovementGuard{});
        return motor.position().x;
    };
    EXPECT_GT(travel(true, false), travel(false, false) + 1);
    EXPECT_LT(travel(true, true), 8);
}

#include "../app/world_settings.hpp"
TEST(WorldSettings, BoundedIndependentChoices) {
    birch::app::WorldSettings settings;
    const auto distance = settings.parseRenderDistance("72");
    ASSERT_TRUE(distance);
    settings.renderDistance = *distance;
    for (int i = 0; i < 4; ++i)
        settings.nextTarget();
    EXPECT_EQ(settings.targets[settings.target], 0);
    EXPECT_EQ(settings.renderDistance, 72);
    const auto size = settings.parseSize("3440x1440");
    ASSERT_TRUE(size);
    EXPECT_EQ(size->width, 3440);
    EXPECT_EQ(size->height, 1440);
    EXPECT_FALSE(settings.parseSize("1920x1080x"));
    EXPECT_FALSE(settings.parseSize("0x1080"));
    EXPECT_TRUE(settings.showFps);
}

#include "../app/world_route.hpp"
#include <thread>
TEST(Sprint, StreamedGardenRoundTrip) {
    DemoWorldPlay play;
    auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(30);
    while (!play.ready() && std::chrono::steady_clock::now() < deadline) {
        play.pump();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    ASSERT_TRUE(play.ready());
    app::WorldRoute route(app::garden_route(play.definition(), false, true), true);
    GardenPlot control(kWorldCrop, 6, 0);
    bool evicted = false, returned = false;
    while (!route.finished() && std::chrono::steady_clock::now() < deadline &&
           play.time() < 12000) {
        play.pump();
        if (!play.plot_visible())
            evicted = true;
        else if (evicted)
            returned = true;
        auto before = play.time();
        bool wet = route.watered();
        route.step(play);
        if (!wet && route.watered())
            control.setWatered(0, true, before);
        control.advanceTo(play.time());
        if (play.time() % 4 == 0)
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    ASSERT_TRUE(route.finished());
    EXPECT_TRUE(returned);
    EXPECT_TRUE(route.watered());
    while (play.time() % 12 != 0)
        play.tick({});
    control.advanceTo(play.time());
    for (size_t half = 0; half < 2; ++half)
        for (size_t i = 0; i < 6; ++i)
            EXPECT_EQ(play.garden().growthUnits(half, i), control.growthUnits(half, i));
}

TEST(WorldCamera, WalkIsOptionalDistanceDrivenAndIndependentOfAimOrigin) {
    WorldCameraMotion camera;
    float peak = 0.F;
    const MotorInput forward{{1, 0, 0}};
    for (int i = 0; i < 120; ++i) {
        camera.advance({.035F, 0, 0}, true, true, forward, 0, kWorldFixedStep);
        EXPECT_FLOAT_EQ(camera.offset(), 0.F);
        peak = std::max(peak, std::abs(camera.walking_stride()));
    }
    EXPECT_GT(peak, .7F);
    EXPECT_LE(peak, 1.F);
    for (int i = 0; i < 60; ++i)
        camera.advance({}, true, true, forward, 0, kWorldFixedStep);
    EXPECT_NEAR(camera.walking_stride(), 0.F, .001F);
    camera.advance({.04F, 0, 0}, false, false, forward, 0, kWorldFixedStep);
    EXPECT_NEAR(camera.walking_stride(), 0.F, .001F);
}

TEST(WorldCamera, SprintAndLandingOffsetsAreBoundedAndSettle) {
    WorldCameraMotion camera;
    float peak = 0;
    for (int i = 0; i < 120; ++i) {
        camera.advance({.08F, 0, 0}, true, true, {{1, 0, 0}, false, true}, 0, kWorldFixedStep);
        peak = std::max(peak, std::abs(camera.offset()));
    }
    EXPECT_GT(peak, .005F);
    EXPECT_LE(peak, .012F);
    for (int i = 0; i < 60; ++i)
        camera.advance({}, true, true, {}, 0, kWorldFixedStep);
    EXPECT_NEAR(camera.offset(), 0, .0001F);
    camera.advance({0, -.05F, 0}, false, false, {}, -6, kWorldFixedStep);
    camera.advance({}, false, true, {}, 0, kWorldFixedStep);
    EXPECT_LT(camera.offset(), 0);
    for (int i = 0; i < 30; ++i) {
        EXPECT_GE(camera.offset(), -.028F);
        camera.advance({}, true, true, {}, 0, kWorldFixedStep);
    }
    EXPECT_NEAR(camera.offset(), 0, .0001F);
}

namespace {
constexpr float terraceVoxel = 1.F / 3.F;
constexpr int terraceTicks = 120;

void build_terraces(PhysicsWorld &physics, bool doubleStep = false) {
    // Three-cell treads keep the real voxel seam and riser geometry. The
    // outer flat runs let sprint reach speed before it meets the stairs.
    World terrain(MaterialRegistry::defaults(), terraceVoxel);
    std::vector<VoxelEdit> edits;
    for (int x = -18; x < 46; ++x) {
        const int height = doubleStep ? (x < 9 ? 1 : 3) : std::clamp((x - 3) / 3 + 1, 1, 6);
        for (int z = -6; z <= 6; ++z)
            for (int y = 0; y < height; ++y)
                edits.push_back({{x, y, z}, MaterialId{1}, {}});
    }
    ASSERT_TRUE(terrain.edit(edits).ok);
    for (const auto &[key, mesh] : terrain.meshes())
        ASSERT_TRUE(physics.set_section_mesh(key, mesh));
}
} // namespace

TEST(WorldCamera, SprintOverRealVoxelTerracesInBothDirections) {
    PhysicsWorld physics;
    build_terraces(physics);
    MotorConfig config;
    config.flat_foot = true;
    config.step_height = .42F;
    for (const bool uphill : {true, false})
        for (const float sideways : {0.F, .18F}) {
            SCOPED_TRACE(uphill ? "ascent" : "descent");
            SCOPED_TRACE(sideways);
            CharacterMotor motor(physics, config,
                                 {uphill ? -2.F : 8.F, uphill ? terraceVoxel : 2.F, -.8F});
            WorldCameraMotion camera;
            const MotorInput sprint{normalized({uphill ? 1.F : -1.F, 0, sideways}), false, true};
            float peakEye = 0, peakStep = 0, minimumRun = 1.F;
            int unsupported = 0;
            for (int tick = 0; tick < terraceTicks; ++tick) {
                const auto before = motor.position();
                const float beforeEye = before.y + camera.offset();
                const bool wasGrounded = motor.grounded();
                motor.fixed_step(sprint, kWorldFixedStep);
                const auto travel = motor.position() - before;
                const auto grounded = motor.grounded();
                camera.advance(travel, wasGrounded, grounded, sprint, motor.velocity().y,
                               kWorldFixedStep);
                peakStep = std::max(peakStep, std::abs(travel.y));
                if (tick > 25) {
                    peakEye = std::max(peakEye,
                                       std::abs(motor.position().y + camera.offset() - beforeEye));
                    minimumRun = std::min(minimumRun, std::abs(travel.x));
                    unsupported += grounded ? 0 : 1;
                }
            }
            EXPECT_NEAR(motor.position().y, uphill ? 2.F : terraceVoxel, .06F);
            EXPECT_GT(minimumRun, .040F);
            EXPECT_EQ(unsupported, 0);
            EXPECT_LT(peakEye, .060F)
                << "eye displacement per tick; feet displaced as much as " << peakStep;
            const auto label =
                std::string(uphill ? "ascent" : "descent") + (sideways > 0 ? "_oblique" : "");
            RecordProperty(label + "_eye_peak_mm", static_cast<int>(std::round(peakEye * 1000.F)));
            RecordProperty(label + "_feet_peak_mm",
                           static_cast<int>(std::round(peakStep * 1000.F)));
        }
}

TEST(WorldCamera, SprintLeavesRealDropAndCannotAutoClimbTwoVoxels) {
    MotorConfig config;
    config.flat_foot = true;
    config.step_height = .42F;

    PhysicsWorld openEdge;
    build_terraces(openEdge);
    CharacterMotor offEdge(openEdge, config, {12.F, 2.F, 0});
    WorldCameraMotion camera;
    const MotorInput sprint{{1, 0, 0}, false, true};
    for (int tick = 0; tick < terraceTicks; ++tick) {
        const auto before = offEdge.position();
        const bool supported = offEdge.grounded();
        offEdge.fixed_step(sprint, kWorldFixedStep);
        camera.advance(offEdge.position() - before, supported, offEdge.grounded(), sprint,
                       offEdge.velocity().y, kWorldFixedStep);
    }
    EXPECT_GT(offEdge.position().x, 16.F);
    EXPECT_LT(offEdge.position().y, 1.F);
    EXPECT_FALSE(offEdge.grounded());
    EXPECT_LT(offEdge.velocity().y, -2.F);
    EXPECT_NEAR(camera.offset(), 0, .001F);

    PhysicsWorld wall;
    build_terraces(wall, true);
    CharacterMotor atWall(wall, config, {0, terraceVoxel, 0});
    for (int tick = 0; tick < terraceTicks; ++tick)
        atWall.fixed_step(sprint, kWorldFixedStep);
    EXPECT_LT(atWall.position().x, 3.F);
    EXPECT_NEAR(atWall.position().y, terraceVoxel, .04F);

    atWall.fixed_step({sprint.direction, true, true}, kWorldFixedStep);
    for (int tick = 0; tick < 60; ++tick)
        atWall.fixed_step(sprint, kWorldFixedStep);
    EXPECT_GT(atWall.position().x, 4.F);
    EXPECT_GT(atWall.position().y, .95F);
}

namespace {
// Exercise real section boundaries at Brook-scale coordinates. A diagonal
// contour has outside corners even when the player follows it exactly.
void build_slope(PhysicsWorld &physics, int tread, bool diagonal) {
    World terrain(MaterialRegistry::defaults(), terraceVoxel);
    std::vector<VoxelEdit> edits;
    for (int x = -42; x < 54; ++x)
        for (int z = -43; z < 55; ++z) {
            const int run = x + (diagonal ? z : 0);
            const int rises = run < 0 ? 0 : std::min(1 + run / tread, 6);
            for (int y = 0; y <= rises; ++y)
                edits.push_back({{x + 1536, y + 144, z + 1152}, MaterialId{1}, {}});
        }
    ASSERT_TRUE(terrain.edit(edits).ok);
    for (const auto &[key, mesh] : terrain.meshes())
        ASSERT_TRUE(physics.set_section_mesh(key, mesh));
}

Vec3 travel_slope(PhysicsWorld &physics, Vec3 offset, Vec3 direction, bool sprint, int ticks,
                  float walkScale = .8F) {
    MotorConfig config;
    config.flat_foot = true;
    config.step_height = .42F;
    const auto start = Vec3{512.F, 48.F + terraceVoxel, 384.F} + offset;
    CharacterMotor motor(physics, config, start);
    const MotorInput input{normalized(direction), false, sprint};
    const MotorMedium medium{.walk_scale = walkScale};
    int stalled = 0, longest = 0;
    for (int tick = 0; tick < ticks; ++tick) {
        const auto before = motor.position();
        motor.fixed_step(input, kWorldFixedStep, {}, medium);
        const auto delta = motor.position() - before;
        if (tick < 24)
            continue;
        stalled = dot(delta, input.direction) < .01F ? stalled + 1 : 0;
        longest = std::max(longest, stalled);
    }
    EXPECT_LE(longest, 3);
    return motor.position() - start;
}
} // namespace

TEST(Sprint, SkimmingOneVoxelLipPreservesPaceAndCrossesOnShallowInput) {
    PhysicsWorld physics;
    build_slope(physics, 45, false);
    for (const bool sprint : {false, true}) {
        for (float ratio : {0.F, .01F, .06F, .18F, .3F, .65F}) {
            SCOPED_TRACE(ratio);
            SCOPED_TRACE(sprint);
            const auto direction = normalized(Vec3{ratio, 0, 1});
            const auto travel = travel_slope(physics, {-.376F, 0, -1.55F}, direction, sprint, 158);
            const float expected = sprint ? 12.04F : 6.99F;
            EXPECT_NEAR(travel.z, direction.z * expected, .20F);
            EXPECT_NEAR(travel.x, direction.x * expected, .15F);
            EXPECT_NEAR(travel.y, ratio == 0 ? 0.F : terraceVoxel, .045F);
        }
    }
}

TEST(Sprint, ObliqueWalkClimbsNarrowTreadsAndDiagonalCorners) {
    for (const auto [tread, diagonal] : {std::pair{1, false}, {2, true}, {3, true}}) {
        PhysicsWorld physics;
        build_slope(physics, tread, diagonal);
        SCOPED_TRACE(tread);
        for (const float ratio : {.3F, .65F, 1.F, 2.F}) {
            SCOPED_TRACE(ratio);
            for (const float scale : {.8F, 1.F})
                for (const bool sprint : {false, true}) {
                    const auto travel = travel_slope(physics, {-1.2F, 0, -1.55F}, {ratio, 0, 1},
                                                     sprint, 197, scale);
                    EXPECT_NEAR(travel.y, 6 * terraceVoxel, .055F);
                }
        }
    }
}

TEST(Sprint, BothDirectionsParallelToDiagonalVoxelSlope) {
    for (int tread : {2, 3}) {
        PhysicsWorld physics;
        build_slope(physics, tread, true);
        SCOPED_TRACE(tread);
        for (const float sign : {-1.F, 1.F})
            for (int i = 0; i < 12; ++i)
                for (const bool sprint : {false, true}) {
                    SCOPED_TRACE(sign);
                    SCOPED_TRACE(i);
                    const float along = .035F * i;
                    const auto dir = normalized(Vec3{-sign, 0, sign});
                    const auto travel =
                        travel_slope(physics, {along, 0, -.55F - along}, dir, sprint, 145);
                    EXPECT_NEAR(dot(travel, dir), sprint ? 10.94F : 6.38F, .18F);
                    EXPECT_NEAR(dot(travel, normalized(Vec3{1, 0, 1})), 0.F, .12F);
                    EXPECT_NEAR(travel.y, 0.F, .04F);
                }
    }
}
