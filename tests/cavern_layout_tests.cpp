#include "../games/dangerous_cavern/opening_study.hpp"
#include "../games/dangerous_cavern/descent_interactions.hpp"
#include "../games/dangerous_cavern/descent_runtime.hpp"
#include "../games/dangerous_cavern/dungeon_interactions.hpp"
#include "../games/dangerous_cavern/world.hpp"
#include "birch/world_play.hpp"
#include "birch/path.hpp"

#include <gtest/gtest.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <thread>

namespace {
namespace dungeon = dangerous_cavern::dungeon;
using namespace birch;

bool wait_for_spawn(WorldPlay &play) {
    const auto deadline = std::chrono::steady_clock::now()+std::chrono::seconds(12);
    do {
        play.pump();
        if (play.ready()) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    } while (std::chrono::steady_clock::now()<deadline);
    return false;
}

bool walk(WorldPlay &play,Vec3 goal,bool climb=false) {
    Vec3 last=play.position();
    for (int i=0;i<1100;++i) {
        const auto at=play.position();
        const auto delta=Vec3{goal.x-at.x,0.F,goal.z-at.z};
        const auto distance=length(delta);
        if (distance<.23F&&std::abs(goal.y-at.y)<.38F) return true;
        // A visible broken stair can be taken with the normal jump control.
        // Do not use this on gates or ordinary floors.
        const bool jump=climb&&i>0&&i%45==0&&lengthSquared(at-last)<.05F&&play.grounded();
        if(i%45==0) last=at;
        play.tick({normalized(delta)*std::clamp(distance*4.F,.17F,1.F),jump});
        // Let real async terrain promotion catch up to the accelerated ticks.
        if (i%6==0) {
            play.pump();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }
    const auto at=play.position();
    ADD_FAILURE()<<"Stopped at "<<at.x<<","<<at.y<<","<<at.z<<" heading toward "
                 <<goal.x<<","<<goal.y<<","<<goal.z<<" hp "<<play.health()<<" grounded "<<play.grounded()
                 <<" pending "<<play.terrain().stats().pending_jobs;
    for (float y : {.08F, .49F, 1.26F, 1.82F}) {
        const auto a=at+Vec3{0,y,0};
        const auto hit=play.terrain().solid_ray(a,normalized(Vec3{goal.x-at.x,0,goal.z-at.z}),2.F);
        std::cerr<<"ray y "<<a.y<<" status "<<static_cast<int>(hit.status)<<" collision "<<bool(hit.hit);
        if (hit.hit) std::cerr<<" at "<<hit.hit->cell.x<<","<<hit.hit->cell.y<<","<<hit.hit->cell.z;
        std::cerr<<"\n";
    }
    return false;
}
template <std::size_t N>
bool route(WorldPlay &play,const std::array<Vec3,N> &points) {
    return std::ranges::all_of(points,[&](Vec3 p) { return walk(play,p); });
}
bool use(WorldPlay &play,Vec3 target,std::string_view name) {
    const auto aim=target-play.eye();
    const auto hover=play.hover(play.eye(),aim);
    if (!hover||hover->name!=name) {
        ADD_FAILURE()<<"Wanted "<<name<<"; aimed interaction found "
                     <<(hover?hover->name:std::string_view{"nothing"});
        return false;
    }
    play.tick({},aim);
    return true;
}

TEST(CavernLayout, SprintSlideAndJumpInThePackedDungeonEntry) {
    ColumnRuntimeConfig cfg;
    cfg.column_bytes = 48U * 1024U * 1024U;
    WorldPlay play{dungeon::load_pack(birch::path_from_utf8(BIRCH_CAVERN_DUNGEON_TEST_PACK)),
                   nullptr, cfg, {}, dungeon::bounds, dangerous_cavern::groundSlide};
    ASSERT_TRUE(wait_for_spawn(play));
    const float start_y = play.position().y;
    const MotorInput sprint{.direction = {1.F, 0.F, 0.F}, .sprint = true};
    for (int i = 0; i < 45; ++i)
        play.tick(sprint);
    const auto pre = play.position();
    const auto eye = play.eye().y - pre.y;
    play.tick(sprint);
    auto here = play.position();
    const float run = (here.x - pre.x) / kWorldFixedStep;
    ASSERT_GT(run, 9.F);
    auto slide = sprint;
    slide.slide_pressed = true;
    play.tick(slide);
    ASSERT_TRUE(play.sliding());
    EXPECT_GT((play.position().x - here.x) / kWorldFixedStep, run * 1.08F);
    EXPECT_LT(play.eye().y - play.position().y, eye - .55F);
    for (int i = 0; i < 7; ++i)
        play.tick(sprint);
    here = play.position();
    auto jump = sprint;
    jump.jump_pressed = true;
    play.tick(jump);
    ASSERT_FALSE(play.sliding());
    EXPECT_GT((play.position().x - here.x) / kWorldFixedStep, run * .90F);
    for (int i = 0; i < 25; ++i)
        play.tick({});
    EXPECT_GT(play.position().y, start_y + .75F);
    EXPECT_GT(play.eye().y - play.position().y, 1.50F);
}

TEST(CavernLayout, EntirePackedRouteUsesTheRealZiplineAndFourKeyGate) {
    using namespace dangerous_cavern;
    ColumnRuntimeConfig cfg; cfg.column_bytes=48U*1024U*1024U;
    WorldPlay play{dungeon::load_pack(birch::path_from_utf8(BIRCH_CAVERN_DUNGEON_TEST_PACK)),nullptr,cfg};
    birch_demo::DangerousEncounters shades(play,std::span<const Vec3>{});
    DungeonEncounters encounters(play,shades);
    bool exited=false;
    DungeonInteractions interactions(play,encounters,871,[&]{exited=true;});
    ASSERT_TRUE(wait_for_spawn(play));
    const auto claim=[&](std::size_t room) {
        const auto chest=dungeon::rooms[room].chest+Vec3{0,.37F,0};
        if (!use(play,chest,"Key chest")) return false;
        EXPECT_EQ(interactions.keys(),room);
        const auto guards=encounters.guards(room);
        for (auto mob:guards.first(guards.size()-1))
            EXPECT_TRUE(play.change_entity_health(mob,-1000.F));
        play.tick({});
        EXPECT_FALSE(interactions.chest_ready(room));
        EXPECT_TRUE(play.change_entity_health(guards.back(),-1000.F));
        play.tick({});
        EXPECT_TRUE(interactions.chest_ready(room));
        if (!use(play,chest,"Key chest")) return false;
        EXPECT_EQ(interactions.keys(),room+1);
        if (!use(play,chest,"Key chest")) return false;
        EXPECT_EQ(interactions.keys(),room+1);
        return true;
    };
    for (std::size_t i=0;i<3;++i) ASSERT_TRUE(walk(play,dungeon::aqueductRoute[i]));
    ASSERT_TRUE(claim(0));
    ASSERT_TRUE(walk(play,dungeon::aqueductRoute.back()));
    ASSERT_TRUE(use(play,DungeonInteractions::board_position()+Vec3{0,1.45F,0},"Zipline grip"));
    ASSERT_TRUE(play.mounted_on());
    for (int i=0;i<1600&&play.mounted_on();++i) {
        interactions.step(); play.tick({}); play.pump();
        if (i%4==0) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    ASSERT_FALSE(play.mounted_on()) << "Zipline stopped at " << play.position().x << "," << play.position().y << "," << play.position().z;
    ASSERT_LT(length(play.position()-dungeon::ziplineEnd),.25F);

    ASSERT_TRUE(walk(play,dungeon::cisternRoute[0]));
    ASSERT_TRUE(walk(play,dungeon::cisternRoute[1]));
    ASSERT_TRUE(claim(1));
    ASSERT_TRUE(walk(play,dungeon::at(158,29,173)));
    const auto wheel=dungeon::spillwayControl+Vec3{0,1.09F,0};
    ASSERT_TRUE(use(play,wheel,"Sluice wheel"));
    EXPECT_FALSE(interactions.spillway_open());
    for (int i=0;i<900&&!interactions.spillway_open();++i) {
        interactions.step(); play.tick({}); play.pump();
        if (i%4==0) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    ASSERT_TRUE(interactions.spillway_open());
    EXPECT_FLOAT_EQ(interactions.drain_phase(),1.F);
    ASSERT_TRUE(walk(play,dungeon::cisternRoute.back()));
    for (const auto point:dungeon::quarryRoute) ASSERT_TRUE(walk(play,point,true));
    ASSERT_TRUE(claim(2));
    for (std::size_t i=0;i+1<dungeon::upperRoute.size();++i) ASSERT_TRUE(walk(play,dungeon::upperRoute[i],true));
    const auto seal=(dungeon::portalDoor.min+dungeon::portalDoor.max)*.5F-Vec3{.23F,0,0};
    ASSERT_TRUE(walk(play,dungeon::upperRoute.back()));
    ASSERT_TRUE(use(play,seal,"Portal seal"));
    for (int i=0;i<100;++i) play.tick({{1,0,0}});
    EXPECT_LT(play.position().x,dungeon::portalDoor.min.x);
    ASSERT_TRUE(walk(play,dungeon::at(211,82,50)));
    ASSERT_TRUE(claim(3));
    ASSERT_TRUE(walk(play,dungeon::upperRoute.back()));
    ASSERT_TRUE(use(play,seal,"Portal seal"));
    for (int i=0;i<350&&!interactions.portal_open();++i) {
        play.tick({}); play.pump();
        if (i%4==0) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    ASSERT_TRUE(interactions.portal_open());
    ASSERT_TRUE(walk(play,dungeon::portalThreshold));
    EXPECT_TRUE(encounters.guards(4).empty());
    ASSERT_TRUE(walk(play,dungeon::at(236,82,61)));
    ASSERT_TRUE(use(play,dungeon::liftStart+Vec3{0,1.13F,.34F},"Exit lift"));
    ASSERT_TRUE(play.mounted_on());
    for (int i=0;i<1000&&!exited;++i) {
        interactions.step(); play.tick({}); play.pump();
    }
    EXPECT_TRUE(exited);
    EXPECT_GT(play.position().y,dungeon::portalThreshold.y+8.F);

}

TEST(CavernLayout, FallSpansTheCentralShaftAndTheLastRoomIsEmpty) {
    const auto source=dungeon::scene();
    EXPECT_TRUE(source->materials()[source->material({118,13,122})].solid);
    EXPECT_TRUE(source->materials()[source->material({118,20,122})].liquid);
    for (int y=23;y<113;++y)
        EXPECT_EQ(source->material({118,y,122}),0) << "Waterfall obstructed at " << y;
    EXPECT_GT(dungeon::ziplineStart.y-dungeon::ziplineEnd.y,19.F);
    constexpr dungeon::terrain::Box portal{222,81,47,247,108,72};
    for (const auto &r:source->residents())
        EXPECT_FALSE(portal.covers(
            static_cast<int>(r.home.x),static_cast<int>(r.home.z))&&r.home.y>=81&&r.home.y<108);
    EXPECT_TRUE(source->item_placements().empty());
    EXPECT_TRUE(source->npcs().empty());
}

TEST(CavernOpeningStudy, RealMotorWalksTheDropFromPassageToMushroomBank) {
    namespace opening=dangerous_cavern::opening;
    ColumnRuntimeConfig cfg; cfg.column_bytes=48U*1024U*1024U;
    WorldPlay play{WorldDefinition{opening::scene()},nullptr,cfg,{},opening::bounds};
    ASSERT_TRUE(wait_for_spawn(play));
    const auto entry=play.position();
    ASSERT_TRUE(route(play,opening::route));
    EXPECT_GT(entry.y-play.position().y,13.F);
    EXPECT_TRUE(play.grounded());
}

TEST(CavernOpeningStudy, PoolHasRealRockBanksAndTheApprovedMushroom) {
    namespace opening=dangerous_cavern::opening;
    const auto source=opening::scene();
    unsigned wet=0, edge=0;
    for (int x=66;x<141;++x) for (int z=79;z<128;++z) {
        if (!source->materials()[source->material({x,28,z})].liquid) continue;
        ++wet;
        EXPECT_FALSE(source->materials()[source->material({x,29,z})].liquid);
        for(const CellCoord d:std::array<CellCoord,4>{{{1,0,0},{-1,0,0},{0,0,1},{0,0,-1}}}) {
            const auto m=source->materials()[source->material({x+d.x,28,z+d.z})];
            if (!m.liquid) {++edge; EXPECT_TRUE(m.solid)<<"no bank at "<<x<<","<<z;}
        }
    }
    EXPECT_GT(wet,550U);
    EXPECT_GT(edge,90U);
    EXPECT_GT(source->residents().size(),35U);
    for (const auto &r:source->residents()) {
        EXPECT_TRUE(r.plant);
        EXPECT_EQ(r.model.data(),opening::mushroomShape.data());
    }
}


TEST(CavernOpeningStudy, StandardFlowFallsOverBothLedgesAndReachesRealPool) {
    namespace opening=dangerous_cavern::opening;
    ColumnRuntimeConfig cfg; cfg.column_bytes=48U*1024U*1024U;
    WorldPlay play{WorldDefinition{opening::scene()},nullptr,cfg,{},opening::bounds};
    ASSERT_TRUE(wait_for_spawn(play));
    const auto water=play.definition().liquid_source();
    ASSERT_TRUE(water);
    EXPECT_EQ(play.terrain().resident_material(opening::inlet),water->material);
    EXPECT_NE(play.terrain().resident_material(opening::poolMouth),water->material);
    for (unsigned i=0;i<1600&&play.terrain().stats().liquid_frontier;++i) play.tick({});
    const auto stats=play.terrain().stats();
    EXPECT_EQ(stats.liquid_frontier,0U);
    EXPECT_GT(stats.liquid_cells,160U);
    EXPECT_LT(stats.liquid_cells,1000U);
    EXPECT_TRUE(stats.liquid_reached_receiver);
    for (const auto probe:std::array{CellCoord{107,78,83},opening::firstLanding,
                                    CellCoord{102,58,88},opening::secondLanding,opening::poolMouth})
        EXPECT_EQ(play.terrain().resident_material(probe),water->material)
            << "wet probe " << probe.x << "," << probe.y << "," << probe.z;
    EXPECT_GT(play.terrain().liquid_depth(opening::foamCentre+Vec3{0,.06F,0}),0.F);
    EXPECT_FLOAT_EQ(play.terrain().liquid_depth(opening::bank+Vec3{0,.06F,0}),0.F);
    std::vector<DrawVertex> surface, a, b;
    play.terrain().append_liquid_vertices(surface);
    play.terrain().append_liquid_flecks(a,2.0);
    play.terrain().append_liquid_flecks(b,2.25);
    EXPECT_FALSE(surface.empty());
    ASSERT_FALSE(a.empty());
    ASSERT_EQ(a.size(),b.size());
    EXPECT_NE(a.front().position,b.front().position);
}


TEST(CavernDescent, RealMotorWalksThreeRoomsAndOnlyThreeKeysOpenBossSeal) {
    using namespace dangerous_cavern;
    ColumnRuntimeConfig cfg; cfg.column_bytes=48U*1024U*1024U;
    WorldPlay play{WorldDefinition{opening::scene(true)},nullptr,cfg,{},opening::bounds};
    birch_demo::DangerousEncounters shades(play,std::span<const Vec3>{});
    DungeonEncounters encounters(play,shades,descent::encounterLayout);
    descent::DescentInteractions interactions(play,encounters,871,[]{});
    ASSERT_TRUE(wait_for_spawn(play));
    interactions.step();
    const auto claim=[&](std::size_t i) {
        const auto chest=descent::rooms[i].chest+Vec3{0,.42F,0};
        if(!use(play,chest,"Key chest")) return false;
        EXPECT_EQ(interactions.keys(),i);
        const auto guards=encounters.guards(i);
        if(guards.empty()) return false;
        for(auto guard:guards) if(!play.change_entity_health(guard,-1000.F)) return false;
        play.tick({});
        if(!use(play,chest,"Key chest")) return false;
        EXPECT_EQ(interactions.keys(),i+1);
        if(!use(play,chest,"Key chest")) return false;
        EXPECT_EQ(interactions.keys(),i+1);
        return true;
    };
    ASSERT_TRUE(route(play,std::array{dungeon::at(36,73,88),dungeon::at(49,73,93),opening::overlook}));
    constexpr auto r=descent::routes;
    for(std::size_t n=0;n<=7;++n) {
        ASSERT_TRUE(walk(play,r[n])) << "node " << n;
        if(n==0) ASSERT_TRUE(claim(0));
        if(n==7) ASSERT_TRUE(claim(1));
    }
    for(std::size_t n=8;n<=11;++n) ASSERT_TRUE(walk(play,r[n])) << "node " << n;
    ASSERT_TRUE(walk(play,dungeon::at(151,30,106)));
    ASSERT_TRUE(claim(2));
    ASSERT_TRUE(walk(play,dungeon::at(141,30,101)));
    ASSERT_TRUE(walk(play,dungeon::at(138,30,99)));
    // Keep using the motor and ordinary F action, not teleport or a direct
    // call to the puzzle callback. The water path must change on both turns.
    for(bool expected:{true,false,true}) {
        ASSERT_TRUE(use(play,descent::wheel+Vec3{0,1.08F,0},"Sluice wheel"));
        for(int n=0;n<1550;++n) { interactions.step();play.tick({}); }
        EXPECT_EQ(interactions.water_open(),expected);
        EXPECT_EQ(play.terrain().stats().liquid_reached_receiver,expected);
    }
    ASSERT_TRUE(walk(play,r[11]));
    for(std::size_t n=12;n<=17;++n) ASSERT_TRUE(walk(play,r[n])) << "node " << n;
    EXPECT_FALSE(interactions.gate_open());
    const auto wall=play.terrain().solid_ray(play.eye(),{1,0,0},2.F);
    EXPECT_TRUE(wall.hit);
    ASSERT_TRUE(use(play,descent::seal+Vec3{.19F,1.20F,0},"Boss seal"));
    for(int n=0;n<500&&!interactions.gate_open();++n) {
        interactions.step();play.tick({});play.pump();
        if(n%4==0) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    ASSERT_TRUE(interactions.gate_open());
    ASSERT_TRUE(walk(play,r[18]));
    ASSERT_TRUE(walk(play,r[19]));
    EXPECT_TRUE(encounters.guards(3).empty());
}


TEST(CavernDescent, EcologicalHabitatHasEveryNewPlantAndAClosedSeal) {
    using namespace dangerous_cavern;
    const auto scene=opening::scene(true);
    const auto di=scene->residents();
    for(const auto name:{"Veil fern","Dripvine","Slate rosette","Silt rootbrush","Foxfire shelves"}) {
        EXPECT_TRUE(std::ranges::any_of(di,[&](const auto &r){return r.name==name&&r.plant;}))<<name;
    }
    for(const auto cell:descent::waterGate)
        EXPECT_EQ(scene->liquid_space(cell),LiquidSpace::flowable);
    EXPECT_TRUE(scene->materials()[scene->material({164,25,67})].solid);
    EXPECT_EQ(scene->material({170,25,67}),0);
}

TEST(CavernDescent, PlayerCanBoardAndFinishTheOptionalZipline) {
    using namespace dangerous_cavern;
    ColumnRuntimeConfig cfg; cfg.column_bytes=48U*1024U*1024U;
    WorldPlay play{WorldDefinition{opening::scene(true)},nullptr,cfg,{},opening::bounds};
    birch_demo::DangerousEncounters shades(play,std::span<const Vec3>{});
    DungeonEncounters encounters(play,shades,descent::encounterLayout);
    descent::DescentInteractions interactions(play,encounters,871,[]{});
    ASSERT_TRUE(wait_for_spawn(play));
    ASSERT_TRUE(route(play,std::array{dungeon::at(36,73,88),dungeon::at(49,73,93),opening::overlook,
        dungeon::at(65,73,108),dungeon::at(72,69,121),dungeon::at(87,62,130),dungeon::at(106,51,138)}));
    ASSERT_TRUE(walk(play,dungeon::at(111,51,144)));
    ASSERT_TRUE(use(play,descent::zipStart+Vec3{0,1.62F,0},"Zipline grip"));
    ASSERT_TRUE(play.mounted_on());
    for (int i=0;i<1280&&play.mounted_on();++i) {
        interactions.step();play.tick({});play.pump();
        if(i%4==0) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    EXPECT_FALSE(play.mounted_on());
    EXPECT_LT(length(play.position()-descent::zipLand),.3F);
}

TEST(CavernDescent, ActorInteractionReservesTheAuthoredZiplineAndReleasesMissingRider) {
    using namespace dangerous_cavern;
    ColumnRuntimeConfig cfg;
    cfg.column_bytes = 48U * 1024U * 1024U;
    WorldPlay play{WorldDefinition{opening::scene(true)}, nullptr, cfg, {}, opening::bounds};
    birch_demo::DangerousEncounters shades(play, std::span<const Vec3>{});
    std::vector<EntityHandle> players;
    descent::DescentRuntime runtime(play, shades, 871, {},
        [&] { return std::span<const EntityHandle>{players}; });
    const auto approach = dungeon::at(111,51,144);
    play.teleport(approach);
    ASSERT_TRUE(wait_for_spawn(play));
    const auto first = play.spawn_mortal_entity(approach, {0.F,100.F,100.F});
    const auto partner = play.spawn_mortal_entity(approach, {0.F,100.F,100.F});
    ASSERT_TRUE(first && partner);
    players = {*first, *partner};
    const auto grip = descent::zipStart + Vec3{0,1.62F,0};
    const auto aim = grip - play.actor_eye(*first).value();
    EXPECT_FALSE(play.interact(*first, -1.F * aim));
    ASSERT_TRUE(play.interact(*first, aim));
    ASSERT_TRUE(play.interact(*partner, aim));
    play.tick({});
    const auto trolley = play.mounted_on(*first);
    ASSERT_TRUE(trolley);
    EXPECT_FALSE(play.mounted_on(*partner));
    EXPECT_FALSE(play.mounted_on());
    EXPECT_FALSE(play.interact(*first, aim));
    runtime.pre_tick();
    EXPECT_GT(length(runtime.interactions().trolley_position() - descent::zipBoard), 0.F);
    ASSERT_TRUE(play.despawn_game_actor(*first));
    players = {*partner};
    runtime.pre_tick();
    EXPECT_EQ(runtime.interactions().trolley_position(), descent::zipBoard);
    EXPECT_FALSE(play.interact(*first, aim));
    ASSERT_TRUE(play.interact(*partner, aim));
    play.tick({});
    EXPECT_EQ(play.mounted_on(*partner), trolley);
}

TEST(CavernDescent, DefeatedActorCanRespawnAtTheSameAuthoredEntry) {
    using namespace dangerous_cavern;
    ColumnRuntimeConfig cfg;
    cfg.column_bytes = 48U * 1024U * 1024U;
    WorldPlay play{WorldDefinition{opening::scene(true)}, nullptr, cfg, {}, opening::bounds};
    ASSERT_TRUE(wait_for_spawn(play));
    const auto spawn = play.definition().spawn();
    const auto actor = play.spawn_mortal_entity(spawn, {0.F,100.F,100.F});
    ASSERT_TRUE(actor);
    EXPECT_FALSE(play.respawn_actor(*actor, spawn));
    ASSERT_TRUE(play.change_entity_health(*actor, -100.F));
    play.tick({});
    ASSERT_TRUE(play.entity_dead(*actor));
    EXPECT_FALSE(play.respawn_actor(*actor, {-1.F,-1.F,-1.F}));
    EXPECT_TRUE(play.entity_dead(*actor));
    EXPECT_TRUE(play.respawn_actor(*actor, spawn));
    EXPECT_FALSE(play.entity_dead(*actor));
    EXPECT_FLOAT_EQ(play.entity_health(*actor).value_or(0.F), 100.F);
    EXPECT_EQ(play.entities().get(*actor)->position, spawn);
    EXPECT_FALSE(play.respawn_actor(*actor, spawn));
}

} // namespace
