#pragma once
#include "map_geometry.hpp"

namespace bittitan::map_geometry {
// Storefronts have real recessed entrances below a continuous upper floor.
// The local facade frame lets the same kit turn both ways around a corner.
struct Facade {
    Block &b;
    Vec3 base, normal;
    float width;
    Vec3 at(float x, float y, float depth) const {
        return base + cross(normal, up) * x + up * y + normal * depth;
    }
    void pane(float x, float y, float w, float h, float depth, Color c, Color top) const {
        b.panel(at(x, y, depth), normal, w, h, c, top);
    }
    void solid(float x, float y, float w, float h, float depth, float thick, Color c,
               bool physical = false) const {
        const auto p = at(x, y, depth);
        b.box(p.x, p.y, p.z, normal.x ? thick : w, h, normal.x ? w : thick, c, physical);
    }
    // Raised trim on axis-aligned walls. The back is buried in the existing wall.
    void relief(float x, float y, float w, float h, float projection, Color color) const {
        solid(x, y, w, h, projection * .5F, projection, color);
    }
    void shop(unsigned seed, Color accent, bool station) const {
        const int bays = static_cast<int>(width / 6);
        const float stride = (width - 1.F) / bays;
        for (int i = 0; i < bays; ++i) {
            const float x = (i - (bays - 1) * .5F) * stride;
            pane(x, .32F, stride - .34F, 3.75F, .045F, coal, glass);
            for (int s : {-1, 1}) {
                pane(x + s * stride * .23F, .6F, stride * .43F, 3.28F, .083F, tint(glass, .82F),
                     seed % 2 ? Color{.45F, .65F, .73F} : Color{.88F, .64F, .35F});
                pane(x + s * stride * .23F, 2.98F, stride * .43F, .12F, .095F, iron, iron);
            }
            if ((i + seed) % 3 == 0) {
                solid(x, 3.75F, stride - .1F, .27F, .85F, 1.78F, accent, true);
                solid(x, 3.42F, stride - .1F, .38F, 1.69F, .12F, accent);
            }
        }
        solid(0, 4.34F, width, .92F, .12F, .32F, coal);
        pane(0, 4.41F, width, .14F, .31F, accent, accent);
        b.glow(at(0, 4.47F, .41F), normal, width - .15F, .16F, accent);
        for (int i = 0; i < bays; ++i) {
            const float x = (i - (bays - 1) * .5F) * stride;
            if ((seed + i) % 3 == 0)
                continue;
            for (float s : {-1.F, 1.F})
                b.glow(at(x + s * stride * .23F, 2.01F, .15F), normal, stride * .40F, 2.08F,
                       seed % 2 ? Color{.38F, .73F, 1.F} : Color{1.F, .61F, .29F},
                       Block::Kind::window);
        }
        const auto text =
            std::array{"PORT", "BOLT", "CAFE", "BANK", "TIDE", "CITY", "LIFT", "DOCK"};
        lettering(b, at(0, 4.61F, .32F), normal, station ? "METRO" : text[seed % text.size()],
                  .115F, foam);
    }
    // Tie floors together with asymmetric, stepped shells. The openings alternate
    // ends between floors so the white ribs wrap from one bay into the next.
    void shell(float y, float h, float side, Color accent) const {
        const float edge = width * .5F;
        const float step = h * .09F;
        const float spine = width * .13F;
        const float x = side * (edge - spine * .5F);
        relief(x, y, spine, h, .58F, porcelain);
        relief(x, y + .09F * h, spine * .52F, .82F * h, .64F, coal);
        relief(x, y + .14F * h, spine * .22F, .72F * h, .67F, accent);
        b.glow(at(x, y + .5F * h, .7F), normal, spine * .2F, .71F * h, accent);
        for (int i = 0; i < 4; ++i) {
            const float atX = side * (edge - spine - (i + .5F) * step);
            const float rise = step * (4 - i);
            relief(atX, y, step, rise, .58F, porcelain);
            relief(atX, y + h - rise, step, rise, .58F, porcelain);
        }
        const float run = width - spine - 4 * step;
        const float mid = -side * (width - run) * .5F;
        relief(mid, y, run, step, .58F, porcelain);
        relief(mid, y + h - step, run, step, .58F, porcelain);
        relief(mid, y + h - step * .59F, run, step * .33F, .65F, solar);
        relief(-side * (edge - run * .19F), y + h - step * .59F, run * .38F, step * .33F, .69F,
               accent);
    }
    void grid(unsigned seed, int floors, float y, Color frame, Color accent, bool tower) const {
        if (!b.draw)
            return;
        const int bays = std::max(3, int(width / (tower ? 3.85F : 4.7F)));
        const float step = (width - 1.25F) / bays;
        const Color sky = mix({.25F, .46F, .56F}, {.62F, .8F, .85F}, (seed % 7) / 7.F);
        const float height = floors * 3.6F;
        if (tower) {
            pane(0, y + .18F, width - 1.1F, height - .36F, .04F, tint(glass, .90F), sky);
            for (int i = 1; i < bays; ++i)
                pane((i - bays * .5F) * step, y + .18F, .18F, height - .36F, .105F, iron, frame);
        }
        for (int f = 0; f < floors; ++f) {
            const float v = y + f * 3.6F;
            if (tower)
                pane(0, v + .12F, width - .85F, f % 5 == 0 ? .62F : .32F, .135F, iron, frame);
            for (int k = 0; k < bays; ++k) {
                const auto n = hash(seed + f * 251 + k * 17);
                const float x = (k - (bays - 1) * .5F) * step;
                b.window(at(x, v + 1.98F, .19F), normal, step * (tower ? .84F : .55F),
                         tower ? 2.35F : 2.12F, seed + f * 251, k);
                if (tower && n % 5 > 1)
                    continue;
                const bool lit = n % 13 == 0;
                const auto c = lit ? Color{1, .76F, .4F}
                                   : mix(glass, sky, (.18F + .42F * f / floors) + .028F * (n % 11));
                if (tower) {
                    pane(x, v + .76F, step - .26F, 2.61F, .084F, tint(c, .75F), c);
                } else {
                    pane(x, v + .52F, step * .73F, 2.7F, .05F, coal, iron);
                    pane(x, v + .67F, step * .61F, 2.37F, .086F, tint(c, .74F), c);
                    if (n % 3 == 0)
                        pane(x, v + .67F, .13F, 2.37F, .125F, iron, frame);
                }
            }
            if (!tower && (f % 3 == 2 || f == floors - 1))
                solid(0, v + 3.3F, width, .25F, .16F, .48F, frame);
        }
        if (tower && width >= 22.F && !b.downtown) {
            for (int i = 0; i + 2 < floors; i += 4)
                shell(y + i * 3.6F, std::min(4, floors - i) * 3.6F, (i / 4 + seed) % 2 ? 1.F : -1.F,
                      accent);
            return;
        }
        for (int s : {-1, 1}) {
            if (tower)
                solid(s * (width * .5F - 1.F), y, 1.12F, height + .8F, .28F, .72F, frame);
            if (tower && seed % 3 == 0) {
                pane(s * (width * .5F - 1.F), y + .6F, .37F, height - .8F, .69F, accent, foam);
                b.glow(at(s * (width * .5F - 1.F), y + height * .5F, .74F), normal, .37F,
                       height - 1.2F, accent);
            }
        }
    }
};

} // namespace bittitan::map_geometry
