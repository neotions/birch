// The track bed was driven down when the ring cracked. The concourse still
// carries heavy traffic above it, with a clear space between the two floors.
constexpr Color travertine{.83F, .77F, .66F}, ivory{.96F, .93F, .86F}, copper{.63F, .36F, .19F},
    lacquer{.38F, .115F, .09F}, soot{.078F, .083F, .106F}, deepBlue{.075F, .16F, .23F},
    tungsten{1.F, .69F, .31F}, apricot{1.F, .52F, .23F}, tram{1.F, .64F, .055F};

void ribbon(Block &b, Vec3 a, Vec3 end, float width, Color paint) {
    const auto side = normalized(cross(end - a, up)) * (width * .5F);
    b.quad(a + side, end + side, end - side, a - side, paint, paint);
}

// Unlike a solid terrain ramp, a bridge has a walkable underside passage.
void span_deck(Block &b, Vec3 a, Vec3 end, float width, float thick, Color c, bool steps = false) {
    const auto side = normalized(cross(end - a, up)) * (width * .5F);
    const auto down = up * thick;
    b.quad(a + side, end + side, end - side, a - side, c, c, true, !steps);
    b.quad(a - side - down, end - side - down, end + side - down, a + side - down, iron, basalt,
           true);
    for (float sign : sides) {
        const auto f = a + side * sign, g = end + side * sign;
        b.quad(f - down, g - down, g, f, basalt, c, true);
        const auto t = sign > 0 ? end : a;
        b.quad(t - side - down, t + side - down, t + side, t, iron, stone, true);
    }
    if (steps) {
        const int count = std::max(1, int(std::ceil(std::abs(a.y - end.y) / .23F)));
        for (int i = 0; i < count; ++i) {
            const Vec3 p = a + (end - a) * (float(i) / count),
                       q = a + (end - a) * (float(i + 1) / count);
            const Vec3 r{q.x, p.y, q.z};
            b.quad(p + side, r + side, r - side, p - side, travertine, ivory);
            b.quad(r - side, r + side, q + side, q - side, copper, oak);
            ribbon(b, p + up * .016F, p + (r - p) * .12F + up * .016F, width - .18F, honey);
        }
    }
}
void baluster(Block &b, Vec3 a, Vec3 end, Color metal = copper) {
    b.bar(a + up * .15F, end + up * .15F, .28F, metal, true);
    b.bar(a + up * 1.1F, end + up * 1.1F, .135F, metal, true);
    b.bar(a + up * .99F, end + up * .99F, .06F, honey);
    const int count = int(length(end - a) / 2.4F) + 1;
    for (int i = 0; i <= count; ++i) {
        const Vec3 p = a + (end - a) * (float(i) / count);
        b.bar(p, p + up * 1.1F, .105F, metal);
    }
}
void gallery_stair(Block &b, Vec3 a, Vec3 end, float width) {
    span_deck(b, a, end, width, .57F, travertine, true);
    Vec3 edge = normalized(cross(end - a, up)) * (width * .5F - .15F);
    for (float sign : sides)
        baluster(b, a + edge * sign, end + edge * sign);
}

// Inlaid paving changes scale and colour at the line between
// the glazed departures floor, the tunnels and the apron.
void paving(Block &b, Vec3 a, Vec3 end, float width, Color c, float pitch) {
    if (!b.draw)
        return;
    const Vec3 path = end - a;
    const int runs = std::max(1, int(length(path) / pitch));
    const int cols = std::max(1, int(width / pitch));
    const Vec3 side = normalized(cross(path, up)) * (width / cols);
    for (int i = 0; i < runs; ++i) {
        for (int j = 0; j < cols; ++j) {
            const auto start = a + side * (j + .5F - cols * .5F) + up * .019F;
            const unsigned n = hash(1337 + i * 191 + j * 37);
            const float value = .915F + float(n % 25) * .005F;
            ribbon(b, start + path * ((i + .008F) / runs), start + path * ((i + .992F) / runs),
                   width / cols - .033F, tint(c, value * (j == 0 || j == cols - 1 ? .78F : 1.F)));
        }
    }
}
void foundations(Block &b) {
    for (float s : sides) {
        const float left = s < 0 ? -47.F : 22.F, right = s < 0 ? -22.F : 47.F;
        if (s < 0) {
            ramp_z(b, -150, 150, -94, -47, 9, 9, -20, stone);
            paving(b, {-150, 9, -70.5F}, {150, 9, -70.5F}, 47, travertine, 3);
        } else {
            ramp_z(b, -150, 150, 47, 74, -9, -9, -20, iron);
            paving(b, {-150, -9, 60.5F}, {150, -9, 60.5F}, 27, iron, 4);
        }
        for (float f : sides) {
            const float l = f < 0 ? -150.F : 8.F, r = f < 0 ? -8.F : 150.F;
            ramp_z(b, l, r, left, right, grade(left), grade(right), -21, iron);
            paving(b, {(l + r) * .5F, grade(left), left}, {(l + r) * .5F, grade(right), right},
                   r - l, s < 0 ? stone : iron, 3.2F);
        }
        const float begin = s < 0 ? 9.F : -8.F;
        const float end = s < 0 ? -8.F : -9.F;
        ramp_z(b, -8, 8, left, right, begin, end, -21, coal);
        paving(b, {0, begin, left}, {0, end, right}, 16, s < 0 ? travertine : deepBlue, 2.5F);
        for (float x : {-70.F, 70.F}) {
            for (float f : sides) {
                const Vec3 a{x + f * 6.7F, grade(left) + .075F, left},
                    q{x + f * 6.7F, grade(right) + .075F, right};
                ribbon(b, a, q, .26F, honey);
                for (int k = 0; k < 18; ++k) {
                    const auto p = a + (q - a) * (float(k) / 18.F) + east * (f * .53F);
                    ribbon(b, p, p + (q - a) * .018F, .47F, ivory);
                }
            }
        }
    }
    constexpr float joints[]{-150, -56, -32, 25, 49, 150};
    for (int i = 0; i < 5; ++i) {
        const float l = joints[i], r = joints[i + 1];
        ramp_x(b, l, r, -22, 22, cut(l), cut(r), -21, i == 0 || i == 4 ? stone : coal);
        paving(b, {l, cut(l), 0}, {r, cut(r), 0}, 44, i == 0 || i == 4 ? travertine : iron, 2.4F);
        // Rails terminate at the torn coupling. Brass wayfinding inlay points
        // towards the steps up from the otherwise cool blue maintenance cut.
        for (float z : {-18.5F, -7.5F, -3.6F, -1.2F, 1.2F, 3.6F, 19.F}) {
            const Vec3 a{l, cut(l) + .06F, z}, q{r, cut(r) + .06F, z};
            ribbon(b, a, q, .36F, basalt);
            ribbon(b, a + up * .012F, q + up * .012F, .13F, z < -5 ? ice : brass);
        }
    }
    constexpr float segments[]{-56, -50, -20, 15, 45, 49};
    for (int i = 0; i < 5; ++i) {
        const float l = segments[i], r = segments[i + 1];
        const Vec3 a{l, orbital::viaduct(l), 13}, q{r, orbital::viaduct(r), 13};
        span_deck(b, a, q, 18, 1.1F, stone);
        paving(b, a, q, 18, ivory, 2.25F);
        for (float s : sides) {
            const auto trim = north * (s * 8.87F);
            b.bar(a + trim - up * .75F, q + trim - up * .75F, .48F, copper);
            b.bar(a + trim - up * .44F, q + trim - up * .44F, .18F, tungsten);
            for (float dz : {6.5F, 6.81F})
                ribbon(b, a + north * (s * dz) + up * .06F, q + north * (s * dz) + up * .06F, .13F,
                       copper);
        }
    }
    for (float x : {-32.F, -16.F, 0.F, 16.F, 32.F}) {
        const float roof = orbital::viaduct(x), y = cut(x);
        for (float z : {6.F, 20.F}) {
            b.box(x, y, z, 1.78F, roof - y - .6F, 1.95F, iron, true);
            b.box(x, y, z, 2.51F, 1.4F, 2.6F, coal, true);
            b.box(x, y + 1.4F, z, 2.54F, .19F, 2.62F, vermilion);
            b.box(x, y + 1.7F, z, 1.85F, 3.1F, 2.F, deepBlue);
            for (float f : sides) {
                b.bar({x, y + 3, z}, {x + f * 4, orbital::viaduct(x + f * 4) - 1, z}, .65F, iron,
                      true);
                b.box(x + f * .93F, y + 2, z, .1F, 2.5F, .24F, ice);
            }
        }
        b.box(x, roof - 1.52F, 13, 1, .53F, 17, basalt);
        b.box(x, roof - 1.55F, 13, .48F, .14F, 10, ice);
        b.bulb({x, y + 5.4F, 12}, ice, .17F, 13);
    }
    b.box(-33, -11, -22.1F, 50, 11, .2F, deepBlue, true);
    b.box(30, -11, -22.1F, 44, 11, .2F, deepBlue, true);
    for (float s : sides)
        b.box(s * 31.5F, -11, 22.13F, 47, 11, .26F, iron, true);
    // Service stairs from the central underpass to the northern arcade.
    gallery_stair(b, {-1, -8, -19.7F}, {-16, 0, -19.7F}, 3.6F);
    b.box(-18, -.62F, -20, 4, .62F, 4.2F, stone, true);
    for (float side : sides) {
        const float x = side * 33;
        gallery_stair(b, {x, 0, -22}, {x, 10, -40}, 4.9F);
        b.box(x, 9.37F, -43.5F, 5, .63F, 7, ivory, true);
    }
}

// Window bands, overhead baggage cages, fluted kick plates and the
// dislodged pantograph all rotate with the passenger floor.
void coach(Block &b, bool cab) {
    constexpr Color rubberSeal{.04F, .048F, .063F}, seatRed{.57F, .135F, .106F};
    b.box(0, -.55F, 0, 26, .55F, 5.6F, rubberSeal, true);
    b.box(0, -.055F, 0, 25.98F, .08F, 5.41F, oak);
    b.box(0, .024F, 0, 25.95F, .018F, 1.86F, deepBlue);
    b.box(0, 4.48F, 0, 26, .38F, 5.65F, tram, true);
    b.box(0, 4.86F, 0, 25.86F, .31F, 4.92F, stone, true);
    for (float s : sides) {
        b.box(0, -.4F, s * 2.81F, 26, .44F, .14F, ivory);
        b.box(0, 4.06F, s * 2.62F, 26, .54F, .44F, tram, true);
        b.box(0, 4.05F, s * 2.86F, 26, .11F, .07F, honey);
        b.box(0, 4.36F, s * 1.24F, 25.9F, .14F, .22F, tungsten);
        b.box(0, .03F, s * 1.06F, 25.6F, .03F, .075F, honey);
        for (int i = -1; i <= 1; ++i) {
            const auto x = i * 9.66F;
            b.box(x, 0, s * 2.63F, 6.45F, 1.76F, .38F, tram, true);
            b.box(x, .61F, s * 2.84F, 6.45F, .25F, .09F, soot);
            b.box(x, 1.76F, s * 2.65F, 6.45F, 2.32F, .32F, rubberSeal, true);
            // An impact has powdered the glass around the second door.
            for (int j = -1; j <= 1; ++j) {
                const auto dx = x + 2.04F * j;
                b.panel({dx, 1.9F, s * 2.83F}, north * s, 1.87F, 2.F, glass, deepBlue);
                b.panel({dx, 3.52F, s * 2.85F}, north * s, 1.87F, .31F, azure, glass);
                b.panel({dx, 1.88F, s * 2.48F}, north * (-s), 1.86F, 2, solar, glass);
                if ((i + 2 * j + (cab ? 1 : 0)) % 3 == 0) {
                    const Vec3 hit{dx + .17F, 2.5F, s * 2.88F};
                    for (int k = 0; k < 9; ++k) {
                        const auto n = hash(k * 43 + int(x + 30));
                        const float t = k * .698F;
                        const Vec3 line{std::cos(t), std::sin(t), 0};
                        const auto splinter = hit + line * (.16F + (n % 6) * .056F);
                        b.bar(hit, splinter, .033F, porcelain);
                        b.bar(splinter, hit + line * (.45F + (n % 5) * .052F) + east * .16F, .019F,
                              foam);
                    }
                }
                b.box(dx, 1.19F, s * 2.846F, 1.94F, .045F, .05F, honey);
                b.box(dx, .07F, s * 1.89F, 1.78F, .45F, 1.04F, basalt, true);
                b.box(dx, .52F, s * 1.89F, 1.79F, .21F, 1.05F, cab ? azure : seatRed, true);
                b.box(dx, .73F, s * 2.21F, 1.8F, 1.F, .3F, cab ? azure : seatRed, true);
                b.box(dx, 1.48F, s * 2.04F, 1.27F, .23F, .09F, ivory);
                b.box(dx, 3.54F, s * 1.87F, .075F, .94F, .06F, iron);
            }
            b.box(x, 3.49F, s * 2, 6.38F, .11F, 1.07F, stone, true);
            b.box(x, 3.55F, s * 1.46F, 6.4F, .09F, .07F, copper);
            for (float f : sides) {
                b.box(x + f * 3.2F, .03F, s * 2.59F, .14F, 4.1F, .52F, tram, true);
                b.box(x + f * 3.08F, .06F, s * 1.6F, .09F, 3.5F, .09F, honey);
            }
        }
        for (float f : sides) {
            b.box(f * 4.83F, -.18F, s * 2.88F, 3.12F, .19F, .56F, stone, true);
            b.box(f * 4.83F, 0, s * 3.02F, 3, .044F, .13F, tungsten);
            for (int k = 0; k < 6; ++k)
                b.box(f * 4.83F + .34F * k - .91F, 4.17F, s * 2.87F, .19F, .16F, .05F, vermilion);
            b.box(s * 12.87F, 0, f * 1.97F, .25F, 4.5F, 1.71F, tram, true);
            b.box(s * 13.02F, 1.61F, f * 1.97F, .12F, 2.46F, 1.45F, rubberSeal, true);
            b.box(s * 13.08F, 1.74F, f * 1.97F, .063F, 2.17F, 1.28F, solar);
            b.box(s * 13.05F, 1.19F, f * 1.94F, .16F, .25F, .91F, foam);
            b.glow({s * 13.16F, 1.31F, f * 1.94F}, east * s, .94F, .22F, cab ? foam : vermilion);
        }
        b.box(s * 9, -1.17F, 0, 4.1F, .7F, 4.36F, soot, true);
        b.box(s * 9, -1.04F, 0, 4.43F, .23F, 4.47F, iron);
        b.box(s * 7, 5.17F, 0, 5.2F, .42F, 3.45F, iron, true);
        for (int k = 0; k < 11; ++k)
            b.box(s * (5 + k * .39F), 5.57F, 0, .24F, .13F, 3.15F, basalt);
        b.bulb({s * 7, 3.88F, 0}, cab ? tungsten : apricot, .18F, 6);
    }
    for (int i = 0; i < 8; ++i)
        b.box(0, -.83F + i * .071F, 0, 8 + i * .05F, .046F, 3 + i * .12F, iron);
    if (cab) {
        for (float f : sides) {
            b.bar({-2, 5.27F, f}, {1, 6.9F, f}, .15F, soot);
            b.bar({1, 6.9F, f}, {-1.3F, 7.27F, f}, .14F, copper);
        }
        b.box(-1.3F, 7.24F, 0, .14F, .13F, 3.7F, iron);
    }
}

// Anchor the endpoints of each coach at its couplings. The aisle itself is
// a climbable incline from the flooded track to the torn eastern balcony.
void wreck(Block &b) {
    const Vec3 hinge{-2, 2.1F, -.44F};
    const auto car = [&](Vec3 end, bool cab) {
        const Vec3 line = normalized((end - hinge) * (cab ? 1.F : -1.F));
        const float tilt = std::asin(line.y), yaw = std::atan2(line.z, line.x);
        const Vec3 center = hinge + line * (cab ? 13.F : -13.F);
        place(b, center, yaw, tilt, [&] { coach(b, cab); });
        return hinge + line * (cab ? 26.F : -26.F);
    };
    const auto low = car({-26, -7.82F, -4.85F}, false);
    const auto high = car({23, 10.15F, .58F}, true);
    span_deck(b, low - east * 3 - up * (low.y + 8), low + east * .16F, 2.7F, .44F, iron);
    span_deck(b, high - east * .1F, {high.x + 4, 10, high.z}, 3.7F, .38F, stone);
    b.box(high.x + 4, 9.38F, 1, 4, .62F, 5.7F, ivory, true);
    gallery_stair(b, {high.x + 4, 10, 3.8F}, {high.x + 4, orbital::viaduct(high.x + 4), 9.3F},
                  3.2F);
    // The carriage forced a wedge of marble through the old track.
    for (int i = 0; i < 26; ++i) {
        const auto n = hash(i * 93 + 3);
        const auto x = -25 + (n % 201) * .107F;
        const float z = -4.F + .175F * (x + 25) + ((i & 1) ? -1 : 1) * (1.F + (n % 8) * .34F);
        const float h = std::min(6.8F, (x + 26) * .41F) * (.38F + (n % 16) * .036F);
        place(b, {x, -8, z}, float(n % 17) * .932F, float(int(n % 17) - 8) * .065F, [&] {
            b.box(0, -1, 0, 2.1F, h + .93F, 1.85F, i % 3 ? stone : iron, true);
            b.box(0, h - .08F, 0, 2.21F, .15F, 1.96F, travertine);
            b.box(.4F, h, 0, .14F, .54F, .13F, copper);
        });
    }
    b.box(21, -8, 0, 3.7F, 15, 4, iron, true);
    for (float f : sides) {
        b.bar({21, -7, f * 1.42F}, {14, 6, f * 1.42F}, .87F, bronze, true);
        for (int i = 0; i < 6; ++i)
            b.box(21, -7 + i * 2.3F, 0, 4, .4F, 4.34F, stone);
        for (int i = 0; i < 6; ++i) {
            const float x = -3 + i * .41F;
            b.bar({x, -1.F, -2.8F}, {x + f * 1.74F, -4.76F, -3.2F}, .13F,
                  i % 3 == 1 ? vermilion : basalt);
        }
    }
    b.bulb({-2, 1, -3}, apricot, .35F, 10, Block::Kind::beacon);
    // Part of the rear bogie has ripped through the platform. The
    // containment ribs splay out around an exposed battery cassette.
    place(b, {-7.22F, -6.81F, -5.25F}, .24F, .19F, [&] {
        b.box(0, -1.7F, 0, 4.3F, 2.66F, 2, soot, true);
        for (int i = -3; i <= 3; ++i) {
            const float x = i * .56F;
            b.box(x, -.95F, -1.04F, .44F, 1.48F, .16F, i % 2 ? iron : bronze);
            b.box(x, .58F, -1.09F, .38F, .21F, .13F, i % 3 ? honey : vermilion);
            b.bar({x, .56F, -1.13F}, {x + .25F, 1.63F + .23F * (i % 3), -1.35F + i * .22F}, .14F,
                  i % 3 ? basalt : vermilion);
        }
        for (float s : sides) {
            b.bar({2 * s, -1.3F, -1.2F}, {2.3F * s, 2.36F, -1.26F}, .25F, iron, true);
            b.bar({2.3F * s, 2.36F, -1.26F}, {1.41F * s, 3.13F, -1.12F}, .25F, basalt, true);
        }
        b.box(0, -.81F, -1.25F, 4.2F, .28F, .27F, stone, true);
    });
    b.bulb({-7.22F, -4.4F, -6.53F}, {1, .31F, .035F}, .41F, 12, Block::Kind::beacon);
    for (int i = 0; i < 106; ++i) {
        const auto n = hash(i * 71 + 991);
        const float x = -25 + (n % 251) * .118F;
        const float width = (i % 9) * .041F + .07F;
        const float z = -7 + (n % 67) * -.103F;
        place(b, {x, -7.955F, z}, (n % 97) * .067F, 0, [&] {
            b.plane(0, 0, 0, width * 2, width * .84F, i % 5 ? basalt : glass);
            if (i % 3 == 0)
                b.box(0, .007F, 0, width, width * .34F, width * .47F, i % 2 ? stone : brass);
        });
    }
    for (int i = 0; i < 9; ++i) {
        const Vec3 from{-22 + i * 3.F, -7.936F, -7.8F};
        auto p = from;
        for (int j = 0; j < 6; ++j) {
            const auto n = hash(i * 37 + j * 155);
            const Vec3 q = p + Vec3{int(n % 13) * .14F - .9F, 0, -.42F - (n % 31) * .017F};
            ribbon(b, p, q, .34F - j * .048F, soot);
            if (j == 2)
                ribbon(b, p, p + Vec3{-1.56F, 0, -.59F}, .13F, basalt);
            p = q;
        }
    }
    for (int k = 0; k < 22; ++k) {
        const auto n = hash(k * 89);
        const auto x = -44.F + (n % 812) * .1F;
        const auto z = -6.F - (n % 53) * .117F;
        const auto y = cut(x);
        if (x < -31 && z < -8)
            continue;
        place(b, {x, y + .03F, z}, k * .891F, 0, [&] {
            b.box(0, 0, 0, .78F, .29F, .53F, k % 3 == 0 ? plum : k % 3 == 1 ? brass : glass);
            for (float f : sides)
                b.box(f * .22F, .01F, 0, .047F, .31F, .54F, basalt);
            b.box(0, .11F, .31F, .29F, .09F, .07F, oak);
            b.box(-.11F, .3F, .12F, .13F, .02F, .21F, ivory);
            b.plane(.64F, .024F, .41F, .28F, .39F, travertine);
        });
    }
}

// The old civic clock runs from a mechanical escapement inside the vault.
void dial(Block &b, Vec3 face, float s) {
    const auto pixel = [&](float v, float r) {
        return face + Vec3{0, std::cos(v) * r, std::sin(v) * r};
    };
    for (int k = 0; k < 60; ++k) {
        const float a = k * .104719755F;
        b.bar(pixel(a, 4.37F), pixel(a + .104719755F, 4.37F), .32F, copper, true);
        b.bar(pixel(a, 4.05F), pixel(a + .104719755F, 4.05F), .1F, honey);
        b.bar(pixel(a, k % 5 ? 3.7F : 3.28F), pixel(a, 3.88F), k % 5 ? .078F : .2F,
              k % 5 ? ivory : tungsten);
        if (k % 5 == 0)
            b.bar(pixel(a, 1.68F), pixel(a, 2.91F), .1F, bronze);
    }
    b.bar(face + east * (s * .14F), pixel(-s * .89F, 3.5F) + east * (s * .14F), .21F, ivory);
    b.bar(face + east * (s * .14F), pixel(s * 1.72F, 2.35F) + east * (s * .14F), .33F, honey);
    b.bulb(face + east * (s * .35F), tungsten, .46F, 8);
}

void vault(Block &b) {
    // A cracked south arch and two deeply scalloped buttresses frame the impact.
    for (int bay = -3; bay <= 3; ++bay) {
        const float x = bay * 18.F;
        for (float s : sides) {
            const bool hit = s > 0 && (bay == 0 || bay == 1);
            const float y = s < 0 ? cut(x) : (x < -50 || x > 45 ? 0 : orbital::viaduct(x));
            const float z = s * 20.8F;
            if (std::abs(bay) > 0) {
                b.box(x, y, z, 2.35F, 20.5F - y, 2.2F, ivory, true);
                b.box(x, y, z, 2.78F, 2.2F, 2.82F, granite, true);
                b.box(x, y + 1.91F, z, 2.8F, .21F, 2.86F, copper);
                for (float f : sides) {
                    b.box(x + f * .88F, y + 1.97F, z - s * 1.12F, .22F, 18.4F - y, .17F, copper);
                    b.box(x + f * .57F, y + 2, z - s * 1.12F, .065F, 18.3F - y, .13F, brass);
                }
                b.box(x, y + 2, z - s * 1.12F, .79F, 18.6F - y, .13F, soot);
                for (float h = y + 2.2F; h < 19; h += 3.42F) {
                    b.box(x, h, z - s * 1.21F, .27F, 2.41F, .065F, tungsten);
                    b.glow({x, h + 1.2F, z - s * 1.28F}, north * (-s), .19F, 2.28F, tungsten);
                }
            } else if (!hit) {
                b.bar({x, 10, z}, {x, 20, z}, 2.3F, ivory, true);
            }
            const auto arch = [&](int j) {
                const float a = j * std::numbers::pi_v<float> / 24;
                return Vec3{x, 19.8F + 15.5F * std::sin(a), s * 20.8F * std::cos(a)};
            };
            for (int j = 0; j < 12; ++j) {
                auto a = arch(j), q = arch(j + 1);
                if (hit && j > (bay == 0 ? 2 : 5))
                    break;
                const Vec3 inward = normalized(Vec3{0, -(a.y - 19.8F), -a.z});
                b.bar(a, q, 2.34F, ivory, true);
                b.bar(a + inward * 1.04F, q + inward * 1.04F, 1.36F, bronze);
                b.bar(a + inward * 1.74F, q + inward * 1.74F, .18F, honey);
                for (float dx : {-.92F, .92F})
                    b.bar(a + east * dx + inward * 1.18F, q + east * dx + inward * 1.18F, .16F,
                          basalt);
                if (bay == 3)
                    continue;
                if (s > 0 && bay >= -1 && bay <= 1 && j > 3)
                    continue;
                b.bar(a, a + east * 18, .22F, bronze);
                if (j == 3 || j == 8) {
                    b.bar(a + inward * .47F, a + inward * .47F + east * 18, .38F, basalt, true);
                    b.bar(a + inward * .68F, a + inward * .68F + east * 18, .14F, tram);
                }
                for (float dx : {3.F, 6.F, 9.F, 12.F, 15.F})
                    b.bar(a + east * dx, q + east * dx, dx == 9 ? .39F : .115F,
                          dx == 9 ? bronze : iron);
            }
        }
    }
    for (int i = 0; i < 5; ++i) {
        Vec3 last{-18, 28, 15};
        for (int j = 1; j <= 22; ++j) {
            const float t = j / 22.F;
            Vec3 p{-18 + 54 * t, 28 + t * 3 - (8 + i * 1.16F) * std::sin(t * 3.141593F),
                   15 - 6 * t + i * .48F};
            b.bar(last, p, i == 3 ? .23F : .105F, i == 3 ? vermilion : soot);
            last = p;
        }
    }
    // A double-sided station clock above the west crossing.
    for (float s : sides) {
        b.bar({-39, 35, s * 2}, {-39, 27, s * 2}, .21F, bronze);
        dial(b, {-39 + .24F * s, 25.7F, 0}, s);
    }
    b.bar({-39, 34.8F, 0}, {-39, 27.3F, 0}, .8F, copper);
    b.box(-39, 34, -.1F, .81F, .8F, 5, iron);
    b.bar({-39, 35, 0}, {-39, 25, 0}, .18F, iron);
}
#include "heavenfall_concourse.inc"

void station(Block &b) {
    lower_platform(b);
    departures(b);
    vault(b);
    wreck(b);
    // South of the rails a ramp leads from the main street all the way to
    // the roof garden. The opposite stair descends into the trench.
    b.box(-36, -.72F, -20.25F, 40, .72F, 3.5F, travertine, true);
    b.box(32, -.72F, -20.25F, 48, .72F, 3.5F, travertine, true);
    for (float x : {-42.F, -25.F, 15.F, 39.F}) {
        b.box(x, -.39F, -18.47F, 14, .33F, .12F, copper);
        baluster(b, {x - 6, 0, -18.77F}, {x + 6, 0, -18.77F});
    }
    for (float s : sides) {
        const float x = s * 41;
        // Outward-facing ramps to both gallery floors.
        gallery_stair(b, {x + s * 20, 0, s * 18.4F}, {x, 10, s * 18.4F}, 4.1F);
        b.box(x, 9.28F, s * 19.75F, 6, .72F, 6.5F, travertine, true);
    }
    for (float s : sides) {
        for (float h : {10.F, 19.F}) {
            // Stepped balconies give the upper storefronts a view of the
            // ramps while leaving the freight-bound road open to a walker.
            const float z = s * (h > 11 ? 20.F : 21.5F);
            const float depth = h > 11 ? 6.F : 3.8F;
            const float face = z - s * depth * .5F;
            for (int i = -3; i < 3; ++i) {
                const float x = i * 18 + 9.F;
                if ((s > 0 && h < 11 && i >= -2 && i <= 1) || (s > 0 && i == 0))
                    continue;
                b.box(x, h - .7F, z, 18, .7F, depth, ivory, true);
                b.box(x, h - .53F, face, 18, .18F, .18F, bronze);
                b.box(x, h - .32F, face, 18, .065F, .2F, honey);
                if (i != -3 && i != 2) {
                    b.box(x, h, face, 11.8F, .83F, .69F, travertine, true);
                    b.box(x, h + .84F, face, 11.86F, .19F, .74F, copper);
                    b.box(x, h + 1, face, 11.54F, .21F, .58F, pine);
                    for (float f : sides)
                        place(b, {x + f * 3.6F, h + 1.16F, face}, s < 0 ? 0 : 3.14159F, 0,
                              [&] { spill_ivy(b, {0, 0, .36F}, 3, unsigned(100 + x + h + f)); });
                }
            }
        }
    }
    // The glazed transfer hall climbs one storey as it crosses the viaduct.
    const Vec3 entry{-39, 10, -19.8F}, landing{-39, 19, 17.F};
    span_deck(b, entry, landing, 6, .91F, ivory);
    for (float s : sides) {
        const auto side = east * (s * 2.86F);
        const auto start = entry + side, end = landing + side;
        b.bar(start - up * .44F, end - up * .44F, .36F, copper);
        b.bar(start - up * .23F, end - up * .23F, .098F, honey);
        baluster(b, start, end);
        b.bar(start + up * 4.32F, end + up * 4.32F, .27F, copper);
        for (int j = 0; j <= 12; ++j) {
            const auto p = start + (end - start) * (j / 12.F);
            b.bar(p, p + up * 4.32F, .18F, iron, true);
            b.bar(p + up * 4.32F, p - side + up * 5.21F, .22F, ivory, true);
        }
    }
    b.bar(entry + up * 5.21F, landing + up * 5.21F, .41F, alabaster, true);
    // Fractured upper span, with a gap that can be jumped or grappled.
    for (float s : sides) {
        const float x = s < 0 ? 12.F : 14.F;
        b.box(x, 18.18F, s * 12.4F, 7, .82F, 16.8F, stone, true);
        for (float f : sides)
            baluster(b, {x + f * 3.34F, 19, s * 5}, {x + f * 3.34F, 19, s * 17});
        for (int i = 0; i < 12; ++i) {
            float dx = x - 3 + i * .53F;
            b.bar({dx, 18.44F, s * 5},
                  {dx + .3F, 17.7F + float(i % 3) * .49F, s * (2.25F + .3F * (i % 5))}, .19F,
                  i % 3 ? iron : brass);
        }
        b.bulb({x, 18.3F, s * 3.87F}, vermilion, .34F, 10, Block::Kind::beacon);
    }
}
