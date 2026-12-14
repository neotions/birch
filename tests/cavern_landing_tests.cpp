#include "../games/dangerous_cavern/launch.hpp"
#include "../games/dangerous_cavern/cavern_camera.hpp"
#include "birch/path.hpp"
#include "birch/world_play.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <gtest/gtest.h>
#include <thread>

namespace {
using namespace birch;
using dangerous_cavern::load;

constexpr Vec3 feet(int x,int y,int z) {
    return {(x+.5F)*kWorldVoxelSize,y*kWorldVoxelSize,(z+.5F)*kWorldVoxelSize};
}

WorldDefinition packed_brook() {
    return load(path_from_utf8(BIRCH_CAVERN_TEST_PACK));
}

bool ready(WorldPlay &play,ColumnCoord column) {
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(8);
    do {
        play.pump();
        if(play.ready() && play.terrain().collision_ready(column)) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    } while(std::chrono::steady_clock::now()<deadline);
    return false;
}

bool walk(WorldPlay &play,Vec3 target) {
    for(int i=0;i<1800;++i) {
        const auto at=play.position();
        auto delta=target-at;
        delta.y=0;
        const auto distance=length(delta);
        if(distance<.16F && std::abs(target.y-at.y)<.38F) return true;
        // Pump only when the next capsule footprint would leave ready terrain.
        const auto ahead=at+normalized(delta)*.9F;
        for(const auto dx:{-.4F,.4F})
            for(const auto dz:{-.4F,.4F}) {
                const CellCoord probe{static_cast<int>((ahead.x+dx)/kWorldVoxelSize),0,
                                      static_cast<int>((ahead.z+dz)/kWorldVoxelSize)};
                const auto column=columnOf(probe);
                if(!play.terrain().collision_ready(column) && !ready(play,column)) return false;
            }
        play.tick({normalized(delta)*std::clamp(distance*3.F,.18F,1.F)});
        if(i%12==0) play.pump();
    }
    const auto at=play.position();
    ADD_FAILURE() << "Stopped at voxel " << at.x/kWorldVoxelSize << "," << at.y/kWorldVoxelSize
                  << "," << at.z/kWorldVoxelSize << " heading to " << target.x/kWorldVoxelSize
                  << "," << target.y/kWorldVoxelSize << "," << target.z/kWorldVoxelSize;
    return false;
}

TEST(BrookLanding, AuthoredAndPackedSupportsAgreeAtTheBridgeAndCoveredStreet) {
    const auto packed=packed_brook();
    const auto source=dangerous_cavern::world();
    const auto same=[&](CellCoord c) {
        const auto id=packed.material(c);
        EXPECT_EQ(id,source->material(c)) << c.x << ',' << c.y << ',' << c.z;
        return packed.materials()[id];
    };
    for(int z=907;z<=941;++z) {
        for(int x=1314;x<=1318;++x) {
            EXPECT_TRUE(same({x,112,z}).solid) << x << ',' << z;
            for(int y=113;y<=118;++y) {
                const auto body=same({x,y,z});
                EXPECT_FALSE(body.solid || body.liquid) << x << ',' << y << ',' << z;
            }
        }
    }
    for(int x=1258;x<=1314;++x) {
        EXPECT_TRUE(same({x,140,941}).solid) << x;
        for(int y=141;y<=146;++y) {
            const auto deck=same({x,y,941});
            EXPECT_FALSE(deck.solid || deck.liquid) << x << ',' << y;
        }
    }
    const auto sheltered=same({1287,121,883});
    EXPECT_TRUE(sheltered.solid);
    EXPECT_TRUE(same({1290,110,908}).liquid);
}

TEST(BrookLanding, LanternsTouchSolidSupportsAndShineFromClearAir) {
    const auto packed=packed_brook();
    const auto source=dangerous_cavern::world();
    for (const auto &fixture:dangerous_cavern::town_lanterns()) {
        const auto at=fixture.light.position;
        const int x=static_cast<int>(at.x/kWorldVoxelSize);
        const int z=static_cast<int>(at.z/kWorldVoxelSize);
        const int anchor=static_cast<int>(std::round(fixture.anchor.y/kWorldVoxelSize));
        const int center=static_cast<int>(at.y/kWorldVoxelSize);
        SCOPED_TRACE(testing::Message() << "Lantern at " << x << ',' << center << ',' << z);
        const auto material=[&](int y) {
            const CellCoord c{x,y,z};
            const auto id=packed.material(c);
            EXPECT_EQ(id,source->material(c)) << y;
            return packed.materials()[id];
        };
        EXPECT_TRUE(material(at.y<fixture.anchor.y?anchor:anchor-1).solid) << anchor;
        for (int y=std::min(anchor,center);y<=std::max(anchor-1,center);++y) {
            const auto body=material(y);
            EXPECT_FALSE(body.solid || body.liquid) << y;
        }
    }
}

TEST(BrookLanding, NightLanternsReachRoadsBridgesAndSkillStations) {
    constexpr std::array route{
        feet(1369,116,868), feet(1379,116,868), feet(1387,115,852), feet(1400,115,873),
        feet(1400,115,899), feet(1414,115,900), feet(1425,117,904), feet(1400,114,919),
        feet(1400,114,936), feet(1399,115,953), feet(1399,119,834), feet(1418,128,815),
        feet(1450,117,882), feet(1379,115,885), feet(1350,115,885), feet(1335,114,885),
        feet(1334,114,916), feet(1314,113,885), feet(1288,113,886), feet(1268,113,906),
        feet(1273,113,913), feet(1292,113,926), feet(1316,113,923), feet(1316,123,935),
        feet(1254,126,926), feet(1286,141,941), feet(1317,144,961)
    };
    for (auto floor:route) {
        const auto region=dangerous_cavern::cave_lighting(floor+Vec3{0,1.6F,0});
        ASSERT_TRUE(region);
        EXPECT_TRUE(std::ranges::any_of(region->lights,[&](const auto &lamp) {
            return lamp.color.x>lamp.color.z && lamp.position.y>floor.y &&
                   length(floor-lamp.position)<lamp.radius*.80F;
        })) << floor.x << ',' << floor.y << ',' << floor.z;
    }
    EXPECT_FALSE(dangerous_cavern::cave_lighting(dangerous_cavern::ridge_lookout()));
    EXPECT_FALSE(dangerous_cavern::cave_lighting(dangerous_cavern::wood_troll_clearing()));
}

TEST(BrookLanding, StreetLightingKeepsTheWheelAndUpperStairVisibleFromAcrossTown) {
    for (const auto &[eye,target]:std::array{
            std::pair{feet(1293,117,884),feet(1285,117,925)},
            std::pair{feet(1400,120,882),feet(1400,116,840)}}) {
        const auto region=dangerous_cavern::cave_lighting(eye);
        ASSERT_TRUE(region);
        EXPECT_TRUE(std::ranges::any_of(region->lights,[&](const auto &lamp) {
            return lamp.color.x>.2F && length(target-lamp.position)<lamp.radius*.75F;
        }));
    }
}

TEST(BrookLanding, LanternsFillSpareSlotsNearestFirstAndYieldToACast) {
    const auto eye=feet(1360,121,885);
    const PointLight cast{eye,4.F,{.2F,.4F,1.F}};
    const auto all=dangerous_cavern::cave_lighting(eye);
    const auto casting=dangerous_cavern::cave_lighting(eye,cast);
    ASSERT_TRUE(all && casting);
    EXPECT_EQ(casting->lights[0].position,cast.position);
    float last=-1.F;
    for (std::size_t i=0;i<all->lights.size();++i) {
        const auto &lamp=all->lights[i];
        EXPECT_GT(lamp.radius,0.F);
        const auto distance=lengthSquared(lamp.position-eye);
        EXPECT_GE(distance,last);
        last=distance;
        if (i+1<all->lights.size()) EXPECT_EQ(lamp.position,casting->lights[i+1].position);
    }
}

TEST(BrookLanding, AscendFromTheWaterOntoTheDock) {
    ColumnRuntimeConfig config;
    config.column_bytes=48U*1024U*1024U;
    config.resident_bytes=640U*1024U*1024U;
    WorldPlay play{packed_brook(),nullptr,config,{},dangerous_cavern::playable_bounds()};
    play.teleport(feet(1286,108,902));
    ASSERT_TRUE(ready(play,columnOf({1286,108,902})));
    for(int i=0;i<300;++i)
        play.tick({.direction={0,0,-1}});
    ASSERT_EQ(play.water_movement(),WaterMovement::swimming);
    EXPECT_NEAR(play.position().z,895*kWorldVoxelSize+.37F,.07F);
    for(int i=0;i<300 && !play.grounded();++i)
        play.tick({.direction={0,0,-1},.jump_pressed=i==0,.swim_axis=1.F});
    EXPECT_TRUE(play.grounded());
    EXPECT_NEAR(play.position().y,113*kWorldVoxelSize,.05F);
    EXPECT_LT(play.position().z,895*kWorldVoxelSize);
}

TEST(BrookLanding, StartingHouseConnectsToTheLandingAndTheCookhouseOnFoot) {
    ColumnRuntimeConfig config;
    config.column_bytes=48U*1024U*1024U;
    config.resident_bytes=640U*1024U*1024U;
    WorldPlay play{packed_brook(),nullptr,config,{},dangerous_cavern::playable_bounds()};
    ASSERT_TRUE(ready(play,columnOf({1372,116,868})));
    constexpr std::array route{
        feet(1379,116,868), feet(1379,115,885), feet(1350,115,885), feet(1292,113,885),
        feet(1317,113,885), feet(1317,113,915), feet(1304,113,915), feet(1304,113,926),
        feet(1292,113,926), feet(1292,113,931), feet(1292,113,926), feet(1304,113,926),
        feet(1304,113,915), feet(1317,113,915), feet(1317,113,938), feet(1317,115,947),
        feet(1317,113,938), feet(1317,113,918), feet(1317,113,885),
        feet(1323,113,885), feet(1323,123,904), feet(1316,123,904), feet(1316,123,935)
    };
    for(const auto target:route) ASSERT_TRUE(walk(play,target));
}

TEST(BrookLanding, TimberYardClimbsToBothEndsOfTheHighBridgeOnFoot) {
    ColumnRuntimeConfig config;
    config.column_bytes=48U*1024U*1024U;
    config.resident_bytes=640U*1024U*1024U;
    WorldPlay play{packed_brook(),nullptr,config,{},dangerous_cavern::playable_bounds()};
    play.teleport(feet(1260,113,893));
    ASSERT_TRUE(ready(play,columnOf({1260,113,893})));
    constexpr std::array route{
        feet(1260,113,906), feet(1254,113,906), feet(1254,113,913), feet(1254,141,942),
        feet(1268,141,942), feet(1314,141,942), feet(1317,141,943), feet(1317,144,961)
    };
    for(const auto target:route) ASSERT_TRUE(walk(play,target));
}

TEST(BrookLanding, ClimbBothOldVillageLanesAndReturnToTheMillBridge) {
    ColumnRuntimeConfig config;
    config.column_bytes=48U*1024U*1024U;
    config.resident_bytes=640U*1024U*1024U;
    WorldPlay play{packed_brook(),nullptr,config,{},dangerous_cavern::playable_bounds()};
    ASSERT_TRUE(ready(play,columnOf({1372,116,868})));
    constexpr std::array route{
        feet(1379,116,868),feet(1400,115,868),feet(1400,115,842),feet(1400,123,823),
        feet(1418,123,823),feet(1418,135,806),feet(1400,135,806),feet(1400,135,797),
        feet(1400,135,806),feet(1418,135,806),feet(1418,123,823),feet(1435,123,823),
        feet(1435,116,846),feet(1412,115,846),feet(1412,115,882),feet(1452,117,882),
        feet(1467,130,882),feet(1479,130,881),feet(1467,130,882),feet(1452,117,882),
        feet(1400,115,882),feet(1400,114,924)
    };
    for (const auto target:route) ASSERT_TRUE(walk(play,target));
}

TEST(BrookLanding, OpeningGlideHasAnOpenSightlineToTheUpperVillage) {
    const auto scene=packed_brook();
    dangerous_cavern::CavernCamera camera;
    dangerous_cavern::knockwater::ExpeditionView view;
    for (int frame=0;frame<54;++frame) {
        const auto pose=camera.sample(frame==0 ? 0.F : .1F,false,{},false,view,false,true);
        ASSERT_TRUE(pose);
        SCOPED_TRACE(frame);
        // The old second cut pointed straight into the solid side of the arch.
        const float reach=frame>=21 && frame<=36 ? 12.F : 1.F;
        for (float d=0;d<reach;d+=.12F) {
            const auto c=(pose->eye+pose->forward*d)/kWorldVoxelSize;
            const CellCoord cell{static_cast<int>(c.x),static_cast<int>(c.y),static_cast<int>(c.z)};
            ASSERT_FALSE(scene.materials()[scene.material(cell)].solid) << d;
        }
    }
}
} // namespace
