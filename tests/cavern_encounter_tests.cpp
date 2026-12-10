#include "../games/dangerous_cavern/dungeon_encounters.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <ranges>
#include <set>
#include <thread>

namespace {
using namespace birch;
using namespace birch_demo;
using namespace dangerous_cavern;
using namespace std::chrono_literals;

ColumnRuntimeConfig cavern_encounter_config() {
    ColumnRuntimeConfig config;
    config.radii.prefetch = 2;
    config.radii.retain = 3;
    config.column_bytes = 48U * 1024U * 1024U;
    return config;
}

bool settle(WorldPlay &play) {
    const auto timeout = std::chrono::steady_clock::now() + 15s;
    while (!play.ready() && std::chrono::steady_clock::now() < timeout) {
        play.pump();
        std::this_thread::sleep_for(1ms);
    }
    return play.ready();
}

TEST(CavernEncounters, FourIndependentGroupsWithSuperiorCounterpartsAndNoPortalGuards) {
    WorldPlay play(WorldDefinition{dungeon::scene()}, nullptr, cavern_encounter_config());
    DangerousEncounters combat(play, std::span<const Vec3>{});
    DungeonEncounters encounters(play, combat);
    ASSERT_TRUE(settle(play));
    std::set<std::uint32_t> identities;
    float priorHealth = 0.F;
    for (std::size_t room = 0; room < dungeon_rosters::all.size(); ++room) {
        SCOPED_TRACE(room);
        std::set<dangerous_dungeon::Mob> normal, superior;
        const auto roster = dungeon_rosters::all[room];
        ASSERT_EQ(encounters.guards(room).size(), roster.size());
        float roomHealth = 0.F;
        for (std::size_t i = 0; i < roster.size(); ++i) {
            const auto &spec = roster[i];
            const auto guard = encounters.guards(room)[i];
            const auto *entity = play.entities().get(guard);
            ASSERT_NE(entity, nullptr);
            EXPECT_TRUE(identities.insert(guard.index).second);
            (spec.superior ? superior : normal).insert(spec.kind);
            EXPECT_EQ(combat.name(guard).starts_with("Superior "), spec.superior);
            const auto hp = play.entities().health(guard);
            ASSERT_TRUE(hp);
            roomHealth += *hp;
            EXPECT_EQ(entity->position, spec.feet);
            EXPECT_LT(entity->position.x, dungeon::roomFive.min.x);
        }
        EXPECT_EQ(normal, superior);
        EXPECT_GT(roomHealth, priorHealth);
        priorHealth = roomHealth;
        EXPECT_FALSE(encounters.cleared(play, room));
    }
    EXPECT_TRUE(encounters.guards(dungeon_rosters::all.size()).empty());
    EXPECT_FALSE(encounters.cleared(play, dungeon_rosters::all.size()));

    // One remaining Superior keeps exactly its own chest locked. Normal night
    // despawns must not retire authored guards or satisfy the clear proof.
    const auto first = encounters.guards(0);
    ASSERT_TRUE(play.change_entity_health(first.front(), -1000.F));
    play.tick({});
    EXPECT_EQ(encounters.remaining(play, 0), 1U);
    combat.set_standalone_actors(play, {});
    EXPECT_TRUE(play.entities().alive(first.back()));
    ASSERT_TRUE(play.change_entity_health(first.back(), -1000.F));
    play.tick({});
    EXPECT_TRUE(encounters.cleared(play, 0));
    EXPECT_FALSE(encounters.cleared(play, 1));
}

TEST(CavernEncounters, AuthoredGuardFootprintsAreDrySupportedAndClear) {
    const auto scene = dungeon::scene();
    for (const auto roster : dungeon_rosters::all) {
        for (const auto &guard : roster) {
            SCOPED_TRACE(::testing::Message() << guard.feet.x << "," << guard.feet.y << "," << guard.feet.z);
            // A giant's .72 m foot probe needs support outside the center
            // voxel and 3 m of vertical clearance for its head and armor.
            const bool giant = guard.kind == dangerous_dungeon::Mob::giant;
            const int clearance = giant ? 10 : 6, halfWidth = giant ? 2 : 1;
            const auto axis = [](float metres) {
                return static_cast<std::int64_t>(std::floor(metres / kWorldVoxelSize));
            };
            const CellCoord cell{axis(guard.feet.x), axis(guard.feet.y+.10F), axis(guard.feet.z)};
            for (int dx = -halfWidth; dx <= halfWidth; ++dx) {
                for (int dz = -halfWidth; dz <= halfWidth; ++dz) {
                    const auto x = cell.x + dx, z = cell.z + dz;
                    EXPECT_TRUE(scene->materials()[scene->material({x,cell.y-1,z})].solid);
                    for (int dy = 0; dy < clearance; ++dy)
                        EXPECT_EQ(scene->material({x,cell.y+dy,z}), MaterialId{});
                }
            }
        }
    }
}

TEST(CavernEncounters, InhibitedGuardCannotWindUpCastOrDealContactDamage) {
    WorldPlay play(WorldDefinition{dungeon::scene()}, nullptr, cavern_encounter_config());
    DangerousEncounters combat(play, std::span<const Vec3>{});
    const auto guardians = combat.add_room(play, std::span{dungeon_rosters::rootHall}.first(1));
    const auto body = guardians.front();
    ASSERT_TRUE(settle(play));
    play.teleport(dungeon::at(42,61,82));
    ASSERT_TRUE(settle(play));
    bool frozen = true;
    combat.set_action_inhibited([&](const WorldPlay &, EntityHandle actor) { return frozen && actor == body; });
    const float full = play.health();
    for (int tick = 0; tick < 260; ++tick) {
        play.tick({});
        combat.step(play);
        EXPECT_TRUE(play.game_projectiles().empty());
    }
    ASSERT_EQ(play.aggro_target(body), play.player_handle());
    EXPECT_EQ(play.health(), full);
    frozen = false;
    for (int tick = 0; tick < 180 && play.health() == full; ++tick) {
        play.tick({});
        combat.step(play);
    }
    EXPECT_LT(play.health(), full);
}
} // namespace
