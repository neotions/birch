#pragma once

#include "brook_supplies.hpp"
#include "birch/render.hpp"

namespace dangerous_cavern::brook {
inline void draw_supply_icon(birch::DrawList &out, Supply item, float x, float y, float size) {
    using Rows = std::array<std::string_view, 8>;
    // The three live fish have distinct profiles and markings at 32 pixels.
    static constexpr std::array<Rows, supplyCount> art{{
        {"............", ".....a......", ".+..aba.....", ".aabbbbbaa..", "..abbaabbbe.",
         ".abbbbbbbb+.", ".+..+++++...", "............"},
        {"............", ".+..........", ".a.....a....", ".abaaaabbaa.", "..ab++++bbe.",
         ".abaaaaaaaa.", ".+...a.a....", "............"},
        {"............", "....a.aa....", ".a.abbbbaa..", ".aabbabbbbe.", "..bbbb+abaa.",
         ".aaba++baa..", ".a..aa......", "............"},
        {"............", ".....bbbb...", "....baaaab..", "...baaaabb..", "..baaaaba+..",
         ".baaaaba++..", ".baaaba++...", "..bbba++...."},
        {".......a....", ".a.....baa..", ".baa.abb+...", "..abbab+....", "...b++aaba..",
         "..b+++ba....", ".ba..bab....", "......a....."},
        {"............", "............", "....++++++..", "...aaaaaaab.", "..aaaaaaaa+.",
         ".abbbbbbbb+.", ".+++++++++..", "............"},
        {"............", "...++++++...", "..+aabbb++..", ".+abbabbe++.", ".+aabbbaa++.",
         "..++++++++..", "...aaaaaa...", "............"},
        {"............", "....++++....", "...+bbbb+...", "..+babbba+..", "..+bbabbb+..",
         "..+babbba+..", "...+bbb++...", "....+++....."},
    }};
    const auto color = supply(item).color;
    const birch::Color shadow{.53F * color.r, .53F * color.g, .53F * color.b, 1.F};
    const birch::Color highlight{std::lerp(color.r, 1.F, .55F), std::lerp(color.g, 1.F, .55F),
                                 std::lerp(color.b, 1.F, .55F), 1.F};
    const float unit = size / 12.F;
    const auto &pixels = art[slot(item)];
    for (unsigned row = 0; row < pixels.size(); ++row) {
        for (unsigned column = 0; column < pixels[row].size(); ++column) {
            const auto pixel = pixels[row][column];
            if (pixel == '.')
                continue;
            const auto tint = pixel == 'a' ? shadow : pixel == 'b' ? color :
                              pixel == 'e' ? birch::Color{.08F, .10F, .13F, 1.F} : highlight;
            out.rect(x + column * unit, y + (row + 2) * unit, unit, unit, tint);
        }
    }
}
} // namespace dangerous_cavern::brook
