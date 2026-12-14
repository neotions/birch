#pragma once

#include "birch/ui_style.hpp"

#include <array>
#include <string_view>

namespace dangerous_cavern::trail {

// Match the scimitar’s swept edge, the yew stave's bindings and the wand's
// glass tip. The three drawings are authored in permanent-unlock bit order.
using Emblem = std::array<std::string_view, 16>;
inline constexpr std::array collectionArt{
    Emblem{"              S ", "            SSR ", "          SSRRI ", "        SSRRRI  ",
           "       SRRRRRI  ", "      SRRRRRRII ", "     SRRRRRII   ", "    SRRRRII     ",
           " G  SRRRI       ", " GGSRRI         ", "  GGII          ", "  jGGG          ",
           " jj  GG         ", " Gg             ", "GGg             ", "GG              "},
    Emblem{"   gGG          ", "   : gLLL       ", "    :   jLL     ", "    :     jL    ",
           "     :     jL   ", "     :      fG  ", "      :     fg  ", "      :     jL  ",
           "      :     jL  ", "      :     fg  ", "     :      fG  ", "     :     jL   ",
           "    :     jL    ", "    :   jLL     ", "   : gLLL       ", "   gGG          "},
    Emblem{"            *   ", "         *  W*  ", "           W*CB ", "        WWCCCB  ",
           "         CCHB   ", "        HBHCC   ", "        BHHB    ", "       WBG      ",
           "      HB        ", "     jG         ", "    GL          ", "   Lj           ",
           "  Lj            ", " Lj             ", "Gj              ", "g               "}
};

inline constexpr birch::Color pigment(char code) {
    switch (code) {
    case '*': return {.94F,1,1,1};
    case 'W': return {.74F,.88F,.96F,1};
    case 'H': return {.39F,.58F,.72F,1};
    case 'B': return {.16F,.32F,.53F,1};
    case 'C': return {.24F,.81F,.94F,1};
    case 'S': return {.98F,.98F,.94F,1};
    case 'R': return {.68F,.68F,.66F,1};
    case 'I': return {.32F,.32F,.31F,1};
    case 'G': return {1,.79F,.35F,1};
    case 'g': return {.73F,.46F,.16F,1};
    case 'L': return {.76F,.45F,.21F,1};
    case 'j': return {.44F,.25F,.16F,1};
    case 'f': return {.38F,.62F,.33F,1};
    default: return {.79F,.71F,.54F,1};
    }
}

inline void draw_emblem(birch::DrawList &draw, const Emblem &art, float x, float y, float px, bool owned) {
    for (const auto row : art) {
        for (std::size_t i = 0; i < row.size();) {
            const auto begin = i;
            const auto code = row[i++];
            while (i < row.size() && row[i] == code)
                ++i;
            if (code != ' ')
                draw.rect(x + px * static_cast<float>(begin), y, px * static_cast<float>(i - begin), px,
                          owned ? pigment(code) : birch::Color{.32F,.37F,.40F,1});
        }
        y += px;
    }
}

} // namespace dangerous_cavern::trail
