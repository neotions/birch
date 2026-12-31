#include "city_props.hpp"

namespace bittitan {
using namespace map_geometry;
namespace {
constexpr float block = Arena::spacing, half = block * .5F;
constexpr float artExtent = city_layout::extent / city_layout::scale;

// Transform solid and visible geometry together before computing section
// bounds. Include the inverse-transpose correction for sloped surfaces.
void scale_downtown(Block &b, size_t begin, size_t lampBegin) {
    constexpr float k = city_layout::scale;
    const auto project = [](Vec3 &p) {
        p.x *= city_layout::scale;
        p.z *= city_layout::scale;
    };
    for (auto &p : b.shape.collisionVertices)
        project(p);
    if (!b.draw)
        return;
    for (size_t i = begin; i < b.draw->vertices.size(); ++i) {
        auto &v = b.draw->vertices[i];
        project(v.position);
        if (v.normal.y != 0 && (v.normal.x != 0 || v.normal.z != 0)) {
            v.normal.y *= k;
            v.normal = normalized(v.normal);
        }
    }
    for (size_t i = lampBegin; i < b.lights->size(); ++i) {
        auto &lamp = (*b.lights)[i];
        project(lamp.center);
        if (lengthSquared(lamp.normal) > 0)
            lamp.width *= k;
    }
}

constexpr float row_grade(int iz) noexcept {
    switch (iz) {
    case -2:
        return 16.F;
    case -1:
        return 8.F;
    case 0:
        return 4.F;
    case 1:
        return 0.F;
    default:
        return iz < -2 ? 16.F : -6.F;
    }
}

#include "downtown_detail.inc"
#include "headquarters.inc"

// Deepest visual board on an exterior facade (beacon lettering, planters, market
// awnings and transit galleries reach 0.80 m). The 0.40 m pilot body and its eye
// stay outside every board when the collision face sits at this depth.
constexpr float facadeSkin = .82F;
// Interior linings and door jambs reach 0.39 m into a CQC room.
constexpr float liningSkin = .40F;
// Octagon ribs, sills and tier caps reach 0.59 m from each flat panel.
constexpr float rotundaSkin = .62F;
// Crown and roof-block trim reaches 0.42 m.
constexpr float crownSkin = .45F;

// Flush exterior collision planes keep wall-runs and upward grapple lines free of
// protruding ledges, while all mullions, shop glazing and signs remain visual-only.
void flush_tower(Block &b, float x, float z, float y, float w, float d, int floors, unsigned seed,
                 bool beacon) {
    constexpr std::array accents{ice, amber, mint, Color{.27F, .58F, 1.F}, vermilion};
    constexpr std::array walls{porcelain, Color{.36F, .48F, .55F}, Color{.67F, .76F, .8F},
                               Color{.79F, .59F, .39F}, chalk};
    const Color frame = beacon ? foam : walls[seed % walls.size()];
    const Color accent = beacon ? amber : accents[(seed / 11) % accents.size()];
    const float street = 5.2F;
    const float height = street + floors * 3.6F;
    const float roof = y + height;
    b.box(x, y, z, w, height, d, floors >= 12 ? iron : frame);
    b.hull(x, y, z, w + 2 * facadeSkin, height, d + 2 * facadeSkin);

    int side = 0;
    for (auto normal : {east, -east, north, -north}) {
        const float span = normal.x ? d : w, depth = normal.x ? w : d;
        Facade face{b, Vec3{x, y, z} + normal * (depth * .5F), normal, span};
        const int bays = std::max(2, int(span / 6.2F));
        const float stride = (span - 1.2F) / bays;
        for (int i = 0; i < bays; ++i) {
            const float bx = (i - (bays - 1) * .5F) * stride;
            face.pane(bx, .28F, stride - .38F, 3.65F, .035F, coal, glass);
            face.pane(bx, .55F, stride - .72F, 3.05F, .062F, tint(glass, .84F),
                      (seed + i) % 2 ? Color{.42F, .66F, .76F} : Color{.86F, .62F, .34F});
            if ((seed + i) % 3 != 0)
                b.glow(face.at(bx, 2.02F, .10F), normal, stride * .72F, 2.0F,
                       (seed + i) % 2 ? Color{.38F, .73F, 1.F} : Color{1.F, .61F, .29F},
                       Block::Kind::window);
        }
        wallrun_strip(b, face.at(0, 4.35F, 0.F), normal, span - 1.4F, accent);
        constexpr std::array names{"PORT", "BOLT", "CAFE", "CITY", "APEX", "GRID", "NOVA", "LINE"};
        lettering(b, face.at(0, 4.68F, .05F), normal,
                  beacon ? "CINDER" : names[(seed + side) % names.size()], .12F, foam);
        face.grid(seed + side * 61, floors, street, frame, accent, floors >= 11);
        if (b.draw)
            tower_front(face, bays, stride, height, accent, frame, seed + side, beacon);
        if (beacon && b.draw) {
            face.pane(0, height - 6.2F, span * .64F, 4.2F, .58F, coal, coal);
            lettering(b, face.at(0, height - 5.6F, .61F), normal, "CINDER", .56F, accent);
        }
        ++side;
    }
    // Stepped-inward crown: convex silhouette never overhangs the lower wall.
    if (floors >= 12) {
        const float crownH = beacon ? 18.F : 7.F;
        b.box(x, roof, z, w * .62F, crownH, d * .62F, glass);
        b.hull(x, roof, z, w * .62F + 2 * crownSkin, crownH, d * .62F + 2 * crownSkin);
        b.bulb({x, roof + crownH + 1.4F, z}, vermilion, 1.45F, 6.F, Block::Kind::beacon);
        if (beacon)
            for (float s : {-1.F, 1.F}) {
                b.box(x + s * w * .18F, roof + crownH, z, 1.1F, 10.F, 1.1F, iron, true);
                b.bulb({x + s * w * .18F, roof + crownH + 10.5F, z}, vermilion, 1.6F, 7.F,
                       Block::Kind::beacon);
            }
    } else {
        b.box(x + w * .16F, roof, z + d * .15F, w * .28F, 2.8F, d * .28F, stone);
        b.hull(x + w * .16F, roof, z + d * .15F, w * .28F + 2 * crownSkin, 2.8F,
               d * .28F + 2 * crownSkin);
    }
    if (b.draw)
        tower_roof(b, x, roof, z, w, d, floors, beacon, accent);
}

// Eight wide flat panels (>=13 m each) satisfy the coplanar wall-run probe while
// inward-stepped tiers provide snag-free grapple landing ledges up the tower.
void octagon_tower(Block &b, float x, float z, float y, float radius, int floors, Color accent,
                   unsigned seed) {
    constexpr int sides = 8;
    float curY = y, curR = radius;
    int remaining = floors;
    for (int tier = 0; tier < 3 && remaining > 0; ++tier) {
        const int count = tier == 2 ? remaining : std::min(6, remaining);
        remaining -= count;
        const float h = count * 3.6F;
        // Collision radius places each flat panel's hull face rotundaSkin beyond its boards.
        const float hullR = curR + rotundaSkin / std::cos(std::numbers::pi_v<float> / sides);
        b.drum({x, curY, z}, curR, h, {.20F, .40F, .50F}, false, sides);
        b.hull_drum({x, curY, z}, hullR, h, sides);
        if (b.draw) {
            constexpr float halfArc = std::numbers::pi_v<float> / sides;
            const float faceW = 2.F * curR * std::sin(halfArc);
            const float apothem = curR * std::cos(halfArc);
            for (int n = 0; n < sides; ++n) {
                const float a = 2.F * std::numbers::pi_v<float> * n / sides;
                const Vec3 face{std::cos(a + halfArc), 0, std::sin(a + halfArc)};
                const Vec3 base = Vec3{x, curY, z} + face * apothem;
                wallrun_strip(b, base + up * 2.8F, face, faceW - 1.2F, accent);
                for (int f = 0; f < count; ++f) {
                    const auto sill = base + up * (f * 3.6F);
                    b.panel(sill + up * .74F + face * .04F, face, faceW - 1.F, 2.5F, coal, glass);
                    const Vec3 edge = cross(face, up) * (faceW * .5F);
                    const auto rib = sill + face * .14F + up * .27F;
                    b.bar(rib - edge, rib + edge, .36F, f ? solar : accent);
                    b.window(base + face * .12F + up * (f * 3.6F + 2.0F), face, faceW - 1.6F, 2.1F,
                             seed + tier * 97 + f * 251, n);
                }
                // Split ceramic ribs follow the stepped setbacks of the rotunda.
                for (float s : {-1.F, 0.F, 1.F}) {
                    const auto post =
                        base + cross(face, up) * (s * (faceW * .5F - .26F)) + face * .16F;
                    b.bar(post, post + up * h, s ? .48F : .22F, s ? porcelain : iron);
                }
                const auto cap = base + up * (h - .73F) + face * .23F;
                const auto wing = cross(face, up) * (faceW * .47F);
                b.bar(cap - wing, cap + wing, .68F, porcelain);
                b.panel(cap + face * .36F - up * .11F, face, faceW * .71F, .22F, accent, accent);
                b.glow(cap + face * .38F, face, faceW * .71F, .22F, accent);
            }
        }
        curY += h;
        if (remaining > 0) {
            b.drum({x, curY, z}, curR, .45F, chalk, false, sides);
            b.hull_drum({x, curY, z}, hullR, .45F, sides);
            curY += .45F;
            curR -= 2.2F;
        }
    }
    b.drum({x, curY, z}, curR * .65F, 4.2F, glass, true, sides);
    b.bulb({x, curY + 5.2F, z}, vermilion, 1.3F, 5.F, Block::Kind::beacon);
}

// Walk-in multi-room CQC hall with flush outer wall-run planes, Pilot-sized portals
// (or optional Titan through-bays), interior cover baffles, interior stair-ramps and
// a walkable roof terrace with flush cover parapets.
void cqc_hall(Block &b, float x, float z, float y, float w, float d, int stories, Color accent,
              unsigned seed, bool titanBay = false) {
    const float storyH = 5.0F;
    const float H = stories * storyH;
    const float wallT = .64F;
    const auto style = hall_style(z, seed, accent);
    const Color body = style.wall;
    const Color inner = tint(stone, .88F);
    b.plane(x, y + .028F, z, w - .4F, d - .4F, tint(iron, 1.18F));

    auto portal_wall = [&](bool alongX, float fixed, float span, bool wideGate, Vec3 outward) {
        const float doorW = wideGate ? std::min(10.6F, span * .44F) : 4.2F;
        const float doorH = wideGate ? std::min(9.4F, H - .8F) : 3.85F;
        const float wing = std::max(1.2F, (span - doorW) * .5F);
        const float off = (doorW + wing) * .5F;
        for (float s : {-1.F, 1.F}) {
            if (alongX)
                b.box(x + s * off, y, fixed, wing, H, wallT, body);
            else
                b.box(fixed, y, z + s * off, wallT, H, wing, body);
        }
        if (H > doorH + .15F) {
            if (alongX)
                b.box(x, y + doorH, fixed, doorW, H - doorH, wallT, body);
            else
                b.box(fixed, y + doorH, z, wallT, H - doorH, doorW, body);
        }
        // One collision slab per wing and lintel, from the inner lining boards to the
        // outer facade boards. North and south walls also cover the corners.
        {
            const float out = alongX ? outward.z : outward.x;
            const float thick = wallT + facadeSkin + liningSkin;
            const float mid = fixed + out * (facadeSkin - liningSkin) * .5F;
            const float extend = alongX ? facadeSkin : 0.F;
            const float length = wing + extend;
            const float centre = doorW * .5F + length * .5F;
            for (float s : {-1.F, 1.F}) {
                if (alongX)
                    b.hull(x + s * centre, y, mid, length, H, thick);
                else
                    b.hull(mid, y, z + s * centre, thick, H, length);
            }
            if (H > doorH + .15F) {
                if (alongX)
                    b.hull(x, y + doorH, mid, doorW, H - doorH, thick);
                else
                    b.hull(mid, y + doorH, z, thick, H - doorH, doorW);
            }
        }
        if (!b.draw)
            return;
        const Vec3 faceCenter = alongX ? Vec3{x, y, fixed + outward.z * (wallT * .5F)}
                                       : Vec3{fixed + outward.x * (wallT * .5F), y, z};
        wallrun_strip(b, faceCenter + up * (doorH + .48F), outward, span - 1.2F, accent);
        Facade face{b, faceCenter, outward, span};
        hall_front(face, doorW, doorH, H, style, seed + (alongX ? 3 : 0));
        const Facade inside{b, faceCenter - outward * wallT, -outward, span};
        hall_lining(inside, doorW, doorH, H, style);
        if (style.quarter == Quarter::exchange && !wideGate && span >= 24.F) {
            if (outward.x * x > 0 && stories == 3 && z < 0) {
                transit_gallery(face, 5.6F, H - 6.1F, true);
                return;
            }
            const float h = H - 6.F;
            face.relief(0, 5.56F, span, h, .37F, coal);
            for (int i = 0; i < stories - 1; ++i) {
                const float y0 = 5.56F + i * h / (stories - 1);
                const float band = h / (stories - 1);
                const int count = int(span / 4.F);
                const float pitch = span / count;
                for (int k = 0; k < count; ++k) {
                    const float cx = (k + .5F) * pitch - span * .5F;
                    face.pane(cx, y0 + .33F, pitch - .14F, band - .66F, .4F, {.055F, .105F, .18F},
                              k % 3 ? glass : solar);
                    b.window(face.at(cx, y0 + band * .5F, .42F), outward, pitch - .3F, band - 1.1F,
                             seed + i, k);
                }
            }
            face.shell(5.56F, h, z < 0 ? -1.F : 1.F, style.stripe);
            return;
        }
        for (int f = 1; f < stories; ++f) {
            const float fy = f * storyH + .9F;
            const int wins = std::max(2, int(span / 7.F));
            const float step = (span - 2.4F) / wins;
            for (int k = 0; k < wins; ++k) {
                const float wx = (k - (wins - 1) * .5F) * step;
                if (fy < doorH && std::abs(wx) < (doorW + step) * .5F)
                    continue;
                hall_window(face, wx, fy, step, style, seed + f * 131, k);
            }
        }
    };

    portal_wall(true, z - d * .5F + wallT * .5F, w, false, -north);
    portal_wall(true, z + d * .5F - wallT * .5F, w, false, north);
    portal_wall(false, x - w * .5F + wallT * .5F, d - 2 * wallT, titanBay, -east);
    portal_wall(false, x + w * .5F - wallT * .5F, d - 2 * wallT, titanBay, east);

    // Interior CQC cover baffles, lighting and stair-ramps up to upper floors & roof.
    if (!titanBay) {
        const float baffleW = std::clamp(w * .24F, 4.5F, 11.F);
        b.box(x - w * .15F, y, z - d * .12F, baffleW, 2.75F, .55F, inner, true);
        b.box(x + w * .15F, y, z + d * .12F, baffleW, 2.75F, .55F, inner, true);
        b.box(x, y, z, 2.4F, 1.25F, 3.6F, coal, true);
        if (b.draw)
            hall_fittings(b, x, y, z, w, d, baffleW, style);
    }
    for (float sx : {-1.F, 1.F})
        b.bulb({x + sx * w * .24F, y + storyH - .45F, z}, {1.F, .86F, .64F}, .75F, 15.F);

    // Second-story CQC gallery and interior ramp (slope ~25 deg, walkable by Pilots).
    if (stories >= 2 && w >= 22.F && d >= 18.F) {
        const float galY = y + storyH;
        const float galD = std::min(5.6F, d * .26F);
        b.box(x, galY - .38F, z - d * .5F + wallT + galD * .5F, w - 2 * wallT - 3.8F, .38F, galD,
              inner, true);
        const float rX = x + w * .5F - wallT - 1.85F;
        const float rZ0 = z - d * .5F + wallT + galD, rZ1 = z + d * .32F;
        b.quad({rX - 1.5F, y, rZ1}, {rX + 1.5F, y, rZ1}, {rX + 1.5F, galY, rZ0},
               {rX - 1.5F, galY, rZ0}, stone, chalk, true, false);
        b.quad({rX + 1.5F, y, rZ1}, {rX - 1.5F, y, rZ1}, {rX - 1.5F, galY - .32F, rZ0},
               {rX + 1.5F, galY - .32F, rZ0}, iron, iron, true);

        // Roof slab with stairwell opening on the west end and ramp from gallery to roof.
        const float openW = 3.8F;
        b.box(x + openW * .5F, y + H - .42F, z, w - 2 * wallT - openW, .42F, d - 2 * wallT, stone,
              true);
        const float uX = x - w * .5F + wallT + 1.85F;
        const float roofTop = y + H;
        b.quad({uX - 1.5F, roofTop, rZ1}, {uX + 1.5F, roofTop, rZ1}, {uX + 1.5F, galY, rZ0},
               {uX - 1.5F, galY, rZ0}, stone, chalk, true, false);
        b.quad({uX + 1.5F, roofTop - .32F, rZ1}, {uX - 1.5F, roofTop - .32F, rZ1},
               {uX - 1.5F, galY, rZ0}, {uX + 1.5F, galY, rZ0}, iron, iron, true);
        if (b.draw) {
            stair_treads(b, rX, rZ0, rZ1, galY, y, 3.F, style.stripe);
            stair_treads(b, uX, rZ0, rZ1, galY, roofTop, 3.F, style.stripe);
            const Facade gallery{b, {x, galY - .38F, rZ0}, north, w - 2 * wallT - 3.8F};
            gallery.relief(0, 0, gallery.width, .28F, .12F, iron);
            gallery.relief(0, .17F, gallery.width, .08F, .14F, style.stripe);
        }
    } else {
        b.box(x, y + H - .42F, z, w - 2 * wallT, .42F, d - 2 * wallT, stone, true);
    }

    // Flush roof cover parapets (zero outward overhang) with centered skybridge gaps.
    const float roofY = y + H;
    const float gap = 4.6F;
    const float wxWing = std::max(1.F, (w - gap) * .5F);
    const float wzWing = std::max(1.F, (d - 2 * wallT - gap) * .5F);
    for (float s : {-1.F, 1.F}) {
        b.box(x + s * (gap + wxWing) * .5F, roofY, z - d * .5F + .28F, wxWing, 1.08F, .56F, body,
              true);
        b.box(x + s * (gap + wxWing) * .5F, roofY, z + d * .5F - .28F, wxWing, 1.08F, .56F, body,
              true);
        b.box(x - w * .5F + .28F, roofY, z + s * (gap + wzWing) * .5F, .56F, 1.08F, wzWing, body,
              true);
        b.box(x + w * .5F - .28F, roofY, z + s * (gap + wzWing) * .5F, .56F, 1.08F, wzWing, body,
              true);
    }
    b.bulb({x, roofY + 1.35F, z}, accent, .85F, 10.F);
    if (b.draw)
        hall_roof(b, x, roofY, z, w, d, style, seed);
}

void skywalk(Block &b, Vec3 a, Vec3 c, float width, Color accent) {
    const Vec3 mid = (a + c) * .5F;
    const bool alongX = std::abs(c.x - a.x) >= std::abs(c.z - a.z);
    const float span = alongX ? std::abs(c.x - a.x) : std::abs(c.z - a.z);
    const float y = mid.y;
    if (b.draw)
        bridge_detail(b, mid, width, span, alongX, accent);
    if (alongX) {
        b.box(mid.x, y - .42F, mid.z, span, .42F, width, iron, true);
        for (float s : {-1.F, 1.F}) {
            b.box(mid.x, y, mid.z + s * (width * .5F - .18F), span, 1.05F, .36F, stone, true);
            b.glow({mid.x, y + .35F, mid.z + s * (width * .5F + .05F)}, north * s, span, .22F,
                   accent);
        }
    } else {
        b.box(mid.x, y - .42F, mid.z, width, .42F, span, iron, true);
        for (float s : {-1.F, 1.F}) {
            b.box(mid.x + s * (width * .5F - .18F), y, mid.z, .36F, 1.05F, span, stone, true);
            b.glow({mid.x + s * (width * .5F + .05F), y + .35F, mid.z}, east * s, span, .22F,
                   accent);
        }
    }
}

void downtown_viaduct(Block &b, float x, float z, float groundY, bool station) {
    constexpr float deck = 22.F;
    if (b.draw)
        rail_detail(b, x, z, groundY, deck, station);
    b.box(x, deck - 1.4F, z, block, 1.4F, 10.F, stone, true);
    for (float side : {-1.F, 1.F}) {
        b.box(x, deck, z + 4.72F * side, block, 1.05F, .56F, iron, true);
        b.glow({x, deck - .35F, z + 5.06F * side}, north * side, block, .28F, ice);
    }
    for (int i : {-2, -1, 1, 2}) {
        const float at = x + i * 32.F;
        b.box(at, groundY, z, 2.6F, deck - 1.4F - groundY, 2.24F, stone, true);
        b.box(at, deck - 2.65F, z, 3.3F, 1.25F, 8.8F, iron, true);
    }
    if (!station)
        return;
    for (float side : {-1.F, 1.F}) {
        const float pz = z + 7.6F * side;
        b.box(x, deck - .75F, pz, 66.F, 1.4F, 5.4F, stone, true);
        b.box(x, deck + 5.6F, pz, 68.F, .42F, 6.8F, foam, true);
        for (int i = -2; i <= 2; ++i)
            b.box(x + i * 13.F, deck + .65F, pz + 1.8F * side, .48F, 4.95F, .48F, iron, true);
        for (int light = -2; light <= 2; ++light)
            b.bulb({x + 13.F * light, deck + 5.3F, pz}, amber, .8F, 12.F);
        // Street ramp down to the +8 m Midtown terrace (wound with upward normal).
        const float rx0 = std::min(x + side * 33.F, x + side * 70.F);
        const float rx1 = std::max(x + side * 33.F, x + side * 70.F);
        const float yW = side > 0 ? deck + .65F : groundY + .04F;
        const float yE = side > 0 ? groundY + .04F : deck + .65F;
        ramp_x(b, rx0, rx1, pz - 1.9F, pz + 1.9F, yW, yE, groundY, stone);
    }
}
} // namespace

// Every exterior board must sit inside the collision hull, or a wall-running
// pilot's body and eye pass through it. Builds each facade kit with visuals and
// compares the deepest vertex below the roof line against the hull face.
void Arena::check_facade_skins() {
    constexpr float eps = .01F;
    const auto escapes = [](const birch::DrawList &list, float cx, float cz, float halfW,
                            float halfD, float top, float skin) {
        for (const auto &v : list.vertices) {
            const auto &p = v.position;
            if (p.y > top - eps)
                continue;
            if (std::abs(p.x - cx) > halfW + skin + eps || std::abs(p.z - cz) > halfD + skin + eps)
                return true;
        }
        return false;
    };
    for (unsigned seed = 0; seed < 30; ++seed)
        for (bool beacon : {false, true}) {
            birch::DrawList list;
            Block b{&list};
            b.downtown = true;
            const int floors = beacon ? 26 : 11 + static_cast<int>(seed % 12);
            flush_tower(b, 0, 0, 0, 42, 40, floors, seed, beacon);
            if (escapes(list, 0, 0, 21, 20, 5.2F + floors * 3.6F, facadeSkin))
                throw std::runtime_error("tower facade board outside its wall-run hull");
        }
    for (float x : {-182.F, 0.F, 182.F})
        for (float z : {-344.F, -261.F, -44.F, 0.F, 43.F, 150.F, 300.F})
            for (int stories : {2, 3})
                for (bool bay : {false, true})
                    for (unsigned seed = 0; seed < 6; ++seed) {
                        birch::DrawList list;
                        Block b{&list};
                        b.downtown = true;
                        cqc_hall(b, x, z, 0, 48, 36, stories, amber, seed * 7 + 3, bay);
                        if (escapes(list, x, z, 24, 18, stories * 5.F, facadeSkin))
                            throw std::runtime_error("CQC hall board outside its wall-run hull");
                    }
    {
        birch::DrawList list;
        Block b{&list};
        b.downtown = true;
        constexpr int sides = 8;
        constexpr float radius = 18.5F, tier = 6 * 3.6F;
        octagon_tower(b, 0, 0, 0, radius, 15, mint, 11);
        const float halfArc = std::numbers::pi_v<float> / sides;
        const float limit = radius * std::cos(halfArc) + rotundaSkin + eps;
        for (const auto &v : list.vertices) {
            if (v.position.y > tier - eps)
                continue;
            for (int n = 0; n < sides; ++n) {
                const float a = 2.F * std::numbers::pi_v<float> * n / sides + halfArc;
                if (v.position.x * std::cos(a) + v.position.z * std::sin(a) > limit)
                    throw std::runtime_error("octagon board outside its wall-run hull");
            }
        }
    }
}

float Arena::downtown_ground(float x, float z) noexcept {
    x /= city_layout::scale;
    z /= city_layout::scale;
    const int iz = std::clamp(int(std::floor((z + half) / block)), -2, 2);
    const int ix = std::clamp(int(std::lround(x / block)), -2, 2);
    const float z0 = iz == -2 ? -artExtent : iz * block - half;
    float y = row_grade(iz);
    if (iz > -2) {
        const float dx = std::abs(x - ix * block);
        if (dx <= 13.F && z < z0 + 24.F)
            return std::lerp(row_grade(iz - 1), y, std::clamp((z - z0) / 24.F, 0.F, 1.F));
        if (std::abs(dx - 48.F) <= 2.8F && z < z0 + 14.F)
            return std::lerp(row_grade(iz - 1), y, std::clamp((z - z0) / 14.F, 0.F, 1.F));
    }
    if (iz == -2) {
        if (std::abs(x) <= 64.F && z >= -362.F && z <= -250.F)
            return 20.F;
        if (std::abs(x) > 64.F && std::abs(x) <= 78.F && std::abs(z + 2.F * block) <= 8.F)
            return std::lerp(20.F, 16.F, (std::abs(x) - 64.F) / 14.F);
        if (std::abs(x) <= 8.F && z > -250.F && z <= -236.F)
            return std::lerp(20.F, 16.F, (z + 250.F) / 14.F);
    } else if (iz == 0 && ix == 0) {
        if (std::abs(x) <= 46.F && std::abs(z) <= 38.F)
            return 6.F;
        if (std::abs(x) <= 13.F && std::abs(z) > 38.F && std::abs(z) <= 52.F)
            return std::lerp(6.F, 4.F, (std::abs(z) - 38.F) / 14.F);
        if (std::abs(x) > 46.F && std::abs(x) <= 64.F && std::abs(z) >= 18.F && std::abs(z) <= 36.F)
            return std::lerp(6.F, 4.F, (std::abs(x) - 46.F) / 18.F);
        if (std::abs(x) > 46.F && std::abs(x) <= half && std::abs(z) < 16.F)
            return std::lerp(-6.F, 4.F, (std::abs(x) - 46.F) / (half - 46.F));
    } else if (iz == 2) {
        const float zc = 2.F * block;
        if (std::abs(z - zc) <= 13.F) {
            const float ax = std::abs(x);
            if (ax <= city_layout::bridgeHalf || std::abs(ax - block) <= 13.F || std::abs(ax - 2.F * block) <= 13.F)
                return -6.F;
            if (ax <= city_layout::bridgeHalf + 16.F)
                return std::lerp(-6.F, -10.F, (ax - city_layout::bridgeHalf) / 16.F);
            if (std::abs(ax - block) <= 29.F)
                return std::lerp(-6.F, -10.F, (std::abs(ax - block) - 13.F) / 16.F);
            return -10.F;
        }
    }
    return y;
}

// Five city blocks across, stepped from +20 m North Citadel down to -10 m South Canal.
// Flush exterior skins keep wall-runs and grapple lines snag-free while CQC interiors
// and 8 m bounce alleys fill each district.
void Arena::build_downtown(bool render) {
    if (render)
        geometry_.vertices.reserve(2800000);
    const auto mark = [&](float fx, float fz, float fw, float fd, Landmark kind) {
        constexpr float k = city_layout::scale;
        if (render)
            footprints_.push_back({fx * k, fz * k, fw * k, fd * k, kind});
    };
    const auto cqc_lot = [&](Block &b, float cx, float cz, float cy, float cw, float cd,
                             int stories, Color accent, unsigned seed, bool titanBay = false) {
        cqc_hall(b, cx, cz, cy, cw, cd, stories, accent, seed, titanBay);
        mark(cx, cz, cw, cd, Landmark::building);
    };
    const auto tower_lot = [&](Block &b, float cx, float cz, float cy, float cw, float cd,
                               int floors, unsigned seed, bool beacon = false) {
        flush_tower(b, cx, cz, cy, cw, cd, floors, seed, beacon);
        mark(cx, cz, cw, cd, Landmark::building);
    };

    for (int ix = -2; ix <= 2; ++ix)
        for (int iz = -2; iz <= 2; ++iz) {
            const auto begin = geometry_.vertices.size();
            Block b{render ? &geometry_ : nullptr, render ? &lamps_ : nullptr};
            b.downtown = true;
            const auto lampBegin = lamps_.size();
            const float x = ix * block, z = iz * block;
            const float x0 = ix == -2 ? -artExtent : x - half;
            const float x1 = ix == 2 ? artExtent : x + half;
            const float z0 = iz == -2 ? -artExtent : z - half;
            const float z1 = iz == 2 ? artExtent : z + half;
            const float bw = x1 - x0, bd = z1 - z0;
            const float cx = (x0 + x1) * .5F, cz = (z0 + z1) * .5F;
            const float y = row_grade(iz);
            b.floorY = iz == 2 ? -10.5F : (!ix && !iz ? -6.5F : y - .5F);
            const Color accent = ix < 0 ? amber : (ix > 0 ? mint : Color{.38F, .82F, .98F});

            // 1. Topographic floor, sunken cuts and inter-tier retaining cliffs/ramps.
            if (!ix && !iz) {
                // Split-level center: +4 m outer terrace (outside the +-46 x +-38 station
                // footprint), -6 m Subway CQC trench, +6 m Station deck, and enclosed bidirectional
                // stairwells.
                b.plane(cx, 4.F, (z0 - 38.F) * .5F, bw, -38.F - z0, asphalt, true);
                b.plane(cx, 4.F, (38.F + z1) * .5F, bw, z1 - 38.F, asphalt, true);
                for (float sz : {-1.F, 1.F}) {
                    b.plane((x0 - 46.F) * .5F, 4.F, sz * 27.F, -46.F - x0, 22.F, asphalt, true);
                    b.plane((46.F + x1) * .5F, 4.F, sz * 27.F, x1 - 46.F, 22.F, asphalt, true);
                }
                b.plane(0, -6.F, 0, 92.F, 32.F, coal, true);
                b.hull(0, -6.5F, 0, 96.F, .5F, 80.F);
                ramp_x(b, x0, -46.F, -16.F, 16.F, 4.F, -6.F, -6.2F, asphalt);
                ramp_x(b, 46.F, x1, -16.F, 16.F, -6.F, 4.F, -6.2F, asphalt);
                for (float sz : {-1.F, 1.F}) {
                    // Subway side walls (-6 m -> +4.9 m) with open stair portals at X = +-39.5 m.
                    const float wz = sz * 16.25F;
                    b.box(0, -6.F, wz, 75.F, 10.9F, .5F, stone, true);
                    for (float sx : {-1.F, 1.F}) {
                        b.box(sx * 58.5F, -6.F, wz, 34.F, 10.F, .5F, stone, true);
                        // Enclosed stairwell shaft from -6 m Subway floor up to +6 m Station deck.
                        for (float side : {-1.F, 1.F})
                            b.box(sx * 39.5F + side * 2.25F, -6.F, sz * 25.F, .5F, 11.F, 18.F,
                                  stone, true);
                        b.box(sx * 39.5F, -6.F, sz * 34.25F, 4.5F, 11.F, .5F, stone, true);
                        if (sz < 0)
                            ramp_z(b, sx * 39.5F - 2.F, sx * 39.5F + 2.F, -34.F, -16.F, 6.F, -6.F,
                                   -6.2F, chalk, true);
                        else
                            ramp_z(b, sx * 39.5F - 2.F, sx * 39.5F + 2.F, 16.F, 34.F, -6.F, 6.F,
                                   -6.2F, chalk, true);
                    }
                    wallrun_strip(b, {0, -2.8F, sz * 16.F}, -north * sz, 70.F, mint);
                }
                // Subway CQC cover pillars and ceiling lighting.
                for (float sx : {-16.F, 0.F, 16.F}) {
                    b.box(sx, -6.F, 0, 2.4F, 10.9F, 4.6F, iron, true);
                    b.bulb({sx, 4.4F, -7.F}, mint, .85F, 16.F);
                    b.bulb({sx, 4.4F, 7.F}, amber, .85F, 16.F);
                }
                // +6 m Station Deck spanning over the -6 m Subway, notched around all 4 stairwells.
                // Tile the deck without overlapping the center slab or stair portals.
                for (float sz : {-1.F, 1.F})
                    b.box(0, 4.9F, sz * 27.F, 75.F, 1.1F, 22.F, stone, true);
                b.box(0, 4.9F, 0, 92.F, 1.1F, 32.F, stone, true);
                for (float sx : {-1.F, 1.F}) {
                    for (float sz : {-1.F, 1.F}) {
                        b.box(sx * 43.75F, 4.9F, sz * 27.F, 4.5F, 1.1F, 22.F, stone, true);
                        b.box(sx * 39.5F, 4.9F, sz * 36.F, 4.F, 1.1F, 4.F, stone, true);
                    }
                }
                ramp_z(b, -13.F, 13.F, -52.F, -38.F, 4.F, 6.F, 4.F, stone);
                ramp_z(b, -13.F, 13.F, 38.F, 52.F, 6.F, 4.F, 4.F, stone);
                for (float sz : {-1.F, 1.F}) {
                    ramp_x(b, -64.F, -46.F, sz > 0 ? 18.F : -36.F, sz > 0 ? 36.F : -18.F, 4.F, 6.F,
                           4.F, stone);
                    ramp_x(b, 46.F, 64.F, sz > 0 ? 18.F : -36.F, sz > 0 ? 36.F : -18.F, 6.F, 4.F,
                           4.F, stone);
                }
                mark(0, 0, 92, 76, Landmark::park);
            } else if (iz == 2) {
                // South Foundry Basin (-6 m) cut by the -10 m Storm-Canal Wall-Run Trench.
                const float c0 = z - 13.F, c1 = z + 13.F;
                b.plane(cx, -6.F, (z0 + c0) * .5F, bw, c0 - z0, asphalt, true);
                b.plane(cx, -6.F, (c1 + z1) * .5F, bw, z1 - c1, asphalt, true);
                b.plane(cx, -10.F, z, bw, 26.F, coal, true);
                b.box(cx, -10.F, c0 - .25F, bw, 4.F, .5F, stone, true);
                b.box(cx, -10.F, c1 + .25F, bw, 4.F, .5F, stone, true);
                wallrun_strip(b, {cx, -7.4F, c0}, north, bw - 4.F, mint);
                wallrun_strip(b, {cx, -7.4F, c1}, -north, bw - 4.F, mint);
                mark(cx, z, bw, 26.F, Landmark::water);

                const float bridgeHalf = !ix ? city_layout::bridgeHalf : 13.F;
                b.box(x, -10.F, z, bridgeHalf * 2.F, 4.F, 26.6F, iron, true);
                b.plane(x, -5.97F, z, bridgeHalf * 2.F - 1.F, 26.F, asphalt);
                if (std::abs(ix) <= 1) {
                    ramp_x(b, x - bridgeHalf - 16.F, x - bridgeHalf, c0 + .4F, c1 - .4F, -10.F,
                           -6.F, -10.1F, stone);
                    ramp_x(b, x + bridgeHalf, x + bridgeHalf + 16.F, c0 + .4F, c1 - .4F, -6.F,
                           -10.F, -10.1F, stone);
                }
            } else {
                b.plane(cx, y, cz, bw, bd, asphalt, true);
            }

            // Inter-tier retaining cliff wall, 26 m Titan avenue ramp and twin Pilot cliff stairs.
            if (iz > -2) {
                const float yNorth = row_grade(iz - 1);
                const float drop = yNorth - y;
                ramp_z(b, x - 13.F, x + 13.F, z0, z0 + 24.F, yNorth, y, y, asphalt);
                const float leftW = (x - 13.F) - x0, rightW = x1 - (x + 13.F);
                if (leftW > .5F) {
                    b.box(x0 + leftW * .5F, y, z0 + .3F, leftW, drop, .6F, stone, true);
                    wallrun_strip(b, {x0 + leftW * .5F, y + drop * .55F, z0 + .6F}, north,
                                  leftW - 3.F, accent);
                }
                if (rightW > .5F) {
                    b.box(x1 - rightW * .5F, y, z0 + .3F, rightW, drop, .6F, stone, true);
                    wallrun_strip(b, {x1 - rightW * .5F, y + drop * .55F, z0 + .6F}, north,
                                  rightW - 3.F, accent);
                }
                for (float s : {-1.F, 1.F}) {
                    const float sx = x + s * 48.F;
                    if (sx - 2.8F > x0 && sx + 2.8F < x1)
                        ramp_z(b, sx - 2.8F, sx + 2.8F, z0, z0 + 14.F, yNorth, y, y, chalk, true);
                }
            }

            if (render)
                streets(b, ix, iz, x, y, z, x0, x1, z0, z1, accent);

            // 2. District-specific CQC interiors, 8 m Pilot bounce alleys and flush skyline towers.
            const unsigned seed = hash((ix + 11) * 7853 + (iz + 9) * 193);
            if (iz == -2) {
                if (!ix) {
                    // B: keep the three ramp axes open to full-size walkers.
                    b.box(0, 16.F, -306.F, 128.F, 4.F, 112.F, stone, true);
                    ramp_x(b, -78.F, -64.F, z - 8.F, z + 8.F, 16.F, 20.F, 16.F, stone);
                    ramp_x(b, 64.F, 78.F, z - 8.F, z + 8.F, 20.F, 16.F, 16.F, stone);
                    ramp_z(b, -8.F, 8.F, -250.F, -236.F, 20.F, 16.F, 16.F, stone);
                    mark(0, -306.F, 128.F, 112.F, Landmark::park);
                    cqc_lot(b, 0, -346.F, 20.F, 84.F, 22.F, 2, amber, seed + 1);
                    citadel_detail(b, z);
                    for (float s : {-1.F, 1.F})
                        for (float t : {-1.F, 1.F})
                            mark(s * 40.F, z + t * 20.F, 30.F, 18.F, Landmark::building);
                } else if (std::abs(ix) == 1) {
                    const float s = float(ix);
                    tower_lot(b, x + s * 44.F, -346.F, y, 42.F, 42.F, 18, seed + 7);
                    // Twin CQC Archive Halls separated by an 8 m E-W Pilot wall-run alley!
                    cqc_lot(b, x - s * 36.F, -352.F, y, 50.F, 26.F, 2, accent, seed + 11);
                    cqc_lot(b, x - s * 36.F, -318.F, y, 50.F, 26.F, 2, accent, seed + 13);
                    skywalk(b, {x - s * 36.F, y + 10.F, -339.F}, {x - s * 36.F, y + 10.F, -331.F},
                            4.2F, accent);
                    // Cliffside halls separated by an 8 m N-S Pilot wall-run alley!
                    cqc_lot(b, x - s * 36.F, -262.F, y, 50.F, 36.F, 3, accent, seed + 17);
                    cqc_lot(b, x + s * 39.F, -262.F, y, 42.F, 36.F, 2, accent, seed + 19);
                } else {
                    const float s = ix < 0 ? -1.F : 1.F;
                    tower_lot(b, x + s * 46.F, -352.F, y, 42.F, 40.F, 14, seed + 23);
                    cqc_lot(b, x - s * 34.F, -260.F, y, 48.F, 36.F, 2, accent, seed + 29);
                }
            } else if (iz == -1) {
                if (!ix) {
                    for (float s : {-1.F, 1.F}) {
                        octagon_tower(b, s * 46.F, z - 44.F, y, 18.5F, 15, s < 0 ? amber : mint,
                                      seed + (s > 0 ? 31 : 37));
                        mark(s * 46.F, z - 44.F, 37.F, 37.F, Landmark::building);
                        cqc_lot(b, s * 39.F, z + 43.F, y, 48.F, 36.F, 3, s < 0 ? amber : mint,
                                seed + (s > 0 ? 41 : 43));
                    }
                } else if (std::abs(ix) == 1) {
                    const float s = float(ix);
                    tower_lot(b, x + s * 43.F, z - 44.F, y, 42.F, 40.F, 22, seed + 47);
                    cqc_lot(b, x - s * 36.F, z - 44.F, y, 50.F, 38.F, 3, accent, seed + 53);
                    // South pair split by an 8 m N-S Pilot alley feeding Flags A & E!
                    cqc_lot(b, x - s * 36.F, z + 43.F, y, 50.F, 36.F, 2, accent, seed + 59);
                    cqc_lot(b, x + s * 39.F, z + 43.F, y, 42.F, 36.F, 3, accent, seed + 61);
                } else {
                    const float s = ix < 0 ? -1.F : 1.F;
                    tower_lot(b, x + s * 45.F, z - 44.F, y, 42.F, 40.F, 13, seed + 67);
                    cqc_lot(b, x - s * 36.F, z + 43.F, y, 48.F, 36.F, 2, accent, seed + 71);
                }
                // Symmetrical Dual-Station +22 m Skyrail Viaduct across Midtown!
                downtown_viaduct(b, x, z, y, std::abs(ix) == 1);
                mark(x, z, block, 10.F, Landmark::rail);
            } else if (iz == 0) {
                if (!ix) {
                    // C remains on the concourse between the original two station wings.
                    for (float sz : {-1.F, 1.F}) {
                        cqc_lot(b, 0, sz * 27.F, 6.F, 68.F, 18.F, 2, mint,
                                seed + (sz > 0 ? 73 : 79));
                    }
                    headquarters(b);
                    mark(0, city_layout::hq::center, 84.F, 35.2F, Landmark::building);
                    for (float sx : {-24.F, 24.F})
                        for (float sz : {-16.F, 16.F})
                            b.box(sx, 6.F, sz, 1.1F, 10.F, 1.1F, iron, true);
                    for (float sx : {-18.F, 18.F})
                        for (float sz : {-11.F, 11.F})
                            b.box(sx, 6.F, sz, 5.2F, 1.85F, 1.2F, stone, true);
                    b.bulb({0, 15.4F, 0}, foam, 1.8F, 24.F);
                } else if (std::abs(ix) == 1) {
                    const float s = float(ix);
                    // Flags A & E (-175 / +175, +4, 0): Enclosed Exchange CQC Halls!
                    const float fx = s * 182.F;
                    cqc_lot(b, fx, -34.F, y, 50.F, 24.F, 2, accent, seed + 83);
                    cqc_lot(b, fx, 34.F, y, 50.F, 24.F, 2, accent, seed + 89);
                    skywalk(b, {fx, y + 10.F, -22.F}, {fx, y + 10.F, 22.F}, 4.2F, accent);
                    for (float sz : {-1.F, 1.F})
                        b.box(s * 196.F, y, sz * 8.F, 2.2F, 2.4F, 6.5F, iron, true);
                    mark(s * 175.F, 0, 40.F, 42.F, Landmark::park);

                    // Inner Rift pair: Landmark 26F Flush Beacon Spire + 3F CQC Lofts + 8 m alley!
                    const float innerX = x + (-s) * 44.F;
                    tower_lot(b, innerX, -42.F, y, 42.F, 42.F, 26, seed + 97, true);
                    cqc_lot(b, innerX, 42.F, y, 42.F, 42.F, 3, accent, seed + 101);
                } else {
                    const float s = ix < 0 ? -1.F : 1.F;
                    cqc_lot(b, x - s * 34.F, -42.F, y, 44.F, 38.F, 3, accent, seed + 103);
                    cqc_lot(b, x - s * 34.F, 42.F, y, 44.F, 38.F, 3, accent, seed + 107);
                    tower_lot(b, x + s * 46.F, -44.F, y, 40.F, 38.F, 11, seed + 109);
                    tower_lot(b, x + s * 46.F, 44.F, y, 40.F, 38.F, 11, seed + 113);
                }
            } else if (iz == 1) {
                // CQC Market Quarter (0 m): Twin Bazaar CQC Halls split by 8 m Wall-Run Alleys!
                if (!ix) {
                    for (float sx : {-1.F, 1.F}) {
                        for (float sz : {-1.F, 1.F}) {
                            const float qx = sx * 42.F, qz = z + sz * 42.F;
                            cqc_lot(b, qx, qz - 15.F, y, 48.F, 22.F, 2, sx < 0 ? amber : mint,
                                    seed + int((sx + 2) * 17 + (sz + 2) * 7));
                            cqc_lot(b, qx, qz + 15.F, y, 48.F, 22.F, 2, sx < 0 ? amber : mint,
                                    seed + int((sx + 2) * 23 + (sz + 2) * 11));
                            skywalk(b, {qx, y + 10.F, qz - 4.F}, {qx, y + 10.F, qz + 4.F}, 4.F,
                                    sx < 0 ? amber : mint);
                        }
                    }
                    skywalk(b, {-18.F, y + 10.F, z - 27.F}, {18.F, y + 10.F, z - 27.F}, 4.4F, foam);
                    skywalk(b, {-18.F, y + 10.F, z + 27.F}, {18.F, y + 10.F, z + 27.F}, 4.4F, foam);
                } else if (std::abs(ix) == 1) {
                    const float s = float(ix);
                    // Inner quadrants: 4 Bazaar CQC halls separated by 8 m E-W bounce alleys!
                    for (float sz : {-1.F, 1.F}) {
                        const float qx = x - s * 36.F, qz = z + sz * 42.F;
                        cqc_lot(b, qx, qz - 15.F, y, 50.F, 22.F, 2, accent,
                                seed + (sz > 0 ? 127 : 131));
                        cqc_lot(b, qx, qz + 15.F, y, 50.F, 22.F, 2, accent,
                                seed + (sz > 0 ? 137 : 139));
                        skywalk(b, {qx, y + 10.F, qz - 4.F}, {qx, y + 10.F, qz + 4.F}, 4.F, accent);
                    }
                    // Outer quadrants: 17F Flush Tower + 3F Canal-Rim CQC Hall + 8 m N-S alley!
                    tower_lot(b, x + s * 41.F, z - 42.F, y, 42.F, 40.F, 17, seed + 149);
                    cqc_lot(b, x + s * 41.F, z + 42.F, y, 42.F, 38.F, 3, accent, seed + 151);
                } else {
                    const float s = ix < 0 ? -1.F : 1.F;
                    tower_lot(b, x + s * 45.F, z - 42.F, y, 42.F, 40.F, 11, seed + 157);
                    cqc_lot(b, x - s * 36.F, z + 42.F, y, 48.F, 36.F, 2, accent, seed + 163);
                }
            } else {
                // South Foundry Basin and the canal tower.
                if (!ix) {
                    // Keep both ends of the atrium open, and leave a service lane
                    // between the two flanking annexes and the canal podium.
                    for (float s : {-1.F, 1.F}) {
                        cqc_lot(b, s * 41.F, z + 59.F, y, 38.F, 25.F, 2, s < 0 ? amber : mint,
                                seed + (s > 0 ? 167 : 173));
                        for (int k = 0; k < 2; ++k)
                            container(b, s * (28.F + 17.F * k), y, z - 44.F, seed + k + int(s + 3));
                    }
                    canal_tower(b, z);
                    mark(0, z, 96.F, 72.F, Landmark::building);
                } else if (std::abs(ix) == 1) {
                    const float s = float(ix);
                    cqc_lot(b, x - s * 36.F, z - 42.F, y, 50.F, 32.F, 2, accent, seed + 181, true);
                    for (int row = 0; row < 2; ++row)
                        container(b, x + s * 40.F, y, z - 46.F + row * 8.F, seed + row * 19);
                    cqc_lot(b, x - s * 36.F, z + 44.F, y, 50.F, 36.F, 2, accent, seed + 191);
                    octagon_tower(b, x + s * 42.F, z + 44.F, y, 17.5F, 10, accent, seed + 193);
                    mark(x + s * 42.F, z + 44.F, 35.F, 35.F, Landmark::building);
                    // Upper Pilot truss overpass (+3 m) spanning the -10 m Storm-Canal!
                    skywalk(b, {x, 3.F, z - 24.F}, {x, 3.F, z + 24.F}, 4.8F, accent);
                    for (float sz : {-1.F, 1.F})
                        ramp_z(b, x - 2.2F, x + 2.2F, sz < 0 ? z - 42.F : z + 24.F,
                               sz < 0 ? z - 24.F : z + 42.F, sz < 0 ? y : 3.F, sz < 0 ? 3.F : y, y,
                               iron);
                } else {
                    const float s = ix < 0 ? -1.F : 1.F;
                    cqc_lot(b, x - s * 34.F, z - 42.F, y, 48.F, 32.F, 2, accent, seed + 197, true);
                    tower_lot(b, x + s * 45.F, z + 44.F, y, 42.F, 40.F, 12, seed + 199);
                }
            }
            if (render) {
                if (iz == 2)
                    lock_detail(b, x, z, x0, x1, ix == 0);
                if (!ix && !iz)
                    station_detail(b);
                if (iz != 2 && (ix || iz == 1 || iz == -1))
                    avenue_trees(b, x, y, z, seed);
            }
            // Fill out the outer blocks beyond the compressed road grid.
            // Keep the avenues, retaining ramps and canal clear at the edges.
            for (float side : {-1.F, 1.F}) {
                if (std::abs(ix) == 2)
                    tower_lot(b, ix * 212.F, z + side * 42.F, y, 48.F, 36.F,
                              7 + int(seed % 8), seed + (side > 0 ? 211 : 223));
                if (std::abs(iz) == 2)
                    tower_lot(b, x + side * 41.F, iz * 212.F, y, 44.F, 46.F,
                              6 + int(seed % 7), seed + (side > 0 ? 227 : 229));
            }
            if (std::abs(ix) == 2 && std::abs(iz) == 2)
                tower_lot(b, ix * 212.F, iz * 212.F, y, 52.F, 52.F, 18, seed + 233);
            scale_downtown(b, begin, lampBegin);
            finish(b, *this, sections_, begin, ix, iz);
        }
    // Transparent glazing has its own upload range. Build the collision
    // panes on the host too, using the same horizontal scale as the tower.
    {
        const auto begin = geometry_.vertices.size();
        Block windows{render ? &geometry_ : nullptr, render ? &lamps_ : nullptr};
        headquarters_glass(windows);
        scale_downtown(windows, begin, lamps_.size());
        finish(windows, *this, sections_, begin, 7, 0);
    }
    if (!render)
        return;
    // Continue the skyline well beyond the flight boundary, matching each row's terrace height.
    for (int ix = -6; ix <= 6; ++ix)
        for (int iz = -6; iz <= 6; ++iz) {
            if (std::abs(ix) <= 2 && std::abs(iz) <= 2)
                continue;
            const auto begin = geometry_.vertices.size();
            Block b{&geometry_, &lamps_};
            constexpr float span = downtownExtent / 2.5F;
            const float x = ix * span, z = iz * span;
            const float base = row_grade(std::clamp(iz, -2, 2)) - .10F;
            b.floorY = base - .5F;
            b.plane(x, base, z, span, span, asphalt);
            b.plane(x, base + .02F, z, span, 16, coal);
            b.plane(x, base + .03F, z, 16, span, coal);
            for (float side : {-1.F, 1.F})
                for (float sign : {-1.F, 1.F}) {
                    const auto seed = hash(277 * (ix + 10) + 19 * (iz + 7) + int(side * 7 + sign));
                    const float a = x + side * 38.F, c = z + sign * 38.F;
                    const float height = 14.F + float(seed % 78);
                    const float width = 29.F + float((seed >> 7) % 15);
                    const Color tintColor =
                        (seed & 1) ? Color{.42F, .70F, .96F} : Color{.97F, .64F, .28F};
                    b.box(a, base - .02F, c, width, height, width, seed % 3 ? glass : iron);
                    const auto dir = std::abs(x) > std::abs(z) ? east * (ix < 0 ? 1.F : -1.F)
                                                               : north * (iz < 0 ? 1.F : -1.F);
                    if (std::max(std::abs(ix), std::abs(iz)) == 3) {
                        skyline_detail(b, {a, base, c}, dir, width, height, tintColor, seed);
                    } else {
                        b.box(a, base + height - .02F, c, 12, 3, 14, coal);
                        b.bulb({a, base + height + 3.4F, c}, vermilion, .87F, 0,
                               Block::Kind::beacon);
                    }
                    for (int j = 1; j * 7.F < height; ++j) {
                        const Vec3 center{a, base + j * 7.F, c};
                        const auto face = center + dir * (width * .5F + .24F);
                        b.panel(face, dir, width - 3, 2, iron, stone);
                        if (hash(seed + j) % 4)
                            b.glow(face + dir * .12F, dir, width - 3, 2, tintColor,
                                   Block::Kind::window);
                    }
                    b.bulb({x + side * 6, base + 5, c}, tintColor, 1.1F);
                }
            finish(b, *this, sections_, begin, ix, iz);
        }
}

} // namespace bittitan
