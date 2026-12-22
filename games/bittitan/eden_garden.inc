// Alternating hubs halve the span of the glass without a vertical mullion
// grid. The pressure test in eden.hpp uses these same two planes per bay.
void glasshouse(Block &b, Block &windows) {
    constexpr float arc = circle / eden::sectors;
    const auto point = [](int i, int j) {
        const auto rib = eden::ribs[j];
        return raised(spoke((i + .5F * j - .5F) * arc) * (eden::gate * eden::secant * rib.scale),
                      rib.y);
    };
    for (int i = 0; i < eden::sectors; ++i) {
        for (int j = 0; j < static_cast<int>(eden::ribs.size()) - 1; ++j) {
            auto a = point(i, j), c = point(i + 1, j), d = point(i, j + 1), e = point(i + 1, j + 1);
            auto glassTile = [&](Vec3 p, Vec3 q, Vec3 r, int parity) {
                Color hue = parity % 3 == 0 ? Color{.40F, .75F, .82F, .13F}
                                            : Color{.33F, .72F, .80F, .115F};
                facet(windows, p, r, q, hue, true);
                facet(windows, raised(p, -.18F), raised(q, -.18F), raised(r, -.18F), hue, true);
            };
            glassTile(a, c, d, i + j);
            if (j < 5)
                glassTile(c, e, d, i + j + 1);
            b.bar(a, c, j ? .34F : .75F, milk);
            b.bar(a, d, .43F, foam);
            b.bar(c, d, .43F, foam);
            b.drum(raised(a, -.39F), .65F, .78F, porcelain, false, 6);
            b.drum(raised(a, .39F), .32F, .16F, amber, false, 6);
            if (!j)
                b.bulb(raised(a, -.65F), foam, .56F, 10);
        }
        auto normal = spoke(i * arc), tangent = cross(normal, up);
        Vec3 p = normal * eden::gate - tangent * eden::half,
             q = normal * eden::gate + tangent * eden::half;
        if (i % 10 == 0) {
            pane(windows, p, q, raised(q, 15), raised(p, 15), {.04F, .7F, .96F, .31F}, false);
            for (int k = 0; k < 16; ++k)
                b.bar(raised(p, k * .96F + .16F), raised(q, k * .96F + .16F), .026F, ice);
            for (float face : {-1.F, 1.F}) {
                auto offset = normal * (face * 2.2F);
                b.bar(raised(p + offset, 15), raised(q + offset, 15), 2.1F, amber, true);
                b.bar(raised(p + offset, 16.16F), raised(q + offset, 16.16F), .46F, navy);
                b.bar(raised(p + offset, 13.83F), raised(q + offset, 13.83F), .25F, ice);
                for (float s : {-1.F, 1.F}) {
                    auto v = normal * eden::gate + tangent * (s * eden::half) + offset;
                    b.box(v.x, 0, v.z, 4.5F, 15, 1.95F, amber, true);
                    b.box(v.x, 0, v.z, 5, 2.2F, 2.48F, iron, true);
                    b.bar(raised(v, 11.7F), raised(v - tangent * (s * 3.3F), 15), 1.55F, amber,
                          true);
                    b.bar(raised(v - tangent * s, 1), raised(v - tangent * s, 12), .28F, ice);
                    for (int j = 0; j < 5; ++j)
                        b.box(v.x, 2.7F + j * .57F, v.z, 4.62F, .21F, 1.3F, iron);
                    b.bulb(raised(v, 12), ice, 1.15F, 18);
                }
            }
            continue;
        }
        // A faceted, battered plinth with a continuous recessed observation
        // gallery. Segment the two skins identically so corners meet.
        auto shell = [&](float bottom, float top, float r, float s, Color col,
                         bool collision = false) {
            Vec3 a = raised(p * (1 + r / 66), bottom), c = raised(q * (1 + r / 66), bottom);
            Vec3 d = raised(q * (1 + s / 66), top), e = raised(p * (1 + s / 66), top);
            b.quad(c, a, e, d, tint(col, .78F), col, collision);
        };
        shell(0, 1.6F, 4, 4, iron, true);
        shell(1.6F, 6, 4, 2.4F, porcelain, true);
        shell(6, 10, 2.4F, 1.7F, navy, true);
        shell(10, 14, 1.7F, .75F, milk, true);
        shell(14, 15, .75F, 0, foam, true);
        b.quad(p, q, raised(q, 15), raised(p, 15), stone, milk, true);
        for (float h : {1.5F, 5.8F, 10.F, 14.F}) {
            float r = h > 12 ? .9F : h > 7 ? 2.F : h > 3 ? 2.6F : 4.1F;
            b.bar(raised(p * (1 + r / 66), h), raised(q * (1 + r / 66), h), .35F,
                  h < 2 ? amber : milk);
        }
        b.bar(raised(p, 8), raised(q, 8), 4.F, navy);
        for (int j = -3; j <= 3; ++j) {
            auto v = normal * 66 + tangent * (j * 3.F);
            b.bar(raised(v - normal * 2, 6), raised(v - normal * 2, 10), .14F, iron);
            b.bar(raised(v + normal * 2.4F, 6), raised(v + normal * 1.7F, 10), .12F, iron);
        }
        b.bar(raised(p - normal * 2, 5.98F), raised(q - normal * 2, 5.98F), .35F, amber);
        b.bar(p, raised(p, 15), 1.4F, milk, true);
        if (i % 2 == 0) {
            for (float s : {-.73F, .73F}) {
                auto v = normal * 71 + tangent * s;
                auto elbow = raised(v - normal * 2.6F, 14);
                duct(b, v, elbow, .56F, stone, true);
                duct(b, elbow, raised(v - normal * 4, 15.4F), .57F, porcelain);
                duct(b, raised(v - normal * 4, 15.4F), raised(v - normal * 7, 15.4F), .57F, stone);
                for (float t : {.14F, .65F})
                    b.drum(v + (elbow - v) * t, .75F, .46F, amber, false, 8);
            }
        } else {
            b.bar(normal * 71, raised(normal * 67.4F, 14.6F), 1.95F, amber, true);
            b.bar(normal * 61, raised(normal * 65, 14.8F), 1.32F, porcelain, true);
            b.bar(raised(normal * 61.5F, 4), raised(normal * 64, 13.6F), .46F, amber);
            b.bulb(raised(normal * 60, 8), foam, .62F, 13);
        }
    }
    b.drum({0, 59, 0}, 3.3F, .54F, porcelain);
    b.drum({0, 59.54F, 0}, 2.15F, .42F, amber);
}
// Layered branches and staggered leaf masses leave windows of sky under
// the canopy. Only the trunk and the lower forks obstruct movement.
void canopy(Block &b, Vec3 p, float r, float h, Color color, unsigned seed) {
    if (!b.draw)
        return;
    for (int i = 0; i < 9; ++i) {
        auto a = spoke(circle * i / 9), c = spoke(circle * (i + 1) / 9);
        auto edge = [&](Vec3 v, int k) {
            return p + v * (r * (.78F + .33F * noise(seed + k % 9)));
        };
        Vec3 u = edge(a, i), v = edge(c, i + 1), l = raised(p, h * .64F);
        auto m = l + (u - p) * .74F, n = l + (v - p) * .74F;
        auto col = tint(color, .82F + .26F * noise(seed + i));
        facet(b, raised(p, -h * .33F), u, v, tint(col, .63F));
        b.quad(v, u, m, n, tint(col, .83F), col);
        facet(b, n, m, raised(p, h * .88F), tint(col, 1.23F));
    }
}
void tree(Block &b, Vec3 p, float h, unsigned seed, bool ancient = false) {
    constexpr Color bark{.405F, .235F, .135F};
    float r = h * (ancient ? .078F : .046F);
    auto elbow = raised(p, h * .36F) + east * (r * .51F);
    duct(b, p, elbow, r, bark, true);
    duct(b, elbow, raised(p, h * .76F), r * .72F, bark, true);
    int count = ancient ? 12 : 6;
    for (int i = 0; i < count; ++i) {
        const float t = i / float(count);
        auto dir = spoke(i * 2.4F + seed);
        auto knee = raised(elbow, h * (t * .28F + .07F)) + dir * (h * (.22F - .10F * t));
        auto tip = raised(knee, h * (.09F + .18F * t)) + dir * (h * (.17F - .13F * t));
        b.bar(raised(elbow, t * h * .21F), knee, r * .86F, bark, ancient);
        b.bar(knee, tip, r * .53F, bark);
        if (ancient) {
            b.bar(raised(p, 2), p + dir * 5.4F, 1.25F, bark);
            auto shoot = raised(knee, 4) + cross(dir, up) * 5;
            b.bar(knee, shoot, .78F, oak);
            canopy(b, shoot, h * .157F, h * .105F, leaf, seed + i);
        }
        Color c = mix(Color{.065F, .345F, .15F}, Color{.62F, .79F, .14F},
                      t * .6F + .38F * noise(seed + i));
        canopy(b, tip, h * (.16F + .088F * noise(seed + i + 21)), h * .178F, c, seed + i * 7);
        if (ancient || !(i % 3))
            canopy(b, raised(tip, h * .085F) + dir * (h * .12F), h * .114F, h * .12F,
                   tint(c, 1.18F), seed + i);
    }
}
void flowers(Block &b, Vec3 p, int n, unsigned seed) {
    for (int i = 0; i < n; ++i) {
        const Vec3 v = p + spoke(i * 2.4F) * (noise(seed + i) * 2.4F);
        float h = .31F + .78F * noise(seed + i * 3);
        b.box(v.x, p.y, v.z, .68F, h, .66F, i % 2 ? leaf : pine);
        if (i % 3)
            b.box(v.x, p.y + h, v.z, .36F, .34F, .39F,
                  i % 4 == 1   ? amber
                  : i % 4 == 2 ? foam
                               : vermilion);
    }
}
void garden(Block &b, Block &windows) {
    glasshouse(b, windows);
    b.drum({0, .002F, 0}, 66.4F, .017F, grass, false, 80);
    // Along the central walk the paving flares out to form two arrival
    // plazas, then winds around the pool and the terraced orchard.
    band(b, {0, .041F, 0}, 46, 55, 0, circle, milk, 72);
    auto path = [](float x) { return Vec3{x, .06F, 1.65F * std::sin(x * .11635528F)}; };
    for (int i = 0; i < 36; ++i) {
        auto a = path(-54 + i * 3.F), c = path(-51 + i * 3.F);
        auto ribbon = [&](float w, float h, Color color) {
            auto u = raised(a, h), v = raised(c, h);
            b.quad(u + north * w, v + north * w, v - north * w, u - north * w, color, color);
        };
        ribbon(7.1F, 0, milk);
        ribbon(6.51F, .01F, i % 3 ? stone : tint(stone, .965F));
        b.bar(raised(a, .016F) - north * 6.4F, raised(a, .016F) + north * 6.4F, .046F, iron);
    }
    band(b, {0, .045F, 0}, 46.6F, 54.4F, 0, circle, stone, 72);
    for (float s : {-1.F, 1.F}) {
        b.plane(s * 60, .085F, 0, 12, 19.3F, stone);
        for (float t : {-1.F, 1.F}) {
            auto base = Vec3{s * 38, .02F, t * 16};
            b.drum(base, 6.4F, .9F, milk, true);
            b.drum(raised(base, .9F), 6.F, .16F, leaf);
            tree(b, raised(base, 1.06F), 15 + 2 * s + 3 * t, unsigned(8 + s + 3 * t));
            flowers(b, base + Vec3{0, 1.07F, -t * 3}, 10, unsigned(21 + s + t));
            bench(b, s * 38, .04F, t * 8.65F);
        }
    }
    // The old fig stands on a double terrace, with a stepped spillway
    // flowing down into a shallow reflecting pool beside the capture route.
    Vec3 fig{6, 0, -26};
    for (int k = 0; k < 3; ++k) {
        float r = 17.F - k * 3, y = k * 1.55F;
        b.drum(raised(fig, y), r, 1.43F, milk, true, 28);
        b.drum(raised(fig, y + 1.43F), r - .46F, .12F, k == 2 ? leaf : grass, true, 28);
        band(b, raised(fig, y + 1.56F), r - 2.6F, r - 1.2F, 0, circle, tint(leaf, .81F), 28);
        for (int i = 0; i < 4; ++i)
            flowers(b, raised(fig, y + 1.56F) + spoke(i * 1.48F + .27F) * (r - 2), 7, k * 13 + i);
    }
    tree(b, raised(fig, 4.65F), 34, 242, true);
    b.drum({-19, .026F, -23}, 12, .12F, porcelain, false, 28);
    b.drum({-19, .146F, -23}, 11.36F, .04F, pool, false, 28);
    for (int k = 0; k < 3; ++k) {
        float x = -12.F + 3 * k, y = 1.55F * (k + 1);
        b.box(x + 2, y - .54F, -24, 4, .59F, 6, pool, true);
        b.box(x, y - 1.5F, -24, .24F, 1.56F, 6, ice);
        for (int i = -2; i <= 2; ++i)
            b.box(x - .22F, y - 1.51F, -24 + i * 1.12F, .7F, .24F, .86F, foam);
        for (float s : {-1.F, 1.F})
            b.box(x + 2, y - .6F, -24 + s * 3.1F, 4, .85F, .48F, milk, true);
    }
    for (int i = 0; i < 14; ++i)
        b.plane(-24 + noise(i) * 10, .192F, -29 + noise(i + 108) * 12, .88F + noise(i + 231), .11F,
                ice);
    for (int i = 0; i < 12; ++i) {
        float h = std::min(i + 1, 12 - i) * .245F, z = -35.F + i * 2;
        b.box(-20, 0, z, 6, h, 2, porcelain, true);
        for (float s : {-1.F, 1.F})
            b.box(-20 + s * 2.86F, h, z, .29F, .21F, 2, milk);
    }
    for (float s : {-1.F, 1.F})
        for (float t : {-1.F, 1.F})
            railing(b, {-20 + s * 2.8F, .24F, -24 + t * 12}, {-20 + s * 2.8F, 1.69F, -24}, 5);
    for (int row = 0; row < 2; ++row)
        for (int k = -2; k <= 2; ++k) {
            float x = k * 9.F, z = 16.F + row * 12;
            b.box(x, 0, z, 7, 1, 9, porcelain, true);
            b.box(x, 1, z, 6.4F, .08F, 8.4F, oxide);
            for (int j = -2; j <= 2; ++j)
                for (int m = -3; m <= 3; ++m) {
                    Vec3 v{x + j * 1.21F, 1.08F, z + m * 1.13F};
                    float h = .49F + .34F * noise(unsigned(j + 9 * m + k));
                    b.box(v.x, v.y, v.z, .71F, h, .78F, k % 2 ? leaf : grass);
                    b.box(v.x + .18F, v.y + h, v.z, .43F, .35F, .42F,
                          k < 0    ? vermilion
                          : k == 1 ? amber
                                   : leaf);
                }
        }
    // North gallery is reachable by both staircases. Flanking forest leaves
    // a broad circuit under the glazing for the largest chassis.
    b.box(0, 6.42F, -48, 44, .58F, 7, milk, true);
    for (float s : {-1.F, 1.F}) {
        steps(b, s * 19, 0, -31.62F, 7, 5, 1);
        b.box(s * 15, 0, -48, 1.3F, 6.6F, 1.3F, navy, true);
        railing(b, {-15, 7, -48 + 3.34F * s}, {15, 7, -48 + 3.34F * s}, 10);
    }
    for (int i = 0; i < 24; ++i) {
        float a = (i + .5F) * circle / 24;
        if (std::abs(std::sin(a)) < .29F)
            continue;
        auto p = spoke(a) * 58;
        if (i % 3)
            tree(b, p, 12 + noise(137 + i) * 13, i + 87);
        else {
            b.drum(p, .69F, 11, oak, true, 8);
            for (int j = 0; j < 5; ++j)
                canopy(b, raised(p, 4 + j * 3.F), 5.8F - j * .98F, 5.8F, tint(pine, 1 + j * .12F),
                       i);
        }
        flowers(b, p, 7, 21 + i);
    }
    for (int i = -3; i <= 3; ++i) {
        float x = i * 8.F;
        tree(b, {x, 0, 40.F - std::abs(i) * 1.8F}, 12 + noise(7 + i) * 9, i + 73);
        bench(b, i * 4.F, 7, -49);
    }
    for (int i = -4; i <= 4; ++i) {
        float x = i * 11.F;
        for (float s : {-1.F, 1.F}) {
            b.box(x, 0, path(x).z + 7.78F * s, .34F, .94F, .34F, iron);
            b.box(x, .94F, path(x).z + 7.78F * s, .38F, .27F, .38F, milk);
            b.bulb({x, 1.19F, path(x).z + 7.78F * s}, foam, .31F, 7);
        }
    }
}
