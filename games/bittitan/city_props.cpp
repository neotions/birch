#include "city_props.hpp"

namespace bittitan::map_geometry {
void tree(Block &b, float x, float z, float h, unsigned seed, float y) {
    b.box(x, y, z, .44F, h * .72F, .44F, {.30F, .21F, .165F}, true);
    if (!b.draw)
        return;
    const Color leaf =
        seed % 8 == 0 ? Color{.91F, .48F, .13F} : mix(pine, {.49F, .67F, .29F}, (seed % 11) * .07F);
    for (int i = 0; i < 4; ++i) {
        const float radius = h * (i == 3 ? .21F : .18F), a = i * 2.094F + seed % 36;
        const Vec3 center{x + (i == 3 ? 0 : radius * .78F * std::cos(a)),
                          y + h * (i == 3 ? .92F : .735F),
                          z + (i == 3 ? 0 : radius * .78F * std::sin(a))};
        for (int j = 0; j < 6; ++j) {
            auto edge = [&](int n) {
                const float f = a + n * 1.04719755F;
                return center + Vec3{std::cos(f), 0, std::sin(f)} * radius;
            };
            const auto p = edge(j), q = edge(j + 1);
            for (const float sign : {1.F, -1.F}) {
                const auto top = center + up * (radius * sign * 1.12F);
                const auto l = sign > 0 ? q : p, r = sign > 0 ? p : q;
                auto n = normalized(cross(r - l, top - l));
                for (auto v : {l, r, top})
                    b.draw->vertices.push_back({v, n, tint(leaf, sign > 0 ? 1.16F : .82F)});
            }
        }
    }
}

// A ceramic frame with stepped corners around a deep blue transit gallery.
// The sunrise and the staggered skyline are separate courses of raised blocks.
void transit_gallery(const Facade &f, float base, float height, bool sunrise) {
    if (!f.b.draw)
        return;
    const float unit = height / 16.F;
    const float w = f.width - 1.6F;
    const float direction = sunrise ? -1.F : 1.F;
    const Color light = sunrise ? amber : ice;
    const float cx = direction * w * .18F;
    f.relief(0, base, w, height, .52F, coal);
    f.pane(0, base + unit, w - unit, height - 2 * unit, .54F,
           sunrise ? Color{.61F, .18F, .27F} : Color{.09F, .52F, .62F}, {.08F, .12F, .31F});
    auto lit = [&](float x, float y, float width, float h, float depth, Color c) {
        f.relief(x, y, width, h, depth, c);
        f.b.glow(f.at(x, y + h * .5F, depth + .02F), f.normal, width, h, c);
    };
    constexpr std::array widths{5, 7, 9, 11, 11, 11, 11, 11, 9, 7, 5};
    for (int i = 0; i < int(widths.size()); ++i) {
        const auto c = sunrise ? mix(vermilion, {1.F, .94F, .47F}, i * .1F)
                               : mix({.09F, .47F, .98F}, foam, i * .1F);
        lit(cx, base + (i + 2.5F) * unit, unit * widths[i], unit * (i < 5 ? .72F : 1.F), .60F, c);
    }
    for (int i = 0; i < 13; ++i) {
        const float x = (i - 6) * w / 13.F;
        const float h = unit * (2.F + (i * 7 % 5));
        f.relief(x, base + unit, w / 13.F, h, .67F, i % 2 ? solar : iron);
        f.relief(x, base + unit, w / 17.F, h * .67F, .71F, coal);
    }
    for (int i = 0; i < 3; ++i) {
        const float width = w * (.29F - i * .055F);
        lit(-direction * w * .22F, base + (8.F + 1.6F * i) * unit, width, .52F * unit, .63F,
            i == 2 ? foam : light);
    }
    for (float s : {-1.F, 1.F}) {
        f.relief(s * (w - unit) * .5F, base, unit, height, .76F, porcelain);
        for (int i = 0; i < 3; ++i) {
            const float x = s * (w * .5F - unit * (1.5F + i));
            const float h = (4 - i) * unit;
            f.relief(x, base, unit, h, .76F, porcelain);
            f.relief(x, base + height - h, unit, h, .76F, porcelain);
        }
        f.relief(0, base + (s > 0 ? height - unit : 0), w - 8.F * unit, unit, .76F, porcelain);
    }
}

constexpr std::array freight{
    vermilion, iron, amber, mint, Color{.33F, .46F, .58F}, Color{.55F, .2F, .16F}};
void container(Block &b, float x, float y, float z, unsigned seed) {
    const auto c = freight[seed % freight.size()];
    b.box(x, y, z, 11.9F, 2.65F, 2.75F, c, true);
    if (!b.draw)
        return;
    for (float s : {-1.F, 1.F}) {
        for (int i = -7; i <= 7; ++i)
            b.panel({x + i * .74F, y + .19F, z + 1.395F * s}, north * s, .18F, 2.3F, tint(c, .54F),
                    tint(c, .86F));
        for (int j : {-1, 1})
            b.panel({x + s * 5.971F, y + .16F, z + .61F * j}, east * s, .12F, 2.28F, stone, chalk);
    }
}

} // namespace bittitan::map_geometry
