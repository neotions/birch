// Wall openings are real gaps in the collision mesh. Each bay is measured
// along its local axis, so a window and its sill survive a change of heading.
namespace buildings {
struct Opening {
    float start, end, sill = 0.F, lintel = 3.F;
};
struct Cladding {
    Block &b;
    float floor, height;
    Color paint, stripe;

    void wall(bool alongZ, float offset, float start, float end,
              std::initializer_list<Opening> gaps) const {
        const auto part = [&](float a, float c, float y, float h, float depth, Color color,
                              bool solid = false) {
            const float center = (a + c) * .5F;
            b.box(alongZ ? offset : center, floor + y, alongZ ? center : offset,
                  alongZ ? depth : c - a, h, alongZ ? c - a : depth, color, solid);
        };
        // The L-shaped house uses its outside corner as the origin.
        const float side = offset < 0.F || (!alongZ && offset == 0.F) ? -1.F : 1.F;
        const auto face = [&](float u, float y, float depth) {
            const float outer = offset + side * depth;
            return alongZ ? Vec3{outer, floor + y, u} : Vec3{u, floor + y, outer};
        };
        const auto normal = (alongZ ? east : north) * side;
        const auto panel = [&](float a, float c) {
            if (c <= a)
                return;
            part(a, c, 0, height, .34F, paint, true);
            part(a, c, 0, .28F, .375F, graphite);
            part(a, c, .45F, .18F, .38F, stripe);
            const auto faded = mix(paint, stripe, .58F);
            part(a, c, height - .86F, .52F, .36F, faded);
            part(a, c, height - .98F, .061F, .37F, stripe);
            for (float u = a + .85F; u < c - .44F; u += 1.25F) {
                part(u, u + .09F, .65F, height - .76F, .395F, tint(paint, .78F));
                for (float y : {.72F, height - 1.18F})
                    b.panel(face(u + .045F, y, .205F), normal, .065F, .07F, stone, iron);
            }
            // Scuffed belt paint and a louvered intake on the wider solid bays.
            const auto seed = hash(unsigned(std::abs(a + offset) * 114.F));
            for (int i = 0; i < 5; ++i) {
                const unsigned wear = hash(seed + unsigned(i));
                const float u = std::lerp(a, c, .1F + .008F * float(wear % 100));
                b.panel(face(u, .46F + .015F * float((wear >> 8) % 9), .194F), normal,
                        std::min(.17F, (c - a) * .2F), .03F, paint, sand);
            }
            if (c - a > 3.4F) {
                const float u = a + 1.37F, y = height - 2.19F;
                b.panel(face(u, y, .21F), normal, 1.64F, .89F, graphite, coal);
                for (int i = 0; i < 5; ++i)
                    b.panel(face(u, y + .13F + .15F * float(i), .222F), normal, 1.5F, .085F, iron,
                            stone);
            }
        };
        float cursor = start;
        for (const auto &gap : gaps) {
            const auto [a, c, sill, lintel] = gap;
            panel(cursor, a);
            if (sill > 0.F) {
                part(a, c, 0, sill, .34F, paint, true);
                part(a, c, sill - .13F, .13F, .45F, steel);
                // Narrow slatted sun shades sit above the clear window opening.
                for (int i = 0; i < 3; ++i) {
                    const auto p =
                        face((a + c) * .5F, lintel + .3F - float(i) * .09F, .31F + float(i) * .2F);
                    b.box(p.x, p.y, p.z, alongZ ? .17F : c - a, .075F, alongZ ? c - a : .17F,
                          i == 2 ? stripe : steel);
                }
                for (float u : {a + .11F, c - .11F})
                    b.bar(face(u, lintel + .36F, .16F), face(u, lintel + .12F, .81F), .08F, iron);
            }
            part(a, c, lintel, height - lintel, .34F, paint, true);
            part(a - .12F, c + .12F, lintel, .18F, .49F, stripe);
            part(a - .13F, a, 0, lintel, .43F, graphite);
            part(c, c + .13F, 0, lintel, .43F, graphite);
            if (sill == 0.F) {
                part(a + .2F, c - .2F, lintel + .04F, .055F, .53F, foam);
                for (float u : {a - .07F, c + .07F})
                    for (int i = 0; i < 5; ++i) {
                        const float y = .3F + float(i) * .25F;
                        b.bar(face(u - .04F, y, .228F), face(u + .04F, y + .1F, .228F), .073F,
                              pump);
                    }
            }
            cursor = c;
        }
        panel(cursor, end);
        part(start, end, height - .14F, .14F, .42F, steel);
    }
};

void roof(Block &b, float x, float y, float z, float width, float depth, Color paint) {
    b.box(x, y, z, width, .33F, depth, graphite, true);
    for (float s : sides) {
        b.box(x + s * (width * .5F - .1F), y + .19F, z, .24F, .24F, depth, paint);
        b.box(x, y + .19F, z + s * (depth * .5F - .1F), width - .4F, .24F, .24F, paint);
    }
    const int bays = int(width / 1.32F);
    const float pitch = (width - .48F) / float(bays);
    for (int i = 0; i < bays; ++i)
        b.plane(x + (float(i) + .5F - float(bays) * .5F) * pitch, y + .35F, z, pitch - .05F,
                depth - .48F, tint(steel, i % 3 ? 1.12F : 1.2F));
    for (float dz = -depth * .5F + 3.F; dz < depth * .5F - 1.F; dz += 6.F) {
        b.box(x, y - .25F, z + dz, width - .6F, .25F, .22F, steel);
        b.box(x, y - .29F, z + dz, 3.7F, .06F, .17F, foam);
        b.bulb({x, y - .38F, z + dz}, ice, .13F, 7.F);
    }
}

void air_unit(Block &b, float x, float y, float z) {
    b.box(x, y, z, 3.6F, 1.14F, 2.3F, enamel, true);
    for (float s : sides) {
        b.drum({x + s * .82F, y + 1.14F, z}, .72F, .09F, graphite);
        for (int i = -2; i <= 2; ++i)
            b.box(x + s * .82F, y + 1.23F, z + float(i) * .2F, 1.22F, .03F, .08F, steel);
        b.box(x, y + .57F, z + s * 1.15F, 3.22F, .4F, .07F, graphite);
    }
}

void workbench(Block &b, float x, float y, float z, Color paint) {
    b.box(x, y, z, 3.3F, 1.08F, 1.42F, steel, true);
    b.box(x, y + .91F, z, 3.41F, .17F, 1.5F, paint);
    for (int i = -2; i <= 2; ++i) {
        b.box(x + float(i) * .6F, y + .21F, z, .55F, .51F, 1.45F, graphite);
        b.box(x + float(i) * .6F, y + .58F, z, .27F, .065F, 1.51F, stone);
    }
    b.box(x - .96F, y + 1.08F, z, .96F, .19F, .75F, graphite);
    b.box(x - .96F, y + 1.27F, z, .91F, .055F, .71F, steel);
    for (float dx : {-.26F, .26F})
        b.box(x - .96F + dx, y + 1.17F, z, .085F, .14F, .79F, pump);
    for (int i = 0; i < 3; ++i)
        b.drum({x + .64F + .24F * float(i), y + 1.08F, z}, .087F, .21F, i == 1 ? enamel : rust);
}

void shed(Block &b) {
    LocalFrame placement{b, 90.5F, 90.5F, 0.F};
    const Cladding wall{b, 0, 5.4F, rust, pump};
    wall.wall(false, -7.F, -10.5F, 10.5F, {});
    wall.wall(false, 7.F, -10.5F, 10.5F, {{-8, -3.5F, 0, 4.1F}, {1.3F, 7.6F, 0, 4.1F}});
    wall.wall(true, -10.5F, -7.F, 7.F, {{-5, -2, 1.F}, {.2F, 4.8F, 0, 4.1F}});
    wall.wall(true, 10.5F, -7.F, 7.F, {});
    roof(b, 0, 5.4F, 0, 21.5F, 14.5F, pump);
    air_unit(b, 5, 5.73F, -2);
    workbench(b, -1.F, 0, 1.5F, pump);
    for (float x : {2.4F, 7.25F})
        vessel(b, x, -3.5F, 1.72F, 3.95F, steel);
    // Feed lines from the twin separators to the maintenance bay.
    for (float x : {2.4F, 7.25F}) {
        b.drum({x, 4.2F, -3.5F}, .19F, .55F, pump);
        b.bar({x, 4.67F, -3.5F}, {x, 4.67F, -6.7F}, .32F, pump);
    }
    b.bar({-9.8F, 4.67F, -6.61F}, {8.9F, 4.67F, -6.61F}, .42F, pump);
    for (int i = -4; i <= 4; ++i)
        b.box(float(i) * 2.F, 4.37F, -6.61F, .18F, .61F, .59F, iron);
    for (int i = -2; i <= 2; ++i) {
        const float x = -4.6F + float(i) * 1.3F;
        b.box(x, .4F, -6.68F, 1.2F, 3.7F, .3F, graphite);
        b.box(x, .57F, -6.5F, 1.07F, 3.31F, .12F, steel);
        b.box(x, 2.51F, -6.4F, .8F, .55F, .11F, glass);
        b.box(x, 2.65F, -6.34F, .5F, .08F, .04F, i == 1 ? vermilion : ice);
    }
    for (float x : {-8.F, -3.5F, 1.3F, 7.6F})
        b.plane(x, .035F, 2.F, .14F, 9.65F, pump);
    b.box(-8.1F, 0, 8.15F, .4F, 3.25F, 2.3F, rust, true);
}

void office(Block &b) {
    const Cladding shell{b, 0, 3.9F, enamel, pump};
    {
        LocalFrame placement{b, 89.5F, 168.5F, 0.F};
        shell.wall(false, -8.F, -4.55F, 4.55F, {{-1.82F, 1.82F}});
        shell.wall(true, -4.55F, -8.F, 8.2F, {{-5.8F, -2.F, .88F}, {.5F, 3.8F}});
        shell.wall(true, 4.55F, -8.F, 11.55F, {{-4.F, -.3F, .92F}, {3.F, 6.F, .92F}});
        roof(b, 0, 3.9F, 0, 9.5F, 16.5F, pump);
        // Raised flashing bridges the widening seam between the two eaves.
        b.box(0, 3.98F, 9.85F, 9.52F, .43F, 3.68F, steel, true);
        b.box(0, 4.35F, 9.85F, 9.54F, .1F, .27F, pump);
        workbench(b, 2.42F, 0, -4.7F, rust);
        workbench(b, -2.42F, 0, 5.9F, rust);
        b.box(-3.8F, 0, -11.8F, 1.42F, 2.3F, 7.25F, steel, true);
    }
    {
        LocalFrame placement{b, 101.75F, 216.5F, -21.5F};
        // Align the side entries across the plant pad; the two wings share
        // an open elbow rather than overlapping end walls.
        shell.wall(true, 4.56F, -15.6F, 15.4F,
                   {{-11.5F, -7.7F}, {-4.F, -.5F, .9F}, {5.F, 8.F, .9F}});
        shell.wall(true, -4.56F, -15.6F, 15.4F, {{-11.5F, -7.7F}, {-4.F, .5F, .9F}, {6.F, 10.F}});
        shell.wall(false, 15.4F, -4.56F, 4.56F, {{-1.8F, 1.8F}});
        roof(b, 0, 3.9F, 0, 9.5F, 31.2F, pump);
        air_unit(b, -.5F, 4.23F, 9.F);
        workbench(b, 2.53F, 0, 2.2F, pump);
        workbench(b, -2.53F, 0, 12.7F, pump);
        // Survey consoles sit on the interior faces between the open windows.
        for (float side : sides) {
            const float z = side > 0 ? 2.2F : 12.7F;
            const auto normal = east * -side;
            b.box(side * 4.23F, 1.26F, z, .3F, 1.41F, 2.45F, graphite);
            b.panel({side * 4.07F, 1.4F, z}, normal, 2.24F, 1.15F, solar, glass);
            for (int i = -5; i <= 5; ++i) {
                const float bar = .16F + float(hash(unsigned(i + 7)) % 17) * .043F;
                b.panel({side * 4.06F, 1.52F, z + float(i) * .19F}, normal, .11F, bar, scrap,
                        i == 3 ? amber : ice);
            }
            b.bar({side * 4.23F, 2.65F, z}, {side * 4.23F, 3.8F, z}, .11F, steel);
        }
        // Ochre pipe risers and a shutter motor frame the west doorway at A.
        for (float z : {-12.2F, -7.1F}) {
            b.drum({4.87F, 0, z}, .13F, 3.52F, pump);
            for (float y : {.17F, 1.1F, 2.8F})
                b.drum({4.87F, y, z}, .17F, .11F, graphite);
        }
        b.box(4.92F, 3.27F, -9.65F, .48F, .48F, 5.62F, graphite);
        b.box(5.18F, 3.36F, -9.65F, .06F, .28F, 5.3F, pump);
        for (int i = -4; i <= 4; ++i) {
            const float z = -9.65F + float(i) * .56F;
            b.bar({5.22F, 3.39F, z}, {5.22F, 3.62F, z + .24F}, .13F, graphite);
        }
        b.bulb({5.05F, 3.18F, -9.65F}, amber, .14F, 5.F);
        for (float s : sides)
            b.plane(s * 1.95F, .033F, 0, .15F, 30.F, rust);
    }
}

void shoot_house(Block &b) {
    // Origin at the outside corner of the L. Negative local X follows the
    // long upper wing toward the yard; the short wing projects south.
    LocalFrame placement{b, 137.F, 130.F, 29.5F};
    constexpr float upper = 4.F;
    const Cladding low{b, 0, 3.7F, steel, scrap}, high{b, upper, 3.8F, enamel, scrap};
    low.wall(false, 0, -26.3F, 0, {{-24.F, -21.F, .94F}, {-11.F, -8.F, .94F}, {-7.F, -3.F}});
    low.wall(false, 8.2F, -26.3F, -8.5F, {{-23.F, -20.F}, {-16.F, -11.F, .96F}});
    low.wall(false, 19.7F, -8.5F, 0, {{-6.2F, -2.2F}});
    low.wall(true, -26.3F, 0, 8.2F, {{2.F, 6.F}});
    low.wall(true, -8.5F, 8.2F, 19.7F, {{11.F, 15.F}});
    low.wall(true, 0, 0, 19.7F, {{2.F, 5.F, .92F}, {8.F, 11.F}, {14.F, 17.F, .92F}});
    b.box(-13.15F, 3.7F, 4.1F, 26.6F, .3F, 8.5F, graphite, true);
    b.box(-4.25F, 3.7F, 14.1F, 8.8F, .3F, 11.5F, graphite, true);
    high.wall(false, 0, -26.3F, 0, {{-19.6F, -15.5F}, {-12.F, -8.F, .88F}, {-6.F, -2.F, .88F}});
    high.wall(false, 8.2F, -26.3F, -8.5F, {{-24.F, -19.F, .85F}, {-16.F, -11.F, .85F}});
    high.wall(false, 19.7F, -8.5F, 0, {{-6.7F, -1.8F, .84F}});
    high.wall(true, -26.3F, 0, 8.2F, {{1.6F, 6.6F, .87F}});
    high.wall(true, -8.5F, 8.2F, 19.7F, {{10.F, 15.F, .88F}});
    high.wall(true, 0, 0, 19.7F, {{2.F, 6.F, .88F}, {9.F, 13.F, .88F}, {15.F, 18.F, .88F}});
    roof(b, -13.15F, 7.8F, 4.1F, 26.6F, 8.5F, scrap);
    roof(b, -4.25F, 7.8F, 14.1F, 8.8F, 11.5F, scrap);
    air_unit(b, -6.F, 8.13F, 4.F);
    // A striped radio mast and aerials distinguish the upper firing deck.
    b.box(-2.F, 8.13F, 2.F, 1.48F, .42F, 1.48F, iron);
    for (int i = 0; i < 6; ++i)
        b.drum({-2.F, 8.55F + float(i) * .8F, 2.F}, .13F, .8F, i % 2 ? enamel : vermilion);
    for (float y : {10.8F, 12.5F}) {
        b.bar({-2.F, y, .6F}, {-2.F, y, 3.4F}, .11F, steel);
        for (int i = -3; i <= 3; ++i) {
            const float z = 2.F + float(i) * .42F;
            b.bar({-2.46F, y, z}, {-1.54F, y, z}, .056F, graphite);
        }
    }
    b.bulb({-2.F, 13.38F, 2.F}, vermilion, .24F);
    // Two-tone lintel and a checker strip below the upper windows.
    for (int i = 0; i < 24; ++i)
        b.panel({-25.9F + float(i) * .7F, 3.72F, 8.39F}, north, .69F, .38F,
                i % 2 ? graphite : scrap, i % 2 ? steel : mint);
    b.box(-4.25F, 3.65F, 19.98F, 8.7F, .42F, .43F, scrap);
    for (float x : {-7.9F, -.6F}) {
        b.box(x, .14F, 19.96F, .35F, 7.55F, .31F, iron);
        b.box(x, .7F, 20.13F, .22F, 5.4F, .06F, scrap);
        b.box(x, 6.42F, 20.13F, .22F, .74F, .06F, foam);
    }
    workbench(b, -12.5F, 0, 5.8F, scrap);
    workbench(b, -6.F, upper, 5.F, scrap);
    workbench(b, -2.3F, 0, 15.F, scrap);
    for (float x : {-20.F, -9.F}) {
        b.box(x, 3.49F, 4.F, .31F, .15F, 4.6F, foam);
        b.bulb({x, 3.35F, 4.F}, ice, .15F, 7.F);
    }
    // Use a continuous collision slope under the individual steel treads.
    constexpr float foot = -7.9F, landing = -1.62F;
    ramp_z(b, -20.8F, -14.1F, foot, landing, 0, upper, 0, steel, true);
    b.box(-17.45F, 0, landing * .5F, 6.7F, upper, -landing, steel, true);
    constexpr int steps = 20;
    constexpr float run = (landing - foot) / float(steps);
    for (int i = 0; i < steps; ++i) {
        const float z = foot + (float(i) + .5F) * run;
        const float y = upper * float(i) / float(steps);
        b.box(-17.45F, y, z, 6.7F, upper / float(steps), run, steel);
        b.plane(-17.45F, y + .21F, z - run * .3F, 6.65F, .06F, i % 4 ? graphite : scrap);
    }
    for (float x : {-20.7F, -14.2F}) {
        for (float z : {foot, landing, -.25F}) {
            const float y = z == foot ? 0.F : upper;
            b.box(x, y, z, .13F, .93F, .13F, graphite);
        }
        b.bar({x, .93F, foot}, {x, upper + .93F, landing}, .13F, scrap, true);
        b.bar({x, upper + .93F, landing}, {x, upper + .93F, 0}, .13F, scrap, true);
    }
}

void hangar(Block &b) {
    LocalFrame placement{b, 132.F, 290.F, 20.F};
    const Cladding wall{b, 0, 6.6F, oxide, scrap};
    wall.wall(false, -6.5F, -15.3F, 15.3F,
              {{-13.F, -9.F, .95F}, {-4.F, 4.F, 0, 5.F}, {8.F, 12.F, .95F}});
    wall.wall(false, 6.5F, -15.3F, 15.3F, {});
    for (float s : sides) {
        wall.wall(true, s * 15.3F, -6.5F, 6.5F, {{-2.65F, 2.65F, 0, 4.65F}});
        b.plane(0, .038F, s * 2.55F, 30.45F, .18F, scrap);
        workbench(b, s * 7.F, 0, -4.5F, scrap);
        vessel(b, s * 11.45F, 4.62F, 1.44F, 5.15F, rust);
    }
    roof(b, 0, 6.6F, 0, 31, 13.5F, scrap);
    // Park the gantry trolley off the main route, above the repair bench.
    for (float z : {-4.5F, 4.5F}) {
        b.box(0, 5.51F, z, 30.25F, .35F, .3F, iron);
        b.box(0, 5.42F, z, 30.25F, .09F, .47F, pump);
    }
    b.box(7.F, 4.94F, 0, 1.12F, .49F, 9.7F, pump, true);
    b.box(7.F, 4.47F, -3.42F, 1.56F, .49F, 1.4F, graphite);
    for (float side : sides)
        b.bar({7.F + side * .46F, 4.5F, -3.42F}, {7.F + side * .16F, 3.54F, -3.42F}, .066F, steel);
    b.box(7.F, 3.31F, -3.42F, .56F, .29F, .42F, pump);
    b.bar({7.F, 3.36F, -3.42F}, {7.F, 2.95F, -3.42F}, .12F, iron);
    b.bar({7.F, 2.95F, -3.42F}, {6.72F, 2.95F, -3.42F}, .12F, iron);
    b.bar({6.72F, 2.95F, -3.42F}, {6.65F, 3.16F, -3.42F}, .12F, iron);
    for (int i = -9; i <= 9; ++i) {
        const float x = float(i) * .4F;
        b.bar({x, 5.26F, -6.72F}, {x + .27F, 5.65F, -6.72F}, .16F, pump);
    }
    for (int i = -2; i <= 2; ++i) {
        const float x = float(i) * 5.F;
        b.box(x, 5.85F, 0, .32F, .52F, 12.7F, steel, true);
        b.box(x, 0, 6.F, .42F, 6.F, .66F, steel, true);
        b.bar({x, 3.8F, 6.F}, {x, 5.9F, 3.85F}, .25F, scrap);
    }
}
} // namespace buildings

void facilities(Block &b) {
    buildings::shed(b);
    buildings::office(b);
    buildings::shoot_house(b);
    buildings::hangar(b);
}
