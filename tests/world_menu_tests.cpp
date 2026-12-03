#include "../app/menu_layout.hpp"
#include "../app/world_settings.hpp"
#include <array>
#include <gtest/gtest.h>
#include <string>

namespace {
using birch::app::MenuLayout;
using birch::app::WorldSettings;

TEST(WorldMenu, AcceptsWholeRenderDistancesOnlyWithinClipRange) {
    EXPECT_EQ(WorldSettings{}.renderDistance, 450);
    for (const char *distance : {"24", "48", "96", "327", "450", "2048"}) {
        const auto parsed = WorldSettings::parseRenderDistance(distance);
        ASSERT_TRUE(parsed);
        EXPECT_EQ(*parsed, std::stoi(distance));
    }
    for (const char *distance :
         {"", "23", "2049", "-24", "+24", "96.5", "3e2", " 96", "96m", "9999999999999"})
        EXPECT_FALSE(WorldSettings::parseRenderDistance(distance)) << distance;
}

TEST(WorldMenu, RowsAndGuttersAgreeAtEveryWindowSize) {
    for (const auto size : {std::array{640.F, 360.F}, std::array{1280.F, 800.F},
                            std::array{2560.F, 1440.F}, std::array{320.F, 240.F}}) {
        for (const bool pause : {false, true}) {
            const MenuLayout menu(size[0], size[1], pause ? 8 : 3, pause ? 34.F : 55.F);
            ASSERT_GE(menu.x, 0);
            ASSERT_GE(menu.y, 0);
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
} // namespace
