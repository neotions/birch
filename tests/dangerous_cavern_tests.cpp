#include "../games/dangerous_cavern/launch.hpp"
#include "../app/world_console.hpp"
#include "../games/birch_demo/dangerous_items.hpp"
#include "../games/birch_demo/dangerous_realm.hpp"

#include <gtest/gtest.h>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <thread>

namespace {
using namespace birch;

ColumnRuntimeConfig tuning() {
    ColumnRuntimeConfig config;
    config.column_bytes = 48U*1024U*1024U;
    return config;
}

std::filesystem::path test_pack() {
    // Explicit preflight input for testing terrain while the live pack is open.
#ifdef _MSC_VER
    char *value{};
    std::size_t size{};
    if (_dupenv_s(&value, &size, "BIRCH_CAVERN_TEST_PACK") == 0 && value) {
        const std::unique_ptr<char, decltype(&std::free)> path{value, &std::free};
        return std::filesystem::path{path.get()};
    }
#else
    if (const auto *path=std::getenv("BIRCH_CAVERN_TEST_PACK"))
        return std::filesystem::path{path};
#endif
    return std::filesystem::path{BIRCH_CAVERN_TEST_PACK};
}

bool settle(WorldPlay &play) {
    const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(25);
    do {
        play.pump();
        if (play.ready()) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    } while (std::chrono::steady_clock::now() < end);
    return false;
}

TEST(DangerousCavern, WorldHasHalfVistaAreaAndAnAuthoredWalkingRoute) {
    const auto source = dangerous_cavern::world();
    const auto bounds = source->bounds();
    const auto window = dangerous_cavern::playable_bounds();
    EXPECT_EQ(bounds.max.x, 2880);
    EXPECT_EQ(bounds.max.z, 2880);
    EXPECT_GT(window.min.x, bounds.min.x);
    EXPECT_LT(window.max.x, bounds.max.x);
    EXPECT_GT(window.min.z, bounds.min.z);
    EXPECT_LT(window.max.z, bounds.max.z);
    EXPECT_TRUE(source->terrain_presentation().useExteriorLod);
    EXPECT_FALSE(source->fixed_solar_hour());
    const auto route = dangerous_cavern::trail_waypoints();
    ASSERT_GE(route.size(), 6U);
    float metres = 0.F;
    for (std::size_t i = 1; i < route.size(); ++i)
        metres += length(route[i]-route[i-1]);
    EXPECT_GT(metres, 270.F);
    EXPECT_LT(metres, 410.F);
    EXPECT_LT(length(route.front()-source->spawn()), 3.F);
    EXPECT_LT(length(route.back()-dangerous_cavern::cave_entrance()), 3.F);
    // Near-field vegetation is not counted as part of the panoramic skyline.
    const auto origin = source->spawn() / kWorldVoxelSize;
    for (unsigned section = 0; section < 16; ++section) {
        SCOPED_TRACE(section);
        const float angle = static_cast<float>(section) * (6.2831853F/16.F);
        float horizon{};
        for (int distance = 540; distance <= 2100; distance += 12) {
            const auto x = static_cast<std::int64_t>(origin.x+std::sin(angle)*static_cast<float>(distance));
            const auto z = static_cast<std::int64_t>(origin.z+std::cos(angle)*static_cast<float>(distance));
            if (!bounds.contains({x,0,z}))
                break;
            if (window.contains({x,0,z}))
                continue;
            const float top = static_cast<float>(source->exterior_surface(x,z).height);
            horizon = std::max(horizon, (top-origin.y)/static_cast<float>(distance));
        }
        EXPECT_GT(horizon, .065F) << "Missing the distant skyline in this direction";
    }
}

TEST(DangerousCavern, ValleyHasReliefAndTheMapDoesNotGiveAwayTheUphillCave) {
    const auto source = dangerous_cavern::world();
    const auto spawn = source->spawn();
    EXPECT_GT(dangerous_cavern::cave_entrance().y-spawn.y, 32.F);
    int low = 10000, high = 0;
    // Probe the lower valley near town, not the distant mountain belt.
    for (int x = 1080; x <= 1670; x += 16)
        for (int z = 770; z <= 1190; z += 16) {
            const auto y = source->ground_height(x,z);
            low = std::min(low,y);
            high = std::max(high,y);
        }
    EXPECT_GE(high-low, 36) << "Lower valley should have at least 12 m of local relief";
    const auto route = dangerous_cavern::trail_waypoints();
    ASSERT_GE(route.size(), 8U);
    const auto hides_mouth = [&](Vec3 from) {
        const auto to = dangerous_cavern::cave_entrance()+Vec3{0.F,1.2F,0.F};
        const auto d = to-from;
        const float len = length(d);
        const auto dir = d/len;
        for (float s=.5F; s<len-3.F; s+=.18F) {
            const auto p = (from+dir*s)/kWorldVoxelSize;
            const CellCoord c{static_cast<std::int64_t>(std::floor(p.x)),
                              static_cast<std::int64_t>(std::floor(p.y)),
                              static_cast<std::int64_t>(std::floor(p.z))};
            if (source->materials()[source->material(c)].solid)
                return true;
        }
        return false;
    };
    EXPECT_TRUE(hides_mouth(spawn+kWorldEyeOffset));
    ASSERT_GT(route.size(), 12U);
    for (const auto i : {8U, 11U, 12U})
        EXPECT_TRUE(hides_mouth(route[i]+kWorldEyeOffset))
            << "The public trail should read as wooded hillside at waypoint " << i;
    for (const auto &mark : source->landmarks()) {
        EXPECT_EQ(mark.name.find("Cav"), std::string_view::npos);
        EXPECT_GT(length(mark.position-dangerous_cavern::cave_entrance()), 12.F);
    }
    for (const auto &sign : source->signs()) {
        EXPECT_EQ(sign.object.name.find("Cav"), std::string_view::npos);
        EXPECT_EQ(sign.destination.find("Cav"), std::string_view::npos);
    }
}

TEST(DangerousCavern, PackedBridgesConnectToDryLandAndWaterMeetsTheBanks) {
    const auto world = dangerous_cavern::load(test_pack());
    struct Bridge { bool alongX; int axis,start,end,deck; };
    const std::array bridges{Bridge{false,1400,902,951,114},
                             Bridge{false,1334,888,940,114},
                             Bridge{true,1187,1524,1561,133}};
    for (const auto &bridge:bridges) {
        SCOPED_TRACE(bridge.axis);
        int last = bridge.deck;
        bool crossesWater = false;
        for (int i=bridge.start-2; i<=bridge.end+2; ++i) {
            const int x=bridge.alongX?i:bridge.axis, z=bridge.alongX?bridge.axis:i;
            const auto floor=world.ground_height(x,z);
            const auto &above=world.materials()[world.material({x,floor,z})];
            const auto &below=world.materials()[world.material({x,floor-1,z})];
            EXPECT_LE(std::abs(floor-last),1) << i;
            EXPECT_TRUE(below.solid) << i;
            EXPECT_FALSE(above.solid || above.liquid) << i;
            if (i>=bridge.start&&i<=bridge.end) {
                EXPECT_EQ(below.name,"cavern:oak-plank") << i;
                for (int y=bridge.deck-7;y<bridge.deck-1;++y)
                    crossesWater |= world.materials()[world.material({x,y,z})].liquid;
            }
            last=floor;
        }
        EXPECT_TRUE(crossesWater);
    }

    // Dry shorelines contain the uppermost water voxel. Neighboring wet
    // cells can remain at different heights in the stepped feeder.
    const std::array edges{std::array{1,0},std::array{-1,0},
                           std::array{0,1},std::array{0,-1}};
    int shorelineSamples=0, openFaces=0;
    CellCoord first{};
    const auto audit=[&](int x,int z,int top) {
        if (!world.materials()[world.material({x,top,z})].liquid) return;
        for (const auto &edge:edges) {
            const auto nx=x+edge[0], nz=z+edge[1];
            if (world.pond_depth(nx,nz)>0) continue;
            ++shorelineSamples;
            if (world.materials()[world.material({nx,top,nz})].solid) continue;
            if (openFaces++==0) first={nx,top,nz};
        }
    };
    for (int x=620;x<2210;x+=2)
        for (int z=883;z<=967;++z) audit(x,z,110);
    for (int x=1460;x<=1600;++x)
        for (int z=1000;z<=1380;z+=3) {
            const auto top=world.navigation_surface(x,z).height-1;
            if (world.pond_depth(x,z)>0 && top>110) audit(x,z,top);
        }
    EXPECT_GT(shorelineSamples,1000);
    EXPECT_EQ(openFaces,0) << "first at " << first.x << "," << first.y << "," << first.z;
}

TEST(DangerousCavern, NightActorsAreAbsentByDayAndRetiredWithoutAKill) {
    WorldPlay play{dangerous_cavern::load(test_pack()), nullptr, tuning(), {},
                   dangerous_cavern::playable_bounds()};
    ASSERT_TRUE(settle(play));
    birch_demo::DangerousEncounters encounters{play, std::span<const Vec3>{}};
    dangerous_cavern::Session::NightActors schedule;
    EXPECT_FALSE(play.despawn_game_actor(play.player_handle()));
    schedule.sync(play, encounters, {1,1,18,59,18.99F}, true);
    EXPECT_TRUE(encounters.hit_boxes(play).empty());
    schedule.sync(play, encounters, {1,1,19,0,19.F}, true);
    const auto dark = encounters.hit_boxes(play);
    ASSERT_EQ(dark.size(), 4u);
    const auto shade = dark[0].entity;
    const auto bandit = dark[3].entity;
    EXPECT_EQ(encounters.name(shade), "Night Shade");
    EXPECT_EQ(encounters.name(bandit), "Highwayman");
    EXPECT_GT(play.entities().get(dark[1].entity)->position.z,
              static_cast<float>(982+2*kChunkSize)*kWorldVoxelSize);
    EXPECT_EQ(play.entities().get(bandit)->position, dangerous_cavern::highwayman_home());
    schedule.sync(play, encounters, {1,2,5,59,5.99F}, true);
    EXPECT_EQ(encounters.hit_boxes(play)[0].entity, shade);
    const auto priorEvent = play.latest_event().has_value();
    schedule.sync(play, encounters, {1,2,6,0,6.F}, true);
    EXPECT_TRUE(encounters.hit_boxes(play).empty());
    EXPECT_FALSE(play.entities().alive(shade));
    EXPECT_FALSE(play.entities().alive(bandit));
    EXPECT_FALSE(play.despawn_game_actor(shade));
    EXPECT_EQ(play.latest_event().has_value(), priorEvent);
    app::WorldConsole console;
    WorldClock clock;
    console.type("time set night");
    console.submit(clock, play.time(), false);
    schedule.sync(play, encounters, clock.calendar(play.time()), true);
    ASSERT_EQ(encounters.hit_boxes(play).size(), 4u);
    EXPECT_NE(encounters.hit_boxes(play)[0].entity, shade);
    console.type("time set day");
    console.submit(clock, play.time(), false);
    schedule.sync(play, encounters, clock.calendar(play.time()), true);
    EXPECT_TRUE(encounters.hit_boxes(play).empty());
}

TEST(DangerousCavern, DarkForestNeedsABeamAndTheStarterTorchProvidesOne) {
    EXPECT_LT(dangerous_cavern::atmosphere_lighting(22.F).ambientGain, .05F);
    EXPECT_FLOAT_EQ(dangerous_cavern::atmosphere_lighting(12.F).ambientGain, 1.F);
    WorldPlay play{dangerous_cavern::load(test_pack()), nullptr, tuning(), {},
                   dangerous_cavern::playable_bounds()};
    ASSERT_TRUE(settle(play));
    const auto rack = dangerous_cavern::loadout_origin();
    const birch_demo::DangerousItems items{play, rack};
    const auto torch = rack + Vec3{.70F,0.F,0.F};
    play.teleport(Vec3{torch.x,116.F*kWorldVoxelSize,torch.z-1.4F});
    ASSERT_TRUE(settle(play));
    const auto aim = torch - play.eye();
    const auto focus = play.hover(play.eye(), aim);
    ASSERT_TRUE(focus);
    ASSERT_EQ(focus->name, "Torch");
    play.tick({}, aim);
    const auto owned = play.world_item_request("danger_torch");
    ASSERT_TRUE(owned);
    ASSERT_TRUE(play.set_equipped_world_item(owned->item));
    EXPECT_FALSE(play.world_spotlight(play.eye(), {0,0,1}));
    play.tick({}, {}, ItemUseRequest{owned->item});
    const auto beam = play.world_spotlight(play.eye(), {0,0,1});
    ASSERT_TRUE(beam);
    EXPECT_GE(beam->light.radius, 10.F);
}

TEST(DangerousCavern, PackWalksFromTownIntoCaveAndReusesCombatWithoutTheDemoQuest) {
    const auto file = test_pack();
    ASSERT_TRUE(std::filesystem::exists(file)) << file;
    PlayerContent content;
    content.experience = dangerous_cavern::experienceRange;
    WorldPlay play{dangerous_cavern::load(file), nullptr, tuning(), content,
                   dangerous_cavern::playable_bounds()};
    ASSERT_TRUE(settle(play));
    const auto shade = dangerous_cavern::shade_spawn();
    const std::array homes{shade};
    birch_demo::DangerousEncounters mobs{play, homes};
    play.on_hit_confirmed([&](const EntityRegistry &, const EntityHitConfirmed &hit,
                              GameplayRules::Commands &out) {
        dangerous_cavern::award_combat_experience(play, mobs, hit, out);
    });
    EXPECT_EQ(play.entities().attribute(play.player_handle(), Attribute::experience), 0.F);
    birch_demo::DangerousItems items{play, dangerous_cavern::loadout_origin(),
                                    [&] { return mobs.hit_boxes(play); }};
    EXPECT_TRUE(play.objectives().snapshot().empty());
    const auto boxes = mobs.hit_boxes(play);
    ASSERT_EQ(boxes.size(), 1U);
    const auto handle = boxes.front().entity;
    EXPECT_EQ(mobs.name(handle), "Night Shade");
    EXPECT_EQ(play.entities().get(handle)->position, shade);
    EXPECT_TRUE(play.projectile_light(play.eye()) == std::nullopt);
    const auto walk = [&](Vec3 waypoint) {
        const auto delta = [&] { auto v = waypoint-play.position(); v.y = 0.F; return v; };
        for (int i = 0; i < 8500 && lengthSquared(delta()) > .32F*.32F; ++i) {
            play.pump();
            play.tick(MotorInput{.direction=normalized(delta())*std::min(1.F,.32F+length(delta()))});
            if (i%16 == 0) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        ASSERT_LT(lengthSquared(delta()), .32F*.32F) << "toward " << waypoint.x << ", "
            << waypoint.z << "; at " << play.position().x << ", " << play.position().y << ", "
            << play.position().z;
        EXPECT_NEAR(play.position().y, waypoint.y, 1.F);
    };
    const auto floor = [&](int x, int z) {
        return Vec3{static_cast<float>(x)+.5F, static_cast<float>(play.definition().ground_height(x,z)),
                    static_cast<float>(z)+.5F} * kWorldVoxelSize;
    };
    ASSERT_NO_FATAL_FAILURE(walk(floor(1400,884)));
    ASSERT_NO_FATAL_FAILURE(walk(floor(1386,885)));
    play.pump();
    const auto wand = dangerous_cavern::loadout_origin()+Vec3{-1.4F,0.F,0.F};
    const auto aim = wand-play.eye();
    const auto pickup = play.hover(play.eye(), aim);
    ASSERT_TRUE(pickup);
    EXPECT_EQ(pickup->name, "Wand");
    play.tick({}, aim);
    ASSERT_TRUE(play.world_item_request("danger_wand"));
    ASSERT_NO_FATAL_FAILURE(walk(floor(1400,884)));
    for (const auto at : dangerous_cavern::trail_waypoints().subspan(1))
        ASSERT_NO_FATAL_FAILURE(walk(at));
    // Continue down the first passage, to the same Shade shown in-game.
    const auto cave = dangerous_cavern::cave_waypoints();
    ASSERT_GE(cave.size(), 3U);
    for (const auto at : cave.first(cave.size()-1U).subspan(1U))
        ASSERT_NO_FATAL_FAILURE(walk(at));
    const auto owned = play.world_item_request("danger_wand");
    ASSERT_TRUE(owned) << "The same wand arrived with the player";
    const auto priorHealth = play.entities().health(handle);
    ASSERT_TRUE(priorHealth);
    ASSERT_TRUE(play.set_equipped_world_item(owned->item));
    play.tick({}, {}, ItemUseRequest{owned->item, shade+Vec3{0.F,1.15F,0.F}-play.eye()});
    for (int i=0; i<125; ++i) {
        play.pump();
        play.tick({});
    }
    EXPECT_EQ(play.entities().health(handle), *priorHealth-birch_demo::dangerous_item_detail::wandBaseDamage);
    EXPECT_EQ(play.entities().attribute(play.player_handle(), Attribute::experience),
              birch_demo::dangerous_item_detail::wandBaseDamage);
    EXPECT_FALSE(play.grant_player_experience(-1.F));
    EXPECT_TRUE(play.grant_player_experience(71.F));
    EXPECT_EQ(play.entities().attribute(play.player_handle(), Attribute::experience), dangerous_cavern::levelTwoXp);
    ASSERT_NO_FATAL_FAILURE(walk(shade));
    EXPECT_TRUE(play.objectives().snapshot().empty());
}

TEST(DangerousCavern, CharacterCanHikeToTheEdgeLookout) {
    WorldPlay play{dangerous_cavern::load(test_pack()),
                   nullptr, tuning(), {}, dangerous_cavern::playable_bounds()};
    ASSERT_TRUE(settle(play));
    for (const auto at : dangerous_cavern::ridge_waypoints()) {
        const auto delta = [&] { auto v = at-play.position(); v.y = 0.F; return v; };
        for (int i = 0; i < 8500 && lengthSquared(delta()) > .34F*.34F; ++i) {
            play.pump();
            play.tick(MotorInput{.direction=normalized(delta())*std::min(1.F,.32F+length(delta()))});
            if (i%16 == 0) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        ASSERT_LT(lengthSquared(delta()), .34F*.34F) << "toward " << at.x << ", " << at.z
            << "; at " << play.position().x << ", " << play.position().y << ", " << play.position().z;
        EXPECT_NEAR(play.position().y, at.y, 1.2F);
    }
    EXPECT_LT(length(play.position()-dangerous_cavern::ridge_lookout()), 1.2F);
}
} // namespace
