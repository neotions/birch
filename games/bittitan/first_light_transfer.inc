// A wrecked hydraulic lift divides the sortie. Orion can take the low
// inspection trench or step out onto the raised firing position.
void sortie_hoist(Block &b) {
    b.box(90, 0, -24, 3.1F, 10.71F, 11, graphite, true);
    b.box(90, 10.71F, -24, 3.19F, 1.31F, 11.14F, oxide, true);
    b.box(90, 3.12F, -29.58F, 2.87F, 6.17F, .46F, iron);
    for (float s : sides) {
        b.box(90 + s * 1.43F, 0, -29.7F, .35F, 10.5F, .32F, oxide);
        for (int j = 0; j < 7; ++j)
            b.box(90 + s * 1.55F, 1.21F + j * 1.4F, -24, .2F, .33F, 9.6F, copper);
    }
    for (int j = 0; j < 9; ++j)
        b.box(90, 3.43F + j * .64F, -29.88F, 2.16F, .44F, .17F, j == 4 ? amberLamp : graphite);
    b.bulb({90, 6.2F, -30.08F}, tungsten, .49F, 11);
    ramp_z(b, 80.8F, 88.33F, -41, -27, 0, 4, -1, iron);
    b.box(84.565F, 0, -22, 7.53F, 4, 10, iron, true);
    ramp_z(b, 80.8F, 88.33F, -17, -2, 4, 0, -1, iron);
    const Vec3 a{84.57F, 0, -41}, q{84.57F, 4, -27}, r{84.57F, 4, -17}, v{84.57F, 0, -2};
    for (const auto &[lo, hi] : {std::pair{a, q}, std::pair{q, r}, std::pair{r, v}}) {
        paving(b, lo, hi, 7.45F, floorBlue, 1.26F);
        for (float s : sides) {
            const auto along = east * (s * 3.13F) + up * .074F;
            ribbon(b, lo + along, hi + along, .23F, oxide);
            b.bar(lo + along + up * .07F, hi + along + up * .07F, .1F, ice);
        }
    }
    for (int j = 0; j < 15; ++j) {
        b.plane(95.45F, .093F, -39 + j * 2.4F, 6.92F, .88F, midnight);
        b.plane(95.45F, .11F, -39 + j * 2.4F, 6.92F, .31F, stone);
    }
}

// The passenger ramps end on the sorting floor. A separate maintenance
// gallery crosses above the loading line, with two descents into the fight.
void transfer_floor(Block &b) {
    constexpr float z = -32, deckY = 6;
    b.box(0, 5.14F, z, 28, .86F, 8, midnight, true);
    paving(b, {-14, deckY, z}, {14, deckY, z}, 8, floorBlue, 1.14F);
    // Keep the drive under the landing. The pilot sees the impact site
    // through the gantry before committing to either passenger ramp.
    b.box(0, 0, -36.5F, 11, 5.46F, 4, graphite, true);
    b.box(0, 5.46F, -36.5F, 11.28F, .32F, 4.2F, iron);
    baluster(b, {-5.68F, 6, -35.8F}, {5.68F, 6, -35.8F}, patina);
    b.plane(0, 6.07F, -35.44F, 11, .25F, brassEdge);
    b.box(0, 11.72F, -35, 13, 1.07F, 2.4F, iron, true);
    b.box(0, 11.45F, -35, 12.27F, .27F, 2.39F, copper);
    for (int k = -3; k <= 3; ++k)
        b.box(1.46F * k, 11.28F, -34.57F, 1.21F, .18F, .34F, amberLamp);
    for (float s : sides) {
        b.box(5.68F * s, 6, -34.95F, 1, 6.4F, 1.15F, oxide, true);
        b.box(5.68F * s, 6.39F, -34.31F, .27F, 5.41F, .19F, workLight);
        b.bulb({5.68F * s, 8, -34.08F}, ice, .31F, 7);
        b.box(s * 7.4F, 5.22F, -32, .6F, .38F, 8, copper);
        baluster(b, {s * 4.53F, 6, -28.15F}, {s * 13.9F, 6, -28.15F}, patina);
        b.box(s * 8.2F, 0, -32, 1.26F, 5.2F, 4, iron, true);
        b.box(s * 9.82F, 11.7F, -32, 8, 1, 6.55F, midnight, true);
        b.box(s * 9.82F, 11.48F, -32, 4.35F, .24F, 4.16F, ivory);
        b.bulb({s * 9.82F, 11.25F, -32}, tungsten, .31F, 10);
        b.box(s * 13.58F, 6, -28.85F, .64F, 6, .68F, patina, true);
    }
    baluster(b, {-13.87F, 6, -28}, {-13.87F, 6, -36});
    // Ramp widths support a stream of residents either side of a passing pilot.
    for (float x : {-10.F, 10.F, 75.F}) {
        const float w = x > 70 ? 4.3F : 6;
        ramp_z(b, x - w * .5F, x + w * .5F, -50, -36, 0, 6, -1, iron);
        paving(b, {x, 6, -36}, {x, 0, -50}, w, floorBlue, .86F);
        for (float s : sides) {
            const float u = x + s * (w * .5F - .15F);
            baluster(b, {u, 6, -36}, {u, 0, -50}, patina);
            ribbon(b, {u - s * .17F, 6.04F, -36}, {u - s * .17F, .04F, -50}, .13F, brassEdge);
            b.bulb({u, 6.8F, -36}, ice, .18F, 4);
            b.bulb({u, .76F, -49.8F}, ice, .18F, 4);
        }
    }
    span_deck(b, {14, 6, -32}, {78, 6, -32}, 8, .81F, midnight);
    paving(b, {14, 6, -32}, {78, 6, -32}, 8, railBlue, 1.14F);
    baluster(b, {14, 6, -28.14F}, {78, 6, -28.14F});
    baluster(b, {77.82F, 6, -28.14F}, {77.82F, 6, -36});
    for (const auto &[l, r] :
         {std::pair{14.F, 26.75F}, std::pair{31.25F, 46.5F}, std::pair{52.5F, 72.68F}})
        baluster(b, {l, 6, -35.87F}, {r, 6, -35.87F}, iron);
    // The intermediate flight threads the gap between two container stacks.
    ramp_z(b, 26.95F, 31.05F, -49.9F, -36, 0, 6, -1, iron);
    paving(b, {29, 6, -36}, {29, 0, -49.9F}, 4.1F, stone, .86F);
    for (float x : {27.F, 31.F})
        baluster(b, {x, 6, -36}, {x, 0, -49.9F}, oxide);
    for (int k = 0; k < 7; ++k) {
        const float x = 17.F + 9.4F * k;
        b.box(x, 0, -32, 1.58F, 5.22F, 5.9F, iron, true);
        b.box(x, 5.12F, -32, 1.9F, .48F, 8.22F, bronze);
        b.box(x, 6, -28.53F, 1.05F, 5.34F, .94F, patina, true);
        b.bar({x, 8.44F, -28.6F}, {x, 11.1F, -31.1F}, .65F, copper);
        b.box(x, 10.98F, -32, 1.04F, .68F, 7.9F, iron, true);
        b.box(x, 10.77F, -32, .42F, .21F, 6.67F, workLight);
        b.bulb({x, 10.49F, -32}, ice, .24F, 7);
        // Keep pallets away from the two ramps and clear of the service doors.
        if (k == 1 || k == 3 || k == 5)
            cargo(b, k == 1 ? 34.F : x + 3, 6, -34.33F, railBlue, 3.34F, 1.17F, 2.41F);
    }
    b.box(44.8F, 11.4F, -29.66F, 58, .6F, 3.4F, railBlue, true);
    b.box(44.8F, 11.44F, -31.39F, 58, .3F, .24F, copper);
    // A reach truck has stopped half way through retrieving a pallet.
    // Its mast splits the street, leaving the commuter lane and flank open.
    for (float x : {34.F, 61.F}) {
        const float lane = x < 40 ? -60.32F : -47.79F;
        b.box(x, 0, lane, 5.7F, 1.46F, 3.4F, oxide, true);
        b.box(x + .7F, 1.46F, lane, 2.6F, 2.08F, 3.25F, midnight, true);
        b.box(x + .7F, 3.54F, lane, 2.91F, .31F, 3.5F, ivory);
        for (float s : sides) {
            b.box(x + .7F, 2, lane + 1.63F * s, 2.24F, 1.29F, .16F, glass);
            b.box(x - 2.76F, .07F, lane + s * .93F, .36F, 5.38F, .37F, iron, true);
            b.box(x - 3.8F, 1.3F, lane + s * .93F, 2.59F, .16F, .27F, stone);
        }
        b.bulb({x - 1, 3.82F, lane}, amber, .24F, 6, Block::Kind::beacon);
    }
}
