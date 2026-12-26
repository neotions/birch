// The cross-transfer shed at E. The tank sits in the blast door, leaving
// the outer bay empty for the long drop. Keep both landing lanes roofless.
namespace brake_house {
constexpr Color oxide{.64F, .19F, .07F}, alloy{.56F, .66F, .69F}, rubber{.055F, .07F, .08F};

// The overlapping courses approximate a round casting on a square voxel grid.
void barrel(Yard &y, float x, float h, float z, float width, float diameter, Color c) {
    y.solid(x, h - diameter * .5F, z, width, diameter, diameter * .52F, c);
    y.solid(x, h - diameter * .42F, z, width, diameter * .84F, diameter * .84F, c);
    y.solid(x, h - diameter * .26F, z, width, diameter * .52F, diameter, c);
}

void drum(Port &p, float x, Color paint) {
    auto &y = p.y;
    constexpr float z = -58, h = 810.5F;
    y.solid(x, 804, z, 13, 1.15F, 10, marine);
    y.solid(x, 805.15F, z, 12, .28F, 9.5F, paint);
    barrel(y, x, h, z, 8, 6.4F, ink);
    for (int i = 0; i < 18; ++i) {
        const float dx = x - 3.4F + .4F * i;
        y.art(dx, h - 3.31F, z, .25F, 6.62F, 3.44F, slate);
        y.art(dx, h - 2.8F, z, .25F, 5.6F, 5.6F, slate);
        y.art(dx, h - 1.72F, z, .25F, 3.44F, 6.62F, slate);
    }
    for (float s : {-1.F, 1.F}) {
        const float dx = x + s * 4.05F;
        barrel(y, dx, h, z, .75F, 9.4F, paint);
        barrel(y, dx + s * .53F, h, z, .43F, 8.1F, marine);
        y.solid(x + s * 5.5F, 805.43F, z, 1.46F, 3.3F, 6.4F, petrol);
        y.solid(x + s * 5.5F, 808.73F, z, 1.46F, 3.74F, 4.3F, petrol);
        y.art(x + s * 5.5F, 812.47F, z, 1.7F, .34F, 4.48F, ivory);
        barrel(y, x + s * 5.7F, h, z, 1.84F, 2.65F, alloy);
        y.art(x + s * 6.7F, h - .84F, z, .28F, 1.68F, 1.68F, rubber);
        y.art(x + s * 6.88F, h - .5F, z, .11F, 1, 1, orange);
        for (int i = 0; i < 12; ++i) {
            const float a = i * std::numbers::pi_v<float> / 6;
            y.art(dx + s * .81F, h - .17F + 3.54F * std::sin(a), z + 3.54F * std::cos(a), .22F,
                  .34F, .34F, cream);
        }
        for (float t : {-1.F, 1.F})
            girder(y, {x + s * 5.45F, 805.4F, z + t * 4.55F}, {x + s * 5.45F, 811, z + t * 1.6F},
                   .62F, .62F, alloy);
    }
    // A pair of cables disappears into the duct below the brakes.
    for (float s : {-1.F, 1.F}) {
        girder(y, {x + s * 2.36F, h + 2.9F, z - 1.5F}, {x + s * 2.36F, 804, -65.3F}, .32F, .32F,
               rubber);
        y.solid(x + s * 2.36F, 804, -65.3F, 2.75F, .61F, 1.3F, orange);
        y.art(x + s * 2.36F, 804.6F, -65.3F, 2.22F, .05F, .86F, ink);
    }
    p.finish();
}

void gallery(Port &p) {
    auto &y = p.y;
    // The stairs use the rear aisle. The narrow roof over the drums doubles
    // as a service walk with an open view down onto the landing.
    for (float x : {52.F, 72.F, 92.F}) {
        for (float z : {-71.F, -49.F}) {
            y.solid(x, 804, z, 1.2F, 13, 1.3F, petrol);
            y.art(x, 804, z, 1.48F, 2, 1.55F, orange);
            y.art(x, 806, z, 1.54F, .32F, 1.62F, ivory);
            girder(y, {x, 811, z}, {x, 816, z + (z < -60 ? 5.F : -5.F)}, .8F, .8F, alloy);
        }
        y.solid(x, 816, -60, 1.6F, 1.1F, 24, marine);
        p.lamp(x, 815.22F, -70, ivory, .78F);
    }
    y.solid(72, 817, -59, 44, 1, 22, slate);
    y.solid(72, 816, -70, 44, 1.7F, 1.1F, oxide);
    y.art(72, 817.37F, -70.62F, 44, .28F, .18F, orange);
    for (float x = 54; x < 94; x += 4) {
        y.art(x, 818, -59, .12F, .05F, 21, marine);
        y.art(x, 815.7F, -68, 2.48F, .18F, .44F, ivory);
    }
    for (float z : {-69.6F, -48.5F}) {
        y.solid(72, 818, z, 43, .31F, .42F, marine);
        for (float x = 51; x < 94; x += 3.5F)
            y.solid(x, 818.31F, z, .18F, 1.03F, .2F, marine);
        y.solid(72, 819.31F, z, 42.3F, .16F, .24F, gold);
    }
    for (int i = 0; i < 40; ++i) {
        const float x = 113.75F - .5F * i, top = 804.35F + .35F * i;
        y.solid(x, top - 1.2F, -51, .5F, 1.2F, 4, marine);
        if (i % 4 == 0)
            y.art(x + .17F, top, -51, .16F, .035F, 3.9F, orange);
    }
    for (float z : {-52.86F, -49.14F})
        girder(y, {94, 816.7F, z}, {114, 802.75F, z}, .44F, .55F, petrol);
    y.solid(104, 804, -51, 1, 6, 3.8F, petrol);
    p.finish();
    // Back wall, breaker cabinets and an open operator's station at the end.
    y.solid(72, 804, -48.5F, 40, 12, 1, marine);
    for (float x = 55; x < 92; x += 5) {
        y.art(x, 805, -49, 4.7F, 8, .24F, petrol);
        y.art(x, 813.5F, -49, 4.7F, 1, .28F, cream);
        y.solid(x, 804, -49.63F, 3.7F, 3.4F, 1.18F, slate);
        for (float dx : {-1.2F, 0.F, 1.2F}) {
            y.art(x + dx, 804.25F, -50.27F, 1.1F, 3, .14F, ivory);
            y.art(x + dx, 806.53F, -50.36F, .65F, .32F, .1F, glass);
            y.art(x + dx, 806.56F, -50.42F, .28F, .15F, .06F, orange);
        }
    }
    y.solid(89, 804, -65, 1.3F, 1.14F, 7, marine);
    y.solid(89, 805.14F, -65, 1.55F, .17F, 7, ivory);
    for (float z : {-67.F, -65.F, -63.F}) {
        y.solid(88.55F, 805.31F, z, .35F, 1.3F, 1.84F, ink);
        y.art(88.76F, 805.51F, z, .09F, .94F, 1.61F, glass);
        for (int i = 0; i < 4; ++i)
            y.art(88.83F, 805.65F + i * .18F, z - .22F, .05F, .075F, i == 2 ? .45F : .85F,
                  i == 2 ? orange : cyan);
        p.lamp(88.95F, 806.1F, z, cyan, .26F);
    }
    y.solid(89.7F, 804, -49.8F, 3, 6, 1.4F, oxide);
    p.finish();
}

void carrier(Port &p) {
    auto &y = p.y;
    for (float x : {117.F, 139.F}) {
        y.solid(x, 804, -57, 3, 14, 12, marine);
        y.solid(x, 804, -63, 3.7F, 2.6F, 1.3F, petrol);
        y.art(x, 806.6F, -63, 3.7F, .4F, 1.3F, orange);
        for (float dx : {-1.17F, 1.17F})
            y.art(x + dx, 807, -63, .35F, 10.7F, .52F, cream);
        for (int i = 0; i < 12; ++i)
            y.art(x, 807.7F + i * .54F, -63, 1.8F, .23F, .28F, ink);
        y.art(x, 815, -63, 1.6F, .48F, .42F, orange);
        p.lamp(x, 815.27F, -63.36F, orange, .83F, true);
    }
    y.solid(128, 814.5F, -57, 19, 3.5F, 8, ink);
    y.solid(128, 816, -62, 19, 2, 2, oxide);
    for (int i = 0; i < 6; ++i)
        y.art(128, 814.5F + i * .47F, -61, 18.9F, .23F, .24F, slate);
    y.solid(128, 813.65F, -57, 19, .85F, 8, gold);
    for (float x = 119; x < 137.5F; x += 2)
        y.art(x, 813.65F, -61, 1, .85F, .18F, ink);
    y.art(128, 816.4F, -63, 12, .87F, .26F, ivory);
    // Halfway through the shutter. The unlatched fittings and exposed
    // drawbar face the loading bay.
    y.solid(128, 806, -60, 17.9F, 1.3F, 8.8F, petrol);
    y.art(128, 806.95F, -60, 18.1F, .25F, 9, orange);
    for (float x : {121.F, 124.F, 132.F, 135.F}) {
        y.solid(x, 804, -60, 2.36F, 2.2F, 8.4F, rubber);
        y.art(x, 804.46F, -64.23F, 1.55F, 1.42F, .22F, alloy);
        y.art(x, 804.8F, -64.42F, .83F, .77F, .2F, oxide);
    }
    barrel(y, 128, 810.42F, -60, 14.3F, 6.24F, ivory);
    for (float s : {-1.F, 1.F}) {
        barrel(y, 128 + s * 7.68F, 810.42F, -60, 1.1F, 5.1F, alloy);
        barrel(y, 128 + s * 8.61F, 810.42F, -60, .81F, 3.2F, marine);
        y.art(128 + s * 5.6F, 807.3F, -60, .57F, 6.3F, 3.5F, orange);
        y.art(128 + s * 5.6F, 807.73F, -60, .57F, 5.4F, 5.41F, orange);
        y.art(128 + s * 5.6F, 808.69F, -60, .57F, 3.46F, 6.48F, orange);
        y.art(128 + s * 7.5F, 806.48F, -64.56F, 1, .32F, .17F, ivory);
        p.lamp(128 + s * 7.5F, 806.6F, -64.7F, ivory, .43F);
    }
    y.solid(128, 805, -65.25F, 2, 1.4F, 1.7F, ink);
    y.art(128, 805.25F, -66.1F, 1.4F, .84F, .22F, orange);
    y.art(128, 809.6F, -63.14F, 5, 1.6F, .14F, petrol);
    for (float x : {126.5F, 128.F, 129.5F})
        y.art(x, 810.1F, -63.24F, .85F, .44F, .14F, ivory);
    p.finish();
}

void pit(Port &p) {
    auto &y = p.y;
    p.deck(103, 804, -60, 106, 24);
    p.deck(129, 804, -80, 46, 16);
    p.deck(115, 804, -97, 18, 18);
    p.deck(146, 804, -97, 12, 18);
    p.deck(129, 804, -110, 46, 8);
    p.finish();
    for (float z : {-87.65F, -106.35F}) {
        y.art(132, 804, z, 16, .06F, .65F, gold);
        for (int i = 0; i < 8; ++i)
            y.art(125.F + i * 2.F, 804.06F, z, 1, .02F, .65F, ink);
        for (float x : {123.65F, 140.35F}) {
            y.solid(x, 804, z, .86F, .38F, .86F, ink);
            y.art(x, 804.38F, z, .64F, .44F, .64F, gold);
            p.lamp(x, 804.85F, z, gold, 1.12F);
        }
    }
    for (float s : {-1.F, 1.F}) {
        const float x = 132 + s * 8.35F;
        y.art(x, 804, -97, .65F, .06F, 18, gold);
        for (int i = 0; i < 9; ++i)
            y.art(x, 804.06F, -89.F - i * 2.F, .65F, .02F, 1, ink);
        // Recessed runner rails run continuously to the carrier wheels.
        for (float z : {-76.F, -110.F}) {
            const float d = z == -76 ? 20.F : 6.F;
            y.art(132 + s * 4, 804, z, .6F, .05F, d, ink);
            y.art(132 + s * 4, 804.05F, z, .21F, .035F, d, alloy);
        }
        for (float dz = 0; dz < 16; dz += 4) {
            y.art(x + s * 1.1F, 804, -90 - dz, 1.15F, .035F, 3.46F, marine);
            for (int j = 0; j < 6; ++j)
                y.art(x + s * 1.1F, 804.035F, -88.7F - dz - .5F * j, .8F, .02F, .21F, ink);
        }
    }
    // Edge protection, broken at the lift approach. Leave both drops open.
    for (float z : {-78.F, -92.F, -106.F}) {
        y.solid(106.61F, 804, z, 1.2F, 1.6F, 10, petrol);
        y.art(106.61F, 805.6F, z, 1.25F, .22F, 10, ivory);
        for (float dz : {-4.F, 4.F})
            y.art(106.61F, 804, z + dz, 1.32F, 1.83F, .62F, orange);
    }
    for (float z : {-75.F, -88.F}) {
        y.solid(150, 804, z, 3.7F, 2.3F, 6, marine);
        for (int i = 0; i < 6; ++i)
            y.art(150, 804.25F + i * .3F, z, 3.81F, .13F, 5.2F, slate);
        y.art(150, 806.3F, z, 3.86F, .23F, 6.1F, orange);
    }
    p.crate(111, 804, -65, orange);
    p.crate(102, 804, -68, petrol);
    p.crate(102, 807, -68, ivory);
    p.drift(107.35F, 804, -92);
    p.drift(107.5F, 804, -106);
    p.drift(116, 804, -64);
    p.drift(138, 804, -64);
    p.drift(120, 804, -66);
    p.finish();
}
} // namespace brake_house

void brake(Port &p) {
    brake_house::pit(p);
    brake_house::carrier(p);
    brake_house::drum(p, 62, orange);
    brake_house::drum(p, 81, brake_house::oxide);
    brake_house::gallery(p);
}
