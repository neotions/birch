// Freight loaders run on paired rails. The blue line is inset into the
// service road shoulders beyond the hangar, with marker lamps at the joints.
void roads(Block &b) {
    b.box(0, -2, 0, 300, 2, 188, basalt, true);
    for (float sign : sides) {
        b.box(0, -2, sign * 93.44F, 300, 5, 1.12F, iron, true);
        b.box(sign * 149.44F, 0, 0, 1.12F, 4, 188, iron, true);
        for (int i = -11; i <= 11; ++i)
            b.box(i * 13.F, 2.85F, sign * 93.44F, 6, .24F, 1.21F, signal);
        axial_docks(b, sign, Condition::intact);
    }
    paving(b, {-149, 0, 10}, {149, 0, 10}, 28, asphalt, 3.8F);
    paving(b, {-22, 0, -54}, {112, 0, -54}, 24, iron, 2.35F);
    paving(b, {90, 0, -42}, {90, 0, -4}, 26, iron, 3.F);
    shelter(b, {-22, .01F, -54}, -1, 8, 5);
    for (int i = 0; i < 10; ++i) {
        const float x = 9.F * i;
        for (float s : sides) {
            const float rail = -54 + s * 3.4F;
            b.plane(x, .04F, rail, 8.97F, .31F, soot);
            b.plane(x, .054F, rail, 8.92F, .11F, stone);
            b.plane(x, .04F, rail + s * .34F, 8.87F, .08F, tungsten);
            b.plane(x, .04F, -54 + s * 6.32F, 8.56F, .1F, porcelain);
            for (int k = -4; k <= 4; ++k)
                b.plane(x + .67F * k, .041F, -54 + s * 6.91F, .23F, .68F, stone);
        }
    }
    for (int i = -1; i <= 8; ++i) {
        const float x = 9.F * i;
        b.plane(x, .046F, -54, 8.82F, 5.93F, railBlue);
        b.plane(x, .052F, -54, 8.61F, 5.62F, asphalt);
        for (float s : sides) {
            b.plane(x, .06F, -54 + s * 2.46F, 7.81F, .38F, iron);
            b.plane(x, .063F, -54 + s * 2.46F, 7.69F, .12F, graphite);
            b.plane(x, .051F, -54 + s * 4.37F, 8.84F, .93F, graphite);
            for (int j = -7; j <= 7; ++j)
                b.plane(x + .56F * j, .067F, -54 + s * 4.37F, .27F, .86F, iron);
            b.plane(x, .065F, -54 + s * 5.03F, 7.62F, .13F, oxide);
        }
    }
    for (float s : sides) {
        const float exitX = 90 + s * 7.1F;
        const float edgeZ = 10 + s * 7.1F;
        const float run = edgeZ + 46.F;
        b.plane(exitX, .04F, edgeZ - run * .5F, .18F, run, laneBlue);
        b.plane(-20, .046F, 10 + s * 10.72F, 250, .14F, stone);
        b.plane((exitX - 105) * .5F, .046F, edgeZ, exitX + 105, .18F, laneBlue);
        for (int i = -12; i <= 9; ++i) {
            const float x = i * 10.F;
            b.plane(x, .041F, 10 + s * 3.35F, 4.F, .13F, stone);
            if (x < -105 || x > exitX)
                continue;
            b.plane(x, .061F, edgeZ, .96F, .36F, basalt);
            b.plane(x, .084F, edgeZ, .71F, .1F, ice);
        }
    }
}

// Narrow bronze-framed windows, occupied and unoccupied in runs by floor.
// The first impact lands on the central wall, exactly at z = -79.
void exchange(Block &b) {
    for (int i = -4; i <= 4; ++i) {
        const float x = i * 26.F;
        const float z = i == 0 ? -79.F : (i % 2 ? -82.F : -81.F);
        const int floors = i == 0 ? 8 : 4 + int(hash(18 + i) % 9);
        const float top = 2.F + floors * 4;
        b.box(x, 0, z - 6, 25.6F, top, 12, railBlue, true);
        for (int k = 0; k < floors; ++k) {
            const float y = 1.F + 4 * k;
            b.box(x, y, z, 25.78F, .68F, .74F, k % 4 ? stone : ivory);
            for (int col = -4; col <= 4; ++col) {
                const auto at = Vec3{x + col * 2.68F, y + .82F, z + .06F};
                b.panel(at, north, 2.47F, 2.9F, basalt, glass);
                b.window(at + up * 1.45F, north, 2.35F, 2.74F, 33 * (i + 4) + k, col + 4);
            }
        }
        for (float s : sides) {
            b.box(x + 12.46F * s, 0, z, .92F, top + 1, 1.44F, ivory, true);
            b.box(x + 11.81F * s, 0, z + .67F, .26F, top, .28F, bronze);
        }
        b.box(x, top - 1, z - 5.74F, 25.8F, 1, 13, ivory);
        b.box(x, top, z - 6, 12, 2, 7, iron, true);
        if (i % 2 == 0) {
            b.box(x - 4, top, z - 4, .44F, 8, .44F, iron);
            b.box(x - 4, top + 7, z - 4, .49F, .7F, .49F, safety);
            b.bulb({x - 4, top + 8.04F, z - 4}, safety, .45F, 8, Block::Kind::beacon);
        }
    }
    b.box(0, 23.74F, -78.35F, 23, 5.74F, 1, bronze, true);
    // The exchange control room overlooks the loading tracks.
    for (int i = -3; i <= 3; ++i) {
        const float x = 3.2F * i;
        b.panel({x, 24.21F, -77.8F}, north, 3.04F, 4.7F, basalt, glass);
        b.window({x, 26.56F, -77.74F}, north, 2.94F, 4.58F, 119, i + 3);
        b.box(x, 28.97F, -77.64F, 3.16F, .19F, 1.06F, ivory);
    }
    b.box(0, 0, -71, 24, 6, 14, iron, true);
    b.box(0, 5.23F, -64.F, 24.35F, .76F, 1, bronze);
    b.box(0, 3.48F, -63.64F, 5.2F, .81F, .82F, railBlue);
    b.box(0, 3.69F, -63.15F, 4.67F, .19F, .23F, workLight);
    b.bulb({0, 3.44F, -63.08F}, ice, .32F, 7);
    for (float s : sides) {
        b.panel({s * .83F, 0, -63.94F}, north, 1.58F, 3.26F, basalt, railBlue);
        b.panel({s * .83F, 1.65F, -63.9F}, north, 1.29F, 1.07F, glass, ice);
        b.box(s * .14F, .94F, -63.84F, .11F, .71F, .17F, copper);
        b.box(s * 4.16F, .18F, -63.83F, 1.59F, 4.92F, .38F, basalt);
        for (float pipe : {3.75F, 4.16F, 4.57F})
            b.box(s * pipe, .19F, -63.57F, .27F, 4.94F, .24F, bronze);
        for (float y : {.32F, 2.04F, 4.51F})
            b.box(s * 4.16F, y, -63.43F, 1.52F, .15F, .19F, stone);
        b.panel({s * 8.6F, .25F, -63.94F}, north, 4.92F, 4.71F, soot, basalt);
        for (int i = 0; i < 8; ++i)
            b.box(s * 8.6F, .42F + .55F * i, -63.81F, 4.57F, .33F, .41F, iron);
    }
}

void freight(Block &b) {
    b.box(44, 0, -73, 58, 17, 12, railBlue, true);
    b.box(44, 16.14F, -67, 59, .85F, 1.25F, ivory, true);
    b.box(44, 15.67F, -66.82F, 59, .24F, 1.43F, oxide);
    for (float x : {22.F, 36.F, 50.F, 64.F}) {
        b.panel({x, .08F, -66.94F}, north, 12, 12, basalt, iron);
        for (float s : sides) {
            b.box(x + s * 6.4F, 0, -66.61F, .87F, 14, 1, oxide, true);
            b.box(x + s * 6.4F, .08F, -66, .29F, 8.9F, .21F, workLight);
            for (int k = 0; k < 9; ++k) {
                const float y = .21F + 1.26F * k;
                b.panel({x + s * 2.95F, y, -66.83F}, north, 5.77F, 1.14F, iron, stone);
                b.panel({x + s * 5.25F, y, -66.72F}, north, .94F, .48F, basalt, bronze);
            }
        }
        b.box(x, 12.24F, -66.17F, 12, .41F, 1.94F, iron, true);
        b.box(x, 11.98F, -65.72F, 5.27F, .24F, .51F, ivory);
        b.bulb({x, 11.61F, -65.43F}, ice, .47F, 11);
        for (float s : sides) {
            b.box(x + s * 4.71F, 12.64F, -66.54F, 1.98F, 2.74F, .98F, iron);
            for (int i = 0; i < 4; ++i)
                b.box(x + s * 4.71F, 13.04F + .54F * i, -66.F, 1.71F, .17F, .18F, stone);
        }
        cargo(b, x, 0, -43, x == 36 || x == 64 ? oxide : railBlue, 9, 3.75F, 4);
        if (x != 50)
            cargo(b, x + 1, 3.76F, -43, ivory, 6, 3, 3.75F);
        // Shoulder-high cover in the service strip outside the troop lane.
        cargo(b, x - 3, 0, -61.94F, iron, 3, 1.24F, 2);
        cargo(b, x + 4, 0, -46.94F, bronze, 3.27F, 1.08F, 1.63F);
    }
    // A transfer bridge carries sealed return canisters across the pilot lane.
    for (float x : {17.F, 44.F, 71.F}) {
        for (float s : sides) {
            const float z = -54 + s * 9.18F;
            b.box(x, 0, z, 2.73F, 14, 2.4F, railBlue, true);
            b.box(x, 0, z, 3.13F, 1.44F, 2.81F, graphite, true);
            b.box(x - 1.29F, 1.38F, z, .38F, 9.33F, 2.2F, oxide);
            for (float k : sides)
                b.box(x - 1.49F, 1.45F, z + .8F * k, .17F, 9.25F, .14F, copper);
            for (float y : {1.49F, 3.97F, 9.46F, 11.4F}) {
                b.box(x, y, z, 3.26F, .55F, 2.61F, iron);
                b.box(x - 1.7F, y + .07F, z, .22F, .37F, 1.62F, y < 2 ? ice : stone);
            }
            b.bar({x, 6, z}, {x, 12, z - s * 4.88F}, 1.21F, ivory, true);
            b.bar({x - .66F, 6, z}, {x - .66F, 12, z - s * 4.88F}, .29F, oxide);
            b.box(x - 1.31F, 8.3F, z - s * 2, 1.35F, 1.06F, 1.34F, graphite);
            b.box(x - 1.35F, 8.21F, z - s * 2, 1.11F, .13F, .97F, workLight);
            b.bulb({x - 1.5F, 8.04F, z - s * 2}, ice, .53F, 12);
        }
        b.box(x, 11.7F, -54, 3.36F, 1.25F, 21, graphite, true);
        b.box(x, 14, -54, 3.13F, .76F, 21, ivory, true);
        for (int k = 0; k < 10; ++k) {
            const float z = -64 + 2.F * k;
            const float h = k % 2 ? 14.F : 12.82F;
            b.bar({x - 1.23F, h, z}, {x - 1.23F, 26.82F - h, z + 2}, .33F, oxide);
        }
        for (float z : {-62.F, -46.F}) {
            b.box(x, 11.44F, z, 3.65F, .31F, 3.82F, ivory);
            b.box(x - 1.71F, 12, z, .32F, .21F, 3.43F, workLight);
        }
    }
    for (float z : {-50.F, -58.F}) {
        b.box(44, 14.82F, z, 55, 1.32F, 1.73F, railBlue, true);
        b.box(44, 15.46F, z, 55, .25F, 1.83F, copper);
    }
    for (const float x : {31.F, 57.F}) {
        const float z = x < 40 ? -50.F : -58.F;
        b.box(x, 13.24F, z, 8.88F, 1.6F, 3.24F, oxide, true);
        for (float f : sides) {
            const float edge = x + 3.38F * f;
            for (float side : sides)
                b.box(edge, 9.65F, z + side * 1.32F, .14F, 3.94F, .13F, stone);
            b.box(edge, 6.64F, z, .62F, 3.29F, 3.54F, iron, true);
            b.box(edge, 6.44F, z, .82F, .35F, 3.74F, oxide);
        }
        cargo(b, x, 6.8F, z, ivory, 6.13F, 2.99F, 3.17F);
        b.box(x, 6.61F, z, 6.13F, .22F, 3.21F, graphite, true);
        b.box(x, 6.42F, z, 4.09F, .2F, .37F, amberLamp);
        b.bulb({x, 6.22F, z}, tungsten, .42F, 8);
    }
}

// An eight-jaw pressure seal behind Orion lets crews remove a chassis
// without opening the main sortie tunnel to vacuum.
void transfer_lock(Block &b) {
    b.box(109, 0, -43, 3, 20, 51, graphite, true);
    b.box(106, 0, -54, 3, 16, 17, railBlue, true);
    constexpr Vec3 hub{104, 7.65F, -54};
    for (int j = 0; j < 8; ++j) {
        const float angle = (j + .5F) * turn * .5F;
        const Vec3 u{0, std::sin(angle), std::cos(angle)};
        const Vec3 v{0, std::cos(angle), -std::sin(angle)};
        const auto rim = [&](float r, float offset, float depth, Color c) {
            const auto joint = hub + u * r - east * offset;
            const auto edge = v * (r * .42F);
            b.bar(joint - edge, joint + edge, depth, c);
        };
        rim(6.85F, 0, 1.43F, iron);
        rim(6.87F, .75F, .31F, ivory);
        rim(6.2F, .49F, .63F, graphite);
        rim(6.11F, .87F, .22F, workLight);
        rim(5.66F, .3F, .45F, copper);
        rim(5.18F, .1F, .49F, iron);
        rim(3.28F, .12F, .25F, stone);
        const auto stem = hub + east * .35F;
        b.bar(stem + u * 1.5F, stem + u * 5 - v * 1.76F, .23F, graphite);
        b.bar(stem + u * 1.5F + v * .16F, stem + u * 5 - v * 1.6F, .075F, stone);
        const auto clamp = hub + u * 6.78F - east * .92F;
        b.bar(clamp - u * .64F, clamp + u * .46F, .74F, oxide);
        b.bar(clamp - u * .49F - east * .4F, clamp + u * .23F - east * .4F, .13F, amberLamp);
    }
    b.box(104, 6.3F, -54, .93F, 2.7F, 2.7F, iron);
    b.box(103.48F, 6.42F, -54, .19F, 2.46F, 2.46F, graphite);
    b.hull(104, 0, -54, 2.93F, 15.21F, 15.21F);
    for (float s : sides) {
        b.bulb(hub + north * (5.87F * s) - east * 1.4F, ice, .61F, 13);
        for (float h : {4.F, 13.F}) {
            b.box(105, h, -54 + s * 9.54F, 4, .47F, 4, oxide, true);
            for (float z : {-.93F, 0.F, .93F})
                b.box(105, h - 3.96F, -54 + s * 9.54F + z, 1.42F, 4, .64F, iron);
        }
    }
}

void hangar(Block &b) {
    transfer_lock(b);
    b.box(90, 0, -71, 37, 20, 6, railBlue, true);
    b.box(90, 19, -52, 39, 1.22F, 39, graphite, true);
    for (int i = -3; i <= 3; ++i) {
        const float x = 90 + 4.8F * i;
        b.box(x, 18.71F, -52, 3.9F, .39F, 38, iron);
        b.box(x, 18.51F, -54, .48F, .21F, 16, i % 2 ? copper : workLight);
    }

    // Split lift table. The middle stays flush to admit pilot and Titan.
    b.plane(90, .065F, -54, 12.4F, 13, graphite);
    for (float s : sides) {
        b.plane(90, .074F, -54 + s * 3.06F, 11.79F, 5.73F, iron);
        for (int j = -9; j <= 9; ++j) {
            b.plane(90 + .61F * j, .084F, -54 + s * 4.76F, .37F, 1.71F, graphite);
            b.plane(90 + .61F * j, .092F, -54 + s * 4.76F, .17F, 1.34F, stone);
        }
        b.plane(90, .09F, -54 + s * 6.21F, 12.34F, .19F, ice);
        for (float f : sides) {
            const float x = 90 + f * 8.1F, z = -54 + 8.3F * s;
            b.box(x, 0, z, 2.9F, 18.9F, 2.7F, iron, true);
            b.box(x, 0, z, 3.3F, 1.9F, 3.41F, graphite, true);
            b.box(x, 2.1F, z, 3.07F, 10.7F, 2.92F, oxide);
            b.box(x - 1.51F, 2.12F, z, .18F, 10.66F, 2.28F, graphite);
            for (float k : sides) {
                b.box(x - 1.64F, 2.6F, z + k * .83F, .32F, 9.74F, .21F, stone);
                b.box(x - 1.84F, 2.65F, z + k * .83F, .13F, 9.55F, .13F, workLight);
            }
            for (float h : {1.91F, 7.64F, 12.38F, 16.F}) {
                b.box(x, h, z, 3.46F, .68F, 3.43F, h > 8 ? ivory : iron);
                b.box(x - 1.77F, h + .12F, z, .11F, .27F, 1.7F, copper);
            }
            // Retracted upper linkage and a tool head with its paired hydraulic lines.
            const Vec3 pivot{x, 9, z}, joint{90 + f * 5.26F, 11, -54 + s * 5.12F},
                head{90 + f * 3.2F, 8.92F, -54 + s * 4.4F};
            b.bar(pivot, joint, 1.27F, ivory, true);
            b.bar(joint, head, .94F, oxide, true);
            b.bar(pivot + up * .68F, joint + up * .68F, .27F, copper);
            b.bar(joint + up * .64F, head + up * .64F, .24F, stone);
            for (auto p : {joint, head}) {
                b.box(p.x, p.y - .78F, p.z, 1.57F, 1.56F, 1.47F, graphite, true);
                b.box(p.x - .81F, p.y - .49F, p.z, .17F, .98F, .98F, stone);
                b.box(p.x - .93F, p.y - .26F, p.z, .13F, .52F, .52F, amberLamp);
            }
            b.bulb({x - 2, 5.24F, z}, ice, .39F, 11.F);
        }
        b.box(90, 13.56F, -54 + s * 8.3F, 19, .87F, 2.9F, iron, true);
        b.bar({82, 14, -54 + s * 8.3F}, {82, 17, -54}, 1.26F, railBlue, true);
        if (s < 0)
            for (float h : {3.F, 12.F}) {
                b.box(90, h, -67, 32, 1, 2, iron, true);
                b.box(90, h + .19F, -65.95F, 31, .35F, .22F, ivory);
            }
    }
    b.box(90, 13.94F, -54, 3, 4.97F, 3, iron, true);
    b.drum({90, 13.44F, -54}, 3.43F, 1.83F, oxide, true);
    b.drum({90, 13.17F, -54}, 3.04F, .29F, ivory);
    b.drum({90, 12.86F, -54}, 2.59F, .34F, graphite);
    for (int i = 0; i < 12; ++i) {
        const float a = turn * i / 3;
        const float x = 90 + std::sin(a) * 2.12F, z = -54 + std::cos(a) * 2.12F;
        b.box(x, 12.63F, z, .61F, .25F, .61F, workLight);
    }
    b.bulb({90, 12.13F, -54}, ice, .48F, 14);
    b.box(82, 6.3F, -47.41F, 1.68F, .44F, .28F, amberLamp);
    b.bulb({82, 6.28F, -47.66F}, tungsten, .37F, 10);

    for (float z : {-42.F, -32.F, -22.F, -12.F}) {
        for (float s : sides) {
            const float x = 90 + s * 11.F;
            b.box(x, 0, z, 2, 14, 2.6F, graphite, true);
            b.box(x - s * .94F, 1, z, .72F, 9.24F, 2.82F, iron);
            b.box(x - s * 1.32F, 2.08F, z, .16F, 7.21F, .39F, ice);
            b.bar({x, 8, z}, {x - 4 * s, 14, z}, 1.58F, ivory, true);
            b.bar({x, 7, z}, {x - 4 * s, 13, z}, .32F, oxide);
            b.box(x, 10.5F, z, 2.4F, 2.47F, 2.97F, oxide);
            b.bulb({x - s * 1.52F, 6.78F, z}, ice, .39F, 10);
            b.box(x - s * 5, 13.18F, z, 4.7F, .19F, .82F, workLight);
        }
        b.box(90, 13.34F, z, 24, 1.7F, 3, railBlue, true);
        b.box(90, 13.66F, z, 23, .26F, 3.21F, copper);
    }
}

// The street between freight and the platform runs under a bank of terraced
// hydroponic bays. Keep the two military lanes clear to the lock at -94 m.
void avenue(Block &b) {
    for (float x : {-91.F, -63.F, -35.F, -16.F, 16.F, 36.F, 64.F}) {
        const float width = std::abs(x) == 16 ? 14.F : 23.F;
        const int levels = std::abs(x) == 16 ? 2 : (x < -70 || x > 50 ? 4 : 3);
        b.box(x, 0, -22, width, 5.F + levels * 6, 17, railBlue, true);
        // The other side of the hydroponics hall faces the freight gallery.
        if (x > 0) {
            const int bays = x == 16 ? 4 : 7;
            const float bay = width / bays;
            b.box(x, 6.62F, -30.64F, width, .19F, .32F, copper);
            b.box(x, 9.65F, -30.63F, width, .32F, .34F, iron);
            for (int j = 0; j < bays; ++j) {
                const float u = x - width * .5F + (j + .5F) * bay;
                b.box(u, 6.85F, -30.6F, bay - .22F, 2.7F, .19F, midnight);
                b.panel({u, 7.02F, -30.71F}, north * -1.F, bay - .48F, 2.34F, glass, patina);
                b.window({u, 8.19F, -30.72F}, north * -1.F, bay - .48F, 2.34F, int(x), j);
                b.box(u, 9.39F, -30.76F, bay - .44F, .1F, .12F, j % 3 ? ice : amberLamp);
                b.box(u, 7.04F, -30.75F, .09F, 2.38F, .11F, iron);
                b.box(u, 7.26F, -30.77F, bay - .51F, .36F, .18F, j % 2 ? jade : pine);
            }
        }
        b.box(x, 0, -11, width, 4.9F, 5, graphite, true);
        b.box(x, 4.76F, -11, width + .27F, .48F, 6, iron, true);
        b.box(x, 4.84F, -7.87F, width - .58F, .19F, .29F, copper);
        for (int j = -1; j <= 1; ++j) {
            const float u = x + j * width * .29F;
            b.panel({u, .3F, -8.44F}, north, width * .27F, 3.94F, basalt, glass);
            b.panel({u, 3.94F, -8.41F}, north, width * .22F, .14F, ice, workLight);
        }
        for (int i = 0; i < levels; ++i) {
            const float y = 5.27F + 6 * i;
            const float front = -7.72F - 1.39F * i;
            b.box(x, y, front - 3.5F, width, 5.8F, 6, graphite, true);
            b.box(x, y, front - 2, width + .84F, .51F, 6.73F, ivory, true);
            b.box(x, y + 4.85F, front - .5F, width, .21F, .39F, workLight);
            b.box(x, y + .62F, front + .72F, width - .76F, .95F, 1.17F, oxide);
            for (int k = -3; k <= 3; ++k) {
                const float u = x + k * width * .135F;
                const unsigned n = hash(87 + int(x) + k + 51 * i);
                b.panel({u, y + .74F, front - .43F}, north, width * .131F, 4.07F, glass, railBlue);
                b.window({u, y + 2.7F, front - .39F}, north, width * .123F, 3.8F, n, k + 3);
                b.box(u, y + 1.57F, front + .67F, width * .13F, .34F + .16F * (n % 6), 1.12F,
                      n % 3 ? pine : jade);
                if (n % 4 == 0)
                    b.box(u, y + 1.94F, front + .67F, 1.46F, .87F, 1.32F, n % 8 ? pine : jade);
            }
            for (float s : sides) {
                const float u = x + s * (width * .5F - .39F);
                b.bar({u, y, front + 1.25F}, {u, y + 6, front - .14F}, 1.13F, ivory, true);
                b.bar({u, y, front + 1.86F}, {u, y + 6, front + .47F}, .32F, copper);
            }
        }
        b.box(x, 4.92F + levels * 6, -19, width + 1, .87F, 20, iron, true);
        for (float f : sides) {
            const float u = x + f * (width * .5F - 1.28F);
            b.box(u, 0, -7.05F, 1.92F, 5.5F, 3.8F, iron, true);
            b.box(u, .39F, -5.08F, 1.12F, 3.73F, .24F, railBlue);
            b.box(u, 1.03F, -4.92F, .26F, 2.56F, .098F, ice);
        }
    }
    // Low shelters and recessed cross-street drains alternate with the large
    // gantries. The sheltered vehicle lane ends before the derailed car.
    for (float x : {-81.F, -61.F, 51.F, 73.F}) {
        for (float s : sides) {
            const float z = 10 + s * 13.87F;
            b.box(x, 0, z, 2.38F, 15.68F, 2.08F, railBlue, true);
            b.box(x, 0, z, 2.98F, 2.51F, 2.61F, graphite, true);
            b.box(x, 3, z, 2.49F, 7, 2.32F, oxide);
            b.box(x, 4, z - s * 1.17F, .44F, 4.5F, .18F, workLight);
            for (float h : {2.22F, 8.67F, 9.62F, 13.F})
                b.box(x, h, z, 2.74F, .38F, 2.47F, stone);
            b.bar({x, 9.5F, z}, {x, 15.62F, z - 6.12F * s}, 1.35F, ivory, true);
            b.bar({x, 8.12F, z}, {x, 14.24F, z - 6.12F * s}, .31F, copper);
            b.box(x, 14.13F, z - 6.12F * s, 2.51F, 1.13F, 2, iron);
            b.box(x, 13.93F, z - 6.12F * s, 1.87F, .24F, 1.4F, workLight);
            b.bulb({x, 13.6F, z - 6.12F * s}, ice, .61F, 16, Block::Kind::street);
        }
        b.box(x, 15.16F, 10, 2.47F, 1.37F, 30, iron, true);
        b.box(x, 15.62F, 10, 2.65F, .37F, 30, copper);
        b.box(x, 14.94F, 10, 1.68F, .29F, 12, graphite);
        b.box(x, 14.81F, 10, .46F, .17F, 11, ice);
        cargo(b, x, 0, 29, railBlue);
        cargo(b, x + 1, 4, 29, oxide, 6, 2.6F, 3.71F);
    }
    for (float x : {-38.F, -18.F, 18.F, 36.F}) {
        planter(b, x, 0, -2.34F, 7, 3.64F, 37);
        garden_tree(b, {x, 1.27F, -2.34F}, 8.93F, unsigned(x + 52), false);
    }
    for (int i = -10; i <= 9; ++i) {
        const float x = 10.F * i;
        for (float s : sides) {
            const float z = 10 + 8.98F * s;
            b.plane(x, .053F, z, 9.97F, 1.29F, graphite);
            for (int j = -5; j <= 5; ++j)
                b.plane(x + .89F * j, .06F, z, .39F, 1.21F, iron);
            b.plane(x, .063F, z + .83F * s, 9.84F, .24F, oxide);
            b.plane(x, .059F, 10 + s * 5.38F, 9.61F, .34F, iron);
            b.plane(x, .066F, 10 + s * 5.38F, 9.38F, .14F, graphite);
        }
    }
}

// Finished observation lounges along the outside of the train. Keep a gap
// over the low garden facing the outer habitat and a second one facing Mars.
void extension(Block &b) {
    paving(b, {-148, 0, 68}, {148, 0, 68}, 18, iron, 5);
    for (float x : {-118.F, -78.F, 101.F, 136.F}) {
        const int levels = x < -90 ? 2 : x < 0 ? 4 : x < 110 ? 3 : 5;
        const float h = 8.F + levels * 4.F;
        b.box(x, 0, 83, 29, h, 14, graphite, true);
        b.box(x, 0, 76, 30, 4, 2, railBlue, true);
        for (int j = 0; j < levels; ++j) {
            const float y = 5.F + 4 * j;
            b.box(x, y, 76, 30, .65F, 3, ivory, true);
            b.box(x, y + .13F, 74.4F, 29, .16F, .26F, copper);
            for (int k = -4; k <= 4; ++k) {
                const float u = x + 3 * k;
                b.panel({u, y + .68F, 75.92F}, north * -1, 2.86F, 3.27F, railBlue, glass);
                b.window({u, y + 2.16F, 75.87F}, north * -1, 2.5F, 2.97F, unsigned(x + 130) + j,
                         k + 4);
            }
        }
        for (float f : sides) {
            const float edge = x + 14.25F * f;
            b.box(edge, 0, 75, 2, h + .4F, 3, ivory, true);
            b.box(edge, 2, 73.4F, .84F, h - 2, .38F, oxide);
            b.box(edge, h, 82, 2, .52F, 16, ivory);
            b.bulb({edge, h + .72F, 74.4F}, safety, .23F, 5, Block::Kind::beacon);
        }
        b.box(x, h - 3, 75, 27, 2.9F, 2, railBlue, true);
        b.box(x, h - .59F, 74, 27, .22F, .34F, ice);
        b.box(x, h, 81, 26, .49F, 14, ivory);
        for (int i = -3; i <= 3; ++i)
            b.box(x + 3.55F * i, h + .5F, 81, 2.91F, .36F, 9, solar);
    }
    // Sunken promenades orbit the habitable ring.
    for (int i = -3; i <= 4; ++i) {
        const float x = 18.F * i;
        b.box(x, 0, 81, 17.96F, 3, 11, railBlue, true);
        b.box(x, 3, 81, 17.96F, .47F, 12, ivory, true);
        b.box(x, 3.47F, 81, 17.96F, 2.39F, 9.6F, glass, true);
        b.box(x, 5.86F, 81, 17.96F, .5F, 12, ivory, true);
        for (int col = -2; col <= 2; ++col) {
            b.window({x + col * 3.5F, 4.63F, 76.14F}, north * -1, 3.36F, 2.26F, 15 + i, col + 2);
            b.box(x + col * 3.5F + 1.71F, 3.47F, 76.08F, .13F, 2.39F, .29F, copper);
        }
        b.box(x, 6.36F, 81, 17.94F, .19F, 10, pine);
        b.box(x, 5.93F, 74.93F, 17.81F, .12F, .18F, workLight);
        planter(b, x, 6.55F, 80, 9, 4, 37 + i);
        if (i == -2 || i == 0 || i == 4)
            garden_tree(b, {x, 7.79F, 80}, 6, 50 + i, false);
        else
            for (int j = -2; j <= 2; ++j)
                b.box(x + 1.61F * j, 7.85F, 80, 1.91F, .56F + .28F * ((j + i + 5) % 4), 2.36F,
                      j % 2 ? pine : jade);
    }
}

void launch(Block &b) {
    // No overhead geometry above the launch corridor. A stack of empty berths
    // on either side emphasizes the single remaining pod.
    for (float s : sides) {
        const float z = 10 + s * 17.F;
        b.box(-128, 0, z + 4.5F * s, 39, 15, 8, graphite, true);
        // Purge towers and thermal feed lines rise clear of the empty racks.
        // Keep the centre of the positive-Z rail open to the launch trajectory.
        for (float x : {-137.3F, -110.5F}) {
            const float deck = z + s * 3;
            const float h = x < -120 ? 13.F : 9.F;
            b.box(x, 15, deck, 7.8F, 1.13F, 6.8F, iron, true);
            b.drum({x, 16, deck}, 2.87F, h, ivory, true, 8);
            for (float y : {.38F, h - .93F}) {
                b.drum({x, 16 + y, deck}, 3.09F, .78F, oxide, false, 8);
                b.drum({x, 16 + y + .07F, deck}, 3.12F, .13F, amberLamp, false, 8);
            }
            b.drum({x, 16 + h, deck}, 2.6F, 1.47F, iron, true, 8);
            b.drum({x, 17.47F + h, deck}, 1.82F, .78F, graphite, true, 8);
            b.box(x, 18.25F + h, deck, .44F, 2, .44F, copper);
            b.bulb({x, h + 20.45F, deck}, safety, .44F, 7, Block::Kind::beacon);
            b.box(x, 15.41F, z - .22F * s, 1.71F, h + 1.86F, .45F, iron);
            b.box(x, 16, z - .52F * s, .42F, h, .17F, workLight);
            for (float f : sides) {
                const float edge = x + f * 2.5F;
                b.box(edge, 15, z + .65F * s, .38F, h + .56F, .47F, copper);
                b.box(edge, 15.42F + h, z + 1.95F * s, .38F, .39F, 2.87F, copper);
            }
        }
        for (float h : {16.65F, 17.38F, 18.11F})
            b.box(-124, h, z + 1.4F * s, 26, .44F, .45F, h > 18 ? copper : iron, true);
        for (float x : {-131.F, -117.F}) {
            b.box(x, 14.96F, z + 1.4F * s, 1.17F, 4.23F, 1.34F, railBlue, true);
            b.box(x, 18.61F, z + .62F * s, .89F, .28F, .34F, workLight);
        }
        for (int i = 0; i < 4; ++i) {
            const float x = -111.68F - 9 * i;
            b.panel({x, 1, z + s * .42F}, north * -s, 7.73F, 12, soot, railBlue);
            b.box(x, 0, z, 7, .7F, 5, iron, true);
            for (float f : sides) {
                b.box(x + f * 3.81F, .25F, z, .91F, 16, 3, stone, true);
                b.box(x + f * 3.81F, 1, z - s * 1.5F, .43F, 14.64F, .09F, oxide);
                b.box(x + f * 3.81F, 12.16F, z - s * 1.61F, .32F, 2.89F, .18F, amberLamp);
                for (float y : {2.F, 9.F}) {
                    b.box(x + f * 2.76F, y, z - s, 2.24F, 1.4F, 2.78F, iron, true);
                    b.box(x + f * 2.76F, y + .37F, z - s * 2.43F, 2.11F, .58F, .2F, bronze);
                }
                b.bulb({x + f * 3.81F, 16.5F, z}, safety, .29F, 6, Block::Kind::beacon);
            }
            b.box(x, 11.81F, z - s * .92F, 7, 1.94F, 2.26F, railBlue, true);
            // Retracted clamp shoes and bare slide rails show the vacant berth.
            for (float f : sides) {
                const float guide = x + f * 1.19F;
                b.box(guide, .71F, z + s * .17F, .56F, 11.1F, .46F, iron);
                b.box(guide, .82F, z - s * .09F, .18F, 10.96F, .12F, stone);
                for (float y : {2.F, 9.F}) {
                    b.box(guide, y, z - s * .44F, .91F, 1.37F, .87F, bronze);
                    b.box(guide, y + .17F, z - s * .98F, .68F, 1.04F, .29F, basalt);
                }
                b.box(x + f * 1.94F, 12.04F, z - s * 2.12F, 2.56F, 1.42F, .21F, basalt);
                for (int j = 0; j < 3; ++j)
                    b.box(x + f * 1.94F, 12.22F + j * .42F, z - s * 2.28F, 2.27F, .19F, .23F, iron);
            }
            b.box(x, 12.51F, z - s * 2.12F, .52F, .24F, .18F, amber);
        }
        // Flush boarding ramps between the blast doors and the manoeuvring aisle.
        for (int i = 0; i < 4; ++i) {
            const float x = -111.68F - 9.F * i;
            const Vec3 a{x, .055F, 10 + s * 12}, q{x, .72F, 10 + s * 14.5F};
            span_deck(b, a, q, 6, .25F, graphite);
            for (float f : sides) {
                const auto offset = east * (f * 2.51F) + up * .04F;
                ribbon(b, a + offset, q + offset, .21F, amberLamp);
                b.box(x + f * 3.4F, 0, 10 + s * 12.47F, .77F, 11.97F, 1.23F, midnight, true);
                b.box(x + f * 3.4F, .71F, 10 + s * 11.83F, .34F, 10.76F, .17F, oxide);
            }
            b.box(x, 11.54F, 10 + s * 12.47F, 7.55F, 1.74F, 1.26F, railBlue, true);
        }
    }
    for (int i = 0; i < 28; ++i) {
        const auto p = [=](int j, float radius) {
            const float a = 4 * turn * j / 28;
            return Vec3{-123 + radius * std::sin(a), .078F, 10 + radius * std::cos(a)};
        };
        ribbon(b, p(i, 9), p(i + 1, 9), .64F, signal);
        ribbon(b, p(i, 8), p(i + 1, 8), .24F, ivory);
        if (i % 2)
            ribbon(b, p(i, 6.1F), p(i, 7.56F), .51F, tram);
    }
}
