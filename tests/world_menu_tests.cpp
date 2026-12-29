#include "../app/menu_layout.hpp"
#include "../app/terrain_budget.hpp"
#include "../app/performance_hud.hpp"
#include "../app/pause_pages.hpp"
#include "../app/world_console.hpp"
#include "../app/world_settings.hpp"
#include "birch/input_actions.hpp"
#include "birch/light_selection.hpp"
#include "../engine/src/scattering.hpp"
#include <array>
#include <gtest/gtest.h>
#include <string>

namespace {
using birch::app::MenuLayout;
using birch::app::WorldSettings;

TEST(Graphics, QualityTargetsAndSustainedLoad) {
    using namespace birch::app;
    EXPECT_FLOAT_EQ(target_hz(59.94F, 0), 59.94F);
    EXPECT_FLOAT_EQ(target_hz(240, 120), 120);
    EXPECT_FLOAT_EQ(target_hz(0, 0), 60);
    EXPECT_FLOAT_EQ(target_hz(144, 0), 144);
    EXPECT_EQ(recommended_lighting(false, 10000, 50e6F), 2U);
    EXPECT_EQ(recommended_lighting(true, 8000, 100e6F), 4U);
    EXPECT_EQ(recommended_lighting(true, 8000, 500e6F), 0U);
    const auto low = scattering_cost(lightingPresets[2].values, 1920, 1080);
    const auto high = scattering_cost(lightingPresets[4].values, 1920, 1080);
    EXPECT_EQ(low.bytes, 0U);
    EXPECT_EQ(high.samples, 960 * 540 * 24);
    EXPECT_EQ(high.views, 7U);
    EXPECT_EQ(scattering_cost(lightingPresets[3].values, 287, 193).samples, 72 * 49 * 12);
    WorldSettings maximum;
    maximum.choose_lighting(5);
    EXPECT_EQ(maximum.lighting_index(), 5);
    EXPECT_EQ(scaleFor[maximum.graphics[sceneScale]], 400U);
    EXPECT_EQ(tileFor[maximum.graphics[localDetail]], 1024U);
    EXPECT_EQ(stepsFor[maximum.graphics[airSteps]], 64U);
    AdaptiveScattering adaptive;
    for (int n = 0; n < 20; ++n)
        adaptive.sample(n % 2 ? 17.F : 15.F, 16.F, 2);
    EXPECT_EQ(adaptive.reduction, 0U);
    for (int n = 0; n < 6; ++n)
        adaptive.sample(20.F, 16.F, 2);
    EXPECT_EQ(adaptive.reduction, 2U);
    for (int n = 0; n < 5; ++n)
        adaptive.sample(10.F, 16.F, 2);
    EXPECT_EQ(adaptive.reduction, 1U);
    adaptive.sample(0, 16, 2);
    EXPECT_EQ(adaptive.reduction, 0U);
}

TEST(Graphics, BudgetReservesWholeCubeAndRejectsInvalidInputs) {
    using namespace birch;
    CameraView camera{{}, {0, 0, 1}};
    camera.spotlight = SpotLight{{{0, 0, 1}, 8, {1, 1, 1}}, {0, 1, 0}, .6F, .8F};
    camera.movingLight = PointLight{{0, 1, 1}, 4, {0, 0, 1}};
    const auto plan = [&](unsigned views) {
        scattering::Plan result;
        result.prepare(camera, {12, 2, views}, 1.F);
        return result;
    };
    EXPECT_EQ(plan(6).views, 1U);
    EXPECT_EQ(plan(7).views, 7U);
    camera.spotlight->outerCos = -1.F;
    EXPECT_EQ(plan(5).views, 0U);
    EXPECT_EQ(plan(13).views, 12U);
    camera.movingLight->radius = -1;
    EXPECT_EQ(plan(13).views, 6U);
    GraphicsProfile p;
    p.air.divisor = 0;
    EXPECT_FALSE(is_valid_graphics_profile(p));
    p.air = {32, 2, 14};
    EXPECT_FALSE(is_valid_graphics_profile(p));
}

TEST(Graphics, FixtureBudgetUsesContributionAndReplacesVisibilityApproximation) {
    using namespace birch;
    CameraView camera{{}, {0, 0, 1}};
    auto &lamps = camera.lighting.emplace().lights;
    for (int i = 0; i < 6; ++i)
        lamps[i] = {{0, 0, float(9 - i)}, 5, {1, 1, 1}, true, .06F};
    scattering::Plan plan;
    plan.prepare(camera, {12, 2, 6}, 1.F);
    EXPECT_EQ(plan.views, 6U);
    EXPECT_FLOAT_EQ(plan.fixture_gain(lamps[5]), 1.F);
    EXPECT_FLOAT_EQ(plan.fixture_gain(lamps[0]), .06F);
    plan.prepare(camera, {12, 2, 0}, 1.F);
    EXPECT_FLOAT_EQ(plan.fixture_gain(lamps[5]), .06F);
}

TEST(Graphics, RepeatedDrawAndViewIsolation) {
    using namespace birch;
    LightHistory view{};
    std::array<PointLight, 1> out{};
    const PointLight light{{}, 3, {1, 1, 1}};
    LightSelection first(view, .35F);
    first.offer(3, 1, light);
    first.offer(2, 1, light);
    first.offer(2, 1, light);
    ASSERT_EQ(first.publish(view, out), 1U);
    EXPECT_EQ(view.slots[0].id, 2U);
    LightSelection again(view, 0);
    again.offer(3, 1.1F, light);
    again.offer(2, 1, light);
    again.publish(view, out);
    EXPECT_EQ(view.slots[0].id, 2U);
    EXPECT_FLOAT_EQ(out[0].color.x, .35F);
    LightHistory other{};
    LightSelection separate(other, 1.F);
    separate.offer(3, 1.1F, light);
    separate.offer(2, 1, light);
    separate.publish(other, out);
    EXPECT_EQ(other.slots[0].id, 3U);
}

TEST(WorldMenu, GroupedPauseLeavesTheOriginalWorldMenuAloneAndCoversAllSettings) {
    using namespace birch::app;
    PausePages nav;
    EXPECT_FALSE(nav.enabled);
    EXPECT_EQ(setting_rows(false), 22);
    nav.enabled = true;
    EXPECT_EQ(nav.activate(), 0);
    nav.move(1);
    EXPECT_EQ(nav.activate(), -1);
    EXPECT_TRUE(nav.settings);
    std::array<int, walkingBobRow + 1> seen{};
    for (int group = 0; group < PausePages::back; ++group) {
        nav.select_group(group);
        EXPECT_EQ(nav.activate(), -1);
        EXPECT_TRUE(nav.inPage);
        for (const int action : nav.items(group)) {
            ASSERT_GE(action, 0);
            ASSERT_LT(action, static_cast<int>(seen.size()));
            EXPECT_EQ(nav.activate(), action);
            ++seen[action];
            nav.move(1);
        }
        EXPECT_EQ(nav.selected[group], 0);
    }
    for (int row = 1; row <= walkingBobRow; ++row)
        EXPECT_EQ(seen[row], row == leaveRow ? 0 : 1);
    EXPECT_TRUE(nav.reveal(stickSensitivityRow));
    nav.select_group(1);
    nav.select_group(3);
    EXPECT_EQ(nav.activate(), -1);
    EXPECT_EQ(nav.activate(), stickSensitivityRow);
    nav.close_page();
    EXPECT_FALSE(nav.settings);
    EXPECT_EQ(nav.home, 1);
    nav.move(1);
    EXPECT_EQ(nav.activate(), controlsRow);
    nav.move(1);
    EXPECT_EQ(nav.activate(), leaveRow);
    nav.allowClock = false;
    EXPECT_FALSE(nav.reveal(9));
    EXPECT_TRUE(nav.reveal(6)); // F6/F7 remain available on the server.
    EXPECT_EQ(nav.row_of(7), 1);
    EXPECT_EQ(nav.row_of(9), -1);
}

TEST(WorldMenu, GroupedRailItemsAndLongestDropdownFitTheDrawable) {
    using namespace birch::app;
    PausePages nav;
    ASSERT_TRUE(nav.reveal(mouseSensitivityRow));
    for (const auto size : {std::array{640.F, 360.F}, std::array{800.F, 600.F},
                           std::array{1280.F, 720.F}, std::array{2560.F, 1369.F}}) {
        const auto menu = nav.layout(size[0], size[1]);
        EXPECT_GT(menu.x - PausePages::railWidth * menu.scale, 0.F);
        EXPECT_LT(menu.x + menu.width(), size[0]);
        EXPECT_GT(menu.y, 0.F);
        EXPECT_LT(menu.y + menu.height(), size[1]);
        for (int i = 0; i < menu.rows; ++i) {
            const float y = menu.rowTop(i) + .5F * menu.rowHeight();
            EXPECT_EQ(nav.rail_hit(menu, menu.x - 55.F * menu.scale, y), i);
            EXPECT_EQ(nav.rail_hit(menu, menu.left(), y), -1);
            EXPECT_EQ(menu.hit(menu.left(), y), i);
        }
        const int count = static_cast<int>(WorldSettings::sensitivityPresets.size()) + 1;
        const DropdownLayout list(menu, nav.row_of(mouseSensitivityRow), count);
        EXPECT_GE(list.y, menu.y);
        EXPECT_LE(list.y + list.height(), menu.y + menu.height());
        for (int i = 0; i < count; ++i)
            EXPECT_EQ(list.hit(list.x + 1, list.rowTop(i) + .5F * list.step), i);
    }
}

TEST(WorldMenu, SparseHardwareModesAndTimedDisplayConfirmation) {
    using namespace birch::app;
    using birch::Antialiasing;
    SampleChoices available;
    available.filter([](auto mode) { return mode == Antialiasing::msaa4; });
    ASSERT_EQ(available.count, 2);
    EXPECT_EQ(available.modes[0], Antialiasing::off);
    EXPECT_EQ(available.modes[1], Antialiasing::msaa4);
    EXPECT_EQ(available.index(Antialiasing::msaa2), 0);
    EXPECT_EQ(available.index(Antialiasing::msaa8), 1);
    available.filter([](auto) { return false; });
    EXPECT_EQ(available.count, 1);
    EXPECT_EQ(available.index(Antialiasing::msaa8), 0);
    const DisplayTrial trial{{1280, 720}, {1920, 1080}, 21000};
    EXPECT_EQ(trial.remaining(6000), 15U);
    EXPECT_EQ(trial.remaining(20999), 1U);
    EXPECT_EQ(trial.remaining(21000), 0U);
    EXPECT_EQ(trial.remaining(21871), 0U);
}

TEST(WorldMenu, AcceptsWholeRenderDistancesOnlyWithinClipRange) {
    EXPECT_EQ(WorldSettings{}.renderDistance, 450);
    for (const char *distance :
         {"24", "48", "96", "327", "450", "2048", "2049", "4096", "4097", "8192"}) {
        const auto parsed = WorldSettings::parseRenderDistance(distance);
        ASSERT_TRUE(parsed);
        EXPECT_EQ(*parsed, std::stoi(distance));
    }
    for (const char *distance :
         {"", "23", "8193", "-24", "+24", "96.5", "3e2", " 96", "96m", "9999999999999"})
        EXPECT_FALSE(WorldSettings::parseRenderDistance(distance)) << distance;
}

TEST(WorldMenu, DayNightCycleStartsOn) {
    EXPECT_TRUE(WorldSettings{}.dayNight);
}

TEST(WorldMenu, LookRatesStartUnchangedAndScaleIndependently) {
    WorldSettings settings;
    EXPECT_FLOAT_EQ(settings.mouseLookRate(), .0024F);
    EXPECT_FLOAT_EQ(settings.stickLookRate(), 2.25F);
    settings.mouseSensitivity = 50;
    EXPECT_FLOAT_EQ(settings.mouseLookRate(), .0012F);
    EXPECT_FLOAT_EQ(settings.stickLookRate(), 2.25F);
    settings.stickSensitivity = 150;
    EXPECT_FLOAT_EQ(settings.mouseLookRate(), .0012F);
    EXPECT_FLOAT_EQ(settings.stickLookRate(), 3.375F);
}

TEST(WorldMenu, AcceptsWholeLookPercentagesOnlyWithinRange) {
    for (const int value : WorldSettings::sensitivityPresets)
        EXPECT_EQ(WorldSettings::parseSensitivity(std::to_string(value)), value);
    EXPECT_EQ(WorldSettings::parseSensitivity("10"), 10);
    EXPECT_EQ(WorldSettings::parseSensitivity("63"), 63);
    EXPECT_EQ(WorldSettings::parseSensitivity("400"), 400);
    for (const char *value : {"", "0", "9", "401", "-10", "52.5", "20%", "9999999999999"})
        EXPECT_FALSE(WorldSettings::parseSensitivity(value)) << value;
}

TEST(WorldMenu, TimeConsoleShiftsOnlyTheClockAndResumesFromMorning) {
    using namespace birch;
    app::WorldConsole console;
    WorldClock clock;
    const auto night = 14 * kWorldTicksPerHour + 123;
    EXPECT_EQ(clock.calendar(night).hour, 22u);
    console.type("time set day");
    console.submit(clock, night, false);
    EXPECT_EQ(clock.calendar(night).hour, 8u);
    EXPECT_EQ(clock.calendar(night).minute, 0u);
    EXPECT_EQ(clock.calendar(night + kWorldTicksPerHour).hour, 9u);
    const auto next = night + 18 * kWorldTicksPerHour;
    EXPECT_EQ(clock.calendar(next).day, 2u);
    console.type(" time set day ");
    console.submit(clock, next, false);
    EXPECT_EQ(clock.calendar(next).day, 2u);
    EXPECT_EQ(clock.calendar(next).hour, 8u);
}

TEST(WorldMenu, TimeConsoleJumpsToNightAndKeepsTheCycleRunning) {
    using namespace birch;
    app::WorldConsole console;
    WorldClock clock;
    console.type("time set night");
    console.submit(clock, 250U, true);
    EXPECT_EQ(clock.calendar(250U).hour, 8u);
    console.type("time set night");
    console.submit(clock, 250U, false);
    EXPECT_EQ(clock.calendar(250U).hour, 22u);
    EXPECT_EQ(clock.calendar(250U).day, 1u);
    EXPECT_EQ(clock.calendar(250U + 2 * kWorldTicksPerHour).day, 2u);
    EXPECT_EQ(clock.calendar(250U + 2 * kWorldTicksPerHour).hour, 0u);
}

TEST(WorldMenu, WorldClockCanSetMidnightOnDayOneWithoutUnderflow) {
    birch::WorldClock clock;
    ASSERT_TRUE(clock.set_hour(0, 0));
    EXPECT_EQ(clock.calendar(0).hour, 0u);
    EXPECT_EQ(clock.calendar(0).day, 1u);
    EXPECT_EQ(clock.calendar(birch::kWorldTicksPerDay).day, 2u);
    EXPECT_FALSE(clock.set_hour(0, 24));
}

TEST(WorldMenu, TimeConsoleRejectsOtherCommandsAndRespectsWorldLocks) {
    using namespace birch;
    app::WorldConsole console;
    WorldClock clock;
    const auto night = 14 * kWorldTicksPerHour;
    for (const auto command : {"time set noon", "time set day now", "/time set day"}) {
        console.type(command);
        console.submit(clock, night, false);
        EXPECT_EQ(clock.calendar(night).hour, 22u);
        EXPECT_TRUE(console.feedback().starts_with("Unknown"));
    }
    console.type("time set day");
    console.submit(clock, night, true);
    EXPECT_EQ(clock.calendar(night).hour, 22u);
    EXPECT_EQ(console.feedback(), "Time is locked in this world.");
}

TEST(WorldMenu, WorkerPresetsUseAvailableLogicalCoresAndLeaveHeadroom) {
    using birch::app::streamPresets;
    using birch::app::terrain_workers;
    EXPECT_EQ(terrain_workers(streamPresets[0].values, 24), 4u);
    EXPECT_EQ(terrain_workers(streamPresets[0].values, 4), 2u);
    EXPECT_EQ(terrain_workers(streamPresets[1].values, 24), 8u);
    EXPECT_EQ(terrain_workers(streamPresets[3].values, 24), 12u);
    EXPECT_EQ(terrain_workers(streamPresets[3].values, 128), 16u);
    EXPECT_EQ(terrain_workers(streamPresets[3].values, 0), 4u);
    EXPECT_EQ(terrain_workers(streamPresets[3].values, 2), 2u);
}

TEST(WorldMenu, PresetsAndManualSettingsShareOnePath) {
    using namespace birch::app;
    for (const auto &preset : streamPresets) {
        ASSERT_EQ(parse_terrain_quality(preset.key), preset.values);
        EXPECT_EQ(stream_name(preset.values), preset.name);
        StreamOverrides manual;
        for (auto field : streamFields)
            ASSERT_TRUE(manual.parse(field.flag, std::to_string(preset.values.*field.member)));
        auto value = streamPresets.front().values;
        manual.apply(value);
        EXPECT_EQ(value, preset.values);
    }
    EXPECT_EQ(parse_terrain_quality("standard"), streamPresets.front().values);
    EXPECT_EQ(parse_terrain_quality("high")->radius, 8);
    StreamOverrides CLI;
    EXPECT_TRUE(CLI.parse("--stream-cells", "128"));
    EXPECT_TRUE(CLI.parse("--detail-radius", "20"));
    EXPECT_TRUE(CLI.parse("--terrain-quality", "extreme"));
    EXPECT_TRUE(CLI.parse("--stream-workers", "7"));
    EXPECT_TRUE(CLI.parse("--terrain-gpu-mib", "8192"));
    auto settings = streamPresets.front().values;
    CLI.apply(settings);
    EXPECT_EQ(stream_name(settings), "Custom");
    birch::ColumnRuntimeConfig config;
    constexpr std::size_t MiB = 1U << 20;
    configure_stream(config, settings, 8, birch::LocalVideoMemory{5120 * MiB, 1024 * MiB}, 20);
    EXPECT_EQ(config.resident_bytes, 16384 * MiB);
    EXPECT_EQ(config.gpu_bytes, 3072 * MiB);
    EXPECT_EQ(config.radii.regionCells, 128);
    EXPECT_EQ(config.radii.prefetch, 20);
    EXPECT_EQ(config.radii.retain, 24);
    EXPECT_EQ(config.spawn_visual_radius, 4);
    EXPECT_EQ(config.workers, 7U);
    EXPECT_EQ(config.pending_columns, 14U);
    EXPECT_EQ(config.upload_bytes, 16 * MiB);
    EXPECT_THROW(CLI.parse("--stream-cells", "96"), std::invalid_argument);
    EXPECT_THROW(CLI.parse("--detail-radius", "65"), std::invalid_argument);
    EXPECT_THROW(CLI.parse("--terrain-ram-mib", "99999999999"), std::invalid_argument);
    EXPECT_THROW(CLI.parse("--commit-us", "-100"), std::invalid_argument);
}

TEST(WorldMenu, GraphWindowSkipsStartupZerosAndExpiresOldSamples) {
    birch::app::MetricHistory history;
    history.add(100);
    EXPECT_EQ(history.p95(), 100);
    for (int i = 1; i <= 120; ++i) history.add(static_cast<float>(i));
    EXPECT_EQ(history.count, 120U);
    EXPECT_EQ(history.p95(), 114);
}

TEST(WorldMenu, RowsAndGuttersAgreeAtEveryWindowSize) {
    for (const auto size : {std::array{640.F, 360.F}, std::array{1280.F, 800.F},
                            std::array{2560.F, 1440.F}, std::array{320.F, 240.F}}) {
        for (int rows : {6, birch::app::setting_rows(false), birch::app::setting_rows(true),
                         birch::app::setting_rows(true, true)}) {
            const MenuLayout menu(size[0], size[1], rows, rows == 6 ? 54.F : birch::app::settingsStep);
            ASSERT_GE(menu.x, 0);
            ASSERT_GE(menu.y, birch::app::statusHudHeight);
            ASSERT_LE(menu.x + menu.width(), size[0]);
            ASSERT_LE(menu.y + menu.height(), size[1]);
            const float center = size[0] * .5F;
            EXPECT_EQ(menu.hit(center, menu.y), -1);
            EXPECT_EQ(menu.hit(center, menu.rowTop(menu.rows) + 1), -1);
            for (int i = 0; i < menu.rows; ++i) {
                const auto rowY = menu.rowTop(i) + menu.rowHeight() * .5F;
                EXPECT_EQ(menu.hit(center, rowY), i);
                EXPECT_EQ(menu.hit(menu.left() - .1F, rowY), -1);
                EXPECT_EQ(menu.hit(menu.right(), rowY), -1);
                EXPECT_EQ(menu.hit(center, menu.rowTop(i) + menu.rowHeight() + menu.scale), -1);
            }
        }
    }
}

TEST(WorldMenu, AnchoredDropdownStaysInsideSheetAndUsesSameHitGeometry) {
    using namespace birch::app;
    for (const auto size :
         {std::array{320.F, 240.F}, std::array{640.F, 360.F}, std::array{1280.F, 800.F}}) {
        const MenuLayout menu(size[0], size[1], setting_rows(true), settingsStep);
        for (int row : {2, 3, 4, 5, 8, mouseSensitivityRow, stickSensitivityRow}) {
            const bool sensitivity = row == mouseSensitivityRow || row == stickSensitivityRow;
            const int count = sensitivity ? static_cast<int>(WorldSettings::sensitivityPresets.size()) + 1 : 7;
            const DropdownLayout popup(menu, row, count);
            if (sensitivity)
                EXPECT_LE(popup.y + popup.height(), menu.rowTop(row));
            EXPECT_GE(popup.y, menu.y);
            EXPECT_LE(popup.y + popup.height(), menu.y + menu.height());
            const auto x = popup.x + popup.width * .5F;
            for (int item = 0; item < popup.rows; ++item)
                EXPECT_EQ(popup.hit(x, popup.rowTop(item) + popup.step * .5F), item);
            EXPECT_EQ(popup.hit(x, popup.y - 1), -1);
            EXPECT_EQ(popup.hit(popup.x - 1, popup.y + 1), -1);
            EXPECT_EQ(popup.hit(x, popup.y + popup.height() + 1), -1);
        }
    }
}

TEST(WorldMenu, DropdownStartsAtCurrentValueWrapsAndCancels) {
    birch::app::DropdownCursor cursor;
    EXPECT_FALSE(cursor.open());
    cursor.start(4, 3, 7);
    EXPECT_TRUE(cursor.open());
    EXPECT_EQ(cursor.row, 4);
    EXPECT_EQ(cursor.item, 3);
    cursor.move(-1, 7);
    EXPECT_EQ(cursor.item, 2);
    cursor.item = 0;
    cursor.move(-1, 7);
    EXPECT_EQ(cursor.item, 6);
    cursor.move(1, 7);
    EXPECT_EQ(cursor.item, 0);
    cursor.cancel();
    EXPECT_FALSE(cursor.open());
}

TEST(WorldMenu, BindingChangesRetireTheOldDefaultAndRouteHeldInput) {
    using Actions = birch::InputActions<char, 2>;
    Actions keys({Actions::Action{"Interact", 'F'}, Actions::Action{"Forward", 'W'}});
    const Actions otherPlayer = keys;
    EXPECT_TRUE(keys.bind(0, 'T'));
    EXPECT_EQ(keys.physical('F'), 'T');
    EXPECT_EQ(keys.translate('T'), 'F');
    EXPECT_EQ(keys.translate('F'), char{});
    EXPECT_TRUE(keys.held('F', [](char key) { return key == 'T'; }));
    EXPECT_EQ(keys.translate('1'), '1');
    EXPECT_EQ(otherPlayer.translate('F'), 'F');
    EXPECT_FALSE(keys.bind(0, 'W'));
    EXPECT_EQ(keys.physical('F'), 'T');
    EXPECT_TRUE(keys.bind(0, 'W', true));
    EXPECT_EQ(keys.translate('W'), 'F');
    EXPECT_EQ(keys.translate('T'), 'W');
}

TEST(WorldMenu, RestoringBindingsRejectsInvalidMapsAsAUnit) {
    using Actions = birch::InputActions<char, 3>;
    Actions keys({Actions::Action{"Interact", 'F'}, Actions::Action{"Forward", 'W'},
                  Actions::Action{"Jump", 'J'}});
    EXPECT_TRUE(keys.restore({'W', 'J', 'F'}));
    EXPECT_EQ(keys.translate('W'), 'F');
    EXPECT_EQ(keys.translate('J'), 'W');
    EXPECT_EQ(keys.translate('F'), 'J');
    const auto before = keys.keys();
    EXPECT_FALSE(keys.restore({'T', 'W', 'W'}));
    EXPECT_FALSE(keys.restore({'T', 'W', 0}));
    EXPECT_EQ(keys.keys(), before);
    keys.reset();
    EXPECT_EQ(keys.translate('F'), 'F');
}

} // namespace
