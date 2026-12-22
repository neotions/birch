// The motor pool occupies a former heavy assembly line. Crane rails run under
// the three roof monitors, above the crossing reserved for active walkers.
constexpr Color primer{.86F, .22F, .09F}, enamel{1.F, .46F, .1F}, lagoon{.04F, .53F, .58F};

void salvage_rover(Block &b, Vec3 origin) {
    Room rig{b, origin.x, origin.y, origin.z};
    // The lift's crosshead rests on both columns. Four slings hold the axles.
    for (float side : {-1.F, 1.F}) {
        rig.box(6.2F * side, 0, 0, 1.32F, 14.7F, 2, primer, true);
        rig.box(6.2F * side, 0, 0, 2.16F, 1.45F, 3, iron, true);
        rig.box(6.2F * side, 1.45F, 0, 1.85F, .53F, 2.4F, amber);
        rig.box(6.2F * side, 2.25F, 0, .41F, 10.4F, 2.11F, navy);
        for (float v : {-4.6F, 4.6F}) {
            Vec3 top = origin + Vec3{side * 2.4F, 13.3F, v * .7F};
            auto hook = origin + Vec3{side * 3, 6.5F, v};
            duct(b, top, hook, .12F, iron);
            b.drum(hook, .32F, .55F, amber, false, 8);
        }
        rig.box(2.4F * side, 13.15F, 0, .62F, .53F, 7.5F, amber, true);
    }
    rig.box(0, 13.69F, 0, 14, 1.52F, 1.55F, amber, true);
    rig.box(0, 14.37F, 0, 13.7F, .36F, 1.63F, iron);
    rig.box(0, 14.81F, 0, 5, 1.38F, 2.81F, primer);
    rig.box(0, 4.79F, 0, 5.6F, 1.4F, 13.8F, coal, true);
    rig.box(0, 6.18F, 0, 7.1F, 1.27F, 14.4F, enamel, true);
    rig.box(0, 7.45F, -3.35F, 6.66F, 2, 6.94F, porcelain, true);
    for (int i = 0; i < 6; ++i)
        rig.box(0, 9.45F, -6.33F + i * 1.1F, 5.82F, .26F, .62F, iron);
    // Forward rake of the windscreen and the deep face of the radiator.
    rig.box(0, 7.45F, 2.15F, 6.21F, 3.15F, 3.75F, navy, true);
    rig.box(0, 10.6F, 2.36F, 6.62F, .43F, 4.55F, milk, true);
    rig.box(0, 5.42F, 7, 3.46F, 1.81F, .7F, iron, true);
    for (int j = 0; j < 4; ++j)
        rig.box(0, 5.56F + j * .42F, 7.4F, 3, .13F, .11F, stone);
    rig.box(0, 5.1F, 7.25F, 6.45F, .55F, .84F, vermilion, true);
    const Vec3 sill = origin + Vec3{0, 7.45F, 6.55F}, header = origin + Vec3{0, 10.6F, 4.05F};
    pane(b, sill - east * 3.1F, sill + east * 3.1F, header + east * 3.1F, header - east * 3.1F,
         navy);
    b.bar(sill, header, .23F, milk);
    for (float side : {-1.F, 1.F}) {
        auto a = sill + east * (side * 3.1F), c = header + east * (side * 3.1F);
        auto f = raised(c, -3.15F);
        facet(b, a, c, f, glass, true);
        facet(b, a, f, c, glass, true);
        b.bar(a, c, .34F, porcelain);
        rig.box(side * 2.67F, 6.33F, 7.28F, 1.3F, .64F, .17F, foam);
        b.bulb(origin + Vec3{side * 2.67F, 6.66F, 7.42F}, foam, .44F, 5);
        for (int j = -1; j <= 1; ++j) {
            auto hub = origin + Vec3{side * 2.43F, 5.17F, j * 4.6F};
            auto outer = hub + east * (side * 1.78F);
            duct(b, hub, outer, 1.93F, coal, true);
            duct(b, outer, outer + east * (side * .21F), 1.17F, stone);
            for (int k = 0; k < 12; ++k) {
                auto rim = [&](int n) {
                    return Vec3{0, std::cos(circle * n / 12), std::sin(circle * n / 12)};
                };
                auto u = rim(k), v = rim(k + 1);
                b.bar(hub + u * 1.9F, outer + u * 1.9F, .22F, iron);
                facet(b, outer, outer + u * 1.96F, outer + v * 1.96F, coal);
                facet(b, outer, outer + v * 1.96F, outer + u * 1.96F, coal);
                Vec3 cap = outer + east * (side * .22F);
                facet(b, cap, cap + u * 1.17F, cap + v * 1.17F, stone);
                facet(b, cap, cap + v * 1.17F, cap + u * 1.17F, stone);
            }
            rig.box(side * 4.46F, 4.58F, j * 4.6F, .29F, 1.18F, 1.18F, amber);
        }
    }
}

void motor_pool(Block &b, Block &windows, eden::Building site) {
    const float x = site.x, z = site.z, y = site.base;
    Room hall{b, x, y, z};
    b.plane(x, y + .015F, z, 54, 54, stone);
    b.plane(x, y + .023F, z, 19, 54, asphalt);
    b.plane(x, y + .026F, z, 54, 19, asphalt);
    band(b, {x, y + .04F, z}, 10.2F, 10.6F, 0, circle, enamel, 40);
    for (int j = 0; j < 16; ++j) {
        float a = j * circle / 16;
        band(b, {x, y + .049F, z}, 9.4F, 9.77F, a, a + .22F, porcelain, 2);
    }
    // Each tooth is a closed slab. Separate its ceiling from the top face
    // so the motor's clearance ray never sees a roof as a floor above it.
    for (int i = 0; i < 3; ++i) {
        float u = x - 27 + i * 18.F;
        Vec3 a{u, y + 19, z - 27}, c{u, y + 19, z + 27};
        Vec3 rise{18, 6, 0}, thick{0, .68F, 0};
        b.quad(a, a + rise, c + rise, c, iron, stone, true);
        b.quad(a + thick, c + thick, c + rise + thick, a + rise + thick, primer, enamel, true);
        pane(windows, a + east * 18, c + east * 18, c + rise, a + rise, {.15F, .51F, .64F, .69F});
        for (int j = 0; j <= 6; ++j) {
            auto v = a + north * (j * 9.F);
            b.bar(v, v + rise, .63F, milk);
            b.bar(v + east * 18, v + rise, .56F, primer);
            b.bar(raised(v, -2.48F), raised(v + east * 18, -2.48F), .56F, primer, true);
            for (int k = 0; k < 4; ++k) {
                auto t = raised(v + east * (4.5F * k), -2.48F);
                auto tip = v + rise * ((k + .5F) / 4);
                b.bar(t, tip, .36F, iron);
                b.bar(t + east * 4.5F, tip, .36F, iron);
            }
            hall.box(u - x + 9, 16.03F, j * 9.F - 27, 8, .36F, 1.11F, navy);
            hall.box(u - x + 9, 15.94F, j * 9.F - 27, 7.72F, .16F, .74F, foam);
        }
        for (float sign : {-1.F, 1.F}) {
            auto p = sign < 0 ? a : c;
            facet(b, p, p + rise, p + east * 18, primer, true);
            facet(b, p, p + east * 18, p + rise, primer, true);
            b.bar(p + thick, p + rise + thick, .64F, enamel);
        }
        for (float h : {0.F, 2.85F, 6.26F})
            b.bar(raised(a + east * 18, h), raised(c + east * 18, h), .59F, iron);
        for (int k = 1; k < 6; ++k) {
            auto edge = a + north * (9.F * k);
            b.bar(raised(edge, .74F), raised(edge + rise, .74F), .17F, milk);
            b.bulb(raised(edge + east * 9, -3.12F), foam, .45F, 12);
        }
    }
    // Splayed blast-door jambs and half-height armor protect each work bay.
    for (Vec3 n : {east, -east, north, -north}) {
        const Vec3 along = cross(n, up), face = Vec3{x, y, z} + n * 27;
        auto girder = [&](float u, float level, float span, float height, float depth, Color col,
                          bool solid = false) {
            Vec3 p = face + along * u + up * level;
            b.box(p.x, p.y, p.z, n.x ? depth : span, height, n.x ? span : depth, col, solid);
        };
        girder(0, 14.8F, 54, 4.25F, 1.2F, primer, true);
        girder(0, 17.7F, 55, .53F, 1.44F, coal);
        girder(0, 14.14F, 22, .73F, 2.53F, iron, true);
        girder(0, 14.F, 15, .21F, 2.57F, foam);
        for (float s : {-1.F, 1.F}) {
            girder(s * 18.75F, 0, 16.5F, 4.2F, 1, navy, true);
            girder(s * 18.75F, 4, 16.5F, .72F, 1.29F, enamel);
            girder(s * 18.75F, 9.6F, 16.5F, 5.2F, 1, milk, true);
            Vec3 p = face + along * (s * 10.5F), q = face + along * (s * 27);
            pane(windows, raised(p, 4.2F), raised(q, 4.2F), raised(q, 9.6F), raised(p, 9.6F),
                 {.12F, .27F, .36F, .68F});
            for (int k = 0; k <= 4; ++k)
                girder(s * (10.5F + k * 4.1F), 4, .31F, 5.75F, .89F, iron);
            girder(s * 10.3F, 0, 1.75F, 15, 2, primer, true);
            girder(s * 10.3F, 0, 2.1F, 2.98F, 2.3F, iron, true);
            girder(s * 26.15F, 0, 1.7F, 19.2F, 1.88F, iron, true);
            for (int k = 0; k < 5; ++k)
                girder(s * 10.3F, .4F + k * .56F, 2.12F, .24F, 2.37F, amber);
            b.bar(raised(p, 11.4F), raised(face + along * (s * 7.35F), 14.67F), 1.12F, enamel,
                  true);
            for (int k = 0; k < 5; ++k) {
                auto v = face + along * (s * 8.62F) - n * (2 + 2.33F * k);
                b.plane(v.x, y + .047F, v.z, n.x ? 1.73F : .26F, n.x ? .26F : 1.73F, amber);
            }
        }
    }
    salvage_rover(b, {x + 17, y, z - 16.5F});
    // North-west mezzanine and stair; the floor edge over the stairs is open.
    hall.box(-17, 4.52F, -21.7F, 18, .48F, 8.6F, porcelain, true);
    steps(b, x - 22, y, z - 8.2F, 5, 4, 1);
    railing(b, {x - 19.9F, y + 5, z - 17.52F}, {x - 8, y + 5, z - 17.52F}, 4);
    railing(b, {x - 8, y + 5, z - 17.52F}, {x - 8, y + 5, z - 26}, 3);
    for (float u : {-25.F, -10.F})
        hall.box(u, 0, -18.6F, .77F, 4.52F, .77F, iron, true);
    Room office{b, x, y + 5, z};
    office.desk(-14, -23, primer);
    office.desk(-18, -23, navy);
    hall.rack(-15, -22, false);
    hall.desk(-15, -14, iron);
    for (float s : {-1.F, 1.F}) {
        hall.rack(s * 13, 23, false);
        hall.desk(s * 18, 21.5F, primer);
        hall.box(s * 15, 0, 12, 9, 1.94F, 2.44F, primer, true);
        hall.box(s * 15, 1.94F, 12, 9.23F, .17F, 2.62F, iron);
        for (int k = -2; k <= 2; ++k) {
            hall.box(s * 15 + k * 1.7F, .21F, 12, 1.57F, 1.54F, 2.48F, iron);
            for (int j = 0; j < 4; ++j)
                hall.box(s * 15 + k * 1.7F, .41F + j * .38F, 12, .94F, .11F, 2.57F, stone);
        }
        b.drum({x + s * 22, y, z + 17}, 2, 1.36F, iron, true, 12);
        auto joint = Vec3{x + s * 23, y + 6, z + 14};
        b.bar({x + s * 22, y + 1, z + 17}, joint, 1.57F, enamel, true);
        b.bar(joint, {x + s * 18, y + 4.54F, z + 12}, 1.04F, amber, true);
        b.drum(raised(joint, -.94F), 1.27F, 1.9F, navy, true, 8);
        hall.box(s * 18, 3.18F, 12, .49F, 1.55F, .55F, coal);
        b.bulb({x + s * 18, y + 3.19F, z + 12}, ice, .54F, 5);
    }
}

// The berth cantilevers over the wash. A separate north spur takes heavy
// traffic directly to the crossing without going through the terminal hall.
void orbital_berth(Block &b, Vec3 deck) {
    constexpr int slices = 40;
    constexpr float radius = 34;
    Room pad{b, deck.x, deck.y, deck.z};
    b.drum(raised(deck, -2.6F), radius, 2.6F, stone, true, slices);
    b.drum(raised(deck, -2.43F), radius + .19F, 1.12F, navy, false, slices);
    b.drum(raised(deck, -.62F), radius + .21F, .51F, porcelain, false, slices);
    band(b, raised(deck, .016F), .02F, 32.84F, 0, circle, asphalt, slices);
    band(b, raised(deck, .025F), 31.33F, 31.67F, 0, circle, milk, slices);
    for (int i = 0; i < slices; ++i) {
        auto u = spoke(i * circle / slices), v = spoke((i + 1) * circle / slices);
        facet(b, raised(deck, -2.6F), raised(deck + u * radius, -2.6F),
              raised(deck + v * radius, -2.6F), iron, true);
        // Keep a broad open quadrant alongside the transfer apron.
        if (std::max(u.x, v.x) > .17F)
            continue;
        auto a = deck + u * 33.27F, c = deck + v * 33.27F;
        railing(b, a, c, 2);
        b.bar(a, c, .34F, milk);
        b.box(a.x, deck.y - 2.74F, a.z, 1.5F, 3.21F, 1.5F, i % 4 == 0 ? amber : iron);
        if (i % 3 == 0) {
            b.box(a.x, deck.y + .48F, a.z, .67F, 1.15F, .67F, mint);
            b.bulb(raised(a, 1.58F), ice, .64F, 10);
        }
    }
    for (int i = 0; i < 6; ++i) {
        auto radial = spoke((i + .5F) * circle / 6);
        auto p = deck + radial * 23;
        b.drum(raised(p, -94), 3.47F, 89, porcelain, true, 8);
        for (float h : {-30.F, -16.F, -7.F})
            b.drum(raised(p, h), 3.78F, 1.37F, amber, false, 8);
        b.drum(raised(p, -7), 5.2F, 4.42F, iron, true, 8);
        for (float t : {-1.F, 1.F}) {
            auto foot = raised(p, -16), shoulder = raised(p + cross(radial, up) * (11 * t), -3.8F);
            b.bar(foot, shoulder, 2.4F, stone, true);
        }
    }
    pad.box(19, -2.17F, -26, 30, 2.15F, 56, stone, true);
    pad.box(28, -2.54F, 10, 16, 2.52F, 31, stone, true);
    for (float s : {-1.F, 1.F}) {
        pad.box(19 + s * 13, -76, -41, 3, 74, 3, iron, true);
        pad.box(19 + s * 13, -6, -41, 4, 3.82F, 4, porcelain, true);
    }
    b.plane(deck.x + 19, deck.y + .022F, deck.z - 33, 27, 42, asphalt);
    for (float s : {-1.F, 1.F}) {
        b.plane(deck.x + 19 + s * 12.2F, deck.y + .04F, deck.z - 33, .22F, 42, milk);
        b.plane(deck.x + 28, deck.y + .047F, deck.z - 3 + s * 8.84F, 16, .35F, amber);
    }
    for (int i = 0; i < 5; ++i)
        b.plane(deck.x + 19, deck.y + .042F, deck.z - 51 + i * 7, .23F, 4, amber);
    railing(b, deck + Vec3{4.45F, 0, -53}, deck + Vec3{4.45F, 0, -33.5F}, 5);
    Vec3 mooring = deck + Vec3{-10, .03F, 4};
    band(b, mooring, 21.24F, 21.64F, 0, circle, amber, 48);
    for (int i = 0; i < 12; ++i) {
        float turn = (i + .25F) * circle / 12;
        band(b, raised(mooring, .016F), 19.92F, 20.62F, turn, turn + .29F, milk, 3);
    }
    lander(b, mooring);
    for (float s : {-1.F, 1.F}) {
        auto row = deck + (s > 0 ? Vec3{17, 0, 16} : Vec3{2, 0, -18});
        crate(b, row, 2.6F, porcelain);
        crate(b, row + east * 4, 2.69F, navy);
        crate(b, raised(row + east * 4, 2.69F), 1.52F, amber);
        for (int j = 0; j < 3; ++j)
            b.plane(row.x + j * 1.42F, deck.y + .064F, row.z - s * 2, .57F, .94F, amber);
    }
    // Hinged refuelling arm on the far rim.
    auto base = deck - east * 25 + north * 6;
    b.drum(base, 2.7F, 1.42F, iron, true);
    for (float s : {-1.F, 1.F}) {
        auto a = raised(base + north * (s * 1.24F), 1);
        b.bar(a, raised(a, 14), 1.12F, amber, true);
        b.bar(raised(a, 7), raised(a + east * 6, 14), .69F, iron);
        b.bar(raised(a, 14), raised(a + east * 12, 14), 1.17F, porcelain, true);
        b.bar(raised(a + east * 12, 14), raised(a + east * 12, 11), .55F, navy);
    }
    b.bulb(raised(base, 16), vermilion, .74F, 8, Block::Kind::beacon);
}

// Control sits high above the hall's southeast pier. The flared, faceted
// glazing is recessed between the white wind deflector and the radar deck.
void flight_control(Block &b, Vec3 foot) {
    b.drum(foot, 5.45F, 18, porcelain, true, 8);
    for (float h : {2.F, 4.F, 12.F, 16.F})
        b.drum(raised(foot, h), 5.68F, .68F, lagoon, false, 8);
    for (int i = 0; i < 8; ++i) {
        auto v = spoke(circle * i / 8);
        b.bar(foot + v * 5, raised(foot + v * 5, 17), .94F, navy);
    }
    constexpr int panes = 16;
    for (int i = 0; i < panes; ++i) {
        auto a = spoke(i * circle / panes), c = spoke((i + 1) * circle / panes);
        auto belt = [&](float y, float h, float r, float end, Color paint) {
            b.quad(raised(foot + c * r, y), raised(foot + a * r, y), raised(foot + a * end, h),
                   raised(foot + c * end, h), tint(paint, .76F), paint, true);
        };
        belt(15, 19, 5.35F, 11.6F, navy);
        belt(19, 20.17F, 11.6F, 11.6F, milk);
        belt(20.17F, 24.7F, 9.31F, 11.1F, {.11F, .36F, .52F});
        b.bar(raised(foot + a * 9.31F, 20.17F), raised(foot + a * 11.1F, 24.7F), .39F, iron);
        railing(b, raised(foot + a * 11.31F, 20.17F), raised(foot + c * 11.31F, 20.17F), 2);
        if (i % 4 == 0)
            b.bulb(raised(foot + a * 11.55F, 25.23F), ice, .72F, 9);
    }
    b.drum(raised(foot, 19.88F), 11.6F, .29F, porcelain, true, panes);
    b.drum(raised(foot, 24.67F), 11.98F, 1.16F, milk, true, panes);
    b.drum(raised(foot, 25.82F), 10.41F, .65F, lagoon, true, panes);
    b.drum(raised(foot, 26.46F), 5.73F, .84F, navy, true, panes);
    b.drum(raised(foot, 27.29F), 1.47F, 4.5F, porcelain, true, 8);
    auto hub = raised(foot, 32);
    auto axis = normalized(Vec3{.9F, 0, .45F});
    b.bar(hub - axis * 7, hub + axis * 7, 1.43F, amber, true);
    for (int j = -4; j <= 4; ++j) {
        auto p = hub + axis * (1.54F * j);
        b.bar(raised(p, -1), raised(p, 1.73F), .57F, milk);
    }
    for (float s : {-1.F, 1.F}) {
        auto p = raised(foot + east * (s * 5.56F), 26.45F);
        b.bar(p, raised(p, 10 + s * 2), .35F, iron);
        b.bulb(raised(p, 10 + s * 2), vermilion, .85F, 10, Block::Kind::beacon);
    }
}

void spaceport(Block &b, Block &windows, eden::Building site) {
    const float x = site.x, y = site.base, z = site.z;
    Room hall{b, x, y, z};
    orbital_berth(b, {x - 62, y, z + 3});
    b.plane(x, y + .025F, z, 56, 58, porcelain);
    b.plane(x, y + .044F, z, 56, 16, stone);
    for (float s : {-1.F, 1.F}) {
        b.plane(x, y + .056F, z + s * 7.63F, 56, .31F, lagoon);
        b.plane(x + s * 7.77F, y + .064F, z, .23F, 58, navy);
    }
    // A shallow barrel vault over the arrival concourse. The extended west
    // eave casts shade over the loading gates and the short transfer apron.
    auto rib = [&](int i) {
        float t = (i - 4) / 4.F;
        return Vec3{x - 37, y + eden::terminal_rib(i - 4), z + t * 30};
    };
    for (int i = 0; i < 8; ++i) {
        auto a = rib(i), c = rib(i + 1), run = east * 66;
        b.quad(a, a + run, c + run, c, stone, porcelain, true);
        b.quad(a + up, c + up, c + run + up, a + run + up, milk, porcelain, true);
        for (auto v : {Vec3{}, run})
            pane(b, a + v, c + v, c + v + up, a + v + up, lagoon);
        for (float u : {0.F, 8.8F, 26.F, 48.F, 65.87F}) {
            b.bar(a + east * u, c + east * u, u == 0 ? .99F : .59F, navy);
            b.bar(raised(a + east * u, -.34F), raised(c + east * u, -.34F), .19F, mint);
        }
        if (i == 0 || i == 7) {
            auto p = i == 0 ? a : c;
            pane(b, p, p + run, p + run + up, p + up, lagoon);
        }
        b.bar(raised(a, .99F), raised(a + run, .99F), .22F, stone);
    }
    for (Vec3 n : {east, -east, north, -north}) {
        auto along = cross(n, up);
        float halfSpan = n.x ? 29.F : 28.F;
        auto face = Vec3{x, y, z} + n * (n.x ? 28.F : 29.F);
        auto slab = [&](float u, float h, float w, float d, float thickness, Color col,
                        bool solid = false) {
            auto p = face + along * u;
            b.box(p.x, y + h, p.z, n.x ? thickness : w, d, n.x ? w : thickness, col, solid);
        };
        slab(0, 14, halfSpan * 2, 3.5F, 1.5F, milk, true);
        slab(0, 13.87F, 20, .47F, 2.84F, lagoon, true);
        if (n.x) {
            for (int j = 0; j < 8; ++j) {
                auto a = rib(j) + east * (n.x > 0 ? 65.F : 9.F),
                     c = rib(j + 1) + east * (n.x > 0 ? 65.F : 9.F);
                pane(windows, {a.x, y + 16, a.z}, {c.x, y + 16, c.z}, c, a,
                     {.05F, .45F, .55F, .72F});
            }
        }
        for (float s : {-1.F, 1.F}) {
            float span = halfSpan - 9;
            float center = s * (span * .5F + 9);
            slab(center, 0, span, 2.15F, .77F, milk, true);
            slab(center, 2.12F, span, .39F, 1.13F, lagoon);
            slab(center, 9.5F, span, 2, 1.47F, milk, true);
            slab(center, 10.5F, span, .41F, 1.68F, navy);
            auto p = face + along * (s * 9), q = face + along * (s * halfSpan);
            for (float h : {2.15F, 11.5F})
                pane(windows, raised(p, h), raised(q, h), raised(q, h < 3 ? 9.5F : 14.F),
                     raised(p, h < 3 ? 9.5F : 14.F), {.065F, .34F, .49F, .68F});
            for (int j = 0; j <= 5; ++j)
                slab(s * (9 + j * span / 5), 2, .34F, 12, .81F, iron);
            slab(s * 9.55F, 0, 1.64F, 15, 2.13F, lagoon, true);
            slab(s * 9.55F, .61F, .45F, 11, 2.21F, ice);
            slab(s * (halfSpan - .66F), 0, 1.73F, 17.22F, 1.79F, navy, true);
            b.bar(raised(p, 9), raised(p + n * (n.x < 0 ? 7.6F : 1.48F), 16.88F), 1.14F, porcelain,
                  true);
        }
    }
    // Boarding desks face the airfield. A stair at the opposite end
    // reaches the observation lounge and its long ribbon of windows.
    for (float sign : {-1.F, 1.F}) {
        hall.box(-15, 0, sign * 15, 3.2F, 1.37F, 10, lagoon, true);
        hall.box(-15, 1.37F, sign * 15, 3.53F, .18F, 10.47F, milk);
        for (int k = 0; k < 3; ++k) {
            float v = sign * (11.72F + k * 3.3F);
            hall.box(-15, 1.55F, v, .34F, 1.14F, 1.62F, navy);
            hall.box(-15.19F, 1.68F, v, .11F, .86F, 1.28F, ice);
            bench(b, x - 21, y, z + v);
        }
        for (int i = -1; i <= 1; ++i) {
            auto p = Vec3{x - 15 + i * 2.F, y + 9, z + sign * 17};
            b.bar(p, raised(p, 8.84F), .14F, iron);
        }
        hall.box(-15, 7, sign * 17, 6.81F, 2, .47F, navy, true);
        for (int k = 0; k < 4; ++k)
            hall.box(-15, 7.27F + k * .42F, sign * 17, k == 3 ? 5.8F : 4.4F, .14F, .52F,
                     k ? mint : amber);
        hall.box(17, 0, sign * 20, 12, .29F, 11, navy, true);
        for (float k : {-1.F, 1.F})
            hall.box(17 + k * 4.92F, 0, sign * 21, 1.24F, 15, 1.22F, porcelain, true);
        for (int k = -2; k <= 2; ++k) {
            float u = 17 + k * 1.95F;
            hall.box(u, .29F, sign * 19, 1.37F, .94F, 1.43F, k % 2 ? lagoon : amber, true);
            hall.box(u, 1.23F, sign * 19, .56F, .19F, .18F, iron);
            for (float s : {-1.F, 1.F})
                hall.box(u + .51F * s, .29F, sign * 19, .08F, .96F, 1.49F, porcelain);
        }
    }
    steps(b, x + 24, y, z - 8.6F, 6, 4, 1);
    hall.box(17, 5.55F, -23.84F, 18, .45F, 8.4F, milk, true);
    railing(b, {x + 8, y + 6, z - 19.73F}, {x + 21.9F, y + 6, z - 19.73F}, 5);
    railing(b, {x + 8, y + 6, z - 19.73F}, {x + 8, y + 6, z - 28}, 3);
    for (int k = 0; k < 4; ++k)
        bench(b, x + 10.5F + k * 3.06F, y + 6, z - 25);
    flight_control(b, {x + 16, y + 19, z + 16});
}
