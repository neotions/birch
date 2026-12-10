#include "../games/dangerous_cavern/launch.hpp"
#include "../games/dangerous_cavern/character_save.hpp"
#include "../games/dangerous_cavern/held_item_stats.hpp"
#include "../games/dangerous_cavern/disciplines.hpp"
#include "../games/dangerous_cavern/shield.hpp"
#include "../games/dangerous_cavern/voxel_textures.hpp"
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
    EXPECT_LT(length(route.front()-dangerous_cavern::starter_exit_waypoints().back()), 8.F);
    EXPECT_GT(length(route.front()-source->spawn()), 8.F);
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

TEST(DangerousCavern, StarterHouseHasSixSeparateIndoorPickupsAndAnInspectableMentor) {
    WorldPlay play{dangerous_cavern::load(test_pack()), nullptr, tuning(), {},
                   dangerous_cavern::playable_bounds()};
    ASSERT_TRUE(settle(play));
    const auto initial = play.position() / kWorldVoxelSize;
    EXPECT_GT(initial.x, 1352.F);
    EXPECT_LT(initial.x, 1377.F);
    EXPECT_GT(initial.z, 856.F);
    EXPECT_LT(initial.z, 880.F);
    const auto mentor = std::ranges::find(play.figures(), dangerous_cavern::starterMentorName,
                                         &WorldFigure::name);
    ASSERT_NE(mentor, play.figures().end());
    ASSERT_TRUE(mentor->entity);
    EXPECT_TRUE(play.entities().alive(*mentor->entity));

    const birch_demo::DangerousItems::Placements displays = dangerous_cavern::starter_item_positions();
    const birch_demo::DangerousItems items{play, displays};
    for (std::size_t i = 0; i < displays.size(); ++i) {
        const auto &entry = birch_demo::dangerousItemSpecs[i];
        const auto p = displays[i];
        const auto z = p.z + (i < 3 ? 1.4F : -1.4F);
        play.teleport({p.x, 116.F*kWorldVoxelSize, z});
        ASSERT_TRUE(settle(play));
        const auto aim = p - play.eye();
        const auto focus = play.hover(play.eye(), aim);
        ASSERT_TRUE(focus) << entry.name;
        EXPECT_EQ(focus->name, entry.name);
        play.tick({}, aim);
        EXPECT_TRUE(play.world_item_request(entry.id));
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
    const auto displays = dangerous_cavern::starter_item_positions();
    const birch_demo::DangerousItems items{play, displays};
    constexpr auto slot = birch_demo::firstDangerousItemSlot + static_cast<std::size_t>(birch_demo::DangerousItem::torch);
    EXPECT_FALSE(dangerous_cavern::held_item_stats(play, items, slot));
    const auto torch = displays[static_cast<std::size_t>(birch_demo::DangerousItem::torch)];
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
    const auto unlit = dangerous_cavern::held_item_stats(play, items, slot);
    ASSERT_TRUE(unlit);
    ASSERT_EQ(unlit->view().size(), 2U);
    EXPECT_EQ(unlit->view()[0].value, "Unlit");
    play.tick({}, {}, ItemUseRequest{owned->item});
    const auto beam = play.world_spotlight(play.eye(), {0,0,1});
    ASSERT_TRUE(beam);
    EXPECT_GE(beam->light.radius, 10.F);
    const auto lit = dangerous_cavern::held_item_stats(play, items, slot);
    ASSERT_TRUE(lit);
    EXPECT_EQ(lit->view()[0].value, "Lit");
    EXPECT_TRUE(play.set_equipped_world_item({}));
    EXPECT_FALSE(dangerous_cavern::held_item_stats(play, items, slot));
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
    const auto displays = dangerous_cavern::starter_item_positions();
    birch_demo::DangerousItems items{play, displays,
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
    const auto wand = displays[static_cast<std::size_t>(birch_demo::DangerousItem::wand)];
    ASSERT_NO_FATAL_FAILURE(walk({wand.x, 116.F*kWorldVoxelSize, wand.z+1.5F}));
    play.pump();
    const auto aim = wand-play.eye();
    const auto pickup = play.hover(play.eye(), aim);
    ASSERT_TRUE(pickup);
    EXPECT_EQ(pickup->name, "Wand");
    play.tick({}, aim);
    ASSERT_TRUE(play.world_item_request("danger_wand"));
    ASSERT_NO_FATAL_FAILURE(walk({wand.x, 116.F*kWorldVoxelSize, 868.5F*kWorldVoxelSize}));
    for (const auto at : dangerous_cavern::starter_exit_waypoints())
        ASSERT_NO_FATAL_FAILURE(walk(at));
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
    const auto wandStats = dangerous_cavern::held_item_stats(play, items, birch_demo::firstDangerousItemSlot);
    ASSERT_TRUE(wandStats);
    ASSERT_EQ(wandStats->view().size(), 3U);
    EXPECT_EQ(wandStats->view()[0].value, "12");
    EXPECT_EQ(wandStats->view()[1].value, "333 ms");
    play.tick({}, {}, ItemUseRequest{owned->item, shade+Vec3{0.F,1.15F,0.F}-play.eye()});
    for (int i=0; i<125; ++i) {
        play.pump();
        play.tick({});
    }
    EXPECT_EQ(play.entities().health(handle), *priorHealth-birch_demo::dangerous_item_detail::wandBaseDamage);
    const auto earned = play.entities().attribute(play.player_handle(), Attribute::experience);
    ASSERT_EQ(earned, birch_demo::dangerous_item_detail::wandBaseDamage);
    struct TempSave {
        std::filesystem::path dir;
        ~TempSave() { std::error_code ec; std::filesystem::remove_all(dir, ec); }
    };
    const auto unique = std::chrono::high_resolution_clock::now().time_since_epoch().count();
    const TempSave fixture{std::filesystem::temp_directory_path() /
                           ("birch-combat-save-" + std::to_string(unique))};
    const auto saveFile = fixture.dir / "character.sqlite3";
    {
        dangerous_cavern::CharacterSave quitSave{saveFile};
        ASSERT_EQ(quitSave.save(*earned), SaveSlotStatus::ok);
    }
    const dangerous_cavern::CharacterSave reopened{saveFile};
    PlayerContent restored;
    restored.experience = reopened.experience();
    WorldPlay fresh{dangerous_cavern::load(file), nullptr, tuning(), restored,
                    dangerous_cavern::playable_bounds()};
    EXPECT_EQ(fresh.entities().attribute(fresh.player_handle(), Attribute::experience), earned);
    EXPECT_FALSE(fresh.world_item_request("danger_wand"));
    EXPECT_EQ(fresh.calendar().hour, 8u);
    EXPECT_FALSE(play.grant_player_experience(-1.F));
    EXPECT_TRUE(play.grant_player_experience(71.F));
    EXPECT_EQ(play.entities().attribute(play.player_handle(), Attribute::experience), dangerous_cavern::levelTwoXp);
    ASSERT_NO_FATAL_FAILURE(walk(shade));
    EXPECT_TRUE(play.objectives().snapshot().empty());
}

TEST(DangerousCavern, StartingChoicePersistsWithoutChangingXpAndCannotBeOverwritten) {
    const auto path = std::filesystem::temp_directory_path() /
        ("birch-discipline-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".db");
    struct Cleanup {
        std::filesystem::path path;
        ~Cleanup() { std::error_code ignored; std::filesystem::remove(path, ignored); }
    } cleanup{path};
    const dangerous_cavern::DisciplineSlot first{path}, stale{path};
    EXPECT_FALSE(first.choice());
    EXPECT_TRUE(first.select(dangerous_cavern::Discipline::magic));
    EXPECT_FALSE(stale.select(dangerous_cavern::Discipline::ranged));
    EXPECT_EQ(dangerous_cavern::DisciplineSlot{path}.choice(), dangerous_cavern::Discipline::magic);
}

TEST(DangerousCavern, FluxWardAbsorbsOneHitThenAllowsTheNext) {
    WorldPlay play{dangerous_cavern::load(test_pack()), nullptr, tuning(), {},
                   dangerous_cavern::playable_bounds()};
    ASSERT_TRUE(settle(play));
    using dangerous_cavern::Discipline;
    dangerous_cavern::DisciplineActions discipline(play, Discipline::magic);
    const auto enemy = play.spawn_mortal_entity(play.position()+Vec3{-1.F,0,0}, {0.F,50.F,50.F});
    ASSERT_TRUE(enemy);
    play.tick({}, {}, {}, {}, WorldInteractionFallback::none, discipline.request());
    EXPECT_TRUE(discipline.armed());
    ASSERT_TRUE(discipline.resource());
    EXPECT_EQ(discipline.resource()->current, dangerous_cavern::resourceCap - discipline.spec().cost);
    EXPECT_EQ(discipline.spec().resourceName, "Mana");
    EXPECT_TRUE(discipline.cooldown_fraction());
    EXPECT_EQ(discipline.timers()[0].remaining, dangerous_cavern::wardDuration);
    EXPECT_GT(discipline.ward_pulse(.5F).gain, 0.F);
    for (unsigned i = 0; i < dangerous_cavern::second; ++i)
        play.tick({});
    EXPECT_EQ(discipline.timers()[0].remaining, dangerous_cavern::wardDuration - dangerous_cavern::second);
    const auto before = play.health();
    EXPECT_TRUE(play.apply_entity_hit(*enemy,play.player_handle(),Attribute::health,-7.F));
    EXPECT_EQ(play.health(), before);
    EXPECT_FALSE(discipline.armed());
    EXPECT_EQ(discipline.timers()[0].remaining, 0U);
    EXPECT_TRUE(discipline.cooldown_fraction()); // The buff is gone; its hotbar cooldown is not.
    EXPECT_TRUE(play.apply_entity_hit(*enemy,play.player_handle(),Attribute::health,-7.F));
    EXPECT_EQ(play.health(), before-7.F);
}

TEST(DangerousCavern, WandLightIsIndependentOfThePrimaryCast) {
    using namespace birch_demo;
    using namespace dangerous_item_detail;
    WorldPlay play{dangerous_cavern::load(test_pack()), nullptr, tuning(), {},
                   dangerous_cavern::playable_bounds()};
    ASSERT_TRUE(settle(play));
    const auto positions = dangerous_cavern::starter_item_positions();
    const DangerousItems items(play,positions,{}, {},true);
    const auto wand = positions[static_cast<std::size_t>(DangerousItem::wand)];
    play.teleport({wand.x,play.position().y,wand.z+1.15F});
    ASSERT_TRUE(settle(play));
    const auto aim = wand-play.eye();
    play.tick({},aim);
    const auto owned = play.world_item_request(dangerous_item_spec(DangerousItem::wand).id);
    ASSERT_TRUE(owned);
    ASSERT_TRUE(play.set_equipped_world_item(owned->item));
    const auto *attrs = play.world_item_attributes(owned->item);
    ASSERT_TRUE(attrs);
    EXPECT_FALSE(attrs->effective<bool>(lit).value());
    play.tick({}, {}, ItemUseRequest{owned->item,{},WorldItemAction::secondary});
    EXPECT_TRUE(attrs->effective<bool>(lit).value());
    EXPECT_FALSE(play.item_cast());
    EXPECT_TRUE(play.game_projectiles().empty());
    EXPECT_TRUE(play.world_spotlight(play.eye(),{0,0,1}));
    play.tick({}, {}, ItemUseRequest{owned->item,Vec3{0,0,1}});
    ASSERT_TRUE(play.item_cast());
    EXPECT_EQ(play.item_cast()->completes-play.item_cast()->started,wandCastTicks);
    ASSERT_TRUE(play.set_equipped_world_item({}));
    EXPECT_FALSE(attrs->effective<bool>(lit).value());
    EXPECT_FALSE(play.item_cast());
}

TEST(DangerousCavern, ShieldEquipsInTheOffHandAndBlocksOneHit) {
    WorldPlay play{dangerous_cavern::load(test_pack()), nullptr, tuning(), {},
                   dangerous_cavern::playable_bounds()};
    ASSERT_TRUE(settle(play));
    const dangerous_cavern::StarterShield shield(play);
    const auto point = shield.pickup_position();
    play.teleport({point.x,play.position().y,point.z+1.15F});
    ASSERT_TRUE(settle(play));
    play.tick({},point-play.eye());
    ASSERT_TRUE(shield.equipped(play));
    ASSERT_FALSE(play.equipped_world_item());
    play.tick({}, {}, shield.request());
    ASSERT_TRUE(shield.raised(play));
    const auto enemy = play.spawn_mortal_entity(play.position()+Vec3{1.F,0.F,0.F},{0.F,50.F,50.F});
    ASSERT_TRUE(enemy);
    const float before = play.health();
    ASSERT_TRUE(play.apply_entity_hit(*enemy,play.player_handle(),Attribute::health,-8.F));
    EXPECT_EQ(play.health(),before);
    EXPECT_FALSE(shield.raised(play));
    ASSERT_TRUE(play.apply_entity_hit(*enemy,play.player_handle(),Attribute::health,-8.F));
    EXPECT_EQ(play.health(),before-8.F);
    ASSERT_TRUE(shield.toggle(play));
    EXPECT_FALSE(shield.equipped(play));
    ASSERT_TRUE(shield.toggle(play));
    EXPECT_TRUE(shield.equipped(play));
}

TEST(DangerousCavern, FlamingArrowAndKeenStrikeUseTheOrdinaryWeapons) {
    using dangerous_cavern::Discipline;
    using namespace birch_demo;
    for (const auto path : {Discipline::ranged, Discipline::melee}) {
        SCOPED_TRACE(static_cast<unsigned>(path));
        WorldPlay play{dangerous_cavern::load(test_pack()), nullptr, tuning(), {},
                       dangerous_cavern::playable_bounds()};
        ASSERT_TRUE(settle(play));
        const auto origin = play.position();
        const auto enemyPosition = origin+Vec3{-2.1F,0.F,0.F};
        const auto target = play.spawn_mortal_entity(enemyPosition,{0.F,200.F,200.F});
        ASSERT_TRUE(target);
        const std::array boxes{HitBox{*target,0,{enemyPosition+Vec3{-.28F,.05F,-.28F},
                                                enemyPosition+Vec3{.28F,1.80F,.28F}}}};
        const auto placements = dangerous_cavern::starter_item_positions();
        dangerous_cavern::DisciplineActions discipline(play,path);
        const DangerousItems items(play,placements,[&] { return std::span<const HitBox>{boxes}; },
            [&](DangerousItem kind) { return discipline.next_attack(kind); },true);
        const auto kind = path == Discipline::ranged ? DangerousItem::bow : DangerousItem::sword;
        const auto weapon = placements[static_cast<std::size_t>(kind)];
        play.teleport({weapon.x, origin.y, weapon.z + (path == Discipline::ranged ? -1.4F : 1.4F)});
        ASSERT_TRUE(settle(play));
        const auto pickupAim = weapon - play.eye();
        const auto focus = play.hover(play.eye(),pickupAim);
        ASSERT_TRUE(focus);
        ASSERT_EQ(focus->name,dangerous_item_spec(kind).name);
        play.tick({},pickupAim);
        const auto owned = play.world_item_request(dangerous_item_spec(kind).id);
        ASSERT_TRUE(owned);
        ASSERT_TRUE(play.set_equipped_world_item(owned->item));
        play.teleport(origin);
        ASSERT_TRUE(settle(play));
        play.tick({}, {}, {}, {}, WorldInteractionFallback::none, discipline.request());
        ASSERT_TRUE(discipline.armed());
        ASSERT_TRUE(discipline.resource());
        EXPECT_EQ(discipline.resource()->current, dangerous_cavern::resourceCap - discipline.spec().cost);
        EXPECT_EQ(discipline.spec().resourceName, path == Discipline::melee ? "Stamina" : "Focus");
        const Vec3 aim = enemyPosition+Vec3{0.F,1.4F,0.F}-play.eye();
        if (path == Discipline::ranged) {
            play.tick({}, {}, ItemUseRequest{owned->item,aim,WorldItemAction::primary,ItemInputPhase::press});
            for (int i = 0; i < 51; ++i) play.tick({});
            play.tick({}, {}, ItemUseRequest{owned->item,aim,WorldItemAction::primary,ItemInputPhase::release});
            for (int i = 0; i < 27; ++i) play.tick({});
            const auto afterImpact = play.entities().health(*target);
            ASSERT_TRUE(afterImpact);
            EXPECT_TRUE(*afterImpact == 182.F || *afterImpact == 173.F) << *afterImpact;
            for (unsigned i = 0; i < 3U*dangerous_cavern::second; ++i) play.tick({});
            EXPECT_EQ(play.entities().health(*target),*afterImpact-9.F);
        } else {
            play.tick({}, {}, ItemUseRequest{owned->item,Vec3{0.F,1.F,0.F}});
            for (unsigned i = 0; i < dangerous_item_detail::swordCycleTicks + 1; ++i) play.tick({});
            EXPECT_TRUE(discipline.armed()); // The miss did not spend the crit.
            play.tick({}, {}, ItemUseRequest{owned->item,aim,WorldItemAction::secondary});
            ASSERT_TRUE(play.item_cast());
            EXPECT_EQ(play.item_cast()->completes-play.item_cast()->started,
                      dangerous_item_detail::heavySwordWindup);
            for (unsigned i = 0; i < dangerous_item_detail::heavySwordWindup+1; ++i) play.tick({});
            const auto after = play.entities().health(*target);
            ASSERT_TRUE(after);
            EXPECT_FLOAT_EQ(*after,146.F);
        }
        EXPECT_FALSE(discipline.armed());
    }
}

TEST(DangerousCavern, PackedValleyCarriesDetailLayersAndNamedResidents) {
    using namespace dangerous_cavern;
    const auto world = load(test_pack());
    const auto &materials = world.materials();
    const std::array expected{
        std::pair{"cavern:sunny-sod", meadowStipple}, std::pair{"cavern:woodland-sod", forestStipple},
        std::pair{"cavern:limewash", limewash}, std::pair{"cavern:damp-granite", dampStone}
    };
    for (const auto &[name,layer] : expected) {
        const auto material = materials.find(name);
        ASSERT_TRUE(material) << name;
        EXPECT_EQ(materials[*material].textureLayer,layer);
    }

    const std::array<std::string_view,4> names{"Spotted jewelweed","Bunchberry","American red squirrel","Ruffed grouse"};
    std::array<unsigned,names.size()> seen{};
    for (const auto &resident : world.residents()) {
        const auto found = std::ranges::find(names,resident.name);
        if (found == names.end())
            continue;
        const auto index = static_cast<std::size_t>(found - names.begin());
        ++seen[index];
        EXPECT_FALSE(resident.model.empty()) << resident.name;
        EXPECT_EQ(resident.plant,index<2);
        if (index>=2) {
            EXPECT_NE(resident.home,resident.destination);
            EXPECT_EQ(columnOf(resident.home),columnOf(resident.destination));
            EXPECT_GT(resident.travelTicks,0U);
        }
    }
    EXPECT_GE(seen[0],6U);
    EXPECT_GE(seen[1],6U);
    EXPECT_GT(seen[2],0U);
    EXPECT_GT(seen[3],0U);
}

TEST(DangerousCavern, CharacterCanHikeToTheEdgeLookout) {
    WorldPlay play{dangerous_cavern::load(test_pack()),
                   nullptr, tuning(), {}, dangerous_cavern::playable_bounds()};
    ASSERT_TRUE(settle(play));
    std::vector<Vec3> route;
    const auto exit = dangerous_cavern::starter_exit_waypoints();
    route.insert(route.end(), exit.begin(), exit.end());
    route.push_back(dangerous_cavern::trail_waypoints().front());
    const auto ridge = dangerous_cavern::ridge_waypoints();
    route.insert(route.end(), ridge.begin(), ridge.end());
    for (const auto at : route) {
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
