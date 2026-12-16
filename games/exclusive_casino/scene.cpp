#include "scene.hpp"
#include "birch/chunk_streamer.hpp"
#include "brawl.hpp"
#include <algorithm>
#include <cmath>
#include <random>

namespace casino {
namespace {
using birch::Color;
using birch::DrawList;
constexpr auto light = birch::kEmissiveWorldNormal;
constexpr Vec3 up{0, 1, 0}, front{0, 0, -1}, right{1, 0, 0};
constexpr Color rgb(unsigned hex, float a = 1) {
    return {float(hex >> 16) / 255, float((hex >> 8) & 255) / 255, float(hex & 255) / 255, a};
}
constexpr Color gold = rgb(0xffbb58), honey = rgb(0xffdf88), cream = rgb(0xfff2cc),
                rose = rgb(0xff2469), mint = rgb(0x38fff1), onyx = rgb(0x19142a),
                bronze = rgb(0xa45430), plum = rgb(0x391432), wine = rgb(0xa51742),
                teal = rgb(0x087366), violet = rgb(0x9965ff), ivory = rgb(0xffedd6);
Color tint(Color c, float gain) {
    return {c.r * gain, c.g * gain, c.b * gain, c.a};
}
Color fade(Color c, float alpha) {
    c.a = alpha;
    return c;
}
Vec3 polar(float r, float angle) {
    return {r * std::cos(angle), 0, r * std::sin(angle)};
}
void quad(DrawList &out, Vec3 a, Vec3 b, Vec3 c, Vec3 d, Color color, Vec3 normal = light) {
    for (auto p : {a, b, c, a, c, d})
        out.vertices.push_back({p, normal, color});
}
void gradient(DrawList &out, Vec3 a, Vec3 b, Vec3 c, Vec3 d, Color from, Color to,
              Vec3 normal = light) {
    out.vertices.insert(out.vertices.end(), {{a, normal, from},
                                             {b, normal, from},
                                             {c, normal, to},
                                             {a, normal, from},
                                             {c, normal, to},
                                             {d, normal, to}});
}
// Build each furnishing in its own local frame. Only emissive details and
// animated actors need the unpacked world vertex format after upload.
struct Art {
    DrawList &base, &lit, &alpha;
    Station frame{};
    Vec3 p(Vec3 v) const {
        return frame.local(v);
    }
    Vec3 dir(Vec3 v) const {
        return p(v) - frame.position;
    }
    void box(Vec3 center, Vec3 size, Color color, bool bright = false) {
        auto &out = bright ? lit : base;
        auto start = out.vertices.size();
        out.box(center - size * .5F, size, color);
        for (auto &v : std::span(out.vertices).subspan(start)) {
            v.position = p(v.position);
            v.normal = bright ? light : dir(v.normal);
        }
    }
    void panel(Vec3 center, float w, float h, Color color) {
        const Vec3 x{w * .5F, 0, 0}, y{0, h * .5F, 0};
        quad(lit, p(center - x - y), p(center + x - y), p(center + x + y), p(center - x + y),
             color);
    }
    void text(Vec3 center, const std::string &label, float size, Color color, bool flat = false) {
        DrawList glyphs;
        glyphs.text(-(glyphs.text_width(label, size) - size) * .5F, -3.5F * size, label, size,
                    color);
        const Vec3 vertical = flat ? -front : up;
        for (auto &v : glyphs.vertices)
            lit.vertices.push_back(
                {p(center + right * v.position.x - vertical * v.position.y), light, color});
    }
    void halo(Vec3 center, float w, float h, Color color, bool flat = false) {
        auto edge = [&](float t) {
            return p(center + right * (w * std::cos(t)) + (flat ? front : up) * (h * std::sin(t)));
        };
        for (int i = 0; i < 24; ++i) {
            alpha.vertices.push_back({p(center), light, color});
            for (int j : {i, i + 1})
                alpha.vertices.push_back({edge(j * tau / 24), light, fade(color, 0)});
        }
    }
    void beam(Vec3 a, Vec3 b, float width, Color color, bool flat = false, bool bright = true) {
        const auto h = birch::normalized(cross(b - a, flat ? up : front)) * (width * .5F);
        quad(bright ? lit : base, p(a - h), p(a + h), p(b + h), p(b - h), color,
             bright ? light : dir(flat ? up : front));
    }
    void diamond(Vec3 center, float w, float h, float width, Color color, bool flat = false,
                 bool bright = true) {
        const auto x = right * w, y = (flat ? front : up) * h;
        for (float a : {-1.F, 1.F})
            for (float b : {-1.F, 1.F})
                beam(center + x * a, center + y * b, width, color, flat, bright);
    }
    void drum(Vec3 center, float r, float height, Color color, float depth = 1, bool bright = false,
              int count = 24) {
        auto &out = bright ? lit : base;
        auto pt = [&](int i) {
            auto v = polar(r, i * tau / count);
            v.z *= depth;
            return center + v;
        };
        for (int i = 0; i < count; ++i) {
            const auto a = pt(i), b = pt(i + 1), h = up * (height * .5F);
            const auto n = birch::normalized(a + b - center * 2);
            quad(out, p(a - h), p(a + h), p(b + h), p(b - h), color, bright ? light : dir(n));
            for (float sign : {-1.F, 1.F})
                for (auto v : {center, a, b})
                    out.vertices.push_back({p(v + h * sign), bright ? light : up * sign, color});
        }
    }
    void ring(Vec3 center, float r, float width, Color color, float depth = 1, bool bright = true,
              int count = 56) {
        for (int i = 0; i < count; ++i) {
            auto pt = [&](float radius, int j) {
                auto v = polar(radius, j * tau / count);
                v.z *= depth;
                return p(center + v);
            };
            quad(bright ? lit : base, pt(r, i), pt(r, i + 1), pt(r - width, i + 1),
                 pt(r - width, i), color, bright ? light : up);
        }
    }
};

void skyline(Art a) {
    std::mt19937 rng(77);
    auto pick = [&](unsigned limit) { return rng() % limit; };
    // The windows look out across three actual rows of towers. Parallax
    // separates their rooflines and the distant painted sky as you walk.
    for (int side : {0, -1, 1, 2}) {
        a.frame.angle = side * pi / 2;
        auto sky = [&](float low, float high, Color bottom, Color top) {
            gradient(a.base, a.p({-181, low, 180}), a.p({181, low, 180}), a.p({181, high, 180}),
                     a.p({-181, high, 180}), bottom, top, up);
        };
        sky(-170, -7, rgb(0x101132), rgb(0x9d3e96));
        sky(-7, 15, rgb(0x9d3e96), rgb(0x442482));
        sky(15, 65, rgb(0x442482), rgb(0x0d1039));
        sky(65, 230, rgb(0x0d1039), rgb(0x060921));
        for (int j = 0; j < 460; ++j) {
            const auto x = float(pick(3560)) * .1F - 178, y = float(pick(1200)) * .1F;
            const float s = pick(6) == 0 ? .185F : .088F;
            quad(a.base, a.p({x - s, y, 179}), a.p({x, y + s, 179}), a.p({x + s, y, 179}),
                 a.p({x, y - s, 179}), ivory, up);
        }
        for (int row = 0; row < 3; ++row) {
            const float distance = 125.F - 41 * row;
            const float step = 11.F - row;
            for (float x = -distance + 4; x < distance; x += step + float(pick(4))) {
                const float z = distance + float(pick(80)) * .12F;
                const float w = step - 1 - float(pick(24)) * .1F;
                const float top = float(pick(260)) * .1F - 4 - row * 3;
                const Color wall = std::array{rgb(0x392360), rgb(0x21194c), rgb(0x111232)}[row];
                const Color trim = std::array{rose, mint, violet, gold, rgb(0x35adff)}[pick(5)];
                a.box({x, (top - 40) / 2, z + w * .5F}, {w, top + 40, w}, wall);
                a.box({x, top + .42F, z + w * .48F}, {w * .68F, .85F, w * .66F}, wall);
                if (pick(3) != 0) {
                    a.panel({x, top - .28F, z - .05F}, w, .15F, trim);
                    if (pick(2))
                        a.panel({x - w * .45F, top - 9, z - .06F}, .12F, 17.6F, trim);
                }
                if (pick(3) == 0) {
                    a.box({x, top + 2.4F, z + 2}, {.21F, 4.1F, .21F}, onyx);
                    a.panel({x, top + 4.5F, z + 1.87F}, .32F, .3F, rose);
                }
                const float pitch = w / (4 + pick(4));
                for (float y = top - 1.4F; y > -31; y -= 1.42F) {
                    for (float dx = -w * .5F + pitch * .52F; dx < w * .5F; dx += pitch) {
                        if (pick(10) < 5)
                            continue;
                        Color c = std::array{rgb(0xffc57e), rgb(0xffe7c5), rgb(0x8ccaff),
                                             rgb(0xa69aff), trim}[pick(5)];
                        c = tint(c, (pick(3) == 0 ? .95F : .55F) * (1 - row * .07F));
                        const float l = x + dx - pitch * .32F, r = l + pitch * .64F;
                        quad(a.base, a.p({l, y, z - .03F}), a.p({r, y, z - .03F}),
                             a.p({r, y + .54F, z - .03F}), a.p({l, y + .54F, z - .03F}), c, up);
                        if (row > 0 && pick(3) == 0) {
                            const float sx = x + (x > 0 ? -1 : 1) * (w * .5F + .035F),
                                        sz = z + dx + w * .5F;
                            quad(a.base, a.p({sx, y, sz}), a.p({sx, y, sz + .62F}),
                                 a.p({sx, y + .54F, sz + .62F}), a.p({sx, y + .54F, sz}),
                                 tint(c, .63F), up);
                        }
                    }
                }
            }
        }
    }
    a.frame = {};
    const Vec3 moon{0, 18.45F, 154};
    for (int i = 0; i < 64; ++i) {
        auto point = [&](int j) {
            return moon + Vec3{5.2F * std::cos(tau * j / 64), 5.2F * std::sin(tau * j / 64), 0};
        };
        for (auto v : {moon, point(i), point(i + 1)})
            a.lit.vertices.push_back({v, light, ivory});
    }
    a.halo(moon + front, 17, 17, fade(rgb(0xff99b4), .37F));
    a.halo(moon + front, 31, 31, fade(rgb(0xff99b4), .16F));
    for (float side : {-1.F, 1.F}) {
        a.frame = {{}, {side * 20, 2, 29}, side * .36F};
        a.box({0, -17, 2}, {8, 33, 4}, rgb(0x111232));
        a.panel({0, -1.5F, -.05F}, 7.9F, 2.7F, side < 0 ? rose : mint);
        a.panel({0, -1.5F, -.09F}, 7.78F, 2.58F, onyx);
        a.text({0, -1.08F, -.15F}, side < 0 ? "AIR FOR SALE" : "OWN THE VIEW", .089F,
               side < 0 ? rose : mint);
        a.text({0, -2.04F, -.15F}, side < 0 ? "PREMIUM OXYGEN" : "RENT THE APARTMENT", .056F,
               cream);
        for (int row = 0; row < 16; ++row)
            for (int i = -3; i <= 3; ++i)
                a.panel({i * 1.03F, -4.F - row * 1.25F, -.06F}, .68F, .52F,
                        pick(4) == 0 ? gold : rgb(0x28254e));
    }
}

void marquee(Art a) {
    a.frame.position = {0, 4.33F, 1.05F};
    for (float side : {-1.F, 1.F}) {
        a.box({side * 2.9F, 1.55F, 0}, {.052F, 2.68F, .08F}, gold);
        for (int i = 0; i < 4; ++i) {
            const float w = 1.72F - .27F * i;
            const Vec3 at{side * (3.38F + w * .5F), .43F - i * .24F, .04F};
            a.box(at, {w, .19F, .24F}, bronze);
            a.panel(at + front * .125F, w, .072F, i == 0 ? cream : gold);
        }
    }
    a.box({0, 0, 0}, {6.92F, 1.46F, .36F}, bronze);
    a.box({0, 0, -.15F}, {6.78F, 1.35F, .13F}, onyx);
    for (float sign : {-1.F, 1.F}) {
        a.panel({0, .647F * sign, -.22F}, 6.72F, .023F, honey);
    }
    // Stroked tube lettering with a rose glass jacket and a warm core.
    for (float pass : {.088F, .038F}) {
        auto line = [&](int letter, float x, float y, float ex, float ey) {
            auto pt = [&](float u, float v) {
                return Vec3{(letter - 4) * .707F + (u - .5F) * .51F, (v - .5F) * .78F,
                            pass > .05F ? -.24F : -.247F};
            };
            a.beam(pt(x, y), pt(ex, ey), pass, pass > .05F ? rose : rgb(0xffe6cd));
        };
        for (int i : {0, 8}) {
            line(i, 0, 0, 0, 1);
            line(i, 0, 0, 1, 0);
            line(i, 0, .5F, .76F, .5F);
            line(i, 0, 1, 1, 1);
        }
        line(1, 0, 0, 1, 1);
        line(1, 1, 0, 0, 1);
        for (int i : {2, 5}) {
            line(i, 1, 1, .16F, 1);
            line(i, .16F, 1, 0, .85F);
            line(i, 0, .85F, 0, i == 2 ? .15F : .6F);
            if (i == 2)
                line(i, 0, .15F, .16F, 0);
            line(i, i == 2 ? .16F : 0, 0, i == 2 ? 1.F : .84F, 0);
        }
        line(3, 0, 1, 0, 0);
        line(3, 0, 0, 1, 0);
        line(4, 0, 1, 0, .15F);
        line(4, 0, .15F, .2F, 0);
        line(4, .2F, 0, .8F, 0);
        line(4, .8F, 0, 1, .15F);
        line(4, 1, .15F, 1, 1);
        line(5, 0, .6F, 1, .4F);
        line(5, 1, .4F, 1, .15F);
        line(5, 1, .15F, .84F, 0);
        line(6, .5F, 1, .5F, 0);
        line(6, .1F, 0, .9F, 0);
        line(6, .1F, 1, .9F, 1);
        line(7, 0, 1, .5F, 0);
        line(7, .5F, 0, 1, 1);
    }
    a.box({0, -.98F, -.04F}, {3.95F, .57F, .26F}, onyx);
    a.text({0, -.96F, -.18F}, "C A S I N O", .045F, honey);
    for (float side : {-1.F, 1.F}) {
        a.diamond({side * 1.69F, -.97F, -.19F}, .105F, .16F, .035F, rose);
        a.panel({side * 2.3F, -.95F, -.05F}, .7F, .024F, honey);
        a.panel({side * 2.18F, -1.08F, -.05F}, .47F, .024F, rose);
    }
    for (int i = -4; i <= 4; ++i) {
        float h = 1.48F - .23F * std::abs(i);
        a.box({i * .275F, .66F + h * .5F, 0}, {.235F, h, .16F}, bronze);
        a.panel({i * .275F, .66F + h * .5F, -.09F}, .04F, h, honey);
    }
    Vec3 gem{0, 1.26F, -.27F};
    for (float side : {-1.F, 1.F}) {
        for (auto v :
             {gem + Vec3{0, -.53F, 0}, gem + Vec3{side * .69F, .15F, 0}, gem + Vec3{0, .49F, 0}})
            a.lit.vertices.push_back({a.p(v), light, side < 0 ? rgb(0x16ada9) : rgb(0x0a536a)});
        a.beam(gem + Vec3{0, -.53F, -.01F}, gem + Vec3{side * .28F, .32F, -.01F}, .028F, mint);
    }
    a.diamond(gem + front * .02F, .69F, .51F, .053F, mint);
    a.halo(gem + front * .04F, 1.3F, 1, fade(mint, .34F));
    a.halo({0, 0, -.3F}, 5.6F, 1.5F, fade(rose, .25F));
    a.frame.angle = pi;
    a.panel({0, 0, -.2F}, 6.78F, 1.32F, onyx);
    a.text({0, .07F, -.22F}, "LEAVING SO SOON?", .061F, cream);
    a.text({0, -.95F, -.16F}, "YOUR CHIPS STAY", .035F, rose);
    for (float y : {-.56F, .56F})
        a.panel({0, y, -.218F}, 6.58F, .023F, honey);
}

void chandelier(Art a, Vec3 origin, float radius) {
    a.frame.position = origin;
    a.drum({0, .65F, 0}, .07F, 1.48F, gold);
    for (int tier = 0; tier < 3; ++tier) {
        const float r = radius * (1 - tier * .27F), y = -.35F * tier;
        const int n = 32 - tier * 7;
        a.drum({0, y, 0}, r, .1F, gold);
        a.drum({0, y - .06F, 0}, r + .01F, .035F, cream, 1, true);
        for (int i = 0; i < n; ++i) {
            const float h = .38F + (i % 3) * .12F;
            auto pos = polar(r - .02F, tau * i / n) + up * (y - h * .5F);
            a.box(pos, {.063F, h, .063F}, i % 2 ? cream : honey, true);
            a.box(pos - up * h * .5F, {.104F, .11F, .104F}, gold);
        }
    }
    a.halo({0, -.45F, -radius}, radius * 2, 1.45F, fade(gold, .28F));
}
void pillar(Art a, Vec3 pos) {
    a.frame.position = pos;
    a.box({0, 3.55F, 0}, {.67F, 7.1F, .67F}, onyx);
    for (float s : {-1.F, 1.F}) {
        for (float t : {-1.F, 1.F})
            a.box({s * .32F, 3.6F, t * .32F}, {.082F, 6.8F, .082F}, gold);
        a.box({0, 3.6F, s * .341F}, {.039F, 6.4F, .02F}, honey, true);
        a.box({s * .341F, 3.6F, 0}, {.02F, 6.4F, .039F}, honey, true);
    }
    for (int i = 0; i < 4; ++i) {
        float w = 1.08F - i * .095F;
        for (float y : {.08F + i * .14F, 7.03F - i * .14F})
            a.box({0, y, 0}, {w, .125F, w}, i % 2 ? gold : bronze);
    }
}
void shell(Art a) {
    a.box({0, -.12F, 1}, {24, .24F, 22}, rgb(0x281631));
    for (int i = -12; i < 12; ++i)
        for (int j = -10; j < 12; ++j) {
            const Vec3 at{i + .5F, .003F, j + .5F};
            a.diamond(at, .47F, .47F, .018F, rgb(0x673054), true, false);
            a.diamond(at, .37F, .37F, .024F, rgb(0x482244), true, false);
            a.diamond(at, .1F, .15F, .032F, bronze, true, false);
        }
    a.box({0, .005F, 1}, {3.5F, .01F, 22}, rgb(0x741132));
    for (float side : {-1.F, 1.F}) {
        for (float x : {1.34F, 1.45F, 1.69F})
            a.box({side * x, .012F, 1}, {x == 1.45F ? .078F : .023F, .003F, 22}, gold);
        for (int j = -19; j < 24; ++j)
            a.diamond({side * 1.57F, .016F, .5F * j}, .07F, .17F, .022F, gold, true, false);
        for (float z : {-7.F, -2.F, 8.F})
            pillar(a, {side * 11.6F, 0, z});
        for (float x : {4.F, 8.F})
            pillar(a, {side * x, 0, 11.75F});
        for (int i = 0; i < 5; ++i) {
            float x = side * (7.4F + i * 1.04F);
            a.box({x, 3.25F, -9.95F}, {1, 6.7F, .27F}, i % 2 ? plum : onyx);
            a.diamond({x, 3.43F, -9.8F}, .46F, 2.24F, .04F, gold);
        }
    }
    for (int j = -5; j <= 5; ++j) {
        const Vec3 at{0, .017F, 1 + 2.F * j};
        a.diamond(at, 1.23F, .99F, .031F, rgb(0xbe674d), true, false);
        a.diamond(at, .98F, .81F, .029F, bronze, true, false);
        a.diamond(at, .53F, .54F, .085F, rgb(0x9b2440), true, false);
        a.diamond(at, .24F, .38F, .046F, gold, true, false);
        for (float s : {-1.F, 1.F})
            a.diamond(at + right * (s * .78F), .12F, .12F, .036F, gold, true, false);
    }
    for (int side : {0, -1, 1, 2}) {
        Art wall = a;
        wall.frame = {{}, Vec3{0, 0, 1}, side * pi / 2};
        const float z = side == 2 ? 11.F : side == 0 ? 11.98F : 12.F;
        if (side != 0)
            wall.box({0, 3.55F, z}, {24, 7.1F, .22F}, rgb(0x24172c));
        if (side == 1 || side == -1)
            wall.box({-9.94F * side, 3.55F, z - .285F}, {4.3F, 7.1F, .38F}, plum);
        wall.box({0, .2F, z - .2F}, {24, .4F, .42F}, onyx);
        wall.box({0, .4F, z - .28F}, {24, .06F, .38F}, gold);
        wall.box({0, 6.79F, z - .19F}, {24, .77F, .72F}, onyx);
        wall.box({0, 6.38F, z - .28F}, {24, .075F, .63F}, honey, true);
        for (int x = -11; x <= 11; x += 2) {
            wall.box({float(x), 3.47F, z - .13F}, {.065F, 6.4F, .12F}, bronze);
            if (side == 0)
                continue;
            wall.diamond({float(x), 3.7F, z - .23F}, .86F, 2.4F, .043F, gold);
            wall.diamond({float(x), 3.7F, z - .23F}, .69F, 2.05F, .038F, bronze);
        }
        if (!side) {
            wall.box({0, 1, z - .69F}, {24, .076F, .094F}, gold);
            for (int x = -11; x <= 11; x += 2)
                wall.box({float(x), .5F, z - .69F}, {.044F, 1, .045F}, bronze);
            wall.box({0, 5.93F, z - .19F}, {24, .058F, .16F}, gold);
        }
    }
    a.box({0, 7.25F, 1}, {25, .3F, 23}, onyx);
    for (int i = -5; i <= 5; ++i) {
        a.box({i * 2.F, 7, 1}, {.11F, .22F, 22}, bronze);
        a.box({0, 7, i * 2.F + 1}, {24, .22F, .11F}, bronze);
    }
    for (float side : {-1.F, 1.F}) {
        for (float x : {3.9F, 4.12F, 8.5F, 10.85F}) {
            a.box({side * x, 6.79F, 1}, {.17F, .3F, 22}, bronze);
            a.box({side * x, 6.62F, 1}, {.083F, .055F, 22}, x < 4 ? rose : honey, true);
        }
        for (float z : {-4.6F, 3.75F, 9.5F})
            chandelier(a, {side * 5.57F, 5.83F, z}, 1.17F);
    }
    for (float z : {-5.F, 6.F}) {
        a.drum({0, 6.8F, z}, 2.53F, .12F, plum, 1, false, 56);
        for (float r : {2.49F, 2.3F, 1.63F, 1.48F, .32F})
            a.ring({0, 6.72F, z}, r, .043F, r < 2 ? honey : rose);
        for (int j = 0; j < 32; ++j)
            a.beam(Vec3{0, 6.7F, z} + polar(.35F, tau * j / 32),
                   Vec3{0, 6.7F, z} + polar(1.4F, tau * j / 32), .04F, gold, true);
    }
    marquee(a);
}

void stool(Art a, Vec3 at) {
    a.drum(at + up * .055F, .32F, .11F, onyx);
    a.drum(at + up * .113F, .29F, .023F, gold);
    a.drum(at + up * .37F, .085F, .55F, bronze);
    a.ring(at + up * .31F, .245F, .034F, gold);
    a.drum(at + up * .64F, .34F, .095F, gold);
    a.drum(at + up * .75F, .35F, .16F, wine);
    a.drum(at + up * .835F, .32F, .018F, rgb(0xe23661));
    a.halo(at + up * .024F, .56F, .58F, fade(onyx, .8F), true);
}
void cabinet(Art a, int id) {
    const auto trim = std::array{rose, mint, violet}[id % 3];
    a.box({0, 1.18F, .08F}, {1.45F, 2.34F, .82F}, onyx);
    a.box({0, .54F, -.28F}, {1.41F, 1.08F, .69F}, plum);
    a.box({0, 1.02F, -.51F}, {1.48F, .12F, .55F}, gold);
    a.box({0, 1.09F, -.5F}, {1.46F, .08F, .55F}, onyx);
    a.box({0, 2.27F, 0}, {1.54F, .5F, .93F}, bronze);
    a.panel({0, 2.27F, -.47F}, 1.47F, .43F, onyx);
    a.text({0, 2.26F, -.497F}, std::array{"PAYDAY", "RENT", "ALIMONY"}[id % 3], .031F, trim);
    a.box({0, 2.56F, .07F}, {1.13F, .095F, .66F}, gold);
    a.box({0, 2.67F, .07F}, {.79F, .12F, .5F}, trim, true);
    for (float side : {-1.F, 1.F}) {
        a.box({side * .669F, 1.56F, -.347F}, {.074F, .93F, .083F}, trim, true);
        a.box({side * .646F, .53F, -.642F}, {.035F, .82F, .032F}, gold);
        a.panel({side * .72F, 2.27F, -.49F}, .045F, .46F, trim);
        for (int j = 0; j < 10; ++j)
            a.panel({-.63F + j * .14F, 2.27F + .19F * side, -.483F}, .045F, .045F, honey);
    }
    a.panel({0, 1.57F, -.36F}, 1.2F, .78F, trim);
    a.panel({0, 1.57F, -.37F}, 1.16F, .74F, rgb(0x190e29));
    for (int i = -1; i <= 1; ++i) {
        const float x = i * .37F;
        a.panel({x, 1.57F, -.386F}, .34F, .51F, ivory);
        a.text({x, 1.57F, -.393F}, "7", .048F, id % 3 == 1 && i == 0 ? teal : wine);
        for (float s : {-1.F, 1.F})
            a.panel({x, 1.57F + s * .3F, -.392F}, .29F, .028F, gold);
        a.drum({x, 1.15F, -.63F}, .084F, .035F, i == 1 ? rose : i == 0 ? honey : mint, 1, true, 12);
    }
    a.panel({0, .47F, -.637F}, 1.1F, .67F, onyx);
    a.diamond({0, .47F, -.646F}, .42F, .285F, .025F, trim);
    a.diamond({0, .47F, -.648F}, .26F, .19F, .025F, honey);
    a.panel({0, .89F, -.65F}, .55F, .067F, gold);
    a.box({0, .12F, -.634F}, {1.42F, .054F, .04F}, trim, true);
    a.halo({0, 1.59F, -.47F}, 1.09F, 1, fade(trim, .17F));
    a.halo({0, .025F, -.77F}, 1.25F, 1.22F, fade(trim, .33F), true);
    stool(a, {0, 0, -1.1F});
    a.frame.angle += pi;
    a.panel({0, 2.26F, -.503F}, 1.43F, .47F, onyx);
    a.text({0, 2.26F, -.508F}, std::array{"CASH", "OUT", "NEVER"}[id % 3], .029F, trim);
    for (float side : {-1.F, 1.F})
        a.panel({side * .66F, 1.05F, -.503F}, .034F, 1.85F, trim);
    for (int i = 0; i < 3; ++i)
        a.diamond({0, 1.19F, -.51F}, .57F - i * .146F, .67F - i * .145F, .029F,
                  i == 1 ? honey : trim);
    for (int i = 0; i < 4; ++i)
        a.panel({0, .16F + i * .064F, -.51F}, .76F, .026F, bronze);
}
void roulette(Art a) {
    const Vec3 c{-.73F, 1.13F, 0};
    a.drum(c, .63F, .16F, bronze, 1, false, 48);
    a.ring(c + up * .083F, .62F, .028F, honey);
    for (int j = 0; j < 37; ++j) {
        const auto p = c + up * .085F;
        const float t = tau * j / 37;
        quad(a.base, a.p(p + polar(.59F, t)), a.p(p + polar(.59F, t + tau / 37)),
             a.p(p + polar(.28F, t + tau / 37)), a.p(p + polar(.28F, t)),
             j == 0  ? teal
             : j % 2 ? wine
                     : onyx,
             up);
        a.beam(p + polar(.29F, t) + up * .004F, p + polar(.58F, t) + up * .004F, .009F, honey,
               true);
    }
    a.drum(c + up * .104F, .29F, .045F, gold);
    a.drum(c + up * .18F, .051F, .18F, bronze);
    for (float y : {.26F, .28F})
        a.box(c + up * y, y < .27F ? Vec3{.39F, .04F, .04F} : Vec3{.04F, .04F, .39F}, gold);
    a.box(c + Vec3{.42F, .129F, -.215F}, {.066F, .065F, .066F}, cream, true);
    for (int i = 0; i < 12; ++i)
        for (int j = -1; j <= 1; ++j) {
            const int number = 3 * i + 2 + j;
            const int pocket =
                static_cast<int>(std::find(wheel.begin(), wheel.end(), number) - wheel.begin());
            const Vec3 at{.07F + i * .112F, 1.061F, j * .245F};
            a.box(at, {.098F, .012F, .224F}, pocket_color(pocket) == 0 ? wine : onyx);
            a.text(at + up * .008F, std::to_string(number), .0076F, cream, true);
        }
    a.text({.69F, 1.066F, -.493F}, "RED    /    BLACK", .011F, honey, true);
}
void craps_felt(Art a) {
    for (float s : {-1.F, 1.F}) {
        a.box({s * 1.59F, 1.16F, 0}, {.13F, .24F, 1.12F}, wine);
        a.box({s * 1.59F, 1.29F, 0}, {.14F, .03F, 1.13F}, gold);
        a.box({s * .93F, 1.117F, -.02F}, {.25F, .11F, .21F}, onyx);
        a.text({s * .93F, 1.175F, -.02F}, s < 0 ? "OFF" : "ON", .012F, honey, true);
        const Vec3 die{s * .22F, 1.155F, -.055F + s * .051F};
        a.box(die, {.19F, .19F, .19F}, rose);
        for (float i : {-1.F, 1.F})
            for (float j : {-1.F, 1.F}) {
                if (s > 0 || i == j)
                    a.box(die + Vec3{i * .055F, .096F, j * .055F}, {.026F, .006F, .026F}, cream,
                          true);
                if (s > 0 || i == j)
                    a.box(die + Vec3{i * .055F, j * .055F, -.096F}, {.026F, .026F, .006F}, cream,
                          true);
            }
        a.box(die + up * .097F, {.026F, .006F, .026F}, cream, true);
    }
    for (int i = 0; i < 6; ++i) {
        const Vec3 at{(i - 2.5F) * .345F, 1.061F, .324F};
        a.box(at, {.33F, .008F, .231F}, i % 2 ? onyx : wine);
        a.text(at + up * .007F, std::array{"4", "5", "6", "8", "9", "10"}[i], .021F, cream, true);
    }
    for (float z : {-.33F, -.55F, -.78F})
        a.beam({-.95F, 1.063F, z}, {.95F, 1.063F, z}, .011F, honey, true);
    a.text({0, 1.065F, -.437F}, "DON'T PASS", .016F, cream, true);
    a.text({0, 1.065F, -.66F}, "PASS LINE", .018F, honey, true);
}
void table(Art a) {
    bool cards = a.frame.kind == Place::blackjack;
    bool craps = a.frame.kind == Place::craps;
    a.halo({0, .023F, 0}, 2.66F, 1.7F, fade(onyx, .87F), true);
    a.drum({0, .16F, 0}, 1.42F, .23F, onyx, .51F);
    a.drum({0, .3F, 0}, 1.37F, .07F, gold, .52F);
    a.drum({0, .57F, 0}, 1.29F, .5F, plum, .52F);
    a.drum({0, .8F, 0}, 1.43F, .051F, rose, .52F, true);
    a.drum({0, .92F, 0}, 1.96F, .21F, bronze, .57F, false, 48);
    a.drum({0, .97F, 0}, 1.975F, .14F, onyx, .57F, false, 48);
    a.drum({0, 1.035F, 0}, 1.8F, .042F, teal, .55F, false, 48);
    a.ring({0, 1.043F, 0}, 1.86F, .024F, honey, .56F);
    a.ring({0, 1.06F, 0}, 1.68F, .012F, honey, .53F);
    if (cards) {
        for (int i = -2; i <= 2; ++i) {
            Vec3 c{i * .59F, 1.062F, -.59F + .072F * i * i};
            a.ring(c, .15F, .012F, honey);
            a.text(c + up * .002F, "BET", .008F, honey, true);
            for (int k : {0, 1}) {
                auto at = c + Vec3{.067F * k, .009F + .014F * k, .27F + .06F * k};
                a.box(at, {.157F, .012F, .226F}, ivory);
                a.text(at + up * .008F, k ? "K" : "A", .014F, k ? wine : onyx, true);
                a.diamond(at + Vec3{.05F, .008F, .076F}, .012F, .02F, .009F, k ? wine : onyx, true);
            }
        }
        a.box({1.12F, 1.12F, .35F}, {.22F, .118F, .29F}, cream);
        a.box({1.12F, 1.18F, .35F}, {.2F, .01F, .27F}, wine);
    } else if (craps)
        craps_felt(a);
    else
        roulette(a);
    for (int i = 0; i < 7; ++i) {
        const float x = (i - 3) * .133F;
        for (int j = 0; j < 3 + i % 4; ++j) {
            const Vec3 c{x, 1.074F + .034F * j, .57F};
            a.drum(c, .061F, .032F, std::array{wine, onyx, gold, mint}[i % 4], 1, false, 12);
            a.drum(c + up * .012F, .062F, .006F, ivory, 1, false, 12);
        }
    }
    for (float s : {-1.F, 1.F}) {
        stool(a, {s * stoolOffset, 0, -stoolDepth});
        a.box({s * 1.42F, 1.77F, .77F}, {.037F, 1.9F, .05F}, gold);
    }
    a.box({0, 2.51F, .76F}, {3.2F, .58F, .15F}, gold);
    a.panel({0, 2.51F, .67F}, 3.13F, .5F, onyx);
    const auto accent = craps ? honey : cards ? mint : rose;
    a.text({0, 2.51F, .653F}, craps ? "CRAPS" : cards ? "BLACKJACK" : "ROULETTE", .045F, accent);
    a.halo({0, 2.51F, .62F}, 2.2F, .58F, fade(accent, .17F));
    a.frame.angle += pi;
    a.panel({0, 2.51F, -.843F}, 3.13F, .5F, onyx);
    a.text({0, 2.51F, -.851F},
           craps   ? "DICEY CREDIT"
           : cards ? "HIT THE ATM"
                   : "ZERO REGRETS",
           .036F, honey);
}
void palm(Art a, Vec3 pos) {
    a.frame.position = pos;
    a.drum({0, .39F, 0}, .51F, .78F, onyx, 1, false, 12);
    for (float y : {.09F, .61F, .75F})
        a.drum({0, y, 0}, .539F, .061F, gold, 1, false, 12);
    for (int i = 0; i < 14; ++i)
        a.drum({.045F * std::sin(i * .31F), .84F + i * .155F, 0}, .151F, .158F,
               i % 2 ? bronze : rgb(0x73432a), 1, false, 8);
    for (int i = 0; i < 15; ++i) {
        const float theta = tau * i / 15, scale = .78F + .24F * (i % 3);
        const auto d = polar(1, theta), across = polar(1, theta + pi / 2);
        for (int j = 0; j < 9; ++j) {
            const float t = j / 8.F;
            const auto at = Vec3{0, 2.94F, 0} + d * (t * scale * 1.42F) +
                            up * (t * (2.22F + .46F * (i % 3)) - 3.F * t * t);
            const float r = (.05F + .176F * std::sin(t * pi)) * scale;
            for (float s : {-1.F, 1.F}) {
                const auto end = at + across * (s * r) + d * .15F - up * .18F;
                quad(a.base, a.p(at), a.p(at + d * .18F), a.p(end + d * .13F), a.p(end),
                     s < 0 ? rgb(0x10a681) : rgb(0x087659), up);
            }
        }
    }
}
void cocktail(Art a, Vec3 pos, Color color) {
    a.drum(pos + up * .016F, .084F, .026F, ivory);
    a.drum(pos + up * .095F, .021F, .19F, ivory);
    for (int i = 0; i < 5; ++i)
        a.drum(pos + up * (.18F + i * .023F), .043F + .018F * i, .024F, i == 4 ? cream : color, 1,
               false, 10);
    a.box(pos + Vec3{.073F, .33F, 0}, {.022F, .17F, .022F}, rose);
}
void lounge(Art a) {
    bool bar = a.frame.kind == Place::bar;
    const auto color = bar ? mint : rose;
    a.box({0, 2, 2.13F}, {6.7F, 4, .31F}, plum);
    a.box({0, 3.63F, 1.86F}, {6.6F, .95F, .31F}, gold);
    a.panel({0, 3.63F, 1.69F}, 6.49F, .84F, onyx);
    a.text({0, 3.66F, 1.655F}, bar ? "LIQUID ASSETS" : "VIP LOUNGE", .073F, color);
    a.halo({0, 3.63F, 1.62F}, 4, 1, fade(color, .25F));
    if (bar) {
        a.box({0, .56F, 0}, {6.36F, 1.12F, 1}, plum);
        for (int i = -8; i <= 8; ++i)
            a.box({i * .36F, .55F, -.52F}, {.045F, 1, .047F}, gold);
        a.box({0, 1.07F, 0}, {6.55F, .13F, 1.15F}, gold);
        a.box({0, 1.17F, 0}, {6.6F, .084F, 1.16F}, onyx);
        a.box({0, 1, -.56F}, {6.51F, .041F, .025F}, color, true);
        for (int i = -3; i <= 3; ++i)
            cocktail(a, {i * .88F, 1.215F, -.24F}, i % 2 ? mint : rose);
        for (float x : {-2.2F, -.75F, .7F, 2.15F})
            stool(a, {x, 0, -1.01F});
        for (int row = 0; row < 4; ++row) {
            const float y = .89F + .54F * row;
            a.box({0, y, 1.85F}, {6.45F, .082F, .44F}, gold);
            a.panel({0, y + .064F, 1.62F}, 6.4F, .03F, mint);
            for (int j = -12; j <= 12; ++j) {
                const float x = j * .25F, h = .205F + .044F * ((j + 12 + row * 3) % 3);
                const auto hue = std::array{teal, rose, violet, gold, mint}[(j + 12 + row) % 5];
                a.box({x, y + .052F + h * .5F, 1.79F}, {.153F, h, .149F}, hue);
                a.box({x, y + .12F + h, 1.79F}, {.073F, .14F, .077F}, hue);
                a.panel({x, y + .17F, 1.71F}, .145F, .075F, ivory);
            }
        }
    } else {
        for (int i = -2; i <= 2; ++i) {
            const float x = i * 1.42F;
            a.drum({x, .06F, 0}, .22F, .12F, gold);
            a.drum({x, .55F, 0}, .053F, 1.02F, gold);
            a.drum({x, 1.08F, 0}, .102F, .17F, honey);
            if (i == 2)
                continue;
            for (int j = 0; j < 18; ++j)
                a.box({x + j * .079F, .99F - .24F * std::sin(j * pi / 18), 0},
                      {.093F, .075F, .093F}, wine);
        }
        a.text({0, 2.62F, 1.93F}, "PLEASE BE SOMEBODY", .043F, honey);
        a.box({0, .48F, 1.31F}, {5.5F, .55F, .92F}, wine);
        a.box({0, 1.04F, 1.7F}, {5.48F, 1.19F, .26F}, wine);
        for (int i = -5; i <= 5; ++i)
            a.diamond({i * .49F, 1.21F, 1.56F}, .23F, .29F, .026F, gold);
    }
}
void credit_desk(Art a) {
    a.box({0, 1.79F, 1.76F}, {3.56F, 3.56F, .16F}, onyx);
    for (float side : {-1.F, 1.F}) {
        a.box({1.63F * side, 1.7F, .69F}, {.105F, 3.4F, .115F}, bronze);
        a.panel({1.63F * side, 1.7F, .625F}, .04F, 3.37F, honey);
        for (int i = 0; i < 4; ++i)
            a.box({side * (1.56F - .146F * i), 1.97F, .68F}, {.04F, 1.79F, .04F}, gold);
    }
    a.box({0, 3.04F, .54F}, {3.64F, 1.12F, .23F}, bronze);
    a.panel({0, 3.04F, .408F}, 3.55F, 1.04F, onyx);
    a.text({0, 3.205F, .386F}, "HOUSE CREDIT", .041F, mint);
    a.text({0, 2.805F, .386F}, "WE HAVE A GUY FOR THAT", .0185F, honey);
    for (int i = -8; i <= 8; ++i)
        a.panel({.199F * i, 2.56F, .38F}, .045F, .045F, rose);
    a.box({0, .525F, 0}, {3.31F, 1.05F, .94F}, plum);
    a.box({0, 1.065F, 0}, {3.47F, .108F, 1.069F}, onyx);
    a.panel({0, 1.04F, -.545F}, 3.46F, .048F, mint);
    a.panel({0, .17F, -.485F}, 3.31F, .048F, gold);
    for (int i = -7; i <= 7; ++i)
        a.diamond({i * .217F, .595F, -.486F}, .109F, .32F, .018F, bronze);
    a.panel({0, .62F, -.5F}, 2.43F, .49F, onyx);
    a.text({0, .62F, -.518F}, "CASINO GOONS", .028F, honey);
    a.box({-.89F, 1.32F, -.145F}, {.59F, .394F, .14F}, bronze);
    a.panel({-.89F, 1.32F, -.225F}, .55F, .345F, onyx);
    a.text({-.89F, 1.32F, -.24F}, "NO FEE", .011F, rose);
    a.box({0, 1.13F, -.22F}, {.38F, .024F, .51F}, cream);
    for (int i = 0; i < 4; ++i)
        a.box({-.025F, 1.145F, -.13F - i * .05F}, {.23F, .006F, .009F}, onyx);
    a.box({.25F, 1.145F, -.23F}, {.027F, .028F, .225F}, gold);
    for (int i = 0; i < 5; ++i) {
        for (int j = 0; j < 3 + (i * 3) % 7; ++j)
            a.drum({.58F + i * .155F, 1.136F + j * .028F, -.157F}, .073F, .027F,
                   j % 3 == 2 ? cream
                   : i % 2    ? teal
                              : wine,
                   1, false, 12);
    }
}
void lobby(Art a) {
    a.frame = {{}, {0, 0, -9.8F}, pi};
    a.box({0, 1.61F, 0}, {3.53F, 3.22F, .4F}, gold);
    for (float side : {-1.F, 1.F}) {
        a.box({side * .74F, 1.49F, -.192F}, {1.45F, 2.99F, .08F}, bronze);
        for (int i = 0; i < 5; ++i)
            a.panel({side * (.42F + .16F * i), 1.54F, -.249F}, .026F, 2.82F, gold);
        for (int i = 0; i < 7; ++i) {
            float x = side * (5.96F + i * .84F);
            a.box({x, .47F, -.48F}, {.82F, .59F, 1.09F}, wine);
            a.box({x, .99F, -.117F}, {.82F, 1.12F, .34F}, plum);
            a.diamond({x, 1.1F, -.31F}, .32F, .36F, .026F, gold);
        }
        for (float offset : {7.F, 10.F}) {
            Vec3 pos{side * offset, 0, -2.15F};
            a.drum(pos + up * .34F, .13F, .68F, bronze);
            a.drum(pos + up * .69F, .64F, .08F, onyx);
            a.ring(pos + up * .735F, .62F, .026F, gold);
            cocktail(a, pos + up * .74F, rose);
        }
        const Vec3 at{side * 8.42F, 3.13F, -.42F};
        a.box(at, {5.77F, 1.99F, .17F}, gold);
        a.panel(at + front * .1F, 5.68F, 1.89F, onyx);
        a.text(at + front * .11F + up * .27F, side > 0 ? "BORN RICH?" : "FREE VALET", .069F,
               side > 0 ? mint : rose);
        a.text(at + front * .11F - up * .38F,
               side > 0 ? "TAKE THE CREDIT." : "CAR SOLD SEPARATELY.", .036F, honey);
    }
    a.panel({0, 3.59F, -.23F}, 3.47F, .64F, onyx);
    a.text({0, 3.59F, -.26F}, "CASH OUT", .049F, honey);
    a.panel({0, 4.4F, -.23F}, 6.27F, .67F, onyx);
    a.text({0, 4.4F, -.26F}, "EXIT THROUGH THE GIFT SHOP", .038F, rose);
}

// Joint positions are in the guest's local frame. A rectangular segment
// between two joints keeps the shoes, knees and cuffs attached during a turn.
void limb(Art a, Vec3 start, Vec3 end, float width, Color color) {
    const Vec3 axis = birch::normalized(end - start);
    const auto across = birch::normalized(cross(right, axis));
    const auto side = cross(axis, across);
    for (auto normal : {side, -side, across, -across}) {
        const Vec3 edge = cross(normal, axis) * (width * .5F), offset = normal * (width * .5F);
        quad(a.base, a.p(start + offset - edge), a.p(start + offset + edge),
             a.p(end + offset + edge), a.p(end + offset - edge), color, a.dir(normal));
    }
    a.box(end, {width, width, width}, color);
}
void goon(Art a, const Goon &g, unsigned index, float seconds) {
    const Color skin =
        std::array{rgb(0xc9774e), rgb(0xf8b682), rgb(0xa76347), rgb(0x804231)}[index];
    const Color jacket = rgb(0x23233f), lapel = rgb(0x404064);
    const float lean = g.attention * .083F;
    a.frame = {{}, g.position, g.body};
    a.halo({0, .028F, 0}, .54F, .46F, fade(onyx, .83F), true);
    for (float s : {-1.F, 1.F}) {
        a.box({.168F * s, .502F, 0}, {.244F, .918F, .29F}, onyx);
        a.box({.168F * s, .084F, -.075F}, {.277F, .163F, .432F}, rgb(0x110e1b));
    }
    a.frame.position += a.dir({0, .009F * std::sin(seconds * 2.1F + index), -lean * .5F});
    a.box({0, 1.19F, 0}, {.649F, .804F, .409F}, jacket);
    a.box({0, 1.441F, -.212F}, {.232F, .302F, .02F}, ivory);
    a.box({0, 1.42F, -.23F}, {.063F, .35F, .032F}, wine);
    for (float s : {-1.F, 1.F}) {
        a.beam({s * .181F, 1.57F, -.238F}, {s * .04F, 1.19F, -.238F}, .072F, lapel, false, false);
        Vec3 elbow{s * .394F, 1.087F, -.106F};
        Vec3 hand{-s * .19F, 1.229F + s * .067F, -.33F};
        if (s > 0) {
            hand += Vec3{.51F, .46F, .215F} * g.attention;
            elbow += Vec3{.16F, .116F, -.097F} * g.attention;
        }
        limb(a, {s * .332F, 1.494F, 0}, elbow, .194F, jacket);
        const auto cuff = hand + (elbow - hand) * .19F;
        limb(a, elbow, cuff, .158F, lapel);
        limb(a, cuff, hand, .118F, cream);
        a.box(cuff, {.164F, .17F, .164F}, jacket);
        a.box(hand, {.15F, .163F, .16F}, skin);
    }
    a.panel({-.232F, 1.418F, -.219F}, .115F, .063F, gold);
    a.frame.position += a.dir({0, 0, -lean});
    a.frame.angle = g.head;
    a.box({0, 1.79F, 0}, {.449F, .43F, .407F}, skin);
    if (index % 2 == 0)
        a.box({0, 1.984F, .02F}, {.467F, .148F, .45F}, onyx);
    a.box({0, 1.84F, -.216F}, {.494F, .127F, .051F}, rgb(0x100e21));
    for (float s : {-1.F, 1.F})
        a.panel({s * .134F, 1.857F, -.246F}, .138F, .018F, g.attention > .5F ? rose : mint);
    a.box({.23F, 1.747F, 0}, {.062F, .128F, .111F}, onyx);
    a.panel({0, 1.683F, -.209F}, .156F, .026F, plum);
}
void person(Art a, Guest guest, float seconds, const Patron *patron = nullptr,
            const Brawl *fighter = nullptr) {
    const int n = guest.outfit;
    a.frame = {{}, guest.position, guest.angle};
    const float time = seconds * 1.7F + guest.position.x;
    const Color skin = std::array{rgb(0xdc986b), rgb(0x9d624b), rgb(0xbb7951),
                                  rgb(0xffb589), rgb(0x825043), rgb(0xffc099)}[n];
    bool lana = guest.position == Brawl::date;
    const Color suit = lana      ? rose
                       : fighter ? rgb(0x215bb5)
                       : patron  ? std::array{violet, teal,          rose,         rgb(0x3665bf),
                                             wine,   rgb(0xed9936), rgb(0x2f9b92)}[patron->id.index]
                                 : std::array{onyx, wine, onyx, violet, teal, rose}[n];
    const Color hair = n == 3 || n == 5 ? gold : rgb(0x281624);
    const float sitting = patron ? patron->seated : 0;
    const float stride = fighter && fighter->walking   ? std::sin(fighter->stride)
                         : patron && patron->speed > 0 ? std::sin(patron->stride)
                                                       : 0;
    const float bet = patron ? std::sin(pi * patron->reach / 64.F) : 0;
    const float react = patron ? std::sin(pi * patron->reaction / 145.F) : 0;
    const float cheer = patron && patron->game.net > 0 ? react : 0;
    const float slump = fighter && fighter->outcome == Brawl::End::won && fighter->timer ? .95F
                        : patron && patron->game.net < 0                                 ? react
                                                                                         : 0;
    const float height = .035F * std::abs(stride) + .09F * sitting + .04F * cheer;
    for (float side : {-1.F, 1.F}) {
        const float swing = side * stride;
        const float lift = patron && patron->speed > 0
                               ? .119F * std::max(0.F, side * std::cos(patron->stride))
                               : 0;
        const Vec3 hip{side * .12F, .83F + height, 0};
        const Vec3 knee{side * .14F, .48F + .45F * sitting + lift, -.43F * sitting - .15F * swing};
        const Vec3 ankle{side * .14F, .142F + .34F * sitting + lift,
                         -.35F * sitting - .284F * swing};
        limb(a, hip, knee, .19F, onyx);
        limb(a, knee, ankle, .167F, onyx);
        a.box(ankle + Vec3{0, -.067F, -.055F}, {.21F, .145F, .332F}, rgb(0x110f20));
    }
    a.frame.position +=
        a.dir({0, height - .07F * slump, -.085F * sitting - .068F * bet - .095F * slump});
    if (fighter && fighter->hit)
        a.frame.position += a.dir({0, 0, .13F * std::sin(pi * fighter->hit / 31.F)});
    a.box({0, 1.098F, 0}, {.5F, .62F, .324F}, suit);
    a.box({0, 1.207F, -.165F}, {.184F, .39F, .03F}, ivory);
    a.box({0, 1.32F, -.19F}, {.169F, .079F, .046F}, n == 0 ? wine : onyx);
    for (int i = 0; i < 3; ++i)
        a.box({0, 1.22F - .081F * i, -.19F}, {.027F, .027F, .025F}, gold);
    a.box({-.16F, 1.23F, -.17F}, {.087F, .054F, .034F}, gold);
    if (lana) {
        a.box({0, .795F, 0}, {.56F, .39F, .39F}, rose);
        a.box({0, .979F, 0}, {.524F, .041F, .39F}, gold);
        a.box({0, 1.25F, -.18F}, {.22F, .29F, .044F}, rose);
        a.box({0, 1.316F, -.206F}, {.055F, .055F, .028F}, honey);
    }
    for (float side : {-1.F, 1.F}) {
        if (fighter && fighter->active()) {
            const auto &f = *fighter;
            float load = f.state == Brawl::State::windup ? 1.F - f.timer / 69.F : 0;
            float punch = f.state == Brawl::State::recover && f.timer > 85
                              ? std::sin(pi * (120 - f.timer) / 35.F)
                              : 0;
            if (side < 0)
                load = punch = 0;
            Vec3 elbow{side * (.38F + .11F * load), 1.12F + .18F * punch,
                       .16F * load - .18F - .21F * punch};
            Vec3 hand{side * (.24F + .19F * load - .16F * punch), 1.385F + .08F * load,
                      -.44F + .28F * load - .42F * punch};
            limb(a, {side * .3F, 1.31F, 0}, elbow, .185F, suit);
            limb(a, elbow, hand, .15F, suit);
            a.box(hand, {.19F, .19F, .18F}, skin);
            continue;
        }
        if (patron) {
            const float reach = side < 0 ? bet : 0;
            const Vec3 shoulder{side * .308F, 1.314F, 0};
            const Vec3 elbow{side * (.34F + .13F * cheer), 1.023F + .515F * cheer + .088F * sitting,
                             .112F * side * stride - .174F * sitting};
            const Vec3 hand{side * (.334F + .18F * cheer - .113F * reach),
                            .784F + .302F * sitting + .062F * reach + .756F * cheer,
                            .24F * side * stride - .42F * sitting - .18F * reach + .26F * cheer};
            a.box(shoulder, {.16F, .16F, .18F}, suit);
            limb(a, shoulder, elbow, .149F, suit);
            limb(a, elbow, hand, .122F, suit);
            a.box(hand, {.15F, .16F, .15F}, skin);
            if (reach > .3F)
                a.box(hand - up * .086F, {.099F, .032F, .099F}, gold);
            continue;
        }
        const bool hold = n != 2 && side > 0;
        const float lift = hold ? .18F + .064F * std::sin(time) : 0;
        a.box({side * .323F, 1.18F, 0}, {.151F, .418F, .237F}, n < 2 ? ivory : suit);
        a.box({side * .323F, .935F + lift, -lift}, {.155F, .205F, .206F + lift},
              n < 2 ? ivory : suit);
        a.box({side * .323F, .815F + lift * 1.42F, -lift * 2}, {.149F, .166F, .169F}, skin);
        if (hold && n > 2)
            cocktail(a, {side * .323F, .86F + lift * 1.42F, -lift * 2}, n == 4 ? mint : rose);
    }
    a.frame.position += up * (.013F * std::sin(time));
    a.frame.angle += .16F * std::sin(time * .67F);
    a.box({0, 1.603F, 0}, {.392F, .444F, .365F}, skin);
    a.box({0, 1.832F, .02F}, {.433F, .126F, .43F}, hair);
    a.box({0, 1.673F, .167F}, {.429F, .334F, .129F}, hair);
    a.box({-.139F, 1.757F, -.174F}, {.151F, .13F, .071F}, hair);
    for (float s : {-1.F, 1.F}) {
        if (n == 2 || n == 4) {
            a.box({.103F * s, 1.636F, -.196F}, {.181F, .11F, .058F}, onyx);
            a.panel({.103F * s, 1.666F, -.228F}, .108F, .018F, mint);
        } else {
            a.box({.087F * s, 1.622F, -.187F}, {.073F, .053F, .025F}, ivory);
            a.box({.078F * s, 1.625F, -.205F}, {.036F, .052F, .02F}, onyx);
        }
        if (n == 1 || n == 5)
            a.box({.207F * s, 1.566F, .04F}, {.083F, .406F, .324F}, hair);
        if (lana)
            a.box({.225F * s, 1.507F, -.14F}, {.05F, .124F, .055F}, honey);
    }
    a.box({0, 1.492F, -.186F}, {.122F, .025F, .016F}, wine);
    if (n == 0 || n == 3)
        a.box({0, 1.528F, -.201F}, {.203F, .054F, .038F}, hair);
    if (n == 4) {
        a.box({0, 1.898F, 0}, {.61F, .054F, .565F}, ivory);
        a.box({0, 1.99F, 0}, {.406F, .178F, .368F}, ivory);
        a.box({0, 1.961F, 0}, {.418F, .06F, .387F}, wine);
    }
}
void fists(Art a, const birch::CameraView &view, const Brawl &f, float seconds) {
    const auto start = a.base.vertices.size();
    for (float s : {-1.F, 1.F}) {
        const float swing =
            (s < 0) == f.left && f.swing > 20 ? std::sin(pi * (60 - f.swing) / 40.F) : 0.F;
        Vec3 hand{s * (.254F - .163F * swing),
                  -.193F + .014F * std::sin(seconds * 4 + s) + .151F * swing, .54F + .38F * swing};
        const auto skin = rgb(0xe2976a);
        limb(a, {s * .32F, -.414F, .31F}, hand, .122F, onyx);
        a.box(hand + Vec3{.017F * s, -.073F, -.04F}, {.152F, .048F, .15F},
              f.power > 1 && swing > .1F ? mint : gold);
        a.box(hand, {.151F, .144F, .144F}, skin);
        for (int i = 0; i < 4; ++i)
            a.box(hand + Vec3{(i - 1.5F) * .037F, .064F, .019F}, {.033F, .04F, .089F}, skin);
        a.box(hand + Vec3{-.076F * s, -.01F, -.02F}, {.044F, .075F, .111F}, skin);
    }
    const auto z = normalized(view.target - view.eye), x = normalized(cross(up, z)),
               y = cross(z, x);
    auto transform = [&](Vec3 p) { return x * p.x + y * p.y + z * p.z; };
    for (auto &v : std::span(a.base.vertices).subspan(start)) {
        v.position = view.eye + transform(v.position);
        v.normal = transform(v.normal);
    }
}
void player_at_table(Art a, const Patron &p, Vec3 at, float seconds) {
    person(a, {at, p.angle, p.outfit}, seconds, &p);
    a.halo(at + up * .029F, .45F, .39F, fade(onyx, .78F), true);
    if (p.activity != Activity::playing)
        return;
    const auto &g = p.game;
    // Each side seat has a separate stack and a betting spot on the felt.
    const float center = g.place == Place::blackjack  ? tables[0].position.x
                         : g.place == Place::roulette ? tables[1].position.x
                                                      : tables[2].position.x;
    const float side = at.x < center ? -1.F : 1.F;
    a.frame = {{}, at, 0};
    const int chips = std::clamp(static_cast<int>(g.chips / 40), 0, 8);
    for (int j = 0; j < chips; ++j) {
        const Vec3 pos{-.21F * side, 1.08F + .034F * j, .756F};
        a.drum(pos, .058F, .032F, j % 2 ? cream : rose, 1, false, 10);
    }
    if (g.phase != Phase::ready && g.phase != Phase::result) {
        const Color chip = g.place == Place::roulette && g.choice == 1 ? onyx : gold;
        a.drum({-.34F * side, 1.091F, .664F}, .068F, .038F, chip, 1, false, 12);
    }
    if (g.place == Place::blackjack) {
        for (std::size_t i = 0; i < g.player.size(); ++i) {
            Vec3 pos{-.45F * side, 1.11F + .014F * i, .85F + .048F * i};
            a.box(pos, {.16F, .012F, .208F}, cream);
            const int rank = g.player[i] % 13;
            constexpr std::array faces{"A", "2", "3",  "4", "5", "6", "7",
                                       "8", "9", "10", "J", "Q", "K"};
            a.text(pos + up * .008F, faces[rank], .008F, g.player[i] < 26 ? wine : onyx, true);
        }
    }
}
} // namespace
Scene::Scene(birch::Renderer &renderer, const Floor &floor) {
    DrawList mesh;
    Art art{mesh, neon, glow};
    skyline(art);
    shell(art);
    lobby(art);
    for (auto p : palms)
        palm(art, p);
    int index = 0;
    for (auto station : floor.stations) {
        Art a{mesh, neon, glow, station};
        switch (station.kind) {
        case Place::slots:
            cabinet(a, index++);
            break;
        case Place::credit:
            credit_desk(a);
            break;
        case Place::blackjack:
        case Place::craps:
        case Place::roulette:
            table(a);
            break;
        case Place::club:
        case Place::bar:
            lounge(a);
            break;
        default:
            break;
        }
    }
    for (auto guest : guests)
        art.halo(guest.position + up * .026F, .55F, .52F, fade(onyx, .87F), true);
    renderer.begin_terrain_column({0, 0}, mesh.vertices.size());
    renderer.upload_terrain_section({0, 0}, mesh.vertices, {}, 235);
    renderer.publish_terrain_column({0, 0});
}
void Scene::draw(birch::Renderer &renderer, const birch::CameraView &view, const DrawList &ui,
                 float seconds, bool vip, const Patrons &patrons, const Brawl &fight,
                 const CasinoGoons &goons) {
    const auto count = neon.vertices.size();
    const auto glowCount = glow.vertices.size();
    Art a{neon, neon, glow};
    for (auto guest : guests)
        person(a, guest, seconds);
    for (unsigned i = 0; i < goons.guards.size(); ++i)
        goon(a, goons.guards[i], i, seconds);
    for (Vec3 spot : {Brawl::date, fight.at})
        a.halo(spot + up * .027F, .47F, .39F, fade(onyx, .8F), true);
    person(a, {Brawl::date, -.32F, 1}, seconds);
    person(a, {fight.at, fight.angle, 3}, seconds, nullptr, &fight);
    if (fight.active())
        fists(a, view, fight, seconds);
    for (const auto &p : patrons.people())
        player_at_table(a, p, patrons.position(p), seconds);
    if (vip) {
        a.frame = {{}, {-8.78F, 0, 3.9F}, -pi / 2};
        a.text({0, 1.68F, 0}, "VERY IMPORTANT PAYER", .035F, honey);
    }
    a.frame = {};
    for (int j = 0; j < 33; ++j) {
        float t = seconds * 1.78F + j * .38F;
        for (float sign : {-1.F, 1.F}) {
            const auto color = std::sin(t * sign) > .51F ? honey : bronze;
            a.panel({(j - 16) * .202F, 4.33F + .553F * sign, .825F}, .044F, .044F, color);
        }
    }
    for (int i = 0; i < 3; ++i) {
        const float x = std::fmod(seconds * (1.2F + i * .6F) + 40 * i, 110.F) - 55.F;
        const Vec3 at{x, 8.F + 3.F * i, 35.F + i * 2.F};
        a.panel(at, .6F, .06F, cream);
        if (std::fmod(seconds + i * .36F, 1.F) < .26F)
            a.panel(at + right * .34F, .11F, .12F, rose);
    }
    renderer.draw(view, neon, ui, glow.vertices);
    neon.vertices.resize(count);
    glow.vertices.resize(glowCount);
}
birch::CameraView camera(Vec3 eye, Vec3 aim) {
    birch::CameraView view{eye, eye + aim, 64.F, 410.F, 0.F};
    view.atmosphere.sun = {0, 1, 0, 1};
    view.atmosphere.ambient = {1, 1, 1, 1};
    birch::LightingVolume room;
    room.bounds = {{-13, -1, -11}, {13, 8, 13}};
    room.ambient = .45F;
    room.lights = {{{{-4, 2.8F, -4}, 6.2F, {2, .21F, .65F}},
                    {{4, 2.8F, -4}, 6.2F, {.5F, .62F, 2}},
                    {{-3.4F, 3.4F, 2.2F}, 6.4F, {1.56F, 1.15F, .85F}},
                    {{3.4F, 3.4F, 2.2F}, 6.4F, {1.56F, 1.15F, .85F}},
                    {{0, 3, -8}, 5.5F, {1.41F, .61F, .33F}},
                    {{0, 3, 10}, 8, {.38F, .53F, 1.5F}},
                    {{-8.1F, 3.3F, 3}, 6.5F, {1.95F, .24F, .75F}},
                    {{8.1F, 3.3F, 3}, 6.5F, {.22F, 1.49F, 1.44F}}}};
    view.lighting = room;
    return view;
}
} // namespace casino
