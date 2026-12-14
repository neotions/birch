#include "../games/dangerous_cavern/cavern_camera.hpp"
#include <gtest/gtest.h>

namespace {
using namespace birch;
using namespace dangerous_cavern;
TEST(CavernCamera, IronRailKeepsThePlayersEyeAndDoesNotReplayOnReconnect) {
    const auto eye = flecks::rails[0].feet + Vec3{0,1.6F,-1.4F};
    CavernCamera camera;
    Provisions bag;
    knockwater::ExpeditionView view;
    const auto sample = [&](bool busy) {
        return camera.sample(.1F,true,eye,busy,view,false,false,&bag);
    };
    EXPECT_FALSE(sample(false));
    flecks::touch(bag, flecks::Site::wood);
    for (int i=0;i<12;++i) {
        const auto frame = sample(false);
        ASSERT_TRUE(frame);
        EXPECT_EQ(frame->eye,eye);
    }
    EXPECT_FALSE(sample(true));
    EXPECT_FALSE(sample(false));
    CavernCamera resumed;
    EXPECT_FALSE(resumed.sample(.1F,true,eye,false,view,false,false,&bag));
}
TEST(CameraSequence, CutFollowAndInterruptionRestoreOrdinaryView) {
    constexpr std::array track{
        CameraKey{0,{0,1,0},{0,1,1}},CameraKey{2,{0,3,0},{0,3,1}},
        CameraKey{3,{2,1,0},{2,1,1},true},CameraKey{4,{2,1,1},{2,1,2}}};
    CameraSequence camera;
    ASSERT_TRUE(camera.play(track));
    camera.advance(1);
    ASSERT_TRUE(camera.sample());
    EXPECT_FLOAT_EQ(camera.sample()->eye.y,2);
    camera.advance(1.5F);
    EXPECT_FLOAT_EQ(camera.sample()->eye.x,0);
    camera.advance(.5F);
    EXPECT_FLOAT_EQ(camera.sample()->eye.x,2);
    EXPECT_FLOAT_EQ(camera.sample(Vec3{3,1,0})->forward.x,1);
    camera.stop();
    EXPECT_FALSE(camera.sample());
    EXPECT_FALSE(camera.play(track,4));
    EXPECT_FALSE(camera.play(std::span{track}.first(1)));
}
TEST(CavernCamera, TitleFadesWithArrivalAndDisappearsOnSkipOrCompletion) {
    knockwater::ExpeditionView view;
    for (bool skip:{true,false}) {
        CavernCamera camera;
        const auto step=[&](float dt){return camera.sample(dt,false,{},false,view,false,true);};
        EXPECT_TRUE(step(0));
        EXPECT_FLOAT_EQ(camera.title_opacity(),0.F);
        EXPECT_TRUE(step(.6F));
        EXPECT_GT(camera.title_opacity(),0.F);
        EXPECT_LT(camera.title_opacity(),1.F);
        EXPECT_TRUE(step(2.2F));
        EXPECT_FLOAT_EQ(camera.title_opacity(),1.F);
        if (skip) EXPECT_FALSE(camera.skip());
        else {
            EXPECT_TRUE(step(2.2F));
            EXPECT_FLOAT_EQ(camera.title_opacity(),0.F);
            EXPECT_FALSE(step(.5F));
        }
        EXPECT_FLOAT_EQ(camera.title_opacity(),0.F);
        EXPECT_FALSE(step(.1F));
    }
}
TEST(CavernCamera, EntryCrossingAndHuntAreIndependent) {
    CavernCamera camera;
    knockwater::ExpeditionState state;
    auto &v=state.view;
    EXPECT_TRUE(camera.sample(.1F,false,{},false,v,false,true));
    EXPECT_FALSE(camera.skip());
    EXPECT_FALSE(camera.sample(.1F,false,{},false,v,false,true));
    v.openings=2;
    EXPECT_TRUE(camera.sample(1.F,true,knockwater::logJam,false,v,false,false));
    EXPECT_FLOAT_EQ(camera.title_opacity(),0.F);
    EXPECT_FALSE(camera.sample(.1F,true,knockwater::logJam,true,v,false,false));
    v.phase=1;v.attempt=1;v.reveal=960;
    EXPECT_FALSE(camera.sample(.1F,true,{},false,v,false,false));
    EXPECT_TRUE(camera.sample(1.F,true,{},false,v,true,false));
    EXPECT_FLOAT_EQ(camera.title_opacity(),0.F);
    EXPECT_TRUE(camera.skip());
    EXPECT_FALSE(camera.sample(.1F,true,{},false,v,true,false));
    state.players[1].entered=state.players[2].entered=true;
    state.skipped[1]=true;state.reveal_tick();
    EXPECT_EQ(v.reveal,959);
    state.skipped[2]=true;state.reveal_tick();
    EXPECT_EQ(v.reveal,0);
    v.reveal=960;state.skipped.clear();
    for(int i=0;i<960;++i)state.reveal_tick();
    EXPECT_EQ(v.reveal,0);
}
}
