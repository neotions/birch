#include "../games/birch_demo/demo_world_play.hpp"
#include "birch/hit_query.hpp"
#include "birch/world_play.hpp"

#include <gtest/gtest.h>
#include <algorithm>
#include <chrono>
#include <thread>

namespace birch {
namespace {
using namespace birch_demo;
TEST(PointCast, YawedProxyTurnsAboutItsCentreAndKeepsWorldTranslation) {
    const HitBox box{{1, 1},          8,    {{9.F, 0.F, 2.9F}, {11.F, 1.F, 3.1F}},
                     {0.F, 2.F, 0.F}, true, 1.5707963F};
    const auto cast = [&](float y, float z, HitTime time) {
        return cast_point({9.F, y, z}, {11.F, y, z}, time, {}, std::span{&box, 1});
    };
    const auto hit = cast(.5F, 3.8F, HitTime::snapshot);
    EXPECT_EQ(hit.status, HitStatus::blocked);
    EXPECT_NEAR(hit.point.x, 9.9F, .0001F);
    EXPECT_EQ(cast(.5F, 4.2F, HitTime::snapshot).status, HitStatus::clear);
    EXPECT_EQ(cast(1.5F, 3.8F, HitTime::snapshot).status, HitStatus::clear);
    EXPECT_EQ(cast(1.5F, 3.8F, HitTime::interval).status, HitStatus::blocked);
}
TEST(PointCast, ClosedEndpointAndStartingOverlap) {
    const std::array boxes{HitBox{{1, 1}, 3, {{1, -1, -1}, {2, 1, 1}}, {}, false}};
    const auto contact = cast_point({0, 0, 0}, {1, 0, 0}, HitTime::snapshot, {}, boxes);
    EXPECT_EQ(contact.status, HitStatus::target);
    EXPECT_FLOAT_EQ(contact.fraction, 1.F);
    EXPECT_EQ(contact.region, 3U);
    EXPECT_FLOAT_EQ(cast_point({1.5F, 0, 0}, {2, 0, 0}, HitTime::snapshot, {}, boxes).fraction, 0.F);
    EXPECT_EQ(cast_point({}, {}, HitTime::snapshot, {}, boxes).status, HitStatus::invalid);
}
TEST(PointCast, CrossingPlateContactsWhenBothFrozenEndsMiss) {
    const HitBox crossing{{1, 1}, 0, {{.4F, -1.15F, -.1F}, {.6F, -.85F, .1F}}, {0, 2, 0}, false};
    const auto sweep = cast_point({}, {1, 0, 0}, HitTime::interval, {}, std::span{&crossing, 1});
    EXPECT_EQ(sweep.status, HitStatus::target);
    EXPECT_NEAR(sweep.fraction, .425F, .00001F);
    EXPECT_EQ(cast_point({}, {1, 0, 0}, HitTime::snapshot, {}, std::span{&crossing, 1}).status,
              HitStatus::clear);
    auto end = crossing;
    end.start.min = end.start.min + end.translation;
    end.start.max = end.start.max + end.translation;
    EXPECT_EQ(cast_point({}, {1, 0, 0}, HitTime::snapshot, {}, std::span{&end, 1}).status,
              HitStatus::clear);
    const HitBox departing{{1, 1}, 0, {{.75F, -.1F, -.1F}, {.85F, .1F, .1F}}, {0, 2, 0}, false};
    EXPECT_EQ(cast_point({}, {1, 0, 0}, HitTime::interval, {}, std::span{&departing, 1}).status,
              HitStatus::clear);
}
TEST(PointCast, UnknownAndKnownBlockersOutrankTiedTarget) {
    const HitBox target{{5, 1}, 2, {{.5F, -1, -1}, {.51F, 1, 1}}, {}, false};
    const HitBox blocker{{7, 1}, 0, target.start, {}, true};
    std::array proxies{target, blocker};
    const auto cast = [&](RayQuery terrain) {
        return cast_point({}, {1, 0, 0}, HitTime::snapshot, terrain, proxies);
    };
    EXPECT_EQ(cast({}).entity, blocker.entity);
    std::ranges::reverse(proxies);
    EXPECT_EQ(cast({}).entity, blocker.entity);
    EXPECT_EQ(cast({QueryStatus::missingWorld, {}, .5F}).status, HitStatus::unavailable);
    EXPECT_EQ(cast({QueryStatus::missingWorld, {}, .4F, true}).status, HitStatus::outside);
    const RayQuery distant{QueryStatus::missingWorld, {}, .75F};
    const std::array exclude{blocker.entity};
    const auto near = cast_point({}, {1, 0, 0}, HitTime::snapshot, distant, proxies, exclude);
    EXPECT_EQ(near.entity, target.entity);
    EXPECT_EQ(near.status, HitStatus::target);
}
TEST(LaboratoryHitLane, InputTravelsThroughWorldAndPartitionBlocks) {
    using namespace std::chrono_literals;
    DemoWorldPlay play(WorldMode::laboratory);
    play.teleport(kLaboratoryHitLane.viewer);
    const auto stop = std::chrono::steady_clock::now() + 12s;
    while ((!play.ready() || play.terrain().stats().pending_jobs != 0U) &&
           std::chrono::steady_clock::now() < stop) {
        play.pump();
        std::this_thread::sleep_for(1ms);
    }
    ASSERT_TRUE(play.ready());
    play.pump();
    const auto press = [&](Vec3 point, std::string_view name) {
        const auto direction = point - play.eye();
        const auto hit = play.hover(play.eye(), direction);
        ASSERT_TRUE(hit) << name;
        ASSERT_EQ(hit->name, name);
        play.tick({}, direction);
        play.pump();
    };
    press(kLaboratoryHitLane.buttons[0], "Instant pulse");
    ASSERT_TRUE(play.lab_hit_snapshot());
    EXPECT_EQ(play.lab_hit_snapshot()->result.status, HitStatus::blocked);
    const auto partition = play.definition().laboratory_partition();
    ASSERT_TRUE(partition);
    press(partition->switches[0] + Vec3{0, .3F, 0}, "Partition control");
    press(kLaboratoryHitLane.buttons[0], "Instant pulse");
    ASSERT_TRUE(play.lab_hit_snapshot());
    EXPECT_EQ(play.lab_hit_snapshot()->result.status, HitStatus::target);
    const auto instant = play.lab_hit_snapshot()->action;
    press(kLaboratoryHitLane.buttons[1], "Traveling marker");
    EXPECT_EQ(play.lab_hit_snapshot()->action, instant);
    for (int i = 0; i < 150 && play.lab_hit_snapshot()->action == instant; ++i)
        play.tick({});
    ASSERT_GT(play.lab_hit_snapshot()->action, instant);
    EXPECT_TRUE(play.lab_hit_snapshot()->traveling);
    EXPECT_TRUE(play.lab_hit_snapshot()->result.status == HitStatus::target ||
                play.lab_hit_snapshot()->result.status == HitStatus::clear);
    DemoWorldPlay mini(WorldMode::mini);
    EXPECT_FALSE(mini.lab_hit_snapshot());
}
} // namespace
} // namespace birch
