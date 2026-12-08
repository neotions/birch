#include "birch/light_emitters.hpp"

#include <gtest/gtest.h>
#include <limits>

namespace {
using namespace birch;

SpotEmitter light(bool on = true, int priority = 0) {
    return {.radius = 8.F, .color = {1.F, .5F, .25F}, .enabled = on, .priority = priority};
}

TEST(LightEmitters, PlacedLightsFollowEntityWithoutOwningPoseOrWorldState) {
    EntityRegistry world;
    const auto h = world.spawn({{1.F, 2.F, 3.F}});
    LightEmitters emitters(world);
    EXPECT_FALSE(emitters.select());

    auto spot = light(false);
    spot.offset = {0.F, 1.F, 0.F};
    spot.direction = {0.F, 0.F, 2.F};
    ASSERT_TRUE(emitters.attach(h, spot));
    EXPECT_FALSE(emitters.attach(h, light()));
    EXPECT_FALSE(emitters.select());
    ASSERT_TRUE(emitters.set_enabled(h, true));
    ASSERT_TRUE(emitters.select());
    EXPECT_EQ(emitters.select()->light.position, (Vec3{1.F, 3.F, 3.F}));
    EXPECT_EQ(emitters.select()->direction, (Vec3{0.F, 0.F, 1.F}));

    world.setPosition(h, {10.F, 2.F, 3.F});
    ASSERT_TRUE(emitters.select());
    EXPECT_EQ(emitters.select()->light.position, (Vec3{10.F, 3.F, 3.F}));
    EXPECT_TRUE(emitters.remove(h));
    EXPECT_FALSE(emitters.get(h));
    EXPECT_FALSE(emitters.select());
}

TEST(LightEmitters, AttachmentTransformsLocalOffsetAndDirectionWithoutMovingEntity) {
    EntityRegistry world;
    const auto h = world.spawn({{1.F, 2.F, 3.F}});
    LightEmitters emitters(world);
    auto spot = light();
    spot.offset = {1.F, 2.F, 3.F};
    ASSERT_TRUE(emitters.attach(h, spot));
    const std::array poses{LightAttachmentPose{h, {10.F, 20.F, 30.F}, {2.F, 0.F, 0.F}}};
    const auto attached = emitters.select(poses);
    ASSERT_TRUE(attached);
    EXPECT_EQ(attached->light.position, (Vec3{13.F, 22.F, 29.F}));
    EXPECT_EQ(attached->direction, (Vec3{1.F, 0.F, 0.F}));
    EXPECT_EQ(world.get(h)->position, (Vec3{1.F, 2.F, 3.F}));
}

TEST(LightEmitters, PriorityAndHandleDecideWinnerWithNeutralInvalidPoseFallback) {
    EntityRegistry world;
    const auto first = world.spawn({{1.F, 0.F, 0.F}});
    const auto second = world.spawn({{2.F, 0.F, 0.F}});
    LightEmitters emitters(world);
    ASSERT_TRUE(emitters.attach(second, light(true, 2))); // Reverse insertion order.
    ASSERT_TRUE(emitters.attach(first, light(true, 2)));
    ASSERT_TRUE(emitters.select());
    EXPECT_EQ(emitters.select()->light.position.x, 1.F);
    ASSERT_TRUE(emitters.update(second, light(true, 3)));
    ASSERT_TRUE(emitters.select());
    EXPECT_EQ(emitters.select()->light.position.x, 2.F);
    const std::array badPose{LightAttachmentPose{second, {}, {0.F, 2.F, 0.F}}};
    ASSERT_TRUE(emitters.select(badPose));
    EXPECT_EQ(emitters.select(badPose)->light.position.x, 1.F);
    ASSERT_TRUE(emitters.set_enabled(first, false));
    EXPECT_FALSE(emitters.select(badPose));
    const std::array duplicate{LightAttachmentPose{second},
                               LightAttachmentPose{second, {1.F, 2.F, 3.F}}};
    EXPECT_FALSE(emitters.select(duplicate));
}

TEST(LightEmitters, InvalidUpdatesAreAtomicAndStaleOwnersCanNeverEmit) {
    EntityRegistry world;
    const auto h = world.spawn({{1.F, 2.F, 3.F}});
    LightEmitters emitters(world);
    auto invalid = light();
    invalid.innerCos = invalid.outerCos; // Undefined smoothstep cone.
    EXPECT_FALSE(emitters.attach(h, invalid));
    invalid = light();
    invalid.radius = 1e-30F; // The squared radius is flushed to zero by the GPU.
    EXPECT_FALSE(emitters.attach(h, invalid));
    invalid.radius = std::numeric_limits<float>::max(); // The squared radius overflows.
    EXPECT_FALSE(emitters.attach(h, invalid));
    ASSERT_TRUE(emitters.attach(h, light()));
    invalid = light();
    invalid.color.x = std::numeric_limits<float>::quiet_NaN();
    EXPECT_FALSE(emitters.update(h, invalid));
    ASSERT_TRUE(emitters.select());
    EXPECT_EQ(emitters.select()->light.color.x, 1.F);

    ASSERT_TRUE(world.destroy(h));
    const auto reused = world.spawn({{2.F, 3.F, 4.F}});
    ASSERT_EQ(reused.index, h.index);
    ASSERT_NE(reused.generation, h.generation);
    EXPECT_FALSE(emitters.get(h));
    EXPECT_FALSE(emitters.get(reused));
    EXPECT_FALSE(emitters.select());
    EXPECT_FALSE(emitters.update(h, light()));
    EXPECT_FALSE(emitters.set_enabled(h, true));
    ASSERT_TRUE(emitters.attach(reused, light()));
    EXPECT_FALSE(emitters.remove(h)); // It cannot remove the new generation.
    ASSERT_TRUE(emitters.select());
    EXPECT_EQ(emitters.select()->light.position, (Vec3{2.F, 3.F, 4.F}));
}

TEST(LightEmitters, AttachmentCapacityIsBoundedAndDeadSlotsAreReclaimed) {
    EntityRegistry world;
    LightEmitters emitters(world);
    std::array<EntityHandle, LightEmitters::capacity> handles{};
    for (auto &h : handles) {
        h = world.spawn({});
        ASSERT_TRUE(emitters.attach(h, light()));
    }
    const auto excess = world.spawn({});
    EXPECT_FALSE(emitters.attach(excess, light()));
    ASSERT_TRUE(world.destroy(handles.front()));
    EXPECT_TRUE(emitters.attach(excess, light()));
    EXPECT_FALSE(emitters.get(handles.front()));
    EXPECT_TRUE(emitters.get(excess));
}
} // namespace
