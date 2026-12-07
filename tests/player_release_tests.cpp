#include "../app/preferences.hpp"
#include "../app/player_panels.hpp"
#include "../app/world_map.hpp"
#include "../app/world_gamepad.hpp"
#include "birch/script.hpp"
#include "birch/world_play.hpp"
#include <sqlite3.h>
#include <fstream>
#include <gtest/gtest.h>
#include <thread>

using namespace birch;
using namespace birch::app;

namespace {
using namespace std::chrono_literals;

bool ready(WorldPlay &play) {
    const auto deadline = std::chrono::steady_clock::now() + 10s;
    while (!play.ready() && std::chrono::steady_clock::now() < deadline) {
        play.pump();
        std::this_thread::sleep_for(1ms);
    }
    return play.ready();
}

bool move_until(WorldPlay &play, MotorInput input, auto reached, int limit = 1200) {
    for (int tick = 0; tick < limit; ++tick) {
        play.pump();
        play.tick(input);
        if (reached())
            return true;
        if (tick % 10 == 0)
            std::this_thread::sleep_for(1ms);
    }
    return false;
}

std::filesystem::path test_file(std::string_view purpose) {
    const auto time = std::chrono::steady_clock::now().time_since_epoch().count();
    return std::filesystem::path(BIRCH_BINARY_DIR) /
           ("preferences-" + std::string(purpose) + "-" + std::to_string(time) + ".sqlite3");
}

PlayerContent authored() {
    return load_player_content(std::filesystem::path(BIRCH_SOURCE_DIR) / "engine/assets/world_items.lua");
}

struct DisposableDatabase {
    std::filesystem::path path;
    ~DisposableDatabase() {
        std::error_code error;
        std::filesystem::remove(path, error);
    }
};
} // namespace

TEST(ReleasePreferences, RoundTripsAcceptedPreferencesWithoutSavingOverrides) {
    DisposableDatabase database{test_file("roundtrip")};
    {
        PreferencesStore app(database.path);
        ASSERT_TRUE(app.error().empty()) << app.error();
        auto before = app.current;
        app.current.fov = 84;
        app.current.settings.invertY = true;
        app.current.settings.dayNight = true;
        app.current.settings.showFps = false;
        app.current.settings.antialiasing = birch::Antialiasing::msaa2;
        app.current.settings.target = 2;
        app.current.settings.renderDistance = 327;
        app.current.settings.window = {1600, 900};
        app.current.settings.sound.master = .25F;
        app.current.settings.sound.mono = true;
        app.current.quality = TerrainQuality::high;
        app.current.workerChoice = 4;
        app.persist_changes(before);
        ASSERT_TRUE(app.error().empty()) << app.error();
        app.current.settings.renderDistance = 2048; // Current-process CLI override.
        before = app.current;
        app.current.settings.sound.ambience = .50F;
        app.persist_changes(before);
    }
    {
        PreferencesStore restarted(database.path);
        ASSERT_TRUE(restarted.error().empty()) << restarted.error();
        const auto &prefs = restarted.current;
        EXPECT_FLOAT_EQ(prefs.fov, 84);
        EXPECT_TRUE(prefs.settings.invertY && prefs.settings.dayNight);
        EXPECT_FALSE(prefs.settings.showFps);
        EXPECT_EQ(prefs.settings.antialiasing, birch::Antialiasing::msaa2);
        EXPECT_EQ(WorldSettings::targets.at(prefs.settings.target), 60);
        EXPECT_EQ(prefs.settings.renderDistance, 327);
        EXPECT_EQ(prefs.settings.window.width, 1600);
        EXPECT_FLOAT_EQ(prefs.settings.sound.master, .25F);
        EXPECT_FLOAT_EQ(prefs.settings.sound.ambience, .50F);
        EXPECT_TRUE(prefs.settings.sound.mono);
        EXPECT_EQ(prefs.quality, TerrainQuality::high);
        EXPECT_EQ(prefs.workerChoice, 4u);
        restarted.reset();
    }
    PreferencesStore reset(database.path);
    EXPECT_FLOAT_EQ(reset.current.fov, 78);
    EXPECT_FALSE(reset.current.settings.invertY);
    EXPECT_EQ(reset.current.settings.antialiasing, birch::Antialiasing::msaa4);
    EXPECT_EQ(reset.current.settings.renderDistance, WorldSettings{}.renderDistance);
}

TEST(ReleasePreferences, LeavesAnUnreadableOrFutureDatabaseIntact) {
    DisposableDatabase corrupt{test_file("corrupt")};
    const std::string original(256, 'Z');
    std::ofstream(corrupt.path, std::ios::binary) << original;
    {
        PreferencesStore app(corrupt.path);
        ASSERT_FALSE(app.error().empty());
        EXPECT_FLOAT_EQ(app.current.fov, 78);
        app.reset();
    }
    std::ifstream input(corrupt.path, std::ios::binary);
    EXPECT_EQ(std::string(std::istreambuf_iterator<char>(input), {}), original);

    DisposableDatabase future{test_file("future")};
    sqlite3 *db{};
    ASSERT_EQ(sqlite3_open(future.path.string().c_str(), &db), SQLITE_OK);
    ASSERT_EQ(sqlite3_exec(db, "PRAGMA user_version=223; CREATE TABLE future_data(x);",
                           nullptr, nullptr, nullptr), SQLITE_OK);
    ASSERT_EQ(sqlite3_close(db), SQLITE_OK);
    {
        PreferencesStore app(future.path);
        EXPECT_FALSE(app.error().empty());
        app.reset();
    }
    ASSERT_EQ(sqlite3_open(future.path.string().c_str(), &db), SQLITE_OK);
    sqlite3_stmt *statement{};
    ASSERT_EQ(sqlite3_prepare_v2(db, "PRAGMA user_version", -1, &statement, nullptr), SQLITE_OK);
    ASSERT_EQ(sqlite3_step(statement), SQLITE_ROW);
    EXPECT_EQ(sqlite3_column_int(statement, 0), 223);
    sqlite3_finalize(statement);
    sqlite3_close(db);
}

TEST(LaboratoryRelease, BasinBuildsTranslucentLiquidFaces) {
    const WorldDefinition lab(WorldMode::laboratory);
    bool hasSurface = false;
    for (const auto column : {ColumnCoord{1, 0}, ColumnCoord{1, 1}}) {
        const auto built = build_column(lab, column);
        for (const auto &section : built.sections)
            for (const auto &vertex : section.vertices) {
                const auto &material = lab.materials()[vertex.material];
                if (!material.liquid)
                    continue;
                EXPECT_FALSE(material.solid);
                EXPECT_GT(vertex.color.a, .40F);
                EXPECT_LT(vertex.color.a, .70F);
                hasSurface |= vertex.normal.y > .9F;
            }
    }
    EXPECT_TRUE(hasSurface);
}

TEST(LaboratoryRelease, GroundedJumpAndDryExitUseTheSharedMotor) {
    WorldPlay play(WorldMode::laboratory);
    ASSERT_TRUE(ready(play));
    EXPECT_EQ(play.definition().laboratory_room(play.position()), "Central hall");
    play.teleport(play.definition().landmarks()[0].position);
    ASSERT_TRUE(ready(play));
    const auto spawn = play.position();
    for (int tick = 0; tick < 10; ++tick)
        play.tick({});
    ASSERT_TRUE(play.grounded());
    ASSERT_TRUE(move_until(play, {{0, 0, 1}}, [&] { return play.position().z >= 11.8F; }));
    play.tick({{0, 0, 1}, true});
    ASSERT_TRUE(move_until(play, {{0, 0, 1}}, [&] { return play.position().z > 14.F; }, 100));
    EXPECT_GE(play.position().y, spawn.y);
    play.teleport(play.definition().landmarks()[1].position);
    ASSERT_TRUE(ready(play));
    ASSERT_TRUE(move_until(play, {{0, 0, 1}}, [&] { return play.water_movement() == WaterMovement::wading; }));
    EXPECT_FALSE(play.breath_submerged());
    ASSERT_TRUE(move_until(play, {{0, 0, 1}}, [&] { return play.water_movement() == WaterMovement::swimming; }));
    ASSERT_TRUE(move_until(play, {{0, 0, 1}}, [&] {
        return play.position().z > 24.9F && play.grounded() && play.water_movement() == WaterMovement::dry;
    }));
    EXPECT_FLOAT_EQ(play.health(), 100);
}

TEST(LaboratoryRelease, SafeDiveDrowningSurfacingAndZeroHealth) {
    WorldPlay play(WorldMode::laboratory);
    play.teleport(play.definition().landmarks()[1].position);
    ASSERT_TRUE(ready(play));
    ASSERT_TRUE(move_until(play, {{0, 0, 1}}, [&] { return play.position().z >= 16.F; }));
    const auto entry = play.position();
    ASSERT_TRUE(move_until(play, {{0, 0, 1}, false, false, 0, -.75F},
                           [&] { return play.breath_submerged(); }));
    EXPECT_GT(play.position().z, entry.z);
    EXPECT_LT(play.position().y, entry.y);
    for (int tick = 0; tick < 170; ++tick)
        play.tick({{}, false, false, -1});
    EXPECT_FLOAT_EQ(play.health(), 100);
    EXPECT_LT(play.breath_ticks(), kWorldBreathTicks);
    ASSERT_TRUE(move_until(play, {{}, false, false, 1}, [&] { return !play.breath_submerged(); }, 400));
    EXPECT_EQ(play.breath_ticks(), kWorldBreathTicks);
    ASSERT_TRUE(move_until(play, {{}, false, false, -1}, [&] { return play.breath_submerged(); }, 400));
    for (GrowthTick tick = 0; tick < kWorldBreathTicks + kWorldTicksPerSecond; ++tick)
        play.tick({{}, false, false, -1});
    ASSERT_FLOAT_EQ(play.health(), 90);
    ASSERT_TRUE(move_until(play, {{}, false, false, 1}, [&] { return !play.breath_submerged(); }, 400));
    for (int tick = 0; tick < 240; ++tick)
        play.tick({});
    EXPECT_FLOAT_EQ(play.health(), 90);
    ASSERT_TRUE(move_until(play, {{}, false, false, -1}, [&] { return play.breath_submerged(); }, 400));
    for (GrowthTick tick = 0; tick < kWorldBreathTicks + 12 * kWorldTicksPerSecond; ++tick)
        play.tick({{}, false, false, -1});
    ASSERT_FLOAT_EQ(play.health(), 0);
    ASSERT_TRUE(play.player_dead());
    EXPECT_TRUE(play.entities().alive(play.player_handle()));
    const auto stuck = play.position();
    const MotorInput ignored{{1, 0, 0}, true, true, 1.F, 1.F};
    for (int tick = 0; tick < 240; ++tick) {
        play.tick(ignored, Vec3{1, 0, 0});
        EXPECT_TRUE(play.last_tick_facts().empty());
    }
    EXPECT_NEAR(play.position().x, stuck.x, .02F);
    EXPECT_FLOAT_EQ(play.health(), 0);

    play.return_to_spawn();
    ASSERT_TRUE(ready(play));
    play.tick({});
    EXPECT_FALSE(play.player_dead());
    EXPECT_FLOAT_EQ(play.health(), 100);
    EXPECT_EQ(play.breath_ticks(), kWorldBreathTicks);
    EXPECT_EQ(play.definition().laboratory_room(play.position()), "Central hall");
}

TEST(LaboratoryRelease, BirchPondSharesBreathAndKeepsDamageAfterSurfacing) {
    WorldPlay play;
    const auto shore = play.definition().landmarks()[3].position;
    play.teleport(shore);
    ASSERT_TRUE(ready(play));
    ASSERT_TRUE(move_until(play, {{0, 0, 1}}, [&] {
        return play.position().z > shore.z + 13.F && play.water_movement() == WaterMovement::swimming;
    }));
    ASSERT_FALSE(play.breath_submerged());
    ASSERT_TRUE(move_until(play, {{}, false, false, -1}, [&] { return play.breath_submerged(); }, 400));
    ASSERT_TRUE(move_until(play, {{}, false, false, -1}, [&] { return play.health() < 100.F; },
                           static_cast<int>(kWorldBreathTicks + 2 * kWorldTicksPerSecond)));
    const auto afterDamage = play.health();
    ASSERT_TRUE(move_until(play, {{}, false, false, 1}, [&] { return !play.breath_submerged(); }, 1000));
    EXPECT_LE(play.health(), afterDamage); // Some further damage during the ascent is possible.
    const float surfacedHealth = play.health();
    for (int tick = 0; tick < 240; ++tick)
        play.tick({});
    EXPECT_FLOAT_EQ(play.health(), surfacedHealth);
    EXPECT_EQ(play.breath_ticks(), kWorldBreathTicks);
}

TEST(PlayerContentRelease, UsesTwoLuaDefinitionsThroughTheEntityAndTickPath) {
    const auto content = authored();
    ASSERT_EQ(content.items.size(), 3u);
    const auto tool = std::ranges::find(content.items, "shovel", &PlayerItem::id);
    ASSERT_NE(tool, content.items.end());
    ASSERT_TRUE(tool->terrainTool);
    EXPECT_EQ(tool->terrainTool->durability, 20);
    EXPECT_FLOAT_EQ(tool->terrainTool->reachMetres, 3.5F);
    EXPECT_EQ(tool->durationTicks, 0U);
    auto authoredFixture = content;
    authoredFixture.health.initial = 56;
    WorldPlay play(WorldMode::laboratory, nullptr, WorldPlay::default_config(WorldMode::laboratory),
                   authoredFixture);
    ASSERT_TRUE(ready(play));
    play.teleport({24.F, 4.F, 8.55F});
    ASSERT_TRUE(ready(play));
    ASSERT_FLOAT_EQ(play.health(), 56);
    for (const auto &item : content.items) {
        if (item.terrainTool) continue; // A holdable tool does not enter the legacy food path.
        const auto figures = play.figures();
        const auto figure = std::ranges::find(figures, std::string_view{item.name}, &WorldFigure::name);
        ASSERT_NE(figure, figures.end());
        const auto id = *figure->entity;
        const auto target = (figure->bounds.min + figure->bounds.max) * .5F;
        const auto aim = play.hover(play.eye(), target - play.eye());
        ASSERT_TRUE(aim);
        EXPECT_EQ(aim->entity, id);
        EXPECT_EQ(aim->detail, "F / X to pick up");
        play.tick({}, target - play.eye());
        EXPECT_FALSE(play.entities().alive(id));
        EXPECT_EQ(play.held_item(), item.name);
        ASSERT_NE(play.held_item_definition(), nullptr);
        EXPECT_EQ(play.held_item_definition()->id, item.id);
        EXPECT_FLOAT_EQ(play.held_item_definition()->restoreHealth, item.restoreHealth);
        play.tick({}, {}, play.held_item_use());
        EXPECT_TRUE(play.held_item().empty());
        const auto effects = play.player_effects();
        ASSERT_EQ(effects.size(), item.durationTicks ? 1u : 0u);
        if (item.durationTicks) {
            EXPECT_EQ(effects.front().remaining, item.durationTicks - 1);
            EXPECT_EQ(effects.front().duration, item.durationTicks);
            EXPECT_FLOAT_EQ(play.health(), 82);
            const auto effectObservedAt = play.time();
            const auto start = play.position();
            for (unsigned tick = 0; tick < 75; ++tick)
                play.tick({{-1, 0, 0}});
            const auto buffDistance = start.x - play.position().x;
            while (play.time() < effects.front().remaining + effectObservedAt)
                play.tick({});
            EXPECT_TRUE(play.player_effects().empty());
            play.teleport(start);
            ASSERT_TRUE(ready(play));
            for (unsigned tick = 0; tick < 75; ++tick)
                play.tick({{-1, 0, 0}});
            EXPECT_GT(buffDistance, (start.x - play.position().x) * 1.10F);
            play.teleport(start);
            ASSERT_TRUE(ready(play));
        }
    }
    EXPECT_FLOAT_EQ(play.health(), 94);
    WorldPlay fresh(WorldMode::laboratory, nullptr, WorldPlay::default_config(WorldMode::laboratory), content);
    EXPECT_FLOAT_EQ(fresh.health(), 100);
    EXPECT_TRUE(fresh.held_item().empty());
}

TEST(PlayerContentRelease, EntityAttributesDoNotSurviveSlotReuse) {
    EntityRegistry entities;
    const auto actor = entities.spawn({});
    ASSERT_TRUE(entities.attachHealth(actor, {}));
    entities.changeHealth(actor, -1000.F);
    EXPECT_EQ(entities.health(actor), 0.F);
    ASSERT_TRUE(entities.destroy(actor));
    const auto plant = entities.spawn({});
    EXPECT_EQ(plant.index, actor.index);
    EXPECT_FALSE(entities.health(actor));
    EXPECT_FALSE(entities.health(plant));
}

TEST(PlayerContentRelease, ControllerMapsPickerPlayAndPauseToSharedActions) {
    EXPECT_EQ(gamepad_key(SDL_GAMEPAD_BUTTON_DPAD_DOWN, true), SDL_SCANCODE_DOWN);
    EXPECT_EQ(gamepad_key(SDL_GAMEPAD_BUTTON_SOUTH, true), SDL_SCANCODE_RETURN);
    EXPECT_EQ(gamepad_key(SDL_GAMEPAD_BUTTON_SOUTH, false), SDL_SCANCODE_SPACE);
    EXPECT_EQ(kWorldInteractKey, SDL_SCANCODE_F);
    EXPECT_EQ(gamepad_key(SDL_GAMEPAD_BUTTON_WEST, false), kWorldInteractKey);
    EXPECT_EQ(gamepad_key(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, false), SDL_SCANCODE_Q);
    EXPECT_EQ(gamepad_key(SDL_GAMEPAD_BUTTON_START, false), SDL_SCANCODE_ESCAPE);
    EXPECT_EQ(gamepad_key(SDL_GAMEPAD_BUTTON_EAST, true), SDL_SCANCODE_ESCAPE);
    EXPECT_EQ(gamepad_key(SDL_GAMEPAD_BUTTON_BACK, false), SDL_SCANCODE_M);
    EXPECT_EQ(gamepad_key(SDL_GAMEPAD_BUTTON_NORTH, true), SDL_SCANCODE_B);
}

TEST(LaboratoryBuffs, StrongestWinsAndSuppressedTimerNeverRestarts) {
    EntityRegistry registry;
    const auto actor = registry.spawn({});
    ASSERT_TRUE(registry.attachAttribute(actor, Attribute::move, {1, 1, 1}));
    const EffectDefinition mild{"mild", "Mild", Attribute::move, 1.25F, 40};
    const EffectDefinition high{"high", "High", Attribute::move, 1.65F, 10};
    ASSERT_TRUE(registry.applyEffect(actor, mild, 100));
    ASSERT_TRUE(registry.applyEffect(actor, high, 117));
    const auto overlap = registry.effects(actor, 119);
    ASSERT_EQ(overlap.size(), 2u);
    EXPECT_FALSE(overlap[0].active);
    EXPECT_EQ(overlap[0].remaining, 21u);
    EXPECT_TRUE(overlap[1].active);
    EXPECT_EQ(registry.attribute(actor, Attribute::move, 126), 1.65F);
    EXPECT_EQ(registry.attribute(actor, Attribute::move, 127), 1.25F);
    EXPECT_EQ(registry.attribute(actor, Attribute::move, 140), 1.F);

    ASSERT_TRUE(registry.applyEffect(actor, mild, 200));
    ASSERT_TRUE(registry.applyEffect(actor, high, 235));
    EXPECT_EQ(registry.attribute(actor, Attribute::move, 244), 1.65F);
    EXPECT_EQ(registry.attribute(actor, Attribute::move, 245), 1.F);
    ASSERT_TRUE(registry.destroy(actor));
    const auto reused = registry.spawn({});
    EXPECT_EQ(reused.index, actor.index);
    EXPECT_TRUE(registry.effects(reused, 243).empty());
    EXPECT_FALSE(registry.attribute(reused, Attribute::move, 243));
}

TEST(LaboratoryBuffs, HallAndPhysicalPadsSupportEntryReentryAndReset) {
    WorldPlay play(WorldMode::laboratory, nullptr, WorldPlay::default_config(WorldMode::laboratory),
                   authored());
    ASSERT_TRUE(ready(play));
    EXPECT_EQ(play.definition().laboratory_room(play.position()), "Central hall");
    ASSERT_TRUE(move_until(play, {{0, 0, 1}}, [&] { return play.position().z > 14.F; }));
    ASSERT_TRUE(move_until(play, {{1, 0, 0}}, [&] { return play.position().x > 51.F; }));
    EXPECT_EQ(play.definition().laboratory_room(play.position()), "Leap");
    const auto pads = play.definition().laboratory_stations();
    ASSERT_EQ(pads.size(), 6u);
    play.teleport(pads[3].position);
    ASSERT_TRUE(ready(play));
    play.tick({});
    ASSERT_EQ(play.player_effects().size(), 1u);
    const auto initial = play.player_effects().front().remaining;
    for (int tick = 0; tick < 45; ++tick)
        play.tick({});
    ASSERT_EQ(play.player_effects().front().remaining, initial - 45u);
    ASSERT_TRUE(move_until(play, {{-1, 0, 0}}, [&] { return play.position().x < pads[3].position.x - 1.1F; }, 100));
    ASSERT_TRUE(move_until(play, {{1, 0, 0}}, [&] { return play.player_effects().front().remaining == initial; }, 150));
    ASSERT_TRUE(move_until(play, {{1, 0, 0}}, [&] { return play.player_effects().size() == 2; }, 150));
    auto timers = play.player_effects();
    EXPECT_FALSE(timers[0].active);
    EXPECT_TRUE(timers[1].active);
    const auto surgeEnd = play.time() + timers[1].remaining;
    const auto strideEnd = play.time() + timers[0].remaining;
    while (play.time() < surgeEnd)
        play.tick({});
    timers = play.player_effects();
    ASSERT_EQ(timers.size(), 1u);
    EXPECT_TRUE(timers[0].active);
    EXPECT_EQ(timers[0].remaining, strideEnd - surgeEnd);
    // Moving to the hall keeps time and effects until the marked reset is entered.
    play.teleport(play.definition().spawn());
    ASSERT_TRUE(ready(play));
    play.tick({});
    ASSERT_EQ(play.player_effects().size(), 1u);
    play.teleport(pads[5].position);
    ASSERT_TRUE(ready(play));
    play.tick({});
    EXPECT_TRUE(play.player_effects().empty());
}

TEST(LaboratoryBuffs, LeapChangesMotorTakeoffForPlayerAndVisibleActor) {
    WorldPlay play(WorldMode::laboratory, nullptr, WorldPlay::default_config(WorldMode::laboratory),
                   authored());
    const auto pad = play.definition().laboratory_stations()[0].position;
    const Vec3 start{pad.x, pad.y, 14.1F};
    const auto jump = [&](bool &landed) {
        EXPECT_TRUE(move_until(play, {{0, 0, 1}}, [&] { return play.position().z > 16.25F; }, 90));
        play.tick({{0, 0, 1}, true});
        float peak = play.position().y;
        for (int tick = 0; tick < 155; ++tick) {
            play.pump();
            play.tick({{0, 0, 1}});
            peak = std::max(peak, play.position().y);
            landed |= play.position().z > 21.3F && play.position().y > 5.60F;
        }
        return peak;
    };
    play.teleport(start);
    ASSERT_TRUE(ready(play));
    bool baselineLanded = false;
    const auto baseline = jump(baselineLanded);
    EXPECT_FALSE(baselineLanded);
    play.teleport(pad);
    ASSERT_TRUE(ready(play));
    play.tick({});
    ASSERT_GT(play.entities().attribute(play.player_handle(), Attribute::jump, play.time()), 2.F);
    play.teleport(start);
    ASSERT_TRUE(ready(play));
    bool boostedLanded = false;
    const auto boosted = jump(boostedLanded);
    EXPECT_GT(boosted, baseline + 1.2F);
    EXPECT_TRUE(boostedLanded);
    const auto handle = play.lab_actor_handle();
    ASSERT_TRUE(handle);
    ASSERT_NE(*handle, play.player_handle());
    bool demonstrated = false;
    for (int tick = 0; tick < 1100 && !demonstrated; ++tick) {
        play.pump();
        play.tick({});
        ASSERT_EQ(play.lab_actor_handle(), handle);
        const auto *entity = play.entities().get(*handle);
        ASSERT_NE(entity, nullptr);
        if (entity->position.z > 21.3F && entity->position.y > 5.60F) {
            EXPECT_GT(play.entities().attribute(*handle, Attribute::jump, play.time()), 2.F);
            EXPECT_TRUE(std::ranges::any_of(play.figures(), [&](const auto &figure) {
                return figure.entity == handle && figure.name == "Leap demonstrator";
            }));
            demonstrated = true;
        }
    }
    EXPECT_TRUE(demonstrated);
}

TEST(LaboratoryBuffs, AirReserveExtendsRealDiveAndClampsAtExpiration) {
    WorldPlay play(WorldMode::laboratory, nullptr, WorldPlay::default_config(WorldMode::laboratory),
                   authored());
    const auto pad = play.definition().laboratory_stations()[2].position;
    play.teleport(pad);
    ASSERT_TRUE(ready(play));
    play.tick({});
    ASSERT_EQ(play.breath_capacity_ticks(), 2 * kWorldBreathTicks);
    EXPECT_EQ(play.breath_ticks(), 2 * kWorldBreathTicks);
    const auto expiry = play.time() + play.player_effects().front().remaining;
    const auto enterWater = [&] {
        return move_until(play, {{1, 0, 0}}, [&] {
            return play.position().x > 65.F && play.water_movement() == WaterMovement::swimming;
        });
    };
    const auto dive = [&] {
        return move_until(play, {{}, false, false, -1}, [&] { return play.breath_submerged(); }, 400);
    };
    ASSERT_TRUE(enterWater());
    ASSERT_TRUE(dive());
    for (GrowthTick tick = 0; tick < kWorldBreathTicks + 170; ++tick)
        play.tick({{}, false, false, -1});
    EXPECT_FLOAT_EQ(play.health(), 100);
    EXPECT_GT(play.breath_ticks(), 0u);

    ASSERT_TRUE(move_until(play, {{}, false, false, 1}, [&] { return !play.breath_submerged(); }, 400));
    ASSERT_EQ(play.breath_ticks(), 2 * kWorldBreathTicks);
    while (play.time() < expiry - kWorldBreathTicks / 2)
        play.tick({});
    ASSERT_TRUE(dive());
    EXPECT_GT(play.breath_ticks(), kWorldBreathTicks);
    while (play.time() < expiry)
        play.tick({{}, false, false, -1});
    EXPECT_EQ(play.breath_capacity_ticks(), kWorldBreathTicks);
    EXPECT_LE(play.breath_ticks(), kWorldBreathTicks);
    play.tick({{}, false, false, -1});
    EXPECT_LT(play.breath_ticks(), kWorldBreathTicks);
    EXPECT_FLOAT_EQ(play.health(), 100);
}

TEST(PlayerUiRelease, PanelKeysAndBagUseDoNotBypassSessionActions) {
    const ui::ActionId id{42};
    const ui::BagView empty{}, filled{{}, ui::BagItemView{"Berry", "", id}, {}, {}, {}};
    const auto closed = PlayerPanel::closed;
    const auto map = player_panel_action(closed, SDL_SCANCODE_M, empty).panel;
    EXPECT_EQ(map, PlayerPanel::map);
    EXPECT_EQ(player_panel_action(map, SDL_SCANCODE_ESCAPE, empty).panel, closed);
    EXPECT_EQ(player_panel_action(map, SDL_SCANCODE_M, empty).panel, closed);
    EXPECT_FALSE(player_panel_action(map, SDL_SCANCODE_Q, filled).action);
    const auto bag = player_panel_action(map, SDL_SCANCODE_B, empty).panel;
    EXPECT_EQ(bag, PlayerPanel::bag);
    EXPECT_EQ(player_panel_action(bag, SDL_SCANCODE_B, filled).panel, closed);
    EXPECT_EQ(player_panel_action(bag, SDL_SCANCODE_RETURN, empty).panel, bag);
    EXPECT_FALSE(player_panel_action(bag, SDL_SCANCODE_RETURN, empty).action);
    for (const auto key : {SDL_SCANCODE_RETURN, SDL_SCANCODE_Q}) {
        const auto action = player_panel_action(bag, key, filled);
        EXPECT_EQ(action.panel, closed);
        EXPECT_EQ(action.action, ui::ActivateAction{id});
    }
    const ui::BagPanel panel;
    EXPECT_EQ(panel.click({640, 360}, filled, {160, 230, 0}, ui::PointerButton::primary), ui::ActivateAction{id});
    for (const auto button : {ui::PointerButton::primary, ui::PointerButton::secondary}) {
        EXPECT_EQ(panel.click({640, 360}, filled, {160, 180, 0}, button), ui::ActivateAction{id});
        EXPECT_FALSE(panel.click({640, 360}, empty, {160, 180, 0}, button));
        EXPECT_FALSE(panel.click({640, 360}, filled, {160, 180, 0}, button, {false, false}));
    }
    EXPECT_FALSE(panel.click({640, 360}, filled, {160, 150, 0}, ui::PointerButton::primary));
    EXPECT_FALSE(panel.activate(empty));
}

TEST(PlayerUiRelease, ActionBarSupportsConfiguredSlotsAndHostFocus) {
    ui::ActionBar bar(3);
    EXPECT_EQ(ui::ActionBar{}.slot_count(), 10u);
    EXPECT_EQ(bar.slot_count(), 3u);
    EXPECT_THROW(ui::ActionBar(0), std::invalid_argument);
    EXPECT_THROW(ui::ActionBar(17), std::invalid_argument);
    const std::array slots{ui::ActionSlotView{"1", "Berry", ui::ActionId{12}},
                           ui::ActionSlotView{"2", "", {}}, ui::ActionSlotView{"", "", {}}};
    EXPECT_EQ(world_action_for_key(bar, slots, SDL_SCANCODE_1, {}), ui::ActivateAction{ui::ActionId{12}});
    EXPECT_FALSE(world_action_for_key(bar, slots, SDL_SCANCODE_1, {true, true}));
    EXPECT_FALSE(world_action_for_key(bar, slots, SDL_SCANCODE_1, {false, false}));
    EXPECT_FALSE(world_action_for_key(bar, slots, SDL_SCANCODE_2, {}));
    EXPECT_FALSE(bar.activate(slots, 2));
    EXPECT_FALSE(bar.activate(slots, 3));
    EXPECT_FALSE(bar.activate({}, 0));
    EXPECT_FALSE(world_action_for_key(bar, slots, SDL_SCANCODE_F, {}));
    const PlayerUiVisibility hidden{false, false, false};
    EXPECT_FALSE(world_action_for_key(bar, slots, SDL_SCANCODE_1, {}, hidden));
    EXPECT_FALSE(world_action_for_key(bar, slots, SDL_SCANCODE_Q, {}, hidden));
    const ui::BagView empty;
    EXPECT_EQ(player_panel_action(PlayerPanel::closed, SDL_SCANCODE_B, empty, hidden).panel, PlayerPanel::closed);
    EXPECT_EQ(player_panel_action(PlayerPanel::closed, SDL_SCANCODE_M, empty, hidden).panel, PlayerPanel::closed);
    EXPECT_EQ(bar.selected_slot(), 0U); // The blank view passed to slot zero still selects it.
    bar.move_selection(-1);
    EXPECT_EQ(bar.selected_slot(), 2U);
    bar.move_selection(1);
    EXPECT_EQ(bar.selected_slot(), 0U);
    bar.move_selection(-1);
    EXPECT_EQ(bar.selected_slot(), 2U);
    bar.move_selection(1, {false, false});
    EXPECT_EQ(bar.selected_slot(), 2U);
    ui::ActionBar defaultBar;
    defaultBar.move_selection(-1);
    EXPECT_EQ(defaultBar.selected_slot(), 9U);
    defaultBar.move_selection(1);
    EXPECT_EQ(defaultBar.selected_slot(), 0U);
    EXPECT_EQ(bar.click({320, 200}, slots, {55, 160, 0}), ui::ActivateAction{ui::ActionId{12}});
    EXPECT_EQ(bar.selected_slot(), 0U);
    EXPECT_FALSE(bar.click({320, 200}, slots, {160, 160, 0}));
    EXPECT_EQ(bar.selected_slot(), 1U);
    DrawList draw;
    bar.draw(draw, {320, 200}, slots);
    ASSERT_FALSE(draw.vertices.empty());
    for (const auto &vertex : draw.vertices) {
        EXPECT_GE(vertex.position.x, 0.F);
        EXPECT_LE(vertex.position.x, 320.F);
        EXPECT_GE(vertex.position.y, 0.F);
        EXPECT_LE(vertex.position.y, 200.F);
    }
}

TEST(PlayerUiRelease, MapUsesWorldBoundsAndDirection) {
    const auto bounds = scene_bounds(true);
    const auto min = Vec3{static_cast<float>(bounds.min.x) * kWorldVoxelSize, 0,
                          static_cast<float>(bounds.min.z) * kWorldVoxelSize};
    const auto map = map_region(bounds, min, 512);
    EXPECT_EQ(map.cells, 2 * kColumnWidth);
    EXPECT_NEAR(map.fraction(min).x, 0, .0001F);
    EXPECT_NEAR(map.fraction(min).y, 0, .0001F);
    const auto southeast = map.fraction(min + Vec3{map.cells * kWorldVoxelSize, 0,
                                                   map.cells * kWorldVoxelSize});
    EXPECT_NEAR(southeast.x, 1, .0001F);
    EXPECT_NEAR(southeast.y, 1, .0001F);
    const auto edge = map_region(kWorldSceneBounds, {0, 0, 99999.F}, 512);
    EXPECT_EQ(edge.x, kWorldSceneBounds.min.x);
    EXPECT_EQ(edge.z + edge.cells, kWorldSceneBounds.max.z);
    EXPECT_EQ(map_arrow({}, {0, 0, -1}, 8.F)[0], (Vec3{0, -8, 0}));
    EXPECT_EQ(map_arrow({}, {1, 0, 0}, 8.F)[0], (Vec3{8, 0, 0}));
}

TEST(PlayerUiRelease, LaboratorySampleShowsBasinAndJumpLaneWithoutTheRoof) {
    const WorldDefinition laboratory(WorldMode::laboratory);
    WorldMap map;
    map.sample(laboratory, laboratory.bounds(), laboratory.spawn());
    ASSERT_EQ(map.region().cells, 4 * kColumnWidth);
    const auto &pool = map.tile(22, 13);
    const auto &dry = map.tile(15, 13);
    EXPECT_GT(pool.color.b, pool.color.r * 2.F);
    EXPECT_NE(pool.color, dry.color);
    EXPECT_LT(map.tile(9, 9).elevation, dry.elevation);
    DrawList draw;
    ui::MapPanel{}.draw(draw, {640, 480}, map.view(laboratory.spawn(), {0, 0, 1}));
    EXPECT_GT(draw.vertices.size(), static_cast<std::size_t>(WorldMap::tiles * WorldMap::tiles * 6));
}

TEST(PlayerUiRelease, LucideIconsEmitBoundedOffWhiteDrawGeometry) {
    EXPECT_EQ(chamber_icon("Leap"), UiIcon::leap);
    EXPECT_EQ(chamber_icon("Breath"), UiIcon::breath);
    EXPECT_EQ(chamber_icon("Overlap"), UiIcon::overlap);
    EXPECT_FALSE(chamber_icon("Central hall"));
    for (const auto icon : {UiIcon::map, UiIcon::bag, UiIcon::leap, UiIcon::breath, UiIcon::overlap}) {
        DrawList ui;
        draw_icon(ui, icon, 14.F, 28.F, 24.F);
        ASSERT_FALSE(ui.vertices.empty());
        EXPECT_EQ(ui.vertices.size() % 3, 0u);
        for (const auto &vertex : ui.vertices) {
            EXPECT_GE(vertex.position.x, 14.F);
            EXPECT_GE(vertex.position.y, 28.F);
            EXPECT_LE(vertex.position.x, 38.F);
            EXPECT_LE(vertex.position.y, 52.F);
            EXPECT_FLOAT_EQ(vertex.color.r, .95F);
            EXPECT_FLOAT_EQ(vertex.color.g, .95F);
            EXPECT_FLOAT_EQ(vertex.color.a, 1.F);
        }
    }
}

TEST(PlayerUiRelease, SharedPanelSurfacesAreNeutralAndTranslucent) {
    for (const auto color : {panelBackground, panelBorder, panelInset, panelAction}) {
        EXPECT_FLOAT_EQ(color.r, color.g);
        EXPECT_FLOAT_EQ(color.g, color.b);
        EXPECT_GT(color.a, 0.F);
        EXPECT_LT(color.a, 1.F);
    }
}

TEST(PlayerUiRelease, BarsClampAndFormatAuthoritativeAmounts) {
    EXPECT_FLOAT_EQ(bounded_fraction(32, 100), .32F);
    EXPECT_FLOAT_EQ(bounded_fraction(-5, 100), 0.F);
    EXPECT_FLOAT_EQ(bounded_fraction(120, 100), 1.F);
    EXPECT_FLOAT_EQ(bounded_fraction(1, 0), 0.F);
    EXPECT_FLOAT_EQ(bounded_fraction(NAN, 80), 0.F);
    EXPECT_EQ(seconds_label(kWorldBreathTicks), "10");
    EXPECT_EQ(seconds_label(1), "1");
    EXPECT_EQ(seconds_label(0), "0");
}


TEST(GameplayEvents, ThresholdsDeferResponsesAndIgnoreStaleHandles) {
    EntityRegistry registry;
    GameplayRules rules;
    register_world_death_rule(rules);
    const auto actor = registry.spawn({{}, kWorldMortalTag});
    const auto ordinary = registry.spawn({});
    const auto stale = registry.spawn({{}, kWorldMortalTag});
    constexpr auto responseTag = 1U << 10U;
    for (const auto handle : {actor, ordinary, stale})
        ASSERT_TRUE(registry.attachHealth(handle, {}));
    ASSERT_TRUE(registry.attachAttribute(actor, Attribute::breath, {0, 10, 2}));
    ASSERT_TRUE(registry.attachAttribute(actor, Attribute::jump, {0, 10, 1}));

    rules.onThreshold(Attribute::breath, 5.F, ThresholdCrossing::rising,
        [&](const EntityRegistry &entities, const AttributeChanged &event, GameplayRules::Commands &commands) {
            EXPECT_EQ(event.entity, actor);
            EXPECT_EQ(event.before, 2.F);
            EXPECT_EQ(event.after, 5.F);
            EXPECT_EQ(entities.get(actor)->tags & kWorldDeadTag, 0U);
            commands.emplace_back([actor](EntityRegistry &world) {
                world.changeAttribute(actor, Attribute::jump, 1.F);
            });
        });
    rules.onThreshold(Attribute::jump, 2.F, ThresholdCrossing::rising,
        [](const EntityRegistry &, const AttributeChanged &event, GameplayRules::Commands &commands) {
            commands.emplace_back([handle = event.entity](EntityRegistry &world) {
                world.setTags(handle, world.get(handle)->tags | responseTag);
            });
        });

    registry.changeHealth(actor, -100.F);
    registry.changeHealth(actor, -10.F); // Repeated writes at the clamp create no fact.
    registry.changeHealth(ordinary, -100.F);
    registry.changeHealth(stale, -100.F);
    registry.changeAttribute(actor, Attribute::breath, 3.F);
    ASSERT_TRUE(registry.destroy(stale));
    const auto replacement = registry.spawn({{}, kWorldMortalTag});
    ASSERT_EQ(replacement.index, stale.index);
    ASSERT_NE(replacement.generation, stale.generation);

    std::vector<GameplayFact> facts;
    GameplayRules::Commands commands;
    registry.drainFacts(facts);
    ASSERT_EQ(facts.size(), 4U);
    rules.dispatch(registry, facts, commands);
    ASSERT_EQ(commands.size(), 2U);
    EXPECT_EQ(registry.get(actor)->tags, kWorldMortalTag);
    for (const auto &command : commands)
        command(registry);
    commands.clear();
    EXPECT_EQ(registry.get(actor)->tags, kWorldMortalTag | kWorldDeadTag);
    EXPECT_EQ(registry.get(ordinary)->tags, 0U);
    EXPECT_EQ(registry.get(replacement)->tags, kWorldMortalTag);
    EXPECT_FLOAT_EQ(registry.health(ordinary).value(), 0.F);

    registry.drainFacts(facts);
    ASSERT_EQ(facts.size(), 1U);
    EXPECT_EQ(std::get<AttributeChanged>(facts.front()).attribute, Attribute::jump);
    rules.dispatch(registry, facts, commands);
    ASSERT_EQ(commands.size(), 1U);
    commands.front()(registry);
    EXPECT_EQ(registry.get(actor)->tags, kWorldMortalTag | kWorldDeadTag | responseTag);
}

TEST(GameplayEvents, EffectLifecycleFollowsTheClockAndKeepsSuppressedDeadlines) {
    EntityRegistry registry;
    GameplayRules rules;
    const auto first = registry.spawn({}), second = registry.spawn({});
    for (const auto actor : {first, second})
        ASSERT_TRUE(registry.attachAttribute(actor, Attribute::move, {1, 1, 1}));
    const EffectDefinition mild{"mild", "Mild", Attribute::move, 1.1F, 5};
    const EffectDefinition strong{"strong", "Strong", Attribute::move, 1.5F, 3};
    std::vector<EffectChanged> expirations;
    rules.onEffect(EffectChange::expired, [&](const EntityRegistry &, const EffectChanged &effect,
                                             GameplayRules::Commands &) {
        expirations.push_back(effect);
    });
    ASSERT_TRUE(registry.applyEffect(first, mild, 10));
    ASSERT_TRUE(registry.applyEffect(first, strong, 11));
    ASSERT_TRUE(registry.applyEffect(second, strong, 11));
    ASSERT_TRUE(registry.applyEffect(first, mild, 12)); // Refresh while suppressed.
    registry.advanceEffects(14);
    std::vector<GameplayFact> facts;
    GameplayRules::Commands commands;
    registry.drainFacts(facts);
    using Change = EffectChange;
    const std::array expected{Change::applied, Change::applied, Change::suppressed, Change::applied,
                              Change::refreshed, Change::expired, Change::resumed, Change::expired};
    ASSERT_EQ(facts.size(), expected.size());
    for (std::size_t i = 0; i < expected.size(); ++i)
        EXPECT_EQ(std::get<EffectChanged>(facts[i]).change, expected[i]);
    EXPECT_FALSE(std::get<EffectChanged>(facts[4]).active);
    EXPECT_EQ(std::get<EffectChanged>(facts[6]).id, "mild");
    rules.dispatch(registry, facts, commands);
    ASSERT_EQ(expirations.size(), 2U);
    EXPECT_EQ(expirations[0].entity, first);
    EXPECT_EQ(expirations[1].entity, second);
    EXPECT_EQ(expirations[0].tick, 14U);
    EXPECT_EQ(registry.effects(first, 14).front().remaining, 3U);

    registry.clearEffects(first);
    registry.advanceEffects(17);
    registry.drainFacts(facts);
    ASSERT_EQ(facts.size(), 1U);
    EXPECT_EQ(std::get<EffectChanged>(facts[0]).change, Change::cleared);
    EXPECT_EQ(std::get<EffectChanged>(facts[0]).tick, 14U);

    ASSERT_TRUE(registry.applyEffect(first, mild, 20));
    auto lastingStrong = strong;
    lastingStrong.durationTicks = 10;
    ASSERT_TRUE(registry.applyEffect(first, lastingStrong, 21));
    registry.drainFacts(facts);
    registry.advanceEffects(25);
    registry.drainFacts(facts);
    ASSERT_EQ(facts.size(), 1U);
    const auto &expired = std::get<EffectChanged>(facts[0]);
    EXPECT_EQ(expired.change, Change::expired);
    EXPECT_EQ(expired.id, "mild");
    EXPECT_FALSE(expired.active);
    ASSERT_TRUE(registry.destroy(first));
    registry.advanceEffects(40);
    registry.drainFacts(facts);
    EXPECT_TRUE(facts.empty());
}

TEST(GameplayEvents, LaboratoryLeverTogglesBothEntitiesOncePerAcceptedPress) {
    EXPECT_FALSE(WorldDefinition(WorldMode::mini).laboratory_lever());
    EXPECT_FALSE(WorldDefinition(WorldMode::peaceful).laboratory_lever());
    WorldPlay play(WorldMode::laboratory);
    ASSERT_TRUE(ready(play));
    const auto controls = play.definition().laboratory_lever();
    ASSERT_TRUE(controls);
    const auto leverDirection = normalized(controls->lever + Vec3{0, .30F, 0} - play.eye());
    const auto lampDirection = normalized(controls->lamp + Vec3{0, .30F, 0} - play.eye());
    const auto lever = play.hover(play.eye(), leverDirection);
    const auto lamp = play.hover(play.eye(), lampDirection);
    ASSERT_TRUE(lever && lever->entity && lamp && lamp->entity);
    ASSERT_EQ(lever->name, "Lever");
    EXPECT_EQ(lever->detail, "Off  |  F / X to flip");
    ASSERT_EQ(lamp->name, "Indicator lamp");
    EXPECT_EQ(lamp->detail, "Off");
    EXPECT_EQ(hud_gameplay_event(play), "Event | No facts yet");
    EXPECT_EQ(hud_lever_state(play), "Lever OFF  |  Lamp OFF");
    const auto model = [&](EntityHandle entity) {
        for (const auto &figure : play.figures())
            if (figure.entity == entity)
                return figure.model;
        return std::span<const SceneBox>{};
    };
    ASSERT_FALSE(model(*lever->entity).empty());
    ASSERT_FALSE(model(*lamp->entity).empty());
    const float handleDown = model(*lever->entity).back().center.y;
    const float lampDark = model(*lamp->entity).back().color.r;

    play.tick({}, lampDirection); // The indicator itself is only inspectable.
    EXPECT_TRUE(play.last_tick_facts().empty());
    play.tick({}, leverDirection);
    ASSERT_EQ(play.last_tick_facts().size(), 1U);
    const auto &press = std::get<EntityInteracted>(play.last_tick_facts()[0]);
    EXPECT_EQ(press.actor, play.player_handle());
    EXPECT_EQ(press.target, *lever->entity);
    const auto eventLine = hud_gameplay_event(play);
    EXPECT_NE(eventLine.find("Interact 0:1 -> "), std::string::npos);
    EXPECT_EQ(hud_lever_state(play), "Lever ON  |  Lamp ON");
    play.pump();
    ASSERT_FALSE(model(*lever->entity).empty());
    ASSERT_FALSE(model(*lamp->entity).empty());
    EXPECT_GT(model(*lever->entity).back().center.y, handleDown);
    EXPECT_GT(model(*lamp->entity).back().color.r, lampDark);
    EXPECT_EQ(play.hover(play.eye(), lampDirection)->detail, "On");
    play.tick({});
    EXPECT_TRUE(play.last_tick_facts().empty());
    EXPECT_EQ(hud_gameplay_event(play), eventLine);
    EXPECT_EQ(play.hover(play.eye(), lampDirection)->detail, "On");

    play.tick({}, leverDirection);
    ASSERT_EQ(play.last_tick_facts().size(), 1U);
    play.pump();
    EXPECT_EQ(play.hover(play.eye(), lampDirection)->detail, "Off");
    EXPECT_EQ(hud_lever_state(play), "Lever OFF  |  Lamp OFF");
    EXPECT_EQ(model(*lever->entity).back().center.y, handleDown);
    EXPECT_EQ(model(*lamp->entity).back().color.r, lampDark);
}


TEST(GameplayEvents, SharedItemCapabilityIsIndependentOfWorldAndPlayerUi) {
    constexpr PlayerUiVisibility hidden{false, false, false};
    for (const auto mode : {WorldMode::peaceful, WorldMode::mini, WorldMode::laboratory}) {
        SCOPED_TRACE(static_cast<int>(mode));
        auto content = authored();
        content.health.initial = 50.F;
        WorldPlay play(mode, nullptr, WorldPlay::default_config(mode), content);
        ASSERT_TRUE(ready(play));
        EntityHandle pickup;
        if (mode == WorldMode::laboratory) {
            ASSERT_FALSE(play.definition().item_placements().empty());
            play.teleport({24.F, 4.F, 8.55F});
            ASSERT_TRUE(ready(play));
            const auto figures = play.figures();
            const auto berry = std::ranges::find(figures, "Birchberry", &WorldFigure::name);
            ASSERT_NE(berry, figures.end());
            pickup = berry->entity.value();
        } else {
            EXPECT_TRUE(play.definition().item_placements().empty());
            EXPECT_FALSE(play.place_item("missing", play.position()));
            const auto placed = play.place_item("birchberry", play.position() + Vec3{0, .10F, .85F});
            ASSERT_TRUE(placed);
            pickup = *placed;
            play.pump();
        }
        const auto *onGround = play.entities().get(pickup);
        ASSERT_TRUE(onGround);
        const auto direction = onGround->position + Vec3{0, .15F, 0} - play.eye();
        play.tick({}, {}, ItemUseRequest{pickup}); // Can't use a pickup before it is in the bag.
        EXPECT_TRUE(play.last_tick_facts().empty());
        play.tick({}, direction);
        ASSERT_EQ(play.held_item(), "Birchberry");
        ASSERT_TRUE(play.held_item_use());
        const auto held = *play.held_item_use();
        const auto slots = world_action_slots(play);
        ui::ActionBar bar;
        EXPECT_FALSE(world_action_for_key(bar, slots, SDL_SCANCODE_1, {}, hidden));
        EXPECT_EQ(player_panel_action(PlayerPanel::closed, SDL_SCANCODE_B, bag_input_view(play), hidden).panel,
                  PlayerPanel::closed);
        play.tick({}, {}, ItemUseRequest{{held.item.index, held.item.generation + 1}});
        EXPECT_EQ(play.held_item(), "Birchberry");
        EXPECT_TRUE(play.last_tick_facts().empty());
        const auto action = world_action_for_key(bar, slots, SDL_SCANCODE_1, {});
        ASSERT_TRUE(action);
        EXPECT_EQ(item_request(*action).item, held.item);
        const auto bag = bag_input_view(play);
        const ui::BagPanel bagPanel;
        const auto left = bagPanel.click({640, 360}, bag, {160, 180, 0}, ui::PointerButton::primary);
        const auto right = bagPanel.click({640, 360}, bag, {160, 180, 0}, ui::PointerButton::secondary);
        const auto click = bar.click({320, 200}, slots, {26, 160, 0});
        ASSERT_EQ(left, action);
        ASSERT_EQ(right, action);
        ASSERT_EQ(click, action);
        // The engine trusts the held identity, not a UI component or an active panel.
        play.tick({}, {}, mode == WorldMode::laboratory ? item_request(*action) : held);
        EXPECT_TRUE(play.held_item().empty());
        EXPECT_FLOAT_EQ(play.health(), 76.F);
        ASSERT_EQ(play.player_effects().size(), 1U);
        EXPECT_EQ(play.player_effects()[0].name, "Birchberry");
        const auto used = std::ranges::count_if(play.last_tick_facts(), [](const auto &fact) {
            return std::holds_alternative<ItemUsed>(fact);
        });
        ASSERT_EQ(used, 1);
        const auto &fact = std::get<ItemUsed>(play.last_tick_facts().back());
        EXPECT_EQ(fact.definition, "birchberry");
        EXPECT_EQ(fact.item, pickup);
        EXPECT_EQ(fact.actor, play.player_handle());
        EXPECT_NE(hud_gameplay_event(play).find("Used birchberry"), std::string::npos);

        GameplayRules observers;
        unsigned observations = 0;
        observers.onItemUsed([&](const EntityRegistry &, const ItemUsed &seen, GameplayRules::Commands &) {
            EXPECT_EQ(seen.item, pickup);
            ++observations;
        });
        GameplayRules::Commands commands;
        observers.dispatch(play.entities(), play.last_tick_facts(), commands);
        EXPECT_EQ(observations, 1U);
        for (const auto replay : {item_request(*left), item_request(*right), item_request(*click), held}) {
            play.tick({}, {}, replay);
            EXPECT_TRUE(play.last_tick_facts().empty());
            EXPECT_FLOAT_EQ(play.health(), 76.F);
        }
    }
}


TEST(LaboratoryEnvironment, InteractMovesTheRenderedSolidAndRejectsAnOccupiedDoorway) {
    WorldPlay play(WorldMode::laboratory);
    ASSERT_TRUE(ready(play));
    const auto fixture = play.definition().laboratory_partition();
    ASSERT_TRUE(fixture);
    const auto middle = (fixture->closed.min + fixture->closed.max) * .5F;
    const Vec3 near{middle.x + 1.4F, fixture->closed.min.y, middle.z};
    ASSERT_TRUE(move_until(play, {{0, 0, 1}}, [&] { return play.position().z >= middle.z; }));
    ASSERT_TRUE(move_until(play, {{-1, 0, 0}}, [&] { return play.position().x <= near.x; }));
    EXPECT_EQ(play.definition().laboratory_room(play.position()), "Environment");
    const auto figure_bounds = [&]() {
        const auto figures = play.figures();
        const auto solid = std::ranges::find(figures, "Partition", &WorldFigure::name);
        EXPECT_NE(solid, figures.end());
        return solid != figures.end() ? solid->bounds : Aabb{};
    };
    const auto press = [&](std::size_t control) {
        const auto direction = fixture->switches[control] + Vec3{0, .30F, 0} - play.eye();
        const auto target = play.hover(play.eye(), direction);
        ASSERT_TRUE(target);
        ASSERT_EQ(target->name, "Partition control");
        play.tick({}, direction);
        EXPECT_TRUE(std::ranges::none_of(play.last_tick_facts(), [](const auto &fact) {
            return std::holds_alternative<SolidMoved>(fact);
        }));
        play.tick({});
    };

    EXPECT_EQ(figure_bounds().min, fixture->closed.min);
    EXPECT_FALSE(move_until(play, {{-1, 0, 0}}, [&] { return play.position().x < middle.x; }, 90));
    press(0);
    ASSERT_EQ(play.last_tick_facts().size(), 1U);
    const auto &opened = std::get<SolidMoved>(play.last_tick_facts().front());
    EXPECT_EQ(opened.before.min, fixture->closed.min);
    EXPECT_EQ(opened.after.min, fixture->raisedMinimum);
    EXPECT_EQ(figure_bounds().min, fixture->raisedMinimum);

    play.teleport({middle.x, near.y, middle.z});
    ASSERT_TRUE(ready(play));
    press(0);
    EXPECT_TRUE(play.last_tick_facts().empty());
    EXPECT_EQ(figure_bounds().min, fixture->raisedMinimum);
    ASSERT_TRUE(move_until(play, {{-1, 0, 0}}, [&] { return play.position().x < middle.x - 1.4F; }, 120));
    press(1);
    ASSERT_EQ(play.last_tick_facts().size(), 1U);
    const auto &closed = std::get<SolidMoved>(play.last_tick_facts().front());
    EXPECT_EQ(closed.after.min, fixture->closed.min);
    EXPECT_EQ(figure_bounds().min, fixture->closed.min);
    EXPECT_FALSE(move_until(play, {{1, 0, 0}}, [&] { return play.position().x > middle.x; }, 90));
    press(1);
    ASSERT_EQ(play.last_tick_facts().size(), 1U);
    EXPECT_EQ(figure_bounds().min, fixture->raisedMinimum);
    ASSERT_TRUE(move_until(play, {{1, 0, 0}}, [&] { return play.position().x > middle.x + 1.F; }, 120));
}


TEST(PlayerUiRelease, NativeMouseDownUsesTheBagRowOrSelectedItemOnce) {
    const auto mode = WorldMode::laboratory;
    WorldPlay play(mode, nullptr, WorldPlay::default_config(mode), authored());
    ASSERT_TRUE(ready(play));
    ui::ActionBar bar;
    PlayerClickContext context{PlayerPanel::bag, false, false, {}, {640, 360}, {160, 180, 0}, 80.F};
    SDL_Event event{};
    event.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    event.button.button = SDL_BUTTON_LEFT;

    const auto acquire = [&]() {
        const auto position = play.position() + Vec3{0, .10F, .85F};
        const auto item = play.place_item("birchberry", position);
        ASSERT_TRUE(item);
        play.pump();
        play.tick({}, position + Vec3{0, .15F, 0} - play.eye());
        ASSERT_EQ(play.held_item(), "Birchberry");
    };
    const auto commit_once = [&](const PlayerClickAction &click) {
        ASSERT_TRUE(click.item);
        play.tick({}, {}, click.item);
        EXPECT_TRUE(play.held_item().empty());
        EXPECT_EQ(std::ranges::count_if(play.last_tick_facts(), [](const auto &fact) {
            return std::holds_alternative<ItemUsed>(fact);
        }), 1);
        play.tick({}, {}, click.item);
        EXPECT_TRUE(std::ranges::none_of(play.last_tick_facts(), [](const auto &fact) {
            return std::holds_alternative<ItemUsed>(fact);
        }));
    };

    EXPECT_FALSE(player_click_action(event, context, bar, play).item);
    for (const auto button : {SDL_BUTTON_LEFT, SDL_BUTTON_RIGHT}) {
        acquire();
        event.button.button = static_cast<Uint8>(button);
        const auto click = player_click_action(event, context, bar, play);
        EXPECT_EQ(click.panel, PlayerPanel::closed);
        commit_once(click);
    }

    acquire();
    event.button.button = SDL_BUTTON_LEFT;
    context.panel = PlayerPanel::closed;
    bar.move_selection(1);
    EXPECT_FALSE(player_click_action(event, context, bar, play).item);
    bar.move_selection(-1);
    context.paused = true;
    EXPECT_FALSE(player_click_action(event, context, bar, play).item);
    context.paused = false;
    event.type = SDL_EVENT_MOUSE_BUTTON_UP;
    EXPECT_FALSE(player_click_action(event, context, bar, play).item);
    event.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    context.panel = PlayerPanel::map;
    EXPECT_FALSE(player_click_action(event, context, bar, play).item);
    context.panel = PlayerPanel::closed;
    context.barPointer = true;
    context.pixel = {160, 180, 0};
    EXPECT_FALSE(player_click_action(event, context, bar, play).item);
    context.pixel = {36, 255, 0};
    commit_once(player_click_action(event, context, bar, play));

    acquire();
    context.barPointer = false;
    event.button.button = SDL_BUTTON_RIGHT;
    EXPECT_FALSE(player_click_action(event, context, bar, play).item);
    event.button.button = SDL_BUTTON_LEFT;
    commit_once(player_click_action(event, context, bar, play));

    acquire();
    context.visible.actionBar = false;
    commit_once(player_click_action(event, context, bar, play));
}
