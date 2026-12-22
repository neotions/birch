// Stepped housing and transit at the middle crossing. All dimensions
// are metres. The roof decks stay open to the Martian atmosphere.
void roof_plot(Block &b, Vec3 p, int length, unsigned seed) {
    b.box(p.x, p.y, p.z, float(length), .79F, 1.9F, porcelain, true);
    b.box(p.x, p.y + .79F, p.z, length - .35F, .13F, 1.6F, oxide);
    for (int i = 0; i < length; ++i) {
        auto q = p + east * (i + .5F - length * .5F);
        float h = .51F + noise(seed + i) * 1.22F;
        b.box(q.x, q.y + .92F, q.z, .92F, h, 1.31F, i % 2 ? leaf : pine);
        b.box(q.x, q.y + .86F + h, q.z, .69F, .34F, .84F, i % 3 ? grass : amber);
    }
}
// A recessed loggia with a continuous planter parapet and folding shade.
// The outer running deck is a shortcut between the two hillside stairs.
void veranda(Block &b, Vec3 p, float w, float d, float h, bool west) {
    Room r{b, p.x, p.y, p.z};
    r.box(0, -.81F, 0, w, .81F, d, porcelain, true);
    r.box(0, .01F, 0, w - .83F, .045F, d - .8F, stone);
    float u = w * .5F - 2, v = d * .5F - 3.5F;
    r.box(0, h - .54F, -1, w - 1, .64F, d - 1, milk, true);
    r.box(0, h - .74F, -1, w - 1.1F, .23F, d - 1.2F, navy);
    r.box(0, h + .12F, -1, w - 2.2F, .2F, d - 2.4F, stone);
    r.box(0, .04F, -v, w - 4, 1.4F, .65F, milk, true);
    r.box(0, 1.41F, -v, w - 4, h - 2, .51F, glass, true);
    for (float s : {-1.F, 1.F}) {
        for (float t : {-1.F, 1.F}) {
            r.box(s * u, .03F, t * v, 1.28F, h, 1.3F, milk, true);
            r.box(s * u, .27F, t * v, 1.34F, .49F, 1.43F, amber);
        }
        r.box(s * u, 0, 0, 1, 1.35F, 2 * v, milk, true);
        r.box(s * u, 1.35F, -v * .63F, .84F, h - 2, .72F * v, navy, true);
        r.box(s * u, h - 1.33F, 0, 1, .72F, v * 2, milk);
        r.box(s * u, 1.31F, 0, 1.17F, .14F, v * 2, amber);
        for (int j = 0; j < 6; ++j)
            r.box(s * (u - 2.5F), h + .3F, j * 1.5F - 5, 3, .22F, 1.39F, solar);
        for (int i = 0; i < 4; ++i) {
            float x = s * (u - 2 - i * 2.33F);
            r.box(x, h - 1.03F, v + 1.35F, 2.27F, .35F, 3.55F, i % 2 ? milk : amber);
            r.box(x, h - 1.34F, v + 3, 2.27F, .43F, .23F, i % 2 ? milk : amber);
        }
        r.box(s * 5, h - .96F, -1, 5, .28F, .55F, foam);
        r.box(s * 5, h - .96F, -v + .42F, 2, .29F, .48F, amber);
        b.bulb({p.x + s * 5, p.y + h - 1.25F, p.z + v}, amber, .55F, 10);
        r.desk(s * 4, -2, oak, false);
        bench(b, p.x + s * 8, p.y + .055F, p.z - 1.7F);
        roof_plot(b, p + Vec3{s * (u * .63F), .06F, d * .5F - 1.43F}, 6, 81);
    }
    railing(b, p + Vec3{-w * .5F, 0, d * .5F - .2F}, p + Vec3{w * .5F, 0, d * .5F - .2F}, 10);
    railing(b, p + Vec3{-w * .5F, 0, -d * .5F}, p + Vec3{w * .5F, 0, -d * .5F}, 10);
    for (int i = -3; i <= 3; ++i)
        r.box(3.F * i, 1.45F, -v + .31F, .23F, h - 2, .42F, iron);
    if (west) {
        r.box(-8, h + .33F, -2, 5, 1.54F, 5, porcelain, true);
        for (int i = -2; i <= 2; ++i)
            r.box(i - 8.F, h + 1.87F, -2, .62F, .18F, 4, iron);
    }
}
void cliff_homes(Block &b) {
    veranda(b, {-104, 20, -56}, 38, 27, 7, true);
    // External stair from the landing to the roof café.
    b.box(-126.5F, 5.12F, -41, 11, .88F, 5.2F, milk, true);
    steps(b, -130, 6, -43.6F, 14, 4.4F, 1);
    b.box(-125, 19.2F, -71.86F, 15, .8F, 5.04F, milk, true);
    b.box(-116, 19.2F, -70, 9, .8F, 4, milk, true);
    railing(b, {-132, 20, -74}, {-117, 20, -74}, 5);
    for (float z : {-68.F, -49.F})
        b.box(-123, 15, z, 2, 4.7F, 3, porcelain, true);
    veranda(b, {-79, 34, -141}, 30, 24, 6, false);
    b.box(-99, 23.18F, -126, 12, .82F, 5.4F, milk, true);
    steps(b, -102, 24, -128.7F, 10, 4.4F, 1);
    b.box(-99, 33.2F, -149.55F, 12, .8F, 5, milk, true);
    for (int i = 0; i < 2; ++i) {
        float u = -73 + i * 12.F;
        tank(b, u, 37, -196, 5.6F, 15 + i * 4.F);
        b.drum({u, 19, -196}, 6.3F, 18, stone, true);
    }
    // Return feed from the Iceworks along the shelf to the Garden.
    for (float s : {-1.F, 1.F}) {
        std::array<Vec3, 8> route{{{-68 + s, 61, -264},
                                   {-68 + s, 61, -244},
                                   {-49 + s, 61, -226},
                                   {-47 + s, 43, -183},
                                   {-47 + s, 38, -136},
                                   {-47 + s, 18, -115},
                                   {-47 + s, 4, -107},
                                   {-47 + s, 0, -97}}};
        for (size_t j = 1; j < route.size(); ++j) {
            auto a = route[j - 1], c = route[j];
            duct(b, a, c, .83F, porcelain, true);
            auto axis = normalized(c - a);
            duct(b, a, a + axis * 1.46F, 1.03F, j % 2 ? amber : navy);
            b.drum(raised(c, -1), .97F, 1.91F, stone, false, 8);
            if (s < 0 && j < route.size() - 1) {
                float y = ground(c.x, c.z) - 3;
                if (c.y > y + 2) {
                    b.box(c.x + 1, y, c.z, 3, c.y - y - 1, 3, iron, true);
                    b.box(c.x + 1, c.y - 2, c.z, 6, 1, 4, amber, true);
                }
            }
        }
    }
    // Balcony buttresses, lower entrance beds, and a row of trees in the
    // sheltered cut below. The main west stair remains open on both sides.
    for (float x : {-119.F, -111.F, -97.F, -89.F}) {
        b.box(x, .05F, -39, 1.72F, 5.45F, 1.13F, stone, true);
        b.box(x, 4.87F, -39, 2.25F, .34F, 1.38F, amber);
    }
    for (int i = 0; i < 5; ++i) {
        Vec3 v{-72.F + 6 * i, 0, -81.F - i * 1.31F};
        b.drum(v, 2.65F, .92F, milk, true);
        tree(b, raised(v, .92F), 5.2F + noise(i) * 3.5F, i + 31);
    }
}
// The east market hall crosses the truck road on a suspended arcade.
// Both ends can be approached on foot. Titan traffic goes underneath.
void arcade(Block &b, Block &windows) {
    b.box(108, 13.64F, -1, 8, 1.36F, 60, navy, true);
    b.box(108, 14.58F, -1, 8.4F, .42F, 60, porcelain);
    b.box(108, 19.9F, -1, 8.72F, .76F, 60, milk, true);
    b.box(108, 20.66F, -1, 8.87F, .32F, 60, amber);
    for (float s : {-1.F, 1.F}) {
        float x = 108 + 3.85F * s;
        b.box(x, 15, -1, .48F, .98F, 60, milk, true);
        pane(windows, {x, 15.98F, -31}, {x, 15.98F, 29}, {x, 19.9F, 29}, {x, 19.9F, -31},
             {.08F, .34F, .53F, .71F});
        for (int j = 0; j <= 10; ++j) {
            float z = -31 + j * 6.F;
            b.box(x, 15.98F, z, .48F, 4, .31F, navy);
            b.box(108, 19.65F, z, 6.42F, .16F, .42F, j % 2 ? iron : ice);
            if (s > 0 && j % 3 == 1)
                b.bulb({108, 19.4F, z}, ice, .46F, 8);
        }
        auto v = Vec3{108, 0, -1 + s * 24};
        b.box(v.x, 0, v.z, 7, 14, 5.6F, porcelain, true);
        b.box(v.x, 2, v.z, 7.3F, 1.23F, 5.9F, navy);
        for (float t : {-1.F, 1.F}) {
            auto foot = v + east * (t * 3.75F);
            b.bar(raised(foot, 8), raised(foot - north * (s * 6), 14), .87F, amber, true);
            duct(b, foot, raised(foot, 13.8F), .52F, iron, true);
        }
    }
    // Stacked freight balconies above the two loading bays. The
    // uninterrupted ribbon of windows carries the colour of the span.
    for (float s : {-1.F, 1.F}) {
        const float z = s * 22;
        b.box(120, 0, z, 18, .19F, 12, stone, true);
        for (float x : {113.4F, 126.F}) {
            b.box(x, 0, z + 4 * s, 1.6F, 20.7F, 1.9F, navy, true);
            b.box(x, .2F, z + 4 * s, 1.91F, 3.2F, 2.28F, milk, true);
            b.bar({x, 3, z + s * 4}, {x, 6.6F, z - s * 4}, 1, porcelain, true);
            float u = x + (x < 120 ? 1.41F : -1.41F);
            duct(b, {u, 0, z + 4 * s}, {u, 18, z + 4 * s}, .59F, navy, true);
            for (int k = 0; k < 4; ++k)
                b.drum({u, 2 + k * 4.F, z + 4 * s}, .68F, .42F, amber);
        }
        for (int k = 0; k < 2; ++k) {
            const float h = 6.25F + 7.26F * k;
            b.box(120, h, z, 17, 1.45F, 12.8F, milk, true);
            b.box(120, h + .18F, z, 17.12F, .42F, 12.92F, navy);
            b.box(120, h + 1.45F, z, 14, 4.77F, 9, glass, true);
            b.box(120, h + 1.45F, z, 14.3F, 1.39F, 9.3F, porcelain);
            b.box(120, h + 5.8F, z, 14.5F, .68F, 9.5F, porcelain);
            for (int j = 0; j < 6; ++j)
                b.box(113 + j * 2.8F, h + 2.8F, z - s * 4.5F, .19F, 3.1F, .25F, iron);
            for (int j = -1; j <= 1; ++j)
                b.box(127, h + 2.8F, z + j * 2.35F, .26F, 3.1F, .18F, iron);
            railing(b, {128, h + 1.45F, z - 6}, {128, h + 1.45F, z + 6}, 4);
            railing(b, {112, h + 1.45F, z - s * 6}, {128, h + 1.45F, z - s * 6}, 6);
        }
        b.box(120, 19.72F, z, 16.8F, 1.15F, 12.89F, milk, true);
        b.box(120, 20.83F, z, 17, .25F, 13, amber);
        for (int k = 0; k < 3; ++k) {
            b.box(114 + k * 5.F, 6.06F, z - s * 5, 3, .19F, .74F, foam);
            auto v = Vec3{122 + k * 2.31F, .19F, z - s * 2};
            crate(b, v, 2.13F, k == 2 ? amber : milk);
            if (k == 0)
                crate(b, raised(v, 2.13F), 1.78F, iron);
        }
        if (s > 0)
            tender(b, {116, .19F, z}, vermilion);
    }
    // Off-axis stairs to avoid the market doorway.
    b.box(117, 14.26F, 31.42F, 26, .74F, 4.84F, milk, true);
    steps(b, 135, 0, 29, 15, 5, -1);
    b.box(133, 14.26F, 58.89F, 9, .74F, 4.58F, milk, true);
    b.box(129.8F, 14.26F, 46, 4.4F, .74F, 30, porcelain, true);
    b.box(108, 14.26F, -33.5F, 8, .74F, 5, milk, true);
    steps(b, 108, 0, -63.6F, 15, 5, -1);
    for (float x : {104.F, 112.F})
        railing(b, {x, 15, -31}, {x, 15, -36}, 2);
    railing(b, {104, 15, 33.6F}, {127, 15, 33.6F}, 7);
    railing(b, {127.9F, 15, 33.6F}, {127.9F, 15, 60}, 8);
    for (float z : {36.F, 52.F}) {
        b.box(130, 0, z, 1.4F, 14.25F, 1.5F, navy, true);
        b.box(130, 10, z, 1.52F, .72F, 1.68F, amber);
    }
}
// The ore line runs uphill from A to B. The switching gantries are
// also piloting landmarks above the blind bend in the west perimeter.
void ore_line(Block &b) {
    constexpr Color lead{.29F, .35F, .42F}, orange{.94F, .39F, .07F};
    constexpr std::array<Vec3, 7> towers{{{-294, 53, -78},
                                          {-310, 63, -112},
                                          {-324, 69, -184},
                                          {-322, 76, -237},
                                          {-245, 85, -330},
                                          {-154, 79, -327},
                                          {-110, 67, -308}}};
    for (size_t i = 1; i < towers.size(); ++i) {
        Vec3 a = towers[i - 1], c = towers[i];
        auto dir = normalized(c - a), across = normalized(cross(dir, up));
        b.bar(a, c, 1.42F, lead, true);
        for (float s : {-1.F, 1.F}) {
            Vec3 d = across * (s * 1.55F);
            b.bar(a + d, c + d, .47F, iron);
            b.bar(raised(a + d, .34F), raised(c + d, .34F), .19F, amber);
        }
        for (int j = 0; j < 12; ++j) {
            auto v = a + (c - a) * (j / 12.F);
            b.bar(v - across * 1.83F, v + across * 1.83F, .33F, stone);
        }
        if (i + 1 < towers.size()) {
            float y = ground(c.x, c.z) - 9;
            b.box(c.x, y, c.z, 4.8F, c.y - y - 1, 4.8F, porcelain, true);
            b.box(c.x, y + 3, c.z, 6.4F, 9, 6.4F, iron, true);
            for (float h : {1.F, 6.F})
                b.box(c.x, c.y - h - 1, c.z, 5.3F, 1, 5.3F, navy);
            b.box(c.x, c.y - 2, c.z, 8, 2.26F, 8, orange, true);
            for (float t : {-1.F, 1.F}) {
                auto corner = c + across * (3.2F * t);
                b.bar(raised(corner, -1), raised(corner, 3), .32F, iron);
                b.bulb(raised(corner, 3), vermilion, .73F, 8, Block::Kind::beacon);
            }
        }
        if (i == 2 || i == 4 || i == 5) {
            Vec3 v = a + (c - a) * (i == 2 ? .32F : .65F);
            auto floor = raised(v, -9.5F);
            b.bar(v, raised(v, -4), 1.76F, iron, true);
            b.box(v.x, v.y - 3, v.z, 4, 1, 4, amber);
            b.box(v.x, floor.y, v.z, 7, 5.7F, 11, orange, true);
            b.box(v.x, floor.y + 2.2F, v.z, 7.11F, 2.17F, 11.14F, navy);
            b.box(v.x, floor.y - .68F, v.z, 7.6F, .8F, 11.7F, iron, true);
            b.box(v.x, floor.y + 5.31F, v.z, 7.5F, .66F, 11.55F, milk);
            for (float s : {-1.F, 1.F})
                for (int j = -2; j <= 2; ++j)
                    b.box(v.x + 3.55F * s, floor.y, v.z + j * 2.46F, .21F, 5.5F, .23F, milk);
        }
    }
}
// Paved loading courts are fit to each site, with hardware either side
// of the capture lanes. Raised canopies shelter the maintenance bays.
void yards(Block &b) {
    b.plane(-295, 28.012F, -55, 92, 82, stone);
    b.plane(-288, 28.019F, -58, 63, 59, iron);
    for (int i = 0; i < 8; ++i) {
        float z = -91 + i * 8.8F;
        b.plane(-329, 28.03F, z, 21, .19F, milk);
        if (i == 3 || i == 4)
            continue;
        if (i % 2)
            tender(b, {-326, 28, z + 4}, i == 1 ? vermilion : amber);
        else {
            for (int k = 0; k < 3; ++k)
                crate(b, {-334 + k * 4.F, 28, z + 4}, 2.41F, k == 1 ? amber : navy);
        }
    }
    for (float x : {-318.F, -257.F}) {
        streetlight(b, {x, 28, -92}, 8);
        streetlight(b, {x, 28, -21}, 6);
        for (int j = 0; j < 4; ++j) {
            auto v = Vec3{x, 28, -26 + j * 2.F};
            b.drum(v, .48F, 1.43F, iron, true, 8);
            b.drum(raised(v, 1.1F), .51F, .44F, amber, false, 8);
        }
    }
    b.plane(-88, 48.012F, -288, 96, 78, stone);
    b.plane(-88, 48.03F, -288, 66, 54, navy);
    for (float s : {-1.F, 1.F}) {
        float x = -88 + 39 * s;
        for (int i = 0; i < 4; ++i) {
            float z = -319 + i * 7.F;
            b.drum({x, 48, z}, 3.06F, 6, navy, true);
            b.drum({x, 54, z}, 2.68F, .82F, porcelain, true);
            b.drum({x, 52, z}, 3.16F, .59F, ice);
        }
        streetlight(b, {x, 48, -265}, 6);
        for (int j = 0; j < 8; ++j)
            b.plane(-88 + s * (j * .94F + .53F), 48.05F, -257, .46F, 4, milk);
        crate(b, {-88 + 29 * s, 48, -254}, 2.77F, navy);
        crate(b, {-88 + 24 * s, 48, -254}, 2.22F, milk);
    }
    // Solar buffer banks follow the service trench behind the collector.
    for (int k = 0; k < 5; ++k) {
        float x = 146 + k * 7.F;
        b.box(x, -18, 314, 6.1F, 5.18F, 9, navy, true);
        for (int i = 0; i < 6; ++i)
            b.box(x, -17.64F + i * .82F, 314, 6.39F, .26F, 9.43F, i == 4 ? amber : stone);
        b.box(x, -12.82F, 314, 6.3F, .42F, 9.13F, milk);
        duct(b, {x, -13.2F, 315}, {x, -13.2F, 327}, .61F, amber);
    }
    for (float s : {-1.F, 1.F}) {
        float x = 112 + s * 42;
        for (int j = 0; j < 3; ++j) {
            auto v = Vec3{x + j * 5, -18, 256};
            b.box(v.x, -18, 256, 3.78F, 1.68F, 4, porcelain, true);
            for (float t : {-1.F, 1.F}) {
                b.drum(raised(v + east * t, 1.68F), .54F, 4.1F, iron, true);
                for (int h = 0; h < 6; ++h)
                    b.drum(raised(v + east * t, 2.45F + h * .57F), .87F, .21F, amber, false, 8);
            }
        }
    }
    // Freight inspection at E.
    b.plane(302, 28.012F, 63, 77, 66, stone);
    for (int i = -2; i < 3; ++i) {
        float z = 65.F + 13.F * i;
        if (!i)
            continue;
        b.plane(329, 28.027F, z, 22, 11, asphalt);
        for (int j = 0; j < 3; ++j) {
            auto p = Vec3{324 + 4.F * j, 28, z};
            crate(b, p, 2.64F, i % 2 ? mint : porcelain);
            if (j != 2 && i > 0)
                crate(b, raised(p, 2.64F), 1.89F, navy);
        }
    }
    for (float z : {44.F, 85.F}) {
        streetlight(b, {319, 28, z}, 7);
        streetlight(b, {339, 28, z}, 7);
    }
}
// Pilots leaving the motor pool can climb the pipe maintenance deck
// for a view down the gorge. Its canopy is open toward the viaduct.
void lookout(Block &b) {
    steps(b, -257, 28, -44.4F, 10, 4, -1);
    b.box(-254, 37, -21.5F, 14, 1, 9, porcelain, true);
    b.box(-254, 36.7F, -21.5F, 14.3F, .51F, 9.21F, navy, true);
    b.box(-254, 38, -21.5F, 13.75F, .05F, 8.75F, stone);
    railing(b, {-247, 38, -25.9F}, {-247, 38, -17.1F}, 3);
    railing(b, {-255, 38, -25.9F}, {-247, 38, -25.9F}, 3);
    railing(b, {-261, 38, -17.1F}, {-247, 38, -17.1F}, 4);
    for (float z : {-25.3F, -17.8F}) {
        b.box(-260, 28, z, 1.64F, 15.8F, 1.32F, iron, true);
        b.box(-250, 28, z, 1.68F, 9, 1.54F, stone, true);
        b.bar({-250, 31, z}, {-247.47F, 36.72F, z}, .85F, amber, true);
        b.bar({-260, 40, z}, {-254, 43.72F, z}, .54F, amber, true);
    }
    b.box(-257, 43.65F, -21.5F, 10, .82F, 10, porcelain, true);
    b.box(-257, 43.52F, -21.5F, 10.3F, .33F, 10.23F, navy);
    for (int j = 0; j < 2; ++j) {
        float x = -253.3F - 1.25F * j;
        duct(b, {x, 42.92F, -26}, {x, 42.92F, -16.8F}, .51F, iron, true);
        duct(b, {x, 42.92F, -16.8F}, {x, 28, -16.8F}, .51F, iron, true);
        for (int k = 0; k < 3; ++k)
            b.drum({x, 31 + k * 5.F, -16.8F}, .64F, .55F, amber);
    }
    crate(b, {-250, 38, -18.73F}, 2.07F, navy);
    crate(b, {-248.35F, 38, -19.28F}, 1.24F, amber);
    b.box(-251.87F, 43.18F, -20, 1, .4F, 2.37F, foam);
    b.bulb({-251.87F, 43, -20}, amber, .81F, 8);
}
// Both portal houses sit on the solid ground above the buried tube.
// Three staggered frames carry the pipe bundle down each open cut.
void portals(Block &b) {
    for (float s : {-1.F, 1.F}) {
        Color stripe = s < 0 ? ice : amber;
        for (int i = 0; i < 3; ++i) {
            float z = s * (184 + 24 * i), h = eden::grade(40, z);
            for (float t : {-1.F, 1.F}) {
                float x = 40 + 9 * t;
                b.box(x, h - 4, z, 1.96F, 9, 2.47F, navy, true);
                b.box(x, h + .37F, z, 2.27F, 3.35F, 2.81F, porcelain, true);
                b.box(x, h + 3.31F, z, 2.37F, .59F, 2.91F, stripe);
                b.box(x, h + .74F, z + s * 1.47F, .85F, 2, .14F, iron);
                b.bar({x, h + 2, z}, {x - 3 * t, h + 5, z}, .6F, stripe, true);
                if (i < 2) {
                    Vec3 p{x, h + 6, z}, q{x, eden::grade(x, z + s * 24) + 6, z + s * 24};
                    duct(b, p, q, .63F, milk, true);
                    auto axis = normalized(q - p);
                    for (int k = 0; k < 3; ++k) {
                        auto v = p + (q - p) * (k / 3.F);
                        duct(b, v, v + axis * 1.3F, .78F, k == 0 ? stripe : iron);
                    }
                }
            }
            b.box(40, h + 4.1F, z, 21.4F, 1.16F, 2.8F, porcelain, true);
            b.box(40, h + 4.38F, z, 17.52F, .52F, 2.94F, navy);
            for (int j = -1; j <= 1; ++j)
                b.box(40 + j * 4.5F, h + 4.41F, z + 1.51F * s, 3.2F, .46F, .13F, stripe);
            b.bulb({40, h + 3.72F, z}, stripe, .89F, 13);
        }
        float z = 171 * s, h = eden::grade(40, z);
        b.box(40, h - 6, z, 24, 9, 21, navy, true);
        b.box(40, h + 2.81F, z, 24.42F, .66F, 21.52F, milk, true);
        for (float t : {-1.F, 1.F}) {
            float x = 40 + 6 * t;
            if (s < 0) {
                tank(b, x, h + 3.47F, z, 4, 11 + 3 * t);
                duct(b, {x, h + 6, z}, {x, h + 6, z + 11.9F * s}, .78F, porcelain, true);
            } else {
                b.drum({x, h + 3.47F, z}, 4.74F, 2, iron, true);
                b.drum({x, h + 5.44F, z}, 4.14F, .29F, coal);
                for (int j = 0; j < 8; ++j) {
                    auto dir = spoke(circle * j / 8);
                    Vec3 a{x, h + 5.79F, z};
                    b.bar(a + dir * .72F, a + dir * 3.9F, .68F, stone);
                }
                b.drum({x, h + 5.66F, z}, 1.25F, 1, amber, true);
            }
            for (int k = -2; k <= 2; ++k) {
                float u = z + k * 3.62F;
                b.box(40 + 12 * t, h - 3, u, .47F, 5.94F, 1.61F, stone);
                b.box(40 + 12.1F * t, h + 1.4F, u, .59F, 1.04F, 1.64F, stripe);
            }
        }
    }
}
void streetscape(Block &b, Block &windows) {
    portals(b);
    lookout(b);
    ore_line(b);
    yards(b);
    cliff_homes(b);
    arcade(b, windows);
}
