#include "eden.hpp"
#include "map_geometry.hpp"

namespace bittitan {
using namespace map_geometry;
namespace {
namespace colony {
using eden::Use;
Vec3 raised(Vec3 a, float h) {
    a.y += h;
    return a;
}
constexpr Color rust{.73F, .34F, .21F}, sand{.86F, .47F, .30F}, oxide{.52F, .22F, .14F},
    navy{.09F, .22F, .34F}, milk{.95F, .93F, .85F}, grass{.40F, .69F, .23F}, oak{.70F, .43F, .25F},
    leaf{.24F, .59F, .22F}, pool{.09F, .76F, .86F};
void pane(Block &b, Vec3 a, Vec3 c, Vec3 d, Vec3 e, Color col, bool solid = true) {
    // Birch draws both sides. Opposite normals at the same depth fight on opaque
    // panels. Keep the reverse winding for collision and the second blend for glass.
    b.quad(a, c, d, e, col, col, solid);
    b.quad(e, d, c, a, col, col, solid, col.a < 1.F);
}
constexpr float circle = 2 * std::numbers::pi_v<float>;
Vec3 spoke(float t) {
    return {std::cos(t), 0, std::sin(t)};
}
float noise(unsigned seed) {
    return (hash(seed) & 65535) / 65535.F;
}
void facet(Block &b, Vec3 a, Vec3 c, Vec3 d, Color col, bool solid = false, bool visible = true) {
    if (solid) {
        auto k = static_cast<unsigned>(b.shape.collisionVertices.size());
        b.shape.collisionVertices.insert(b.shape.collisionVertices.end(), {a, c, d});
        b.shape.collisionIndices.insert(b.shape.collisionIndices.end(), {k, k + 1, k + 2});
    }
    if (b.draw && visible) {
        const auto n = normalized(cross(c - a, d - a));
        for (auto v : {a, c, d})
            b.draw->vertices.push_back({v, n, col});
    }
}
// A ring strip. The path runs counterclockwise in the x,z plane.
void band(Block &b, Vec3 center, float inner, float outer, float begin, float end, Color c,
          int count) {
    if (!b.draw)
        return;
    auto a = spoke(begin);
    for (int k = 1; k <= count; ++k) {
        auto d = spoke(std::lerp(begin, end, float(k) / count));
        b.quad(center + a * inner, center + d * inner, center + d * outer, center + a * outer, c,
               c);
        a = d;
    }
}
void railing(Block &b, Vec3 a, Vec3 c, int spans, float h = 1.24F) {
    for (int i = 0; i <= spans; ++i) {
        Vec3 v = a + (c - a) * (float(i) / spans);
        b.bar(v, raised(v, h), .13F, iron);
    }
    b.bar(raised(a, h * .47F), raised(c, h * .47F), .1F, porcelain);
    b.bar(raised(a, h), raised(c, h), .19F, amber, true);
}
void duct(Block &b, Vec3 a, Vec3 c, float r, Color col, bool solid = false) {
    if (!b.draw && !solid)
        return;
    auto axis = normalized(c - a),
         u = normalized(cross(axis, std::abs(axis.y) > .95F ? east : up)) * r, v = cross(axis, u);
    auto p = u;
    for (int i = 1; i <= 8; ++i) {
        auto q = u * std::cos(i * circle / 8) + v * std::sin(i * circle / 8);
        b.quad(a + p, a + q, c + q, c + p, col, col, solid);
        p = q;
    }
}
void bench(Block &b, float x, float y, float z) {
    for (float s : {-1.F, 1.F})
        b.box(x + s * .94F, y, z, .16F, .5F, .55F, iron);
    b.box(x, y + .45F, z, 2.5F, .12F, .65F, oak, true);
    b.box(x, y + .65F, z + .29F, 2.5F, .45F, .13F, oak, true);
}
void tank(Block &b, float x, float y, float z, float r, float h) {
    b.drum({x, y, z}, r, h, milk, true, 16);
    for (float f : {.08F, .62F, .92F})
        b.drum({x, y + h * f, z}, r + .09F, h * .065F, f > .9F ? amber : navy, false, 16);
    b.drum({x, y + h, z}, r * .57F, .8F, iron, true);
    b.box(x, y + h, z, .24F, 3, .24F, foam);
    b.bulb({x, y + h + 3, z}, vermilion, .4F, 5, Block::Kind::beacon);
}
void steps(Block &b, float x, float y, float z, float rise, float w, float sign) {
    const int n = int(std::ceil(rise / .25F));
    for (int i = 0; i < n; ++i) {
        const float h = (i + 1) * rise / n;
        b.box(x, y, z - sign * (i + .5F) * .46F, w, h, .46F, i % 4 ? porcelain : stone, true);
    }
    for (float s : {-1.F, 1.F}) {
        float edge = x + s * (w * .5F + .04F);
        Vec3 a{edge, y, z}, c{edge, y + rise, z - sign * n * .46F};
        if (s == sign)
            pane(b, a, {edge, y, c.z}, c, raised(a, .18F), stone, false);
        else
            pane(b, raised(a, .18F), c, {edge, y, c.z}, a, stone, false);
        b.bar(raised(a, 1), raised(c, 1), .14F, amber, true);
        b.bar(raised(a, .10F), raised(c, .10F), .39F, milk);
        b.bar(raised(a, -.13F), raised(c, -.13F), .16F, navy);
        int sections = (n + 6) / 7;
        for (int i = 0; i <= sections; ++i) {
            Vec3 v = a + (c - a) * (float(i) / sections);
            b.bar(v, raised(v, 1), .12F, iron);
            if (i)
                b.bar({edge, y, v.z}, v, .19F, porcelain);
        }
    }
}
#include "eden_garden.inc"

struct Room {
    Block &b;
    float x, y, z;
    void box(float u, float h, float v, float w, float t, float d, Color color,
             bool solid = false) {
        b.box(x + u, y + h, z + v, w, t, d, color, solid);
    }
    void desk(float u, float v, Color c, bool screen = true) {
        b.plane(x + u, y + .049F, z + v + .47F, 3.24F, 2.72F, {.37F, .26F, .21F});
        for (float s : {-1.F, 1.F}) {
            box(u + s * 1.02F, 0, v, .34F, .91F, 1.14F, c, true);
            box(u + s * 1.02F, 0, v, .62F, .12F, 1.24F, iron);
        }
        box(u, .76F, v, 2.75F, .15F, 1.28F, c, true);
        box(u, .33F, v - .51F, 2.3F, .43F, .15F, c);
        if (screen) {
            box(u - 1, .13F, v, .65F, .64F, 1.F, stone);
            for (float k : {.3F, .59F})
                box(u - 1, k, v + .51F, .32F, .06F, .07F, iron);
        }
        box(u, .91F, v, 2.85F, .09F, 1.37F, milk);
        if (screen) {
            box(u, 1, v, .18F, .4F, .28F, iron);
            box(u, 1.25F, v, 1, .64F, .14F, coal);
            box(u, 1.3F, v + .078F, .89F, .54F, .02F, pool);
            box(u, 1, v + .43F, .88F, .05F, .32F, iron);
            for (int j = 0; j < 4; ++j)
                box(u - .18F, 1.38F + j * .097F, v + .097F, j % 2 ? .34F : .48F, .036F, .024F,
                    foam);
            box(u + .25F, 1.34F, v + .096F, .25F, .3F, .024F, navy);
            b.drum({x + u + .96F, y + 1, z + v - .17F}, .14F, .27F, amber, false, 8);
        } else
            for (float s : {-1.F, 1.F}) {
                b.drum({x + u + s * .65F, y + 1, z + v}, .24F, .05F, foam);
                b.drum({x + u + s * .95F, y + 1, z + v - .22F}, .09F, .21F, amber);
            }
        box(u, 0, v + 1.23F, .8F, .5F, .73F, navy, true);
        box(u, .5F, v + 1.56F, .8F, .68F, .12F, c, true);
    }
    void rack(float u, float v, bool produce) {
        for (int l = 0; l < 4; ++l) {
            box(u, l * .74F, v, 4, .12F, 1, iron);
            for (float s : {-1.F, 1.F}) {
                box(u, l * .74F + .07F, v + s * .53F, 4, .16F, .08F, stone);
                for (int j = -2; j <= 2; ++j)
                    box(u + .75F * j, l * .74F + .1F, v + s * .58F, .28F, .085F, .04F,
                        j == 1 ? amber : milk);
            }
            for (int i = -2; i <= 2; ++i)
                box(u + i * .76F, l * .74F + .12F, v, .67F, produce ? .34F : .52F, .8F,
                    produce ? (l == 0   ? amber
                               : l == 2 ? vermilion
                                        : leaf)
                            : ((i + l) % 2 ? stone : oak));
        }
        for (float s : {-1.F, 1.F})
            box(u + s * 1.93F, 0, v, .14F, 3, 1, navy);
        b.hull(x + u, y, z + v, 4, 2.85F, 1);
    }
    void bed(float u, float v, Color blanket) {
        box(u, 0, v, 2, .44F, 3.4F, oak, true);
        box(u, .44F, v, 2, .28F, 3.4F, milk, true);
        box(u, .72F, v + .48F, 2.03F, .09F, 2.33F, blanket);
        box(u, .72F, v - 1.12F, 1.43F, .16F, .68F, foam);
        box(u + 1.7F, 0, v - 1, 1, .91F, 1, oak, true);
        box(u + 1.7F, .91F, v - 1, .12F, .55F, .12F, iron);
        box(u + 1.7F, 1.32F, v - 1, .56F, .36F, .56F, amber);
    }
    void home(Use use, int level) {
        const Color accent = use == Use::crew ? navy : level ? vermilion : mint;
        for (float s : {-1.F, 1.F}) {
            box(s * 8, 0, -3, 10, 4, .34F, milk, true);
            box(s * 8, 1, -2.79F, 4, 1.8F, .1F, oak);
            box(s * 8, 1.17F, -2.72F, 3.6F, 1.46F, .08F, accent);
            bed(s * 8, -7, accent);
            if (use == Use::crew)
                bed(s * 4, -7, amber);
        }
        desk(-6, 4, oak, false);
        desk(6, -.7F, navy);
        rack(-10, 8, false);
        box(-10, 0, 1, 4, 1.1F, 1.3F, porcelain, true);
        box(-10, 1.1F, 1, 2, .08F, 1, iron);
        box(-12, 0, 1, 1.3F, 2.6F, 1.4F, foam, true);
        box(5, 0, 6, 4, .65F, 1.6F, accent, true);
        box(5, .65F, 6.65F, 4, .66F, .32F, accent, true);
        box(5, 0, 3.6F, 3, .41F, 1.2F, oak, true);
        for (int j = 0; j < 3; ++j)
            box(4 + j * .52F, .41F, 3.6F, .4F, .08F, .5F, j == 2 ? amber : foam);
        box(11, 0, 7, .8F, .9F, .8F, stone, true);
        box(11, .86F, 7, .21F, 1.13F, .21F, oak);
        canopy(b, {x + 11, y + 1.8F, z + 7}, 1.17F, .96F, leaf, 12);
        // Inlaid shelves, woven runners and family photographs.
        b.plane(x + 6, y + .051F, z + 5, 7.4F, 5.3F, navy);
        b.plane(x + 6, y + .062F, z + 5, 7, 4.9F, accent);
        for (int j = 0; j < 8; ++j) {
            float p = 3.F + j * .84F;
            b.plane(x + p, y + .071F, z + 5, .075F, 4.8F, porcelain);
        }
        for (float s : {-1.F, 1.F}) {
            box(5 + s * 1.91F, .61F, 6, .32F, .62F, 1.66F, accent);
            box(5 + s * 1.27F, .67F, 6.35F, .82F, .52F, .3F, s > 0 ? milk : amber);
            box(8 * s, 2.96F, -2.79F, 5, .14F, .51F, oak);
            for (int j = -3; j <= 3; ++j) {
                float k = noise(441 + j);
                box(8 * s + j * .52F, 3.03F, -2.76F, .4F, .35F + .45F * k, .29F,
                    j % 2 ? accent : porcelain);
            }
            box(8 * s, 1.32F, -2.65F, 3.3F, .69F, .07F, rust);
            box(8 * s - .72F, 2.12F, -2.62F, .44F, .44F, .08F, amber);
            box(8 * s + .61F, 1.87F, -2.59F, 1.27F, .49F, .08F, oxide);
        }
        box(-10, 2.4F, 1, 3.6F, .1F, 1, oak);
        for (int j = 0; j < 5; ++j)
            b.drum({x - 11 + j * .57F, y + 2.46F, z + 1}, .19F, .52F, j % 2 ? iron : milk, false,
                   8);
    }
};
void furnish(Block &b, eden::Building site) {
    const auto [use, x, z, w, d, h, y] = site;
    Room a{b, x, y, z};
    if (use == Use::shop || use == Use::clinic || use == Use::market || use == Use::canteen) {
        for (float s : {-1.F, 1.F}) {
            b.plane(x + 2.71F * s, y + .049F, z, .16F, d, foam);
            a.box(10 * s, h - 2.42F, 7, 7, 1.25F, .44F, navy);
            a.box(10 * s, h - 2.31F, 7, 6.73F, .14F, .48F, use == Use::clinic ? mint : amber);
            for (int k = -1; k <= 1; ++k) {
                a.box(10 * s + 2 * k, h - 1.91F, 7, 1.64F, .24F, .49F, porcelain);
                a.box(10 * s + 2 * k, h - 1.17F, 7, .09F, 1.17F, .09F, iron);
            }
            for (int j = 0; j < 4; ++j) {
                float u = s * (4.7F + j * 3.4F);
                a.box(u, 0, -d / 2 + 1.4F, 3.27F, 1.21F, 1.92F, navy, true);
                a.box(u, 1.21F, -d / 2 + 1.4F, 3.33F, .14F, 2.F, milk);
                for (int k = 0; k < 3; ++k)
                    a.box(u + k - 1, .12F, -d / 2 + 2.39F, .92F, .92F, .12F, stone);
                b.drum({x + u, y + 1.35F, z - d / 2 + 1.34F}, .43F, j % 2 ? .76F : .48F,
                       j % 2 ? amber : iron, false, 8);
            }
        }
    }
    switch (use) {
    case Use::market:
    case Use::shop:
        for (float s : {-1.F, 1.F}) {
            for (int i = 0; i < 3; ++i) {
                a.rack(s * 12, -8.F + i * 6, use == Use::market);
                a.desk(s * 6, -8.F + i * 6, use == Use::shop ? iron : oak);
            }
            if (use == Use::shop) {
                a.box(s * 9, 0, 9, 8, 1.5F, 2, navy, true);
                for (int i = 0; i < 3; ++i)
                    b.drum({x + s * 9 + 2 * i - 2, y + 1.5F, z + 9}, .7F, .6F, amber);
            } else
                a.rack(s * 11, 10, true);
        }
        break;
    case Use::clinic:
        for (float s : {-1.F, 1.F}) {
            for (int j = 0; j < 3; ++j) {
                float u = s * (5 + j * 5.F);
                a.bed(u, -7, mint);
                a.box(u, 1.8F, -9, 2, 1.4F, .4F, navy);
                a.box(u, 2.4F, -8.78F, 1.3F, .12F, .1F, ice);
                bench(b, x + u, y, z + 9);
            }
            a.desk(7 * s, 3, foam);
        }
        break;
    case Use::canteen:
        for (float s : {-1.F, 1.F}) {
            for (int i = 0; i < 3; ++i)
                for (int j = 0; j < 3; ++j)
                    a.desk(s * (5.F + 4 * i), -3.F + 5 * j, oak, false);
            a.box(s * 10, 0, -10, 12, 1.1F, 2, iron, true);
            for (int i = 0; i < 5; ++i)
                b.drum({x + s * 10 + i * 2.F - 4, y + 1.1F, z - 10}, .65F, .43F,
                       i % 2 ? stone : amber);
        }
        break;
    case Use::apartments:
        // A real upper apartment, with a stairwell cut out of its east edge.
        a.box(-3, 5.65F, 0, 34, .35F, d, oak, true);
        for (float s : {-1.F, 1.F})
            a.box(17, 5.65F, 10 * s, 6, .35F, 10, oak, true);
        steps(b, x + 17, y, z + 6.04F, 6, 4, 1);
        a.y += 6;
        a.home(use, 1);
        a.y -= 6;
        [[fallthrough]];
    default:
        a.home(use, 0);
        break;
    }
}

void building(Block &b, Block &windows, eden::Building site) {
    const auto [use, x, z, w, d, h, y] = site;
    constexpr float gap = 2.4F, door = 3.6F;
    const float rise = eden::stair_rise(use);
    if (rise > 0) {
        b.box(x, y - rise - .3F, z, w + 7, rise - .6F, d + 7, oxide, true);
        b.box(x, y - .9F, z, w + 8, .9F, d + 8, porcelain, true);
        steps(b, x, y - rise, z + d / 2 + 4 + std::ceil(rise / .25F) * .46F, rise, 5, 1);
        for (float s : {-1.F, 1.F}) {
            for (float t : {-1.F, 1.F}) {
                if (!(use == Use::apartments && t < 0 && s > 0) &&
                    !(use == Use::crew && t > 0 && s < 0))
                    railing(b, {x + s * 3, y, z + t * (d / 2 + 3.8F)},
                            {x + s * (w / 2 + 3.8F), y, z + t * (d / 2 + 3.8F)}, 6);
                b.box(x + s * (w / 2 + 1), y - rise, z + t * (d / 2 + 3.5F), 2, rise, 1.2F, iron,
                      true);
            }
        }
    }
    b.plane(x, y + .032F, z, w, d, use == Use::clinic ? porcelain : oak);
    b.box(x, y + h, z, w + 1, .45F, d + 1, milk, true);
    for (float s : {-1.F, 1.F}) {
        for (bool front : {true, false}) {
            const float len = front ? w : d;
            const float cut = front ? gap : 0;
            auto piece = [&](float offset, float bottom, float size, float height, float depth,
                             Color c, bool solid = true) {
                b.box(front ? x + offset : x + s * w / 2, y + bottom,
                      front ? z + s * d / 2 : z + offset, front ? size : depth, height,
                      front ? depth : size, c, solid);
            };
            if (cut > 0) {
                if (use == Use::apartments) {
                    piece(0, door, 2 * cut, 6 - door, .6F, milk);
                    piece(0, 9.6F, 2 * cut, h - 9.6F, .6F, milk);
                } else
                    piece(0, door, 2 * cut, h - door, .6F, milk);
            }
            for (float side : {-1.F, 1.F}) {
                const float span = len / 2 - cut, mid = side * (cut + span / 2);
                constexpr float band = 2.F;
                constexpr float height = 2.F;
                piece(mid, 0, span, band, .56F, milk);
                if (use == Use::apartments) {
                    piece(mid, 4, span, 3.35F, .56F, milk);
                    piece(mid, 9.8F, span, 2.2F, .56F, milk);
                    auto window = front ? Vec3{x + mid - span * .5F, y + 7.35F, z + s * d / 2}
                                        : Vec3{x + s * w / 2, y + 7.35F, z + mid - span * .5F};
                    auto end = window + (front ? east : north) * span;
                    pane(windows, window, end, raised(end, 2.45F), raised(window, 2.45F),
                         {.08F, .24F, .42F, .64F});
                    for (int j = 0; j <= 4; ++j)
                        piece(mid + span * (j - 2) / 4, 7.35F, .21F, 2.45F, .82F, iron, false);
                    piece(mid, 7.22F, span, .14F, .93F, porcelain, false);
                } else
                    piece(mid, band + height, span, h - band - height, .56F, milk);
                piece(mid, .08F, span, .61F, .79F, iron, false);
                piece(mid, band - .24F, span, .25F, .88F, porcelain, false);
                piece(mid, band + height, span, .21F, 1.15F, navy, false);
                piece(mid, band + height + .21F, span, .23F, 1.36F, porcelain, false);
                for (int j = 0; j < 4; ++j) {
                    float post = mid + span * (j - 1.5F) / 4;
                    piece(post, .74F, .09F, band - .74F, .60F, stone, false);
                    piece(post, h - 1.81F, .085F, 1.28F, .61F, stone, false);
                }
                for (int j = 0; j <= 4; ++j)
                    piece(mid + span * (j - 2) / 4, band, .22F, height, .68F, navy, false);
                const Vec3 low = front ? Vec3{x + mid - span / 2, y + band, z + s * d / 2}
                                       : Vec3{x + s * w / 2, y + band, z + mid - span / 2};
                const auto end = low + (front ? east : north) * span;
                pane(windows, low, end, end + up * height, low + up * height,
                     {.08F, .24F, .42F, .73F});
                if (cut > 0) {
                    piece(side * (cut + .5F), 0, 1, door + 1, 1.25F, amber);
                    piece(side * (cut + .51F), .8F, .3F, door - 1, 1.3F, ice, false);
                }
            }
            if (cut > 0)
                piece(0, door, 2 * cut, 1, 1.28F, amber);
            piece(0, h - .54F, len, .4F, .85F, navy, false);
        }
        for (float t : {-1.F, 1.F}) {
            const float u = x + s * (w / 2 - 2), v = z + t * (d / 2 - 2);
            b.box(u, y, v, .65F, h, .65F, navy, true);
            b.bulb({u, y + h - .8F, v}, amber, .45F, 9);
            b.box(u, y + h + .45F, v, 4, 1.4F, 3, stone, true);
            for (int l = -2; l <= 2; ++l)
                b.box(u + l * .57F, y + h + 1.85F, v, .25F, .1F, 2.5F, iron);
        }
        if (use == Use::apartments) {
            // Upper balcony for the apartment, open to the sky.
            b.box(x, y + 5.6F, z + s * 17, 30, .4F, 4, milk, true);
            railing(b, {x - 15, y + 6, z + s * 18.9F}, {x + 15, y + 6, z + s * 18.9F}, 9);
            for (float t : {-1.F, 1.F}) {
                float u = x + t * 10, v = z + 17.6F * s;
                b.box(u, y + 6, v, 5, .75F, 1.2F, porcelain, true);
                for (int i = -2; i <= 2; ++i) {
                    b.box(u + i, y + 6.75F, v, .86F, .53F, .8F, i % 2 ? leaf : grass);
                    b.box(u + i, y + 7.28F, v, .33F, .28F, .42F, i % 2 ? vermilion : amber);
                }
            }
        }
        b.box(x + s * (w * .25F), y + h - .22F, z, .55F, .16F, d * .76F, foam);
    }
    // Connect roof services to the street, with different circuits for each district.
    const Color service = use == Use::clinic ? pool : navy;
    for (float s : {-1.F, 1.F}) {
        const float u = x + s * (w / 2 - 3), v = z + d / 2 + .8F;
        b.box(u, y, v, .85F, h + .9F, .78F, service, true);
        for (float t : {.15F, .75F})
            b.box(u, y + t * h, v, 1.13F, .54F, 1.1F, amber);
        b.box(u, y + h + .5F, v - 3, .85F, .8F, 6, service, true);
        b.box(x, y + door + .5F, z + s * (d / 2 + 1.25F), gap * 2 + 2, .42F, 3, navy, true);
        b.box(x, y + door + .4F, z + s * (d / 2 + 2.5F), gap * 2, .12F, .28F, ice);
        b.bulb({x, y + door + .2F, z + s * (d / 2 + 2.6F)}, ice, .54F, 9);
        {
            b.box(x + s * 7, y + h + .49F, z, 9, .65F, 8, navy, true);
            for (int i = -2; i <= 2; ++i)
                b.box(x + s * 7 + i * 1.75F, y + h + 1.14F, z, 1.6F, .09F, 7.5F, solar);
            for (int j = -1; j <= 1; ++j) {
                b.box(x + s * 8, y + h - .52F, z + j * 7.F, 5, .32F, .9F, navy);
                b.box(x + s * 8, y + h - .6F, z + j * 7.F, 4.75F, .1F, .7F, foam);
            }
        }
    }
    // Different rooflines identify the services at street level. Return
    // lines bend into the parapet instead of stopping at the roof edge.
    const float top = y + h + .45F;
    for (float face : {-1.F, 1.F}) {
        for (float side : {-1.F, 1.F}) {
            auto p = Vec3{x + face * (w / 2 + .85F), y, z + side * (d / 2 - 4)};
            for (int k = 0; k < 2; ++k) {
                auto foot = p + north * (k * 1.1F);
                auto high = raised(foot, h + .35F);
                auto elbow = high + Vec3{-face * .98F, .98F, 0};
                duct(b, foot, high, .44F, stone, true);
                duct(b, high, elbow, .45F, porcelain);
                duct(b, elbow, elbow - east * (face * 4), .44F, stone);
                for (float v : {.16F, .82F})
                    b.drum(raised(foot, h * v), .56F, .38F, amber, false, 8);
            }
            b.box(p.x, y, p.z + .55F, 1.22F, .9F, 2.73F, navy, true);
            // Recessed fans on a raised perimeter frame.
            b.box(x + face * (w * .5F - 1), top, z + side * (d / 2 - 7), 2, .43F, 9, porcelain);
        }
        b.box(x, top, z + face * (d / 2 - .4F), w, .55F, .82F, porcelain);
        b.box(x + face * (w / 2 - .4F), top, z, .82F, .55F, d, porcelain);
        if (use == Use::pioneer) {
            b.box(x + face * 10, top, z, 6.7F, 1.92F, 5, porcelain, true);
            b.box(x + face * 10, top + 1.2F, z, 6.95F, .58F, 5.4F, navy);
            b.box(x + face * 10, top + 1.92F, z, 7.12F, .18F, 5.55F, milk);
        }
    }
    if (use == Use::clinic) {
        float u = x + 10, v = z - 7;
        b.drum({u, top, v}, 3, 1.6F, navy, true);
        b.drum({u, top + 1.6F, v}, 2.7F, 1.25F, milk);
        for (int k = -1; k <= 1; ++k) {
            float length = k ? 6.F : 11.F;
            b.box(u + k, top + 2.8F, v, .24F, length, .24F, iron);
            b.box(u + k, top + 2.8F + length, v, .38F, .72F, .38F, vermilion);
            b.bulb({u + k, top + 3.5F + length, v}, vermilion, .6F, 7, Block::Kind::beacon);
        }
    }
    if (use == Use::shop)
        for (float s : {-1.F, 1.F})
            tank(b, x + 9 * s, top, z - 5, 4, 6.F);
    furnish(b, site);
}
#include "eden_valley.inc"

#include "eden_transit.inc"

#include "eden_districts.inc"
#include "eden_ports.inc"
#include "eden_skyline.inc"
#include "eden_utilities.inc"
} // namespace colony
} // namespace
void Arena::build_eden(bool render) {
    int index = 0;
    auto section = [&](auto build) {
        Block b{render ? &geometry_ : nullptr, render ? &lamps_ : nullptr};
        size_t begin = geometry_.vertices.size();
        b.floorY = -120;
        build(b);
        finish(b, *this, sections_, begin, index++, 0);
    };
    for (int i = -5; i < 5; ++i)
        for (int j = -5; j < 5; ++j)
            section([&](Block &b) { colony::terrain(b, i, j); });
    section(colony::underpass);
    section(colony::district);
    section(colony::landings);
    section(colony::highlands);
    birch::DrawList glassMesh;
    Block windows{render ? &glassMesh : nullptr};
    section([&](Block &b) { colony::streetscape(b, windows); });
    section([&](Block &b) { colony::garden(b, windows); });
    footprints_.push_back({0, 0, 132, 132, Landmark::park});
    for (auto site : eden::buildings) {
        section([&](Block &b) {
            switch (site.use) {
            case eden::Use::garage:
                return colony::motor_pool(b, windows, site);
            case eden::Use::pumps:
                return colony::iceworks(b, windows, site);
            case eden::Use::terminal:
                return colony::spaceport(b, windows, site);
            case eden::Use::power:
                return colony::solar_station(b, windows, site);
            default:
                return colony::building(b, windows, site);
            }
        });
        footprints_.push_back({site.x, site.z, site.w, site.d, Landmark::building});
    }
    size_t begin = geometry_.vertices.size();
    geometry_.vertices.insert(geometry_.vertices.end(), glassMesh.vertices.begin(),
                              glassMesh.vertices.end());
    windows.draw = render ? &geometry_ : nullptr;
    finish(windows, *this, sections_, begin, index++, 0);
    if (!render)
        return;
    for (int i = 0; i < 16; ++i)
        section([&](Block &b) { colony::horizon(b, i); });
}

float Arena::eden_ground(float x, float z) {
    return colony::ground(x, z);
}

} // namespace bittitan
