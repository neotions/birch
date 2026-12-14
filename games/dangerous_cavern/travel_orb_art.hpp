#pragma once

#include "birch/render.hpp"
#include "orb_travel.hpp"

#include <array>
#include <string_view>

namespace dangerous_cavern::travel_art {

using Sprite = std::array<std::string_view, 24>;

// The light of the hearth caught in river glass, cradled in brass.
inline constexpr Sprite returning{
    "........................", "........................",
    ".........WWWWWW.........", ".......WWccccccWW.......",
    ".....WWccaaccaaaacc.....", "....WWcWWccaaaaaaacc....",
    "....WcWWcaaaaaaaaaac....", "...WcWccaaaaaaaacaaac...",
    "...Wccaaaacccgggaaaac...", "..WcaaaaaaaWagggaaaatd..",
    "..GcttttttWGWgggtttttd..", ".GgctttttWGgGWggtttttd..",
    "GgWcttttWGgggGWgtttttd..", "GgWctttWGgggggGWtttttd..",
    "GgWcddWGgggggggGWdddtd..", ".GgWaddgggWWgggddddtd...",
    "..GGgddgggGGgggddddtd...", "...gGGGgtccccctttdtd....",
    "....cggGGGGggccadtdd....", ".....ccagggGGGGGgdd.....",
    ".......ccttggggGGGGg....", ".........ddddddggggGg...",
    "........................", "........................"
};

// Five shards frame the Upfall. Two pines hang from the lake above it.
inline constexpr Sprite matter{
    "............W...........", "...........Lkm..........",
    ".W..........v.........W.", ".LLv......WWWW......LLm.",
    "..Lkm..WWLLLLLLWL..Lvkm.", "...vm.WLLmmmmmmvvL..vm..",
    ".....WWWmmvvvvmmvvL.v...", "....WWccWWccWcccacvL....",
    "....WcaaaaccaaataaaL....", "....Lmmkkmmmmmmkkvmv....",
    "...WLkkkkkkvLkkkkkkvL...", "...WvmkkkkvWLvkkkkmvv...",
    "...WmkkkklvLvvmkkkklv...", "...WLmkkmmvlvmmlkkmkv...",
    "....LmkmmmlWlmmmlkmk....", "....WvmmmlvLvllllmkv....",
    "....Lvvmmvlmlvmmmkkv....", ".....LvvmllWllmmkkv.L...",
    "....L.Lvvmlclmmkkv..Lkm.", "..LLv..LLvlLkkkvv..Lvkm.",
    ".Lkkm.....Lcvv......vm..", "..km.................m..",
    "..v.....................", "........................"
};

inline constexpr birch::Color pigment(char pixel) {
    switch (pixel) {
    case 'W': return {.98F,1,1,1};
    case 'c': return {.62F,.98F,.98F,1};
    case 'a': return {.21F,.81F,.84F,1};
    case 't': return {.07F,.51F,.59F,1};
    case 'd': return {.04F,.24F,.35F,1};
    case 'g': return {.65F,.35F,.16F,1};
    case 'G': return {1,.82F,.39F,1};
    case 'L': return {.91F,.82F,1,1};
    case 'l': return {.72F,.49F,1,1};
    case 'v': return {.53F,.27F,.93F,1};
    case 'm': return {.28F,.14F,.58F,1};
    default: return {.08F,.05F,.20F,1};
    }
}

inline void draw(birch::DrawList &ui, const Sprite &sprite, float x, float y, float size) {
    const float px = size / static_cast<float>(sprite.size());
    for (const auto row : sprite) {
        for (std::size_t i = 0; i < row.size();) {
            const auto begin = i;
            const char pixel = row[i++];
            while (i < row.size() && row[i] == pixel)
                ++i;
            if (pixel != '.')
                ui.rect(x + px * static_cast<float>(begin), y, px * static_cast<float>(i - begin), px, pigment(pixel));
        }
        y += px;
    }
}

inline void gather(birch::DrawList &ui, float w, float h, std::uint8_t effect) {
    const bool up = effect & 128;
    const float t = static_cast<float>(effect & 127) / orbs::gatherTicks;
    const float x = .5F * w, y = h * (.64F - .14F * t);
    const float size = h * (.048F + .052F * t * t);
    const auto accent = pigment(up ? 'l' : 'c');
    ui.rect(0, 0, w, h, {.02F,.02F,.08F,.44F*t});
    for (int i = 0; i < 5; ++i) {
        const float a = 1.256637F * i + t * 1.65F;
        const float radius = size * (.55F + (1.F - t) * 3.F);
        const float dx = std::cos(a) * radius, dy = std::sin(a) * radius;
        const float r = .033F * size;
        ui.rect(x + dx - r, y + dy - 2 * r, 2 * r, 4 * r, accent);
        ui.rect(x + dx - 2 * r, y + dy - r, 4 * r, 2 * r, pigment('W'));
    }
    draw(ui, up ? matter : returning, x - .5F * size, y - .5F * size, size);
    const float flare = t * t * t * t;
    ui.rect(x - size * flare, y, size * 2 * flare, 2, accent);
    ui.rect(0, 0, w, h, {accent.r, accent.g, accent.b, .32F * flare});
}

inline void motes(birch::DrawList &scene, birch::Vec3 feet, std::uint8_t effect) {
    const auto tint = pigment(effect & 128 ? 'l' : 'c');
    const float t = static_cast<float>(effect & 127) / orbs::gatherTicks;
    for (int i = 0; i < 15; ++i) {
        const float a = 1.256637F * i + 2.8F * t;
        const float radius = .75F - .35F * t;
        const auto pos = feet + birch::Vec3{radius * std::cos(a), t * 1.45F + .18F * (i / 5), radius * std::sin(a)};
        scene.box(pos, {.055F,.075F,.055F}, i < 5 ? pigment('W') : tint);
    }
}
} // namespace dangerous_cavern::travel_art
