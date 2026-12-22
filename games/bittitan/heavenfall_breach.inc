// Freight. The broken back of a docked courier now bridges the two sides
// of the rupture. Its heat shield is the high road, the empty hold a third
// way through the fight beneath it.
namespace drydock {
constexpr Color ceramic{.89F, .92F, .97F}, gunmetal{.14F, .19F, .26F}, rescue{1.F, .39F, .055F},
    zinc{.53F, .62F, .73F}, insulation{1.F, .71F, .19F}, warning{1, .09F, .035F},
    copper{.63F, .29F, .08F}, black{.047F, .06F, .09F};

void heat_shield(Block &b) {
    // Each panel lies within one linear segment of the analytic hull profile.
    // Keep the underside open for the loading bay, with a solid closure at each end.
    const auto at = [](float x, float z, float lift = 0.F) {
        return Vec3{x, orbital::hull(x) + lift, z};
    };
    const auto strip = [&](float l, float r, float z, float w, Color paint, float lift) {
        b.quad(at(l, z + w, lift), at(r, z + w, lift), at(r, z, lift), at(l, z, lift), paint,
               paint);
    };
    for (int i = -25; i < 25; ++i) {
        const float x = 6.F * i;
        b.quad(at(x, 94), at(x + 6, 94), at(x + 6, 74), at(x, 74), black, black, true);
        const float bottom = x >= -48 && x < 60 ? 1.25F : 0.F;
        if (bottom > 0)
            b.quad(at(x, 74, -bottom), at(x + 6, 74, -bottom), at(x + 6, 94, -bottom),
                   at(x, 94, -bottom), iron, gunmetal, true);
        for (float z : {74.F, 94.F}) {
            const float l = z == 74 ? x + 6 : x, r = z == 74 ? x : x + 6;
            const float y = bottom > 0 ? orbital::hull(l) - bottom : -15;
            const float h = bottom > 0 ? orbital::hull(r) - bottom : -15;
            b.quad({l, y, z}, {r, h, z}, at(r, z), at(l, z), gunmetal, zinc, true);
        }
        if (!b.draw)
            continue;
        // White thermal tiles, graphite radiators and long recessed access panels.
        const bool heat = x >= -78 && x < 90;
        for (int j = 0; j < 5; ++j) {
            const float z = 74.F + j * 4;
            const auto n = hash((i + 25) * 31 + j);
            const auto finish =
                heat ? mix(ceramic, zinc, (n % 9) * .055F) : mix(iron, gunmetal, .08F * (n % 8));
            strip(x + .04F, x + 5.96F, z + .04F, 3.92F, finish, .014F);
            for (float offset : {.17F, 5.76F}) {
                strip(x + offset, x + offset + .09F, z + .2F, .29F, iron, .03F);
                strip(x + offset, x + offset + .09F, z + 3.53F, .14F, gunmetal, .03F);
            }
            if (n % 7 == 0) {
                strip(x + 1, x + 4.8F, z + 1, 1.9F, gunmetal, .03F);
                for (int k = 0; k < 12; ++k)
                    strip(x + 1.1F + k * .31F, x + 1.24F + k * .31F, z + 1.09F, 1.72F, zinc, .05F);
            } else if (n % 4 == 1) {
                strip(x + .35F, x + 1.52F, z + .35F, .38F, iron, .03F);
                strip(x + .35F, x + .97F, z + .87F, .12F, rescue, .03F);
            }
        }
        strip(x, x + 6, 74.26F, .42F, rescue, .062F);
        strip(x, x + 6, 86.45F, .64F, amber, .062F);
        strip(x, x + 6, 87.19F, .1F, gunmetal, .062F);
        strip(x + .4F, x + 4.8F, 92.4F, .22F, ceramic, .062F);
        if (x >= -78 && x < 90) {
            b.bar(at(x, 74, -.57F), at(x + 6, 74, -.57F), .56F, basalt);
            b.bar(at(x + .2F, 73.75F, -.57F), at(x + 5.8F, 73.75F, -.57F), .16F,
                  (i % 6) ? honey : warning);
        }
    }
    b.box(6, -10, 84, 108, 1, 20, gunmetal, true);
    for (float x : {-48.F, 60.F})
        b.box(x, -9, 84, .48F, orbital::hull(x) + 8.7F, 20, basalt, true);
    // The bay has intact loading ribs on the west and a sheared open starboard side.
    for (int i = -4; i <= 5; ++i) {
        const float x = i * 10.F;
        const float h = orbital::hull(x) - 1.46F;
        for (float z : {76.F, 92.F}) {
            if (z < 80 && (i == -4 || i == 5 || i == 1))
                continue;
            b.box(x, -9, z, 1.33F, h + 9.35F, 1.5F, iron, true);
            b.box(x, -9, z, 1.7F, 1.42F, 1.8F, black, true);
            b.box(x, -7.58F, z, 1.72F, .31F, 1.82F, rescue);
            b.box(x, -6.8F, z - .77F, .21F, 2.88F, .1F, ice);
            b.bar({x, h - 2.4F, z}, {x, h, z + (z < 80 ? 3 : -3)}, .9F, stone, true);
        }
        b.box(x, h - .37F, 84, 1, .7F, 18, iron, true);
        b.box(x, h - .4F, 84, .48F, .12F, 6, ice);
        b.bulb({x, h - .6F, 84}, ice, .36F, 12);
        for (float k : {78.F, 89.F}) {
            b.plane(x, -8.985F, k, 9.8F, .38F, black);
            b.plane(x, -8.97F, k, 9.8F, .16F, zinc);
        }
        if (i < 0 || i > 2) {
            b.box(x, -9, 93, 10, 2, 1.4F, iron, true);
            b.box(x, -7, 93, 10, .3F, 1.5F, zinc, true);
            b.box(x, h - 1.4F, 93, 10, 1.53F, 1.6F, gunmetal, true);
            for (float dx : {-3.F, 3.F})
                b.bar({x + dx, -7, 93}, {x + dx * .7F, h - 1.4F, 93}, .63F, stone, true);
        }
        b.bulb({x, -7.11F, 93}, warning, .21F, 6, Block::Kind::beacon);
    }
    // Inner cargo mezzanine and the low ramp accessible from either end.
    b.box(-4, -3.5F, 89, 36, .7F, 8, zinc, true);
    for (float x : {-21.F, 12.F}) {
        b.box(x, -9, 86, 1.52F, 5.6F, 1.52F, iron, true);
        b.box(x, -9, 92, 1.52F, 5.6F, 1.52F, iron, true);
    }
    ramp_x(b, -36, -22, 87, 91, -9, -2.8F, -9.1F, iron);
    ramp_x(b, 14, 28, 87, 91, -2.8F, -9, -9.1F, iron);
    b.box(-4, -2.8F, 92.6F, 36, 1, .36F, gunmetal, true);
    b.box(-4, -1.8F, 92.6F, 36, .11F, .39F, amber);
    b.box(-4, -3.24F, 84.96F, 36, .21F, .14F, ice);
    for (float x : {-18.F, -10.F, 4.F, 9.F}) {
        b.box(x, -2.8F, 85.4F, 4, 1, .64F, iron, true);
        b.bulb({x, -3.94F, 85.4F}, ice, .24F, 7);
    }
    // The cut-off nose and pressure hatch break shots down the hold.
    cargo(b, -31, -9, 81.7F, azure, 6, 3.5F, 3.7F);
    cargo(b, 22, -9, 79.3F, basalt, 8, 2.8F, 4);
    cargo(b, -5, -9, 85, plum, 6, 3.9F, 6);
    for (int k = 0; k < 4; ++k)
        b.drum({-3.F + (k % 2) * 1.44F, -2.8F, 87.F + (k / 2) * 1.44F}, .66F, 2.3F,
               k ? amber : vermilion, true);
}

// A ramp with anti-slip treads over one smooth walkable collision plane.
void boarding_ramp(Block &b, float start, float end) {
    const float top = orbital::hull(end);
    ramp_x(b, start, end, 66, 72, -9, top, -9.2F, iron);
    b.box(end, -9, 73, 4, top + 8.2F, 2, iron, true);
    b.quad({end - 2, orbital::hull(end - 2), 74}, {end + 2, orbital::hull(end + 2), 74},
           {end + 2, top, 72}, {end - 2, top, 72}, zinc, iron, true);
    b.box(end + 1.7F, -9, 69, 3.4F, top + 9, 6, iron, true);
    for (int j = 0; j < 28; ++j) {
        const float t = j / 28.F;
        const float x = std::lerp(start, end, t), y = std::lerp(-9.F, top, t);
        b.box(x, y + .04F, 69, .16F, .063F, 5.85F, j % 7 ? zinc : amber);
    }
    for (float z : {66.F, 72.F}) {
        for (int j = 0; j <= 6; ++j) {
            const float t = j / 6.F;
            b.box(std::lerp(start, end, t), std::lerp(-9.F, top, t), z, .21F, 1.26F, .21F, iron,
                  true);
        }
        b.bar({start, -7.77F, z}, {end, top + 1.23F, z}, .18F, amber, true);
        b.bar({start, -8.4F, z}, {end, top + .6F, z}, .14F, zinc, true);
        b.bar({start, -9, z}, {end, top, z}, .35F, basalt, true);
    }
}

void hull_access(Block &b) {
    boarding_ramp(b, -66, -42);
    boarding_ramp(b, 27, 51);
    // Torn antenna trunk and two rows of cut-down radiator fins make
    // the high road weave from one side of the striped deck to the other.
    for (const auto p : std::array{Vec3{-36, 0, 76.3F}, Vec3{29, 0, 90.F}, Vec3{59, 0, 76.4F},
                                   Vec3{-68, 0, 90.F}}) {
        const float x = p.x, z = p.z;
        b.box(x, orbital::hull(x) - 1.35F, z, 7, 3.7F, 3.6F, gunmetal, true);
        b.box(x, orbital::hull(x) + 2.35F, z, 6.9F, .41F, 3.5F, ceramic, true);
        for (int j = -2; j <= 2; ++j) {
            b.box(x + j * 1.2F, orbital::hull(x) + .7F, z, .8F, 1.45F, 3.7F, iron);
            b.box(x + j * 1.2F, orbital::hull(x) + 1.65F, z, .74F, .23F, 3.76F, ice);
        }
    }
    place(b, {29, orbital::hull(29) + 2.76F, 90}, .24F, .27F, [&] {
        for (float f : sides) {
            b.bar({f * 1.9F, -.48F, 0}, {f * .8F, 8, 0}, .58F, stone, true);
            for (int j = 0; j < 3; ++j)
                b.bar({f * (1.9F - j * .36F), j * 2.56F, 0},
                      {-f * (1.54F - j * .36F), (j + 1) * 2.56F, 0}, .22F, zinc);
        }
        b.box(0, 7.6F, 0, 3, 1.58F, 2, basalt, true);
        b.bar({0, 9, 0}, {0, 13, 0}, .13F, zinc);
        b.bulb({0, 13, 0}, warning, .36F, 8, Block::Kind::beacon);
    });
}

// The heavy-lift head stalled halfway through a rescue transfer. The angled
// boom is a playable catwalk. Its hanging cabin gives pilots cover above the crown.
void lifter(Block &b) {
    constexpr Vec3 foot{-10, -9, 68};
    const auto leg = [&](float s) {
        const float x = foot.x + s * 14;
        b.box(x, -9, 68, 7, 2.35F, 8, gunmetal, true);
        b.box(x, -6.65F, 68, 6.68F, 1.27F, 7.4F, rescue, true);
        b.box(x, -5.38F, 68, 5.5F, 1.2F, 6.7F, black, true);
        for (int j = -3; j <= 3; ++j) {
            b.bar({x + j * .83F - .38F, -6.64F, 64.27F}, {x + j * .83F + .35F, -5.4F, 64.27F}, .34F,
                  black);
        }
        const auto node = [=](float t, float lateral = 0.F) {
            return Vec3{std::lerp(x, foot.x + s * 3.5F, t), -4.4F + t * 26.6F, 68 + lateral};
        };
        b.bar(node(0), node(1), 4.34F, rescue, true);
        for (float z : {-2.18F, 2.18F}) {
            b.bar(node(.08F, z), node(.91F, z), 2.25F, brass);
            b.bar(node(.1F, z * 1.52F), node(.89F, z * 1.52F), .46F, basalt);
            b.bar(node(.16F, z * 1.62F), node(.49F, z * 1.62F), .14F, honey);
        }
        for (int i = 0; i <= 4; ++i) {
            const auto p = node(.035F + i * .225F);
            b.box(p.x, p.y, 68, 5.26F, .81F, 7.1F, iron, true);
            b.box(p.x, p.y + .8F, 68, 5.13F, .22F, 7.02F, ceramic);
            b.bulb({p.x, p.y + .1F, 64.29F}, honey, .31F, 6);
        }
        const auto piston = node(.64F);
        const Vec3 strut{x - 4 * s, -5.3F, 68};
        b.bar(strut, piston - east * (s * 2), 1.06F, iron, true);
        b.bar(strut, (strut + piston - east * (s * 2)) * .5F, 1.48F, amber, true);
        for (float z : {65.F, 71.F}) {
            b.bar({x, -8, z}, {x + s * 2.4F, -8, z}, .23F, stone);
            b.bulb({x + s * 3.6F, -7.2F, z}, warning, .28F, 7, Block::Kind::beacon);
        }
    };
    for (float s : sides)
        leg(s);
    b.box(-10, 20.92F, 68, 16, 2.04F, 10, gunmetal, true);
    b.drum({-10, 22.9F, 68}, 5.26F, 1.2F, rescue, true, 20);
    for (int i = 0; i < 24; ++i) {
        const float a = i * std::numbers::pi_v<float> / 12;
        b.box(-10 + 4.9F * std::cos(a), 24.F, 68 + 4.9F * std::sin(a), .32F, .32F, .32F, iron);
    }
    // Rotate the controls, jib, trolley, cable stays and hitch as a single load path.
    for (float f : sides) {
        for (float s : sides) {
            b.box(-10 + s * 3.28F, 24, 68 + f * 2.2F, 1.2F, 8.2F, 1.3F, amber, true);
            b.bar({-10 + s * 3.28F, 24, 68 + f * 2.2F}, {-10 - s * 3.28F, 32, 68 + f * 2.2F}, .83F,
                  iron, true);
        }
    }
    b.box(-10, 31.63F, 68, 11, .54F, 9, basalt, true);
    place(b, {-10, 32, 68}, .395F, 0, [&] {
        b.box(5, 0, 0, 76, 1.48F, 6.6F, rescue, true);
        b.box(5, -.24F, 0, 76, .28F, 5.3F, basalt, true);
        b.box(5, 1.48F, 0, 76, .12F, 5.3F, iron, true);
        for (float s : sides) {
            const float z = s * 3;
            b.bar({-32, 5.3F, z}, {43, 5.3F, z}, 1.03F, brass, true);
            b.bar({-31, .57F, z * 1.11F}, {42, .57F, z * 1.11F}, .32F, iron);
            for (int i = -6; i < 9; ++i) {
                float x = 5.F * i - 2;
                b.bar({x, 1.F, z}, {x + 5.F, 5.32F, z}, .55F, rescue, true);
                b.bar({x, 1.F, z}, {x, 5.32F, z}, .34F, basalt, true);
                if (s > 0 && i % 2 == 0)
                    b.box(x, 5.21F, 0, .64F, .5F, 6, gunmetal, true);
                if (i % 3 == 0) {
                    b.bulb({x, 5.84F, z}, warning, .45F, 11, Block::Kind::beacon);
                    b.box(x, -.48F, z, .82F, .4F, 1.31F, basalt);
                    b.bulb({x, -.62F, z}, honey, .48F, 11);
                }
            }
            for (int i = 0; i < 2; ++i) {
                const float u = i * 2.F - 1;
                b.bar({u * 5, 1, z}, {-2, 22, z}, 1.4F, amber, true);
                b.bar({-2, 20, z}, {u * 23 + 8, 5.3F, z}, .26F, black);
                b.bar({-2, 21, z}, {u * 37 + 5, 5.3F, z}, .31F, black);
            }
            for (int i = 0; i < 4; ++i) {
                const float t = i * .205F;
                b.bar({std::lerp(-5.F, -2.F, t), 1 + t * 21, z},
                      {std::lerp(5.F, -2.F, t + .2F), 5.2F + t * 21, z}, .4F, rescue);
            }
            b.bulb({-2, 23, z}, warning, .48F, 14, Block::Kind::beacon);
        }
        b.box(-2, 21, 0, 3, 1.7F, 8, gunmetal, true);
        b.box(-2, 22.6F, 0, 2.6F, .37F, 7.8F, ceramic);
        // Counterweight engine with folded heat exchangers on the intact side.
        b.box(-27, 1.6F, 0, 11.5F, 5.4F, 7.4F, gunmetal, true);
        b.box(-27, 7, 0, 11.8F, .84F, 7.9F, rescue, true);
        for (int i = -7; i <= 7; ++i)
            b.box(-27.F + i * .62F, 3, 0, .23F, 3, 7.79F, zinc);
        for (float s : sides) {
            b.box(-27, 1.83F, s * 3.76F, 8, .34F, .32F, honey);
            b.bulb({-32, 7.92F, s * 3.5F}, warning, .5F, 11, Block::Kind::beacon);
        }
        // The driver's booth projects from the west truss.
        b.box(-7, -3.83F, -5, 7.7F, .68F, 5.52F, iron, true);
        b.box(-7, .42F, -5, 8, .65F, 5.87F, rescue, true);
        for (float s : sides) {
            b.box(-7 + s * 3.49F, -3.15F, -5, .42F, 3.58F, 5.48F, glass, true);
            b.box(-7 + s * 3.52F, -3.15F, -5, .65F, 1.14F, 5.53F, amber);
            b.box(-7 + s * 3.43F, -3.15F, -7.7F, .56F, 3.58F, .43F, rescue, true);
        }
        b.box(-7, -3.15F, -7.56F, 6.92F, .99F, .46F, basalt, true);
        b.box(-7, -2.16F, -7.58F, 6.92F, .16F, .49F, honey);
        b.box(-7, -3.15F, -6.82F, 4.28F, .94F, 1.18F, iron, true);
        b.box(-7, -2.2F, -6.91F, 2.8F, .41F, .37F, sea);
        b.bulb({-7, -.07F, -6}, honey, .36F, 7);
        // Suspended spreader and transport pod above the exposed walkway.
        constexpr float hook = 34;
        b.box(hook, -1.8F, 0, 6, 1.73F, 7.18F, iron, true);
        for (float s : sides) {
            b.box(hook + s * 2, -2.68F, 0, 1.62F, 1.08F, 6.69F, amber, true);
            for (float t : sides) {
                b.bar({hook + s * 2, -2.15F, t * 2.62F}, {hook + s * 4.6F, -5.05F, t * 2.83F}, .17F,
                      black);
                b.box(hook + s * 4.61F, -6.5F, t * 3.05F, 1.47F, 1.6F, 1.16F, rescue, true);
            }
        }
        b.box(hook, -5.74F, 0, 12.4F, .82F, 7, amber, true);
        cargo(b, hook, -10.5F, 0, azure, 11.4F, 4.8F, 6.36F);
        for (float s : sides) {
            b.box(hook, -10.72F, 3.16F * s, 11.4F, .5F, .54F, ceramic, true);
            b.bulb({hook, -10.76F, 3.25F * s}, ice, .32F, 8);
        }
    });
}

// Beyond the pressure lip the ship's multilayer insulation has peeled back.
// Slightly different peaks along each crease catch light at different angles.
void foil(Block &b, Vec3 p, float width, float lengthZ, unsigned seed) {
    auto fold = [=](int i, int j) {
        const auto n = hash(seed + i * 83 + j);
        const float t = j * .25F;
        return p + Vec3{width * (i / 8.F - .5F) + .12F * (n % 5) * t,
                        t * (1.F + (n % 7) * .46F) + (i % 2) * .88F,
                        t * lengthZ * (.73F + (hash(seed + i) % 8) * .062F)};
    };
    for (int i = 0; i < 8; ++i)
        for (int j = 0; j < 4; ++j) {
            const auto a = fold(i, j), c = fold(i + 1, j + 1), d = fold(i + 1, j),
                       e = fold(i, j + 1);
            const auto base = i % 3 ? brass : copper;
            const auto peak = (i + j) % 3 ? insulation : enamel;
            b.quad(e, c, d, a, base, peak);
            b.quad(a, d, c, e, peak, base);
        }
}
void wound(Block &b) {
    if (!b.draw)
        return;
    for (int j = -24; j < 24; ++j) {
        const float x = j * 6.F + 3;
        const float h = orbital::hull(x);
        const unsigned seed = hash(36 + j);
        const float depth = 1.1F + (seed % 7) * .44F;
        const bool torn = (x > 45 && x < 108) || (x < -16 && x > -96);
        if (torn) {
            const float tilt = float(int(seed % 21) - 10) * .105F;
            place(b, {x, h - .95F, 94.27F}, tilt * .22F, tilt, [&] {
                b.box(0, -1.6F, depth, 4.53F, 1.66F, depth * 2, iron);
                b.box(0, 0, depth, 4.9F, .23F, depth * 2, ceramic);
                for (int k = 0; k < 3; ++k) {
                    const auto a = Vec3{-1.4F + k * 1.22F, -.7F, .3F};
                    const float extent = depth + 1.23F * (hash(seed + k) % 6);
                    b.bar(a, a + Vec3{k * .59F, tilt * extent, extent}, .42F, k ? basalt : rescue);
                }
                if (seed % 3)
                    foil(b, {0, .25F, depth}, 4.46F, depth + 2, seed);
            });
        } else {
            b.bar({x - 3, orbital::hull(x - 3) + .18F, 93.7F},
                  {x + 3, orbital::hull(x + 3) + .18F, 93.7F}, .43F, iron);
            b.bar({x - 2.8F, orbital::hull(x - 3) + .4F, 93.7F},
                  {x + 2.8F, orbital::hull(x + 3) + .4F, 93.7F}, .09F, ice);
        }
        if (!(j % 2)) {
            b.box(x, h - .57F, 94, .71F, 1.41F, .96F, basalt);
            b.box(x, h + .84F, 94, .63F, .47F, .71F, warning);
            b.bulb({x, h + 1.17F, 93.74F}, warning, .41F, 6, Block::Kind::beacon);
        }
    }
    // Power and communications looms still span some of the missing ship.
    for (int k = 0; k < 6; ++k) {
        const float x = k < 3 ? -86.F : 43.F;
        const float gap = 26.F + k * 6.F;
        Vec3 prev{x, orbital::hull(x) - .5F, 94};
        for (int i = 1; i <= 20; ++i) {
            const float u = i * .05F, bow = 4 * u * (1 - u);
            Vec3 end{x + gap * u,
                     std::lerp(orbital::hull(x), orbital::hull(x + gap), u) - .5F -
                         bow * (k * 1.3F + 6),
                     94 + (13 + (k % 3) * 3) * bow};
            b.bar(prev, end, k % 3 ? .18F : .33F, k % 3 ? gunmetal : rescue);
            prev = end;
        }
    }
}

// Tipped photovoltaic wing. Only the bonded cells survived the impact.
// A few shards remain caught in the damaged spars of a second detached section.
void arrays(Block &b) {
    if (!b.draw)
        return;
    auto wing = [&](Vec3 anchor, float roll, float yaw, int bays, bool golden) {
        place(b, anchor, yaw, roll, [&] {
            const float span = 7.F * bays;
            for (float s : sides) {
                for (float z : sides)
                    b.bar({0, s * 1.65F, z * 1.7F}, {span, s * 1.65F, z * 1.7F}, .62F, zinc);
                for (int i = 0; i < bays; ++i) {
                    const float x = i * 7.F;
                    b.bar({x, s * 1.65F, -1.7F}, {x, s * 1.65F, 1.7F}, .38F, ceramic);
                    b.bar({x, -1.65F, s * 1.7F}, {x + 7, 1.65F, s * 1.7F}, .28F, iron);
                    b.bar({x, -1.65F, s * 1.7F}, {x, 1.65F, s * 1.7F}, .38F, ceramic);
                    b.bar({x, s * 1.65F, -1.7F}, {x + 7, s * 1.65F, 1.7F}, .22F, iron);
                }
                for (int i = 1; i < bays; ++i) {
                    const float x = i * 7.F;
                    if (s < 0 && (i == bays - 2 || i == 1))
                        continue;
                    const unsigned seed = hash(i * 93 + bays + int(s));
                    const float height = seed % 2 ? 14.F : 21.F;
                    b.box(x, height * .5F * s - height * .5F, 0, .8F, height, .66F, gunmetal);
                    for (int j = 0; j < 3; ++j) {
                        if (seed % 5 == 0 && j >= 1)
                            break;
                        if (j * 6.F > height - 4)
                            break;
                        const float y = s * (6.F + j * 6) - 2.94F;
                        const bool day = golden && (seed + j) % 7 != 0;
                        b.box(x, y, 0, 6.74F, 5.82F, .33F, black);
                        for (int row = 0; row < 5; ++row)
                            for (int col = 0; col < 4; ++col) {
                                if (i == bays - 1 && row + col > 4)
                                    continue;
                                const auto color = day ? mix(brass, insulation, .18F * row)
                                                       : mix(solar, azure, .15F * col);
                                b.panel({x - 2.46F + 1.63F * col, y + .14F + 1.13F * row, -.175F},
                                        -1.F * north, 1.56F, 1.04F, color, day ? honey : color);
                            }
                    }
                }
            }
            b.box(1, -3, 0, 5, 6, 5.42F, ceramic);
            b.box(2, -1.4F, 0, 3.13F, 2.8F, 5.68F, brass);
            b.bulb({span, 1, -1.8F}, warning, .73F, 0, Block::Kind::beacon);
        });
    };
    wing({-94, -17, 115}, .91F, .45F, 11, true);
    wing({-39, 65, 174}, .7F, -.17F, 4, true);
    wing({54, -17, 145}, .51F, -.45F, 10, false);
}

// This evacuated lander was blown off its mooring. Its nose pitches back
// towards the remaining cargo arm and its solar fins are still folded.
void salvage(Block &b) {
    if (!b.draw)
        return;
    place(b, {94, 16, 126}, .37F, -.76F, [&] {
        const auto ring = [](float x, float r, int j) {
            const float a = (j + .5F) * std::numbers::pi_v<float> / 6;
            return Vec3{x, std::sin(a) * r, std::cos(a) * r};
        };
        auto drum = [&](float lo, float hi, float l, float h, Color paint, bool windows = false) {
            for (int j = 0; j < 12; ++j) {
                const auto c = (windows && j % 6 != 0) ? glass : paint;
                b.quad(ring(lo, l, j), ring(hi, h, j), ring(hi, h, j + 1), ring(lo, l, j + 1), c,
                       tint(c, 1.13F));
            }
        };
        drum(-19, -13, 2, 6, ceramic);
        drum(-13, -9, 6, 7.76F, gunmetal, true);
        drum(-9, -5, 7.76F, 8.2F, ceramic);
        drum(-5, -3, 8.2F, 8.2F, rescue);
        drum(-3, 8, 8.2F, 8.2F, stone);
        drum(8, 14, 8.2F, 5.6F, gunmetal);
        for (int i = -1; i <= 3; ++i)
            drum(2.4F * i, 2.4F * i + .34F, 8.5F, 8.5F, porcelain);
        for (float s : sides) {
            b.box(5, 6.6F * s - 2, 0, 16, 4, 5, ceramic);
            b.box(12, 6.6F * s - 1.96F, 0, 3, 3.92F, 5.23F, black);
            b.box(12.3F, 6.6F * s - 1.9F, 0, .61F, 3.8F, 5.26F, rescue);
            b.bar({0, 5 * s, 0}, {3, 12 * s, 0}, 1.2F, iron);
            b.box(7, 12 * s - 1, 0, 8, 2, 2.43F, brass);
            b.bar({3, 12 * s, 0}, {-7, 12 * s, 0}, .41F, zinc);
            b.bulb({-7, 12 * s, 0}, warning, .92F, 0, Block::Kind::beacon);
        }
        b.box(-18, -2.4F, 0, 3, 4.8F, 4.8F, iron);
        for (float y : {-2.6F, 2.6F}) {
            for (float z : {-2.6F, 2.6F}) {
                b.box(15, y - 1.66F, z, 5, 3.32F, 3.32F, black);
                b.box(16, y - 1.84F, z, 1, 3.68F, 3.68F, iron);
            }
        }
        foil(b, {5, 1, 7.85F}, 7, 8, 74);
    });
}

// A repurposed aircraft tractor towing a stretcher rack. The evacuation
// blankets have been dropped on the towbar and the driver's door is open.
void tug(Block &b) {
    b.box(0, .48F, 0, 10, 1.12F, 4.31F, gunmetal, true);
    b.box(0, 1.6F, 0, 10.47F, .87F, 4.8F, rescue, true);
    b.box(3.2F, 2.47F, 0, 2.5F, .41F, 4.49F, zinc, true);
    for (float s : sides) {
        for (float x : {-3.6F, -1.76F, 3.34F}) {
            b.box(x, 0, s * 2, 1.71F, 1.85F, 1.27F, black, true);
            b.box(x, .39F, s * 2.65F, 1.12F, 1.12F, .3F, iron);
            b.box(x, .7F, s * 2.82F, .5F, .5F, .14F, brass);
        }
        b.box(5.29F, 1.74F, 1.72F * s, .18F, .52F, .96F, foam);
        b.bulb({5.55F, 1.96F, 1.72F * s}, honey, .36F, 7);
        b.box(-5.26F, 1.74F, 1.72F * s, .18F, .5F, .8F, warning);
        b.bulb({-5.45F, 2, 1.72F * s}, warning, .24F, 5, Block::Kind::beacon);
        b.bar({2.38F, 2.41F, 1.81F * s}, {1.72F, 4.69F, 1.81F * s}, .24F, ceramic, true);
        b.box(-.76F, 2.47F, s * 1.84F, .27F, 2.16F, .28F, rescue, true);
        b.box(-.25F, 2.47F, .88F * s, .86F, .63F, 1.19F, oak, true);
        b.box(-.55F, 3.1F, .88F * s, .35F, .95F, 1.19F, oak);
        b.box(1.62F, 2.47F, .88F * s, .6F, .92F, 1.62F, black, true);
        b.box(1.28F, 3, .88F * s, .12F, .26F, .63F, ice);
    }
    b.box(.6F, 4.59F, 0, 3.62F, .28F, 4.28F, ceramic, true);
    b.box(.6F, 4.88F, 0, .74F, .43F, 2.67F, black);
    b.box(.6F, 5.12F, 0, .65F, .3F, 1.93F, amber);
    b.bulb({.6F, 5.45F, 0}, honey, .42F, 9, Block::Kind::beacon);
    place(b, {1.92F, 2.46F, 2}, -.49F, 0, [&] {
        b.box(-1.2F, 0, 0, 2.42F, .92F, .16F, rescue, true);
        b.box(-2.37F, .92F, 0, .14F, 1.07F, .15F, ceramic);
        b.box(-1.2F, 1.99F, 0, 2.42F, .16F, .15F, ceramic);
        b.box(-1.9F, .6F, .12F, .55F, .15F, .13F, basalt);
    });
    for (float s : sides) {
        b.box(-3.36F, 2.49F, s * 1.1F, 3.03F, .45F, 1.32F, foam, true);
        b.box(-3.48F, 2.94F, s * 1.1F, 2.17F, .29F, 1.22F, s > 0 ? plum : azure);
        b.box(-2.57F, 3.22F, s * 1.1F, .22F, .06F, 1.24F, enamel);
        b.bar({-3.21F, 2.3F, 2 * s}, {-3.21F, 3.55F, 2 * s}, .12F, zinc);
        b.bar({-4.82F, 3.55F, 2 * s}, {-1.48F, 3.55F, 2 * s}, .12F, zinc);
    }
}

void separator(Block &b, float x, float z, float height, Color paint) {
    b.box(x, -9, z, 6, .72F, 5.6F, iron, true);
    b.drum({x, -8.28F, z}, 2.46F, height, ceramic, true, 18);
    for (float y : {-8.F, -7.51F, -9.6F + height, -8.94F + height})
        b.drum({x, y, z}, 2.52F, .33F, paint, false, 18);
    b.drum({x, -8.28F + height, z}, 1.92F, .62F, gunmetal, true, 18);
    b.drum({x, -7.66F + height, z}, 1.22F, .63F, brass, true);
    b.drum({x, -7.03F + height, z}, .68F, .22F, black);
    for (float s : sides) {
        b.bar({x + s * .84F, -7.4F, z + 2.47F}, {x + s * .84F, height - 7.77F, z + 2.47F}, .16F,
              iron);
        b.bar({x + s * .84F, height - 7.77F, z + 2.47F}, {x + s * .84F, height - 7.77F, z + 1.18F},
              .16F, iron);
        b.box(x - 2.58F, -7, z + s * .81F, .41F, 2.15F, .36F, paint);
    }
    for (int i = 0; i < int(height * 2); ++i)
        b.box(x, -7.8F + i * .48F, z + 2.47F, 1.74F, .09F, .22F, zinc);
    b.bulb({x, height - 6.67F, z}, warning, .4F, 6, Block::Kind::beacon);
}

// A pressure tunnel between the clinic and the courier. Its offset openings
// shelter the triage line while the roof overlooks the tow track.
void triage(Block &b) {
    b.box(16, -9, 67, 14, .25F, 14, gunmetal, true);
    b.box(16, -4.27F, 67, 14, .54F, 14, ceramic, true);
    b.box(16, -3.73F, 67, 12, .23F, 13, sea, true);
    for (float s : sides) {
        const float x = 16 + s * 6.55F;
        b.box(x, -8.75F, 67, .9F, 4.53F, 14, ceramic, true);
        b.box(x, -7.47F, 67, 1, .52F, 14, sea);
        b.box(x, -6.95F, 67, 1.02F, .13F, 14, black);
        for (float z : {61.F, 66.5F, 73.F}) {
            b.box(x, -9, z, 1.25F, 5.52F, .41F, iron, true);
            b.box(x, -4.92F, z, 1.28F, .53F, .45F, honey);
        }
        const float opening = 16 - s * 2.18F;
        const float z = 67 + s * 6.71F;
        b.box(16 + s * 2.98F, -8.75F, z, 6.45F, 3.47F, .46F, gunmetal, true);
        b.box(16 - s * 5.45F, -8.75F, z, 1.46F, 3.47F, .46F, sea, true);
        b.box(16, -5.28F, z, 12.3F, 1.09F, .58F, black, true);
        for (float f : sides) {
            b.box(opening + f * 2.26F, -8.75F, z, .21F, 3.45F, .71F, iron, true);
            b.box(opening + f * 2.26F, -8.2F, z, .09F, 2.8F, .75F, ice);
        }
        b.box(opening, -5.2F, z, 4.66F, .1F, .66F, ice);
        b.bulb({opening, -5.04F, z + .57F * s}, ice, .22F, 6);
        if (s < 0) {
            lettering(b, {13, -6.45F, 59.97F}, -1.F * north, "TRIAGE", .21F, ceramic);
            b.box(13, -7, 60, 4.9F, .14F, .08F, sea);
        }
        b.box(16 + s * 5, -8.75F, 67, 2, .73F, 5.6F, iron, true);
        for (int k = 0; k < 3; ++k) {
            const float bed = 65.22F + k * 1.83F;
            b.box(16 + s * 5, -8.02F, bed, 1.84F, .17F, 1.65F, sea);
            b.box(16 + s * 5.72F, -7.82F, bed, .41F, .28F, 1.38F, foam);
            if ((k == 0) == (s < 0))
                b.box(16 + s * 4.63F, -7.82F, bed, .85F, .23F, 1.37F, plum);
        }
        b.box(16 + s * 3.54F, -4.63F, 67, .22F, .38F, 10.8F, iron);
        b.box(16 + s * 3.54F, -4.78F, 67, .11F, .16F, 10.6F, foam);
        b.bulb({16 + s * 3.54F, -4.93F, 67}, s > 0 ? ice : foam, .16F, 7);
        b.box(16 + s * 6.44F, -3.7F, 67, .38F, 1.1F, 9, gunmetal, true);
        b.box(16 + s * 6.44F, -2.6F, 67, .42F, .13F, 9, amber);
    }
    b.box(14, -8.75F, 67, 1.04F, 1.27F, 1.67F, zinc, true);
    b.box(14, -7.48F, 67, 1.1F, .2F, 1.78F, black);
    b.box(14, -7.28F, 67, .69F, .83F, 1, gunmetal, true);
    b.box(14.4F, -7.24F, 67, .13F, .7F, .91F, sea);
    for (int i = 0; i < 4; ++i)
        b.box(14.48F, -7.13F + i * .14F, 67, .03F, .08F, .72F - i * .1F, mint);
    // A second stretcher jammed just outside the loading door.
    place(b, {11.2F, -9, 58.46F}, -.23F, 0, [&] {
        b.box(0, .74F, 0, 3.4F, .26F, 1.44F, iron, true);
        b.box(0, 1, 0, 3.2F, .24F, 1.36F, ceramic, true);
        for (float f : sides) {
            b.bar({-1.3F, 0, f * .65F}, {1.32F, .74F, f * .65F}, .11F, iron);
            b.bar({1.3F, 0, f * .65F}, {-1.32F, .74F, f * .65F}, .11F, iron);
            for (float s : sides)
                b.box(1.34F * s, 0, f * .65F, .28F, .25F, .24F, black, true);
        }
    });
}

void street_detail(Block &b) {
    // The towing track bends around the condensers before splitting under
    // the crane. Paint, point motors and worn track have no collision.
    for (int i = -59; i < 59 && b.draw; ++i) {
        const float x = i * 2.F;
        auto point = [](float u, float offset, float y) {
            return Vec3{u, y, orbital::street(u, 68, -1) + offset};
        };
        for (float s : sides) {
            const float z = s * 2.23F;
            b.quad(point(x, z + .17F, -8.93F), point(x + 2, z + .17F, -8.93F),
                   point(x + 2, z - .17F, -8.93F), point(x, z - .17F, -8.93F), black, black);
            b.quad(point(x, z + .09F, -8.91F), point(x + 2, z + .09F, -8.91F),
                   point(x + 2, z - .09F, -8.91F), point(x, z - .09F, -8.91F), zinc, stone);
            if (i % 2 == 0)
                b.plane(x, -8.91F, point(x, s * 3.4F, 0).z, 1.8F, .18F, amber);
        }
        if (i % 4 == 0) {
            const auto v = point(x, 0, -8.92F);
            b.plane(x, v.y, v.z, 1.46F, 2.5F, black);
            for (int k = -4; k <= 4; ++k)
                b.plane(x, v.y + .015F, v.z + .27F * k, 1.37F, .13F, stone);
        }
    }
    // Condensers on one side, the stalled emergency tractor on the other.
    separator(b, -43.5F, 51.7F, 10, sea);
    separator(b, -36.8F, 52.8F, 6.57F, vermilion);
    b.bar({-43.5F, -3.2F, 51.7F}, {-36.8F, -3.2F, 52.8F}, 1.09F, iron, true);
    b.bar({-43.5F, -4.2F, 51.7F}, {-36.8F, -4.2F, 52.8F}, .48F, sea, true);
    b.box(-47.73F, -9, 51.7F, 2.5F, 2, 3.2F, azure, true);
    place(b, {46, -9, 52}, .13F, 0, [&] { tug(b); });
    // Port traffic shelter. Its skewed canopy and split apron mark the west exit.
    place(b, {-95, -9, 67}, -.145F, 0, [&] {
        b.box(0, 0, 0, 14, .32F, 9, iron, true);
        b.box(0, .32F, 0, 7, 4.63F, 3, glass, true);
        b.box(0, 4.95F, 0, 16, .67F, 10, ceramic, true);
        b.box(0, 5.62F, 0, 13, .51F, 8, gunmetal, true);
        for (float s : sides) {
            b.box(0, 5, s * 5, 15, .31F, .14F, rescue);
            b.box(0, 4.76F, s * 3.72F, 12, .24F, .5F, honey);
            for (float u : sides) {
                b.bar({s * 5, 0, u * 3}, {s * 6, 5, u * 3}, .57F, iron, true);
                b.bulb({s * 3, 4.36F, u * 3.72F}, honey, .35F, 9);
            }
            b.box(0, .32F, s * 2.16F, 6, .58F, 1, oak, true);
            b.box(0, .9F, s * 1.69F, 6, .71F, .31F, oak, true);
            lettering(b, {0, 2.38F, s * 1.58F}, north * s, "PIER 2", .21F, enamel);
        }
    });
    // The boarding queue spills into the road. Empty cases
    // and safety stanchions are still caught behind the rail.
    for (int i = 0; i < 9; ++i) {
        const auto seed = hash(i + 7);
        place(b, {-102.F + i * 1.67F, -9, 61.2F + (seed % 7) * .33F}, .29F * (seed % 11), 0, [&] {
            const Color body = i % 4 == 0 ? plum : i % 3 ? azure : oak;
            const float h = .39F + .1F * (seed % 5);
            b.box(0, 0, 0, .94F, h, .51F, body, true);
            b.box(.22F, .01F, 0, .09F, h, .55F, black);
            b.box(-.22F, .01F, 0, .09F, h, .55F, black);
            b.box(0, h + .01F, 0, .26F, .09F, .11F, zinc);
        });
    }
    b.box(-94, -9, 60.7F, 18, .25F, .5F, iron, true);
    b.box(-94, -8, 60.7F, 18, .26F, .51F, brass, true);
    for (int i = 0; i < 7; ++i)
        b.box(-103.F + i * 3, -9, 60.7F, .3F, 1.2F, .32F, gunmetal, true);
    // Starboard pressure valves and snapped loading rack.
    separator(b, 94, 65, 7, amber);
    place(b, {102, -9, 69}, .16F, -.27F, [&] {
        cargo(b, 0, 1, 0, azure, 10, 4, 7);
        b.box(0, 5, 0, 11, .62F, 8, gunmetal, true);
        for (float s : sides) {
            b.box(s * 4.64F, 5.62F, 0, .35F, 3.64F, 8, iron, true);
            b.bar({s * 4.64F, 9.26F, -3.85F}, {s * 4.64F, 5.62F, 3.85F}, .33F, amber);
        }
    });
}
} // namespace drydock

void freight(Block &b) {
    drydock::heat_shield(b);
    drydock::hull_access(b);
    drydock::lifter(b);
    drydock::wound(b);
    drydock::arrays(b);
    drydock::salvage(b);
    drydock::triage(b);
    drydock::street_detail(b);
}
