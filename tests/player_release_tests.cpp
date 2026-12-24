#include "../app/choice_form_screen.hpp"
#include "../app/graphics_lab.hpp"
#include "../app/player_panels.hpp"
#include "../app/preferences.hpp"
#include "../app/world_gamepad.hpp"
#include "../app/stream_menu.hpp"
#include "../app/performance_hud.hpp"
#include "../app/world_hud.hpp"
#include "../app/world_map.hpp"
#include "../games/birch_demo/demo_world_play.hpp"
#include "../games/dangerous_cavern/class_equipment_input.hpp"
#include "../games/dangerous_cavern/controls.hpp"
#include "birch/loot_panel.hpp"
#include "birch/script.hpp"
#include "birch/world_gameplay_rules.hpp"
#include "birch/world_play.hpp"
#include <fstream>
#include <gtest/gtest.h>
#include <limits>
#include <sqlite3.h>
#include <sstream>
#include <thread>

using namespace birch;
using namespace birch_demo;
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

TEST(ReleasePreferences, StreamEditsAreStagedUntilSave) {
    StreamMenu menu;
    auto settings = streamPresets[0].values;
    menu.open(settings);
    menu.key(SDL_SCANCODE_RIGHT, settings);
    menu.key(SDL_SCANCODE_ESCAPE, settings);
    EXPECT_EQ(settings, streamPresets[0].values);
    menu.open(settings);
    menu.key(SDL_SCANCODE_RIGHT, settings);
    menu.key(SDL_SCANCODE_DOWN, settings);
    menu.key(SDL_SCANCODE_RIGHT, settings);
    for (std::size_t i = 0; i < streamFields.size(); ++i) menu.key(SDL_SCANCODE_DOWN, settings);
    menu.key(SDL_SCANCODE_RETURN, settings);
    EXPECT_FALSE(menu.active());
    EXPECT_EQ(settings.radius, streamPresets[1].values.radius + 1);
    EXPECT_EQ(settings.ramMiB, streamPresets[1].values.ramMiB);
    EXPECT_EQ(stream_name(settings), "Custom");
}

TEST(ReleasePreferences, StreamSheetAndFrameGraphFitSmallAndWideDrawables) {
    for (const auto size : {WorldSettings::Size{640, 360}, {1280, 720}, {1920, 1080}}) {
        const float w = static_cast<float>(size.width), h = static_cast<float>(size.height);
        for (const auto &preset : streamPresets) {
            auto list = make_world_ui();
            StreamMenu menu;
            menu.open(preset.values);
            menu.draw(list, w, h);
            ASSERT_FALSE(list.vertices.empty());
            MetricHistory frames;
            for (int i = 0; i < 130; ++i) frames.add(static_cast<float>(i));
            list.text_style = DrawList::TextStyle::personal;
            const DebugPanel panel{list, 10, 40, 296};
            panel.box(80);
            panel.frames(frames, 129);
            for (const auto &v : list.vertices) {
                ASSERT_GE(v.position.x, 0.F);
                ASSERT_GE(v.position.y, 0.F);
                ASSERT_LE(v.position.x, w);
                ASSERT_LE(v.position.y, h);
            }
        }
    }
}

TEST(ReleasePreferences, RoundTripsAcceptedPreferencesWithoutSavingOverrides) {
    DisposableDatabase database{test_file("roundtrip")};
    {
        PreferencesStore app(database.path);
        ASSERT_TRUE(app.error().empty()) << app.error();
        auto before = app.current;
        app.current.fov = 84;
        app.current.settings.invertY = true;
        app.current.settings.mouseSensitivity = 63;
        app.current.settings.stickSensitivity = 175;
        app.current.settings.dayNight = true;
        app.current.settings.showFps = false;
        app.current.settings.showCoordinates = false;
        app.current.settings.showHeldDetails = false;
        app.current.settings.walkingBob = WalkingBob::subtle;
        app.current.settings.showGameTime = false;
        app.current.settings.antialiasing = birch::Antialiasing::msaa2;
        app.current.settings.enhancedLighting = true;
        app.current.settings.contactLevel = 1;
        app.current.settings.target = 2;
        app.current.settings.renderDistance = 327;
        app.current.settings.window = {1600, 900};
        app.current.settings.sound.master = .25F;
        app.current.settings.sound.mono = true;
        app.current.terrain = streamPresets[2].values;
        app.current.terrain.workers = 4;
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
        EXPECT_EQ(prefs.settings.mouseSensitivity, 63);
        EXPECT_EQ(prefs.settings.stickSensitivity, 175);
        EXPECT_FALSE(prefs.settings.showFps);
        EXPECT_FALSE(prefs.settings.showCoordinates);
        EXPECT_FALSE(prefs.settings.showHeldDetails);
        EXPECT_EQ(prefs.settings.walkingBob, WalkingBob::subtle);
        EXPECT_FALSE(prefs.settings.showGameTime);
        EXPECT_EQ(prefs.settings.antialiasing, birch::Antialiasing::msaa2);
        EXPECT_TRUE(prefs.settings.enhancedLighting);
        EXPECT_EQ(prefs.settings.contactLevel, 1U);
        EXPECT_EQ(WorldSettings::targets.at(prefs.settings.target), 60);
        EXPECT_EQ(prefs.settings.renderDistance, 327);
        EXPECT_EQ(prefs.settings.window.width, 1600);
        EXPECT_FLOAT_EQ(prefs.settings.sound.master, .25F);
        EXPECT_FLOAT_EQ(prefs.settings.sound.ambience, .50F);
        EXPECT_TRUE(prefs.settings.sound.mono);
        EXPECT_EQ(prefs.terrain.ramMiB, 16384);
        EXPECT_EQ(prefs.terrain.cells, 256);
        EXPECT_EQ(prefs.terrain.workers, 4);
        restarted.reset();
    }
    PreferencesStore reset(database.path);
    EXPECT_FLOAT_EQ(reset.current.fov, 78);
    EXPECT_FALSE(reset.current.settings.invertY);
    EXPECT_EQ(reset.current.settings.mouseSensitivity, 100);
    EXPECT_EQ(reset.current.settings.stickSensitivity, 100);
    EXPECT_TRUE(reset.current.settings.showFps);
    EXPECT_TRUE(reset.current.settings.showCoordinates);
    EXPECT_TRUE(reset.current.settings.showGameTime);
    EXPECT_EQ(reset.current.settings.walkingBob, WalkingBob::normal);
    EXPECT_EQ(reset.current.settings.antialiasing, birch::Antialiasing::msaa4);
    EXPECT_FALSE(reset.current.settings.enhancedLighting);
    EXPECT_EQ(reset.current.settings.contactLevel, 2U);
    EXPECT_EQ(reset.current.settings.renderDistance, WorldSettings{}.renderDistance);
}

TEST(ReleasePreferences, CavernControlsSaveRebindingAndCancelConflicts) {
    DisposableDatabase database{test_file("cavern-keys")};
    {
        PreferencesStore app(database.path);
        const auto before = app.current;
        dangerous_cavern::Controls controls(app.current.keyBindings);
        controls.open_menu();
        const auto press = [&](SDL_Scancode code, bool gamepad = false) {
            SDL_Event event{};
            event.type = SDL_EVENT_KEY_DOWN;
            event.key.scancode = code;
            controls.menu(event, app.current.keyBindings, {800,600}, {}, gamepad);
        };
        for (int i = 0; i < 8; ++i)
            press(SDL_SCANCODE_DOWN);
        press(SDL_SCANCODE_RETURN);
        press(SDL_SCANCODE_W); // In use by Forward.
        EXPECT_EQ(controls.key(SDL_SCANCODE_F), SDL_SCANCODE_F);
        press(SDL_SCANCODE_ESCAPE);
        EXPECT_TRUE(controls.menu_open());
        EXPECT_TRUE(app.current.keyBindings.empty());

        press(SDL_SCANCODE_RETURN, true);
        press(SDL_SCANCODE_3); // The hotbar stays on the number keys.
        press(SDL_SCANCODE_Y); // The Skills bag still needs Accept.
        EXPECT_TRUE(app.current.keyBindings.empty());
        press(SDL_SCANCODE_U);
        EXPECT_EQ(controls.key(SDL_SCANCODE_F), SDL_SCANCODE_U);
        EXPECT_EQ(controls.translate(SDL_SCANCODE_F), SDL_SCANCODE_UNKNOWN);
        EXPECT_EQ(controls.translate(SDL_SCANCODE_U), SDL_SCANCODE_F);
        EXPECT_EQ(gamepad_key(SDL_GAMEPAD_BUTTON_WEST, false), SDL_SCANCODE_F);
        app.persist_changes(before);
        ASSERT_TRUE(app.error().empty()) << app.error();
    }
    {
        PreferencesStore app(database.path);
        const auto before = app.current;
        dangerous_cavern::Controls controls(app.current.keyBindings);
        ASSERT_EQ(controls.key(SDL_SCANCODE_F), SDL_SCANCODE_U);
        controls.open_menu();
        SDL_Event event{};
        event.type = SDL_EVENT_KEY_DOWN;
        event.key.scancode = SDL_SCANCODE_DELETE;
        controls.menu(event, app.current.keyBindings, {800,600}, {}, false);
        EXPECT_EQ(controls.translate(SDL_SCANCODE_F), SDL_SCANCODE_F);
        app.persist_changes(before);
    }
    PreferencesStore reset(database.path);
    EXPECT_TRUE(reset.current.keyBindings.empty());
}

TEST(ReleasePreferences, CavernEquipmentKeepsLegacyBindingsAndCastsOnMatchingRelease) {
    std::string bindings;
    for (const auto key : {SDL_SCANCODE_E, SDL_SCANCODE_S, SDL_SCANCODE_A, SDL_SCANCODE_D,
                           SDL_SCANCODE_SPACE, SDL_SCANCODE_C, SDL_SCANCODE_LSHIFT,
                           SDL_SCANCODE_LCTRL, SDL_SCANCODE_F, SDL_SCANCODE_R,
                           SDL_SCANCODE_B, SDL_SCANCODE_M, SDL_SCANCODE_J})
        bindings += std::to_string(static_cast<int>(key)) + ",";
    dangerous_cavern::Controls controls(bindings);
    EXPECT_EQ(controls.key(SDL_SCANCODE_W), SDL_SCANCODE_E);
    EXPECT_EQ(controls.key(SDL_SCANCODE_E), SDL_SCANCODE_U);
    EXPECT_EQ(controls.translate(SDL_SCANCODE_U), SDL_SCANCODE_E);
    EXPECT_EQ(controls.translate(SDL_SCANCODE_E), SDL_SCANCODE_W);

    dangerous_cavern::ClassEquipmentInput input;
    unsigned committed{};
    const auto cast = [&] { ++committed; };
    SDL_Event key{};
    key.type = SDL_EVENT_KEY_DOWN;
    key.key.scancode = controls.translate(SDL_SCANCODE_U);
    EXPECT_TRUE(input.event(key, false, cast));
    EXPECT_FALSE(input.aiming());
    EXPECT_TRUE(input.event(key, true, cast));
    EXPECT_TRUE(input.aiming());
    key.key.repeat = true;
    EXPECT_TRUE(input.event(key, true, cast));
    EXPECT_EQ(committed, 0U);
    SDL_Event pad{};
    pad.type = SDL_EVENT_GAMEPAD_BUTTON_UP;
    pad.gbutton.button = SDL_GAMEPAD_BUTTON_LEFT_SHOULDER;
    EXPECT_TRUE(input.event(pad, true, cast));
    EXPECT_EQ(committed, 0U);
    key.type = SDL_EVENT_KEY_UP;
    EXPECT_TRUE(input.event(key, true, cast));
    EXPECT_EQ(committed, 1U);
    EXPECT_FALSE(input.aiming());

    pad.type = SDL_EVENT_GAMEPAD_BUTTON_DOWN;
    EXPECT_TRUE(input.event(pad, true, cast));
    EXPECT_TRUE(input.aiming());
    SDL_Event cancel{};
    cancel.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    cancel.button.button = SDL_BUTTON_RIGHT;
    EXPECT_TRUE(input.event(cancel, true, cast));
    EXPECT_FALSE(input.aiming());
    pad.type = SDL_EVENT_GAMEPAD_BUTTON_UP;
    EXPECT_TRUE(input.event(pad, true, cast));
    EXPECT_EQ(committed, 1U);
}

TEST(ReleasePreferences, IgnoresInvalidLookRatesWithoutDiscardingOtherSettings) {
    DisposableDatabase database{test_file("sensitivity")};
    {
        PreferencesStore app(database.path);
        ASSERT_TRUE(app.error().empty()) << app.error();
        const auto before = app.current;
        app.current.settings.invertY = true;
        app.current.settings.mouseSensitivity = 0;
        app.current.settings.walkingBob = static_cast<WalkingBob>(99);
        app.current.settings.stickSensitivity = 401;
        app.persist_changes(before);
        ASSERT_TRUE(app.error().empty()) << app.error();
    }
    PreferencesStore restarted(database.path);
    ASSERT_TRUE(restarted.error().empty()) << restarted.error();
    EXPECT_TRUE(restarted.current.settings.invertY);
    EXPECT_EQ(restarted.current.settings.mouseSensitivity, 100);
    EXPECT_EQ(restarted.current.settings.walkingBob, WalkingBob::normal);
    EXPECT_EQ(restarted.current.settings.stickSensitivity, 100);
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
    const DemoWorldDefinition lab(WorldMode::laboratory);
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
    DemoWorldPlay play(WorldMode::laboratory);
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

TEST(LaboratoryRelease, ActorBreathUsesWorldTicksAndRelocationPreservesWounds) {
    DemoWorldPlay play(WorldMode::laboratory);
    const auto shore = play.definition().landmarks()[1].position;
    play.teleport(shore);
    ASSERT_TRUE(ready(play));
    ASSERT_TRUE(move_until(play, {{0, 0, 1}}, [&] { return play.position().z >= 16.F; }));
    ASSERT_TRUE(move_until(play, {{0, 0, 1}, false, false, 0, -.75F},
                           [&] { return play.breath_submerged(); }));
    for (int tick = 0; tick < 40; ++tick)
        play.tick({{}, false, false, -1});
    const auto actor = play.spawn_mortal_entity(play.position(), {0.F,100.F,60.F});
    ASSERT_TRUE(actor);
    play.tick({});
    EXPECT_FALSE(play.breath_submerged(*actor));
    ASSERT_TRUE(play.enable_actor_breath(*actor));
    play.tick({});
    EXPECT_TRUE(play.breath_submerged(*actor));
    EXPECT_EQ(play.breath_ticks(*actor), kWorldBreathTicks - 1);
    ASSERT_TRUE(play.enable_actor_breath(*actor));
    play.tick({});
    EXPECT_EQ(play.breath_ticks(*actor), kWorldBreathTicks - 2);
    ASSERT_TRUE(play.relocate_actor(*actor, shore));
    play.tick({});
    EXPECT_EQ(play.breath_ticks(*actor), kWorldBreathTicks);
    EXPECT_EQ(play.entity_health(*actor), 60.F);
    const auto shot = play.launch_projectile({*actor, shore + Vec3{0,1,0}, {1,0,0}, {}, 1.F});
    ASSERT_TRUE(shot);
    EXPECT_FALSE(play.cancel_projectile(*actor));
    EXPECT_TRUE(play.cancel_projectile(*shot));
    EXPECT_FALSE(play.cancel_projectile(*shot));
    EXPECT_TRUE(play.game_projectiles().empty());
    EXPECT_FALSE(play.entity_alive(*shot));
}

TEST(LaboratoryRelease, SafeDiveDrowningSurfacingAndZeroHealth) {
    DemoWorldPlay play(WorldMode::laboratory);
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
    DemoWorldPlay play;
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
    DemoWorldPlay play(WorldMode::laboratory, nullptr, birch_demo::demo_streaming_config(WorldMode::laboratory),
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
        EXPECT_EQ(aim->pickup, PickupAvailability::ready);
        EXPECT_FALSE(aim->interactable);
        play.tick({}, target - play.eye());
        // A pickup transfers the existing entity; consumption ends its lifetime.
        EXPECT_TRUE(play.entities().alive(id));
        EXPECT_FALSE(std::ranges::any_of(play.figures(), [id](const WorldFigure &v) { return v.entity == id; }));
        ASSERT_TRUE(play.held_item_use());
        EXPECT_EQ(play.held_item_use()->item, id);
        EXPECT_EQ(play.held_item(), item.name);
        ASSERT_NE(play.held_item_definition(), nullptr);
        EXPECT_EQ(play.held_item_definition()->id, item.id);
        EXPECT_FLOAT_EQ(play.held_item_definition()->restoreHealth, item.restoreHealth);
        play.tick({}, {}, play.held_item_use());
        EXPECT_TRUE(play.held_item().empty());
        EXPECT_FALSE(play.entities().alive(id));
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
    DemoWorldPlay fresh(WorldMode::laboratory, nullptr, birch_demo::demo_streaming_config(WorldMode::laboratory), content);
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
    EXPECT_EQ(gamepad_key(SDL_GAMEPAD_BUTTON_DPAD_LEFT, true, true), SDL_SCANCODE_LEFT);
    EXPECT_EQ(gamepad_key(SDL_GAMEPAD_BUTTON_DPAD_RIGHT, true, true), SDL_SCANCODE_RIGHT);
    EXPECT_EQ(gamepad_key(SDL_GAMEPAD_BUTTON_DPAD_RIGHT, true), SDL_SCANCODE_UNKNOWN);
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
    DemoWorldPlay play(WorldMode::laboratory, nullptr, birch_demo::demo_streaming_config(WorldMode::laboratory),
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
    DemoWorldPlay play(WorldMode::laboratory, nullptr, birch_demo::demo_streaming_config(WorldMode::laboratory),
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
    DemoWorldPlay play(WorldMode::laboratory, nullptr, birch_demo::demo_streaming_config(WorldMode::laboratory),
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

TEST(PlayerUiRelease, StatusReadoutsHandleEveryCombinationWithoutStraySeparators) {
    EXPECT_EQ(status_readouts("FPS", "XYZ", "Time"), "FPS  |  XYZ  |  Time");
    EXPECT_EQ(status_readouts("FPS", {}, "Time"), "FPS  |  Time");
    EXPECT_EQ(status_readouts({}, "XYZ", "Time"), "XYZ  |  Time");
    EXPECT_EQ(status_readouts("FPS", "XYZ", {}), "FPS  |  XYZ");
    EXPECT_EQ(status_readouts("FPS", {}, {}), "FPS");
    EXPECT_EQ(status_readouts({}, "XYZ", {}), "XYZ");
    EXPECT_EQ(status_readouts({}, {}, "Time"), "Time");
    EXPECT_TRUE(status_readouts({}, {}, {}).empty());
}

TEST(PlayerUiRelease, GlassCardsAndMagazineSlots) {
    DrawList draw;
    const ui::ActionBar full(13), paired(3);
    EXPECT_LT(full.side_clearance({1440, 640}), 250.F);
    EXPECT_GT(full.side_clearance({1600, 640}), 260.F);
    EXPECT_GT(paired.side_clearance({1080, 640}), 260.F);
    ui::glass_card(draw, 10, 20, 214, 64);
    ASSERT_EQ(draw.blurRegions.size(), 1U);
    EXPECT_FLOAT_EQ(draw.blurRegions.front().w, 214.F);
    draw.clear_geometry();
    EXPECT_TRUE(draw.blurRegions.empty());
    EXPECT_TRUE(draw.vertices.empty());

    constexpr Color fill{.8F, .3F, .2F, 1.F};
    for (const int rounds : {0, 1, 19, 28}) {
        draw.clear_geometry();
        ui::segmented_meter(draw, 0, 0, 192, 5, rounds / 28.F, 28, fill);
        // Sample the face of every slot, including empty slots.
        for (int i = 0; i < 28; ++i) {
            bool face = false;
            for (const auto &v : draw.vertices) {
                if (std::abs(v.position.x - (i + .5F) * 192.F / 28) > 1.F ||
                    std::abs(v.position.y - 2.5F) > .1F || v.color.a == 0)
                    continue;
                EXPECT_EQ(v.color == fill, i < rounds);
                face = true;
            }
            EXPECT_TRUE(face);
        }
    }
}

TEST(PlayerUiRelease, RoundedMeterKeepsTheFillInsideBothCapsEvenAtOnePixel) {
    constexpr Color fill{.8F, .3F, .2F, 1.F};
    for (const auto fraction : {0.F, .01F, .25F, 1.F, 1.5F}) {
        SCOPED_TRACE(fraction);
        DrawList draw;
        ui::hud_meter(draw, 10.F, 20.F, 100.F, 8.F, fraction, panelInset, fill, true);
        bool track = false, rim = false, colored = false;
        float left = 110.F, right = 10.F;
        for (const auto &vertex : draw.vertices) {
            const auto p = vertex.position;
            const bool border = vertex.color == panelBorder;
            const float radius = border ? 5.F : 4.F;
            const float cx = std::clamp(p.x, 14.F, 106.F);
            EXPECT_LE(std::hypot(p.x - cx, p.y - 24.F), radius + .0001F);
            rim |= border;
            track |= vertex.color == panelInset;
            if (vertex.color == fill) {
                colored = true;
                left = std::min(left, p.x);
                right = std::max(right, p.x);
            }
        }
        EXPECT_TRUE(rim && track);
        EXPECT_EQ(colored, fraction > 0.F);
        if (colored) {
            EXPECT_FLOAT_EQ(left, 10.F);
            EXPECT_FLOAT_EQ(right - left, 100.F * std::min(1.F, fraction));
        }
    }
    DrawList square;
    ui::hud_meter(square, 10.F, 20.F, 100.F, 8.F, .25F, panelInset, fill, false);
    EXPECT_EQ(square.vertices.size(), 12U);
}

TEST(PlayerUiRelease, RoundedPlayerAndExperienceMetersKeepTheirColoredEndsCurved) {
    constexpr ui::Viewport viewport{1280, 800};
    const ui::ActionBar bar;
    const auto row = vitals_above_action_bar(viewport, bar, 48.F);
    ASSERT_TRUE(row);
    constexpr ResourceMeter pool{"Flux", {25, 100}, {.67F, .39F, .94F, 1.F}};
    DrawList draw;
    draw_primary_vitals(draw, 100.F, 100.F, false, pool, row, true);
    const ui::ExperienceBar xp{.rounded = true};
    xp.draw_below(draw, viewport, bar, 48.F, {83.F, 0.F, 166.F, 1});
    const ui::CastBar cast{.rounded = true};
    cast.draw(draw, viewport, .5F);
    for (const Color fill : {Color{.81F, .38F, .32F, 1.F}, pool.fill, xp.fill, cast.fill}) {
        float left = viewport.width, right = 0.F, top = viewport.height, bottom = 0.F;
        for (const auto &v : draw.vertices) {
            if (v.color != fill)
                continue;
            left = std::min(left, v.position.x);
            right = std::max(right, v.position.x);
            top = std::min(top, v.position.y);
            bottom = std::max(bottom, v.position.y);
        }
        ASSERT_LT(left, right);
        ASSERT_LT(top, bottom);
        for (const auto &v : draw.vertices)
            if (v.color == fill && (v.position.x == left || v.position.x == right))
                EXPECT_NEAR(v.position.y, (top + bottom) * .5F, .001F);
    }
}

TEST(PlayerUiRelease, PrimaryMetersStayCenteredAboveTheActualHotbarAndClearItsShortcuts) {
    const ui::ActionBar bar;
    constexpr ResourceMeter pool{"Focus", {25, 100}, {.31F, .88F, .52F, 1.F}};
    for (const auto viewport : {ui::Viewport{640, 480}, {800, 600}, {960, 540}, {1280, 720},
                                {1280, 800}, {1920, 1080}, {2560, 1369}, {3440, 1440}}) {
        SCOPED_TRACE(viewport.width);
        constexpr float bottom = 48.F;
        const auto row = vitals_above_action_bar(viewport, bar, bottom);
        ASSERT_TRUE(row);
        const auto badge = ui::AbilityBadge::beside_action_bar(viewport, bar, bottom);
        ASSERT_TRUE(badge);
        EXPECT_LT(row->center + vitalsGap * .5F + row->width, badge->x);
        DrawList slots;
        bar.draw(slots, viewport, {}, bottom);
        ASSERT_FALSE(slots.vertices.empty());
        const auto first = std::ranges::min_element(slots.vertices, {}, [](const auto &v) {return v.position.y;});
        EXPECT_FLOAT_EQ(row->top + row->height + vitalsGap, first->position.y);
        DrawList cards;
        EXPECT_EQ(draw_primary_vitals(cards, 67.5F, 100.F, false, pool, row), vitalsY);
        float left = viewport.width, right = 0.F, start = viewport.width, end = 0.F;
        for (const auto &v : cards.vertices) {
            left = std::min(left, v.position.x);
            right = std::max(right, v.position.x);
            EXPECT_GE(v.position.y, row->top);
            EXPECT_LE(v.position.y, row->top + row->height);
            if (v.color == pool.fill) {
                start = std::min(start, v.position.x);
                end = std::max(end, v.position.x);
            }
        }
        EXPECT_FLOAT_EQ(left + right, viewport.width);
        EXPECT_GT(start, row->center);
        EXPECT_FLOAT_EQ(end - start, .25F * (row->width - 2.F * std::round(9.F * row->scale)));
    }
}

TEST(PlayerUiRelease, SingleHealthCardCentersAndUndockedVitalsKeepTheirOldStack) {
    const ui::ActionBar bar;
    EXPECT_FALSE(vitals_above_action_bar({320, 240}, bar, 48.F));
    EXPECT_FALSE(vitals_above_action_bar({60, 40}, bar, 48.F));
    const auto row = vitals_above_action_bar({1280, 800}, bar, 48.F);
    ASSERT_TRUE(row);
    DrawList draw;
    EXPECT_EQ(draw_primary_vitals(draw, 100, 100, false, {}, row), vitalsY);
    ASSERT_FALSE(draw.vertices.empty());
    EXPECT_FLOAT_EQ(draw.vertices.front().position.x, 640.F);
    draw.vertices.clear();
    EXPECT_EQ(draw_primary_vitals(draw, 0, 100, true, {}, {}), vitalsY + vitalsHeight + vitalsGap);
    EXPECT_FLOAT_EQ(draw.vertices.front().position.x, vitalsX + vitalsWidth * .5F);
    const ResourceMeter pool{"Stamina", {0, 100}, {1.F, .4F, 0.F, 1.F}};
    EXPECT_EQ(draw_primary_vitals(draw, 60, 100, false, pool, {}), vitalsY + 2.F * (vitalsHeight + vitalsGap));
}

TEST(PlayerUiRelease, VitalsButtonsFitTheirLabelsAndUseTheActualPanelTargets) {
    const auto buttons = vitals_buttons({}, 1280.F);
    auto center = [](const auto &button) { return Vec3{button.x + button.w / 2.F, button.y + 5.F, 0.F}; };
    EXPECT_GT(buttons[0].x, 1000.F);
    DrawList measure;
    measure.text_style = DrawList::TextStyle::modern;
    for (const auto &button : buttons)
        EXPECT_FLOAT_EQ(button.w, vitalsButtonTextX + measure.text_width(button.label, vitalsButtonScale) +
                        vitalsButtonInset);
    const auto bagOnly = vitals_buttons({false, true, true}, 1280.F);
    EXPECT_FLOAT_EQ(bagOnly[1].w, buttons[1].w);
    EXPECT_FLOAT_EQ(bagOnly[1].x, buttons[1].x);
    EXPECT_FALSE(vitals_panel_at(PlayerPanel::closed, {}, 1280.F,
        {buttons[0].x + buttons[0].w + vitalsGap * .5F, buttons[0].y + 5.F, 0.F}));
    EXPECT_EQ(buttons[0].y, buttons[1].y);
    EXPECT_EQ(vitals_panel_at(PlayerPanel::closed, {}, 1280.F, center(buttons[0])), PlayerPanel::map);
    EXPECT_EQ(vitals_panel_at(PlayerPanel::map, {}, 1280.F, center(buttons[1])), PlayerPanel::bag);
    EXPECT_EQ(vitals_panel_at(PlayerPanel::bag, {}, 1280.F, center(buttons[1])), PlayerPanel::closed);
    EXPECT_FALSE(vitals_panel_at(PlayerPanel::closed, {false, false, true}, 1280.F, center(buttons[0])));
    EXPECT_FALSE(vitals_panel_at(PlayerPanel::closed, {}, 640.F, center(buttons[0])));
}

TEST(PlayerUiRelease, ModalRequiresAVisibleReplyAndAFreshGameplayPress) {
    ModalInput modal;
    EXPECT_FALSE(modal.take());
    modal.presented(true);
    EXPECT_TRUE(modal.take());
    EXPECT_FALSE(modal.take());
    modal.presented(true);
    EXPECT_TRUE(modal.take());
    EXPECT_FALSE(modal.gameplay_hold(true, true));
    EXPECT_FALSE(modal.gameplay_hold(true, false));
    EXPECT_FALSE(modal.gameplay_hold(false, false));
    EXPECT_TRUE(modal.gameplay_hold(true, false));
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

TEST(PlayerUiRelease, HitMarkerHoldsFadesAndStopsDrawing) {
    const ui::HitMarker marker;
    EXPECT_EQ(marker.opacity(100, {}), 0.F);
    EXPECT_EQ(marker.opacity(99, 100), 0.F);
    EXPECT_EQ(marker.opacity(100, 100), 1.F);
    EXPECT_EQ(marker.opacity(104, 100), 1.F);
    EXPECT_GT(marker.opacity(110, 100), 0.F);
    EXPECT_LT(marker.opacity(110, 100), 1.F);
    EXPECT_EQ(marker.opacity(118, 100), 0.F);
    DrawList draw;
    marker.draw(draw, {1280.F, 800.F}, 0.F);
    EXPECT_TRUE(draw.vertices.empty());
    marker.draw(draw, {1280.F, 800.F}, 1.F);
    EXPECT_EQ(draw.vertices.size(), 48U);
    DrawList critical;
    marker.draw(critical, {1280.F, 800.F}, 1.F, true);
    EXPECT_EQ(critical.vertices.size(), 96U);
    EXPECT_TRUE(std::ranges::all_of(critical.vertices, [](const DrawVertex &v) {
        return std::abs(v.position.x - 640.F) < 16.F && std::abs(v.position.y - 400.F) < 16.F;
    }));
}

TEST(PlayerUiRelease, ActionPromptFitsAndKeepsCallerFont) {
    DrawList draw;
    draw.text_style = DrawList::TextStyle::legacy;
    const ui::ActionPrompt prompt{ui::ActionPromptStyle{.scale=1.25F}};
    constexpr ui::Viewport view{320.F,240.F};
    prompt.draw(draw, view, "A very long item name that has to fit", "Pick up", "X");
    EXPECT_FALSE(draw.vertices.empty());
    EXPECT_EQ(draw.text_style, DrawList::TextStyle::legacy);
    EXPECT_TRUE(std::ranges::all_of(draw.vertices, [view](const DrawVertex &v) {
        return v.position.x >= 0.F && v.position.x <= view.width &&
               v.position.y >= 0.F && v.position.y <= view.height;
    }));
    const auto availableVertices = draw.vertices.size();
    draw.vertices.clear();
    prompt.draw(draw, view, "Shovel", "Pick up", "F", "Hands full");
    EXPECT_FALSE(draw.vertices.empty());
    EXPECT_LT(draw.vertices.size(), availableVertices);
    EXPECT_EQ(draw.text_style, DrawList::TextStyle::legacy);
}

TEST(PlayerUiRelease, FloatingNumberEntersRisesAndFadesThenStopsDrawing) {
    constexpr ui::Viewport viewport{1280.F, 800.F};
    constexpr Vec3 anchor{640.F, 400.F, 4.F};
    const ui::FloatingNumber popup;
    const auto start = popup.sample(0.F);
    const auto middle = popup.sample(.14F);
    const auto end = popup.sample(.50F);
    ASSERT_TRUE(start);
    ASSERT_TRUE(middle);
    ASSERT_TRUE(end);
    EXPECT_LT(start->scale, middle->scale);
    EXPECT_LT(start->rise, middle->rise);
    EXPECT_LT(middle->rise, end->rise);
    EXPECT_LT(end->opacity, middle->opacity);
    EXPECT_FALSE(popup.sample(-.01F));
    EXPECT_FALSE(popup.sample(popup.duration));
    EXPECT_FALSE(popup.sample(std::numeric_limits<float>::quiet_NaN()));

    DrawList draw;
    popup.draw(draw, viewport, anchor, 9.F, middle->rise / 100.F);
    ASSERT_FALSE(draw.vertices.empty());
    EXPECT_TRUE(std::ranges::any_of(draw.vertices, [&](const DrawVertex &v) {
        return v.color.r == popup.ink.r && v.color.g == popup.ink.g && v.color.b == popup.ink.b;
    }));
    draw.vertices.clear();
    popup.draw(draw, viewport, anchor, 9.F, popup.duration);
    popup.draw(draw, viewport, {-3.F, 400.F, 3.F}, 9.F, 0.F);
    popup.draw(draw, viewport, anchor, std::numeric_limits<float>::infinity(), 0.F);
    EXPECT_TRUE(draw.vertices.empty());
}

TEST(PlayerUiRelease, DamageNumbersUseOnlyConfirmedAndAppliedLocalHealthLoss) {
    EntityRegistry entities;
    const auto player = entities.spawn({});
    const auto other = entities.spawn({});
    const auto target = entities.spawn({});
    ASSERT_TRUE(entities.attachHealth(target, {0.F, 50.F, 20.F}));
    ASSERT_TRUE(entities.attachHealth(player, {0.F, 100.F, 100.F}));
    ASSERT_TRUE(entities.attachAttribute(target, Attribute::wet, {0.F, 1.F, 0.F}));
    ASSERT_TRUE(entities.changeAttribute(target, Attribute::health, -1.F)); // environmental damage
    ASSERT_TRUE(entities.applyHit(other, player, Attribute::health, -3.F)); // incoming
    ASSERT_TRUE(entities.applyHit(player, target, Attribute::wet, 1.F)); // non-health
    ASSERT_TRUE(entities.applyHit(player, target, Attribute::health, 2.F)); // heal
    ASSERT_TRUE(entities.applyHit(player, target, Attribute::health, -.5F));
    ASSERT_TRUE(entities.applyHit(player, target, Attribute::health, -99.F));
    EXPECT_FALSE(entities.applyHit(player, target, Attribute::health, -2.F)); // already zero
    std::vector<GameplayFact> facts;
    entities.drainFacts(facts);
    std::vector<float> shown;
    for (std::size_t i = 0; i < facts.size(); ++i)
        if (const auto damage = local_confirmed_damage(facts, i, player)) {
            EXPECT_EQ(damage->target, target);
            shown.push_back(damage->amount);
        }
    EXPECT_EQ(shown, (std::vector{.5F, 20.5F}));
}

TEST(PlayerUiRelease, CriticalProcScalesOnlyDamageAndReportsClampedLoss) {
    constexpr HitProcs always{.critical = {HitProcChance::certain}};
    EntityRegistry entities;
    const auto attacker = entities.spawn({});
    const auto target = entities.spawn({});
    ASSERT_TRUE(entities.attachHealth(target, {0.F, 40.F, 25.F}));
    ASSERT_TRUE(entities.attachAttribute(target, Attribute::wet, {0.F, 1.F, 0.F}));
    ASSERT_TRUE(entities.applyHit(attacker, target, Attribute::health, -12.F, always));
    EXPECT_EQ(entities.health(target), 7.F);
    ASSERT_TRUE(entities.applyHit(attacker, target, Attribute::health, -12.F, always));
    EXPECT_FALSE(entities.applyHit(attacker, target, Attribute::health, -12.F, always));
    ASSERT_TRUE(entities.applyHit(attacker, target, Attribute::health, 5.F, always));
    ASSERT_TRUE(entities.applyHit(attacker, target, Attribute::wet, 1.F, always));
    EXPECT_FALSE(entities.applyHit(attacker, target, Attribute::health, -1.F, {{10001}}));
    std::vector<GameplayFact> facts;
    entities.drainFacts(facts);
    ASSERT_EQ(facts.size(), 8U);
    EXPECT_EQ(std::get<EntityHitConfirmed>(facts[1]).proc, HitProc::critical);
    EXPECT_EQ(std::get<EntityHitConfirmed>(facts[3]).proc, HitProc::critical);
    EXPECT_EQ(std::get<EntityHitConfirmed>(facts[5]).proc, HitProc::none);
    EXPECT_EQ(std::get<EntityHitConfirmed>(facts[7]).proc, HitProc::none);
    EXPECT_EQ(std::get<EntityHitConfirmed>(facts[5]).appliedDelta, 5.F);
    const auto primary = local_confirmed_damage(facts, 1, attacker);
    const auto killing = local_confirmed_damage(facts, 3, attacker);
    ASSERT_TRUE(primary && killing);
    EXPECT_EQ(primary->amount, 18.F);
    EXPECT_EQ(killing->amount, 7.F);
    EXPECT_EQ(killing->proc, HitProc::critical);
}

TEST(PlayerUiRelease, HitProcSequenceIsRepeatableAndRejectedHitsDoNotAdvanceIt) {
    const auto outcomes = [](bool addRejected) {
        EntityRegistry entities(8, 42);
        const auto actor = entities.spawn({});
        const auto target = entities.spawn({});
        const auto dead = entities.spawn({});
        EXPECT_TRUE(entities.attachHealth(target, {0.F, 10000.F, 10000.F}));
        EXPECT_TRUE(entities.attachHealth(dead, {0.F, 100.F, 0.F}));
        constexpr HitProcs odds{.critical = {1500}};
        std::vector<GameplayFact> facts;
        std::vector<HitProc> result;
        for (int i = 0; i < 2048; ++i) {
            if (addRejected) {
                EXPECT_FALSE(entities.applyHit(actor, {}, Attribute::health, -1.F, odds));
                EXPECT_FALSE(entities.applyHit(actor, dead, Attribute::health, -1.F, odds));
            }
            EXPECT_TRUE(entities.applyHit(actor, target, Attribute::health, -1.F, odds));
            entities.drainFacts(facts);
            result.push_back(std::get<EntityHitConfirmed>(facts.back()).proc);
        }
        return result;
    };
    const auto sequence = outcomes(false);
    EXPECT_EQ(sequence, outcomes(true));
    const auto criticalCount = std::ranges::count(sequence, HitProc::critical);
    EXPECT_GT(criticalCount, 260);
    EXPECT_LT(criticalCount, 360);
    EXPECT_FALSE(HitProcChance{}.succeeds(0));
    EXPECT_TRUE(HitProcChance{10000}.succeeds(UINT32_MAX));
}

TEST(PlayerUiRelease, WorldAnchorUsesDrawablePerspectiveAndRejectsInvisiblePoints) {
    const CameraView camera{{10.F, 2.F, 3.F}, {10.F, 2.F, 4.F}, 90.F, 20.F};
    constexpr ui::Viewport viewport{640.F, 480.F};
    const auto center = ui::project_world_anchor(camera, viewport, {10.F, 2.F, 13.F});
    ASSERT_TRUE(center);
    EXPECT_EQ(*center, (Vec3{320.F, 240.F, 10.F}));
    const auto offset = ui::project_world_anchor(camera, viewport, {15.F, 7.F, 13.F});
    ASSERT_TRUE(offset);
    EXPECT_NEAR(offset->x, 440.F, .001F);
    EXPECT_NEAR(offset->y, 120.F, .001F);
    EXPECT_FALSE(ui::project_world_anchor(camera, viewport, {10.F, 2.F, 2.F}));
    EXPECT_FALSE(ui::project_world_anchor(camera, viewport, {10.F, 2.F, 24.F}));
    EXPECT_FALSE(ui::project_world_anchor(camera, viewport, {50.F, 2.F, 13.F}));

    auto banked = camera;
    for (float sign : {-1.F, 1.F}) {
        banked.roll = sign * 1.57079633F;
        const auto side = ui::project_world_anchor(banked, viewport, {15.F, 2.F, 13.F});
        ASSERT_TRUE(side);
        EXPECT_NEAR(side->x, 320.F, .001F);
        EXPECT_NEAR(side->y, 240.F - sign * 120.F, .001F);
        EXPECT_EQ(ui::project_world_anchor(banked, viewport, {10.F, 2.F, 13.F}), center);
    }
}

TEST(PlayerUiRelease, EntityBarClampsSignedBoundsAndDrawsOneCompactMeter) {
    EXPECT_EQ(ui::EntityBar::fraction(15.F, -10.F, 40.F), .5F);
    EXPECT_EQ(ui::EntityBar::fraction(-12.F, -10.F, 40.F), 0.F);
    EXPECT_EQ(ui::EntityBar::fraction(55.F, -10.F, 40.F), 1.F);
    EXPECT_FALSE(ui::EntityBar::fraction(1.F, 1.F, 1.F));
    EXPECT_FALSE(ui::EntityBar::fraction(std::numeric_limits<float>::quiet_NaN(), 0.F, 100.F));

    const ui::EntityBar bar;
    DrawList draw;
    bar.draw(draw, {800.F, 800.F}, {{400.F, 200.F, 3.F}, {}, 15.F, -10.F, 40.F});
    ASSERT_EQ(draw.vertices.size(), 12u);
    EXPECT_EQ(draw.vertices[6].color, bar.fill);
    EXPECT_FLOAT_EQ(draw.vertices[7].position.x - draw.vertices[6].position.x, 38.F);
    const auto count = draw.vertices.size();
    bar.draw(draw, {800.F, 800.F}, {{2.F, 200.F, 3.F}, {}, 15.F, -10.F, 40.F});
    EXPECT_EQ(draw.vertices.size(), count);
}

TEST(PlayerUiRelease, EntityBarOnlyAddsBadgesForLiveEffects) {
    ui::EntityBar bar;
    bar.thin=true;
    const ui::Viewport viewport{800.F,600.F};
    ui::EntityBarView view{{400.F,310.F,5.F},"Cave Giant",65.F,0.F,100.F,false};
    DrawList bare, frozen, expired;
    bar.draw(bare,viewport,view);
    const std::array live{ui::TimedStatusView{"Frozen",60,240,{.47F,.76F,1.F,1.F}}};
    view.statuses=live;
    bar.draw(frozen,viewport,view);
    const std::array gone{ui::TimedStatusView{"Frozen",0,240}};
    view.statuses=gone;
    bar.draw(expired,viewport,view);
    EXPECT_GT(frozen.vertices.size(),bare.vertices.size());
    EXPECT_EQ(expired.vertices.size(),bare.vertices.size());
}

TEST(PlayerUiRelease, EntityBarUsesAuthoredAttributeBoundsNotInitialValue) {
    EntityRegistry attributes;
    const auto target = attributes.spawn({{1.F, 2.F, 3.F}});
    ASSERT_TRUE(attributes.attachHealth(target, {10.F, 84.F, 68.F}));
    attributes.changeHealth(target, -21.F);
    const auto range = attributes.attributeRange(target, Attribute::health);
    ASSERT_TRUE(range);
    EXPECT_EQ(range->minimum, 10.F);
    EXPECT_EQ(range->maximum, 84.F);
    EXPECT_EQ(attributes.health(target), 47.F);
    EXPECT_FALSE(attributes.attributeRange(target, Attribute::wet));
    attributes.destroy(target);
    EXPECT_FALSE(attributes.attributeRange(target, Attribute::health));
}

TEST(PlayerUiRelease, CastBarTracksHalfOpenSimulationIntervalWithoutAbsoluteTickRounding) {
    EXPECT_FALSE(ui::CastBar::progress(39, 0.F, 40, 60));
    EXPECT_EQ(ui::CastBar::progress(40, 0.F, 40, 60), 0.F);
    EXPECT_EQ(ui::CastBar::progress(49, .5F, 40, 60), .475F);
    EXPECT_FALSE(ui::CastBar::progress(60, 0.F, 40, 60));
    EXPECT_FALSE(ui::CastBar::progress(60, 0.F, 60, 60));
    constexpr auto maxTick = std::numeric_limits<std::uint64_t>::max();
    EXPECT_EQ(ui::CastBar::progress(maxTick - 5, 0.F, maxTick - 10, maxTick), .5F);

    DrawList draw;
    const ui::CastBar bar;
    bar.draw(draw, {800.F, 800.F}, ui::CastBar::progress(50, 0.F, 40, 60));
    ASSERT_EQ(draw.vertices.size(), 36u);
    EXPECT_EQ(draw.vertices[18].color, bar.fill);
    EXPECT_FLOAT_EQ(draw.vertices[19].position.x - draw.vertices[18].position.x, 104.F);
    draw.vertices.clear();
    bar.draw(draw, {800.F, 800.F}, .5F, "Arc Bolt", .09F);
    EXPECT_GT(draw.vertices.size(), 36u);
    draw.vertices.clear();
    bar.draw(draw, {800.F, 800.F}, ui::CastBar::progress(60, 0.F, 40, 60));
    EXPECT_TRUE(draw.vertices.empty());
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

TEST(PlayerUiRelease, FocusReportsTheVerbForRegisteredWorldInteractions) {
    unsigned searches{};
    DemoWorldPlay play(WorldMode::laboratory, nullptr, birch_demo::demo_streaming_config(WorldMode::laboratory),
                       authored());
    ASSERT_TRUE(ready(play));
    play.teleport({24.F, 4.F, 8.55F});
    ASSERT_TRUE(ready(play));
    const auto center = play.eye() + Vec3{0.F, 0.F, .55F};
    const Vec3 half{.06F, .08F, .09F};
    const auto chest = play.add_interaction_prop(
        {"Practice chest", {center - half, center + half}, {.4F,.3F,.2F,1.F}, [] { return "Search"; }},
        [&](EntityHandle actor) { searches += actor == play.player_handle(); });
    ASSERT_TRUE(chest);
    play.pump(); // Normal scene publication exposes registered props to the hover query.
    const auto direction = center - play.eye();
    const auto focus = play.hover(play.eye(), direction);
    ASSERT_TRUE(focus);
    EXPECT_EQ(focus->entity, chest);
    EXPECT_EQ(focus->name, "Practice chest");
    EXPECT_EQ(focus->detail, "Search");
    EXPECT_EQ(focus->pickup, PickupAvailability::none);
    EXPECT_TRUE(focus->interactable);
    EXPECT_TRUE(play.interact(play.player_handle(), direction));
    play.tick({});
    EXPECT_EQ(searches, 1U);
}

TEST(GraphicsLab, ValidatesVersionAndAllFieldsBeforeLoading) {
    const auto read = [](std::string text) {
        std::istringstream input(text);
        return GraphicsLab::parse(input);
    };
    const std::string profile = "birch-graphics-1 1.1 -.3 .4 -.15 1 .82 0 .66 .56 .44";
    ASSERT_TRUE(read(profile));
    EXPECT_FLOAT_EQ(read(profile)->distanceBlur, .66F);
    EXPECT_FALSE(read(profile + " unexpected"));
    EXPECT_FALSE(read("birch-graphics-1 1.1 0 0 0 1 .82 0 .66 .56 1.1"));
    EXPECT_FALSE(read("birch-graphics-1 1.1 0 0 0 1 .82 0 .66 .56"));
    EXPECT_FALSE(read("birch-graphics-2 1.1 0 0 0 1 .82 0 .66 .56 .44"));
}

TEST(GraphicsLab, MountsResolveZoneThenGameAndResetBetweenSessions) {
    const GraphicsProfile game{.saturation = .8F}, zone{.saturation = .4F};
    const GraphicsProfile invalid{.lift = 2.F};
    EXPECT_EQ(GraphicsLab("Fixture", game, zone).resolve(), zone);
    EXPECT_EQ(GraphicsLab("Fixture", game).resolve(), game);
    EXPECT_EQ(GraphicsLab("Fixture", game, invalid).resolve(), game);
    EXPECT_EQ(GraphicsLab("Fixture").resolve(), GraphicsProfile{});
}

TEST(PlayerUiRelease, HeldItemPanelStaysInItsDockAndHidesWithoutStats) {
    const ui::Viewport viewport{960.F, 600.F};
    const ui::HeldItemPanelArea area{14.F, 268.F, 166.F, 500.F};
    const std::array rows{
        ui::HeldItemStat{"Charge remaining", "7 / 20 cells", ui::HeldItemRange{7.F, 0.F, 20.F}},
        ui::HeldItemStat{"Recharge interval", "1250 milliseconds"},
    };
    DrawList draw;
    const auto previous = draw.text_style;
    const ui::HeldItemPanel panel;
    EXPECT_FALSE(panel.draw(draw, viewport, area, "", rows));
    EXPECT_FALSE(panel.draw(draw, viewport, area, "Fixture", {}));
    EXPECT_FALSE(panel.draw(draw, viewport, {14.F, 268.F, 166.F, 288.F}, "Fixture", rows));
    EXPECT_TRUE(draw.vertices.empty());
    const auto bottom = panel.draw(draw, viewport, area, "Fixture with a long title", rows);
    ASSERT_TRUE(bottom);
    EXPECT_GT(*bottom, 268.F);
    EXPECT_LE(*bottom, 360.F);
    ASSERT_FALSE(draw.vertices.empty());
    EXPECT_EQ(draw.text_style, previous);
    for (const auto &vertex : draw.vertices) {
        EXPECT_GE(vertex.position.x, 779.F);
        EXPECT_LE(vertex.position.x, 947.F);
        EXPECT_GE(vertex.position.y, 267.F);
        EXPECT_LE(vertex.position.y, 360.F);
    }
}

TEST(PlayerUiRelease, AbilityBadgeDetailsAreHoverOnlyAndStayInView) {
    const ui::Viewport viewport{960.F, 600.F};
    const ui::ActionBar hotbar;
    const auto origin = ui::AbilityBadge::beside_action_bar(viewport, hotbar, 48.F);
    ASSERT_TRUE(origin);
    const ui::AbilityBadge badge;
    const ui::AbilityBadgeView view{ui::UiIcon::shield, "(R)", "Flux Ward",
        "Instantly ward the next hit. The ward expires after four seconds.", true, .5F};
    DrawList badgeOnly, outside, hovered;
    badge.draw(badgeOnly, viewport, origin, view);
    badge.draw(outside, viewport, origin, view, *origin - Vec3{1.F, 1.F, 0.F});
    badge.draw(hovered, viewport, origin, view, *origin + Vec3{5.F, 5.F, 0.F});
    ASSERT_FALSE(badgeOnly.vertices.empty());
    EXPECT_EQ(outside.vertices.size(), badgeOnly.vertices.size());
    EXPECT_GT(hovered.vertices.size(), badgeOnly.vertices.size() + 120U);
    EXPECT_EQ(hovered.text_style, DrawList::TextStyle::legacy);
    EXPECT_EQ(hotbar.slot_count(), 10U);
    EXPECT_EQ(hotbar.selected_slot(), 0U);
    for (const auto &vertex : hovered.vertices) {
        EXPECT_GE(vertex.position.x, 0.F);
        EXPECT_LE(vertex.position.x, viewport.width);
        EXPECT_GE(vertex.position.y, 0.F);
        EXPECT_LE(vertex.position.y, viewport.height);
    }
}

TEST(PlayerUiRelease, AbilityBadgeDocksOutsideEvenAFullWidthHotbar) {
    const ui::ActionBar hotbar;
    const auto wide = ui::AbilityBadge::beside_action_bar({960.F,600.F}, hotbar, 48.F);
    const auto compact = ui::AbilityBadge::beside_action_bar({480.F,600.F}, hotbar, 48.F);
    ASSERT_TRUE(wide);
    ASSERT_TRUE(compact);
    EXPECT_GT(wide->x, 870.F);
    EXPECT_LT(compact->y + ui::AbilityBadge::height, wide->y);
    EXPECT_TRUE(ui::AbilityBadge::contains({480.F,600.F}, compact, *compact));
    EXPECT_FALSE(ui::AbilityBadge::contains({480.F,600.F}, compact,
                                           *compact + Vec3{ui::AbilityBadge::width, 1.F, 0.F}));
    EXPECT_FALSE(ui::AbilityBadge::beside_action_bar({65.F,32.F}, hotbar));
}

TEST(PlayerUiRelease, LootSelectionFollowsTheOfferAcrossReorderAndRejectsStaleTakes) {
    using ui::LootAction;
    std::array rows{ui::LootRow{7, "Cloth", 1, false}, ui::LootRow{0, "Stone", 3},
                    ui::LootRow{92, "Stone", 2}};
    const ui::LootView view{"Supplies", rows};
    ui::LootPanel panel;
    DrawList draw;
    panel.draw(draw, view, 1051.F, 495.F);
    EXPECT_EQ(panel.selected(view), 0U);
    EXPECT_EQ(panel.activate(view, LootAction::take).action, LootAction::take);
    panel.move(view, -1);
    EXPECT_EQ(panel.selected(view), 7U);
    EXPECT_EQ(panel.activate(view, LootAction::take).action, LootAction::none);
    EXPECT_EQ(panel.activate(view, LootAction::takeAll).action, LootAction::takeAll);
    panel.move(view, -1);
    EXPECT_EQ(panel.selected(view), 92U);
    std::swap(rows[1], rows[2]);
    EXPECT_EQ(panel.activate(view, LootAction::take).id, 92U);
    rows[1].id = 68;
    EXPECT_FALSE(panel.selected(view));
    EXPECT_EQ(panel.activate(view, LootAction::take).action, LootAction::none);
    panel.draw(draw, view, 1051.F, 495.F);
    EXPECT_EQ(panel.selected(view), 68U);
    panel.move(view, 1);
    EXPECT_EQ(panel.selected(view), 0U);
    EXPECT_EQ(rows[2].quantity, 3U);
}

TEST(PlayerUiRelease, LootControlsUseTheDrawnBoundsAtDifferentSizesAndBindings) {
    using ui::LootAction;
    constexpr std::array rows{ui::LootRow{37, "Small stone", 12},
                              ui::LootRow{50, "Cloth", 1, false}, ui::LootRow{44, "Water"},
                              ui::LootRow{1, "Dried fruit", 1234}};
    const ui::LootView view{
        "Supplies",      rows,       "Make room to take the cloth.", "Right Shoulder",
        "Left Shoulder", "Backspace"};
    for (const auto [w, h] : {ui::Viewport{1051.F, 495.F}, {1280.F, 720.F}, {2560.F, 1369.F}}) {
        ui::LootPanel panel;
        const auto box = panel.layout(view, w, h);
        ASSERT_GE(box.em, 18.F);
        EXPECT_LT(box.take.x + box.take.width, box.takeAll.x);
        EXPECT_LT(box.takeAll.x + box.takeAll.width, box.close.x);
        EXPECT_LT(box.rows[3].y + box.rows[3].height, box.take.y);
        EXPECT_GT(box.card.height, panel.layout({"Supplies", rows}, w, h).card.height);
        const auto click = [&](ui::ChoiceFormRect r) {
            return panel.click(view, w, h, r.x + .5F * r.width, r.y + .5F * r.height);
        };
        EXPECT_EQ(click(box.rows[1]).action, LootAction::none);
        EXPECT_EQ(panel.selected(view), 50U);
        EXPECT_EQ(click(box.take).action, LootAction::none);
        EXPECT_EQ(click(box.rows[3]).action, LootAction::none);
        EXPECT_EQ(panel.click(view, w, h, box.take.x + box.take.width, box.take.y).action,
                  LootAction::none);
        const auto take = click(box.take);
        EXPECT_EQ(take.action, LootAction::take);
        EXPECT_EQ(take.id, 1U);
        EXPECT_EQ(click(box.takeAll).action, LootAction::takeAll);
        EXPECT_EQ(click(box.close).action, LootAction::close);

        DrawList draw;
        std::size_t icons{};
        const auto icon = [&](DrawList &list, const ui::LootRow &row, float x, float y,
                              float size) {
            ASSERT_LT(icons, rows.size());
            EXPECT_EQ(row.id, rows[icons].id);
            EXPECT_TRUE(box.rows[icons].contains(x, y));
            EXPECT_TRUE(box.rows[icons].contains(x + size, y + size));
            list.rect(x, y, size, size, {1, 1, 1, 1});
            ++icons;
        };
        panel.draw(draw, view, w, h, Vec3{box.rows[0].x, box.rows[0].y, 0}, icon);
        EXPECT_EQ(icons, rows.size());
        EXPECT_EQ(panel.selected(view), 1U);
        EXPECT_EQ(draw.text_style, DrawList::TextStyle::legacy);
        ASSERT_FALSE(draw.vertices.empty());
        for (const auto &vertex : draw.vertices) {
            EXPECT_GE(vertex.position.x, 0.F);
            EXPECT_LE(vertex.position.x, w);
            EXPECT_GE(vertex.position.y, 0.F);
            EXPECT_LE(vertex.position.y, h);
        }
    }
}

TEST(PlayerUiRelease, LootPanelRejectsEmptyBlockedAndAmbiguousOffers) {
    using ui::LootAction;
    constexpr std::array blocked{ui::LootRow{7, "Cloth", 1, false}, ui::LootRow{8, "Water", 0}};
    constexpr std::array duplicate{ui::LootRow{1, "Cloth"}, ui::LootRow{1, "Water"}};
    std::array<ui::LootRow, ui::LootPanel::maxRows + 1> excess{};
    for (std::size_t i = 0; i < excess.size(); ++i)
        excess[i] = {i, "Stone"};
    ui::LootPanel panel;
    for (const auto &view :
         {ui::LootView{"Supplies", {}}, ui::LootView{"Supplies", blocked},
          ui::LootView{"Supplies", duplicate}, ui::LootView{"Supplies", excess}}) {
        panel.move(view, 1);
        EXPECT_EQ(panel.activate(view, LootAction::take).action, LootAction::none);
        EXPECT_EQ(panel.activate(view, LootAction::takeAll).action, LootAction::none);
        EXPECT_EQ(panel.activate(view, LootAction::close).action, LootAction::close);
    }
    DrawList draw;
    panel.draw(draw, {"Supplies", duplicate}, 1051.F, 495.F);
    panel.draw(draw, {"Supplies", excess}, 1051.F, 495.F);
    panel.draw(draw, {"Supplies", blocked}, 0.F, 495.F);
    EXPECT_TRUE(draw.vertices.empty());
}

TEST(PlayerUiRelease, ChoiceFormNeedsASelectionAndReturnsTheStableConfirmedId) {
    constexpr std::array options{
        ui::ChoiceOption{{52}, "First", "The first option"},
        ui::ChoiceOption{{7}, "Second", "The second option"},
        ui::ChoiceOption{{19}, "Third", "The third option"},
    };
    ui::ChoiceForm form({"Choose a starter", "Choose once before entry", options});
    ASSERT_TRUE(form.valid());
    form.activate(options.size() + 1U);
    EXPECT_EQ(form.status(), ui::ChoiceFormStatus::choosing);
    EXPECT_FALSE(form.result());

    birch::app::handle_form_key(form, SDL_SCANCODE_DOWN, SDL_KMOD_NONE);
    birch::app::handle_form_key(form, SDL_SCANCODE_RETURN, SDL_KMOD_NONE);
    EXPECT_EQ(form.selection(), 1U);
    EXPECT_FALSE(form.result());
    birch::app::handle_form_key(form, SDL_SCANCODE_3, SDL_KMOD_NONE);
    EXPECT_EQ(form.selection(), 2U);
    EXPECT_FALSE(form.result());
    birch::app::handle_form_key(form, SDL_SCANCODE_RETURN, SDL_KMOD_NONE);
    ASSERT_TRUE(form.result());
    EXPECT_EQ(*form.result(), (ui::ChoiceId{19}));
    form.cancel();
    form.pick(0);
    EXPECT_EQ(form.result(), (ui::ChoiceId{19}));
}

TEST(PlayerUiRelease, ChoiceFormGeometryUsesVisibleControlsAndCancelDoesNotCommit) {
    constexpr std::array options{
        ui::ChoiceOption{{8}, "An option", "A longer description fits the drawable area"},
        ui::ChoiceOption{{9}, "Another option", "Another description"},
    };
    ui::ChoiceForm form({"Choose one", "A reusable form", options});
    ASSERT_TRUE(form.valid());
    const auto geometry = form.layout(640.F, 360.F);
    const auto center = [&geometry](std::size_t index) {
        const auto rect = geometry.control(index);
        return geometry.hit(rect.x + .5F * rect.width, rect.y + .5F * rect.height);
    };
    ASSERT_EQ(center(0), 0U);
    ASSERT_EQ(center(1), 1U);
    ASSERT_EQ(center(2), 2U);
    ASSERT_EQ(center(3), 3U);
    EXPECT_FALSE(geometry.hit(0.F, 0.F));
    const auto first = geometry.control(0);
    EXPECT_FALSE(geometry.hit(first.x + 5.F, first.y + first.height + geometry.scale()));

    birch::DrawList draw;
    draw.text_style = birch::DrawList::TextStyle::legacy;
    form.activate(*center(0));
    form.draw(draw, geometry);
    EXPECT_EQ(draw.text_style, birch::DrawList::TextStyle::legacy);
    ASSERT_FALSE(draw.vertices.empty());
    for (const auto &vertex : draw.vertices) {
        EXPECT_GE(vertex.position.x, 0.F);
        EXPECT_LT(vertex.position.x, 640.F);
        EXPECT_GE(vertex.position.y, 0.F);
        EXPECT_LT(vertex.position.y, 360.F);
    }
    form.activate(*center(2));
    EXPECT_EQ(form.status(), ui::ChoiceFormStatus::cancelled);
    form.activate(*center(3));
    EXPECT_FALSE(form.result());
}

TEST(PlayerUiRelease, ChoiceFormRejectsMissingChoicesAndDuplicateIdentities) {
    constexpr std::array options{
        ui::ChoiceOption{{3}, "First", ""},
        ui::ChoiceOption{{3}, "Duplicate", ""},
    };
    EXPECT_FALSE(ui::ChoiceForm({"Choose one", "", options}).valid());
    EXPECT_FALSE(ui::ChoiceForm({"Choose one", "", {}}).valid());
    ui::ChoiceForm form({"Choose one", "", std::span(options).first(1)});
    ASSERT_TRUE(form.valid());
    EXPECT_FALSE(form.layout(1.F, 1.F).hit(0.F, 0.F));
    birch::app::handle_form_key(form, SDL_SCANCODE_2, SDL_KMOD_NONE);
    EXPECT_FALSE(form.selection());
    birch::app::handle_form_key(form, SDL_SCANCODE_ESCAPE, SDL_KMOD_NONE);
    EXPECT_EQ(form.status(), ui::ChoiceFormStatus::cancelled);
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
    const DemoWorldDefinition laboratory(WorldMode::laboratory);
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
    for (const auto icon : {UiIcon::map, UiIcon::bag, UiIcon::leap, UiIcon::breath, UiIcon::overlap,
                            UiIcon::shield, UiIcon::flame, UiIcon::sword,
                            UiIcon::packageOpen, UiIcon::chart, UiIcon::scroll}) {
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

TEST(PeriodicEffects, RefreshPreservesCadenceAndExpiryAppliesFinalPulseOnce) {
    EntityRegistry entities;
    const auto actor = entities.spawn({});
    ASSERT_TRUE(entities.attachHealth(actor, {}));
    const EffectDefinition periodic{"sample.sting", "Sting", Attribute::health, 1.F, 12, -2.F, 3};
    ASSERT_TRUE(entities.applyEffect(actor, periodic, 2));
    EXPECT_EQ(entities.health(actor), 100.F);
    for (std::uint64_t tick = 3; tick <= 8; ++tick)
        ASSERT_TRUE(entities.applyEffect(actor, periodic, tick));
    ASSERT_TRUE(entities.applyEffect(actor, periodic, 8)); // Same-tick contact cannot pulse twice.
    EXPECT_EQ(entities.health(actor), 96.F);
    const auto status = entities.effects(actor, 8);
    ASSERT_EQ(status.size(), 1U);
    EXPECT_TRUE(status.front().active);
    EXPECT_EQ(status.front().remaining, 12U);

    std::vector<GameplayFact> facts;
    entities.drainFacts(facts);
    entities.advanceEffects(20); // Catch up through 11, 14, 17 and 20 in order.
    EXPECT_EQ(entities.health(actor), 88.F);
    EXPECT_TRUE(entities.effects(actor, 20).empty());
    entities.drainFacts(facts);
    ASSERT_EQ(facts.size(), 5U);
    for (std::size_t pulse = 0; pulse < 4; ++pulse) {
        const auto *changed = std::get_if<AttributeChanged>(&facts[pulse]);
        ASSERT_NE(changed, nullptr);
        EXPECT_EQ(changed->entity, actor);
        EXPECT_EQ(changed->attribute, Attribute::health);
        EXPECT_FLOAT_EQ(changed->after, 94.F - 2.F * static_cast<float>(pulse));
    }
    const auto *expired = std::get_if<EffectChanged>(&facts.back());
    ASSERT_NE(expired, nullptr);
    EXPECT_EQ(expired->change, EffectChange::expired);
    EXPECT_EQ(expired->tick, 20U);
    EXPECT_TRUE(expired->active);
    entities.advanceEffects(100);
    EXPECT_EQ(entities.health(actor), 88.F);
    entities.drainFacts(facts);
    EXPECT_TRUE(facts.empty());
}

TEST(PeriodicEffects, ItemCancelsOnlyNamedEffectAndDoesNotRestoreLostHealth) {
    EntityRegistry entities;
    const auto actor = entities.spawn({});
    ASSERT_TRUE(entities.attachHealth(actor, {}));
    ASSERT_TRUE(entities.attachAttribute(actor, Attribute::move, {1, 1, 1}));
    ASSERT_TRUE(entities.applyEffect(actor, {"move", "Pace", Attribute::move, 1.5F, 12}, 0));
    ASSERT_TRUE(entities.applyEffect(actor, {"sample.sting", "Sting", Attribute::health, 1.F, 6, -2.F, 2}, 0));
    ASSERT_TRUE(entities.applyEffect(actor, {"sample.sting.other", "Other", Attribute::health, 1.F, 8, -3.F, 4}, 0));
    const PlayerItem cure{"cure", "Cure", 0.F, 1.F, 0, {}, "sample.sting"};

    entities.advanceEffects(3);
    ASSERT_EQ(entities.health(actor), 98.F);
    EXPECT_FALSE(entities.removeEffect(actor, "sample"));
    EXPECT_TRUE(apply_world_item(entities, actor, cure, 4));
    EXPECT_EQ(entities.health(actor), 98.F); // A cure is not a heal.
    EXPECT_EQ(entities.effects(actor, 4).size(), 2U);
    EXPECT_FALSE(apply_world_item(entities, actor, cure, 4)); // Do not spend a cure-only item.
    entities.advanceEffects(4);
    EXPECT_EQ(entities.health(actor), 95.F); // The other effect was due; the cured one was not.
    EXPECT_EQ(entities.attribute(actor, Attribute::move, 4), 1.5F);

    ASSERT_TRUE(entities.destroy(actor));
    const auto next = entities.spawn({});
    EXPECT_EQ(next.index, actor.index);
    ASSERT_TRUE(entities.attachHealth(next, {}));
    entities.advanceEffects(100);
    EXPECT_EQ(entities.health(next), 100.F);
}

TEST(PeriodicEffects, LuaCanAuthorAHealthEffectAndACureWithoutAHeal) {
    DisposableDatabase file{test_file("periodic-effect").replace_extension(".lua")};
    const auto write = [&](std::string_view effectFields) {
        std::ofstream stream(file.path);
        stream << R"(return {
            player_health = { minimum = 0, maximum = 100, initial = 100 },
            items = { { id = "cure", name = "Cure", cure_effect = "sample.sting" } },
            effects = { { id = "sample.sting", name = "Sting", attribute = "health", duration_seconds = 12, )"
               << effectFields << "} } }";
        return static_cast<bool>(stream);
    };
    ASSERT_TRUE(write("periodic_delta = -2, period_ticks = 60"));
    const auto content = load_player_content(file.path);
    ASSERT_EQ(content.effects.size(), 1U);
    EXPECT_EQ(content.effects[0].attribute, Attribute::health);
    EXPECT_EQ(content.effects[0].periodTicks, 60U);
    EXPECT_EQ(content.effects[0].periodicDelta, -2.F);
    EXPECT_EQ(content.effects[0].durationTicks, 12U * kWorldTicksPerSecond);
    ASSERT_EQ(content.items.size(), 1U);
    EXPECT_EQ(content.items[0].cureEffect, "sample.sting");
    EXPECT_EQ(content.items[0].restoreHealth, 0.F);
    for (const auto bad : {"periodic_delta = -2", "periodic_delta = -2, period_ticks = 0",
                           "periodic_delta = 0, period_ticks = 60", "periodic_delta = -2, period_ticks = 60.5",
                           "periodic_delta = -2, period_ticks = 60, multiplier = 2"}) {
        ASSERT_TRUE(write(bad));
        EXPECT_THROW(load_player_content(file.path), ScriptError) << bad;
    }
}

TEST(GameplayEvents, LaboratoryLeverTogglesBothEntitiesOncePerAcceptedPress) {
    EXPECT_FALSE(DemoWorldDefinition(WorldMode::mini).laboratory_lever());
    EXPECT_FALSE(DemoWorldDefinition(WorldMode::peaceful).laboratory_lever());
    DemoWorldPlay play(WorldMode::laboratory);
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
        DemoWorldPlay play(mode, nullptr, birch_demo::demo_streaming_config(mode), content);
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
    DemoWorldPlay play(WorldMode::laboratory);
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
    DemoWorldPlay play(mode, nullptr, birch_demo::demo_streaming_config(mode), authored());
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

TEST(PrivateHudAtlas, RejectsTruncatedFile) {
    DisposableDatabase file{test_file("truncated-atlas")};
    std::ofstream(file.path, std::ios::binary) << "BIRCHPF1";
    EXPECT_FALSE(load_local_ui_font_atlas(file.path));
}

TEST(PrivateHudAtlas, LicensedFaceChangesDigitsAndStatusWithoutReplacingModernLetters) {
    const auto source = std::filesystem::path(BIRCH_SOURCE_DIR) / "build/personal-font/BerkeleyMono-Regular.bfnt";
    if (!std::filesystem::exists(source))
        GTEST_SKIP() << "No optional private HUD atlas installed on this workstation";
    DrawList modern, personal;
    modern.text_style = DrawList::TextStyle::modern;
    personal.text_style = DrawList::TextStyle::personal;
    const auto modernLetters = modern.text_width("iiii WW", 2.F);
    ASSERT_TRUE(load_local_ui_font_atlas(source));
    EXPECT_FLOAT_EQ(modern.text_width("iiii WW", 2.F), modernLetters);
    EXPECT_FLOAT_EQ(personal.text_width("iiii", 2.F), personal.text_width("WWWW", 2.F));
    modern.text(0, 0, "0", 2.F, {1, 1, 1, 1});
    personal.text(0, 0, "0", 2.F, {1, 1, 1, 1});
    ASSERT_EQ(modern.vertices.size(), 6U);
    ASSERT_EQ(personal.vertices.size(), 6U);
    EXPECT_EQ(modern.vertices[0].normal, personal.vertices[0].normal);
}

#ifdef _WIN32
TEST(PrivateHudFont, OptionalWorkstationFontProducesMonoHudWithoutChangingPublicLetters) {
    const auto local = std::filesystem::path(BIRCH_BINARY_DIR) / "personal-font/BerkeleyMono-Regular.ttf";
    if (!std::filesystem::exists(local))
        GTEST_SKIP() << "No optional private HUD font installed on this workstation";
    DrawList modern, personal;
    modern.text_style = DrawList::TextStyle::modern;
    personal.text_style = DrawList::TextStyle::personal;
    const auto publicBefore = modern.text_width("iiii WWWW", 2.F);
    ASSERT_LT(personal.text_width("iiii", 2.F), personal.text_width("WWWW", 2.F));
    ASSERT_TRUE(load_local_ui_font(local, L"Berkeley Mono"));
    EXPECT_FLOAT_EQ(personal.text_width("iiii", 2.F), personal.text_width("WWWW", 2.F));
    EXPECT_FLOAT_EQ(modern.text_width("iiii WWWW", 2.F), publicBefore);
    personal.text(0.F, 0.F, "Health98", 2.F, {1.F, 1.F, 1.F, 1.F});
    EXPECT_EQ(personal.vertices.size(), 8U * 6U);
    DrawList legacy;
    legacy.text(0.F, 0.F, "123", 2.F, {1.F, 1.F, 1.F, 1.F});
    ASSERT_EQ(legacy.vertices.size(), 3U * 6U);
    EXPECT_TRUE(std::ranges::all_of(legacy.vertices, [](const auto &vertex) { return vertex.normal.z == -2.F; }));
    EXPECT_FLOAT_EQ(legacy.text_width("123", 2.F), 36.F);
}
#endif
