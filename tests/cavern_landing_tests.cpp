#include "../games/dangerous_cavern/launch.hpp"
#include "../games/dangerous_cavern/brook_grass.hpp"
#include "../games/dangerous_cavern/landmark_audio.hpp"
#include "../games/birch_demo/rainwatch_visual.hpp"
#include "../games/dangerous_cavern/cavern_camera.hpp"
#include "../games/dangerous_cavern/campaign_prediction.hpp"
#include "../games/dangerous_cavern/campaign_held_item.hpp"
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

TEST(BrookLanding, LampsIlluminateTheTownBeforeTheObserverEntersIt) {
    const auto lanterns = dangerous_cavern::town_lanterns();
    const auto &fixture = std::ranges::min_element(lanterns, {}, [](const auto &lamp) {
        return lamp.light.position.z;
    })->light;
    const auto approach = [&](float distance) {
        const auto lamps = dangerous_cavern::cave_lighting(fixture.position - Vec3{0, 0, distance});
        if (!lamps) return 0.F;
        const auto lamp = std::ranges::find(lamps->lights, fixture.position, &PointLight::position);
        return lamp == lamps->lights.end() ? 0.F : lamp->color.x;
    };
    EXPECT_GT(approach(31.F), 0.F);
    EXPECT_FLOAT_EQ(approach(60.F), 0.F);
    EXPECT_NEAR(approach(31.00F), approach(31.05F), .03F);
}

TEST(BrookLanding, PeerTorchOutsideTownUsesAnUnclippedLightWithoutMovingTheShelter) {
    using namespace dangerous_cavern::campaign;
    const Vec3 eye{520.F, 44.F, 294.F};
    const auto town = dangerous_cavern::cave_lighting(eye);
    ASSERT_TRUE(town);
    EXPECT_LT(town->bounds.max.x, eye.x);
    const PointLight cast{eye, 5.F, {1.F, .2F, .1F}};
    auto lit = dangerous_cavern::cave_lighting(eye, cast);
    ASSERT_TRUE(lit);
    PlayerView peer{.actor=2, .feet=eye - Vec3{0.F, 1.6F, 13.F}, .connected=true,
                    .heldItem="danger_torch", .lit=true};
    for (unsigned index : {7U, 6U}) {
        const auto torch = peer_torch(peer);
        ASSERT_TRUE(torch && torch->light);
        EXPECT_GT(torch->light->position.x, town->bounds.max.x);
        lit->lights[index] = *torch->light;
        peer.feet.z += 26.F;
        ++peer.actor;
    }
    EXPECT_TRUE(lit->lights[7].worldSpace);
    EXPECT_TRUE(lit->lights[6].worldSpace);
    EXPECT_EQ(lit->lights[0].radius, cast.radius);
    EXPECT_EQ(lit->bounds.min, town->bounds.min);
    EXPECT_EQ(lit->bounds.max, town->bounds.max);
    peer.lit = false;
    ASSERT_TRUE(peer_torch(peer));
    EXPECT_FALSE(peer_torch(peer)->light);
}

TEST(BrookLanding, TroutAndSilverfinRoutesRemainSubmergedOnThePackedTimberBank) {
    const auto source = packed_brook();
    unsigned checked{};
    for (const auto &fish : source.residents()) {
        if (fish.name != "Brook trout" && fish.name != "Silverfin") continue;
        ++checked;
        const auto from = feet(static_cast<int>(fish.home.x), static_cast<int>(fish.home.y), static_cast<int>(fish.home.z));
        const auto to = feet(static_cast<int>(fish.destination.x), static_cast<int>(fish.destination.y),
                             static_cast<int>(fish.destination.z));
        ASSERT_EQ(columnOf(fish.home), columnOf(fish.destination));
        for (unsigned n = 0; n <= 20; ++n) {
            const auto fraction = static_cast<float>(n) / 20.F;
            const auto center = lerp(from, to, fraction);
            for (const auto offset : {Vec3{}, Vec3{fish.radius, 0, 0}, Vec3{-fish.radius, 0, 0},
                                      Vec3{0, 0, fish.radius}, Vec3{0, 0, -fish.radius}}) {
                const auto point = (center + offset + Vec3{0, fish.height + 4.F * fish.hopHeight * fraction * (1.F - fraction), 0}) /
                                   kWorldVoxelSize;
                const CellCoord cell{static_cast<int>(point.x), static_cast<int>(point.y), static_cast<int>(point.z)};
                EXPECT_TRUE(source.materials()[source.material(cell)].liquid)
                    << fish.name << " at " << cell.x << ',' << cell.y << ',' << cell.z;
            }
        }
    }
    EXPECT_EQ(checked, 9U);
}

TEST(BrookLanding, PackedFootingMakesStepsInSoloAndFromAcceptedCoopMotion) {
    const auto start = feet(1316, 113, 909);
    WorldPlay play{packed_brook()};
    play.teleport(start);
    ASSERT_TRUE(ready(play, columnOf({1316, 113, 909})));
    play.enable_sound(31);
    const auto drain = [&] {
        unsigned steps = 0;
        while (const auto sound = play.sound_facts()->pop())
            steps += sound->cue == SoundCue::wood || sound->cue == SoundCue::dirt || sound->cue == SoundCue::gravel ||
                     sound->cue == SoundCue::grass;
        return steps;
    };
    for (unsigned i = 0; i < 30; ++i) play.tick({});
    EXPECT_EQ(drain(), 0U);
    ASSERT_TRUE(walk(play, feet(1316, 113, 928)));
    EXPECT_GT(drain(), 0U);

    using namespace dangerous_cavern::campaign;
    CampaignFootsteps footsteps;
    std::optional<MotionView> motion{MotionView{.feet=start, .grounded=true}};
    for (unsigned i = 0; i < 50; ++i) {
        motion->feet.z = start.z + static_cast<float>(i) * .085F;
        footsteps.observe(play, 2 * i, motion, false, true);
    }
    EXPECT_GT(drain(), 0U);
    for (unsigned i = 100; i < 140; i += 2)
        footsteps.observe(play, i, motion, false, true);
    EXPECT_EQ(drain(), 0U);
    motion->feet.z += 6.F;
    footsteps.observe(play, 140, motion, false, true);
    footsteps.observe(play, 140, motion, false, true);
    EXPECT_EQ(drain(), 0U);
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

TEST(BrookWeather, WindGrassFollowsPackedSodAndLeavesTheTrailClear) {
    using dangerous_cavern::brook::WindGrass;
    ColumnRuntimeConfig config;
    config.column_bytes = 48U * 1024U * 1024U;
    config.resident_bytes = 640U * 1024U * 1024U;
    WorldPlay play{packed_brook(), nullptr, config, {}, dangerous_cavern::playable_bounds()};
    const auto woods = dangerous_cavern::Session{}.preview("woods");
    ASSERT_TRUE(woods);
    for (const auto point : {play.definition().spawn(), woods->feet}) {
        play.teleport(point);
        const auto cell = [](float v) { return static_cast<int>(std::floor(v / kWorldVoxelSize)); };
        const auto column = columnOf({cell(point.x), cell(point.y), cell(point.z)});
        ASSERT_TRUE(ready(play, column));
        const auto roots = play.terrain().column_plants(column);
        std::vector<birch_demo::gullrock::Tuft> shoots;
        WindGrass::grow(shoots, play, roots);
        EXPECT_GT(shoots.size(), std::ranges::count(roots, "Grass tuft", &ScenePlant::name));
        for (const auto &shoot : shoots) {
            const int x = cell(shoot.root.x), z = cell(shoot.root.z), y = cell(shoot.root.y);
            const auto ground = play.terrain().resident_material({x, y, z});
            ASSERT_TRUE(ground);
            const auto &name = play.definition().materials()[*ground].name;
            EXPECT_TRUE(name == "cavern:sunny-sod" || name == "cavern:woodland-sod" || name == "cavern:moss");
            EXPECT_EQ(play.terrain().resident_material({x, y + 1, z}), MaterialId{});
            EXPECT_EQ(dangerous_cavern::grass_floor(x, z), y + 1);
        }
    }
    EXPECT_FALSE(dangerous_cavern::grass_floor(1379, 868));
}

TEST(BrookWeather, WalkingTowardResidentGrassKeepsItsFullHeight) {
    using dangerous_cavern::brook::WindGrass;
    ColumnRuntimeConfig config;
    config.column_bytes = 48U * 1024U * 1024U;
    config.resident_bytes = 640U * 1024U * 1024U;
    WorldPlay play{packed_brook(), nullptr, config, {}, dangerous_cavern::playable_bounds()};
    const auto spawn = play.definition().spawn() / kWorldVoxelSize;
    const auto column = columnOf({int(spawn.x), int(spawn.y), int(spawn.z)});
    ASSERT_TRUE(ready(play, column));
    std::vector<birch_demo::gullrock::Tuft> shoots;
    WindGrass::grow(shoots, play, play.terrain().column_plants(column));
    ASSERT_FALSE(shoots.empty());

    // Keep the same packed column and still air. Only the camera crosses column
    // boundaries, the former growth band and the transition to detailed stalks.
    WindGrass grass;
    DrawList scene;
    std::vector<DrawVertex> water;
    for (const bool flower : {false, true}) {
        const auto it = std::ranges::find_if(
            shoots, [flower](const auto &shoot) { return ((shoot.seed & 3U) == 1U) == flower; });
        ASSERT_NE(it, shoots.end());
        const auto heightAt = [&](float distance) {
            scene.vertices.clear();
            water.clear();
            grass(scene, play, {}, it->root + Vec3{0, 1.6F, distance}, {0, 0, -1}, water, 0.F);
            float height = 0.F;
            for (const auto &vertex : scene.vertices) {
                const auto delta = vertex.position - it->root;
                if (std::abs(delta.x) < .15F && std::abs(delta.z) < .15F)
                    height = std::max(height, delta.y);
            }
            return height;
        };
        const float full = it->height * (flower ? 1.22F : 1.F);
        for (const float metres : {55.F, 32.F, 29.F, 26.F, 23.F, 13.F, 29.F, 55.F})
            EXPECT_NEAR(heightAt(metres), full, .0001F) << metres;
        EXPECT_EQ(heightAt(70.F), 0.F);
    }
}

TEST(BrookWeather, ShowerCrossesTheValleyAndClearsBeforeTheNextCycle) {
    const auto profile = packed_brook().weather_profile();
    ASSERT_TRUE(profile);
    ASSERT_TRUE(profile->valid());
    const auto at = [&](unsigned seconds) {
        return sample_weather(*profile, seconds * kWorldTicksPerSecond);
    };
    const auto hearth = dangerous_cavern::world()->spawn();
    EXPECT_EQ(at(0).overcast, 0.F);
    EXPECT_EQ(at(60).rain_at(hearth), 0.F);
    EXPECT_GT(at(80).rain_at({250, 40, 300}), at(80).rain_at({700, 40, 300}));
    EXPECT_EQ(at(120).rain_at(hearth), 1.F);
    EXPECT_GT(length(at(120).wind_at(hearth)), 0.F);
    EXPECT_EQ(at(300).overcast, 0.F);
    EXPECT_EQ(at(300).rain_at(hearth), 0.F);
    EXPECT_EQ(at(120 + profile->periodSeconds).rain_at(hearth), 1.F);
}

TEST(BrookWeather, TheWinterBellTollsOnceInTheClearingAndFadesBeforeTheNextStorm) {
    using namespace dangerous_cavern::brook;
    const auto profile = dangerous_cavern::world()->weather_profile();
    ASSERT_TRUE(profile);
    const auto at = [&](unsigned second) {
        return winter_toll(sample_weather(*profile, second * kWorldTicksPerSecond));
    };
    EXPECT_EQ(at(120), 0.F);
    EXPECT_EQ(at(302), 0.F);
    EXPECT_GT(at(303), .45F);
    EXPECT_GT(at(303), at(306));
    EXPECT_EQ(at(311), 0.F);
    EXPECT_EQ(at(303), at(303 + profile->periodSeconds));
    const auto bell = winter_bell();
    EXPECT_NE(bell.id, dangerous_cavern::wheelLoop);
    EXPECT_LE(bell.pcm.size(), kAudioLoopMaxFrames);
    EXPECT_TRUE(std::ranges::all_of(bell.pcm, [](float x) { return std::abs(x) <= 1.F; }));
    EXPECT_GT(*std::ranges::max_element(bell.pcm), .45F);
}

TEST(BrookWeather, HearthRoofSheltersThePlayerAndTheLaneGetsRain) {
    namespace rain = birch_demo::rainwatch;
    ColumnRuntimeConfig config;
    config.column_bytes = 48U * 1024U * 1024U;
    config.resident_bytes = 640U * 1024U * 1024U;
    WorldPlay play{packed_brook(), nullptr, config, {}, dangerous_cavern::playable_bounds()};
    ASSERT_TRUE(ready(play, columnOf({1372,116,868})));
    const auto inside = play.eye();
    const auto lane = feet(1379,115,885) + Vec3{0,1.65F,0};
    const auto roof = rain::stop(play.terrain(), inside);
    const auto road = rain::stop(play.terrain(), lane);
    ASSERT_TRUE(roof);
    ASSERT_TRUE(road);
    EXPECT_GT(roof->height, inside.y);
    EXPECT_LT(road->height, lane.y);
    const auto profile = play.definition().weather_profile();
    ASSERT_TRUE(profile);
    const auto wet = sample_weather(*profile, 120 * kWorldTicksPerSecond);
    const auto volume = [&](Vec3 listener) {
        SoundSnapshot sound{};
        sound.listener = listener;
        rain::ambience(sound, wet, play.terrain(), rain::Setting::valley);
        float shower = 0;
        for (const auto &s : std::span{sound.sources}.first(sound.count)) {
            EXPECT_NE(s.loop, dangerous_cavern::wheelLoop);
            if (s.loop == birch_demo::kRainwatchShowerLoop) shower = s.strength;
        }
        return shower;
    };
    EXPECT_GT(volume(inside), 0.F);
    EXPECT_LT(volume(inside), volume(lane));
    std::vector<DrawVertex> drops;
    rain::append(drops, play.terrain(), wet, lane, {0,0,1}, rain::Setting::valley);
    EXPECT_FALSE(drops.empty());
    drops.clear();
    rain::append(drops, play.terrain(), sample_weather(*profile, 0), lane, {0,0,1}, rain::Setting::valley);
    EXPECT_TRUE(drops.empty());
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
