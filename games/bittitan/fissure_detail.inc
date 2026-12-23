// Shared geometry and materials for the fjord.
namespace {
namespace fjord {
using namespace fissure;

constexpr float tau = 2.F * std::numbers::pi_v<float>;
constexpr std::array sides{-1.F, 1.F};

constexpr Color wetSlate{.105F, .130F, .165F}, darkBasalt{.150F, .178F, .212F},
    foldedRock{.215F, .242F, .272F}, weatheredGranite{.285F, .312F, .335F},
    lichenStone{.315F, .355F, .310F}, snowBright{.92F, .95F, .985F}, snowSun{.985F, .945F, .885F},
    snowShade{.64F, .73F, .845F}, glacierIce{.45F, .79F, .89F}, glacierDeep{.20F, .53F, .66F},
    iceShard{.64F, .93F, .985F}, glacialSea{.092F, .395F, .455F, .82F},
    glacialShallow{.165F, .555F, .575F, .80F}, seabed{.052F, .155F, .195F},
    concreteWet{.375F, .398F, .418F}, concreteLight{.50F, .52F, .53F},
    concreteDark{.245F, .270F, .295F}, gunmetal{.215F, .260F, .308F},
    navySteel{.125F, .175F, .235F}, hullIvory{.905F, .912F, .882F},
    hullGraphite{.175F, .205F, .245F}, safetyOrange{.945F, .435F, .078F},
    rustOrange{.745F, .320F, .108F}, amberGlow{1.F, .685F, .225F}, warmWindow{1.F, .785F, .425F},
    beaconRed{.965F, .195F, .115F}, beechBark{.235F, .160F, .120F}, barkLight{.33F, .225F, .165F},
    beechDark{.095F, .235F, .118F}, beechMid{.168F, .335F, .148F}, beechBright{.285F, .455F, .185F},
    beechSun{.395F, .535F, .205F}, mossGreen{.255F, .435F, .155F}, redAlgae{.465F, .105F, .125F},
    algaeDark{.30F, .065F, .085F}, paleLichen{.59F, .645F, .525F}, waterFoam{.84F, .935F, .975F},
    wetDirt{.285F, .212F, .148F}, gravelWet{.335F, .295F, .250F}, cableBlack{.11F, .125F, .14F};

inline float rand01(unsigned seed) {
    return float(hash(seed) & 65535u) / 65535.F;
}

inline Vec3 lift(Vec3 p, float h) {
    return {p.x, p.y + h, p.z};
}

inline Vec3 ring_dir(float a) {
    return {std::cos(a), 0.F, std::sin(a)};
}

// Rotate and translate visual + collision geometry + lamps together so tilted structures
// keep exact visual-to-physics alignment.
template <class Make>
void place(Block &b, Vec3 pivot, float yaw, float pitch, float roll, Make make) {
    const auto first = b.draw ? b.draw->vertices.size() : 0;
    const auto start = b.shape.collisionVertices.size();
    const auto lampStart = b.lights ? b.lights->size() : 0;
    make();
    const float cy = std::cos(yaw), sy = std::sin(yaw);
    const float cp = std::cos(pitch), sp = std::sin(pitch);
    const float cr = std::cos(roll), sr = std::sin(roll);
    auto rot = [=](Vec3 p) {
        const float x1 = cr * p.x - sr * p.y;
        const float y1 = sr * p.x + cr * p.y;
        const float y2 = cp * y1 - sp * p.z;
        const float z2 = sp * y1 + cp * p.z;
        return Vec3{cy * x1 - sy * z2, y2, sy * x1 + cy * z2};
    };
    if (b.lights)
        for (auto i = lampStart; i < b.lights->size(); ++i) {
            auto &light = b.lights->at(i);
            light.center = pivot + rot(light.center);
            if (lengthSquared(light.normal) > 0.F)
                light.normal = normalized(rot(light.normal));
        }
    for (auto i = start; i < b.shape.collisionVertices.size(); ++i)
        b.shape.collisionVertices[i] = pivot + rot(b.shape.collisionVertices[i]);
    if (b.draw)
        for (auto i = first; i < b.draw->vertices.size(); ++i) {
            auto &v = b.draw->vertices[i];
            v.position = pivot + rot(v.position);
            v.normal = normalized(rot(v.normal));
        }
}

void facet(Block &b, Vec3 a, Vec3 c, Vec3 d, Color col, bool solid = false, bool visible = true) {
    if (solid) {
        const auto k = static_cast<unsigned>(b.shape.collisionVertices.size());
        b.shape.collisionVertices.insert(b.shape.collisionVertices.end(), {a, c, d});
        b.shape.collisionIndices.insert(b.shape.collisionIndices.end(), {k, k + 1, k + 2});
    }
    if (b.draw && visible) {
        const auto n = normalized(cross(c - a, d - a));
        for (auto v : {a, c, d})
            b.draw->vertices.push_back({v, n, col});
    }
}

void pane(Block &b, Vec3 a, Vec3 c, Vec3 d, Vec3 e, Color col, bool solid = false) {
    b.quad(a, c, d, e, col, col, solid);
    if (solid || col.a < 1.F)
        b.quad(e, d, c, a, col, col, solid, col.a < 1.F);
}

// Octagonal/cylindrical pipe/duct between arbitrary endpoints with outward normals and optional
// endcaps.
void duct(Block &b, Vec3 a, Vec3 c, float r, Color col, bool solid = false, int segs = 8,
          bool caps = false) {
    if (!b.draw && !solid)
        return;
    const auto axis = normalized(c - a);
    const auto u = normalized(cross(axis, std::abs(axis.y) > .95F ? east : up)) * r;
    const auto v = cross(axis, u);
    Vec3 p = u;
    for (int i = 1; i <= segs; ++i) {
        const float ang = float(i) * tau / float(segs);
        const Vec3 q = u * std::cos(ang) + v * std::sin(ang);
        const Color shade = tint(col, .84F + .22F * std::sin(ang));
        // Outward-facing lateral quad: cross(q - p, +axis) points radially outward.
        b.quad(a + p, a + q, c + q, c + p, shade, shade, solid);
        if (caps) {
            facet(b, a, a + q, a + p, tint(col, .90F), solid);
            facet(b, c, c + p, c + q, tint(col, 1.04F), solid);
        }
        p = q;
    }
}

// Ring inlay strip on floors, aprons, and turntables.
void ring_band(Block &b, Vec3 center, float inner, float outer, float begin, float end, Color col,
               int count) {
    if (!b.draw)
        return;
    Vec3 a = ring_dir(begin);
    for (int k = 1; k <= count; ++k) {
        const Vec3 d = ring_dir(std::lerp(begin, end, float(k) / float(count)));
        b.quad(center + a * inner, center + d * inner, center + d * outer, center + a * outer, col,
               col);
        a = d;
    }
}

void railing(Block &b, Vec3 a, Vec3 c, int spans, Color railColor = safetyOrange, float h = 1.24F,
             bool solid = true) {
    const int count = std::max(1, spans);
    for (int i = 0; i <= count; ++i) {
        const Vec3 p = a + (c - a) * (float(i) / float(count));
        b.bar(p, lift(p, h), .11F, gunmetal, solid);
        if (b.draw)
            b.box(p.x, p.y, p.z, .22F, .16F, .22F, concreteDark);
    }
    b.bar(lift(a, h * .46F), lift(c, h * .46F), .085F, concreteWet, solid);
    b.bar(lift(a, h), lift(c, h), .16F, railColor, solid);
}

// Industrial stairs with side stringers, kick-plates, and safety handrails.
void steel_stairs(Block &b, Vec3 bottom, Vec3 top, float width, bool solid = true) {
    const float rise = top.y - bottom.y;
    const int n = std::max(4, int(std::ceil(std::abs(rise) / .34F)));
    const Vec3 span = top - bottom;
    const Vec3 horiz = normalized(Vec3{span.x, 0.F, span.z});
    const Vec3 side = cross(horiz, up);
    const float tread = length(Vec3{span.x, 0.F, span.z}) / float(n);
    for (int i = 0; i < n; ++i) {
        const float t0 = float(i) / float(n);
        const float t1 = float(i + 1) / float(n);
        const Vec3 p0 = bottom + span * t0;
        const Vec3 p1 = bottom + span * t1;
        const float yStep = p1.y;
        const Vec3 mid = (p0 + p1) * .5F;
        // Axis-aligned or oriented step box.
        const Color col = (i % 4 == 0) ? safetyOrange : gunmetal;
        if (std::abs(horiz.x) > std::abs(horiz.z))
            b.box(mid.x, yStep - .22F, mid.z, tread + .12F, .22F, width, col, solid);
        else
            b.box(mid.x, yStep - .22F, mid.z, width, .22F, tread + .12F, col, solid);
    }
    for (float s : sides) {
        const Vec3 a = bottom + side * (s * width * .5F);
        const Vec3 c = top + side * (s * width * .5F);
        b.bar(lift(a, -.15F), lift(c, -.15F), .32F, concreteDark);
        railing(b, a, c, std::max(2, n / 5), safetyOrange, 1.15F, false);
    }
}

// Corrugated industrial shipping container with corner castings, vertical ribs, locking bars &
// plates.
void container(Block &b, float x, float y, float z, float w, float h, float d, Color paint,
               bool alongX = true) {
    const float cw = alongX ? w : d, cd = alongX ? d : w;
    b.box(x, y, z, cw, h, cd, paint, true);
    if (!b.draw)
        return;
    // Heavy corner castings & roof/floor perimeter channels.
    for (float sx : sides)
        for (float sz : sides)
            b.box(x + sx * (cw * .5F - .12F), y, z + sz * (cd * .5F - .12F), .34F, h + .06F, .34F,
                  gunmetal);
    for (float s : sides) {
        if (alongX) {
            for (float dy : {.14F, h - .18F})
                b.box(x, y + dy, z + s * cd * .5F, cw, .14F, .10F, gunmetal);
            for (float t = .6F; t < cw - .4F; t += .68F)
                b.box(x - cw * .5F + t, y + .28F, z + s * cd * .5F, .18F, h - .56F, .07F,
                      tint(paint, 1.18F));
            const float end = x + s * cw * .5F;
            for (float f : {-.38F, -.10F, .10F, .38F})
                b.box(end, y + .12F, z + cd * f, .14F, h - .24F, .11F, concreteLight);
            b.box(end, y + h * .48F, z, .18F, .14F, cd * .72F, gunmetal);
            b.box(end, y + h * .76F, z + .24F * cd, .15F, .46F, .68F, hullIvory);
            b.box(end, y + h * .58F, z + .24F * cd, .16F, .18F, .68F, amberGlow);
        } else {
            for (float dy : {.14F, h - .18F})
                b.box(x + s * cw * .5F, y + dy, z, .10F, .14F, cd, gunmetal);
            for (float t = .6F; t < cd - .4F; t += .68F)
                b.box(x + s * cw * .5F, y + .28F, z - cd * .5F + t, .07F, h - .56F, .18F,
                      tint(paint, 1.18F));
            const float end = z + s * cd * .5F;
            for (float f : {-.38F, -.10F, .10F, .38F})
                b.box(x + cw * f, y + .12F, end, .11F, h - .24F, .14F, concreteLight);
            b.box(x, y + h * .48F, end, cw * .72F, .14F, .18F, gunmetal);
            b.box(x + .24F * cw, y + h * .76F, end, .68F, .46F, .15F, hullIvory);
        }
    }
}

// Detailed industrial control console desk with glowing screens, keyboard, chair, and mug.
void console_desk(Block &b, float x, float y, float z, float yaw, Color accent) {
    place(b, {x, y, z}, yaw, 0.F, 0.F, [&] {
        for (float s : sides) {
            b.box(s * 1.15F, 0.F, 0.F, .28F, .88F, 1.05F, gunmetal, true);
            b.box(s * 1.15F, 0.F, 0.F, .48F, .12F, 1.15F, navySteel);
        }
        b.box(0.F, .78F, 0.F, 2.85F, .14F, 1.18F, concreteWet, true);
        if (!b.draw)
            return;
        b.box(0.F, .92F, 0.F, 2.92F, .07F, 1.24F, hullIvory);
        b.box(0.F, .35F, -.48F, 2.3F, .44F, .12F, accent);
        // Dual angled radar/telemetry monitors + glowing status bars.
        for (float mx : {-.58F, .58F}) {
            b.box(mx, .98F, -.28F, .14F, .38F, .20F, gunmetal);
            b.box(mx, 1.22F, -.30F, .96F, .58F, .12F, coal);
            b.box(mx, 1.26F, -.23F, .86F, .48F, .03F, mx < 0 ? glacierIce : amberGlow);
            for (int row = 0; row < 3; ++row)
                b.box(mx - .12F, 1.33F + float(row) * .11F, -.21F, row % 2 ? .32F : .48F, .04F,
                      .02F, hullIvory);
        }
        b.box(0.F, .99F, .24F, .88F, .05F, .28F, navySteel);
        b.drum({1.12F, .99F, .14F}, .11F, .22F, safetyOrange, false, 8);
        // Operator swivel chair.
        b.drum({0.F, 0.F, 1.05F}, .36F, .08F, gunmetal, false, 8);
        b.box(0.F, .08F, 1.05F, .12F, .44F, .12F, gunmetal);
        b.box(0.F, .48F, 1.05F, .72F, .12F, .68F, navySteel);
        b.box(0.F, .56F, 1.36F, .70F, .62F, .12F, accent);
    });
}

// Industrial equipment rack with stacked cases and status LEDs.
void gear_rack(Block &b, float x, float y, float z, float yaw, Color trim) {
    place(b, {x, y, z}, yaw, 0.F, 0.F, [&] {
        b.box(0, 0, -.38F, 3.55F, 2.85F, .24F, gunmetal, true);
        for (float s : sides)
            b.box(s * 1.72F, 0.F, 0.F, .14F, 2.85F, 1.0F, navySteel);
        for (int shelf = 0; shelf < 4; ++shelf) {
            const float sy = float(shelf) * .68F;
            b.box(0.F, sy, 0.F, 3.55F, .10F, .96F, gunmetal);
            for (int c = -2; c <= 2; ++c) {
                const Color boxCol =
                    (c + shelf) % 3 == 0 ? trim : (c % 2 ? concreteWet : navySteel);
                b.box(float(c) * .64F, sy + .10F, 0.F, .56F, .46F, .78F, boxCol);
                b.box(float(c) * .64F, sy + .42F, .41F, .18F, .06F, .03F,
                      shelf == 2 ? amberGlow : glacierIce);
            }
        }
    });
}

// Tall articulated shipyard floodlight mast with ladder cage, transformer box, and glare hood.
void shipyard_mast(Block &b, float x, float y, float z, float h, Color lampColor,
                   bool beacon = false) {
    b.box(x, y, z, 1.35F, 1.1F, 1.35F, concreteDark, true);
    b.box(x, y + 1.1F, z, .52F, h - 1.1F, .52F, gunmetal, true);
    b.box(x, y + 1.1F, z, .68F, .9F, .68F, safetyOrange);
    b.box(x + .38F, y + 1.6F, z, .46F, .85F, .62F, navySteel);
    for (float r = 2.5F; r < h - 1.5F; r += 1.8F)
        b.box(x, y + r, z - .32F, .54F, .08F, .14F, concreteLight);
    b.box(x, y + h - .45F, z, 2.2F, .38F, .88F, gunmetal);
    b.box(x, y + h - .15F, z, 1.85F, .26F, .68F, safetyOrange);
    for (float ox : {-.62F, .62F})
        b.box(x + ox, y + h - .56F, z, .48F, .18F, .42F, lampColor);
    b.bulb({x, y + h + .25F, z}, lampColor, .58F, beacon ? 12.F : 22.F,
           beacon ? Block::Kind::beacon : Block::Kind::bulb);
}

// Stratified 9-sided faceted Patagonian basalt rock formation (inspired by New Eden's butte(),
// adapted for glacially scoured sheer wet slate, folded ledges, moss cushions, and snow caps).
void basalt_formation(Block &b, Vec3 foot, float width, float depth, float h, unsigned seed,
                      bool solid, int levels, bool snowTop, bool mossyLedges) {
    if (h < 2.F)
        return;
    constexpr int n = 9;
    std::array<Vec3, n> ring{};
    for (int j = 0; j <= levels * 2; ++j) {
        const float t =
            (j & 1) ? (float(j / 2) + .86F) / float(levels) : float(j / 2) / float(levels);
        const float r = (1.F - .28F * t) * ((j & 1) || j == levels * 2 ? .93F : 1.F);
        const float leanX = (rand01(seed + 13u) - .5F) * .16F * t;
        const float leanZ = (rand01(seed + 29u) - .5F) * .14F * t;
        auto old = ring;
        for (int i = 0; i < n; ++i) {
            const float ang = (float(i) + rand01(seed + unsigned(i) * 19u) * .36F) * tau / float(n);
            const Vec3 q = ring_dir(ang);
            const float flute = .78F + .34F * rand01(seed + unsigned(i) * 47u);
            const float strata = .92F + .14F * rand01(seed + unsigned(i) + 173u * unsigned(j));
            const float k = r * flute * strata;
            const float yJit =
                (j == 0 || j == levels * 2)
                    ? 0.F
                    : (rand01(seed + unsigned(7 * i + 23 * j)) - .5F) * .045F / float(levels);
            ring[i] =
                foot + Vec3{width * (k * q.x + leanX), h * (t + yJit), depth * (k * q.z + leanZ)};
        }
        if (j == 0)
            continue;
        const bool ledge = (j & 1) == 0;
        for (int i = 0; i < n; ++i) {
            const int next = (i + 1) % n;
            const float elev = foot.y + h * t;
            Color rock = mix(wetSlate, weatheredGranite,
                             .12F + .42F * t + .28F * rand01(seed + unsigned(17 * j + i)));
            if (ledge) {
                if (snowTop && elev > 175.F)
                    rock = mix(snowShade, snowBright, .55F + .35F * rand01(seed + unsigned(i)));
                else if (mossyLedges && elev > 8.F && elev < 130.F &&
                         (hash(seed + unsigned(i + j * 11)) % 3u != 0u))
                    rock = mix(beechDark, mossGreen, rand01(seed + unsigned(i * 13 + j)));
                else
                    rock = tint(rock, 1.18F);
            } else {
                rock = tint(rock, .76F + .32F * rand01(seed + unsigned(i * 7 + j * 19)));
            }
            facet(b, old[next], old[i], ring[i], rock, solid);
            facet(b, old[next], ring[i], ring[next], tint(rock, 1.05F), solid);
            if (j == levels * 2) {
                const Color cap =
                    snowTop ? mix(snowShade, snowBright, .6F + .35F * rand01(seed + unsigned(i)))
                    : mossyLedges ? mix(mossGreen, lichenStone, .45F)
                                  : mix(foldedRock, lichenStone, .35F);
                facet(b, lift(foot, h), ring[next], ring[i], cap, solid);
            }
        }
    }
}

void waterfall_curtain(Block &b, Vec3 lip, float width, float drop, float reach, unsigned seed,
                       int ribbonsPerMeter = 2) {
    if (!b.draw)
        return;
    const int count = std::max(6, int(width * float(ribbonsPerMeter)));
    const float dx = width / float(count);
    for (int i = 0; i < count; ++i) {
        const unsigned n = hash(seed + unsigned(i) * 37u);
        const float rSpan = reach * (.72F + .42F * rand01(n));
        const float x = lip.x - width * .5F + (float(i) + .5F) * dx;
        const float wRib = dx * (.72F + .35F * rand01(n + 3u));
        auto pt = [&](int j) {
            const float t = float(j) / 7.F;
            return Vec3{x + std::sin(t * 4.5F + float(i) * .7F) * .35F, lip.y - drop * (t * t),
                        lip.z + t * rSpan};
        };
        const Color baseCol = mix(glacierIce, waterFoam, .42F + .52F * rand01(n + 7u));
        const Vec3 off = east * (wRib * .5F);
        for (int j = 0; j < 7; ++j) {
            const Vec3 a = pt(j), c = pt(j + 1);
            const Color cTop = j == 0 ? snowBright : mix(baseCol, waterFoam, float(j) * .11F);
            const Color cBot = mix(baseCol, waterFoam, float(j + 1) * .12F);
            b.quad(c - off, c + off, a + off, a - off, cBot, cTop);
        }
        // Whitewater plunge splash blocks at the base of the fall.
        const Vec3 foot = pt(7);
        const float splashR = .45F + rand01(n + 11u) * .95F;
        b.box(foot.x, foot.y, foot.z, splashR, .35F + rand01(n + 15u) * .65F, splashR, waterFoam);
    }
}

// Drooping pale-olive Patagonian lichen beards (Old Man's Beard / Usnea) hanging from branches.
void lichen_drape(Block &b, Vec3 root, float lengthMeters, unsigned seed) {
    if (!b.draw)
        return;
    const int segs = std::max(2, int(lengthMeters * 3.5F));
    Vec3 prev = root;
    for (int k = 1; k <= segs; ++k) {
        const unsigned n = hash(seed + unsigned(k) * 29u);
        const float w = .14F * (1.F - float(k) / float(segs + 2));
        const Vec3 next =
            prev + Vec3{(rand01(n) - .5F) * .10F, -.28F, (rand01(n + 1u) - .5F) * .10F};
        const Color c = mix(paleLichen, mossGreen, rand01(n + 2u) * .28F);
        b.bar(prev, next, w, c);
        prev = next;
    }
}

void patagonian_beech(Block &b, Vec3 base, float h, float leanYaw, unsigned seed,
                      bool solidTrunk = true, bool denseCanopy = true) {
    const Vec3 lean{std::cos(leanYaw), 0.F, std::sin(leanYaw)};
    // Splayed gnarled buttress roots gripping the basalt/soil + mossy collar.
    if (b.draw) {
        b.box(base.x, base.y - .15F, base.z, h * .22F, .38F, h * .20F, mossGreen);
        for (int r = 0; r < 5; ++r) {
            const float a = float(r) * (tau / 5.F) + rand01(seed + unsigned(r) * 17u) * .45F;
            const Vec3 dir = ring_dir(a);
            const Vec3 knee = base + dir * (h * .11F) + up * (h * .08F);
            const Vec3 toe = base + dir * (h * .24F) - up * .22F;
            b.bar(base + up * (h * .14F), knee, h * .055F, beechBark);
            b.bar(knee, toe, h * .038F, tint(beechBark, .82F));
            b.box(knee.x, knee.y - .08F, knee.z, .45F, .24F, .45F, mossGreen);
        }
    }

    // Crooked 4-segment gnarled main trunk leaning out of the Patagonian westerly gale.
    Vec3 cur = base;
    Vec3 fork = base;
    for (int s = 0; s < 4; ++s) {
        const unsigned sn = hash(seed + unsigned(s) * 61u);
        const float segH = h * (s == 0 ? .16F : s == 1 ? .18F : s == 2 ? .17F : .14F);
        const float bend = h * (s == 0 ? .04F : s == 1 ? .09F : s == 2 ? .12F : .07F);
        const Vec3 twist{(rand01(sn) - .5F) * h * .045F, 0.F, (rand01(sn + 1u) - .5F) * h * .045F};
        const Vec3 next = cur + lean * bend + up * segH + twist;
        const float thick = h * (.088F - float(s) * .014F);
        b.bar(cur, next, thick, s % 2 ? beechBark : barkLight, solidTrunk);
        if (b.draw && s >= 1) {
            const Vec3 barkPos = cur + (next - cur) * .5F - lean * (thick * .48F);
            b.box(barkPos.x, barkPos.y, barkPos.z, thick * .45F, segH * .55F, thick * .45F,
                  mossGreen);
            if (denseCanopy)
                lichen_drape(b, barkPos - up * .2F, .65F + rand01(sn + 5u) * .75F, sn + 9u);
        }
        if (s == 1)
            fork = next;
        cur = next;
    }
    if (!b.draw)
        return;

    const int limbs = denseCanopy ? 10 : 6;
    const int leavesPerLimb = denseCanopy ? 9 : 5;
    for (int i = 0; i < limbs; ++i) {
        const unsigned n = hash(seed + unsigned(i) * 117u);
        const float a = float(i) * 2.39996F + float(seed % 23u) * .42F;
        const float t = float(i) / float(std::max(1, limbs - 1));
        const Vec3 radial = ring_dir(a);
        const Vec3 origin = (i < 4) ? fork : cur;
        const Vec3 elbow = origin + radial * (h * (.11F + .07F * rand01(n))) + lean * (h * .08F) +
                           up * (h * (.05F + .16F * t));
        const Vec3 tip = origin +
                         radial * (h * (.29F - .16F * t * t) * (.75F + .45F * rand01(n + 1u))) +
                         lean * (h * .16F) + up * (h * (.18F + .24F * t + .07F * rand01(n + 2u)));
        b.bar(origin, elbow, h * .036F, beechBark);
        b.bar(elbow, tip, h * .022F, barkLight);
        if (denseCanopy && (i % 3 == 0))
            lichen_drape(b, elbow, .85F + rand01(n + 4u) * .65F, n + 77u);

        const float r = h * (.105F + .055F * rand01(n + 3u));
        b.box(tip.x, tip.y - r * .42F, tip.z, r * 2.1F, r * .72F, r * 1.95F,
              mix(beechDark, beechMid, .30F + .35F * t));
        for (int k = 0; k < leavesPerLimb; ++k) {
            const unsigned m = n + unsigned(k) * 19u;
            const float ring = float(k) * 2.39996F + a;
            const Vec3 offset = ring_dir(ring);
            const Vec3 p = tip + offset * (r * (.44F + .62F * rand01(m))) +
                           up * (r * (rand01(m + 1u) - .35F) * .65F);
            const float sz = r * (.46F + .52F * rand01(m + 2u));
            const Color col =
                mix(beechMid, (k % 3 == 0) ? beechSun : beechBright, .25F + .68F * rand01(m + 3u));
            b.box(p.x, p.y - sz * .24F, p.z, sz * 1.15F, sz * .58F, sz * 1.05F,
                  tint(col, .78F + .22F * t + .12F * float(k & 1)));
            // Crisp protruding sunlit leaf tips.
            const Vec3 leafTip = p + offset * (sz * .52F);
            b.box(leafTip.x, leafTip.y + sz * .16F, leafTip.z, sz * .36F, sz * .26F, sz * .34F,
                  col);
        }
    }
}
} // namespace fjord
} // namespace
