#include "birch/distant_terrain.hpp"
#include "../games/dangerous_cavern/rogues_den.hpp"
#include "../games/dangerous_cavern/starter_house.hpp"
#include "../games/dangerous_cavern/incoming_hit.hpp"
#include "../games/dangerous_cavern/ember_bursts.hpp"
#include "../games/dangerous_cavern/wand_contact.hpp"
#include "../games/dangerous_cavern/combat_policy.hpp"
#include "../games/dangerous_cavern/knockwater_scene.hpp"
#include "../games/dangerous_cavern/launch.hpp"
#include "../games/dangerous_cavern/character_save.hpp"
#include "../games/dangerous_cavern/solo_place.hpp"
#include "../games/dangerous_cavern/campaign_entry.hpp"
#include "../games/dangerous_cavern/held_item_stats.hpp"
#include "../games/dangerous_cavern/level_up.hpp"
#include "../games/dangerous_cavern/disciplines.hpp"
#include "../games/dangerous_cavern/ability_presentation.hpp"
#include "../games/dangerous_cavern/shield.hpp"
#include "../games/dangerous_cavern/voxel_textures.hpp"
#include "../app/held_click.hpp"
#include "../app/world_console.hpp"
#include "../games/shared/dangerous/dangerous_items.hpp"
#include "../games/shared/dangerous/dangerous_encounters.hpp"

#include <gtest/gtest.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <map>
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

TEST(DangerousCavern, CoopMultiplayerJoinRequiresANameAndExplicitSignIn) {
    using dangerous_cavern::campaign::menu_detail::EntryForm;
    EntryForm form;
    EXPECT_FALSE(form.submit());
    EXPECT_EQ(form.cursor, 0U);
    form.type("Night");
    form.type(" Shade");
    EXPECT_EQ(form.name, "Night Shade");
    EXPECT_FALSE(form.submit());
    EXPECT_EQ(form.cursor, EntryForm::accept);
    EXPECT_TRUE(form.submit());
    form.move(false);
    EXPECT_EQ(form.cursor, EntryForm::back);
    EXPECT_FALSE(form.submit());
    form.move(false);
    EXPECT_EQ(form.cursor, 0U);
    form.erase();
    EXPECT_FALSE(form.submit());
    form.type("Two  Spaces");
    EXPECT_FALSE(form.submit());
    form.type("A1");
    form.move(false);
    EXPECT_TRUE(form.submit());
}

TEST(DangerousCavern, CoopMultiplayerEditingRetainsTheNameOnRetry) {
    using dangerous_cavern::campaign::menu_detail::EntryForm;
    EntryForm form{"Old Name", "Sign-in cancelled."};
    EXPECT_EQ(form.name, "Old Name");
    EXPECT_FALSE(form.error.empty());
    form.type("Cave Scout");
    EXPECT_EQ(form.name, "Cave Scout");
    EXPECT_TRUE(form.error.empty());
    form.erase();
    EXPECT_EQ(form.name, "Cave Scou");
    form.paste("Brook_Keeper-2");
    EXPECT_EQ(form.name, "Brook_Keeper-2");
    form.paste("birch-invite://v1/127.0.0.1:4000/abc123");
    EXPECT_EQ(form.name, "Brook_Keeper-2");
    EXPECT_FALSE(form.error.empty());
    form.focus(0);
    form.type("0123456789abcdef");
    form.type("x");
    EXPECT_EQ(form.name, "0123456789abcdef");
    EXPECT_FALSE(form.error.empty());
    form.move(true);
    EXPECT_EQ(form.cursor, EntryForm::back);
    EXPECT_FALSE(form.submit());
}

TEST(DangerousCavern, CoopServerStatusShowsTheConfiguredEndpointAndOccupancy) {
    using dangerous_cavern::campaign::party_protocol::parse_status;
    using State = dangerous_cavern::campaign::ServerStatus::State;
    const auto online = parse_status("ONLINE dangerous-cavern.squadserver.net:38120 2 5", 5);
    ASSERT_TRUE(online);
    EXPECT_EQ(online->state, State::online);
    EXPECT_EQ(online->endpoint, "dangerous-cavern.squadserver.net:38120");
    EXPECT_EQ(online->players, 2U);
    EXPECT_EQ(online->capacity, 5U);
    EXPECT_TRUE(parse_status("ONLINE 127.0.0.1:38120 0 5", 5));
    EXPECT_TRUE(parse_status("ONLINE server.example:65535 5 5", 5));
    const auto offline = parse_status("OFFLINE server.example:38120", 5);
    ASSERT_TRUE(offline);
    EXPECT_EQ(offline->state, State::offline);
    EXPECT_EQ(offline->endpoint, "server.example:38120");
    const auto missing = parse_status("OFFLINE", 5);
    ASSERT_TRUE(missing);
    EXPECT_EQ(missing->state, State::offline);
    EXPECT_TRUE(missing->endpoint.empty());
}

TEST(DangerousCavern, CoopServerStatusRejectsPrivateOrMalformedResponses) {
    using dangerous_cavern::campaign::party_protocol::parse_status;
    for (const char *line : {"", "ONLINE", "OFFLINE ", "OFFLINE example.com",
                             "OFFLINE :38120", "OFFLINE 127.1:38120", "OFFLINE 1.2.3.999:38120",
                             "OFFLINE localhost:0", "OFFLINE hostname:65536", "OFFLINE -bad.example:38120",
                             "OFFLINE server..example:38120", "ONLINE server.example:38120 0 0",
                             "ONLINE server.example:38120 6 5", "ONLINE server.example:38120 1 6",
                             "ONLINE server.example:38120 -1 5", "ONLINE server.example:38120 1 5 extra",
                             "ONLINE server.example:38120 1 999999999999999999999999",
                             "ONLINE name@example.com:38120 1 5", "OFFLINE dc-party://v1/server:38120/key",
                             "OFFLINE https://server.example:38120", "OFFLINE server.example:38120\n",
                             "OPEN https://discord.com/oauth2/authorize?x=1", "ERROR An internal error"})
        EXPECT_FALSE(parse_status(line, 5)) << line;
    EXPECT_FALSE(parse_status("OFFLINE " + std::string(64, 'a') + ".example:38120", 5));
}

TEST(DangerousCavern, CoopVersionWarningsAreSeparateFromOfflineOrFull) {
    using dangerous_cavern::campaign::party_protocol::parse_status;
    using State = dangerous_cavern::campaign::ServerStatus::State;
    const auto wrong = parse_status("MISMATCH server.example:38120 0.4.6.2", 5);
    ASSERT_TRUE(wrong);
    EXPECT_TRUE(wrong->version_mismatch());
    EXPECT_EQ(wrong->state, State::mismatch);
    EXPECT_EQ(wrong->endpoint, "server.example:38120");
    EXPECT_EQ(wrong->version, "0.4.6.2");
    const auto helper = parse_status("HELPER 0.4.6", 5);
    ASSERT_TRUE(helper);
    EXPECT_EQ(helper->state, State::helperMismatch);
    EXPECT_TRUE(helper->version_mismatch());
    EXPECT_TRUE(parse_status("MISMATCH server.example:38120 legacy", 5));
    for (const char *line : {"HELPER 0.4.6 extra", "HELPER 0.4.6.3.1", "HELPER 0.4.", "HELPER 0.4.12345",
                             "MISMATCH server.example:38120 0.4.6\n", "MISMATCH server.example:38120",
                             "MISMATCH server.example:38120 secret", "MISMATCH party://private 0.4.6"})
        EXPECT_FALSE(parse_status(line, 5)) << line;
}

TEST(DangerousCavern, CoopAccountHelperStillAcceptsDirectPartyAddresses) {
    using namespace dangerous_cavern::campaign;
    const auto uri = "dc-party://v1/192.0.2.1:38120/" + std::string(43, 'A') + "/" + std::string(22, 'A');
    for (const auto *suffix : {"", "/guest", "/discord"})
        EXPECT_EQ(party_protocol::invite_host(uri + suffix), "192.0.2.1");
    EXPECT_TRUE(party_protocol::invite_host(uri + "/other").empty());
    EXPECT_TRUE(party_protocol::invite_host("dc-party://v1/guest").empty());
    EXPECT_TRUE(party_protocol::invite_host(uri + "/guest/discord").empty());
    EXPECT_TRUE(party_protocol::invite_host(uri + "/discord/").empty());
}

TEST(DangerousCavern, CoopPartyRejectsMalformedInvitesAndUnsafeHelperMessages) {
    using namespace dangerous_cavern::campaign;
    using namespace dangerous_cavern::campaign::party_protocol;
    const auto fields = "/" + std::string(43, 'A') + "/" + std::string(22, 'A');
    const std::string prefix = "dc-party://v1/192.0.2.1:";
    EXPECT_TRUE(invite_host(prefix + "0" + fields).empty());
    EXPECT_TRUE(invite_host(prefix + "65536" + fields).empty());
    EXPECT_TRUE(invite_host(prefix + "4000" + fields.substr(0, fields.size() - 1)).empty());
    EXPECT_TRUE(invite_host(prefix + "4000" + fields + "\n").empty());
    EXPECT_TRUE(invite_host(prefix + "4000/" + std::string(43, 'A') + "/" + std::string(22, '*')).empty());
    constexpr std::string_view open =
        "OPEN https://discord.com/oauth2/authorize?client_id=123&code_challenge=AB_1-2&code_challenge_method=S256"
        "&redirect_uri=http%3A%2F%2F127.0.0.1%3A51234%2Fcallback&response_type=code&scope=identify&state=ABC";
    EXPECT_EQ(reply(open, PartyLogin::discord, false), Reply::open);
    EXPECT_EQ(reply(open, PartyLogin::discord, true), Reply::invalid);
    EXPECT_EQ(reply(open, PartyLogin::guest, false), Reply::invalid);
    for (const auto *line : {"OPEN https://discord.com.invalid/oauth2/authorize?x=1",
                             "OPEN https://discord.com/oauth2/authorize?x=bad value",
                             "OPEN https://discord.com/oauth2/authorize?x=1\r\n",
                             "OPEN https://discord.com/oauth2/authorize?x=%f",
                             "READY birch-invite://v1/192.0.2.1:4000/1",
                             "READY birch-invite://v1/127.0.0.1:4000/0",
                             "READY birch-invite://v1/127.0.0.1:4000/1 trailing",
                             "ERROR dc-party://v1/192.0.2.1:4000/"})
        EXPECT_EQ(reply(line, PartyLogin::discord, false), Reply::invalid) << line;
    EXPECT_EQ(reply("READY birch-invite://v1/127.0.0.1:4000/abc123", PartyLogin::guest, false), Reply::ready);
    EXPECT_EQ(reply("ERROR Discord sign-in cancelled", PartyLogin::discord, true), Reply::error);
}


TEST(DangerousCavern, CoopNameIsRememberedOutsideTheSoloCharacter) {
    using dangerous_cavern::campaign::PlayerNamePreference;
    const auto unique = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto profile = std::filesystem::temp_directory_path() / ("birch-coop-name-" + std::to_string(unique));
    PlayerNamePreference first{profile};
    EXPECT_TRUE(first.name().empty());
    EXPECT_FALSE(std::filesystem::exists(profile));
    first.remember("Blue Brook");
    first.remember("birch-invite://v1/127.0.0.1:4000/abc123");
    PlayerNamePreference second{profile};
    EXPECT_EQ(second.name(), "Blue Brook");
    EXPECT_FALSE(std::filesystem::exists(profile / "character.sqlite3"));
    EXPECT_FALSE(std::filesystem::exists(profile / "preferences.sqlite3"));
    std::error_code ec;
    std::filesystem::remove(profile / "coop-name.sqlite3", ec);
    std::filesystem::remove(profile, ec);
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
        if (section == 12) {
            EXPECT_LT(horizon, .025F) << "Gullrock Sound must open to the west";
        } else {
            EXPECT_GT(horizon, .065F) << "Missing the distant skyline in this direction";
        }
    }
}

TEST(DangerousCavern, StarterHouseHasSuppliesMentorAndOnlyTheChosenWeapon) {
    using namespace dangerous_cavern;
    using enum birch_demo::DangerousItem;
    for (const auto [discipline, expected] : std::array{
        std::pair{Discipline::ranged,bow}, std::pair{Discipline::magic,wand},
        std::pair{Discipline::melee,sword}}) {
        WorldPlay play{dangerous_cavern::load(test_pack()), nullptr, tuning(), {},
                       dangerous_cavern::playable_bounds()};
        ASSERT_TRUE(settle(play));
        const auto initial = play.position() / kWorldVoxelSize;
        EXPECT_GT(initial.x, 1352.F);
        EXPECT_LT(initial.x, 1377.F);
        EXPECT_GT(initial.z, 856.F);
        EXPECT_LT(initial.z, 880.F);
        EXPECT_TRUE(in_birch_brook(play.position()));
        EXPECT_FALSE(in_birch_brook(cave_entrance()));
        const auto mentor = std::ranges::find(play.figures(), starterMentorName, &WorldFigure::name);
        ASSERT_NE(mentor, play.figures().end());
        ASSERT_TRUE(mentor->entity);
        EXPECT_TRUE(play.entities().alive(*mentor->entity));

        const auto displays = starter_item_positions();
        const birch_demo::DangerousItems items{play, displays, {}, {}, true, {}, false};
        place_starter_supplies(play, displays);
        const auto selected = grant_starter_weapon(play, discipline);
        EXPECT_EQ(birch_demo::DangerousItems::at_slot(selected),expected);
        for (const auto weapon : {wand, sword, bow})
            EXPECT_EQ(play.world_item_request(birch_demo::dangerous_item_spec(weapon).id).has_value(),
                      weapon == expected);
        for (std::size_t i = 0; i < displays.size(); ++i) {
            const auto &entry = birch_demo::dangerousItemSpecs[i];
            const auto p = displays[i];
            play.teleport({p.x, 116.F*kWorldVoxelSize, p.z + (i < 3 ? 1.4F : -1.4F)});
            ASSERT_TRUE(settle(play));
            const auto aim = p-play.eye();
            const auto focus = play.hover(play.eye(), aim);
            const auto kind = static_cast<birch_demo::DangerousItem>(i);
            if (std::ranges::find(starterTableItems, kind) != starterTableItems.end()) {
                ASSERT_TRUE(focus) << entry.name;
                EXPECT_EQ(focus->name, entry.name);
            } else {
                EXPECT_FALSE(focus && focus->name == entry.name);
            }
        }
    }
}


TEST(DangerousCavern, GullrockKeepsBothStripesAndTheLanternAcrossTwoColumns) {
    const auto structures = dangerous_cavern::distant_structures();
    ASSERT_EQ(structures.size(), 1u);
    const auto &tower = structures.front();
    EXPECT_EQ(tower.columns.size(), 2u);
    const auto &materials = dangerous_cavern::world()->materials();
    const auto red = materials[materials.find("cavern:vermilion").value()].color;
    const auto glass = materials[materials.find("cavern:honey-window").value()].color;
    const auto matches = [](Color a, Color b) {
        return a.r == b.r && a.g == b.g && a.b == b.b;
    };
    bool lantern = false;
    float highest = 0;
    for (const auto &[key, vertices] : tower.columns) {
        bool lower = false, upper = false;
        ASSERT_FALSE(vertices.empty());
        ASSERT_EQ(vertices.size() % 3, 0u);
        for (const auto &v : vertices) {
            const auto x = std::lround(v.position.x / kWorldVoxelSize);
            const auto z = std::lround(v.position.z / kWorldVoxelSize);
            ASSERT_GE(x, key.x * kColumnWidth);
            ASSERT_LE(x, (key.x + 1) * kColumnWidth);
            ASSERT_GE(z, key.z * kColumnWidth);
            ASSERT_LE(z, (key.z + 1) * kColumnWidth);
            highest = std::max(highest, v.position.y);
            const auto rise = std::lround(v.position.y / kWorldVoxelSize) - tower.footprint.min.y;
            lower |= matches(v.color, red) && rise >= 17 && rise <= 28;
            upper |= matches(v.color, red) && rise >= 40 && rise <= 51;
            lantern |= matches(v.color, glass) && rise >= 72;
        }
        EXPECT_TRUE(lower);
        EXPECT_TRUE(upper);
    }
    EXPECT_TRUE(lantern);
    EXPECT_NEAR(highest, tower.footprint.max.y * kWorldVoxelSize, .001F);
}

TEST(DangerousCavern, PackedValleyMountsAtHighAndUltraDetail) {
    const auto valley = dangerous_cavern::load(test_pack());
    ASSERT_EQ(valley.total_plant_capacity(), dangerous_cavern::world()->total_plant_capacity());
    for (const int radius : {8, 12}) {
        auto config = tuning();
        config.radii.prefetch = radius;
        config.radii.retain = radius + 2;
        WorldPlay play{valley, nullptr, config, {}, dangerous_cavern::playable_bounds()};
        EXPECT_EQ(play.definition().plant_capacity(), valley.plant_capacity());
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

TEST(DangerousCavern, SnowySkylineIsVisibleFromBridgeAndCaveRoad) {
    const auto world = dangerous_cavern::load(test_pack());
    const auto road = dangerous_cavern::trail_waypoints();
    // Inspect the packed summit material and sightline from standing height.
    // A tall mountain hidden by a roof or the first row of trees doesn't count.
    const auto visible = [&](Vec3 eye, int x, int z) {
        const auto top = world.exterior_surface(x,z).height;
        if (top < 400) return false;
        const auto &material = world.materials()[world.material({x,top-1,z})];
        if (material.name != "cavern:snow" && material.name != "cavern:glacial-ice") return false;
        const Vec3 to = Vec3{x+.5F,static_cast<float>(top)+1.F,z+.5F} * kWorldVoxelSize;
        const auto direction = normalized(to-eye);
        for (float d=.3F; d<length(to-eye)-1.F; d+=.2F) {
            const auto p = (eye + direction*d) / kWorldVoxelSize;
            if (world.materials()[world.material({int(p.x),int(p.y),int(p.z)})].visible) return false;
        }
        return true;
    };
    for (const auto i : {1U, 7U, 10U, 12U}) {
        SCOPED_TRACE(i);
        const auto eye = road[i] + kWorldEyeOffset;
        int count = 0;
        for (const auto [x,z] : {std::pair{1770,1242}, {1932,1410}, {2040,1554},
                                 {1583,1636}, {1730,1792}, {1527,1510}})
            if (x > eye.x/kWorldVoxelSize || z > eye.z/kWorldVoxelSize)
                count += visible(eye,x,z);
        EXPECT_GE(count, 1);
    }
}

TEST(DangerousCavern, ValleyBranchesWalkBothWays) {
    WorldPlay play{dangerous_cavern::load(test_pack()), nullptr, tuning(), {},
                   dangerous_cavern::playable_bounds()};
    ASSERT_TRUE(settle(play));
    const auto walk = [&](Vec3 waypoint) {
        const auto delta = [&] { auto v = waypoint-play.position(); v.y = 0.F; return v; };
        for (int i = 0; i < 3000 && lengthSquared(delta()) > .3F*.3F; ++i) {
            play.pump();
            play.tick(MotorInput{.direction=normalized(delta())*std::min(1.F,.32F+length(delta()))});
            if (i%16 == 0) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        ASSERT_LT(lengthSquared(delta()), .3F*.3F) << "toward " << waypoint.x << ", "
            << waypoint.z << " at " << play.position().x << ", " << play.position().y << ", "
            << play.position().z;
        EXPECT_NEAR(play.position().y, waypoint.y, 1.F);
    };
    const auto roundTrip = [&](std::span<const Vec3> path) {
        play.teleport(path.front()+Vec3{0,.15F,0});
        ASSERT_TRUE(settle(play));
        for (const auto p : path) ASSERT_NO_FATAL_FAILURE(walk(p));
        for (auto it=path.rbegin();it!=path.rend();++it) ASSERT_NO_FATAL_FAILURE(walk(*it));
    };
    roundTrip(dangerous_cavern::den_waypoints());
    roundTrip(dangerous_cavern::coast_waypoints());
    const std::array porch{dangerous_cavern::coast_waypoints().back(),
                           Vec3{732.5F,132.F,1046.5F}*kWorldVoxelSize,
                           Vec3{732.5F,132.F,1052.5F}*kWorldVoxelSize,
                           Vec3{732.5F,132.F,1060.5F}*kWorldVoxelSize};
    roundTrip(porch);
    roundTrip(dangerous_cavern::alpine_waypoints());
    roundTrip(dangerous_cavern::bell_waypoints());
    roundTrip(dangerous_cavern::flume_waypoints());
}

TEST(DangerousCavern, RoguesDenOnlyTargetsOtherActiveFightersInsideTheChalk) {
    using namespace dangerous_cavern;
    using namespace dangerous_cavern::den_combat;
    using namespace birch_demo;
    WorldPlay play{dangerous_cavern::load(test_pack()), nullptr, tuning(), {},
                   dangerous_cavern::playable_bounds()};
    ASSERT_TRUE(settle(play));
    const auto centre = dangerous_cavern::den_waypoints().back();
    play.teleport(centre);
    ASSERT_TRUE(settle(play));
    const auto attacker = play.spawn_mortal_entity(centre-Vec3{2,0,0}, {0.F,100.F,100.F});
    ASSERT_TRUE(attacker);
    ASSERT_TRUE(play.step_actor_motor(*attacker, {}));
    const auto opponent = play.spawn_mortal_entity(centre+Vec3{2,0,0}, {0.F,100.F,100.F});
    ASSERT_TRUE(opponent);
    ASSERT_TRUE(play.step_actor_motor(*opponent, {}));
    const std::array active{*attacker, *opponent};
    std::vector<HitBox> boxes;
    append_opponents(play,active[0],active,boxes);
    ASSERT_EQ(boxes.size(),1U);
    EXPECT_EQ(boxes.front().entity,*opponent);
    const auto &bounds = boxes.front().start;
    EXPECT_NEAR(bounds.max.x - bounds.min.x, 2.F * MotorConfig{}.radius, .0001F);
    EXPECT_NEAR(bounds.max.y - bounds.min.y, MotorConfig{}.standing_height, .0001F);
    ASSERT_TRUE(play.relocate_actor(*attacker,centre-Vec3{.3F,0,0}));
    const DangerousItems weapons(play, starter_item_positions(), {}, {}, true, {}, false, {}, {},
        {.active = [&](EntityHandle actor) { return actor==*attacker; },
         .attackTargets = [&](EntityHandle actor) -> DangerousItems::Targets {
             if (!participant(play,actor)) return {};
             return [&,actor]() -> std::span<const HitBox> {
                 boxes.clear();
                 append_opponents(play,actor,active,boxes);
                 return boxes;
             };
         }});
    const auto slot = grant_starter_weapon(play,*attacker,Discipline::melee);
    const auto request = weapons.request_for_slot(play,*attacker,slot);
    ASSERT_TRUE(request && play.set_equipped_world_item(*attacker,EquipmentSlot::main_hand,request->item));
    ASSERT_TRUE(play.use_world_item(*attacker,{request->item,Vec3{1,0,0},WorldItemAction::primary}));
    for (int i=0;i<60;++i) play.tick({});
    EXPECT_LT(play.entity_health(*opponent).value_or(100.F),100.F);
    EXPECT_FLOAT_EQ(play.entity_health(*attacker).value_or(0.F),100.F);
    boxes.clear();
    ASSERT_TRUE(play.relocate_actor(*opponent,centre+Vec3{0,0,-10}));
    append_opponents(play,active[0],active,boxes);
    append_opponents(play,*opponent,active,boxes);
    EXPECT_TRUE(boxes.empty());
}

TEST(DangerousCavern, PackedCaveApproachKeepsASingleStepLane) {
    const auto world = dangerous_cavern::load(test_pack());
    const auto trail = dangerous_cavern::trail_waypoints();
    ASSERT_GE(trail.size(), 7U);
    const auto spur = trail.last(7);
    // Include the whole graded strip through the bends. The ordinary motor
    // test aims at the centre and can steer around teeth on the inside edge.
    constexpr int radius = 4;
    std::map<std::pair<int, int>, int> lane;
    for (std::size_t i = 1; i < spur.size(); ++i) {
        const auto a = spur[i - 1] / kWorldVoxelSize, b = spur[i] / kWorldVoxelSize;
        const Vec3 along{b.x - a.x, 0.F, b.z - a.z};
        const auto x0 = static_cast<int>(std::min(a.x, b.x)) - radius;
        const auto x1 = static_cast<int>(std::max(a.x, b.x)) + radius;
        const auto z0 = static_cast<int>(std::min(a.z, b.z)) - radius;
        const auto z1 = static_cast<int>(std::max(a.z, b.z)) + radius;
        for (int z = z0; z <= z1; ++z)
            for (int x = x0; x <= x1; ++x) {
                const Vec3 p{static_cast<float>(x) + .5F - a.x, 0.F,
                             static_cast<float>(z) + .5F - a.z};
                const auto t = std::clamp(dot(p, along) / lengthSquared(along), 0.F, 1.F);
                if (lengthSquared(p - along * t) <= radius * radius + .01F)
                    lane.emplace(std::pair{x, z}, world.ground_height(x, z));
            }
    }
    ASSERT_GT(lane.size(), 1300U);
    for (const auto &[cell, y] : lane) {
        const auto [x, z] = cell;
        SCOPED_TRACE(::testing::Message() << "approach cell " << x << ", " << z);
        ASSERT_TRUE(world.materials()[world.material({x, y - 1, z})].solid);
        for (int dy = 0; dy < 6; ++dy) {
            const auto &above = world.materials()[world.material({x, y + dy, z})];
            EXPECT_FALSE(above.solid || above.liquid) << "height " << y + dy;
        }
        for (auto [dx, dz] :
             {std::pair{1, 0}, std::pair{0, 1}, std::pair{1, 1}, std::pair{1, -1}}) {
            const auto next = lane.find({x + dx, z + dz});
            if (next != lane.end())
                EXPECT_LE(std::abs(y - next->second), 1) << "toward " << x + dx << ", " << z + dz;
        }
    }
    // A stale bounding rectangle truncated the hillside blend at z=1590,
    // making a 36-cell wall a few metres from the last bend.
    for (int x = 1828; x <= 1848; ++x)
        EXPECT_LT(std::abs(world.ground_height(x, 1591) - world.ground_height(x, 1590)), 7) << x;
}

void verify_trail_budget(std::size_t budgetMiB, bool expectPressure) {
    // Headless motor tests skip render packing. Exercise the real worker,
    // publication and retirement code, replacing only the GPU allocations.
    struct Meter final : ColumnVisuals {
        std::map<ColumnCoord, std::size_t> allocations;
        std::size_t live{}, peak{};
        ColumnCoord observer{}, atPeak{};
        void begin_terrain_column(ColumnCoord key, std::size_t count) override {
            const auto bytes = count * sizeof(DrawVertex);
            ASSERT_TRUE(allocations.emplace(key, bytes).second);
            live += bytes;
            if (live > peak) {
                peak = live;
                atPeak = observer;
            }
        }
        void upload_terrain_section(ColumnCoord, std::span<const DrawVertex>, Vec3, float) override {}
        void publish_terrain_column(ColumnCoord) override {}
        void remove_terrain_column(ColumnCoord key) noexcept override {
            const auto found = allocations.find(key);
            if (found != allocations.end()) {
                live -= found->second;
                allocations.erase(found);
            }
        }
    } meter;
    // Standard detail on the outdoor client, including its two retained rings.
    constexpr std::size_t MiB = 1024U * 1024U;
    auto config = tuning();
    config.radii = {1, 4, 6};
    config.spawn_visual_radius = 4;
    config.workers = 4;
    config.pending_columns = 8;
    config.resident_bytes = 640 * MiB;
    config.gpu_bytes = budgetMiB * MiB;
    config.upload_bytes = 2 * MiB;
    const auto world = dangerous_cavern::load(test_pack());
    PhysicsWorld physics;
    const auto trail = dangerous_cavern::trail_waypoints();
    {
        ColumnRuntime stream(world, dangerous_cavern::playable_bounds(), physics, &meter, config);
        // Load every crossed column in order. Isolated spawn previews never
        // accumulate the retained detail behind a player on the move.
        const auto visit = [&](Vec3 feet) {
            const auto p = feet / kWorldVoxelSize;
            const CellCoord cell{static_cast<int>(p.x), static_cast<int>(p.y), static_cast<int>(p.z)};
            if (columnOf(cell) == meter.observer)
                return;
            meter.observer = columnOf(cell);
            SCOPED_TRACE(::testing::Message() << "observer " << meter.observer.x << ',' << meter.observer.z);
            stream.update_observer(cell);
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(20);
            do {
                ASSERT_NO_THROW(stream.pump()) << "live=" << meter.live << " peak=" << meter.peak
                                               << " columns=" << meter.allocations.size();
                const auto stats = stream.stats();
                ASSERT_EQ(stats.gpu_bytes, meter.live);
                ASSERT_LE(meter.peak, config.gpu_bytes);
                if (!stats.pending_jobs && stream.ready_around(cell))
                    break;
                ASSERT_LT(std::chrono::steady_clock::now(), deadline) << "terrain failed to settle";
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            } while (true);
            ASSERT_TRUE(stream.collision_ready(meter.observer));
            ASSERT_TRUE(meter.allocations.contains(meter.observer));
        };
        const auto segment = [&](Vec3 from, Vec3 to) {
            const auto steps = std::max(1, static_cast<int>(std::ceil(length(to - from) / kWorldVoxelSize)));
            for (int i = 0; i <= steps; ++i)
                ASSERT_NO_FATAL_FAILURE(visit(from + (to - from) * (static_cast<float>(i) / static_cast<float>(steps))));
        };
        ASSERT_GE(trail.size(), 7U);
        for (std::size_t i = 1; i < trail.size(); ++i)
            ASSERT_NO_FATAL_FAILURE(segment(trail[i - 1], trail[i]));
        for (auto i = trail.size() - 1; i > trail.size() - 7; --i)
            ASSERT_NO_FATAL_FAILURE(segment(trail[i], trail[i - 1]));
        // Turn uphill at the fork and keep the lower trail in the retained
        // rings as the ice faces and cabins enter the detail radius.
        const auto climb = dangerous_cavern::alpine_waypoints();
        ASSERT_NO_FATAL_FAILURE(segment(trail[trail.size()-7],climb.front()));
        for (std::size_t i=1; i<climb.size(); ++i)
            ASSERT_NO_FATAL_FAILURE(segment(climb[i-1],climb[i]));
        if (expectPressure) {
            EXPECT_GT(stream.stats().pressure_evictions + stream.stats().pressure_deferrals, 0U);
        }
        std::cout << "Packed trail peak=" << meter.peak << " bytes at observer " << meter.atPeak.x << ','
                  << meter.atPeak.z << " loaded=" << stream.stats().loaded_columns
                  << " retired=" << stream.stats().retired_columns
                  << " evictions=" << stream.stats().pressure_evictions
                  << " deferrals=" << stream.stats().pressure_deferrals << '\n';
    }
    EXPECT_EQ(meter.live, 0U);
}

TEST(DangerousCavern, TrailGpuBudgetSurvivesPackedWalkAndBacktracking) {
    verify_trail_budget(512, false);
}

TEST(DangerousCavern, TrailRetiresColumnsUnderPressureWithoutLosingCollision) {
    // Brook 16 can finish with both retained rings under the standard
    // budget. Force pressure independently on exactly the same walk.
    verify_trail_budget(448, true);
}

TEST(DangerousCavern, PackedBridgesConnectToDryLandAndWaterMeetsTheBanks) {
    const auto world = dangerous_cavern::load(test_pack());
    struct Bridge { bool alongX; int axis,start,end,deck; };
    const std::array bridges{Bridge{false,1400,902,951,114},
                             Bridge{false,1334,888,940,114},
                             Bridge{true,1187,1524,1561,133},
                             Bridge{false,1984,1912,1956,326}};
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
    ASSERT_EQ(dark.size(), 5u);
    const auto shade = dark[0].entity;
    const auto bandit = dark[4].entity;
    EXPECT_EQ(encounters.name(dark[3].entity), "Night Shade");
    EXPECT_EQ(play.entities().get(dark[3].entity)->position, dangerous_cavern::night_shade_homes()[3]);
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
    ASSERT_EQ(encounters.hit_boxes(play).size(), 5u);
    EXPECT_NE(encounters.hit_boxes(play)[0].entity, shade);
    console.type("time set day");
    console.submit(clock, play.time(), false);
    schedule.sync(play, encounters, clock.calendar(play.time()), true);
    EXPECT_TRUE(encounters.hit_boxes(play).empty());
}

TEST(DangerousCavern, DarkForestNeedsABeamAndTheStarterTorchProvidesOne) {
    EXPECT_LT(dangerous_cavern::atmosphere_lighting(22.F).ambientGain, .05F);
    EXPECT_FLOAT_EQ(dangerous_cavern::atmosphere_lighting(12.F).ambientGain, 1.17F);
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

TEST(DangerousCavern, EveryLevelCostsTwiceAsMuchAndPreservesFractionalXp) {
    using dangerous_cavern::progression;
    constexpr std::array oldCosts{83.F,118.F,170.F,240.F,330.F,430.F,530.F,630.F,730.F};
    float threshold{};
    unsigned level=1;
    for (const float cost : oldCosts) {
        SCOPED_TRACE(level);
        const float required=cost*2.F;
        const auto before=progression(threshold+required-.25F);
        EXPECT_EQ(before.level,level);
        EXPECT_FLOAT_EQ(before.minimum,threshold);
        EXPECT_FLOAT_EQ(before.current,threshold+required-.25F);
        threshold+=required;
        EXPECT_FLOAT_EQ(before.next,threshold);
        ++level;
        EXPECT_EQ(progression(threshold).level,level);
    }
    EXPECT_EQ(progression(83.F).level,1U);
    EXPECT_EQ(progression(6522.F).level,10U);
}

TEST(DangerousCavern, ClassHealthStepsCompoundAndStartFull) {
    using dangerous_cavern::Discipline;
    const AttributeRange baseline{0.F, 100.F, 100.F};
    for (const auto &[discipline, expected] : std::array{
             std::pair{Discipline::magic, 100.F},
             std::pair{Discipline::ranged, 110.F},
             std::pair{Discipline::melee, 121.F}}) {
        const auto health = dangerous_cavern::discipline_health(baseline, discipline);
        EXPECT_FLOAT_EQ(health.minimum, baseline.minimum);
        EXPECT_FLOAT_EQ(health.initial, expected);
        EXPECT_FLOAT_EQ(health.maximum, expected);
    }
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
    EXPECT_TRUE(play.grant_player_experience(dangerous_cavern::levelTwoXp-*earned));
    EXPECT_EQ(play.entities().attribute(play.player_handle(), Attribute::experience), dangerous_cavern::levelTwoXp);
    ASSERT_NO_FATAL_FAILURE(walk(shade));
    EXPECT_TRUE(play.objectives().snapshot().empty());
}

TEST(DangerousCavern, ALoginOrCaveReturnCannotOptSomeoneIntoADuel) {
    using namespace dangerous_cavern;
    const auto ring = den_waypoints().back();
    const auto outside = flume_waypoints().back();
    ASSERT_TRUE(den_combat::inside(ring));
    ASSERT_FALSE(den_combat::inside(outside));
    EXPECT_EQ(reachable_place({1,0,ring},0,false,false).feet, outside);
    EXPECT_EQ(reachable_place({2,0,knockwater::spawn,0,0,ring},0,false,false).returnFeet, outside);
}

TEST(DangerousCavern, SoloPlacePersistsBothSidesOfTheTripWithoutXpOrStaleOverwrites) {
    using namespace dangerous_cavern;
    const auto path = std::filesystem::temp_directory_path() /
        ("birch-position-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".db");
    struct Cleanup {
        std::filesystem::path path;
        ~Cleanup() { std::error_code ignored; std::filesystem::remove(path, ignored); }
    } cleanup{path};
    SoloPlaceSave first{path}, stale{path};
    ASSERT_TRUE(first.readable());
    EXPECT_FALSE(first.place().area);
    EXPECT_TRUE(first.finish());
    EXPECT_FALSE(std::filesystem::exists(path)); // No gameplay before exit.
    const auto brook = cave_waypoints().back() + Vec3{.052F, .07F, -.083F};
    first.observe_brook(brook, 1.13F, -.48F);
    ASSERT_TRUE(first.finish());
    stale.observe_brook(starter_exit_waypoints().front(), 0.F, 0.F);
    EXPECT_FALSE(stale.finish());
    SoloPlaceSave entering{path};
    EXPECT_EQ(entering.place(), (LastPlace{1, 0, brook, 1.13F, -.48F}));
    const auto cave = knockwater::route[8] + Vec3{-.38F, .02F, .11F};
    entering.observe_cave(knockwater::spawn, 1.F, 0.F, 0);
    entering.observe_cave(cave, -2.465F, .3F, 1);
    ASSERT_TRUE(entering.finish());
    SoloPlaceSave below{path};
    EXPECT_EQ(reachable_place(below.place(), 0, false, false),
              (LastPlace{2, 1, cave, -2.465F, .3F, brook, 1.13F, -.48F}));
    below.observe_cave(knockwater::huntLanding, -1.F, 0.F, 5);
    ASSERT_TRUE(below.finish());
    SoloPlaceSave locked{path};
    const auto restored = reachable_place(locked.place(), 0, false, false);
    EXPECT_EQ(restored.feet, knockwater::checkpoints[1]);
    EXPECT_EQ(restored.checkpoint, 1U);
    EXPECT_EQ(restored.returnFeet, brook);
    locked.observe_brook(restored.returnFeet, restored.returnYaw, restored.returnPitch);
    ASSERT_TRUE(locked.finish());
    EXPECT_EQ(SoloPlaceSave{path}.place(), (LastPlace{1, 0, brook, 1.13F, -.48F}));

    SaveSlot slot{path};
    ASSERT_EQ(slot.replace(slot.read(1), {1, "malformed"}), SaveSlotStatus::ok);
    SoloPlaceSave invalid{path};
    EXPECT_FALSE(invalid.readable());
    invalid.observe_brook(brook, 1.F, 0.F);
    EXPECT_FALSE(invalid.finish());
    EXPECT_EQ(slot.read(1).snapshot->payload, "malformed");
}

TEST(DangerousCavern, SoloResumeStreamsDistantPosesBeforeRelocationAndKeepsTheReturnTrip) {
    using namespace dangerous_cavern;
    WorldPlay brook{dangerous_cavern::load(test_pack()), nullptr, tuning(), {}, playable_bounds(), {}, 1};
    WorldPlay cave{knockwater::load_pack(std::filesystem::path{BIRCH_CAVERN_DUNGEON_TEST_PACK}),
                   nullptr, tuning(), {}, knockwater::bounds, {}, 1};
    const auto relocate = [](WorldPlay &play, Vec3 feet) {
        ASSERT_TRUE(settle(play));
        const auto spawn = play.position();
        const auto cell = [](float n) { return static_cast<std::int64_t>(std::floor(n / kWorldVoxelSize)); };
        const CellCoord at{cell(feet.x), cell(feet.y), cell(feet.z)};
        play.stream_actor_positions(std::span{&feet, 1});
        const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(12);
        while (!play.terrain().ready_around(at) && std::chrono::steady_clock::now() < end) {
            play.pump();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        ASSERT_EQ(play.position(), spawn);
        ASSERT_TRUE(play.relocate_actor(play.player_handle(), feet));
        play.stream_actor_positions({});
        EXPECT_EQ(play.position(), feet);
        EXPECT_EQ(play.time(), 0U);
    };
    const auto back = cave_waypoints().back() + Vec3{0.F, .12F, 0.F};
    ASSERT_NO_FATAL_FAILURE(relocate(cave, knockwater::checkpoints[1]));
    ASSERT_NO_FATAL_FAILURE(relocate(brook, back));
    EXPECT_EQ(cave.transfer_player_to(brook), PlayerTransferResult::success);
    EXPECT_EQ(brook.position(), back);
}

TEST(DangerousCavern, StartingChoiceCanBeChangedByAConfirmedSelectionButNotAStaleWriter) {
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
    EXPECT_TRUE(dangerous_cavern::DisciplineSlot{path}.confirm(dangerous_cavern::Discipline::ranged));
    EXPECT_EQ(dangerous_cavern::DisciplineSlot{path}.choice(), dangerous_cavern::Discipline::ranged);
}

TEST(DangerousCavern, KeenStrikeSamplesBeforePaymentAndKeepsThePrime) {
    using namespace dangerous_cavern;
    WorldPlay play{dangerous_cavern::load(test_pack()), nullptr, tuning(), {}, playable_bounds()};
    ASSERT_TRUE(settle(play));
    DisciplineActions::ActorRules rules(play);
    for (const auto [stamina, expected] : std::array{std::pair{30U,1.5F}, std::pair{50U,1.5F},
             std::pair{51U,1.51F}, std::pair{75U,1.75F}, std::pair{100U,2.F}}) {
        const auto actor = play.spawn_mortal_entity(play.position(), {0.F,100.F,100.F});
        ASSERT_TRUE(actor);
        DisciplineActions warrior(play, *actor, Discipline::melee, rules);
        const auto pool = warrior.spec().resource;
        if (stamina < 100) ASSERT_TRUE(play.spend_ability_resource(*actor, pool, 100U - stamina));
        ASSERT_TRUE(play.use_ability(warrior.request()));
        play.tick({});
        EXPECT_EQ(warrior.resource()->current, stamina - 30U);
        EXPECT_FLOAT_EQ(warrior.sword_damage_scale(), expected);
        ASSERT_TRUE(play.restore_ability_resource(*actor,pool,20U));
        const auto attack = warrior.next_attack(birch_demo::DangerousItem::sword);
        ASSERT_TRUE(attack.swordProcs);
        EXPECT_FLOAT_EQ(attack.damageScale * HitProcs::criticalMultiplier, expected);
        EXPECT_FLOAT_EQ(warrior.sword_damage_scale(), expected);
        attack.afterSwordDamage();
        EXPECT_FALSE(warrior.armed());
    }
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
    std::array<ui::TimedStatusView, 3> statuses{};
    std::optional<app::ResourceMeter> meter;
    dangerous_cavern::populate_ability_vitals(discipline.view(), 0., discipline.resource(), statuses, meter);
    ASSERT_TRUE(meter);
    EXPECT_EQ(meter->label, "Flux");
    EXPECT_EQ(meter->pool.current, discipline.resource()->current);
    EXPECT_FLOAT_EQ(meter->fill.r, .72F);
    EXPECT_FLOAT_EQ(meter->fill.g, .48F);
    EXPECT_FLOAT_EQ(meter->fill.b, .96F);
    EXPECT_EQ(statuses.front().name, "Flux Stun");
    EXPECT_TRUE(discipline.cooldown_fraction());
    EXPECT_EQ(discipline.timers()[0].remaining, dangerous_cavern::wardDuration);
    EXPECT_GT(discipline.ward_pulse(.5F).gain, 0.F);
    for (unsigned i = 0; i < dangerous_cavern::second; ++i)
        play.tick({});
    EXPECT_EQ(discipline.timers()[0].remaining, dangerous_cavern::wardDuration - dangerous_cavern::second);
    EXPECT_FALSE(dangerous_cavern::ward_stunned(play,*enemy));
    const auto before = play.health();
    EXPECT_TRUE(play.apply_entity_hit(*enemy,play.player_handle(),Attribute::health,-7.F));
    EXPECT_EQ(play.health(), before);
    EXPECT_FALSE(discipline.armed());
    EXPECT_EQ(discipline.timers()[0].remaining, 0U);
    EXPECT_TRUE(discipline.cooldown_fraction()); // The buff is gone; its hotbar cooldown is not.
    play.tick({}); // Deliver the queued HitAbsorbed to the ability dispatcher.
    EXPECT_TRUE(dangerous_cavern::ward_stunned(play,*enemy));
    const auto other = play.spawn_mortal_entity(play.position()+Vec3{1.F,0,0}, {0.F,50.F,50.F});
    ASSERT_TRUE(other);
    EXPECT_TRUE(play.apply_entity_hit(*other,play.player_handle(),Attribute::health,-7.F));
    EXPECT_FALSE(dangerous_cavern::ward_stunned(play,*other));
    EXPECT_EQ(play.health(), before-7.F);
    for (unsigned i=1; i<dangerous_cavern::second; ++i) play.tick({});
    EXPECT_TRUE(dangerous_cavern::ward_stunned(play,*enemy));
    play.tick({});
    EXPECT_FALSE(dangerous_cavern::ward_stunned(play,*enemy));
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
    const auto glow = play.world_spotlight(play.eye(),{0,0,1});
    ASSERT_TRUE(glow);
    EXPECT_FLOAT_EQ(glow->light.radius, 3.5F);
    EXPECT_LT(glow->light.radius, torchRadius / 3.F);
    EXPECT_LT(glow->light.color.z, .8F);
    EXPECT_GT(glow->light.color.z, glow->light.color.x);
    play.tick({}, {}, ItemUseRequest{owned->item,Vec3{0,0,1}});
    ASSERT_TRUE(play.item_cast());
    EXPECT_EQ(play.item_cast()->completes-play.item_cast()->started,wandCastTicks);
    ASSERT_TRUE(play.set_equipped_world_item({}));
    EXPECT_FALSE(attrs->effective<bool>(lit).value());
    EXPECT_FALSE(play.item_cast());
    EXPECT_FALSE(play.world_spotlight(play.eye(), {0,0,1}));
}

TEST(DangerousCavern, WandlightUsesTheCrystalTintAndLeavesTheProjectileBright) {
    using namespace birch_demo;
    using namespace dangerous_cavern;
    WorldPlay play{dangerous_cavern::load(test_pack()), nullptr, tuning(), {}, playable_bounds()};
    ASSERT_TRUE(settle(play));
    const DangerousItems items(play, DangerousItems::Placements{}, {}, {}, true, dungeonWeaponVariants, false);
    for (const auto &variant : dungeonWeaponVariants) {
        if (variant.base != DangerousItem::wand) continue;
        SCOPED_TRACE(variant.name);
        const auto handle = play.grant_world_item(variant.id);
        ASSERT_TRUE(handle && play.set_equipped_world_item(*handle));
        EXPECT_FALSE(play.world_spotlight(play.eye(), {0,0,1}));
        play.tick({}, {}, ItemUseRequest{*handle, {}, WorldItemAction::secondary});
        const auto glow = play.world_spotlight(play.eye(), {0,0,1});
        ASSERT_TRUE(glow && variant.boltLight);
        EXPECT_FLOAT_EQ(glow->light.radius, 3.5F);
        EXPECT_EQ(glow->light.color, dangerous_item_detail::wandlight(variant.accent).color);
        EXPECT_LT(length(glow->light.color), length(variant.boltLight->color) * .4F);
        EXPECT_LT(glow->light.radius, variant.boltLight->radius);
        ASSERT_TRUE(play.set_equipped_world_item(std::nullopt));
        EXPECT_FALSE(play.world_spotlight(play.eye(), {0,0,1}));
    }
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

TEST(DangerousCavern, FocusCurvesAndCommittedHitsUseTheSameTransferablePool) {
    using namespace dangerous_cavern;
    EXPECT_EQ(bow_focus_procs(0).critical.basisPoints, 0U);
    EXPECT_EQ(bow_focus_procs(25).critical.basisPoints, 750U);
    EXPECT_EQ(bow_focus_procs(50).critical.basisPoints, 1500U);
    EXPECT_EQ(bow_focus_procs(100).critical.basisPoints, 3000U);
    const auto pack=test_pack();
    WorldPlay town{dangerous_cavern::load(pack), nullptr, tuning(), {}, dangerous_cavern::playable_bounds()};
    WorldPlay cave{dangerous_cavern::load(pack), nullptr, tuning(), {}, dangerous_cavern::playable_bounds()};
    DisciplineActions before(town,Discipline::ranged), after(cave,Discipline::ranged);
    ASSERT_TRUE(settle(town));
    ASSERT_TRUE(settle(cave));
    ASSERT_TRUE(before.resource());
    EXPECT_EQ(before.resource()->current,50U);
    EXPECT_FALSE(town.spend_ability_resource(town.player_handle(),before.spec().resource,51U));
    EXPECT_FALSE(town.spend_ability_resource(town.player_handle(),before.spec().resource,0U));
    EXPECT_EQ(before.resource()->current,50U);
    for (unsigned i=0;i<2U*second;++i) {
        town.tick({});
        before.recover_points();
        before.recover_points(); // One point per fifth of a second, even on duplicate calls.
    }
    EXPECT_EQ(before.resource()->current,60U);
    before.on_attack_avoided();
    EXPECT_EQ(before.resource()->current,68U);
    const auto enemy=town.spawn_mortal_entity(town.position()+Vec3{1.F,0,0},{0.F,50.F,50.F});
    ASSERT_TRUE(enemy);
    ASSERT_TRUE(town.apply_entity_hit(*enemy,town.player_handle(),Attribute::health,-2.F));
    town.tick({});
    EXPECT_EQ(before.resource()->current,56U);
    ASSERT_EQ(town.transfer_player_to(cave),PlayerTransferResult::success);
    EXPECT_EQ(after.resource()->current,56U);
    const auto arrow=after.next_attack(birch_demo::DangerousItem::bow);
    ASSERT_TRUE(arrow.bowProcs);
    EXPECT_EQ(arrow.bowProcs->critical.basisPoints,1680U);
    for (unsigned i=0;i<20;++i) after.on_attack_avoided();
    EXPECT_EQ(after.resource()->current,100U);
}

TEST(DangerousCavern, WarriorBlocksAtFullStaminaButNotWhenEmpty) {
    using namespace dangerous_cavern;
    EXPECT_FALSE(stamina_block_chance(0).succeeds(0));
    EXPECT_TRUE(stamina_block_chance(100).succeeds(0xffffffffU));
    EXPECT_TRUE(stamina_block_chance(50).succeeds(0x7fffffffU));
    EXPECT_FALSE(stamina_block_chance(50).succeeds(0x80000000U));
    ShieldRollStream left,right;
    bool block=false, fail=false;
    for (unsigned i=0;i<12;++i) {
        const auto result=left.attempt(50);
        EXPECT_EQ(result,right.attempt(50));
        block|=result;
        fail|=!result;
    }
    EXPECT_TRUE(block && fail);

    WorldPlay play{dangerous_cavern::load(test_pack()), nullptr, tuning(), {}, dangerous_cavern::playable_bounds()};
    ASSERT_TRUE(settle(play));
    DisciplineActions warrior(play,Discipline::melee);
    auto rolls=std::make_shared<ShieldRollStream>();
    StarterShield shield(play,false,warrior.spec().resource,rolls);
    const auto item=play.grant_world_item(StarterShield::id);
    ASSERT_TRUE(item);
    ASSERT_TRUE(play.set_equipped_world_item(StarterShield::slot,*item));
    const auto enemy=play.spawn_mortal_entity(play.position()+Vec3{1.F,0,0},{0.F,50.F,50.F});
    ASSERT_TRUE(enemy);
    EXPECT_EQ(warrior.resource()->current,100U);
    const auto raise=[&] {
        const auto req=shield.request(play);
        ASSERT_TRUE(req);
        play.tick({}, {}, req);
        ASSERT_TRUE(shield.raised(play));
    };
    ASSERT_NO_FATAL_FAILURE(raise());
    const auto startHp=play.health();
    ASSERT_TRUE(play.apply_entity_hit(*enemy,play.player_handle(),Attribute::health,-3.F));
    EXPECT_EQ(play.health(),startHp);
    EXPECT_FALSE(shield.raised(play));
    for (unsigned n=0;n<9;++n) {
        ASSERT_TRUE(play.apply_entity_hit(*enemy,play.player_handle(),Attribute::health,-1.F));
        play.tick({});
    }
    EXPECT_EQ(warrior.resource()->current,0U);
    for (unsigned n=0;n<150U;++n) {
        play.tick({});
        warrior.recover_points();
    }
    EXPECT_EQ(warrior.resource()->current,0U);
    ASSERT_NO_FATAL_FAILURE(raise());
    ASSERT_TRUE(play.apply_entity_hit(*enemy,play.player_handle(),Attribute::health,-3.F));
    EXPECT_EQ(play.health(),startHp-12.F);
    play.tick({});
    EXPECT_FALSE(shield.raised(play));
    EXPECT_FALSE(warrior.next_attack(birch_demo::DangerousItem::sword).swordProcs);
}

TEST(DangerousCavern, MageRecoversOneManaEveryFifthOfASecond) {
    using namespace dangerous_cavern;
    WorldPlay play{dangerous_cavern::load(test_pack()), nullptr, tuning(), {}, dangerous_cavern::playable_bounds()};
    ASSERT_TRUE(settle(play));
    DisciplineActions mage(play, Discipline::magic);
    while (play.time() % second != 0) play.tick({});
    ASSERT_TRUE(play.spend_ability_resource(play.player_handle(), mage.spec().resource, resourceCap));
    const auto advance = [&](unsigned ticks) {
        for (unsigned i = 0; i < ticks; ++i) {
            play.tick({});
            mage.recover_points();
            mage.recover_points(); // Calling twice on one simulation tick must not double recovery.
        }
    };
    advance(second / 5U - 1U);
    EXPECT_EQ(mage.resource()->current, 0U);
    advance(1);
    EXPECT_EQ(mage.resource()->current, 1U);
    advance(3U * second / 5U);
    EXPECT_EQ(mage.resource()->current, 4U);
    EXPECT_TRUE(mage.allows_primary(birch_demo::DangerousItem::wand));
    advance(20U * second - 4U * second / 5U - 1U);
    EXPECT_EQ(mage.resource()->current, 99U);
    advance(1);
    EXPECT_EQ(mage.resource()->current, resourceCap);
    advance(second);
    EXPECT_EQ(mage.resource()->current, resourceCap);
}

TEST(DangerousCavern, EmberOnlyArmsOnConfirmedImpactAndBurstsOnceAt120Ticks) {
    using namespace dangerous_cavern;
    EmberBursts bursts;
    const Vec3 at{1,3,5};
    const EntityHandle caster{1,1};
    for (const auto status : {HitStatus::clear, HitStatus::invalid, HitStatus::outside,
                              HitStatus::unavailable, HitStatus::target, HitStatus::blocked})
        bursts.land(caster,{.status=status,.point=at},{0,-1,0},41);
    unsigned hits{};
    auto burst = [&](auto actor, Vec3 center) {
        EXPECT_EQ(actor,caster);
        EXPECT_LT(length(center-at),.04F);
        ++hits;
    };
    bursts.tick(160,burst);
    EXPECT_EQ(hits,0U);
    DrawList scene;
    std::optional<PointLight> light;
    bursts.draw(scene,{},160,0.F,light);
    ASSERT_TRUE(light);
    const auto fuseVertices=scene.vertices.size();
    EXPECT_GT(fuseVertices,0U);
    bursts.tick(161,burst);
    EXPECT_EQ(hits,2U);
    scene.vertices.clear();
    bursts.draw(scene,{},166,0.F,light);
    EXPECT_GT(scene.vertices.size(),fuseVertices);
    bursts.tick(161,burst);
    bursts.tick(222,burst);
    EXPECT_EQ(hits,2U);
    scene.vertices.clear();
    bursts.draw(scene,{},222,0.F,light);
    EXPECT_TRUE(scene.vertices.empty());
}

TEST(DangerousCavern, EmberBoltDealsItsOwnHitThenTenOnlyOnceAcrossMultipleRegions) {
    using namespace dangerous_cavern;
    using namespace birch_demo;
    WorldPlay play{dangerous_cavern::load(test_pack()), nullptr, tuning(), {}, dangerous_cavern::playable_bounds()};
    ASSERT_TRUE(settle(play));
    const auto actor = play.player_handle();
    const auto point = play.eye()+Vec3{0,0,1.1F};
    const auto dummy = play.spawn_mortal_entity(point,{0,100,100});
    ASSERT_TRUE(dummy);
    const Vec3 half{.2F,.24F,.2F};
    const std::array boxes{HitBox{*dummy,0,{point-half,point+half}},HitBox{*dummy,1,{point-half,point+half}}};
    auto targets = [&] { return std::span<const HitBox>{boxes}; };
    EmberBursts bursts;
    GrowthTick impact{};
    DangerousItems::ActorCombat combat{};
    combat.onVariantContact = [&](auto source, auto id, const PointHit &hit, Vec3 incoming) {
        EXPECT_EQ(id,dungeonWeaponIds[0]);
        EXPECT_EQ(hit.entity,dummy);
        EXPECT_EQ(source,actor);
        impact = play.time();
        bursts.land(source,hit,incoming,impact);
    };
    const DangerousItems items(play,DangerousItems::Placements{},targets,{},true,dungeonWeaponVariants,
                               false,{},{},std::move(combat));
    const auto wand = play.grant_world_item(dungeonWeaponIds[0]);
    ASSERT_TRUE(wand && play.set_equipped_world_item(*wand));
    play.tick({}, {}, ItemUseRequest{*wand,Vec3{0,0,1}});
    for (unsigned i=0; i<90 && !impact; ++i) play.tick({});
    ASSERT_NE(impact,0U);
    ASSERT_EQ(play.entity_health(*dummy),85.F);
    ASSERT_TRUE(play.set_equipped_world_item(std::nullopt));
    while (play.time() < impact + 130) {
        play.tick({});
        bursts.advance(play,targets,[&](auto source, auto target) { return source==actor && target==*dummy; });
        EXPECT_EQ(play.entity_health(*dummy),play.time() < impact+120 ? 85.F : 75.F);
    }
}

TEST(DangerousCavern, MagePaysOnlyForLaunchedBoltsAndWandlightStaysFree) {
    using namespace dangerous_cavern;
    using namespace birch_demo;
    WorldPlay play{dangerous_cavern::load(test_pack()), nullptr, tuning(), {}, dangerous_cavern::playable_bounds()};
    ASSERT_TRUE(settle(play));
    play.enable_sound(991);
    DisciplineActions mage(play,Discipline::magic);
    const DangerousItems items(play,DangerousItems::Placements{}, {},
        [&](DangerousItem kind) { return mage.next_attack(kind); },true,{},false,{},mage.wand_cast_policy());
    const auto wand=play.grant_world_item("danger_wand");
    ASSERT_TRUE(wand);
    ASSERT_TRUE(play.set_equipped_world_item(*wand));
    const AbilityId testDrain{900};
    ASSERT_TRUE(play.register_ability({testDrain,0U,AbilityCost{mage.spec().resource,96U}}));
    ASSERT_TRUE(play.grant_ability(play.player_handle(),testDrain));
    play.tick({}, {}, {}, {}, WorldInteractionFallback::none,AbilityRequest{play.player_handle(),testDrain});
    ASSERT_EQ(mage.resource()->current,4U);
    EXPECT_TRUE(mage.allows_primary(DangerousItem::wand));
    const auto countSounds=[&] {
        int count=0;
        while(const auto event=play.sound_facts()->pop())
            if (event->cue==SoundCue::gameAction1) ++count;
        return count;
    };
    const auto aim=Vec3{1,0,0};
    play.tick({}, {}, ItemUseRequest{*wand,aim});
    ASSERT_TRUE(play.item_cast());
    EXPECT_EQ(play.item_cast()->completes-play.item_cast()->started,dangerous_item_detail::wandCastTicks);
    EXPECT_EQ(mage.resource()->current,4U);
    for (unsigned n=0;n<dangerous_item_detail::wandCastTicks;++n) play.tick({});
    EXPECT_EQ(mage.resource()->current,0U);
    EXPECT_FALSE(play.game_projectiles().empty());
    EXPECT_EQ(countSounds(),1);
    EXPECT_FALSE(mage.allows_primary(DangerousItem::wand));
    play.tick({}, {}, ItemUseRequest{*wand,{},WorldItemAction::secondary});
    EXPECT_EQ(mage.resource()->current,0U);
    const auto attrs=play.world_item_attributes(*wand);
    ASSERT_TRUE(attrs);
    EXPECT_TRUE(attrs->effective<bool>(dangerous_item_detail::lit).value_or(false));
    for (unsigned n=0;n<65U;++n) play.tick({});
    // Even bypassing the app's pre-cast check cannot fire a dry bolt or play its sound.
    play.tick({}, {}, ItemUseRequest{*wand,aim});
    for (unsigned n=0;n<110U;++n) play.tick({});
    EXPECT_EQ(mage.resource()->current,0U);
    EXPECT_TRUE(play.game_projectiles().empty());
    EXPECT_EQ(countSounds(),0);
}

TEST(DangerousCavern, HeldScimitarRepeatsOnItsOwnCycleAndPreservesHeavySwing) {
    using namespace birch_demo;
    using namespace dangerous_cavern;
    WorldPlay play{dangerous_cavern::load(test_pack()), nullptr, tuning(), {}, playable_bounds()};
    ASSERT_TRUE(settle(play));
    const DangerousItems items(play, DangerousItems::Placements{}, {}, {}, true, dungeonWeaponVariants, false);
    const auto &blade = dungeonWeaponVariants[static_cast<std::size_t>(DungeonWeapon::scimitar)];
    const auto handle = play.grant_world_item(blade.id);
    ASSERT_TRUE(handle && play.set_equipped_world_item(*handle));
    const auto stats = held_item_stats(play,items,blade.slot);
    ASSERT_TRUE(stats);
    EXPECT_EQ(stats->rows[0].value, "41.4");
    EXPECT_EQ(stats->rows[1].value, "3.42 m");
    EXPECT_EQ(stats->rows[2].value, "450 ms");
    const Vec3 aim{-1.F,0.F,0.F};
    const ItemUseRequest press{*handle,aim,WorldItemAction::primary,ItemInputPhase::press};
    birch::app::HeldPrimaryClick click;
    click.press(play,press);
    play.tick({}, {}, press);
    ASSERT_TRUE(play.item_cast());
    const auto start = play.item_cast()->started;
    EXPECT_EQ(play.item_cast()->completes, start + 10);
    std::vector<GrowthTick> contacts;
    for (unsigned i = 0; i < 120; ++i) {
        play.tick({}, {}, click.repeat(play,aim));
        const auto use = items.last_use(play.player_handle());
        if (use && use->tick == play.time()) contacts.push_back(use->tick - start);
    }
    EXPECT_EQ(contacts, (std::vector<GrowthTick>{10,64,118}));
    EXPECT_FALSE(click.release(aim));
    for (unsigned i = 0; i < 75; ++i) play.tick({}, {}, click.repeat(play,aim));
    const auto last = items.last_use(play.player_handle());
    ASSERT_TRUE(last);
    EXPECT_EQ(last->tick, start + 118);
    const ItemUseRequest heavy{*handle,aim,WorldItemAction::secondary};
    click.press(play,heavy);
    EXPECT_FALSE(click.repeat(play,aim));
    play.tick({}, {}, heavy);
    ASSERT_TRUE(play.item_cast());
    const auto heavyStart = play.item_cast()->started;
    EXPECT_EQ(play.item_cast()->completes, heavyStart + 38);
    for (unsigned i = 0; i < 107; ++i) play.tick({}, {}, heavy);
    EXPECT_FALSE(play.item_cast());
    play.tick({}, {}, heavy);
    ASSERT_TRUE(play.item_cast());
    EXPECT_EQ(play.item_cast()->started, heavyStart + 108);
}

TEST(DangerousCavern, EquippedLongbowDrawMatchesStatsAndFiresOneStrongerArrow) {
    using namespace birch_demo;
    using namespace dangerous_cavern;
    for (bool bullseye : {false,true}) {
        SCOPED_TRACE(bullseye);
        WorldPlay play{dangerous_cavern::load(test_pack()), nullptr, tuning(), {}, playable_bounds()};
        ASSERT_TRUE(settle(play));
        const auto position = play.position() + Vec3{-2.1F,0.F,0.F};
        const auto target = play.spawn_mortal_entity(position,{0.F,200.F,200.F});
        ASSERT_TRUE(target);
        const std::array boxes{HitBox{*target,0,{position+Vec3{-.28F,.05F,-.28F},
                                                position+Vec3{.28F,1.80F,.28F}}}};
        DisciplineActions ranger(play, Discipline::ranged);
        const DangerousItems items(play, DangerousItems::Placements{},
            [&] { return std::span<const HitBox>{boxes}; },
            [&](DangerousItem kind) {
                auto shot = ranger.next_attack(kind);
                if (!bullseye) shot.bowProcs = HitProcs{}; // Exclude random Focus crits.
                return shot;
            }, true, dungeonWeaponVariants, false);
        const auto &bow = dungeonWeaponVariants[static_cast<std::size_t>(DungeonWeapon::longbow)];
        const auto handle = play.grant_world_item(bow.id);
        ASSERT_TRUE(handle && play.set_equipped_world_item(*handle));
        if (bullseye)
            play.tick({}, {}, {}, {}, WorldInteractionFallback::none, ranger.request());
        const auto stats = held_item_stats(play,items,bow.slot,1.F,false,ranger.bow_damage_scale());
        ASSERT_TRUE(stats);
        EXPECT_EQ(stats->rows[0].value, bullseye ? "40.5" : "27");
        EXPECT_EQ(stats->rows[1].value, "600 ms");
        EXPECT_EQ(stats->rows[2].value, "39 m");
        const auto aim = position + Vec3{0.F,1.4F,0.F} - play.eye();
        play.tick({}, {}, ItemUseRequest{*handle,aim,WorldItemAction::primary,ItemInputPhase::press});
        ASSERT_TRUE(play.item_cast());
        EXPECT_EQ(play.item_cast()->completes - play.item_cast()->started,72U);
        for (unsigned i = 0; i < 48; ++i) play.tick({});
        const auto pose = items.held(play,bow.slot);
        ASSERT_TRUE(pose && pose->bowNocked);
        EXPECT_GT(pose->bowDraw,.5F);
        EXPECT_LT(pose->bowDraw,1.F);
        for (unsigned i = 0; i < 26; ++i) play.tick({});
        EXPECT_TRUE(play.game_projectiles().empty());
        play.tick({}, {}, ItemUseRequest{*handle,aim,WorldItemAction::primary,ItemInputPhase::release});
        const auto shots = play.game_projectiles();
        ASSERT_EQ(shots.size(),1U);
        EXPECT_NEAR(length(shots.front().velocity),bullseye ? 85.5F : 28.5F,.03F);
        for (unsigned i = 0; i < 20; ++i) play.tick({});
        const auto health = play.entities().health(*target);
        ASSERT_TRUE(health);
        EXPECT_FLOAT_EQ(*health, bullseye ? 159.5F : 173.F);
    }
}

TEST(DangerousCavern, BullseyeAndKeenStrikeUseTheOrdinaryWeapons) {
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
        ASSERT_EQ(focus->name,path == Discipline::ranged ? "Shortbow" : "Sword");
        EXPECT_EQ(birch_demo::dangerous_item_named(focus->name),kind);
        EXPECT_EQ(items.slot_name(birch_demo::firstDangerousItemSlot + static_cast<std::size_t>(kind)),focus->name);
        play.tick({},pickupAim);
        const auto owned = play.world_item_request(dangerous_item_spec(kind).id);
        ASSERT_TRUE(owned);
        ASSERT_TRUE(play.set_equipped_world_item(owned->item));
        play.teleport(origin);
        ASSERT_TRUE(settle(play));
        play.tick({}, {}, {}, {}, WorldInteractionFallback::none, discipline.request());
        ASSERT_TRUE(discipline.armed());
        ASSERT_TRUE(discipline.resource());
        EXPECT_EQ(discipline.resource()->current, (path == Discipline::ranged ? 50U : 100U) - discipline.spec().cost);
        EXPECT_EQ(discipline.spec().resourceName, path == Discipline::melee ? "Stamina" : "Focus");
        const Vec3 aim = enemyPosition+Vec3{0.F,1.4F,0.F}-play.eye();
        if (path == Discipline::ranged) {
            EXPECT_FLOAT_EQ(discipline.bow_damage_scale(),1.5F);
            play.tick({}, {}, ItemUseRequest{owned->item,aim,WorldItemAction::primary,ItemInputPhase::press});
            ASSERT_TRUE(play.item_cast());
            EXPECT_EQ(play.item_cast()->completes-play.item_cast()->started,48U);
            for (int i = 0; i < 51; ++i) play.tick({});
            EXPECT_TRUE(discipline.armed());
            play.tick({}, {}, ItemUseRequest{owned->item,aim,WorldItemAction::primary,ItemInputPhase::release});
            const auto shots = play.game_projectiles();
            ASSERT_EQ(shots.size(),1U);
            EXPECT_NEAR(length(shots.front().velocity),57.F,.03F);
            EXPECT_EQ(shots.front().acceleration, Vec3{});
            EXPECT_TRUE(shots.front().light);
            EXPECT_FLOAT_EQ(discipline.bow_damage_scale(),1.F);
            for (int i = 0; i < 27; ++i) play.tick({});
            const auto afterImpact = play.entities().health(*target);
            ASSERT_TRUE(afterImpact);
            EXPECT_FLOAT_EQ(*afterImpact,173.F);
            for (unsigned i = 0; i < 3U*dangerous_cavern::second; ++i) play.tick({});
            EXPECT_EQ(play.entities().health(*target),*afterImpact);
            const auto ordinary = discipline.next_attack(kind);
            EXPECT_FALSE(ordinary.projectileLight);
            EXPECT_FLOAT_EQ(ordinary.arrowFlight.speed,19.F);
            EXPECT_FLOAT_EQ(ordinary.arrowFlight.acceleration.y,-2.8F);
            ASSERT_TRUE(ordinary.bowProcs);
            EXPECT_EQ(ordinary.bowProcs->critical.basisPoints,600U);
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
            EXPECT_FLOAT_EQ(*after,128.F);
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

TEST(DangerousCavern, OldCutConnectsTheCabinAndMillTrailOnFoot) {
    WorldPlay play{dangerous_cavern::load(test_pack()), nullptr, tuning(), {}, dangerous_cavern::playable_bounds()};
    const auto point=[](int x,int z){return Vec3{static_cast<float>(x)+.5F,0,static_cast<float>(z)+.5F}*kWorldVoxelSize;};
    play.teleport(dangerous_cavern::wood_troll_clearing()+Vec3{0,.04F,0});
    ASSERT_TRUE(settle(play));
    for (const auto goal : {point(1111,701),point(1079,740),point(1060,782),
        point(1051,782),point(1060,782),point(1108,827),point(1145,831),point(1144,838),
        point(1145,831),point(1170,837),point(1185,881),point(1185,939),point(1200,1002),
        point(1265,1103),point(1364,1157),point(1467,1182),point(1520,1187)}) {
        const auto delta=[&]{auto d=goal-play.position(); d.y=0; return d;};
        for (int n=0;n<9500 && lengthSquared(delta())>.28F*.28F;++n) {
            play.pump();
            play.tick(MotorInput{.direction=normalized(delta())*std::min(1.F,.34F+length(delta()))});
            if (n%16==0) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        ASSERT_LT(lengthSquared(delta()),.28F*.28F) << "goal " << goal.x*3 << ',' << goal.z*3
            << " blocked at " << play.position().x*3 << ',' << play.position().y*3 << ',' << play.position().z*3;
    }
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

TEST(DangerousCavern, LevelUpIsTransientAndQuietOnJoinAndReconnect) {
    dangerous_cavern::LevelUp effects;
    WorldSoundFacts sounds{1};
    EXPECT_FALSE(effects.observe(1, 7, 0, true, &sounds, {}));
    EXPECT_FALSE(effects.observe(7, 7, 5, false, &sounds, {}));
    EXPECT_FALSE(effects.active(35));
    EXPECT_FALSE(sounds.pop());
    EXPECT_TRUE(effects.observe(7, 9, 40, false, &sounds, {}));
    EXPECT_TRUE(effects.active(89));
    const auto cue = sounds.pop();
    ASSERT_TRUE(cue);
    EXPECT_EQ(cue->gameCue, dangerous_cavern::encounter_cue_id(dangerous_cavern::EncounterSound::level));
    EXPECT_FALSE(sounds.pop());
    EXPECT_FALSE(effects.active(40+4*kWorldTicksPerSecond));
    EXPECT_TRUE(effects.observe(9, 10, 540, false, nullptr, {}));
    EXPECT_FALSE(effects.observe(9, 10, 550, true, &sounds, {}));
    EXPECT_FALSE(effects.active(580));
    EXPECT_FALSE(sounds.pop());
}

TEST(DangerousCavern, LevelBonusesUseEachClassBaseWithoutCompounding) {
    using namespace dangerous_cavern;
    EXPECT_FLOAT_EQ(level_scale(progression(0.F).level),1.F);
    EXPECT_FLOAT_EQ(level_scale(progression(levelTwoXp).level),1.1F);
    const auto level=progression(levelThresholds[2]).level;
    ASSERT_EQ(level,3U);
    EXPECT_FLOAT_EQ(level_scale(level),1.2F);
    EXPECT_FLOAT_EQ(level_scale(progression(326100.F).level),1.9F);
    EXPECT_FLOAT_EQ(level_maximum_health(discipline_health({},Discipline::magic),level),120.F);
    EXPECT_FLOAT_EQ(level_maximum_health(discipline_health({},Discipline::ranged),level),132.F);
    EXPECT_FLOAT_EQ(level_maximum_health(discipline_health({},Discipline::melee),level),145.2F);
}

TEST(DangerousCavern, LevelDamageStacksOnceWithWeaponsAndKeepsMobsUnchanged) {
    using namespace dangerous_cavern;
    using namespace birch_demo;
    PlayerContent content;
    content.experience=experienceRange;
    WorldPlay play{dangerous_cavern::load(test_pack()), nullptr, tuning(), content,
                   dangerous_cavern::playable_bounds()};
    ASSERT_TRUE(settle(play));
    const auto enemyPosition=play.position()+Vec3{-2.1F,0.F,0.F};
    const auto target=play.spawn_mortal_entity(enemyPosition,{0.F,200.F,200.F});
    ASSERT_TRUE(target);
    const std::array boxes{HitBox{*target,0,{enemyPosition+Vec3{-.28F,.05F,-.28F},
                                            enemyPosition+Vec3{.28F,1.80F,.28F}}}};
    const DangerousItems items(play,dangerous_cavern::starter_item_positions(),[&]{return std::span<const HitBox>{boxes};},
        [&](DangerousItem kind) { return scale_weapon_attack(play,kind); },true,{},false);
    const auto wand=play.grant_world_item("danger_wand");
    ASSERT_TRUE(wand);
    ASSERT_TRUE(play.set_equipped_world_item(*wand));
    ASSERT_TRUE(play.grant_player_experience(levelThresholds[2]));
    EXPECT_FLOAT_EQ(combat_scale(play),1.2F);
    const auto card=held_item_stats(play,items,firstDangerousItemSlot);
    ASSERT_TRUE(card);
    EXPECT_EQ(card->rows.front().value,"14.4");
    const auto supperCard=held_item_stats(play,items,firstDangerousItemSlot,1.F,true);
    ASSERT_TRUE(supperCard);
    EXPECT_EQ(supperCard->rows.front().value,"16.6");
    const auto aim=enemyPosition+Vec3{0.F,1.4F,0.F}-play.eye();
    play.tick({}, {}, ItemUseRequest{*wand,aim});
    for (unsigned n=0;n<80U;++n) play.tick({});
    const auto hp=play.entities().health(*target);
    ASSERT_TRUE(hp);
    const float actual=200.F-*hp;
    EXPECT_TRUE(std::abs(actual-14.4F)<.001F||std::abs(actual-21.6F)<.001F) << actual;
    EXPECT_FLOAT_EQ(play.entities().attributeRange(*target,Attribute::health)->maximum,200.F);

    DangerousItems::AttackModifier special{
        .damageScale=1.5F,
        .onHit=EffectDefinition{"test:burn","Burning",Attribute::health,1.F,360U,-3.F,120U},
        .swordProcs=HitProcs{.critical={HitProcChance::certain}}};
    const auto scaled=scale_weapon_attack(play,DangerousItem::bow,special);
    EXPECT_FLOAT_EQ(scaled.damageScale,1.8F);
    ASSERT_TRUE(scaled.onHit);
    EXPECT_FLOAT_EQ(scaled.onHit->periodicDelta,-3.F); // One stable, refreshable status.
    ASSERT_TRUE(scaled.swordProcs);
    EXPECT_EQ(scaled.swordProcs->critical.basisPoints,HitProcChance::certain);
    EXPECT_FLOAT_EQ(scale_weapon_attack(play,DangerousItem::healingPotion).damageScale,1.F);
}


TEST(DangerousCavern, HealthLevelSyncPreservesWoundsAndUsesSavedExperience) {
    using namespace dangerous_cavern;
    const auto warrior = discipline_health({},Discipline::melee);
    PlayerContent content;
    content.health=warrior;
    content.experience=AttributeRange{0.F,experienceRange.maximum,levelTwoXp};
    WorldPlay play{dangerous_cavern::load(test_pack()),nullptr,tuning(),content,
                   dangerous_cavern::playable_bounds()};
    ASSERT_TRUE(settle(play));
    ASSERT_TRUE(sync_level_health(play,warrior));
    EXPECT_FLOAT_EQ(play.maximum_health(),133.1F);
    EXPECT_FLOAT_EQ(play.health(),play.maximum_health());
    ASSERT_TRUE(play.change_entity_health(play.player_handle(),-18.F));
    ASSERT_TRUE(play.grant_player_experience(levelThresholds[2]-levelTwoXp));
    ASSERT_TRUE(sync_level_health(play,warrior));
    EXPECT_FLOAT_EQ(play.maximum_health(),145.2F);
    EXPECT_FLOAT_EQ(play.maximum_health()-play.health(),18.F);
    ASSERT_TRUE(sync_level_health(play,warrior));
    EXPECT_FLOAT_EQ(play.maximum_health()-play.health(),18.F);
}

} // namespace

TEST(DangerousCavern, IncomingHitMarksOnlyConfirmedHostileHealthLoss) {
    using namespace birch;
    EntityRegistry registry;
    const auto player=registry.spawn({{0,0,0}});
    const auto attacker=registry.spawn({{2,0,0}});
    dangerous_cavern::IncomingHit incoming;
    EXPECT_FALSE(incoming.record(registry,{player,attacker,Attribute::health,-5.F},player,9));
    EXPECT_FALSE(incoming.record(registry,{attacker,player,Attribute::health,0.F},player,9));
    EXPECT_FALSE(incoming.record(registry,{attacker,player,Attribute::health,4.F},player,9));
    EXPECT_FLOAT_EQ(incoming.opacity(9),0.F);
    ASSERT_TRUE(incoming.record(registry,{attacker,player,Attribute::health,-5.F},player,10));
    EXPECT_GT(incoming.opacity(10),.65F);
    using Side=dangerous_cavern::IncomingHit::Side;
    EXPECT_EQ(incoming.side({0,1,0},{0,0,1}),Side::right);
    EXPECT_EQ(incoming.side({0,1,0},{-1,0,0}),Side::back);
    EXPECT_LT(incoming.opacity(26),incoming.opacity(10));
    EXPECT_FLOAT_EQ(incoming.damage(),5.F);
    EXPECT_GT(incoming.opacity(35),.65F);
    ASSERT_TRUE(incoming.record(registry,{attacker,player,Attribute::health,-2.F},player,22));
    EXPECT_FLOAT_EQ(incoming.damage(),7.F);
    ASSERT_TRUE(incoming.record(registry,{attacker,player,Attribute::health,-4.F},player,58));
    EXPECT_FLOAT_EQ(incoming.damage(),4.F);
    EXPECT_FLOAT_EQ(incoming.opacity(150),0.F);
}

TEST(DangerousCavern, EnemyHitsAllowQuarterWiderGrazesWithoutEnlargingArmorOrIgnoringCover) {
    using namespace dangerous_cavern;
    const EntityHandle enemy{7, 1};
    const auto trace = [](const HitBox &box, float x, float y, RayQuery terrain = {}) {
        return cast_point({x, y, -3.F}, {x, y, 3.F}, HitTime::snapshot, terrain, std::span{&box, 1U});
    };
    const auto bramble = TrainingGround::hit_region(enemy, {});
    EXPECT_EQ(trace(bramble, .64F, .4F).status, HitStatus::target);
    EXPECT_EQ(trace(bramble, .66F, .4F).status, HitStatus::clear);
    const auto troll = WoodTroll::hit_region(enemy, {});
    EXPECT_EQ(trace(troll, .79F, 1.F).status, HitStatus::target);
    EXPECT_EQ(trace(troll, .81F, 1.F).status, HitStatus::clear);
    RayQuery cover;
    cover.hit = RayHit{{}, {.79F, 1.F, -2.F}, {0.F, 0.F, -1.F}, 1.F};
    EXPECT_EQ(trace(troll, .79F, 1.F, cover).status, HitStatus::blocked);

    std::vector<HitBox> targets;
    knockwater::append_hit_regions(targets, enemy, knockwater::Species::shade, {}, {1,0,0}, 0, 0.F);
    ASSERT_EQ(targets.size(), 1U);
    EXPECT_EQ(trace(targets.front(), .34F, 1.F).status, HitStatus::target);
    EXPECT_EQ(trace(targets.front(), .36F, 1.F).status, HitStatus::clear);
    knockwater::append_hit_regions(targets, enemy, knockwater::Species::knock, {}, {1,0,0}, 0, 0.F);
    ASSERT_TRUE(targets.back().blocker);
    EXPECT_NEAR(targets.back().start.max.z, .76F, .0001F);
    EXPECT_NEAR(targets.front().start.max.x, .35F, .0001F);
}

TEST(DangerousCavern, CombatHitPolicyRoutesEligibilityAlertsAndNoDoubleCredit) {
    using namespace birch;
    using namespace dangerous_cavern;
    PlayerContent content;
    content.experience = experienceRange;
    WorldPlay play{dangerous_cavern::load(test_pack()), nullptr, tuning(), content,
                   dangerous_cavern::playable_bounds()};
    ASSERT_TRUE(settle(play));

    birch_demo::DangerousEncounters overworld{play, std::span<const Vec3>{}};
    const auto shades = night_shade_homes();
    overworld.set_standalone_actors(play, shades, highwayman_home());
    ASSERT_FALSE(overworld.hit_boxes(play).empty());
    const EntityHandle nightEnemy = overworld.hit_boxes(play).front().entity;
    const auto raw = overworld.hit_boxes(play).front().start;
    std::vector<HitBox> targets;
    const auto checkOverworld = [&] {
        const auto boxes = overworld_hit_boxes(play, overworld, {}, {}, targets);
        ASSERT_FALSE(boxes.empty());
        const auto &hit = boxes.front().start;
        EXPECT_NEAR(hit.max.x - hit.min.x, 1.25F * (raw.max.x - raw.min.x), .0001F);
        EXPECT_NEAR(hit.max.y - hit.min.y, 1.25F * (raw.max.y - raw.min.y), .0001F);
    };
    checkOverworld();
    checkOverworld();

    auto wait_column = [&](Vec3 target) {
        const auto col = columnOf(CellCoord{
            static_cast<int>(std::floor(target.x / kWorldVoxelSize)),
            static_cast<int>(std::floor(target.y / kWorldVoxelSize)),
            static_cast<int>(std::floor(target.z / kWorldVoxelSize)),
        });
        const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(15);
        while ((!play.ready() || !play.terrain().collision_ready(col)) && std::chrono::steady_clock::now() < end) {
            play.pump();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return play.ready() && play.terrain().collision_ready(col);
    };

    TrainingGround training;
    const auto trainHome = training_home();
    ASSERT_TRUE(trainHome.has_value());
    play.teleport(*trainHome + Vec3{2.5F, 1.5F, 0.F});
    ASSERT_TRUE(wait_column(*trainHome));
    training.synchronize(play, WorldCalendar{1U, 1U, 10U, 0U, 10.F}, true);
    const auto trainBox = training.hit_box(play);
    ASSERT_TRUE(trainBox.has_value());
    const EntityHandle trainingEnemy = trainBox->entity;

    WoodTroll troll;
    play.teleport(wood_troll_clearing() + Vec3{2.5F, 1.5F, 0.F});
    ASSERT_TRUE(wait_column(wood_troll_clearing()));
    troll.synchronize(play, WorldCalendar{1U, 1U, 10U, 0U, 10.F}, true);
    const auto trollBox = troll.hit_box(play);
    ASSERT_TRUE(trollBox.has_value());
    const EntityHandle trollEnemy = trollBox->entity;

    const auto ineligibleOpt = play.spawn_mortal_entity(play.position() + Vec3{3.F, 0.F, 0.F}, {0.F, 20.F, 20.F});
    ASSERT_TRUE(ineligibleOpt.has_value());
    const EntityHandle ineligible = *ineligibleOpt;

    CombatHitPolicy policy;
    policy.bind_targets({&overworld, &training, &troll});
    // Attaching twice must not double-credit a single hit.
    policy.attach(play, true);
    policy.attach(play, true);

    EXPECT_TRUE(policy.is_eligible_target(trainingEnemy));
    EXPECT_TRUE(policy.is_eligible_target(trollEnemy));
    EXPECT_TRUE(policy.is_eligible_target(nightEnemy));
    EXPECT_FALSE(policy.is_eligible_target(ineligible));
    EXPECT_FALSE(policy.is_eligible_target(play.player_handle()));

    const auto xp = [&] {
        return play.entities().attribute(play.player_handle(), Attribute::experience).value_or(0.F);
    };
    const float initialXp = xp();

    // Confirmed hit on training enemy awards actual applied damage XP once.
    ASSERT_TRUE(play.apply_entity_hit(play.player_handle(), trainingEnemy, Attribute::health, -7.F));
    play.tick({});
    EXPECT_FLOAT_EQ(xp() - initialXp, 7.F);

    // Confirmed hit on wood troll awards actual applied damage XP once.
    ASSERT_TRUE(play.apply_entity_hit(play.player_handle(), trollEnemy, Attribute::health, -9.F));
    play.tick({});
    EXPECT_FLOAT_EQ(xp() - initialXp, 16.F);

    // Confirmed hit on night enemy awards actual applied damage XP once.
    ASSERT_TRUE(play.apply_entity_hit(play.player_handle(), nightEnemy, Attribute::health, -5.F));
    play.tick({});
    EXPECT_FLOAT_EQ(xp() - initialXp, 21.F);

    // Ineligible target, zero-damage hit, healing, and non-player attacker award 0 XP.
    ASSERT_TRUE(play.apply_entity_hit(play.player_handle(), ineligible, Attribute::health, -6.F));
    (void)play.apply_entity_hit(play.player_handle(), nightEnemy, Attribute::health, 0.F);
    (void)play.apply_entity_hit(play.player_handle(), nightEnemy, Attribute::health, 4.F);
    ASSERT_TRUE(play.apply_entity_hit(trollEnemy, nightEnemy, Attribute::health, -3.F));
    play.tick({});
    EXPECT_FLOAT_EQ(xp() - initialXp, 21.F);

    // Clamped damage (requesting more than remaining health) awards only actual applied delta.
    const auto beforeClamp = play.entities().attribute(nightEnemy, Attribute::health);
    ASSERT_TRUE(beforeClamp.has_value());
    const float remaining = *beforeClamp;
    ASSERT_GT(remaining, 0.F);
    ASSERT_TRUE(play.apply_entity_hit(play.player_handle(), nightEnemy, Attribute::health, -(remaining + 50.F)));
    play.tick({});
    EXPECT_FLOAT_EQ(xp() - initialXp, 21.F + remaining);
}

TEST(DangerousCavern, CombatHitPolicyUsesActualDamageInKnockwater) {
    using namespace birch;
    using namespace dangerous_cavern;
    PlayerContent content;
    content.experience = experienceRange;
    WorldPlay play{knockwater::load_pack(std::filesystem::path{BIRCH_CAVERN_DUNGEON_TEST_PACK}),
                   nullptr, tuning(), content};
    play.teleport(knockwater::camps[0] + Vec3{-5.F, 0, 0});
    ASSERT_TRUE(settle(play));

    knockwater::ExpeditionState state;
    const std::array party{play.player_handle()};
    knockwater::Combat cave{play, state, [&] { return std::span{party}; },
                            [](EntityHandle) { return knockwater::PlayerId{1}; }, {}};
    cave.step();
    const auto boxes = cave.hit_boxes();
    ASSERT_FALSE(boxes.empty());
    const EntityHandle guard = boxes.front().entity;
    EXPECT_EQ(cave.name(guard), "Slate Skipper");
    const auto ineligibleOpt = play.spawn_mortal_entity(play.position() + Vec3{2.F, 0.F, 0.F}, {0.F, 20.F, 20.F});
    ASSERT_TRUE(ineligibleOpt.has_value());
    const EntityHandle ineligible = *ineligibleOpt;

    CombatHitPolicy policy;
    policy.bind_targets({.expedition = &cave});
    policy.attach(play, true);

    EXPECT_TRUE(policy.is_eligible_target(guard));
    EXPECT_FALSE(policy.is_eligible_target(ineligible));

    const auto xp = [&] {
        return play.entities().attribute(play.player_handle(), Attribute::experience).value_or(0.F);
    };
    const float initialXp = xp();
    ASSERT_TRUE(play.apply_entity_hit(play.player_handle(), guard, Attribute::health, -11.F));
    ASSERT_TRUE(play.apply_entity_hit(play.player_handle(), ineligible, Attribute::health, -11.F));
    play.tick({});
    EXPECT_FLOAT_EQ(xp() - initialXp, 11.F);
    ASSERT_TRUE(play.apply_entity_hit(play.player_handle(), guard, Attribute::health, -1000.F));
    play.tick({});
    EXPECT_FLOAT_EQ(xp() - initialXp, knockwater::profile(knockwater::Species::skipper).health);
}

TEST(DangerousCavern, ActorSwordAndKeenStrikeAwardOnlyAttackerExperience) {
    using namespace dangerous_cavern;
    using namespace birch_demo;
    WorldPlay play{dangerous_cavern::load(test_pack()), nullptr, tuning(), {}, playable_bounds()};
    ASSERT_TRUE(settle(play));
    const auto feet = play.position();
    const auto enemy = feet + Vec3{-2.1F, 0.F, 0.F};
    const auto warrior = play.spawn_mortal_entity(feet, {0.F, 121.F, 121.F});
    const auto partner = play.spawn_mortal_entity(feet + Vec3{0.F, 0.F, .6F}, {0.F, 121.F, 121.F});
    ASSERT_TRUE(warrior && partner);
    ASSERT_TRUE(play.attach_actor_experience(*warrior, experienceRange));
    ASSERT_TRUE(play.attach_actor_experience(*partner, experienceRange));
    const std::array shadeHomes{enemy};
    DangerousEncounters encounters{play, std::span<const Vec3>{}};
    encounters.set_standalone_actors(play, shadeHomes);
    const auto boxes = encounters.hit_boxes(play);
    ASSERT_EQ(boxes.size(), 1U);
    const auto shade = boxes.front().entity;
    const auto accepts = [&](EntityHandle actor) { return actor == *warrior || actor == *partner; };
    CombatHitPolicy hits;
    hits.bind_targets({&encounters});
    hits.attach(play, true, accepts);
    DisciplineActions::ActorRules disciplines(play);
    DisciplineActions melee(play, *warrior, Discipline::melee, disciplines);
    DisciplineActions other(play, *partner, Discipline::melee, disciplines);
    const DangerousItems weapons(play, starter_item_positions(), [&] { return encounters.hit_boxes(play); },
        {}, true, {}, false, {}, {},
        {.active = accepts, .modifyAttack = [&](EntityHandle actor, DangerousItem kind) {
            return scale_weapon_attack(play, actor, kind, (actor == *warrior ? melee : other).next_attack(kind));
        }});
    const auto slot = grant_starter_weapon(play, *warrior, Discipline::melee);
    const auto request = weapons.request_for_slot(play, *warrior, slot);
    ASSERT_TRUE(request && play.set_equipped_world_item(*warrior, EquipmentSlot::main_hand, request->item));
    ASSERT_TRUE(play.use_ability(melee.request()));
    play.tick({});
    EXPECT_TRUE(melee.armed());
    EXPECT_FALSE(other.armed());
    EXPECT_EQ(other.resource()->current, resourceCap);

    const auto initialHealth = play.entity_health(shade);
    const auto eye = play.actor_eye(*warrior);
    ASSERT_TRUE(initialHealth && eye);
    const auto aim = enemy + Vec3{0.F, 1.4F, 0.F} - *eye;
    ASSERT_TRUE(play.use_world_item(*warrior, {request->item, aim, WorldItemAction::secondary}));
    for (unsigned tick = 0; tick < dangerous_item_detail::heavySwordWindup + 1; ++tick)
        play.tick({});
    const auto damage = *initialHealth - play.entity_health(shade).value_or(0.F);
    EXPECT_GT(damage, 0.F);
    EXPECT_EQ(play.entities().attribute(*warrior, Attribute::experience), damage);
    EXPECT_EQ(play.entities().attribute(*partner, Attribute::experience), 0.F);
    EXPECT_FALSE(melee.armed());
    EXPECT_FALSE(other.armed());
}

TEST(DangerousCavern, WandCastPolicyDoesNotChargeOrPlaySoundWhenLaunchFails) {
    using namespace birch;
    using namespace dangerous_cavern;
    using namespace birch_demo;
    WorldPlay play{dangerous_cavern::load(test_pack()), nullptr, tuning(), {}, dangerous_cavern::playable_bounds()};
    ASSERT_TRUE(settle(play));
    play.enable_sound(992);
    DisciplineActions mage(play, Discipline::magic);
    const DangerousItems items(play, DangerousItems::Placements{}, {},
        [&](DangerousItem kind) { return mage.next_attack(kind); }, true, {}, false, {}, mage.wand_cast_policy());
    const auto wand = play.grant_world_item("danger_wand");
    ASSERT_TRUE(wand);
    ASSERT_TRUE(play.set_equipped_world_item(*wand));
    const auto manaBefore = mage.resource()->current;
    ASSERT_GE(manaBefore, wandManaPerBolt);

    // Clear any prior sound facts.
    while (play.sound_facts()->pop()) {}

    // Trigger wand primary without aim: launch_projectile is not invoked / fails to launch.
    play.tick({}, {}, ItemUseRequest{*wand, std::nullopt, WorldItemAction::primary});
    for (GrowthTick t = 0; t < dangerous_item_detail::wandCastTicks + 4U; ++t)
        play.tick({});

    EXPECT_EQ(mage.resource()->current, manaBefore);
    EXPECT_TRUE(play.game_projectiles().empty());
    bool playedWandCue = false;
    while (auto cue = play.sound_facts()->pop()) {
        if (cue->cue == SoundCue::gameAction1)
            playedWandCue = true;
    }
    EXPECT_FALSE(playedWandCue);
}

TEST(DangerousCavern, DamagePotionFollowsSoloAndPartyTransfersWithoutRestartingTheDose) {
    using namespace birch;
    using namespace birch_demo;
    WorldPlay brook{dangerous_cavern::load(test_pack()), nullptr, tuning(), {},
                    dangerous_cavern::playable_bounds()};
    WorldPlay cave{dangerous_cavern::load(test_pack()), nullptr, tuning(), {},
                   dangerous_cavern::playable_bounds()};
    ASSERT_TRUE(settle(brook));
    ASSERT_TRUE(settle(cave));
    const auto solo = std::make_shared<DangerousItems::DamageBoost>();
    const DangerousItems::ActorCombat policy{.active = [](EntityHandle) { return true; },
                                             .localBoost = solo};
    DangerousItems source(brook, DangerousItems::Placements{}, {}, {}, true, {}, false, {}, {}, policy);
    DangerousItems target(cave, DangerousItems::Placements{}, {}, {}, true, {}, false, {}, {}, policy);
    const auto guest = brook.spawn_mortal_entity(brook.position(), {});
    const auto arrival = cave.spawn_mortal_entity(cave.position(), {});
    ASSERT_TRUE(guest && arrival);
    const auto drink = [&](EntityHandle actor) {
        const auto potion = brook.grant_world_item(actor, dangerous_item_spec(DangerousItem::damagePotion).id);
        ASSERT_TRUE(potion && brook.set_equipped_world_item(actor, EquipmentSlot::main_hand, *potion));
        ASSERT_TRUE(brook.use_world_item(actor, ItemUseRequest{*potion}));
        brook.tick({});
        EXPECT_FALSE(brook.owns_world_item(actor, *potion));
    };
    drink(brook.player_handle());
    for (unsigned i = 0; i < 2 * kWorldTicksPerSecond; ++i)
        brook.tick({});
    drink(*guest);
    const auto soloLeft = solo->remaining(brook.time());
    const auto guestBoost = source.actor_damage_boost(*guest);
    const auto guestLeft = guestBoost.remaining(brook.time());
    EXPECT_GT(guestLeft, soloLeft);
    EXPECT_NEAR(source.damage_boost_seconds(brook), 10.F, .02F);

    ASSERT_EQ(brook.transfer_actor_to(*guest, cave, *arrival), PlayerTransferResult::success);
    auto &arrived = target.actor_damage_boost(*arrival);
    arrived = guestBoost;
    arrived.rebase(brook.time(), cave.time());
    source.retire_actor(*guest);
    ASSERT_EQ(brook.transfer_player_to(cave), PlayerTransferResult::success);
    solo->rebase(brook.time(), cave.time());
    EXPECT_EQ(arrived.remaining(cave.time()), guestLeft);
    EXPECT_EQ(solo->remaining(cave.time()), soloLeft);
    for (GrowthTick i = 0; i < soloLeft; ++i)
        cave.tick({});
    EXPECT_FLOAT_EQ(target.damage_boost_seconds(cave), 0.F);
    EXPECT_EQ(arrived.remaining(cave.time()), guestLeft - soloLeft);
    ASSERT_EQ(cave.transfer_player_to(brook), PlayerTransferResult::success);
    solo->rebase(cave.time(), brook.time());
    EXPECT_FLOAT_EQ(source.damage_boost_seconds(brook), 0.F);
}
