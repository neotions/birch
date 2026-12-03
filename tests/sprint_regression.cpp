#include "birch/content.hpp"
#include "birch/physics.hpp"
#include <gtest/gtest.h>
using namespace birch;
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
    WorldPlay play;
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
