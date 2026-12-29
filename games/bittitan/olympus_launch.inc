// Included inside depot. The twin launch strips start below the rim lookout.
// Leave x 111..117 and 129..135 clear all the way out to the drop at z -48.
namespace cradle {

constexpr Color porcelain{.96F, .95F, .86F}, frost{.72F, .81F, .80F}, soot{.07F, .10F, .14F},
    cobalt{.09F, .22F, .31F}, copper{.74F, .30F, .12F};

// The four flat faces have space for inspection panels. Shorter courses at
// the nose and nozzles taper in discrete steps like the cliff behind them.
void tanker(Port &p, Vec3 origin = {87, 1019, -65}) {
    auto &y = p.y;
    const float x = origin.x, hullBase = origin.y, z = origin.z;
    const auto hull = [&](float base, float height, float width, Color c) {
        y.solid(x, base, z, width, height, width * .60F, c);
        y.solid(x, base, z, width * .60F, height, width, c);
        y.solid(x, base, z, width * .84F, height, width * .84F, c);
    };
    for (float dx : {-4.F, 4.F})
        for (float dz : {-4.F, 4.F}) {
            y.solid(x + dx, hullBase, z + dz, 6, 1.5F, 6, slate);
            y.solid(x + dx, hullBase + 1.5F, z + dz, 5, 3, 5, ink);
            y.solid(x + dx, hullBase + 4.5F, z + dz, 4, 3, 4, copper);
            y.art(x + dx, hullBase - .06F, z + dz, 5, .1F, 5, soot);
        }
    hull(hullBase + 7, 4, 16, soot);
    hull(hullBase + 11, 4, 18, petrol);
    hull(hullBase + 15, 1, 20, orange);
    hull(hullBase + 16, 17, 21, ivory);
    hull(hullBase + 33, 3, 21.4F, petrol);
    hull(hullBase + 36, 1, 20, glass);
    hull(hullBase + 37, 29, 21, porcelain);
    hull(hullBase + 66, 1, 21.3F, cobalt);
    hull(hullBase + 67, 7, 21, orange);
    hull(hullBase + 74, 8, 21, ivory);
    hull(hullBase + 82, 1, 21, petrol);
    hull(hullBase + 83, 4, 20, glass);
    hull(hullBase + 87, 3, 20.5F, porcelain);
    for (int j = 0; j < 7; ++j)
        hull(hullBase + 90.F + 3.F * j, 3, 19.F - 2.F * j, j == 3 ? frost : ivory);
    hull(hullBase + 111, 1, 6, petrol);
    hull(hullBase + 112, 2, 4, orange);
    y.solid(x, hullBase + 114, z, 1.4F, 3, 1.4F, cream);
    p.lamp(x, hullBase + 117.4F, z, orange, .75F, true);

    for (float s : {-1.F, 1.F}) {
        for (float t : {-1.F, 1.F}) {
            // Two heat-shield fins on the transfer end, split around the bells.
            y.solid(x + s * 9, hullBase + 9, z + t * 6, 5, 16, 4, petrol);
            y.solid(x + s * 11, hullBase + 11, z + t * 6, 3, 6, 4.6F, orange);
            y.solid(x + s * 9.5F, hullBase + 25, z + t * 6, 3, 5, 3, slate);
        }
    }
    p.finish();

    // Same rescue chevron on all four sides, visible underneath the new
    // transfer collar. The forward airlock meets the boarding bridge.
    for (int face = 0; face < 4; ++face) {
        const float side = face < 2 ? 1.F : -1.F;
        const auto plate = [&](float u, float h, float r, float w, float height, float d, Color c) {
            if (face % 2)
                y.art(x + side * r, h, z + u, d, height, w, c);
            else
                y.art(x + u, h, z + side * r, w, height, d, c);
        };
        for (float h : {hullBase + 22.F, hullBase + 28.F, hullBase + 42.F, hullBase + 49.F,
                        hullBase + 56.F, hullBase + 63.F, hullBase + 78.F}) {
            plate(0, h, 10.55F, 12.6F, .17F, .13F, slate);
            plate(0, h + .17F, 10.57F, 7.2F, .13F, .17F, frost);
        }
        for (float s : {-1.F, 1.F}) {
            plate(s * 5.4F, hullBase + 37, 10.64F, .64F, 29, .4F, cobalt);
            plate(s * 5.4F, hullBase + 38, 10.9F, .22F, 25, .2F, orange);
            for (float h : {hullBase + 43.F, hullBase + 51.F, hullBase + 59.F})
                plate(s * 5.4F, h, 10.94F, .94F, .55F, .35F, slate);
            for (int j = 0; j < 4; ++j)
                plate(s * (.62F + j * 1.24F), hullBase + 71.F - float(j), 10.54F, 1.25F, 2, .15F,
                      porcelain);
        }
        for (int j = -2; j <= 2; ++j) {
            plate(j * 2.3F, hullBase + 83.75F, 10.05F, 1.95F, 2.35F, .16F, petrol);
            plate(j * 2.3F, hullBase + 84.2F, 10.15F, 1.83F, 1.18F, .1F, j == 0 ? frost : cyan);
        }
        plate(0, hullBase + 76, 10.56F, 6, 2.5F, .2F, cobalt);
        for (int j = -3; j <= 3; ++j)
            plate(j * .78F, hullBase + 76.28F, 10.69F, .44F, 1.9F, .12F, slate);
        if (face == 0) {
            plate(0, hullBase + 30, 10.6F, 6.8F, 6.9F, .38F, soot);
            plate(0, hullBase + 31, 10.83F, 5.2F, 5, .14F, orange);
            plate(0, hullBase + 31, 10.94F, 4.3F, 4.56F, .16F, marine);
            plate(0, hullBase + 31, 11.04F, .12F, 4.56F, .06F, ink);
            for (float s : {-1.F, 1.F})
                plate(1.12F * s, hullBase + 32.55F, 11.08F, 1.14F, .72F, .12F, cyan);
            p.lamp(x, hullBase + 36.4F, z + 11.3F, cyan, .64F);
        }
    }
    p.finish();
}

// Exposed lattice makes the ship read against the sky between two different
// silhouettes. The larger west mast carries the insulated methane feed.
void tower(Port &p, float side) {
    auto &y = p.y;
    const bool west = side < 0;
    const float tx = 87 + side * 18, z = -56;
    const int bays = west ? 10 : 8;
    const float top = 1016.F + 12.F * bays;
    y.solid(tx, 1013, z, 10, 5, 10, cobalt);
    y.solid(tx, 1040, -50, 9, 8, 23, petrol);
    y.solid(tx, 1048, -54, 10, 2, 12, slate);
    y.solid(tx, 1016, z, 2.2F, top - 1016, 2.2F, glass);
    for (float sx : {-1.F, 1.F}) {
        for (float sz : {-1.F, 1.F})
            y.solid(tx + sx * 3.7F, 1016, z + sz * 3.7F, 1.25F, top - 1016, 1.25F, marine);
        y.solid(tx + sx * 1.8F, 1016, z + 2.5F, .8F, top - 1016, .8F, sx == side ? frost : orange);
    }
    for (int i = 0; i < bays; ++i) {
        const float h = 1016.F + 12.F * i;
        const float flip = i % 2 ? 1.F : -1.F;
        y.solid(tx, h, z, 9, 1.1F, 9, orange);
        y.art(tx, h + 1.1F, z, 8.9F, .28F, 8.9F, soot);
        for (float s : {-1.F, 1.F}) {
            girder(y, {tx + flip * 3.7F, h + 1, z + s * 3.7F},
                   {tx - flip * 3.7F, h + 12, z + s * 3.7F}, .78F, .78F, cream);
            girder(y, {tx + s * 3.7F, h + 1, z - flip * 3.7F},
                   {tx + s * 3.7F, h + 12, z + flip * 3.7F}, .75F, .75F, slate);
        }
        if (i % 2 == 1) {
            y.solid(tx, h - 1, z, 10.6F, 1, 10.5F, petrol);
            y.art(tx, h, z + 5.05F, 10.5F, .3F, .3F, gold);
            p.lamp(tx, h + .38F, z + 5.3F, gold, .64F);
        }
    }
    y.solid(tx, top, z, 10, 2.2F, 10, ivory);
    y.solid(tx, top + 2.2F, z, 6, 3, 6, petrol);
    y.solid(tx, top + 5, z, 1, west ? 12.F : 4.F, 1, orange);
    p.lamp(tx, top + (west ? 17.5F : 9.5F), z, orange, 1.24F, true);
    if (west) {
        y.solid(tx, top + 7, z, 8, .65F, 1, ivory);
        for (float s : {-3.F, 3.F})
            y.solid(tx + s, top + 7, z, .45F, 3, .45F, cream);
    }
    p.finish();

    for (float h : {1052.F, 1088.F}) {
        // Ribbed orange restraint jacks seated against the hull.
        y.solid(tx, h, -64, 5, 3.4F, 11, petrol);
        y.solid(tx - side * 4, h, -65, 7.8F, 3.4F, 5, orange);
        y.solid(tx - side * 7, h - .5F, -65, 1, 4.4F, 5.5F, ink);
        for (float dx : {1.F, 3.F, 5.F})
            y.art(tx - side * dx, h - .1F, -65, .65F, 3.65F, 5.25F, slate);
        y.art(tx, h + .98F, -69.5F, 3.2F, 1.3F, .25F, ivory);
    }
    if (west) {
        // The feed remains attached. A narrow maintenance bridge crosses
        // from the upper work deck to the hull.
        y.solid(tx + 4, 1072, -64, 12, 2, 5, marine);
        for (float dz : {-1.F, 1.F})
            y.solid(tx + 5, 1074, -64 + dz, 7, 1.4F, 1.4F, dz < 0 ? ivory : orange);
        y.solid(tx, 1072, -61, 4, 2, 6, slate);
        y.solid(tx, 1100, -63, 6, 5, 11, petrol);
        y.solid(tx + 5, 1100, -65, 6, 5, 5, ivory);
        y.art(tx, 1102, -68.5F, 4, 1, .18F, cyan);
    } else {
        // The disconnected oxygen boom swings inland over the cargo side.
        y.solid(tx, 1076, -43, 3, 2, 23, petrol);
        y.solid(tx, 1078, -40, 1.5F, 1.5F, 18, ivory);
        for (float dz : {-45.F, -40.F, -35.F})
            y.art(tx, 1077.9F, dz, 1.9F, 1.85F, .6F, orange);
        y.solid(tx, 1075, -31, 4, 5, 2, ink);
        y.solid(tx, 1075.5F, -29.5F, 3, 4, 1, orange);
        y.art(tx, 1076.1F, -28.86F, 2, 2.8F, .4F, glass);
        p.lamp(tx, 1075, -29, orange, .7F, true);
        girder(y, {tx, 1088, -52}, {tx, 1078, -34}, .5F, .5F, cream);
    }
    p.finish();
}

// The switchgear slots into a raceway under the gallery. Leave the space
// between columns open below the overhead conduits.
void switchgear(Port &p) {
    auto &y = p.y;
    for (float z : {-32.F, -28.6F, -23.4F, -20.F}) {
        y.solid(67, 1054.54F, z, 18, .46F, .33F, cobalt);
        y.art(67, 1054.48F, z, 18, .1F, .52F, cream);
        for (float x : {61.F, 68.F, 74.F}) {
            y.art(x, 1054.34F, z, 2.65F, .14F, .49F, soot);
            y.art(x, 1054.29F, z, 2.33F, .08F, .28F, porcelain);
        }
    }
    for (float z : {-31.F, -21.F}) {
        for (float x : {58.F, 76.F}) {
            girder(y, {x, 1052.8F, z < -26 ? -33.F : -19.F}, {x, 1054.74F, z < -26 ? -30.F : -22.F},
                   .32F, .32F, slate);
        }
        y.art(67, 1050, z, 16, .03F, 1.3F, glass);
        for (int i = 0; i < 40; ++i)
            y.art(59.24F + .4F * i, 1050.03F, z, .16F, .018F, 1.18F, slate);
        for (float s : {-1.F, 1.F})
            y.art(67, 1050, z + .7F * s, 16, .041F, .09F, gold);
    }
    for (float x : {64.F, 70.F, 75.F}) {
        y.art(x, 1054.04F, -26, .25F, .25F, 14, x == 70 ? orange : frost);
        for (float z : {-33.F, -28.6F, -23.4F, -19.F})
            y.art(x, 1053.96F, z, .43F, .61F, .29F, marine);
    }
    // Backlit maintenance panels and banked isolation breakers face the gallery stairs.
    for (float z : {-30.F, -26.F, -22.F}) {
        y.solid(59, 1050, z, 1.12F, 3.83F, 3.58F, marine);
        y.art(59.52F, 1050.32F, z, .24F, 3.19F, 3.31F, slate);
        y.art(59.65F, 1052.87F, z, .12F, .34F, 2.94F, glass);
        for (int i = -3; i <= 3; ++i) {
            y.art(59.75F, 1052.96F, z + i * .4F, .09F, .16F, .25F, i == 2 ? orange : cyan);
            y.art(59.65F, 1050.56F, z + i * .39F, .13F, .71F, .19F, ink);
        }
        for (float dz : {-.72F, .72F}) {
            y.art(59.65F, 1051.6F, z + dz, .18F, 1.07F, 1.2F, glass);
            y.art(59.8F, 1051.82F, z + dz, .22F, .54F, .6F, petrol);
            y.art(59.95F, 1052.23F, z + dz, .19F, .16F, .88F, z == -26 ? orange : ivory);
        }
    }
    p.finish();

    // A telemetry display faces across the two desks. The small bars and
    // trace are modeled directly in the screen, visible from either doorway.
    for (float x : {66.F, 68.F})
        y.solid(x, 1053.36F, -26, .18F, 1.64F, .24F, marine);
    y.solid(67, 1052.72F, -26, 4.9F, 1.61F, .39F, ivory);
    for (float side : {-1.F, 1.F}) {
        const float z = -26 + side * .22F;
        y.art(67, 1052.78F, z, 4.74F, 1.5F, .12F, glass);
        y.art(67, 1053.98F, z + side * .08F, 4.48F, .12F, .07F, petrol);
        for (int i = 0; i < 12; ++i) {
            const float h = .12F + (i * 7 % 9) * .075F;
            y.art(64.96F + .14F * i, 1053, z + side * .09F, .09F, h, .08F, i < 9 ? cyan : gold);
            y.art(66.93F + .18F * i, 1053.33F + std::sin(i * 1.2F) * .22F, z + side * .09F, .18F,
                  .11F, .08F, cyan);
        }
    }
    for (float x : {63.F, 70.F}) {
        for (float s : {-1.F, 1.F}) {
            y.art(x + 2.52F * s, 1050.13F, -26, .15F, .8F, 1.31F, petrol);
            y.art(x + 2.54F * s, 1050.81F, -26, .19F, .13F, 1.34F, orange);
            y.art(x + 1.45F * s, 1050.17F, -25.18F, 1.68F, .74F, .11F, soot);
            for (int i = 0; i < 4; ++i)
                y.art(x + 1.45F * s, 1050.32F + i * .14F, -25.09F, 1.4F, .065F, .11F, slate);
        }
        y.art(x, 1051.21F, -25.38F, 3.8F, .44F, .12F, cobalt);
        for (int i = 0; i < 8; ++i)
            y.art(x - 1.54F + .44F * i, 1051.33F, -25.29F, .24F, .16F, .09F,
                  i < 6 ? cream : orange);
    }
    p.finish();
}

// A pressure shed under the western gallery offers a sheltered route through
// the pump racks. Its stairs and roof are independent of the launch lanes.
void gallery(Port &p) {
    auto &y = p.y;
    constexpr float x = 67, z = -26;
    for (float dx : {-9.F, 9.F})
        for (float dz : {-7.F, 7.F}) {
            y.solid(x + dx, 1050, z + dz, 1.3F, 5.2F, 1.3F, cobalt);
            y.art(x + dx, 1050, z + dz, 1.43F, .62F, 1.43F, orange);
            y.art(x + dx, 1054.6F, z + dz, 1.48F, .35F, 1.48F, cream);
        }
    y.solid(x, 1055, z, 22, .6F, 17, petrol);
    y.solid(x, 1055.6F, z, 22.4F, .55F, 17.4F, ivory);
    y.art(x, 1055.44F, z, 22.54F, .16F, 17.5F, gold);
    y.solid(x - 9, 1050, z, .9F, 2, 13, petrol);
    y.solid(x - 9, 1052, z, .8F, 3, 13, glass);
    for (float dz = -5; dz <= 5; dz += 2.5F) {
        y.art(x - 9, 1052, z + dz, 1.02F, 3, .22F, ivory);
        y.art(x - 8.5F, 1054.2F, z + dz + .8F, .25F, .48F, 1.3F, cyan);
    }
    // A broken line of service consoles faces the launch clamps.
    for (float dx : {-4.F, 3.F}) {
        y.solid(x + dx, 1050, z, 5, 1.07F, 1.6F, marine);
        y.solid(x + dx, 1051.07F, z + .32F, 4.2F, .76F, .55F, glass);
        for (int j = -2; j <= 2; ++j) {
            y.art(x + dx + j * .76F, 1051.18F, z + .03F, .69F, .48F, .1F, j == 2 ? gold : petrol);
            y.art(x + dx + j * .76F, 1051.39F, z - .04F, .49F, .06F, .06F, cyan);
            y.art(x + dx + j * .76F, 1051.07F, z - .44F, .42F, .06F, .27F, cream);
        }
        y.art(x + dx, 1054.88F, z, 5.4F, .14F, .6F, cyan);
        p.lamp(x + dx, 1054.7F, z, cyan, .28F);
    }
    for (float dz : {-6.F, 6.F}) {
        y.solid(x - 2, 1056.15F, z + dz, 15, .96F, .55F, petrol);
        y.art(x - 2, 1057.11F, z + dz, 15, .13F, .7F, gold);
    }
    y.solid(80, 1055.4F, -30, 6, .75F, 5, concrete);
    for (int i = 0; i < 18; ++i) {
        const float top = 1050.F + (i + 1) * (6.15F / 18);
        const float at = -15.25F - .7F * i;
        y.solid(80.5F, top - .65F, at, 4, .65F, .7F, slate);
        y.art(80.5F, top, at + .25F, 4, .022F, .12F, saffron);
    }
    for (float sx : {78.7F, 82.3F})
        girder(y, {sx, 1050, -16}, {sx, 1055.4F, -27.5F}, .33F, .36F, marine);
    p.finish();
    switchgear(p);
}

// Contact points, access panels and cable runs are drawn at pilot scale.
void pump(Port &p, float x, float z, float length, Color shell) {
    auto &y = p.y;
    y.solid(x, 1050, z, 3.8F, .55F, length + .4F, soot);
    y.solid(x, 1050.55F, z, 3.5F, 1.9F, length, shell);
    y.solid(x, 1052.45F, z, 3.7F, .25F, length + .2F, ivory);
    for (float s : {-1.F, 1.F}) {
        y.art(x + s * 1.76F, 1050.78F, z, .18F, 1.3F, length - 1.1F, glass);
        for (float dz = 1.1F; dz < length - .7F; dz += 1.06F)
            y.art(x + s * 1.86F, 1050.76F, z + dz - length * .5F, .12F, 1.38F, .27F, slate);
        y.art(x, 1050.87F, z + s * length * .5F, 2.7F, 1.2F, .16F, ink);
        for (int i = 0; i < 4; ++i)
            y.art(x, 1051.F + i * .25F, z + s * (length * .5F + .11F), 2.35F, .09F, .1F, cream);
        y.art(x + 1.2F, 1052.16F, z + s * (length * .5F + .02F), .6F, .18F, .18F, gold);
        y.art(x + s * 1.14F, 1052.7F, z, .42F, .24F, length - .6F, petrol);
    }
}

// Insulated supply and return pipes turn down into the grating and
// rise through the foot of the east tower. Keep the airlock approach open.
void feed_line(Port &p) {
    auto &y = p.y;
    for (float x : {97.F, 105.F}) {
        y.solid(x, 1050, -36, 2.8F, .38F, 21, marine);
        y.art(x, 1050.38F, -36, 2.7F, .04F, 20.84F, soot);
        for (int i = 0; i < 34; ++i)
            y.art(x, 1050.42F, -46.F + .6F * i, 2.6F, .08F, .2F, slate);
        for (float s : {-1.F, 1.F})
            y.art(x + s * 1.31F, 1050.38F, -36, .14F, .16F, 21, orange);
        for (float z : {-43.F, -36.F, -29.F}) {
            y.solid(x, 1050.38F, z, 2.52F, .75F, .62F, cobalt);
            y.art(x, 1050.84F, z, 2.7F, .22F, .64F, cream);
        }
        for (float s : {-1.F, 1.F}) {
            const float u = x + s * .55F;
            const Color pipe = s < 0 ? copper : frost;
            y.solid(u, 1051.1F, -36.5F, .82F, .82F, 18.8F, pipe);
            y.solid(u, 1050.38F, -27.6F, .84F, .72F, .84F, pipe);
            y.solid(u, 1051.1F, -48.5F, .82F, .82F, 5.2F, pipe);
            y.solid(u, 1050, -47.1F, 1.16F, 1.12F, 1.26F, cobalt);
            for (float z : {-48.F, -44.F, -39.F, -34.F, -29.F}) {
                y.art(u, 1050.98F, z, 1.04F, 1.06F, .56F, ink);
                y.art(u, 1050.9F, z, 1.16F, 1.22F, .22F, gold);
            }
            y.solid(u, 1050.88F, -32, 1, 1.44F, 1.52F, petrol);
            y.art(u, 1052.32F, -32, .25F, .39F, .25F, slate);
            y.art(u, 1052.71F, -32, .93F, .15F, .22F, orange);
            y.art(u, 1052.7F, -32, .22F, .16F, .93F, orange);
        }
    }
    // Tie both branches into the column at the far end of the service run.
    y.solid(101, 1050.73F, -50.4F, 10.5F, 1.53F, 1.69F, petrol);
    for (float x : {97.F, 101.F, 105.F})
        y.art(x, 1050.61F, -50.4F, 1.38F, 1.78F, 1.94F, orange);
    // A latching cabinet on the tower side houses the pressure gauges.
    y.solid(105, 1050, -38, 3.5F, 3.21F, 1.33F, marine);
    y.art(105, 1052.17F, -37.3F, 3.18F, .84F, .15F, glass);
    for (float x : {104.F, 105.F, 106.F}) {
        y.art(x, 1052.29F, -37.18F, .69F, .58F, .11F, ivory);
        y.art(x, 1052.39F, -37.11F, .5F, .38F, .09F, petrol);
        y.art(x, 1052.45F, -37.05F, .16F, .31F, .06F, x == 106 ? orange : cyan);
    }
    p.finish();
}

void trolley(Port &p, float x, float z) {
    auto &y = p.y;
    y.solid(x, 1050.44F, z, 5.5F, .4F, 2.95F, orange);
    y.art(x, 1050.81F, z, 5.42F, .1F, 2.83F, ink);
    y.solid(x - 1.54F, 1050.84F, z, 2.18F, 1.81F, 2.66F, petrol);
    y.solid(x - 1.54F, 1052.65F, z, 2.27F, .14F, 2.74F, cream);
    for (float s : {-1.F, 1.F}) {
        for (float dx : {-2.F, 2.F}) {
            y.solid(x + dx, 1050, z + s * 1.32F, .92F, .77F, .56F, soot);
            y.art(x + dx, 1050.2F, z + s * 1.63F, .46F, .39F, .09F, cream);
        }
        y.art(x - 1.54F, 1051.67F, z + s * 1.34F, 1.8F, .19F, .15F, gold);
        y.art(x - 1.54F, 1052.3F, z + s * 1.39F, .55F, .35F, .14F, marine);
        for (float dx : {.26F, 1.45F}) {
            y.solid(x + dx, 1050.9F, z + s * .65F, 1, 1.69F, 1, ivory);
            y.art(x + dx, 1052.21F, z + s * .65F, 1.04F, .26F, 1.04F, copper);
            y.art(x + dx, 1052.59F, z + s * .65F, .6F, .27F, .6F, slate);
            y.art(x + dx, 1052.86F, z + s * .65F, .34F, .16F, .34F, gold);
        }
        y.solid(x + 2.45F, 1050.84F, z + s * 1.22F, .24F, 1.46F, .24F, marine);
    }
    y.solid(x + 2.45F, 1052.3F, z, .28F, .24F, 2.69F, gold);
    for (float s : {-1.F, 1.F}) {
        y.art(x, 1050, z + s * 2, 6.3F, .037F, .19F, cream);
        for (float dx : {-3.F, 3.F})
            y.art(x + dx, 1050, z + s * 1.61F, .25F, .04F, .7F, gold);
    }
}

void dive_strips(Port &p) {
    auto &y = p.y;
    for (float x : {114.F, 132.F}) {
        const Color c = x == 114 ? porcelain : gold;
        for (float side : {-1.F, 1.F}) {
            y.art(x + side * 2.65F, 1050, -27, .74F, .038F, 41, soot);
            y.art(x + side * 2.4F, 1050, -27, .35F, .055F, 41, c);
            for (float z = -12; z >= -46; z -= 4) {
                y.art(x + side * 2.81F, 1050, z, .3F, .063F, 1.5F, c);
                y.art(x + side * 3.3F, 1050, z, .46F, .032F, .34F, cream);
            }
            for (float z : {-15.F, -30.F, -46.F}) {
                y.solid(x + side * 3.8F, 1050, z, .72F, .6F, 1.4F, ink);
                y.art(x + side * 3.8F, 1050.6F, z, .67F, .14F, 1.32F, c);
                p.lamp(x + side * 3.8F, 1050.8F, z, c, .44F);
            }
        }
        for (float z = -13; z >= -45; z -= 6)
            for (int i = -3; i <= 3; ++i)
                y.art(x + i * .44F, 1050, z + std::abs(i) * .38F, .48F, .046F, .8F, c);
        for (int i = -3; i <= 3; ++i)
            y.art(x + i * .68F, 1050, -47.56F, .39F, .048F, .72F, c);
    }
    p.finish();
}
} // namespace cradle

void ship(Port &p) {
    cradle::tanker(p);
    for (float side : {-1.F, 1.F})
        cradle::tower(p, side);
    // Board the tanker apron through a gap in the clamp housings.
    auto &y = p.y;
    y.solid(87, 1048.8F, -51.5F, 7, 1.2F, 7, marine);
    for (float s : {-1.F, 1.F}) {
        y.solid(87 + s * 3.2F, 1050, -51.5F, .44F, 1.16F, 7, petrol);
        y.art(87 + s * 3.2F, 1051.16F, -51.5F, .5F, .12F, 7, gold);
        y.art(87 + s * 2.1F, 1050, -51.5F, .17F, .019F, 6.5F, ivory);
    }
    p.finish();
}

void launch(Port &p) {
    auto &y = p.y;
    p.deck(112, 1050, -22, 116, 52);
    // Paired edge bumpers leave the lift corridor and the two dives open.
    for (float x : {61.F, 77.F, 97.F, 144.F}) {
        y.solid(x, 1050, -47, 9, 1.17F, .82F, marine);
        y.art(x, 1051.17F, -47, 9, .14F, .85F, gold);
        for (float dx : {-3.7F, 3.7F}) {
            y.art(x + dx, 1050, -47, .48F, 1.4F, 1.04F, ivory);
            y.art(x + dx, 1050.55F, -46.42F, .38F, .54F, .2F, orange);
        }
    }
    p.finish();
    cradle::dive_strips(p);
    cradle::gallery(p);
    cradle::feed_line(p);
    cradle::trolley(p, 96, -20);
    cradle::trolley(p, 142, -37);
    p.finish();
    cradle::pump(p, 123, -35, 15, petrol);
    cradle::pump(p, 147, -24, 8, orange);
    cradle::pump(p, 89, -9, 7, petrol);
    p.crate(61, 1050, -10, petrol);
    p.crate(61, 1053, -10, ivory);
    p.crate(69, 1050, -12, orange);
    p.crate(83, 1050, -38, petrol);
    p.crate(150, 1050, -12, ivory);
    p.crate(144, 1050, -15.5F, petrol);
    p.drift(64, 1050, -10);
    p.drift(82, 1050, -40);
    p.drift(146, 1050, -16);
    p.drift(100, 1050, -45);
    p.drift(141, 1050, -46);
    p.drift(109, 1050, -41);
    p.finish();
    ship(p);
}
