#include "../games/birch_demo/demo_world_play.hpp"
#include "birch/column_runtime.hpp"
#include "birch/content.hpp"
#include "birch/world_play.hpp"
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <thread>

namespace {
using namespace birch;
using namespace birch_demo;
using namespace std::chrono_literals;
constexpr WorldBounds strip{{0,0,0},{128,64,64}};
constexpr CellCoord leftCell{63,12,24}, rightCell{64,12,24}, sentinel{66,11,24};
constexpr Vec3 meters(double x,double y,double z) {
    return {static_cast<float>(x)*kWorldVoxelSize,static_cast<float>(y)*kWorldVoxelSize,
            static_cast<float>(z)*kWorldVoxelSize};
}
ColumnRuntimeConfig config_for_edits(StreamRadii radii, std::size_t slots, std::chrono::milliseconds delay=0ms) {
    auto c = birch_demo::demo_streaming_config(WorldMode::laboratory);
    c.radii = radii;
    c.spawn_visual_radius = 0;
    c.workers = 1;
    c.pending_columns = slots;
    c.worker_delay = delay;
    c.collider_changes = 2;
    return c;
}
template<class Predicate,class Each>
bool until(ColumnRuntime &r, Predicate done, Each tick) {
    const auto stop = std::chrono::steady_clock::now()+20s;
    do {
        if (done()) return true;
        r.pump();
        tick();
        std::this_thread::sleep_for(1ms);
    } while (std::chrono::steady_clock::now()<stop);
    return done();
}
template<class Predicate>
bool until(ColumnRuntime &r, Predicate done) { return until(r,done,[]{}); }
float floor_below(PhysicsWorld &physics,int x) {
    const auto hit=physics.raycast(meters(x+.5,15.0,24.5),meters(0,-6,0));
    return hit ? hit->position.y : -1000.F;
}

TEST(StreamedTerrainEdit, OccupancyIsLiveAndOldSupportingFloorSurvivesPreparation) {
    DemoWorldDefinition d(WorldMode::laboratory);
    PhysicsWorld physics;
    ColumnRuntime r(d,strip,physics,nullptr,config_for_edits({1,1,1},2,15ms));
    r.update_observer(leftCell);
    ASSERT_TRUE(until(r,[&]{return r.ready_around(leftCell);}));
    const auto solid=d.material(sentinel);
    ASSERT_TRUE(d.materials()[solid].solid);
    ASSERT_EQ(r.read_terrain(leftCell).material,0);
    ASSERT_EQ(r.read_terrain(rightCell).material,0);
    const std::array requests{VoxelEdit{leftCell,solid,0},VoxelEdit{rightCell,solid,0}};
    MotorConfig config;
    CharacterMotor actor(physics, config, meters(59.5,12.25,24.5));
    for(int i=0;i<120;++i) actor.fixed_step({},1.F/120.F,r.movement_guard());
    ASSERT_TRUE(actor.grounded());
    const auto floor=12.F*kWorldVoxelSize;
    const auto resting=actor.position().y;
    ASSERT_NEAR(resting,floor,.04F);
    ASSERT_EQ(r.begin_terrain_edit(requests),TerrainEditStatus::preparing);
    // Begin while clear; move the actual character through the current Jolt world
    // before delayed replacement workers are released.
    ASSERT_TRUE(actor.teleport(meters(63.5,12.25,24.5)));
    ASSERT_TRUE(until(r,[&]{return r.terrain_edit_status()==TerrainEditStatus::ready;},
        [&]{ actor.fixed_step({},1.F/120.F,r.movement_guard());
             EXPECT_GE(actor.position().y,resting-.025F); }));
    EXPECT_NEAR(floor_below(physics,63),floor,.003F);
    EXPECT_NEAR(floor_below(physics,64),floor,.003F);
    const auto now=actor.position();
    const std::array occupied{Aabb{{now.x-config.radius,now.y,now.z-config.radius},
        {now.x+config.radius,now.y+config.standing_height,now.z+config.radius}}};
    EXPECT_EQ(r.commit_terrain_edit(occupied),TerrainEditStatus::occupied);
    EXPECT_EQ(r.terrain_revision(),0U);
    EXPECT_EQ(r.read_terrain(leftCell).material,0);
    EXPECT_EQ(r.read_terrain(rightCell).material,0);
    EXPECT_NEAR(floor_below(physics,63),floor,.003F);

    ASSERT_TRUE(actor.teleport(meters(59.5,12.25,24.5)));
    ASSERT_EQ(r.begin_terrain_edit(requests),TerrainEditStatus::preparing);
    ASSERT_TRUE(until(r,[&]{return r.terrain_edit_status()==TerrainEditStatus::ready;},
        [&]{actor.fixed_step({},1.F/120.F,r.movement_guard());
            EXPECT_GE(actor.position().y,resting-.025F);}));
    EXPECT_EQ(r.read_terrain(leftCell).material,0);
    EXPECT_NEAR(floor_below(physics,64),floor,.003F);
    EXPECT_EQ(r.commit_terrain_edit({}),TerrainEditStatus::committed);
    EXPECT_EQ(r.terrain_revision(),1U);
    EXPECT_EQ(r.read_terrain(leftCell).material,solid);
    EXPECT_EQ(r.read_terrain(rightCell).material,solid);
    EXPECT_EQ(r.read_terrain(sentinel).material,solid);
    EXPECT_NEAR(floor_below(physics,63),13.F*kWorldVoxelSize,.003F);
    EXPECT_NEAR(floor_below(physics,64),13.F*kWorldVoxelSize,.003F);
    actor.fixed_step({},1.F/120.F,r.movement_guard());
    EXPECT_GE(actor.position().y,resting-.025F);
}

TEST(StreamedTerrainEdit, UnloadedNeighborRetainsItsProceduralInteriorAcrossEditAndRejoin) {
    DemoWorldDefinition d(WorldMode::laboratory);
    PhysicsWorld physics;
    const auto solid = d.material(sentinel);
    ASSERT_NE(solid,0);
    {
        ColumnRuntime r(d,strip,physics,nullptr,config_for_edits({0,0,0},1,5ms));
        r.update_observer(leftCell);
        ASSERT_TRUE(until(r,[&]{return r.collision_ready({0,0});}));
        EXPECT_EQ(r.read_terrain(rightCell).status,CellStatus::unloaded);
        EXPECT_EQ(r.read_terrain({-1,12,24}).status,CellStatus::outsideWorld);
        const std::array changes{VoxelEdit{leftCell,solid,0},VoxelEdit{rightCell,solid,0}};
        ASSERT_EQ(r.begin_terrain_edit(changes),TerrainEditStatus::preparing);
        ASSERT_TRUE(until(r,[&]{return r.terrain_edit_status()==TerrainEditStatus::ready;}));
        ASSERT_EQ(r.commit_terrain_edit({}),TerrainEditStatus::committed);
        EXPECT_EQ(r.read_terrain(rightCell).status,CellStatus::unloaded);
        EXPECT_FALSE(r.allows_motion(meters(63.5,12.,24.5),meters(64.5,12.,24.5),.1F));
        r.update_observer(rightCell);
        ASSERT_TRUE(until(r,[&]{return r.collision_ready({1,0})&&!r.resident({0,0});}));
        EXPECT_EQ(r.read_terrain(rightCell).material,solid);
        EXPECT_EQ(r.read_terrain(sentinel).material,d.material(sentinel));
        EXPECT_NEAR(floor_below(physics,64),13.F*kWorldVoxelSize,.003F);
        r.update_observer(leftCell);
        ASSERT_TRUE(until(r,[&]{return r.collision_ready({0,0});}));
        EXPECT_EQ(r.read_terrain(leftCell).material,solid);
        const std::array erase{VoxelEdit{leftCell,0,solid}};
        ASSERT_EQ(r.begin_terrain_edit(erase),TerrainEditStatus::preparing);
        r.pump(); // Destroy mount with candidate work issued.
    }
    EXPECT_EQ(physics.section_count(),0U);
    ColumnRuntime fresh(d,strip,physics,nullptr,config_for_edits({0,0,0},1));
    fresh.update_observer(leftCell);
    ASSERT_TRUE(until(fresh,[&]{return fresh.collision_ready({0,0});}));
    EXPECT_EQ(fresh.terrain_revision(),0U);
    EXPECT_EQ(fresh.read_terrain(leftCell).material,0);
    EXPECT_NEAR(floor_below(physics,63),12.F*kWorldVoxelSize,.003F);
}

TEST(StreamedTerrainEdit, DelayedNeighborDependsOnEditedHaloEvenWhenItsOwnCellsNeverChanged) {
    DemoWorldDefinition d(WorldMode::laboratory);
    PhysicsWorld physics;
    // Load only LEFT. Move the observer to RIGHT while retaining LEFT, then pump
    // exactly once. Dispatch runs last, so RIGHT is guaranteed to be in flight
    // with old halo data, even on a slow CI worker. No sleep-based race.
    ColumnRuntime r(d,strip,physics,nullptr,config_for_edits({0,0,1},1,5ms));
    constexpr CellCoord hole{63,11,24};
    r.update_observer(hole);
    ASSERT_TRUE(until(r,[&]{return r.collision_ready({0,0});}));
    r.update_observer(rightCell);
    r.pump();
    ASSERT_EQ(r.read_terrain({64,11,24}).status,CellStatus::unloaded);
    ASSERT_GT(r.stats().pending_jobs,0U);
    const auto old=d.material(hole);
    ASSERT_TRUE(d.materials()[old].solid);
    const std::array erase{VoxelEdit{hole,0,old}};
    ASSERT_EQ(r.begin_terrain_edit(erase),TerrainEditStatus::preparing);
    ASSERT_TRUE(until(r,[&]{return r.terrain_edit_status()==TerrainEditStatus::ready;}));
    EXPECT_GE(r.stats().stale_results,1U);
    ASSERT_EQ(r.commit_terrain_edit({}),TerrainEditStatus::committed);
    r.update_observer(rightCell);
    ASSERT_TRUE(until(r,[&]{return r.collision_ready({1,0});}));
    EXPECT_EQ(r.read_terrain(sentinel).material,d.material(sentinel));
    // The right cell did not change, but its newly exposed west face has to
    // exist physically. A right result built against the old left halo misses.
    const auto face=physics.raycast(meters(63.5,11.5,24.5),meters(1.5,0,0));
    ASSERT_TRUE(face);
    EXPECT_NEAR(face->position.x,64.F*kWorldVoxelSize,.003F);
}

TEST(StreamedTerrainEdit, EmptyColliderCannotBeResurrectedByAnOlderNonemptyCompletion) {
    DemoWorldDefinition d(WorldMode::laboratory);
    PhysicsWorld physics;
    auto config=config_for_edits({0,0,1},2);
    config.collider_changes=1;
    constexpr CellCoord highLeft{63,49,24}, highRight{64,49,24};
    const auto solid=d.material(sentinel);
    bool holdLeft=false, sawFinishedLeft=false, deliveredOld=false;
    std::uint64_t oldTicket{};
    config.admit_worker_result=[&](ChunkRequest req, const BuiltColumn &built) {
        if (req.column != ColumnCoord{0,0}) return true;
        if (holdLeft) {
            EXPECT_NE(req.ticket,0U);
            EXPECT_EQ(built.material_at(highLeft),solid);
            if (oldTicket) EXPECT_EQ(req.ticket,oldTicket);
            oldTicket=req.ticket;
            sawFinishedLeft=true;
            return false;
        }
        if (req.ticket == oldTicket) {
            EXPECT_EQ(built.material_at(highLeft),solid);
            deliveredOld=true;
        }
        return true;
    };
    ColumnRuntime r(d,strip,physics,nullptr,config);
    const auto highHit=[&](int x) { return physics.raycast(meters(x+.5,52,24.5),meters(0,-6,0)); };
    r.update_observer(highRight);
    ASSERT_TRUE(until(r,[&]{return r.collision_ready({1,0});}));
    ASSERT_NEAR(floor_below(physics,66),12.F*kWorldVoxelSize,.003F);
    const std::array place{VoxelEdit{highLeft,solid,0},VoxelEdit{highRight,solid,0}};
    ASSERT_EQ(r.begin_terrain_edit(place),TerrainEditStatus::preparing);
    ASSERT_TRUE(until(r,[&]{return r.terrain_edit_status()==TerrainEditStatus::ready;}));
    EXPECT_FALSE(highHit(64));
    ASSERT_EQ(r.commit_terrain_edit({}),TerrainEditStatus::committed);
    ASSERT_TRUE(highHit(64));
    const auto beforeBodies=physics.section_count();
    // Separate, unchanged terrain section: the real actor stands on the Lab roof
    // (y=35) while the sole airborne cell in right section y=3 is removed.
    MotorConfig mc;
    CharacterMotor actor(physics,mc,meters(69.5,35.25,24.5));
    for(int i=0;i<120;++i) actor.fixed_step({},1.F/120.F,r.movement_guard());
    ASSERT_TRUE(actor.grounded());
    const auto support=actor.position().y;
    ASSERT_NEAR(support,35.F*kWorldVoxelSize,.04F);

    holdLeft=true;
    r.update_observer(highLeft);
    ASSERT_TRUE(until(r,[&]{return sawFinishedLeft;}));
    EXPECT_EQ(r.terrain_revision(),1U);
    ASSERT_EQ(r.read_terrain(highLeft).status,CellStatus::unloaded);
    const std::array erase{VoxelEdit{highLeft,0,solid},VoxelEdit{highRight,0,solid}};
    ASSERT_EQ(r.begin_terrain_edit(erase),TerrainEditStatus::preparing);
    EXPECT_EQ(r.commit_terrain_edit({}),TerrainEditStatus::preparing); // Never a premature success.
    ASSERT_TRUE(until(r,[&]{return r.terrain_edit_status()==TerrainEditStatus::ready;},[&]{
        EXPECT_TRUE(highHit(64));
        actor.fixed_step({},1.F/120.F,r.movement_guard());
        EXPECT_NEAR(actor.position().y,support,.025F);
    }));
    EXPECT_TRUE(highHit(64)); // Ready to publish != committed.
    ASSERT_EQ(r.commit_terrain_edit({}),TerrainEditStatus::committed);
    EXPECT_FALSE(highHit(64));
    EXPECT_EQ(physics.section_count()+1,beforeBodies);
    EXPECT_EQ(r.read_terrain(highRight).material,0);

    EXPECT_EQ(r.terrain_revision(),2U);
    EXPECT_FALSE(deliveredOld);
    const auto stale=r.stats().stale_results;
    holdLeft=false; // Deliver physically built nonempty LEFT after right's empty publication.
    ASSERT_TRUE(until(r,[&]{return r.collision_ready({0,0});},[&]{
        EXPECT_FALSE(highHit(63));
        EXPECT_FALSE(highHit(64));
        actor.fixed_step({},1.F/120.F,r.movement_guard());
        EXPECT_NEAR(actor.position().y,support,.025F);
    }));
    EXPECT_GT(r.stats().stale_results,stale);
    EXPECT_TRUE(deliveredOld);
    EXPECT_EQ(r.read_terrain(highLeft).material,0);
    EXPECT_EQ(r.read_terrain(highRight).material,0);
    EXPECT_TRUE(actor.grounded());
    // A real character can now occupy both formerly blocked locations.
    CharacterMotor walker(physics,mc,meters(63.5,49.2,24.5));
    EXPECT_TRUE(walker.teleport(meters(64.5,49.2,24.5)));
}
TEST(StreamedTerrainEdit, EditReceiptCannotCommitOrCancelAnotherBatchOrMount) {
    DemoWorldDefinition d(WorldMode::laboratory);
    PhysicsWorld physics;
    ColumnRuntime r(d,strip,physics,nullptr,config_for_edits({1,1,1},2));
    r.update_observer(leftCell);
    ASSERT_TRUE(until(r,[&]{return r.ready_around(leftCell);}));
    const auto solid=d.material(sentinel);
    const std::array place{VoxelEdit{leftCell,solid,0}};
    const std::array another{VoxelEdit{rightCell,solid,0}};
    ASSERT_EQ(r.terrain_edit_ticket(),0U);
    EXPECT_EQ(r.terrain_edit_status(0),TerrainEditStatus::stale);
    EXPECT_EQ(r.commit_terrain_edit(0,{}),TerrainEditStatus::stale);

    ASSERT_EQ(r.begin_receipted_terrain_edit(place),TerrainEditStatus::preparing);
    const auto first=r.terrain_edit_ticket();
    ASSERT_NE(first,0U);
    EXPECT_EQ(r.commit_terrain_edit(first,{}),TerrainEditStatus::preparing);
    EXPECT_EQ(r.begin_receipted_terrain_edit(another),TerrainEditStatus::busy);
    EXPECT_EQ(r.terrain_edit_ticket(),first);
    ASSERT_TRUE(until(r,[&]{return r.terrain_edit_status(first)==TerrainEditStatus::ready;}));
    // A tokenless fixed-tick caller has no authority to publish a gameplay edit.
    EXPECT_EQ(r.commit_terrain_edit({}),TerrainEditStatus::stale);
    EXPECT_EQ(r.terrain_edit_status(first),TerrainEditStatus::ready);
    EXPECT_EQ(r.read_terrain(leftCell).material,0);
    EXPECT_EQ(r.terrain_revision(),0U);
    ASSERT_EQ(r.commit_terrain_edit(first,{}),TerrainEditStatus::committed);
    EXPECT_EQ(r.terrain_edit_ticket(),0U);
    EXPECT_EQ(r.terrain_edit_status(first),TerrainEditStatus::committed);

    const auto revision=r.terrain_revision();
    const std::array noOp{VoxelEdit{leftCell,solid,solid}};
    EXPECT_EQ(r.begin_receipted_terrain_edit(noOp),TerrainEditStatus::committed);
    EXPECT_EQ(r.terrain_edit_ticket(),0U);
    EXPECT_EQ(r.terrain_revision(),revision);
    EXPECT_EQ(r.begin_receipted_terrain_edit(place),TerrainEditStatus::stale); // same request, wrong expected material
    EXPECT_EQ(r.terrain_edit_status(first),TerrainEditStatus::committed);

    ASSERT_EQ(r.begin_receipted_terrain_edit(another),TerrainEditStatus::preparing);
    const auto second=r.terrain_edit_ticket();
    ASSERT_NE(second,0U);
    ASSERT_NE(second,first);
    ASSERT_TRUE(until(r,[&]{return r.terrain_edit_status(second)==TerrainEditStatus::ready;}));
    EXPECT_EQ(r.commit_terrain_edit(first,{}),TerrainEditStatus::stale);
    r.cancel_terrain_edit(first);
    EXPECT_EQ(r.terrain_edit_status(second),TerrainEditStatus::ready);
    EXPECT_EQ(r.read_terrain(rightCell).material,0);
    EXPECT_EQ(r.terrain_revision(),revision);

    // A different mount can run this same recipe at the same time. Its current
    // live batch must reject our token, not just compare a local nonce of one.
    PhysicsWorld otherPhysics;
    ColumnRuntime other(d,strip,otherPhysics,nullptr,config_for_edits({0,0,0},1));
    other.update_observer(leftCell);
    ASSERT_TRUE(until(other,[&]{return other.ready_around(leftCell);}));
    ASSERT_EQ(other.begin_receipted_terrain_edit(place),TerrainEditStatus::preparing);
    const auto foreign=other.terrain_edit_ticket();
    ASSERT_NE(foreign,0U);
    EXPECT_NE(foreign,first);
    EXPECT_NE(foreign,second);
    EXPECT_EQ(other.terrain_edit_status(first),TerrainEditStatus::stale);
    EXPECT_EQ(other.commit_terrain_edit(second,{}),TerrainEditStatus::stale);
    other.cancel_terrain_edit(second);
    ASSERT_TRUE(until(other,[&]{return other.terrain_edit_status(foreign)==TerrainEditStatus::ready;}));
    other.cancel_terrain_edit(foreign);
    EXPECT_EQ(other.terrain_edit_status(foreign),TerrainEditStatus::stale);
    EXPECT_EQ(other.terrain_edit_ticket(),0U);
    EXPECT_EQ(other.read_terrain(leftCell).material,0);

    ASSERT_EQ(r.commit_terrain_edit(second,{}),TerrainEditStatus::committed);
    EXPECT_EQ(r.read_terrain(rightCell).material,solid);
    EXPECT_EQ(r.terrain_revision(),revision+1);
    EXPECT_EQ(r.terrain_edit_status(first),TerrainEditStatus::stale);
}
} // namespace
