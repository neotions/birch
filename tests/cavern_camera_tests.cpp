#include "../games/dangerous_cavern/cavern_camera.hpp"
#include "../games/dangerous_cavern/cavern_presentation.hpp"
#include "../games/dangerous_cavern/campaign_held_item.hpp"
#include <gtest/gtest.h>

namespace {
using namespace birch;
using namespace dangerous_cavern;
TEST(CavernHud, FiveBuffsUseTheirAuthorityClocksWithoutCapacityLoss) {
    const AbilityView state{Discipline::magic, {1, 4 * second, 7 * second}};
    const auto full = active_buffs(state, 0., 12 * second, 61);
    EXPECT_EQ(std::ranges::count_if(full, [](const ActiveBuff &buff) { return buff.ticks != 0; }), 5);
    EXPECT_EQ(full[4].ticks, 61 * second);
    const auto elapsed = active_buffs(state, 4 * second, 12 * second, 56);
    EXPECT_EQ(elapsed[0].ticks, 0);
    EXPECT_EQ(elapsed[1].ticks, 0);
    EXPECT_EQ(elapsed[2].ticks, 3 * second);
    EXPECT_EQ(elapsed[3].ticks, 8 * second);
    EXPECT_EQ(elapsed[4].ticks, 56 * second);
    const auto expired = active_buffs(state, 12 * second, 12 * second, 0);
    EXPECT_TRUE(std::ranges::none_of(expired, [](const ActiveBuff &buff) { return buff.ticks != 0; }));
}

TEST(CavernHud, InspectionClosesOnTargetChangeOcclusionDeathAndTravel) {
    using knockwater::Species;
    const MonsterStats skipper{23, knockwater::enemy_name(Species::skipper), 40.F, 52.F, Species::skipper};
    const MonsterStats creelback{37, knockwater::enemy_name(Species::creelback), 72.F, 72.F, Species::creelback};
    MonsterInspection display;
    EXPECT_FALSE(display.update(false, skipper));
    EXPECT_TRUE(display.update(true, skipper));
    EXPECT_TRUE(display.update(false, skipper));
    EXPECT_FALSE(display.update(false, creelback));
    EXPECT_FALSE(display.update(false, skipper));
    EXPECT_TRUE(display.update(true, creelback));
    EXPECT_FALSE(display.update(false, std::nullopt));
    EXPECT_TRUE(display.update(true, creelback));
    auto dead = creelback;
    dead.health = 0.F;
    EXPECT_FALSE(display.update(true, dead));
    EXPECT_TRUE(display.update(true, skipper));
    display.clear();
    EXPECT_FALSE(display.update(false, skipper));
    EXPECT_EQ(knockwater::enemy_role(Species::skipper).name, "Skirmisher");
    EXPECT_EQ(knockwater::enemy_role(Species::creelback).name, "Defender");
    EXPECT_EQ(knockwater::enemy_role(Species::shade).name, "Harrier");
    EXPECT_EQ(knockwater::enemy_role(Species::hart).name, "Charger");

    const EntityHandle guarded{37, 1};
    const std::array boxes{HitBox{guarded, 1, {{-.5F, -.5F, 4.F}, {.5F, .5F, 5.F}}, {}, true}};
    const Vec3 end{0.F, 0.F, 8.F};
    EXPECT_EQ(inspection_target({}, end, {}, boxes), guarded);
    EXPECT_FALSE(inspection_target({}, end, {.hit=RayHit{.distance=2.F}}, boxes));
    EXPECT_FALSE(inspection_target({}, end, {QueryStatus::missingWorld, {}, 2.F}, boxes));
}

TEST(CavernHud, RangerZoomChangesTheProjectionAndReleasesToBaseline) {
    CavernPresentation presentation{false, nullptr};
    CavernView facts{
        .dead = false, .feet = std::nullopt, .ability = AbilityView{Discipline::ranged}, .resource = std::nullopt,
        .abilityElapsedTicks = 0., .presentTick = 0., .selectedKind = birch_demo::DangerousItem::bow,
        .selectedOwned = true, .shieldEquipped = false, .shieldRaised = false, .pauseHint = std::nullopt,
        .expedition = nullptr, .personal = nullptr,
    };
    const auto fov = [&](bool aim, bool paused = false) {
        return presentation.update_aim_fov(facts, !paused, paused, false, false, app::PlayerPanel::closed,
                                           true, aim, .15, 85.F);
    };
    EXPECT_FLOAT_EQ(fov(false), 85.F);
    EXPECT_LT(fov(true), 85.F);
    const auto releasing = fov(false);
    EXPECT_LT(releasing, 85.F);
    for (unsigned frame = 0; frame < 10; ++frame)
        (void)fov(false);
    EXPECT_NEAR(fov(false), 85.F, .001F);
    EXPECT_LT(fov(true), 85.F);
    EXPECT_FLOAT_EQ(fov(true, true), 85.F);
}

TEST(CavernReplicas, HeldTorchShowsWickAndShaftButOnlyTheLitTorchEmits) {
    using namespace dangerous_cavern::campaign;
    PlayerView peer{.actor=2, .feet={1, 2, 3}, .connected=true, .heldItem="danger_torch"};
    const auto unlit = peer_torch(peer);
    ASSERT_TRUE(unlit);
    EXPECT_FALSE(unlit->light);
    DrawList cold;
    unlit->draw(cold);
    EXPECT_FALSE(cold.vertices.empty());
    EXPECT_TRUE(std::ranges::none_of(cold.vertices, [](const DrawVertex &vertex) {
        return vertex.normal == kEmissiveWorldNormal;
    }));
    peer.lit = true;
    const auto lit = peer_torch(peer);
    ASSERT_TRUE(lit && lit->light);
    EXPECT_EQ(lit->base, unlit->base);
    EXPECT_GT(lit->light->radius, 0.F);
    DrawList burning;
    lit->draw(burning);
    EXPECT_GT(burning.vertices.size(), cold.vertices.size());
    EXPECT_TRUE(std::ranges::any_of(burning.vertices, [](const DrawVertex &vertex) {
        return vertex.normal == kEmissiveWorldNormal;
    }));
    peer.mounted = true;
    EXPECT_FALSE(peer_torch(peer));
    peer.mounted = false;
    peer.heldItem.clear();
    EXPECT_FALSE(peer_torch(peer));
}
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
