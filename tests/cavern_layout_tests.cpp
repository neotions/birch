#include "../games/dangerous_cavern/dungeon_interactions.hpp"
#include "birch/world_play.hpp"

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

bool walk(WorldPlay &play,Vec3 goal) {
    for (int i=0;i<1100;++i) {
        const auto at=play.position();
        const auto delta=Vec3{goal.x-at.x,0.F,goal.z-at.z};
        const auto distance=length(delta);
        if (distance<.23F&&std::abs(goal.y-at.y)<.38F) return true;
        play.tick({normalized(delta)*std::clamp(distance*4.F,.17F,1.F)});
        // Let real async terrain promotion catch up to the accelerated ticks.
        if (i%6==0) {
            play.pump();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }
    const auto at=play.position();
    ADD_FAILURE()<<"Stopped at "<<at.x<<","<<at.y<<","<<at.z<<" heading toward "
                 <<goal.x<<","<<goal.y<<","<<goal.z;
    return false;
}
template <std::size_t N>
bool route(WorldPlay &play,const std::array<Vec3,N> &points) {
    return std::ranges::all_of(points,[&](Vec3 p) { return walk(play,p); });
}
bool zipline(WorldPlay &play) {
    const auto board=dungeon::ziplineStart+Vec3{0.F,.27F,0.F};
    const auto land=dungeon::ziplineEnd+Vec3{0.F,.15F,0.F};
    const auto trolley=play.spawn_passive_entity(board);
    if (!trolley||!play.try_mount(*trolley,board)) return false;
    const auto step=6.9F*kWorldFixedStep;
    const auto steps=static_cast<int>(std::ceil(length(land-board)/step));
    for (int i=1;i<=steps;++i) {
        play.tick({});
        play.pump();
        const float t=static_cast<float>(i)/static_cast<float>(steps);
        if (!play.try_step_mount(*trolley,board+(land-board)*t)) return false;
        if (i%6==0) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return play.try_dismount(*trolley,dungeon::ziplineEnd+Vec3{0.F,.06F,0.F});
}
constexpr std::array outbound{
    dungeon::at(25,68,85),dungeon::at(41,61,88),dungeon::at(61,61,85),
    dungeon::at(75,62,85),dungeon::ziplineStart
};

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

TEST(CavernLayout, PhysicalPuzzleAndMainRouteLeadToFourKeyDoorAndEmptyChamber) {
    using namespace dangerous_cavern;
    WorldPlay play{WorldDefinition{dungeon::scene()}};
    birch_demo::DangerousEncounters combat(play,std::span<const Vec3>{});
    DungeonEncounters encounters(play,combat);
    DungeonInteractions interactions(play,encounters,871,[]{});
    ASSERT_TRUE(wait_for_spawn(play));
    ASSERT_TRUE(route(play,outbound));
    const auto winch=dungeon::winchHandle;
    const auto jam=dungeon::pulleyHandle;
    const auto grip=dungeon::ziplineStart+Vec3{0.F,1.72F,0.F};
    ASSERT_TRUE(walk(play,dungeon::at(82,62,85)));
    const auto hint = [&](Vec3 target) {
        const auto aim = play.hover(play.eye(), target-play.eye());
        return aim ? aim->detail : std::string{};
    };
    EXPECT_EQ(hint(grip), "Free the jammed pulley");
    ASSERT_TRUE(use(play,winch,"Winch"));
    EXPECT_FALSE(interactions.tensioned());
    EXPECT_EQ(hint(jam), "F to pull the wedge");
    ASSERT_TRUE(use(play,jam,"Jammed pulley"));
    EXPECT_EQ(hint(jam), "Pulley freed");
    EXPECT_EQ(hint(winch), "F to tension");
    EXPECT_EQ(hint(grip), "Tension the winch");
    ASSERT_TRUE(use(play,winch,"Winch"));
    ASSERT_TRUE(interactions.tensioned());
    ASSERT_TRUE(walk(play,dungeon::at(76,62,85)));
    const auto board = dungeon::ziplineStart+Vec3{0.F,.27F,0.F};
    ASSERT_GT(lengthSquared(play.position()-board), 2.5F);
    EXPECT_EQ(hint(grip), "F to ride");
    ASSERT_TRUE(use(play,grip,"Zipline grip"));
    ASSERT_TRUE(play.mounted_on());
    for (int i=0;i<850&&play.mounted_on();++i) {
        play.pump();
        play.tick({});
        interactions.step();
        if (i%6==0) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    ASSERT_FALSE(play.mounted_on());
    ASSERT_LT(length(play.position()-dungeon::ziplineEnd),.25F);
    ASSERT_TRUE(route(play,std::array{
        dungeon::at(151,56,85),dungeon::at(160,55,89),dungeon::at(174,52,100),
        dungeon::at(175,54,110),dungeon::at(191,59,117),dungeon::at(205,64,111),
        dungeon::at(210,66,97),dungeon::at(204,69,86),dungeon::at(196,70,76),
        dungeon::at(210,70,75),dungeon::at(222,64,82),dungeon::at(228,59,94),
        dungeon::at(235,54,110),dungeon::at(252,54,119),dungeon::at(262,56,116),
        dungeon::at(268,61,109),dungeon::at(272,64,103)
    }));
    for (int i=0;i<120;++i) play.tick({{1.F,0.F,0.F}});
    EXPECT_LT(play.position().x,dungeon::portalDoor.min.x);
    const auto seal=(dungeon::portalDoor.min+dungeon::portalDoor.max)*.5F-Vec3{.23F,0.F,0.F};
    ASSERT_TRUE(use(play,seal,"Portal seal"));
    EXPECT_EQ(interactions.keys(),0U);
    for (const auto &edit:dungeon::portal_edits()) {
        ASSERT_TRUE(edit.expected);
        EXPECT_TRUE(play.definition().materials()[*edit.expected].solid);
        EXPECT_EQ(play.definition().material(edit.cell),*edit.expected);
    }

    // Relocate only for reward assertions. The walk, climb, and mount above
    // are real physics; here each guard is defeated through its own entity.
    constexpr std::array chestViewingPoints{
        dungeon::at(58,61,91),dungeon::at(148,56,95),
        dungeon::at(204,70,75),dungeon::at(255,54,125)
    };
    for (std::size_t room=0;room<dungeon::rooms.size();++room) {
        SCOPED_TRACE(room);
        play.teleport(chestViewingPoints[room]);
        ASSERT_TRUE(wait_for_spawn(play));
        const auto chest=dungeon::rooms[room].chest+Vec3{0.F,.37F,0.F};
        ASSERT_TRUE(use(play,chest,"Key chest"));
        EXPECT_EQ(interactions.keys(),room);
        EXPECT_FALSE(interactions.chest_ready(room));
        const auto guards=encounters.guards(room);
        ASSERT_FALSE(guards.empty());
        for (auto mob:guards.first(guards.size()-1))
            ASSERT_TRUE(play.change_entity_health(mob,-1000.F));
        play.tick({});
        EXPECT_FALSE(interactions.chest_ready(room));
        ASSERT_TRUE(play.change_entity_health(guards.back(),-1000.F));
        play.tick({});
        EXPECT_TRUE(interactions.chest_ready(room));
        ASSERT_TRUE(use(play,chest,"Key chest"));
        EXPECT_FALSE(interactions.chest_ready(room));
        EXPECT_EQ(interactions.keys(),room+1);
        ASSERT_TRUE(use(play,chest,"Key chest"));
        EXPECT_EQ(interactions.keys(),room+1);
    }
    play.teleport(dungeon::at(272,64,103));
    ASSERT_TRUE(wait_for_spawn(play));
    ASSERT_TRUE(use(play,seal,"Portal seal"));
    ASSERT_TRUE(walk(play,dungeon::portalThreshold));
    EXPECT_GT(play.position().x,dungeon::roomFive.min.x);
    EXPECT_TRUE(encounters.guards(4).empty());
}

TEST(CavernLayout, ServiceStairReturnsFromTheFarSideWithoutAReset) {
    WorldPlay play{WorldDefinition{dungeon::scene()}};
    ASSERT_TRUE(wait_for_spawn(play));
    ASSERT_TRUE(route(play,outbound));
    ASSERT_TRUE(zipline(play));
    ASSERT_TRUE(route(play,dungeon::serviceReturn));
    ASSERT_TRUE(route(play,std::array{
        dungeon::at(75,62,85),dungeon::at(61,61,85),dungeon::at(41,61,88),
        dungeon::at(25,68,85),dungeon::exit
    }));
}

TEST(CavernLayout, WaterHasSupportedShorelinesAndTheLastRoomHasNoResidents) {
    const auto source=dungeon::scene();
    constexpr std::array<CellCoord,4> directions{{{1,0,0},{-1,0,0},{0,0,1},{0,0,-1}}};
    unsigned shoreEdges=0U;
    for (std::int64_t x=0;x<dungeon::bounds.max.x;++x)
        for (std::int64_t z=0;z<dungeon::bounds.max.z;++z) {
            const auto depth=source->pond_depth(x,z);
            if (!depth) continue;
            const auto bed=source->ground_height(x,z);
            const auto top=bed+depth-1;
            EXPECT_TRUE(source->materials()[source->material({x,bed-1,z})].solid);
            EXPECT_TRUE(source->materials()[source->material({x,top,z})].liquid);
            for (const auto d:directions) {
                const auto id=source->material({x+d.x,top,z+d.z});
                const auto &neighbor=source->materials()[id];
                if (neighbor.liquid) continue;
                ++shoreEdges;
                EXPECT_TRUE(neighbor.solid)<<"Uncontained water at "<<x<<","<<top<<","<<z;
            }
        }
    EXPECT_GT(shoreEdges,100U);
    ASSERT_GT(source->residents().size(),100U);
    for (const auto &r:source->residents())
        EXPECT_LT(r.home.x,274);
    EXPECT_TRUE(source->item_placements().empty());
    EXPECT_TRUE(source->npcs().empty());
}
} // namespace
