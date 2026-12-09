#include "../app/menu_layout.hpp"
#include "../app/world_console.hpp"
#include "../app/world_settings.hpp"
#include <array>
#include <gtest/gtest.h>
#include <string>

namespace {
using birch::app::MenuLayout;
using birch::app::WorldSettings;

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
    using birch::app::TerrainQuality;
    using birch::app::terrain_workers;
    EXPECT_EQ(terrain_workers(TerrainQuality::standard, 24), 4u);
    EXPECT_EQ(terrain_workers(TerrainQuality::standard, 4), 2u);
    EXPECT_EQ(terrain_workers(TerrainQuality::high, 24), 8u);
    EXPECT_EQ(terrain_workers(TerrainQuality::ultra, 24), 12u);
    EXPECT_EQ(terrain_workers(TerrainQuality::ultra, 128), 16u);
    EXPECT_EQ(terrain_workers(TerrainQuality::ultra, 0), 4u);
    EXPECT_EQ(terrain_workers(TerrainQuality::ultra, 2), 2u);
}

TEST(WorldMenu, RowsAndGuttersAgreeAtEveryWindowSize) {
    for (const auto size : {std::array{640.F, 360.F}, std::array{1280.F, 800.F},
                            std::array{2560.F, 1440.F}, std::array{320.F, 240.F}}) {
        for (const bool pause : {false, true}) {
            const MenuLayout menu(size[0], size[1], pause ? 15 : 6, pause ? 36.F : 54.F);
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
    for (const auto size :
         {std::array{320.F, 240.F}, std::array{640.F, 360.F}, std::array{1280.F, 800.F}}) {
        const MenuLayout menu(size[0], size[1], 15, 36.F);
        for (int row : {2, 3, 4, 5, 8}) {
            const birch::app::DropdownLayout popup(menu, row, 7);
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

} // namespace
