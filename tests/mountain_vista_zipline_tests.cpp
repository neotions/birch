#include "../games/birch_demo/mountain_vista_zipline.hpp"
#include "../games/birch_demo/world_catalog.hpp"

#include <chrono>
#include <gtest/gtest.h>
#include <thread>

namespace {
using namespace birch;
using namespace birch_demo;

bool ready(WorldPlay &play) {
    const auto deadline = std::chrono::steady_clock::now()+std::chrono::seconds(30);
    while (!play.ready() && std::chrono::steady_clock::now() < deadline) {
        play.pump();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return play.ready();
}

TEST(MountainVistaZipline, BoardsViaInteractAndCarriesTheSamePlayerAcrossTheRavine) {
    auto mount = mount_world(WorldMode::mountainVista);
    ColumnRuntimeConfig config;
    config.column_bytes = 48U*1024U*1024U;
    WorldPlay play{std::move(mount.definition),nullptr,config};
    VistaZipline ride{play};
    constexpr Vec3 toward{1.F,0.F,0.F};
    play.teleport(VistaZipline::board_pose()-toward*.85F);
    ASSERT_TRUE(ready(play));
    for (int i = 0; i < 20; ++i)
        play.tick({});
    play.pump();
    const auto aim = normalized(VistaZipline::board_pose()+Vec3{0.F,1.45F,0.F}-play.eye());
    const auto target = play.hover(play.eye(),aim);
    ASSERT_TRUE(target);
    ASSERT_EQ(target->name,"Zip line");
    const auto player = play.player_handle();
    const auto health = play.health();
    play.tick({},aim);
    ASSERT_TRUE(play.mounted_on());
    const auto start = play.position();
    float furthest = start.x;
    for (int i = 0; i < 2500 && play.mounted_on(); ++i) {
        play.pump();
        ride.step(play);
        play.tick(MotorInput{.direction={0.F,0.F,1.F},.jump_pressed=true});
        furthest = std::max(furthest,play.position().x);
        if (i%5 == 0)
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    EXPECT_FALSE(play.mounted_on()) << "Last accepted feet at " << play.position().x << ","
                                   << play.position().y << "," << play.position().z;
    EXPECT_GT(furthest-start.x,80.F);
    EXPECT_NEAR(play.position().x,VistaZipline::exit_pose().x,.25F);
    EXPECT_NEAR(play.position().z,VistaZipline::exit_pose().z,.25F);
    EXPECT_EQ(play.player_handle(),player);
    EXPECT_EQ(play.health(),health);
    ride.step(play);
    EXPECT_EQ(ride.trolley(),vista_zipline::world_position(vista_zipline::launchAnchor));
}

} // namespace
