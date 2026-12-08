#include "../games/birch_demo/demo_world_play.hpp"
#include "birch/world_play.hpp"
#include "birch/terrain_tool.hpp"

#include <gtest/gtest.h>
#include <chrono>
#include <thread>

namespace {
using namespace birch;
using namespace birch_demo;
using namespace std::chrono_literals;

Vec3 world(float x, float y, float z) {
    return {x*kWorldVoxelSize,y*kWorldVoxelSize,z*kWorldVoxelSize};
}
bool await_player(WorldPlay &play) {
    const auto limit=std::chrono::steady_clock::now()+12s;
    while (!play.ready() && std::chrono::steady_clock::now()<limit) {
        play.pump();
        std::this_thread::sleep_for(1ms);
    }
    return play.ready();
}
TerrainToolStatus settle(WorldPlay &play) {
    const auto limit=std::chrono::steady_clock::now()+12s;
    while (std::chrono::steady_clock::now()<limit) {
        play.pump();
        play.tick({});
        const auto state=play.equipped_terrain_tool();
        if (!state) return TerrainToolStatus::failed;
        if (state->status!=TerrainToolStatus::preparing && state->status!=TerrainToolStatus::busy)
            return state->status;
        std::this_thread::sleep_for(1ms);
    }
    return TerrainToolStatus::preparing;
}
} // namespace

TEST(LaboratoryShovel, LiveJoltEditsCarryRealMaterialAndRefuseAPlayerInTheDestination) {
    using namespace birch;
    PlayerContent content;
    PlayerItem shovel{"shovel","Shovel"};
    shovel.terrainTool.emplace(TerrainToolDefinition{20, 3.5F, {"world:earth"}});
    content.items.push_back(std::move(shovel));
    auto config=birch_demo::demo_streaming_config(WorldMode::laboratory);
    config.worker_delay=std::chrono::milliseconds(10);
    DemoWorldPlay play(WorldMode::laboratory,nullptr,config,std::move(content));
    ASSERT_TRUE(await_player(play));

    const auto spawns=play.definition().item_placements();
    const auto pickup=std::ranges::find(spawns,"shovel",&SceneItemPlacement::itemId);
    ASSERT_NE(pickup,spawns.end());
    play.teleport(world(68.5F, 12.1F, 38.5F));
    ASSERT_NO_THROW(ASSERT_TRUE(await_player(play))) << "shovel approach";
    play.pump();
    const auto ray=pickup->position+Vec3{0,.12F,0}-play.eye();
    const auto target=play.hover(play.eye(),ray);
    ASSERT_TRUE(target && target->entity);
    EXPECT_EQ(target->name,"Shovel");
    play.tick({},ray);
    const auto equipped=play.equipped_terrain_tool();
    ASSERT_TRUE(equipped);
    EXPECT_EQ(equipped->item,*target->entity);
    EXPECT_TRUE(play.entities().alive(equipped->item));
    EXPECT_EQ(equipped->durability,20U);

    constexpr CellCoord source{63,12,33}, dest{64,12,36}, sentinel{66,12,33};
    const auto earth=play.definition().materials().find("world:earth");
    ASSERT_TRUE(earth);
    const auto lookout=world(64.5F,12.1F,39.5F);
    play.teleport(lookout);
    ASSERT_NO_THROW(ASSERT_TRUE(await_player(play))) << "unobstructed shovel lookout";
    ASSERT_EQ(play.terrain().read_terrain(source).material,*earth);
    ASSERT_EQ(play.terrain().read_terrain(dest).material,0);
    ASSERT_EQ(play.terrain().read_terrain(sentinel).material,*earth);

    const auto lift=world(63.5F,12.8F,33.5F)-play.eye();
    play.tick({},{},{},TerrainToolRequest{equipped->item,TerrainToolAction::lift,lift});
    ASSERT_EQ(play.equipped_terrain_tool()->status,TerrainToolStatus::preparing);
    ASSERT_EQ(play.equipped_terrain_tool()->durability,20U);
    ASSERT_EQ(settle(play),TerrainToolStatus::committed);
    ASSERT_EQ(play.terrain().read_terrain(source).material,0);
    ASSERT_EQ(play.equipped_terrain_tool()->carried,*earth);
    ASSERT_EQ(play.equipped_terrain_tool()->durability,19U);

    const auto place=world(64.5F,11.99F,36.5F)-play.eye();
    play.tick({},{},{},TerrainToolRequest{equipped->item,TerrainToolAction::place,place});
    ASSERT_EQ(play.equipped_terrain_tool()->status,TerrainToolStatus::preparing);
    // Enter the destination after the stage call; do not publish a collider
    // around the actor, and do not destroy the payload when it is still held.
    // This center has room for the actual motor, clear of the soil tray edge.
    // Do not pump worker results until the live actor walks into the box.
    // This uses the old Jolt floor, with no exact-teleport assumption beside
    // the tray's solid lateral faces.
    for (int tick = 0; tick < 120 && play.position().z > 36.5F*kWorldVoxelSize; ++tick)
        play.tick({{0,0,-1}});
    EXPECT_NEAR(play.position().z, 36.5F*kWorldVoxelSize, .13F);
    ASSERT_EQ(settle(play),TerrainToolStatus::occupied);
    EXPECT_EQ(play.terrain().read_terrain(dest).material,0);
    EXPECT_EQ(play.equipped_terrain_tool()->carried,*earth);
    EXPECT_EQ(play.equipped_terrain_tool()->durability,19U);

    play.teleport(lookout);
    ASSERT_NO_THROW(ASSERT_TRUE(await_player(play))) << "unobstructed shovel lookout";
    play.tick({},{},{},TerrainToolRequest{equipped->item,TerrainToolAction::place,
                                          world(64.5F,11.99F,36.5F)-play.eye()});
    ASSERT_EQ(settle(play),TerrainToolStatus::committed);
    EXPECT_EQ(play.terrain().read_terrain(dest).material,*earth);
    EXPECT_EQ(play.terrain().read_terrain(sentinel).material,*earth);
    EXPECT_FALSE(play.equipped_terrain_tool()->carried);
    EXPECT_EQ(play.equipped_terrain_tool()->durability,19U);

    // A raised partition has an empty-looking doorway, but placing into
    // its closing path must fail without consuming the carried dirt.
    play.tick({},{},{},TerrainToolRequest{equipped->item,TerrainToolAction::lift,
                                          world(64.5F,12.8F,36.5F)-play.eye()});
    ASSERT_EQ(settle(play),TerrainToolStatus::committed);
    ASSERT_EQ(play.equipped_terrain_tool()->carried,*earth);
    const auto partition=play.definition().laboratory_partition();
    ASSERT_TRUE(partition);
    const auto switchPoint=partition->switches[0];
    play.teleport({switchPoint.x+1.20F,partition->closed.min.y+.04F,switchPoint.z});
    ASSERT_NO_THROW(ASSERT_TRUE(await_player(play))) << "raised partition control approach";
    play.pump();
    const auto switchAim=switchPoint+Vec3{0,.30F,0}-play.eye();
    const auto switchHover=play.hover(play.eye(),switchAim);
    ASSERT_TRUE(switchHover);
    ASSERT_EQ(switchHover->name,"Partition control");
    play.tick({},switchAim);
    play.tick({});
    const auto panel=std::ranges::find(play.figures(),"Partition",&WorldFigure::name);
    ASSERT_NE(panel,play.figures().end());
    ASSERT_EQ(panel->bounds.min,partition->raisedMinimum);
    constexpr CellCoord doorway{96,12,104};
    ASSERT_EQ(play.terrain().read_terrain(doorway).material,0);
    play.tick({},{},{},TerrainToolRequest{equipped->item,TerrainToolAction::place,
                                          world(96.5F,11.99F,104.5F)-play.eye()});
    ASSERT_EQ(settle(play),TerrainToolStatus::occupied);
    EXPECT_EQ(play.terrain().read_terrain(doorway).material,0);
    EXPECT_EQ(play.equipped_terrain_tool()->carried,*earth);
    EXPECT_EQ(play.equipped_terrain_tool()->durability,18U);
}

TEST(LaboratoryShovel, LushCaveClearanceOpensOnlyWhenTheAimedDirtBlockIsLifted) {
    using namespace birch;
    PlayerContent content;
    PlayerItem shovel{"shovel", "Shovel"};
    shovel.terrainTool.emplace(TerrainToolDefinition{20, 3.5F, {"world:earth"}});
    content.items.push_back(std::move(shovel));
    DemoWorldPlay play(WorldMode::laboratory, nullptr, birch_demo::demo_streaming_config(WorldMode::laboratory),
                   std::move(content));

    constexpr CellCoord blocker{68, 17, 42}, neighbor{68, 18, 42}, destination{68, 12, 54};
    const auto earth = play.definition().materials().find("world:earth");
    ASSERT_TRUE(earth);
    play.teleport(world(68.5F, 12.1F, 38.5F));
    ASSERT_TRUE(await_player(play));
    play.pump();

    // The sign is backed by authored terrain (not just text in the map).
    const auto signAim = world(70.5F, 17.5F, 40.5F) - play.eye();
    const auto sign = play.hover(play.eye(), signAim);
    ASSERT_TRUE(sign);
    EXPECT_EQ(sign->name, "Lush Cave");

    const auto pickup = std::ranges::find(play.definition().item_placements(),
                                          "shovel", &SceneItemPlacement::itemId);
    ASSERT_NE(pickup, play.definition().item_placements().end());
    const auto pickupAim = pickup->position + Vec3{0, .12F, 0} - play.eye();
    const auto hovered = play.hover(play.eye(), pickupAim);
    ASSERT_TRUE(hovered && hovered->entity);
    EXPECT_EQ(hovered->name, "Shovel");
    play.tick({}, pickupAim);
    const auto tool = play.equipped_terrain_tool();
    ASSERT_TRUE(tool);
    EXPECT_EQ(tool->durability, 20U);

    // Walk in flat-footed; no teleport past the obstruction and no jump.
    const auto before = play.position();
    for (int i = 0; i < 180; ++i) play.tick({{0, 0, 1}});
    const auto stopped = play.position();
    EXPECT_GT(stopped.z, before.z + .45F);
    EXPECT_LT(stopped.z, 42.F * kWorldVoxelSize);
    EXPECT_NEAR(stopped.x, before.x, .04F);
    EXPECT_TRUE(play.grounded());
    ASSERT_EQ(play.terrain().read_terrain(blocker).material, *earth);
    const auto untouched = play.terrain().read_terrain(neighbor).material;
    ASSERT_NE(untouched, 0);

    const auto revision = play.terrain().terrain_revision();
    const auto liftAim = world(68.5F, 17.5F, 42.5F) - play.eye();
    play.tick({}, liftAim); // F stays interaction, not an alternate dig command.
    EXPECT_EQ(play.terrain().terrain_revision(), revision);
    EXPECT_EQ(play.terrain().read_terrain(blocker).material, *earth);

    play.tick({}, {}, {}, TerrainToolRequest{tool->item, TerrainToolAction::lift, liftAim});
    ASSERT_EQ(settle(play), TerrainToolStatus::committed);
    EXPECT_EQ(play.terrain().terrain_revision(), revision + 1);
    EXPECT_EQ(play.terrain().read_terrain(blocker).material, 0);
    EXPECT_EQ(play.terrain().read_terrain(neighbor).material, untouched);
    EXPECT_EQ(play.equipped_terrain_tool()->carried, *earth);
    EXPECT_EQ(play.equipped_terrain_tool()->durability, 19U);

    for (int i = 0; i < 300 && play.position().z < 51.5F * kWorldVoxelSize; ++i)
        play.tick({{0, 0, 1}});
    ASSERT_GE(play.position().z, 51.5F * kWorldVoxelSize);
    EXPECT_NEAR(play.position().y, before.y, .09F);
    EXPECT_TRUE(play.grounded());

    ASSERT_EQ(play.terrain().read_terrain(destination).material, 0);
    const auto placeAim = world(68.5F, 11.99F, 54.5F) - play.eye();
    play.tick({}, {}, {}, TerrainToolRequest{tool->item, TerrainToolAction::place, placeAim});
    ASSERT_EQ(settle(play), TerrainToolStatus::committed);
    EXPECT_EQ(play.terrain().terrain_revision(), revision + 2);
    EXPECT_EQ(play.terrain().read_terrain(destination).material, *earth);
    EXPECT_EQ(play.terrain().read_terrain(blocker).material, 0);
    EXPECT_EQ(play.terrain().read_terrain(neighbor).material, untouched);
    EXPECT_FALSE(play.equipped_terrain_tool()->carried);
    EXPECT_EQ(play.equipped_terrain_tool()->durability, 19U);
}

TEST(LaboratoryShovel, VisibleBirchLeavesCannotBackPlacementButStoneCan) {
    using namespace birch;
    PlayerContent content;
    PlayerItem shovel{"shovel", "Shovel"};
    shovel.terrainTool.emplace(TerrainToolDefinition{
        20, 3.5F, {"world:ground", "world:path", "world:earth"}});
    content.items.push_back(std::move(shovel));
    DemoWorldPlay play(WorldMode::mini, nullptr, birch_demo::demo_streaming_config(WorldMode::mini),
                   std::move(content));

    // Stand under the authored Cove birch, but outside the solid trunk.
    // The upper ray sees its lowest canopy cell and has clear air below it.
    constexpr auto offset = kWorldSceneCenter - 2048;
    constexpr CellCoord leaves{2077 + offset, 40, 2076 + offset};
    constexpr CellCoord underLeaves{leaves.x, leaves.y - 1, leaves.z};
    const auto center = [](CellCoord cell, float height = .5F) {
        return world(static_cast<float>(cell.x) + .5F, static_cast<float>(cell.y) + height,
                     static_cast<float>(cell.z) + .5F);
    };
    play.teleport(center({leaves.x, 32, leaves.z}, .1F));
    ASSERT_TRUE(await_player(play));

    const auto &materials = play.definition().materials();
    const auto leaf = materials.find("world:birch-leaf");
    const auto earth = materials.find("world:earth");
    const auto stone = materials.find("world:stone");
    ASSERT_TRUE(leaf && earth && stone);
    EXPECT_FALSE(materials[*leaf].solid);
    ASSERT_EQ(play.terrain().read_terrain(leaves).material, *leaf);
    ASSERT_EQ(play.terrain().read_terrain(underLeaves).status, CellStatus::resident);

    const auto pickup = play.position() + Vec3{.80F, .08F, 0};
    const auto handle = play.place_item("shovel", pickup);
    ASSERT_TRUE(handle);
    play.pump();
    play.tick({}, pickup + Vec3{0, .12F, 0} - play.eye());
    const auto tool = play.equipped_terrain_tool();
    ASSERT_TRUE(tool);
    ASSERT_EQ(tool->item, *handle);

    const auto toward = [&](TerrainToolAction action, CellCoord hit, float height) {
        play.tick({}, {}, {}, TerrainToolRequest{*handle, action, center(hit, height) - play.eye()});
    };
    // Put the topsoil and first dirt cell aside. The second dirt lift exposes
    // real stone backing below the turf with no special material or fixture.
    constexpr CellCoord turf{leaves.x, 31, leaves.z + 1};
    constexpr CellCoord upperDirt{turf.x, 30, turf.z};
    constexpr CellCoord lowerDirt{turf.x, 29, turf.z};
    constexpr CellCoord rock{turf.x, 28, turf.z};
    ASSERT_EQ(play.terrain().read_terrain(rock).material, *stone);
    toward(TerrainToolAction::lift, turf, .99F);
    ASSERT_EQ(settle(play), TerrainToolStatus::committed) << "lift turf";
    toward(TerrainToolAction::place, {leaves.x, 31, leaves.z - 3}, .99F);
    ASSERT_EQ(settle(play), TerrainToolStatus::committed) << "put turf aside";
    toward(TerrainToolAction::lift, upperDirt, .99F);
    ASSERT_EQ(settle(play), TerrainToolStatus::committed) << "lift first dirt";
    toward(TerrainToolAction::place, {leaves.x, 31, leaves.z - 2}, .99F);
    ASSERT_EQ(settle(play), TerrainToolStatus::committed) << "put first dirt aside";
    toward(TerrainToolAction::lift, lowerDirt, .99F);
    ASSERT_EQ(settle(play), TerrainToolStatus::committed) << "expose stone backing";

    const auto revision = play.terrain().terrain_revision();
    const auto ticket = play.terrain().terrain_edit_ticket();
    ASSERT_EQ(play.equipped_terrain_tool()->carried, *earth);
    ASSERT_EQ(play.equipped_terrain_tool()->durability, 17U);
    ASSERT_EQ(play.terrain().read_terrain(underLeaves).material, 0);
    const auto crown = play.terrain().visible_ray(play.eye(), center(leaves) - play.eye(), 3.5F);
    ASSERT_TRUE(crown.hit);
    ASSERT_EQ(crown.hit->cell, leaves);
    ASSERT_EQ(crown.hit->normal, (Vec3{0, -1, 0}));

    toward(TerrainToolAction::place, leaves, .5F);
    EXPECT_EQ(settle(play), TerrainToolStatus::noTarget);
    EXPECT_EQ(play.equipped_terrain_tool()->carried, *earth);
    EXPECT_EQ(play.equipped_terrain_tool()->durability, 17U);
    EXPECT_EQ(play.terrain().terrain_revision(), revision);
    EXPECT_EQ(play.terrain().terrain_edit_ticket(), ticket);
    EXPECT_EQ(play.terrain().read_terrain(underLeaves).material, 0);
    EXPECT_EQ(play.terrain().read_terrain(leaves).material, *leaf);

    toward(TerrainToolAction::place, rock, .99F);
    ASSERT_EQ(settle(play), TerrainToolStatus::committed);
    EXPECT_EQ(play.terrain().terrain_revision(), revision + 1);
    EXPECT_EQ(play.terrain().read_terrain(rock).material, *stone);
    EXPECT_EQ(play.terrain().read_terrain(lowerDirt).material, *earth);
    EXPECT_FALSE(play.equipped_terrain_tool()->carried);
    EXPECT_EQ(play.equipped_terrain_tool()->durability, 17U);
}
