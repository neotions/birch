#include "birch/content.hpp"
#include "birch/terrain_collision_stage.hpp"

#include <gtest/gtest.h>

namespace {
using namespace birch;

// Section-local geometry, not fabricated occupancy flags: every observation below
// crosses Jolt's narrow phase, and the motor test steps a real character capsule.
SectionMesh platform(SectionCoord key, float left, float right, float height, std::uint64_t rev) {
    SectionMesh mesh;
    mesh.section = key;
    mesh.revision = rev;
    mesh.collisionVertices = {{left, height, -4}, {left, height, 4},
                              {right, height, 4}, {right, height, -4}};
    mesh.collisionIndices = {0, 1, 2, 0, 2, 3};
    return mesh;
}

void expect_height(PhysicsWorld &world, float x, float y) {
    const auto hit = world.raycast({x, 10, 0}, {0, -20, 0});
    ASSERT_TRUE(hit);
    EXPECT_NEAR(hit->position.y, y, .005F);
}

constexpr SectionCoord left{0, 0, 0}, right{1, 0, 0};
constexpr std::size_t oneMiB = 1024 * 1024;

TEST(TerrainCollisionStage, PreviousSupportingFloorStaysLiveUntilBothSectionsAreReady) {
    PhysicsWorld world;
    ASSERT_TRUE(world.set_section_mesh(platform(left, -4, 0, 0, 1)));
    ASSERT_TRUE(world.set_section_mesh(platform(right, 0, 4, 0, 1)));
    CharacterMotor rider(world, MotorConfig{}, {-2, 1, 0});
    for (int i = 0; i < 180; ++i) rider.fixed_step({});
    ASSERT_TRUE(rider.grounded());
    const float support = rider.position().y;
    const auto oldBytes = world.section_bytes();

    TerrainCollisionStage batch(world, oneMiB);
    ASSERT_TRUE(batch.prepare(platform(left, -4, 0, 0, 2)));
    ASSERT_TRUE(batch.prepare(platform(right, 0, 4, 1, 2)));
    EXPECT_GT(batch.staged_bytes(), 0u);
    EXPECT_EQ(world.section_bytes(), oldBytes);
    expect_height(world, 2, 0);
    for (int i = 0; i < 120; ++i) {
        rider.fixed_step({});
        ASSERT_NEAR(rider.position().y, support, .03F);
    }
    ASSERT_TRUE(batch.adopt());
    EXPECT_EQ(batch.staged_bytes(), 0u);
    expect_height(world, -2, 0);
    expect_height(world, 2, 1);
    rider.fixed_step({});
    EXPECT_NEAR(rider.position().y, support, .03F);
    EXPECT_EQ(world.section_count(), 2u);
}

TEST(TerrainCollisionStage, StaleSiblingCancelsEntireBatchButUnrelatedEditDoesNot) {
    PhysicsWorld world;
    ASSERT_TRUE(world.set_section_mesh(platform(left, -4, 0, 0, 1)));
    ASSERT_TRUE(world.set_section_mesh(platform(right, 0, 4, 0, 1)));
    TerrainCollisionStage stale(world, oneMiB);
    ASSERT_TRUE(stale.prepare(platform(left, -4, 0, 1, 2)));
    ASSERT_TRUE(stale.remove(right, 2));
    ASSERT_TRUE(world.set_section_mesh(platform(right, 0, 4, 2, 3)));
    EXPECT_FALSE(stale.adopt());
    expect_height(world, -2, 0);
    expect_height(world, 2, 2);

    TerrainCollisionStage fresh(world, oneMiB);
    ASSERT_TRUE(fresh.remove(left, 4));
    ASSERT_TRUE(world.set_section_mesh(platform(right, 0, 4, 3, 4)));
    ASSERT_TRUE(fresh.adopt());
    EXPECT_FALSE(world.raycast({-2, 10, 0}, {0, -20, 0}));
    expect_height(world, 2, 3);
}

TEST(TerrainCollisionStage, AbsentToPresentToAbsentIsNotTheOriginalRead) {
    PhysicsWorld world;
    TerrainCollisionStage stale(world, oneMiB);
    ASSERT_TRUE(stale.prepare(platform(right, 0, 4, 1, 1)));
    ASSERT_TRUE(world.set_section_mesh(platform(right, 0, 4, 2, 2)));
    world.remove_section(right);
    EXPECT_FALSE(stale.adopt());
    EXPECT_EQ(world.section_count(), 0u);
    EXPECT_FALSE(world.raycast({2, 10, 0}, {0, -20, 0}));
}

TEST(TerrainCollisionStage, BadMeshBudgetDuplicateAndAbandonCannotLeakOrPartiallyAdopt) {
    PhysicsWorld world;
    ASSERT_TRUE(world.set_section_mesh(platform(left, -4, 0, 0, 1)));
    const auto oldBytes = world.section_bytes();
    {
        TerrainCollisionStage abandoned(world, oneMiB);
        ASSERT_TRUE(abandoned.prepare(platform(right, 0, 4, 2, 2)));
    }
    EXPECT_EQ(world.section_count(), 1u);
    auto bad = platform(right, 0, 4, 1, 2);
    bad.collisionIndices.back() = 99;
    TerrainCollisionStage invalid(world, oneMiB);
    ASSERT_TRUE(invalid.remove(left, 2));
    EXPECT_THROW(invalid.prepare(bad), std::invalid_argument);
    EXPECT_FALSE(invalid.adopt());

    TerrainCollisionStage budget(world, 0);
    ASSERT_TRUE(budget.remove(left, 2));
    EXPECT_THROW(budget.prepare(platform(right, 0, 4, 1, 2)), std::length_error);
    EXPECT_FALSE(budget.adopt());

    TerrainCollisionStage duplicate(world, oneMiB);
    ASSERT_TRUE(duplicate.prepare(platform(left, -4, 0, 1, 2)));
    EXPECT_THROW(duplicate.remove(left, 3), std::invalid_argument);
    EXPECT_FALSE(duplicate.adopt());

    TerrainCollisionStage stale(world, oneMiB);
    EXPECT_FALSE(stale.prepare(platform(left, -4, 0, 1, 1)));
    EXPECT_FALSE(stale.adopt());
    EXPECT_EQ(world.section_count(), 1u);
    EXPECT_EQ(world.section_bytes(), oldBytes);
    expect_height(world, -2, 0);
    EXPECT_FALSE(world.raycast({2, 10, 0}, {0, -20, 0}));
}
} // namespace
