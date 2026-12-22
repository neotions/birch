void streetlight(Block &b, Vec3 p, float height = 5) {
    b.box(p.x, p.y, p.z, .65F, .73F, .65F, iron, true);
    b.bar(p, raised(p, height), .22F, iron);
    b.box(p.x, p.y + height - .4F, p.z, .55F, .5F, .55F, amber);
    b.box(p.x, p.y + height, p.z, .69F, .8F, .69F, milk);
    b.box(p.x, p.y + height + .8F, p.z, .8F, .14F, .8F, navy);
    b.bulb(raised(p, height + .36F), {1, .77F, .41F}, .77F, 16, Block::Kind::street);
}
void crate(Block &b, Vec3 p, float r, Color c) {
    b.box(p.x, p.y, p.z, r * 1.36F, r, r, iron, true);
    b.box(p.x, p.y + r * .11F, p.z, r * 1.39F, .76F * r, r * 1.04F, c);
    for (float s : {-1.F, 1.F})
        b.box(p.x + s * .47F * r, p.y, p.z, .13F * r, r * 1.045F, 1.08F * r, stone);
    b.box(p.x, p.y + r * .51F, p.z, .36F * r, r * .19F, r * 1.05F, milk);
}
void lane(Block &b, Vec3 a, Vec3 c, bool solid = false) {
    auto delta = c - a;
    delta.y = 0;
    Vec3 side = normalized(cross(delta, up));
    auto strip = [&](float offset, float w, float h, Color col, bool physical = false) {
        auto p = raised(a + side * (offset + w * .5F), h),
             q = raised(a + side * (offset - w * .5F), h);
        b.quad(p, p + (c - a), q + (c - a), q, col, col, physical);
    };
    strip(0, 28, 0, stone, solid);
    strip(0, 21, .036F, asphalt);
    for (float s : {-1.F, 1.F}) {
        strip(s * .23F, .15F, .064F, amber);
        strip(s * 10, .21F, .066F, foam);
        strip(s * 10.65F, .34F, .075F, milk);
        strip(s * 13.8F, .39F, .075F, porcelain);
        int n = std::max(1, int(length(delta) / 8));
        for (int k = 0; k < n; ++k)
            b.bar(raised(a + (c - a) * ((k + .25F) / n) + side * (s * 5.2F), .059F),
                  raised(a + (c - a) * ((k + .75F) / n) + side * (s * 5.2F), .059F), .14F, foam);
    }
}
// All strips meet on the same section line. This keeps the camber, road
// markings and collision deck together even at a bend in a graded span.
void course_panel(Block &b, Vec3 a, Vec3 c, Vec3 across, int n, bool bridge = false) {
    if (cross(across, c - a).y < 0)
        across = across * -1;
    const auto stripe = [&](float l, float r, float h, Color col, bool solid = false) {
        Vec3 u = raised(a + across * l, h), v = raised(a + across * r, h);
        b.quad(u, v, v + (c - a), u + (c - a), col, col, solid);
    };
    stripe(-14, 14, 0, stone, bridge);
    stripe(-10.6F, 10.6F, .046F, asphalt);
    for (float s : {-1.F, 1.F}) {
        float k = s * 10.32F;
        stripe(k - .115F, k + .115F, .09F, foam);
        stripe(k - .11F - s * 10.05F, k + .11F - s * 10.05F, .082F, amber);
        stripe(k - .16F + s * .56F, k + .16F + s * .56F, .095F, milk);
        auto mid = a + across * (5 * s);
        b.bar(raised(mid + (c - a) * .23F, .06F), raised(mid + (c - a) * .77F, .06F), .12F, milk);
        auto u = a + across * (14 * s), v = c + across * (14 * s);
        b.bar(raised(u, .09F), raised(v, .09F), .2F, porcelain);
        if (!bridge)
            continue;
        pane(b, u, v, raised(v, -2.5F), raised(u, -2.5F), porcelain);
        b.bar(raised(u, -2.27F), raised(v, -2.27F), .52F, navy);
        b.bar(raised(u, .39F), raised(v, .39F), .69F, milk);
        railing(b, u, v, 2, 1.6F);
        for (float h : {-1.08F, -2.28F}) {
            auto delta = across * (s * .64F) + up * h;
            duct(b, u + delta, v + delta, .51F, h < -2 ? stone : iron);
        }
        if (n % 2 == 0)
            b.box(u.x, u.y - 2.98F, u.z, 1.48F, 3.71F, 2.53F, n % 4 ? iron : amber);
        if (n % 4 == 0)
            streetlight(b, u - across * s, 4);
    }
    if (bridge)
        stripe(14, -14, -2.5F, iron, true);
}
void viaduct(Block &b, float side) {
    auto point = [&](int i) {
        float x = side * (120 + 8 * i);
        return Vec3{x, eden::grade(x, 0), eden::bridge_z(x)};
    };
    for (int i = 0; i < 16; ++i)
        course_panel(b, point(i), point(i + 1), north, i, true);
    for (int i : {4, 8, 12}) {
        auto p = point(i);
        for (float s : {-1.F, 1.F}) {
            auto u = p + north * (s * 8);
            b.box(u.x, -51, u.z, 5, u.y + 46, 5, porcelain, true);
            b.box(u.x, -48, u.z, 8, 25, 8, iron, true);
            b.box(u.x, -23, u.z, 8, 2, 8, amber, true);
            for (float t : {-1.F, 1.F})
                b.bar(raised(u, -14), raised(point(i + int(t)) + north * (s * 8), -4), 3, stone,
                      true);
            b.box(u.x, u.y - 9, u.z, 5.7F, .64F, 5.7F, navy);
        }
        b.box(p.x, p.y - 5.7F, p.z, 7, 3.2F, 29, milk, true);
        b.box(p.x, p.y - 5.8F, p.z, 4.4F, .7F, 30, navy);
    }
}
// A cargo tractor with independent wheel pods and two swappable tanks.
void tender(Block &b, Vec3 p, Color paint) {
    float x = p.x, y = p.y, z = p.z;
    b.box(x, y + .64F, z, 6.7F, .92F, 3.1F, iron, true);
    b.box(x, y + 1.56F, z, 7.7F, .49F, 3.6F, paint, true);
    b.box(x - 2.55F, y + 2.05F, z, 2.56F, 1.79F, 3.57F, milk, true);
    b.box(x - 2.71F, y + 2.57F, z, 2.41F, .97F, 3.67F, navy);
    b.box(x - 2.55F, y + 3.84F, z, 2.86F, .22F, 3.83F, paint);
    for (float s : {-1.F, 1.F}) {
        b.box(x - 3.92F, y + 1.54F, z + s * 1.1F, .25F, .42F, .74F, foam);
        for (int j = -1; j <= 1; ++j) {
            auto hub = p + Vec3{j * 2.6F, .88F, 1.39F * s};
            duct(b, hub, hub + north * s * .87F, .88F, coal);
            b.box(hub.x, y + .37F, z + s * 2.22F, 1, .99F, .16F, stone);
            b.box(hub.x, y + .62F, z + s * 2.3F, .52F, .51F, .18F, iron);
        }
        b.drum({x + 1.7F, y + 2.05F, z + s * .83F}, .8F, 1.8F, stone, true, 8);
        b.drum({x + 1.7F, y + 3.3F, z + s * .83F}, .83F, .32F, amber, false, 8);
    }
}
void terraces(Block &b) {
    // A continuous climb from the apartments' rear exit to the crew quarters.
    auto walk = [&](float z, float t, float y) {
        b.box(-91, y - .52F, (z + t) / 2, 5, .52F, z - t, milk, true);
        for (float s : {-1.F, 1.F})
            railing(b, {-91 + s * 2.5F, y, z}, {-91 + s * 2.5F, y, t}, 3);
    };
    walk(-77, -82, 6);
    walk(-98.56F, -102.44F, 15);
    walk(-119, -123, 24);
    for (int j = 0; j < 2; ++j) {
        float z = -82 - j * 20.44F, y = 6 + j * 9.F;
        for (int i = 0; i < 36; ++i) {
            float v = z - (i + .5F) * .46F;
            b.box(-91, y + i * .25F - .28F, v, 5, .53F, .46F, i % 6 ? porcelain : stone, true);
            if (i % 6 == 0)
                b.box(-91, y + i * .25F + .22F, v + .23F, 5, .05F, .08F, amber);
        }
        for (float s : {-1.F, 1.F}) {
            Vec3 p{-91 + s * 2.5F, y, z}, q = p + Vec3{0, 9, -16.56F};
            railing(b, p, q, 7);
            b.bar(raised(p, -.38F), raised(q, -.38F), .65F, navy, true);
        }
    }
    b.box(-91, 0, -100, 3, 14.48F, 3, iron, true);
    b.box(-91, 13.4F, -100, 5, 1, 3, amber);
    for (float s : {-1.F, 1.F}) {
        float x = -104 + s * 14.5F;
        b.box(x, 0, -38.1F, 8, 1, 2.3F, milk, true);
        b.box(x, 1, -38.1F, 7.54F, .13F, 1.96F, oxide);
        for (int i = 0; i < 5; ++i) {
            b.box(x + i * 1.5F - 3, 1.13F, -38.1F, 1.2F, .63F, 1.34F, i % 2 ? grass : leaf);
            b.box(x + i * 1.5F - 3, 1.76F, -38.1F, .5F, .36F, .49F, i % 2 ? vermilion : amber);
        }
        streetlight(b, {x, 0, -34});
        b.box(-104 + s * 3, 0, -26.9F, .53F, 1.4F, .53F, iron);
        b.bulb({-104 + s * 3, 1.48F, -26.9F}, amber, .42F, 7);
        for (int j = 0; j < 3; ++j)
            crate(b, {-119 + j * 2.6F, 0, -31 + s * 1.65F}, 1.52F, j == 1 ? amber : navy);
    }
    for (int j = 0; j < 6; ++j)
        b.plane(-104, .022F, -26 + j * 2.F, 8, 1.93F, j % 2 ? stone : porcelain);
}
void district(Block &b) {
    terraces(b);
    // Stone-faced planting troughs and cable vaults follow the ring. The
    // inner walk runs between those bays and the main gate buttresses.
    for (int i = 0; i < 32; ++i) {
        float a = (i + .5F) * circle / 32;
        auto dir = spoke(a), tangent = cross(dir, up);
        if (std::abs(dir.z) < .22F || std::abs(dir.x) < .24F)
            continue;
        Vec3 p = dir * 95;
        if ((p.x < -61 && std::abs(p.z) > 36) || (p.x > 80 && p.z > 26))
            continue;
        b.bar(p - tangent * 6 + up * .47F, p + tangent * 6 + up * .47F, 1.F, porcelain, true);
        for (int k = -5; k <= 5; ++k) {
            Vec3 q = p + tangent * float(k);
            b.box(q.x, .97F, q.z, .91F, .42F + noise(17 * i + k) * .7F, .93F, k % 3 ? leaf : pine);
            if (k % 3 == 0)
                b.box(q.x, 1.54F, q.z, .56F, .37F, .55F, i % 2 ? amber : vermilion);
        }
    }
    for (float s : {-1.F, 1.F})
        for (float t : {-1.F, 1.F}) {
            Vec3 p{s * 71, 0, t * 15};
            crate(b, p, 1.6F, porcelain);
            crate(b, p + Vec3{s * 2.5F, 0, -t * 1.4F}, 1.35F, amber);
            for (int k = 0; k < 4; ++k) {
                Vec3 v{s * (69 + k * 1.3F), 0, t * 10};
                b.drum(v, .29F, 1.35F, iron, true, 8);
                b.drum(raised(v, 1.05F), .32F, .42F, amber, false, 8);
            }
            // The same maintenance pipe can be followed from the viaduct
            // along the cut and down to the collection drums below.
            auto foot = Vec3{s * 120, 0, t * 30};
            b.box(foot.x, -4, t * 31, 3.6F, 5.4F, 5, iron);
            b.box(foot.x, 1.4F, t * 31, 3.83F, .42F, 5.27F, amber);
            for (int k = 0; k < 2; ++k) {
                auto a = foot + north * (t * k * 2.F), c = a + east * (s * 15) + up * 2;
                duct(b, a, c, 1.F, stone);
                duct(b, c, raised(c, -43), 1.F, porcelain);
                b.drum(raised(c, -46), 1.25F, 7, iron);
                b.drum(raised(c, -.56F), 1.13F, 1.47F, stone);
                b.drum(c - up * 1.5F, 1.2F, 1, amber);
            }
        }
    tender(b, {-119, 0, 22}, amber);
    tender(b, {115, 0, -21}, porcelain);
    tender(b, {-279, 28, 45}, amber);
    tender(b, {295, 28, -47}, mint);
    // Oval arrival courts and the tram loop. Keep the junctions clear of
    // street furniture at both cuttings and at the field thresholds.
    band(b, {0, .012F, 0}, 67, 98, 0, circle, stone, 100);
    band(b, {0, .024F, 0}, 74, 92, 0, circle, asphalt, 100);
    for (float r : {73.6F, 74.6F, 91.4F, 92.4F})
        band(b, {0, .038F, 0}, r, r + .23F, 0, circle, foam, 100);
    for (int j = 0; j < 64; ++j) {
        float a = circle * j / 64;
        auto v = spoke(a);
        if (std::abs(v.z) < .19F)
            continue;
        band(b, {0, .046F, 0}, 82.9F, 83.2F, a, a + .057F, milk, 2);
        if (j % 3 == 0)
            streetlight(b, v * 72.7F);
    }
    for (float s : {-1.F, 1.F}) {
        viaduct(b, s);
        lane(b, {s * 94, .014F, 0}, {s * 120, .014F, 0});
        b.plane(s * 80, .049F, 0, 28, 19, asphalt);
        for (int j = -6; j <= 6; ++j)
            b.plane(s * 92, .064F, j * 1.49F, 3, .64F, milk);
        lane(b, {s * 248, 28.017F, 0}, {s * 410, 28.017F, 0});
        for (float t : {-1.F, 1.F}) {
            streetlight(b, {s * 94, 0, t * 12});
            const float base = eden::grade(352, t * 288);
            float stop = t < 0 ? -88.F : 112.F;
            lane(b, {s * 312, base + .013F, t * 288}, {stop + s * 32, base + .013F, t * 288});
            // Winding switchbacks on the two outer shoulders.
            auto shoulder = [&](float d) {
                float x = eden::flank_x(s, t * d);
                return Vec3{x, eden::grade(x, t * d) + .02F, t * d};
            };
            for (int j = 0; j < 31; ++j) {
                auto u = shoulder(j * 8.F);
                course_panel(b, u, shoulder((j + 1) * 8.F), east, j);
                if (j % 5 == 2 && j > 10)
                    streetlight(b, u + east * (s * 13));
            }
            Vec3 turn{s * 312, base + .02F, t * 248};
            float start = s < 0 ? circle * .5F : 0.F;
            for (auto [l, r, col, h] : {std::tuple{26.F, 54.F, stone, 0.F},
                                        {29.4F, 50.6F, asphalt, .046F},
                                        {29.6F, 29.85F, milk, .073F},
                                        {50.F, 50.25F, milk, .073F},
                                        {39.8F, 40.2F, amber, .073F}}) {
                float angle = start + s * t * circle * .25F;
                band(b, raised(turn, h), l, r, std::min(start, angle), std::max(start, angle), col,
                     12);
            }
            for (int j = 0; j < 5; ++j) {
                float x = s * (52 + j * 56.F);
                if (std::abs(x - stop) < 42)
                    continue;
                streetlight(b, {x, base, t * 302});
                if (j % 2) {
                    crate(b, {x, base, t * 270}, 3.1F, navy);
                    crate(b, {x + 5, base, t * 270}, 2.4F, amber);
                }
            }
            if (s * t > 0) {
                // A and E branch off the arrival road, with a second
                // entrance from the outer bypass.
                float z = s < 0 ? -58.F : 65.F;
                lane(b, {s * 288, 28.035F, 0}, {s * 288, 28.035F, z - s * 30});
                lane(b, {s * 352, 28.04F, z}, {s * 317, 28.04F, z});
                continue;
            }
            streetlight(b, {s * 265, 28, t * 18});
            b.plane(s * 284, 28.011F, t * 39, 67, 47, stone);
            for (int i = 0; i < 6; ++i) {
                b.plane(s * (260 + i * 9), 28.04F, t * 42, .16F, 26, amber);
                crate(b, {s * (261 + i * 5), 28, t * 55}, 3.1F, i % 2 ? stone : navy);
            }
            railing(b, {s * 250, 28, t * 30}, {s * 250, 28, t * 58}, 8);
            streetlight(b, {s * 252, 28, t * 57});
        }
        // The two middle streets meet the end roads away from the flags.
        auto spine = [&](float d) {
            return Vec3{eden::spine_x(s * d), eden::grade(0, s * d) + .019F, s * d};
        };
        for (int j = 12; j < 36; ++j) {
            auto p = spine(j * 8.F);
            course_panel(b, p, spine((j + 1) * 8.F), east, j);
            if (j % 4 == 2)
                streetlight(b, p + east * ((j % 8 == 2 ? -1.F : 1.F) * 13));
        }
        b.plane(0, .064F, s * 95, 20, 7, asphalt);
    }
}
// The berth is a serviceable survey lander. Successive octagonal bulkheads
// define its cutaway nose, pressure hull, cockpit and engine collar.
void lander(Block &b, Vec3 root) {
    auto forward = normalized(Vec3{.53F, 0, .85F}), right = cross(forward, up);
    auto at = [&](float l, float h, float w) { return root + forward * l + right * w + up * h; };
    struct Frame {
        float l, low, high, w;
    };
    constexpr Frame hull[] = {{-23, 4.3F, 6.3F, 3.6F},  {-19, 3.6F, 9.3F, 5.4F},
                              {-13, 3.5F, 12.4F, 6.2F}, {-6, 3.5F, 12.4F, 6.2F},
                              {-5, 3.5F, 11.4F, 6.2F},  {11, 3.5F, 11.4F, 6.2F},
                              {12, 3.3F, 11.8F, 6.7F},  {14, 3.3F, 11.8F, 6.7F},
                              {15, 3.5F, 11.4F, 6.3F},  {19, 3.9F, 10.7F, 5.9F}};
    std::array<Vec3, 8> prev{};
    for (int i = 0; i < 10; ++i) {
        auto [l, a, c, w] = hull[i];
        std::array<Vec3, 8> p{{at(l, a, w - 1.4F), at(l, a + 1, w), at(l, c - 1.4F, w),
                               at(l, c, w - 1.6F), at(l, c, -w + 1.6F), at(l, c - 1.4F, -w),
                               at(l, a + 1, -w), at(l, a, -w + 1.4F)}};
        for (int j = 0; j < 8; ++j) {
            int k = (j + 1) % 8;
            Color paint = i == 7             ? amber
                          : i == 8           ? iron
                          : j == 7           ? coal
                          : j == 0 || j == 6 ? stone
                                             : milk;
            if ((i == 1 || i == 2) && (j >= 2 && j <= 4))
                paint = navy;
            if (i)
                pane(b, p[j], p[k], prev[k], prev[j], paint);
            if (!i || i == 9) {
                facet(b, p[j], p[k], at(l, (a + c) / 2, 0), iron, true, i == 0);
                facet(b, p[k], p[j], at(l, (a + c) / 2, 0), iron, true, i == 9);
            }
            if (i < 9)
                b.bar(p[j], p[k], i == 1 ? .31F : .11F, i < 3 ? milk : stone);
        }
        prev = p;
    }
    for (float s : {-1.F, 1.F}) {
        for (float l : {-13.F, 12.F}) {
            auto hip = at(l, 5.5F, s * 5), toe = at(l, 1, s * 9);
            b.bar(hip, toe, 1.8F, iron, true);
            b.bar(hip + forward * 1.53F, toe, .58F, stone);
            b.box(toe.x, root.y, toe.z, 4.5F, .52F, 4.5F, amber, true);
            b.box(toe.x, root.y + .52F, toe.z, 3, 1.15F, 3, iron, true);
        }
        for (float h : {5.F, 8.8F}) {
            duct(b, at(19, h, s * 3), at(22, h, s * 3), 1.88F, iron, true);
            duct(b, at(21, h, s * 3), at(22, h, s * 3), 1.95F, amber);
        }
        b.bar(at(-23, 6.3F, 1.4F * s), at(-13, 12.45F, 2 * s), .29F, milk);
        b.bar(at(-11, 5.2F, 6.23F * s), at(11, 5.2F, 6.23F * s), .53F, amber);
        for (int i = -2; i <= 2; ++i) {
            float l = i * 3.F;
            b.bar(at(l, 6.2F, 6.22F * s), at(l, 9, 6.22F * s), .14F, stone);
            b.bar(at(l, 7.6F, 6.25F * s), at(l + 2, 7.6F, 6.25F * s), .79F,
                  i < 0 ? navy : porcelain);
        }
    }
}
void array_row(Block &b, float x, float y, float z, int count) {
    for (int i = 0; i < count; ++i) {
        Vec3 p{x + i * 25, y, z};
        b.box(p.x, y - 1, z, 3, 6, 1.6F, iron, true);
        auto a = p + Vec3{0, 2, -6}, c = p + Vec3{0, 8, 6};
        pane(b, a - east * 11, c - east * 11, c + east * 11, a + east * 11, solar);
        for (int j = -3; j <= 3; ++j)
            b.bar(a + east * (j * 3.6F), c + east * (j * 3.6F), .13F, porcelain);
        for (int j = 0; j < 5; ++j) {
            auto u = a + (c - a) * (j * .25F);
            b.bar(u - east * 11, u + east * 11, .12F, stone);
        }
    }
}
void landings(Block &b) {
    b.box(-99, -1.9F, 86, 62, 1.94F, 58, stone, true);
    b.plane(-99, .062F, 86, 53, 54, asphalt);
    band(b, {-99, .085F, 86}, 23, 23.5F, 0, circle, amber, 44);
    lander(b, {-99, .04F, 86});
    for (float s : {-1.F, 1.F}) {
        for (int j = -2; j <= 2; ++j) {
            b.plane(-99 + s * 25, .09F, 86 + j * 10.F, 2.44F, .5F, foam);
            b.plane(-99 + j * 10.F, .09F, 86 + s * 25, .5F, 2.44F, amber);
            b.box(-99 + s * 29, .04F, 86 + j * 12.F, 1.3F, .42F, .85F, amber);
            b.bulb({-99 + s * 29, .56F, 86 + j * 12.F}, ice, .56F, 8);
        }
        streetlight(b, {-99 + s * 28, .04F, 112});
        crate(b, {-99 + s * 24, .04F, 63}, 2.73F, porcelain);
    }
    b.plane(-109, .024F, 36, 17, 42, asphalt);
    for (int i = 0; i < 5; ++i)
        b.plane(-109, .053F, 19.F + 8 * i, .18F, 4, milk);
    for (float s : {-1.F, 1.F}) {
        for (int i = 0; i < 8; ++i) {
            float x = -100 + i * 4.F;
            b.box(x, .05F, 86 + 28 * s, 3.8F, .46F, .84F, milk);
            if (i % 2)
                b.box(x, .51F, 86 + 28 * s, 1.6F, .04F, .78F, amber);
        }
        for (int i = 0; i < 3; ++i)
            crate(b, {-121 + i * 3.F, .05F, 86 + s * 24}, 1.74F, i % 2 ? navy : porcelain);
    }
    for (float s : {-1.F, 1.F})
        b.plane(-109 + s * 7, .047F, 36, .18F, 42, amber);
    for (int i = 0; i < 3; ++i)
        for (float s : {-1.F, 1.F}) {
            float z = 328 + i * 22.F;
            array_row(b, s < 0 ? -228.F : 78.F, -18, z, 7);
        }
    for (int j = 0; j < 3; ++j) {
        float z = 167.F + j * 25;
        for (int i = 0; i < 4; ++i) {
            float x = -118.F - i * 26;
            float y = ground(x, z);
            b.box(x, y - 11, z, 23, 11, 15, oxide, true);
            array_row(b, x, y, z, 1);
        }
    }
}
