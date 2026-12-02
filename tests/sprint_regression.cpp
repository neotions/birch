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
    settings.nextDistance();
    EXPECT_EQ(settings.distances[settings.distance], 24);
    for (int i = 0; i < 4; ++i)
        settings.nextTarget();
    EXPECT_EQ(settings.targets[settings.target], 0);
    for (int i = 0; i < 3; ++i)
        settings.nextResolution();
    EXPECT_EQ(settings.sizes[settings.resolution].width, 1280);
    EXPECT_TRUE(settings.showFps);
}
