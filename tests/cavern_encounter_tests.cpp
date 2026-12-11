#include "../games/dangerous_cavern/dungeon_encounters.hpp"
#include "../games/dangerous_cavern/opening_study.hpp"
#include "birch/path.hpp"
#include <gtest/gtest.h>
#include <chrono>
#include <set>
#include <thread>

namespace {
using namespace birch;
using namespace dangerous_cavern;
using Mob=dungeon_rosters::Mob;
using namespace std::chrono_literals;
bool settle(WorldPlay &play) {
    const auto timeout=std::chrono::steady_clock::now()+15s;
    while (!play.ready()&&std::chrono::steady_clock::now()<timeout) {
        play.pump();
        std::this_thread::sleep_for(1ms);
    }
    return play.ready();
}
TEST(CavernEncounters, FivePairedFamiliesAndLightningShadeHavePhysicalHomes) {
    ColumnRuntimeConfig cfg; cfg.column_bytes=48U*1024U*1024U;
    WorldPlay play{WorldDefinition{dungeon::scene()},nullptr,cfg};
    birch_demo::DangerousEncounters shades(play,std::span<const Vec3>{});
    DungeonEncounters encounters(play,shades);
    ASSERT_TRUE(settle(play));
    std::set<Mob> normals,superiors;
    std::set<std::uint32_t> entities;
    const auto world=dungeon::scene();
    for (std::size_t i=0;i<dungeon_rosters::all.size();++i) {
        const auto spec=dungeon_rosters::all[i];
        const auto ids=encounters.guards(i);
        ASSERT_EQ(ids.size(),spec.size());
        EXPECT_FALSE(encounters.cleared(play,i));
        for (std::size_t j=0;j<spec.size();++j) {
            const auto &e=spec[j];
            SCOPED_TRACE(encounters.name(ids[j]));
            EXPECT_TRUE(entities.insert(ids[j].index).second);
            (e.superior?superiors:normals).insert(e.kind);
            EXPECT_EQ(encounters.name(ids[j]).starts_with("Superior "),e.superior);
            const auto axis=[](float v){return static_cast<int>(std::floor(v/kWorldVoxelSize));};
            const CellCoord p{axis(e.feet.x),axis(e.feet.y+.1F),axis(e.feet.z)};
            const int width=e.kind==Mob::giant?2:1,head=e.kind==Mob::giant?9:6;
            for (int dx=-width;dx<=width;++dx) for(int dz=-width;dz<=width;++dz) {
                EXPECT_TRUE(world->materials()[world->material({p.x+dx,p.y-1,p.z+dz})].solid);
                for(int y=0;y<head;++y) EXPECT_EQ(world->material({p.x+dx,p.y+y,p.z+dz}),0U);
            }
        }
    }
    EXPECT_EQ(normals.size(),6U);
    EXPECT_EQ(normals.erase(Mob::prismShade),1U);
    EXPECT_EQ(normals,superiors);
    EXPECT_TRUE(encounters.guards(4).empty());
}
TEST(CavernEncounters, GiantClosesDistanceAndHitsFromThePackedQuarryApproach) {
    ColumnRuntimeConfig cfg; cfg.column_bytes=48U*1024U*1024U;
    WorldPlay play{dungeon::load_pack(birch::path_from_utf8(BIRCH_CAVERN_DUNGEON_TEST_PACK)),nullptr,cfg};
    birch_demo::DangerousEncounters shades(play,std::span<const Vec3>{});
    DungeonEncounters encounters(play,shades);
    const auto subjects=encounters.guards(2);
    const auto body=subjects.front();
    play.teleport(dungeon::at(181,53,158));
    ASSERT_TRUE(settle(play));
    ASSERT_TRUE(play.change_entity_health(subjects.back(),-1000.F));
    const auto start=play.entities().get(body)->position;
    const auto hp=play.health();
    const auto live=[](const WorldPlay&,EntityHandle){return false;};
    for (unsigned i=0;i<1440&&play.health()==hp;++i) {
        play.tick({});
        if (i%12==0) play.pump();
        encounters.step(play,live);
    }
    const auto p=play.entities().get(body)->position;
    EXPECT_GT(length(p-start),3.F)<<p.x<<","<<p.y<<","<<p.z;
    EXPECT_LT(length(p-play.position()),3.F);
    EXPECT_LT(play.health(),hp);
}
TEST(CavernEncounters, TelegraphLeavesTimeToDodgeAndTheGiantResetsOnRetreat) {
    ColumnRuntimeConfig cfg; cfg.column_bytes=48U*1024U*1024U;
    WorldPlay play{dungeon::load_pack(birch::path_from_utf8(BIRCH_CAVERN_DUNGEON_TEST_PACK)),nullptr,cfg};
    birch_demo::DangerousEncounters shades(play,std::span<const Vec3>{});
    DungeonEncounters encounters(play,shades);
    const auto ids=encounters.guards(2);
    const auto body=ids.front();
    play.teleport(dungeon::at(181,53,156));
    ASSERT_TRUE(settle(play));
    ASSERT_TRUE(play.change_entity_health(ids.back(),-1000.F));
    const auto never=[](const WorldPlay&,EntityHandle){return false;};
    auto tick=[&](Vec3 move={}) {
        play.tick({move});
        encounters.step(play,never);
    };
    const auto hp=play.health();
    unsigned steps=0;
    while (!encounters.winding_up(body)&&steps++<1000) tick();
    ASSERT_TRUE(encounters.winding_up(body));
    for (int i=0;i<100;++i) tick({1,0,0});
    ASSERT_GT(play.position().x,dungeon::at(187,53,156).x);
    EXPECT_EQ(play.health(),hp);
    // Leaving the room this far up the lower access landing is a retreat,
    // not an invitation to damage the player through the wall.
    play.teleport(dungeon::at(175,29,187));
    ASSERT_TRUE(settle(play));
    for (int i=0;i<1320;++i) tick();
    const auto p=play.entities().get(body)->position;
    EXPECT_LT(length(p-dungeon_rosters::quarry[0].feet),.25F);
}
class LightningShadeTest : public testing::TestWithParam<bool> {};

TEST_P(LightningShadeTest, GroundStrikeCommitsOnceAndCanBeDodged) {
    const bool dodge=GetParam();
    ColumnRuntimeConfig cfg; cfg.column_bytes=48U*1024U*1024U;
    WorldPlay play{dungeon::load_pack(birch::path_from_utf8(BIRCH_CAVERN_DUNGEON_TEST_PACK)),nullptr,cfg};
    birch_demo::DangerousEncounters shades(play,std::span<const Vec3>{});
    play.enable_sound(31);
    unsigned avoided=0;
    DungeonEncounters encounters(play,shades,[&]{++avoided;});
    play.teleport(dungeon::at(180,82,64));
    ASSERT_TRUE(settle(play));
    EntityHandle caster{};
    for (const auto id:encounters.guards(3)) {
        if (encounters.name(id)=="Lightning Shade") caster=id;
        else ASSERT_TRUE(play.change_entity_health(id,-1000.F));
    }
    ASSERT_TRUE(play.entities().get(caster));
    const auto tick=[&](Vec3 move={}) {
        play.tick({move});
        play.pump();
        encounters.step(play,[](const WorldPlay&,EntityHandle){return false;});
    };
    for (unsigned i=0;i<180&&!encounters.winding_up(caster);++i) tick();
    ASSERT_TRUE(encounters.winding_up(caster));
    unsigned tells=0;
    const auto countTells=[&] {
        while (const auto event=play.sound_facts()->pop())
            if (event->gameCue==encounter_cue_id(EncounterSound::lightning)) {
                EXPECT_LT(length(event->position-play.entities().get(caster)->position),2.F);
                ++tells;
            }
    };
    countTells();
    ASSERT_EQ(tells,1U);
    auto target=play.position();
    const auto hp=play.health();
    ASSERT_TRUE(encounters.cast_light(play,play.position(),0.F));
    for (unsigned i=0;i<150&&encounters.winding_up(caster);++i) {
        const bool keepMoving=dodge&&play.position().x-target.x<2.F;
        EXPECT_FLOAT_EQ(play.health(),hp);
        tick(keepMoving?Vec3{1,0,0}:Vec3{});
    }
    ASSERT_FALSE(encounters.winding_up(caster));
    const auto flash=encounters.cast_light(play,play.position(),0.F);
    ASSERT_TRUE(flash);
    EXPECT_NEAR(target.x,flash->position.x,.02F);
    EXPECT_NEAR(target.z,flash->position.z,.02F);
    EXPECT_GT(flash->color.z,6.F);
    if (dodge) EXPECT_GT(play.position().x-target.x,1.55F);
    for (unsigned i=0;i<25;++i) tick();
    EXPECT_FLOAT_EQ(play.health(),dodge?hp:hp-16.F);
    EXPECT_EQ(avoided,dodge?1U:0U);
    countTells();
    EXPECT_EQ(tells,1U);
}
INSTANTIATE_TEST_SUITE_P(CavernEncounters,LightningShadeTest,testing::Bool());

TEST(CavernBasinTactics, CrabRepositionsWhileGiantTelegraphs) {
    ColumnRuntimeConfig cfg;
    cfg.column_bytes=48U*1024U*1024U;
    WorldPlay play{WorldDefinition{opening::scene(true)},nullptr,cfg,{},opening::bounds};
    birch_demo::DangerousEncounters shades(play,std::span<const Vec3>{});
    DungeonEncounters encounters(play,shades,descent::encounterLayout);
    const auto guards=encounters.guards(2);
    ASSERT_EQ(guards.size(),4U);
    const auto giant=guards.front(), crab=guards.back();
    ASSERT_EQ(encounters.name(crab),"Seam Crab");
    play.teleport(dungeon::at(143,30,105));
    ASSERT_TRUE(settle(play));
    const auto home=play.entities().get(crab)->position;
    for(int i=0;i<62;++i) {
        play.tick({});
        encounters.step(play,[](const WorldPlay&,EntityHandle){return false;});
        EXPECT_TRUE(encounters.winding_up(giant));
        EXPECT_FALSE(encounters.winding_up(crab));
    }
    EXPECT_GT(length(play.entities().get(crab)->position-home),.30F);
}
class CavernBasinCombat : public testing::TestWithParam<bool> {};

TEST_P(CavernBasinCombat, GiantRushPunishesStandingStillButAllowsASidestep) {
    ColumnRuntimeConfig cfg;
    cfg.column_bytes=48U*1024U*1024U;
    WorldPlay play{WorldDefinition{opening::scene(true)},nullptr,cfg,{},opening::bounds};
    birch_demo::DangerousEncounters shades(play,std::span<const Vec3>{});
    DungeonEncounters encounters(play,shades,descent::encounterLayout);
    const auto guards=encounters.guards(2);
    ASSERT_EQ(guards.size(),4U);
    const auto giant=guards.front();
    ASSERT_EQ(encounters.name(giant),"Superior Cave Giant");
    play.teleport(dungeon::at(134,30,105));
    ASSERT_TRUE(settle(play));
    const auto initial=play.entities().get(giant)->position;
    int hits=0;
    play.on_hit_confirmed([&](const EntityRegistry&,const EntityHitConfirmed &e,GameplayRules::Commands&) {
        if (e.actor==giant&&e.target==play.player_handle()&&e.attribute==Attribute::health&&e.appliedDelta<0) ++hits;
    });
    const auto tick=[&](Vec3 move={}) {
        play.tick({move});
        encounters.step(play,[](const WorldPlay&,EntityHandle){return false;});
    };
    for (int i=0;i<540&&!encounters.winding_up(giant);++i) tick();
    ASSERT_TRUE(encounters.winding_up(giant));
    const auto committed=play.entities().get(giant)->position;
    EXPECT_GT(length(committed-initial),.28F);
    const auto start=play.position();
    for (int i=0;i<159;++i) {
        if (encounters.winding_up(giant)) EXPECT_EQ(hits,0);
        tick(GetParam()&&play.position().z-start.z<1.12F?Vec3{0,0,1}:Vec3{});
    }
    EXPECT_GT(length(play.entities().get(giant)->position-committed),.65F);
    if (GetParam()) EXPECT_GT(play.position().z-start.z,.96F);
    EXPECT_EQ(hits,GetParam()?0:1);
}

INSTANTIATE_TEST_SUITE_P(BasinPlay,CavernBasinCombat,testing::Bool());
TEST(CavernDescentEncounters, ThreeScopedFormationsHaveSolidHomes) {
    ColumnRuntimeConfig cfg;
    cfg.column_bytes=48U*1024U*1024U;
    const auto scene=opening::scene(true);
    WorldPlay play{WorldDefinition{scene},nullptr,cfg,{},opening::bounds};
    birch_demo::DangerousEncounters shades(play,std::span<const Vec3>{});
    DungeonEncounters encounters(play,shades,descent::encounterLayout);
    ASSERT_TRUE(settle(play));
    for (std::size_t room=0;room<descent::encounterLayout.size();++room) {
        const auto spec=descent::encounterLayout[room].enemies;
        const auto ids=encounters.guards(room);
        ASSERT_EQ(ids.size(),room+2);
        EXPECT_FALSE(encounters.cleared(play,room));
        for (std::size_t i=0;i<ids.size();++i) {
            SCOPED_TRACE(encounters.name(ids[i]));
            EXPECT_FALSE(encounters.name(ids[i]).empty());
            const auto p=spec[i].feet/kWorldVoxelSize;
            const CellCoord cell{static_cast<int>(p.x),static_cast<int>(p.y+.1F),static_cast<int>(p.z)};
            const auto radius=spec[i].kind==CavernMob::giant?2:1;
            for (int dz=-radius;dz<=radius;++dz) for (int dx=-radius;dx<=radius;++dx) {
                EXPECT_TRUE(scene->materials()[scene->material({cell.x+dx,cell.y-1,cell.z+dz})].solid);
                EXPECT_EQ(scene->material({cell.x+dx,cell.y,cell.z+dz}),0U);
            }
        }
    }
    EXPECT_TRUE(encounters.guards(3).empty());
    EXPECT_FALSE(encounters.cleared(play,3));
}

TEST(CavernDescentEncounters, ThreeRoomsContainAllFourRootedPlantSpeciesAndKeepFoxfire) {
    const auto scene=opening::scene(true);
    std::array<int,4> observed{};
    unsigned foxfire=0;
    for (const auto &plant:scene->residents()) {
        if (plant.name=="Foxfire shelves") ++foxfire;
        for (std::size_t i=0;i<observed.size();++i) {
            const auto &definition=ecology::detail::definitions[i];
            if (plant.name!=definition.name) continue;
            SCOPED_TRACE(plant.name);
            ++observed[i];
            EXPECT_TRUE(plant.plant);
            EXPECT_EQ(plant.model.data(),definition.model.data());
            EXPECT_EQ(scene->material(plant.home),0U);
            auto anchor=plant.home;
            anchor.y+=definition.overhead?1:-1;
            EXPECT_TRUE(scene->materials()[scene->material(anchor)].solid);
            EXPECT_TRUE(std::ranges::all_of(plant.model,[](const SceneBox &part){return part.color.a==1.F;}));
        }
    }
    for (std::size_t i=0;i<observed.size();++i)
        EXPECT_GT(observed[i],0)<<ecology::detail::definitions[i].name;
    EXPECT_GT(foxfire,0U);
}

class SeamCrabAttack : public testing::TestWithParam<bool> {};

TEST_P(SeamCrabAttack, LockedSweepResolvesOnceAndCanBeSidestepped) {
    const bool dodge=GetParam();
    ColumnRuntimeConfig cfg;
    cfg.column_bytes=48U*1024U*1024U;
    WorldPlay play{WorldDefinition{opening::scene(true)},nullptr,cfg,{},opening::bounds};
    birch_demo::DangerousEncounters shades(play,std::span<const Vec3>{});
    play.enable_sound(31);
    unsigned avoided=0;
    DungeonEncounters encounters(play,shades,descent::encounterLayout,[&] {++avoided;});
    const auto crab=encounters.guards(1).front();
    ASSERT_EQ(encounters.name(crab),"Seam Crab");
    play.teleport(dungeon::at(104,51,138));
    ASSERT_TRUE(settle(play));
    for (const auto id:encounters.guards(1))
        if (id!=crab) ASSERT_TRUE(play.change_entity_health(id,-1000.F));
    ASSERT_TRUE(encounters.outside_guard_room(play,crab));
    const auto tick=[&](Vec3 move={}) {
        play.tick({move});
        if (play.time()%12==0) play.pump();
        encounters.step(play,[](const WorldPlay&,EntityHandle){return false;});
    };
    const auto health=play.health();
    for (int i=0;i<160;++i) tick();
    EXPECT_FALSE(encounters.winding_up(crab));
    EXPECT_FLOAT_EQ(play.health(),health);

    const auto start=dungeon::at(102,51,145);
    play.teleport(start);
    ASSERT_TRUE(settle(play));
    ASSERT_FALSE(encounters.outside_guard_room(play,crab));
    for (int i=0;i<120&&!encounters.winding_up(crab);++i) tick();
    ASSERT_TRUE(encounters.winding_up(crab));
    // The loaded pose lifts the real articulated claw well above the shell.
    std::vector<birch_demo::DangerousPart> idle,loaded;
    seam_crab::render(idle,{},0.F,0.F,0.F,0.F,0.F,false);
    seam_crab::render(loaded,{},0.F,1.F,0.F,0.F,0.F,false);
    const auto highest=[](const auto &parts) {
        return std::ranges::max_element(parts,{},[](const auto &part){return part.center.y;})->center.y;
    };
    EXPECT_GT(highest(loaded),highest(idle)+.24F);
    EXPECT_FLOAT_EQ(play.health(),health);
    unsigned tells=0,impacts=0;
    const auto drain=[&] {
        while (const auto event=play.sound_facts()->pop()) {
            if (event->gameCue==encounter_cue_id(EncounterSound::burrower)) ++tells;
            if (event->gameCue==encounter_cue_id(EncounterSound::heavy)) ++impacts;
        }
    };
    drain();
    EXPECT_EQ(tells,1U);
    EXPECT_EQ(impacts,0U);
    for (int i=0;i<110&&encounters.winding_up(crab);++i)
        tick(dodge&&play.position().x-start.x<1.55F?Vec3{1,0,0}:Vec3{});
    for (int i=0;i<30;++i) tick();
    drain();
    EXPECT_EQ(impacts,1U);
    EXPECT_EQ(avoided,dodge?1U:0U);
    EXPECT_FLOAT_EQ(play.health(),dodge?health:health-seam_crab::damage);
}
INSTANTIATE_TEST_SUITE_P(TakeTheHitOrMove,SeamCrabAttack,testing::Bool());

} // namespace
