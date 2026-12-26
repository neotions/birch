// Included inside depot. The track runs along +X, with the open apron on
// the cliff side (+Z). Leave the corridor out to the cages unobstructed.
namespace freight {
constexpr float railZ = -156, floorY = 562.4F;
constexpr Color rubber{.07F, .09F, .12F}, oxideRed{.65F, .20F, .11F}, enamel{.94F, .91F, .77F};

// Two sprung bogies and a shared coupler height across every vehicle.
void underframe(Port &p, float x, float w) {
    auto &y = p.y;
    y.solid(x, 561.7F, railZ, w, .7F, 8, marine);
    y.art(x, 562.10F, railZ, w + .06F, .17F, 8.12F, gold);
    y.solid(x, 560.64F, railZ, w - 3, 1.06F, 4, ink);
    y.solid(x - w * .5F - .7F, 560.94F, railZ, 1.5F, .62F, 1.5F, slate);
    for (float side : {-1.F, 1.F}) {
        const float u = x + side * (w * .5F - 3.6F);
        for (float face : {-1.F, 1.F}) {
            const float v = railZ + face * 3;
            y.solid(u, 560.18F, v, 5.2F, 1.52F, 1.25F, rubber);
            for (float wheel : {-1.64F, 1.64F}) {
                y.art(u + wheel, 560.43F, v + face * .7F, 1.22F, 1.22F, .29F, marine);
                y.art(u + wheel, 560.69F, v + face * .9F, .67F, .67F, .22F, cream);
                y.art(u + wheel, 560.86F, v + face * 1.06F, .33F, .33F, .15F, ink);
            }
            for (int j = 0; j < 3; ++j)
                y.art(u, 560.55F + .34F * j, v + face * .84F, 1.2F, .16F, .35F, slate);
        }
    }
}

void stairs(Port &p, float x, float side) {
    auto &y = p.y;
    for (int i = 0; i < 7; ++i) {
        const float z = railZ + side * (7.9F - i * .6F);
        const float h = (floorY - 560) * (i + 1) / 7;
        y.solid(x, 560, z, 3.6F, h, .6F, slate);
        y.art(x, 560 + h, z + .2F * side, 3.6F, .035F, .16F, gold);
    }
}

void engine(Port &p) {
    auto &y = p.y;
    underframe(p, 130, 26);
    // Stepped cowcatcher, recessed grille, blue-black windscreens and yellow visor.
    y.solid(142.8F, 560.34F, railZ, 3.1F, 1.32F, 8.7F, ink);
    y.solid(143.2F, 561.66F, railZ, 1.7F, .7F, 8.4F, orange);
    y.solid(141, floorY, railZ, 4, 2.1F, 7.6F, orange);
    y.solid(140.1F, 564.5F, railZ, 2.2F, 1.12F, 7.4F, ivory);
    y.solid(139.6F, 565.62F, railZ, 1.2F, 2.2F, 7.4F, glass);
    y.solid(134.6F, 567.82F, railZ, 12.4F, .81F, 8.6F, petrol);
    y.art(140.4F, 567.69F, railZ, 1.15F, .33F, 8.9F, gold);
    y.solid(134, 568.63F, railZ, 8.2F, .68F, 6, ivory);
    y.art(143, 562.61F, railZ, .18F, 1.68F, 4.45F, rubber);
    for (int i = 0; i < 6; ++i)
        y.art(143.1F, 562.8F + .23F * i, railZ, .21F, .09F, 4.12F, slate);
    for (int i = -4; i <= 4; ++i)
        y.art(144.38F, 560.55F, railZ + .93F * i, .15F, .72F, .47F, i % 2 == 0 ? gold : rubber);
    y.art(139.6F, 565.6F, railZ, 1.4F, 2.24F, .26F, cream);
    for (float side : {-1.F, 1.F}) {
        y.art(143.04F, 563, railZ + side * 3, .34F, 1.02F, 1.18F, petrol);
        y.art(143.24F, 563.22F, railZ + side * 3, .14F, .56F, .87F, enamel);
        p.lamp(143.4F, 563.52F, railZ + side * 3, ivory, .62F);
        y.art(140.24F, 566, railZ + side * 1.9F, .11F, .39F, 2.98F, petrol);
        // Both side doors stand open. Each has a clear path to the opposite platform.
        const float edge = railZ + side * 3.5F;
        y.solid(137, 562.4F, edge, 6.4F, 2, .6F, orange);
        y.solid(137, 564.4F, edge, 6.4F, 3.42F, .57F, glass);
        for (float dx : {134.F, 137.F, 139.65F})
            y.art(dx, 564.4F, edge, .29F, 3.42F, .73F, ivory);
        y.art(137, 564.34F, edge, 6.44F, .34F, .88F, petrol);
        y.solid(132, floorY + 3.59F, edge, 3.6F, 1.83F, .65F, petrol);
        y.art(132, 566.32F, edge + side * .34F, 2.8F, .33F, .26F, cyan);
        y.solid(130, 562.4F, edge, .62F, 5.42F, .8F, ivory);
        y.art(130, 563.8F, edge + side * .43F, .26F, 1.8F, .12F, gold);
        y.solid(135, 562.4F, railZ + side * 1.9F, 1.1F, .9F, 1.1F, marine);
        y.solid(134.5F, 563.3F, railZ + side * 1.9F, .29F, 1.32F, 1.1F, ink);
        y.art(135, 563.24F, railZ + side * 1.9F, 1.1F, .13F, 1.1F, rust);
        y.art(133, 567.65F, railZ + side * 1.6F, 4, .23F, .29F, cyan);
        stairs(p, 132, side);
    }
    // Facing the front glass, the twin throttle desks share a stepped instrument hood.
    y.solid(137.7F, floorY, railZ, 2.6F, 1.14F, 6.2F, marine);
    y.solid(138.4F, 563.54F, railZ, 1.2F, .6F, 6.2F, rubber);
    for (int i = -3; i <= 3; ++i) {
        const float z = railZ + i * .84F;
        y.art(137.77F, 563.64F, z, .09F, .39F, .71F, i == 0 ? gold : petrol);
        y.art(137.70F, 563.75F, z, .065F, .08F, .47F, cyan);
        y.art(136.97F, 563.54F, z, .52F, .09F, .61F, ink);
        y.art(136.84F, 563.62F, z, .13F, .06F, .4F, ivory);
    }
    p.lamp(135.5F, 566.9F, railZ, cyan, .27F);
    p.finish();
    // Heavy traction pack behind the cab. Three raised radiator banks.
    y.solid(123.36F, floorY, railZ, 12.72F, 4.66F, 7.6F, petrol);
    y.solid(123.36F, 567.06F, railZ, 12.72F, .62F, 8.1F, ivory);
    for (float side : {-1.F, 1.F}) {
        const float z = railZ + side * 3.81F;
        y.art(123.36F, 562.74F, z, 12.66F, .69F, .23F, orange);
        y.art(123.36F, 563.7F, z, 11.4F, 2.95F, .17F, rubber);
        for (int j = -7; j <= 7; ++j)
            y.art(123.36F + j * .73F, 563.77F, z + side * .14F, .27F, 2.82F, .22F, slate);
        y.art(123.36F, 568.1F, railZ + side * 2.7F, 12.5F, .48F, .5F, orange);
    }
    for (float x : {119.F, 123.F, 127.F}) {
        y.solid(x, 567.68F, railZ, 3.6F, 1.15F, 6, marine);
        for (int i = -2; i <= 2; ++i)
            y.art(x + i * .6F, 568.83F, railZ, .3F, .2F, 5.4F, cream);
    }
    for (float x : {121.F, 126.F}) {
        y.solid(x, 568.83F, railZ, .9F, 2.65F, 1.34F, ink);
        y.solid(x, 571.48F, railZ, 1.34F, .4F, 1.74F, slate);
    }
    p.lamp(134, 569.8F, railZ, orange, .74F, true);
    p.finish();
}

// The crane van is stopped with its roll-up doors open. The slings,
// rear locker and stack of spare compressors frame a second crossing.
void cars(Port &p) {
    auto &y = p.y;
    underframe(p, 105, 21);
    for (float side : {-1.F, 1.F}) {
        const float z = railZ + side * 3.7F;
        y.solid(105, 567.5F, z, 21, 1, .58F, oxideRed);
        y.art(105, 567.78F, z + side * .32F, 8, .4F, .16F, ivory);
        for (float x : {95.F, 102.F, 108.F, 115.F}) {
            y.solid(x, floorY, z, .68F, 5.1F, .6F, marine);
            y.art(x, 563, z + side * .3F, .7F, 1.1F, .24F, orange);
        }
        for (float x : {95.F, 108.F})
            girder(y, {x, 562.6F, z}, {x + 7, 567.5F, z}, .4F, .4F, cream);
        y.solid(105, 568.5F, z, 21, .26F, .6F, orange);
        y.art(105, 567.36F, z - side * .42F, 5, .2F, .23F, cyan);
        stairs(p, 105, side);
    }
    y.solid(105, 568, railZ, 21, .5F, 7, petrol);
    y.solid(105, 566.84F, railZ, 19, .62F, .72F, marine);
    y.solid(110, 566.24F, railZ, 2, .65F, 2, gold);
    for (float x : {109.4F, 110.6F})
        y.art(x, 565.35F, railZ, .14F, .92F, .14F, rubber);
    p.crate(111.4F, floorY, railZ, orange);
    p.crate(98.6F, floorY, railZ - 1.5F, petrol);
    y.solid(97, floorY, railZ + 1.5F, 2.4F, 4.92F, 2.4F, ink);
    for (int i = 0; i < 8; ++i)
        y.art(97.94F, 562.8F + .55F * i, railZ + 1.5F, .8F, .21F, 2.5F, slate);
    p.lamp(105, 566.5F, railZ, cyan, .4F);
    p.finish();

    // Vacuum-jacketed tank on two saddles, with a recessed manifold at the top.
    underframe(p, 82.5F, 21);
    for (float x : {76.F, 89.F})
        y.solid(x, floorY, railZ, 3, 1.49F, 7.3F, petrol);
    for (int i = 0; i < 5; ++i) {
        const float depth = i == 2 ? 7.4F : i == 1 || i == 3 ? 6.3F : 4.3F;
        const float h = floorY + i * 1.28F;
        y.solid(82.5F, h, railZ, 18, 1.28F, depth, i == 2 ? petrol : ivory);
        for (float x : {75.F, 78.F, 87.F, 90.F})
            y.art(x, h, railZ, .57F, 1.29F, depth + .31F, marine);
    }
    for (float x : {73.F, 92.F}) {
        y.solid(x, 563.68F, railZ, 1, 3.84F, 5.3F, slate);
        y.art(x, 564.22F, railZ, 1.3F, 2.76F, 3.4F, orange);
    }
    y.solid(82.5F, 568.8F, railZ, 5, 1.05F, 2.8F, marine);
    y.solid(82.5F, 569.85F, railZ, 2.8F, .53F, 2, orange);
    for (float side : {-1.F, 1.F}) {
        const float z = railZ + side * 3.7F;
        y.art(82.5F, 565.52F, z, 6, .2F, .13F, cyan);
        for (float x : {79.F, 86.F})
            y.art(x, 565.12F, z, .42F, .92F, .2F, gold);
        y.art(82.5F, 569.4F, railZ + side * 1.73F, 14, .45F, .44F, oxideRed);
        for (float x : {75.5F, 89.5F})
            y.art(x, 568.8F, railZ + side * 1.73F, .44F, .6F, .44F, marine);
    }
    p.finish();

    underframe(p, 60, 21);
    for (float x : {55.F, 65.F}) {
        for (int level = 0; level < 2; ++level) {
            const float h = floorY + level * 3.85F;
            const auto paint = x == 55 ? (level ? oxideRed : cream) : (level ? petrol : orange);
            y.solid(x, h, railZ, 9.7F, 3.85F, 7.4F, paint);
            y.art(x, h + 3.57F, railZ, 9.8F, .29F, 7.62F, ink);
            for (int i = -5; i <= 5; ++i)
                y.art(x + i * .84F, h + .2F, railZ, .18F, 3.34F, 7.59F, slate);
            for (float side : {-1.F, 1.F}) {
                y.art(x - 2.4F, h + 2.4F, railZ + side * 3.83F, 2.52F, .73F, .12F, enamel);
                for (float dz : {-2.4F, -.7F, .7F, 2.4F}) {
                    y.art(x + side * 4.87F, h + .22F, railZ + dz, .17F, 3.34F, .22F, marine);
                    y.art(x + side * 4.94F, h + 1, railZ + dz, .12F, .27F, .52F, gold);
                }
            }
        }
    }
    for (float z : {-153.F, -159.F}) {
        y.art(49.45F, 561.78F, z, .31F, .52F, .8F, oxideRed);
        p.lamp(49, 562, z, orange, .55F, true);
    }
    p.finish();
}

void platform(Port &p) {
    auto &y = p.y;
    p.deck(108, 560, -167, 128, 4);
    for (int i = 0; i < 63; ++i)
        y.art(46.F + 2 * i, 560, railZ, .53F, .09F, 8.4F, marine);
    for (float dz : {-3.F, 3.F}) {
        y.art(108, 560.09F, railZ + dz, 127, .09F, .44F, ink);
        y.art(108, 560.18F, railZ + dz, 127, .03F, .24F, cream);
    }
    y.solid(108, 560, -168.5F, 127, .47F, .6F, marine);
    y.solid(108, 561.21F, -168.5F, 127, .24F, .42F, gold);
    for (int i = 0; i <= 21; ++i) {
        const float x = 45.F + 6 * i;
        y.art(x, 560.47F, -168.5F, .3F, .74F, .36F, ivory);
        y.art(x, 560, -150.3F, 5.55F, .035F, .28F, gold);
        if (i % 3 == 2) {
            y.solid(x, 560, -168, 2, 2.35F, 1.22F, petrol);
            y.art(x, 561.86F, -167.36F, 1.55F, .3F, .14F, cyan);
            p.lamp(x, 562, -167, cyan, .45F);
        }
    }
    p.finish();

    // A straddle hoist clears the loaded boxes. Its spreader hangs over
    // the first stack and the operator's booth overhangs the opposite rail.
    for (float z : {-165.25F, -146.75F}) {
        for (float x : {52.F, 66.F}) {
            y.solid(x, 560, z, 3.3F, 1.65F, 3.4F, marine);
            y.solid(x, 561.65F, z, 1.67F, 13, 1.64F, orange);
            y.art(x, 563, z, 1.8F, 2, 1.8F, ivory);
            y.art(x, 573, z, 1.9F, .62F, 1.82F, ink);
            y.solid(x, 574.65F, railZ + (z - railZ) * .5F, 2, 2, 9.26F, orange);
        }
        y.solid(59, 573, z, 12.33F, 1.5F, 1.59F, petrol);
        girder(y, {52, 567, z}, {58, 573, z}, .85F, .85F, cream);
        girder(y, {66, 567, z}, {60, 573, z}, .85F, .85F, cream);
        y.art(59, 574.5F, z, 12.5F, .26F, .3F, gold);
    }
    y.solid(59, 575.32F, railZ, 12, 1.33F, 4, marine);
    for (float x : {54.F, 64.F}) {
        for (float z : {-153.F, -159.F}) {
            y.art(x, 571.12F, z, .19F, 5.5F, .19F, rubber);
            y.art(x, 576.65F, z, 2.6F, 1.2F, 2, petrol);
            y.art(x, 577.5F, z, 1.8F, .38F, 2.24F, ivory);
        }
    }
    y.solid(59, 570.82F, railZ, 13, .63F, 6.55F, gold);
    y.solid(68, 569, -146.7F, 5, 1.4F, 5, marine);
    y.solid(68, 570.4F, -146.7F, 4.6F, 3, 4.68F, glass);
    y.solid(68, 573.4F, -146.7F, 5.4F, .64F, 5.3F, ivory);
    for (float x : {66.F, 68.F, 70.F})
        y.art(x, 570.4F, -144.32F, .22F, 3, .27F, slate);
    p.lamp(68, 574.6F, -146.7F, orange, .9F, true);
    p.lamp(67, 568.45F, -146.7F, cyan);
    for (float x : {76.F, 84.F, 111.F}) {
        p.crate(x, 560, -137, x == 84 ? ivory : oxideRed);
        if (x == 76)
            p.crate(x, 563.02F, -137, petrol);
    }
    p.finish();

    // Signal mast and two hydraulic buffers beyond the locomotive's nose.
    for (float z : {-153.F, -159.F}) {
        y.solid(167, 560, z, 4, 1.92F, 2.1F, petrol);
        y.solid(165, 561.92F, z, 2.6F, 1.78F, 2.2F, orange);
        y.solid(163.34F, 562.16F, z, .85F, 1.45F, 1.75F, rubber);
        girder(y, {165, 563, z}, {170, 560.2F, z}, .48F, .65F, cream);
    }
    y.solid(158, 560, -149, 1, 10, 1, marine);
    y.solid(158, 566, -149, 1.4F, 5, 2.2F, ink);
    for (int i = 0; i < 3; ++i) {
        y.art(157.16F, 566.5F + i * 1.48F, -149, .32F, 1, 1, i == 2 ? orange : slate);
        y.art(156.9F, 567.52F + i * 1.48F, -149, 1.23F, .21F, 1.59F, marine);
    }
    p.lamp(156.85F, 570, -149, orange, .9F);
    p.crate(160, 560, -141, petrol);
    p.finish();
}
} // namespace freight

void railhead(Port &p) {
    auto &y = p.y;
    p.deck(108, 560, -149, 128, 32);
    p.deck(132, 560, -116.5F, 28, 33);
    p.drift(120, 560, -127);
    p.drift(120, 560, -113);
    p.drift(66, 560, -144);
    p.drift(88, 560, -139);
    p.drift(115, 560, -138);
    // Low windbreak on the exposed edge. Flat inlaid lights on the other
    // side leave an open turn from the landing into the lift approach.
    for (float z : {-129.F, -122.F, -115.F, -108.F}) {
        y.solid(119, 560, z, 1.4F, 2.38F, 6.88F, petrol);
        y.art(119, 562.25F, z, 1.59F, .22F, 6.88F, ivory);
        y.art(119.74F, 560.46F, z, .15F, .49F, 5.42F, orange);
        y.art(119.84F, 560.15F, z - .8F, .3F, 2.34F, .37F, marine);
    }
    for (float x : {122.F, 142.F}) {
        y.art(x, 560, -116.5F, .32F, .038F, 32, orange);
        for (float z : {-103.F, -114.F, -125.F}) {
            y.art(x, 560, z, 1.34F, .068F, 3, ink);
            y.art(x, 560.068F, z, .72F, .06F, 2.4F, cyan);
            p.lamp(x, 560.43F, z, cyan, .78F);
        }
    }
    for (int i = 0; i < 10; ++i) {
        for (float side : {-1.F, 1.F})
            y.art(132 + side * 6, 560, -102.F - i * 3.2F, .57F, .035F, 1.3F, cream);
    }
    p.finish();
    freight::platform(p);
    freight::cars(p);
    freight::engine(p);
}
