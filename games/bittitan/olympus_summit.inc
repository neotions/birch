// The road starts just behind the overlook. Its inland branch carries the
// two colour-coded supply lines all the way up to the compressor hall.
namespace summit {
constexpr float apron = 1110.25F, storage = 1134.25F, plant = 1165.25F;
constexpr Color enamel{.72F, .78F, .78F}, blue{.09F, .56F, .68F};
constexpr std::array banks{-1.F, 1.F};

// A recessed trench cover beside the service aisle. Keep the bars on top
// of the existing walkable slab so wheel and pilot paths stay continuous.
void drain(Yard &y, float x, float h, float z) {
    y.art(x, h + .03F, z, .89F, .028F, 3.6F, ink);
    for (int n = -5; n <= 5; ++n)
        y.art(x, h + .058F, z + n * .3F, .78F, .018F, .13F, concrete);
    for (float side : banks)
        y.art(x + side * .43F, h + .058F, z, .07F, .018F, 3.6F, enamel);
}

// Valve cabinet mounted outside the clear lane. A shallow inset, square
// needle gauge and handwheel face the operator approaching from downhill.
void valve(Port &p, float x, float h, float z, Color stripe) {
    auto &y = p.y;
    y.solid(x, h, z, 2.4F, 2.45F, 1.45F, petrol);
    y.art(x, h + 2.32F, z, 2.56F, .2F, 1.58F, ivory);
    y.art(x, h + .16F, z, 2.48F, .23F, 1.5F, stripe);
    y.art(x, h + .55F, z - .73F, 2.07F, 1.55F, .12F, glass);
    y.art(x + .58F, h + 1.42F, z - .81F, .58F, .48F, .08F, enamel);
    y.art(x + .58F, h + 1.56F, z - .86F, .43F, .1F, .03F, cyan);
    for (float dy : {.73F, .90F, 1.07F})
        y.art(x + .58F, h + dy, z - .81F, .59F, .074F, .08F, slate);
    y.art(x - .39F, h + 1.16F, z - .88F, .29F, .29F, .36F, enamel);
    for (float s : banks) {
        y.art(x - .39F, h + 1.25F + s * .45F, z - 1.05F, .8F, .105F, .1F, stripe);
        y.art(x - .39F + s * .45F, h + .94F, z - 1.05F, .105F, .73F, .1F, stripe);
        girder(y, {x - .8F, h + 1.31F + s * .41F, z - 1.05F},
               {x + .02F, h + 1.31F - s * .41F, z - 1.05F}, .075F, .07F, stripe);
    }
    p.lamp(x + .58F, h + 1.61F, z - .91F, cyan, .17F);
}

// Concrete socket, steel stem, contrasting slip joint and load spreader.
void pier(Yard &y, float x, float top, float z, float bottom) {
    const float width = top - bottom > 50.F ? 4.F : 2.8F;
    y.solid(x, bottom, z, width, top - bottom, width, marine);
    y.art(x, top - 2.4F, z, width + 1.7F, .9F, width + 1.7F, orange);
    y.art(x, top - .95F, z, width + 3, .95F, width + 3, concrete);
}

void road(Port &p) {
    auto &y = p.y;
    p.deck(60, apron, 16, 120, 12);
    p.deck(114, apron, 5, 12, 10);
    for (float x : {15.F, 44.F, 66.F, 84.F})
        p.drift(x, apron, 19.36F);
    for (float x = 8; x < 120; x += 8) {
        y.art(x, apron, 16, 4, .04F, .35F, gold);
        p.lamp(x, apron + .55F, 11, gold, .35F);
    }
    for (float x : {28.F, 48.F, 68.F, 88.F, 108.F}) {
        const float base = x < 80 ? 1072.F : x < 100 ? 1024.F : 840.F;
        pier(y, x, apron - 5, 16, base);
        for (float s : banks)
            girder(y, {x, apron - 12, 16}, {x + 8 * s, apron - 5, 16}, .85F, 1.6F, petrol);
        y.solid(x, apron, 10.65F, 5.5F, 1.15F, .85F, marine);
        y.art(x, apron + .97F, 10.65F, 5.7F, .23F, .93F, orange);
        for (float s : banks)
            y.art(x + s * 1.94F, apron + .12F, 11.1F, .28F, .74F, .06F, ivory);
    }
    // Low road barrier and the outboard pipe elbow stop short of the
    // lookout over the launch deck, leaving the stair landing to the east.
    for (float x : {12.F, 36.F, 60.F, 84.F}) {
        y.solid(x, apron, 21.45F, 17.F, 1.2F, .86F, petrol);
        y.art(x, apron + 1.2F, 21.45F, 17.1F, .18F, .96F, ivory);
        for (float i : {-6.F, -3.F, 0.F, 3.F, 6.F})
            y.art(x + i, apron + .05F, 21.03F, .28F, 1.1F, .22F, orange);
    }
    for (float s : banks) {
        const float x = 96 + 7.4F * s;
        y.solid(x, 1044, 8, .85F, apron - 1044, .85F, s < 0 ? ivory : orange);
        y.solid(x, 1044, 2, .85F, 1.F, 12, s < 0 ? ivory : orange);
        y.solid(x, apron - 2, 15, .85F, 1, 14, s < 0 ? ivory : orange);
        for (float h = 1059; h < 1109; h += 10)
            y.art(x, h, 8, 1.3F, .9F, 1.3F, petrol);
    }
    for (float x : {110.F, 118.F}) {
        y.solid(x, apron, 1, .88F, .86F, .88F, petrol);
        y.art(x, apron + .84F, 1, .64F, .17F, .64F, gold);
        p.lamp(x, apron + 1.22F, 1, gold, .48F);
    }
    for (int i = -4; i <= 4; ++i)
        y.art(114 + i * .55F, apron, 3.5F + std::abs(i) * .47F, .6F, .06F, .95F, gold);
    p.finish();

    // Wind portals on the approach. Leave the outer ledge open to the ship.
    for (float x : {16.F, 56.F, 86.F}) {
        for (float s : banks) {
            y.solid(x, apron, 16 + 5 * s, 1.62F, 7, 1, petrol);
            y.art(x, apron + .4F, 16 + 5 * s, 1.85F, .54F, 1.14F, orange);
            y.art(x, apron + 1.68F, 16 + 5 * s, 1.68F, 3.3F, 1.1F, ivory);
            girder(y, {x, apron + 5.2F, 16 + 5 * s}, {x, apron + 7.2F, 16 + 2.6F * s}, .6F, .64F,
                   orange);
        }
        y.solid(x, apron + 7, 16, 2, 1.2F, 11.8F, petrol);
        y.art(x, apron + 8.19F, 16, 2.3F, .31F, 12.4F, ivory);
        y.art(x, apron + 6.87F, 16, 1.8F, .18F, 4.F, gold);
        p.lamp(x, apron + 6.6F, 16, gold, .43F);
    }
    // Charging sockets and the two drains run alongside the outer barrier.
    for (float x : {29.F, 68.F}) {
        valve(p, x, apron, 19.76F, orange);
        for (float side : banks) {
            y.solid(x + side * 1.75F, apron, 19.8F, .55F, 1.63F, .55F, ivory);
            y.art(x + side * 1.75F, apron + 1.12F, 19.8F, .62F, .32F, .62F, orange);
        }
        drain(y, x + 4, apron, 18.5F);
    }
    for (float x = 12; x <= 101; x += 12) {
        y.art(x, apron + .03F, 13.2F, 8, .024F, .17F, enamel);
        for (float dx : {-3.F, 0.F, 3.F})
            y.art(x + dx, apron + .03F, 12.68F, .42F, .024F, .65F, gold);
    }
    p.finish();
}

// Control station at the split in the road. An open central passage and
// a counter on either side let a pilot cut behind the operator consoles.
void dispatch(Port &p) {
    auto &y = p.y;
    p.deck(96, apron, 32, 14, 20);
    p.deck(96, apron, 55, 42, 26);
    p.deck(96, apron, 83, 14, 30);
    for (float z : {32.F, 50.F, 64.F, 82.F, 96.F})
        pier(y, 96, apron - 5, z, 1080);
    for (float side : banks) {
        const float x = 96 + 14 * side;
        pier(y, x, apron - 5, 55, 1080);
        y.solid(x, apron + 5.05F, 55, 14, 1.1F, 24, petrol);
        y.art(x, apron + 6.13F, 55, 14.4F, .34F, 24.5F, ivory);
        y.solid(x + 6 * side, apron, 55, 1.F, 5.1F, 21, ivory);
        for (float dz : {-9.F, 9.F}) {
            y.solid(x, apron, 55 + dz, 12, .96F, .74F, marine);
            y.solid(x, apron + .96F, 55 + dz, 11.8F, 3.2F, .54F, glass);
            y.solid(x, apron + 4.16F, 55 + dz, 12, 1, .74F, ivory);
            for (float dx : {-5.7F, -2.F, 2.F, 5.7F})
                y.art(x + dx, apron + .96F, 55 + dz, .34F, 3.2F, .66F, petrol);
            y.art(x, apron + 1.02F, 55 + dz, 12, .19F, .86F, orange);
            y.solid(x - 6 * side, apron, 55 + dz, 1.25F, 11, 1.3F, petrol);
            y.art(x - 6 * side, apron + 5.3F, 55 + dz, 1.4F, 1.15F, 1.48F, orange);
        }
        // Interrupted shift, two glowing slates and a vacant swivel seat.
        y.solid(x - 3 * side, apron, 55, 1.3F, 1.03F, 8, marine);
        y.art(x - 3 * side, apron + 1.03F, 55, 1.43F, .12F, 8.2F, ivory);
        for (float dz : {-2.F, 2.F}) {
            y.solid(x - 3.35F * side, apron + 1.15F, 55 + dz, .22F, .82F, 1.54F, ink);
            y.art(x - 3.23F * side, apron + 1.28F, 55 + dz, .035F, .59F, 1.36F, blue);
            for (int i = 0; i < 3; ++i)
                y.art(x - 3.2F * side, apron + 1.4F + i * .14F, 55 + dz, .035F, .055F,
                      1.06F - i * .18F, cyan);
        }
        y.solid(x, apron, 54, 1, .62F, 1.15F, ink);
        y.solid(x + .42F * side, apron + .62F, 54, .22F, .84F, 1.15F, saffron);
        y.art(x, apron + 4.88F, 55, 1, .16F, 10.F, ivory);
        p.lamp(x, apron + 4.75F, 55, cyan);
        // Louvered roof access unit.
        y.solid(x + 2 * side, apron + 6.4F, 55, 6, 2.1F, 12, enamel);
        for (float dz = -4; dz <= 4; dz += 1)
            y.art(x + 2 * side, apron + 8.5F, 55 + dz, 5, .12F, .68F, marine);
        p.finish();
    }
    // The feed returns below the operator booths to keep the doors clear.
    for (float s : banks) {
        const float x = 96 + s * 7.4F;
        const Color c = s < 0 ? ivory : orange;
        y.solid(x, apron - 2.1F, 32, 1.3F, 1.35F, 20, c);
        y.solid(x, apron - 2.F, 70, 1.3F, 3.8F, 4, c);
        y.solid(x, apron + .58F, 84, 1.3F, 1.24F, 28, c);
        for (float z : {71.F, 81.F, 91.F})
            y.solid(x, apron - 3, z, 1.5F, 5.F, 1.1F, petrol);
    }
    for (float z : {46.F, 64.F}) {
        y.solid(96, apron + 10.5F, z, 19, 1, 2, orange);
        y.art(96, apron + 10.45F, z, 12, .16F, 1.5F, ivory);
        p.lamp(96, apron + 10.1F, z, cyan, .68F);
    }
    y.solid(110, apron + 8.5F, 56, 1, 21, 1, petrol);
    for (float h : {22.F, 25.F, 28.F})
        y.art(110, apron + h, 56, 4, .29F, .35F, ivory);
    p.lamp(110, apron + 30, 56, orange, .85F, true);
    p.finish();
}

// The mantles follow the stair pitch outside the running lane. Each span has
// a stepped collision backing and two pressure collars above the cradle.
void grade(Port &p, float z, float bottom, float length, float rise, int count) {
    auto &y = p.y;
    const float step = length / count;
    for (int i = 0; i < count; ++i) {
        const float top = bottom + rise * (i + 1) / count;
        const float centre = z + step * (i + .5F);
        y.solid(96, top - 6, centre, 14, 6, step, slate);
        for (float s : banks)
            y.art(96 + 5.6F * s, top, centre, .29F, .04F, step, gold);
        if (i % 6 == 0)
            y.art(96, top, centre - .28F * step, 9, .03F, .1F, enamel);
    }
    p.finish();
    for (float s : banks) {
        const float x = 96 + 7.4F * s;
        const Color colour = s < 0 ? ivory : orange;
        constexpr int spans = 8;
        const float dz = length / spans, dy = rise / spans;
        for (int i = 0; i < spans; ++i) {
            const float h = bottom + i * dy, at = z + i * dz;
            y.solid(x, h - 5, at + dz * .5F, 1.15F, 6 + dy * .5F, dz, petrol);
            girder(y, {x, h + 1.1F, at}, {x, h + 1.1F + dy, at + dz}, 1.36F, 1.36F, colour);
            y.solid(x, h - 1, at, 1.7F, 3.1F, 1.42F, marine);
            y.art(x, h + 1.38F, at, 1.77F, .64F, 1.52F, saffron);
            if (i % 2 == 0)
                p.lamp(x, h + 2.3F, at, gold, .48F);
        }
    }
    for (float start : {.05F, .45F, .9F}) {
        const float h = bottom + rise * start;
        pier(y, 96, h - 4, z + start * length, h - 40);
    }
    p.finish();
}
// Twin oxygen accumulators. Each course is a stepped octagon. The end
// courses narrow around a pressurised crown and the bottom drain manifold.
void oxygen(Port &p, float z) {
    auto &y = p.y;
    constexpr float x = 68;
    y.solid(x, storage, z, 23, 1.6F, 23, concrete);
    for (float s : banks) {
        y.solid(x + 7 * s, storage + 1.6F, z, 2, 5, 15, petrol);
        y.art(x + 7 * s, storage + 4, z, 2.4F, 1.F, 15.6F, orange);
    }
    constexpr std::array width{9.F, 15.F, 19.F, 21.F, 22.F, 22.F, 21.F, 19.F, 15.F, 9.F};
    for (size_t i = 0; i < width.size(); ++i) {
        const float w = width[i], h = storage + 5 + float(i) * 2.2F;
        const auto paint = i == 5 ? blue : i == 4 ? petrol : ivory;
        y.solid(x, h, z, w, 2.2F, .54F * w, paint);
        y.solid(x, h, z, .54F * w, 2.2F, w, paint);
        y.solid(x, h, z, .85F * w, 2.2F, .85F * w, paint);
    }
    y.solid(x, storage + 27, z, 8, .85F, 8, petrol);
    y.solid(x, storage + 27.85F, z, 4, 2, 4, marine);
    y.solid(x, storage + 29.85F, z, 5, .7F, 5, orange);
    p.lamp(x, storage + 31, z, orange, .74F, true);
    y.solid(x + 12, storage + 1.2F, z, 1.5F, 15.5F, 1.5F, petrol);
    y.solid(x + 11, storage + 16, z, 3, 1.5F, 1.5F, blue);
    for (float h = 3; h < 16; h += 3)
        y.art(x + 12, storage + h, z, 1.8F, .8F, 1.8F, ivory);
    p.finish();
}

// Methane arrives in horizontal vacuum jackets on twin rust-orange saddles.
void methane(Port &p, float x) {
    auto &y = p.y;
    for (float z : {190.F, 208.F, 226.F}) {
        y.solid(x, storage, z, 13, 2.1F, 3, marine);
        for (float s : banks)
            y.solid(x + 5 * s, storage + 2.1F, z, 2, 6, 2.8F, orange);
    }
    for (float s : banks) {
        y.solid(x, storage + 6, 208 + s * 22, 6, 6, 4, petrol);
        y.art(x, storage + 7, 208 + s * 24, 4, 4, .3F, orange);
        y.art(x, storage + 8, 208 + s * 24.25F, 2, 2, .45F, ink);
        p.lamp(x, storage + 12.6F, 208 + s * 22, gold);
    }
    y.solid(x, storage + 3, 208, 6, 12, 42, ivory);
    y.solid(x, storage + 4, 208, 10, 10, 42, ivory);
    y.solid(x, storage + 6, 208, 12, 6, 42, ivory);
    for (float z : {190.F, 201.F, 215.F, 226.F}) {
        y.art(x, storage + 2.85F, z, 6.4F, 12.3F, 1.24F, petrol);
        y.art(x, storage + 3.85F, z, 10.4F, 10.3F, 1.24F, petrol);
        y.art(x, storage + 5.85F, z, 12.4F, 6.3F, 1.24F, petrol);
    }
    y.solid(x, storage + 15, 208, 1.2F, 1.1F, 39, orange);
    for (float z = 191; z <= 225; z += 4)
        y.art(x, storage + 15, z, 1.48F, 1.26F, .42F, marine);
    p.finish();
}

void tank_farm(Port &p) {
    auto &y = p.y;
    p.deck(96, storage, 208, 92, 60);
    for (float z : {181.F, 198.F, 218.F, 235.F}) {
        p.drift(88, storage, z);
        p.drift(105, storage, z);
    }
    for (float x : {58.F, 96.F, 134.F})
        for (float z : {184.F, 230.F})
            pier(y, x, storage - 5, z, 1092);
    p.finish();
    for (float side : banks) {
        const float feed = 96 + side * 8;
        const Color paint = side < 0 ? blue : orange;
        for (float z : {186.F, 207.F, 231.F}) {
            valve(p, feed, storage, z, side < 0 ? gold : orange);
            // The insulated drops run from the overhead line into the
            // individual valve bodies. Joint straps repeat the tank colours.
            y.solid(feed, storage + 2.45F, z, .84F, 6.6F, .84F, side < 0 ? ivory : paint);
            for (float dh : {2.7F, 4.F, 7.6F}) {
                y.art(feed, storage + dh, z, 1.09F, .34F, 1.09F, marine);
                y.art(feed, storage + dh + .34F, z, 1.05F, .18F, 1.05F, paint);
            }
            drain(y, 96 + side * 4.8F, storage, z);
        }
        for (float z = 181; z < 237; z += 5) {
            y.art(96 + side * 2.44F, storage + .03F, z, .21F, .026F, 4.4F, ivory);
            y.art(96 + side * 2.75F, storage + .03F, z, .18F, .026F, 4.4F, paint);
        }
        // Paired lower headers leave the aisle at each pump island.
        for (float z : {193.F, 222.F}) {
            for (float dh : {.72F, 1.38F}) {
                y.solid(feed + side * 4, storage + dh, z, 8, .45F, .45F, paint);
                for (float dx : {1.F, 4.F, 7.F})
                    y.art(feed + side * dx, storage + dh - .07F, z, .25F, .59F, .59F, marine);
            }
            y.solid(feed, storage, z, 1.3F, 1.96F, 1.2F, slate);
            y.art(feed, storage + 1.92F, z, 1.45F, .22F, 1.36F, gold);
        }
        p.finish();
    }
    oxygen(p, 193);
    oxygen(p, 222);
    methane(p, 116);
    methane(p, 132);
    // Two continuous feeds pass directly over the central crossing.
    for (float s : banks) {
        const float x = 96 + 8 * s;
        y.solid(x, storage + 9, 208, 1.8F, 1.65F, 60, s < 0 ? ivory : orange);
        for (float z : {179.F, 198.F, 218.F, 237.F}) {
            y.solid(x, storage, z, 2, 9, 1.85F, petrol);
            y.art(x, storage + 8.85F, z, 2.32F, 2.08F, 2, slate);
            y.art(x, storage + .4F, z, 2.24F, .8F, 2, orange);
            p.lamp(x - s * 1.17F, storage + 7.8F, z, s < 0 ? cyan : gold, .59F);
        }
        for (float z : {179.F, 237.F})
            y.art(x, storage + 1, z, 2.06F, 7, 1.89F, s < 0 ? ivory : orange);
        for (float z : {193.F, 222.F})
            y.solid(x + s * 4, storage + 9, z, 8, 1.46F, 1.46F, s < 0 ? blue : orange);
        // The offset valve chests break the sightline on either approach.
        const float z = 208 + 16 * s;
        y.solid(96 + s * 5, storage, z, 4, 2, 6, marine);
        y.art(96 + s * 5, storage + 1.7F, z, 4.15F, .35F, 6.1F, ivory);
        for (float t : {-2.F, 0.F, 2.F}) {
            y.art(96 + s * 2.98F, storage + .41F, z + t, .09F, .85F, 1.35F, ink);
            y.art(96 + s * 2.91F, storage + .96F, z + t, .06F, .18F, .95F, s < 0 ? cyan : gold);
        }
    }
    for (float z : {179.F, 237.F})
        y.solid(96, storage + 10.5F, z, 19, 1.1F, 1.8F, marine);
    for (float z = 181; z < 236; z += 6)
        y.art(96, storage, z, .23F, .04F, 3, ivory);
    p.finish();
}

// Each condenser bank carries a pair of open service galleries. Blades
// dominate the skyline, with room under them to flank the central hall.
void condensers(Port &p, float side) {
    auto &y = p.y;
    const float x = 96 + side * 31;
    for (float z : {352.F, 384.F}) {
        for (float s : banks) {
            y.solid(x + s * 9, plant, z, 2.5F, 9, 20, petrol);
            y.art(x + s * 9, plant + 1, z, 2.8F, .66F, 20.4F, orange);
            for (float dz = -8; dz <= 8; dz += 4) {
                y.art(x + s * 7.7F, plant + 1.9F, z + dz, .34F, 5.7F, 3.4F, ink);
                for (float dh : {2.65F, 4.1F, 5.55F})
                    y.art(x + s * 7.51F, plant + dh, z + dz, .13F, .26F, 2.9F, slate);
            }
        }
        y.solid(x, plant + 9, z, 26, 2.1F, 20, ivory);
        y.art(x, plant + 8.73F, z, 1.3F, .32F, 18, cyan);
        p.lamp(x, plant + 8.35F, z, cyan);
        // Extend every fin across its own top beam. The service gaps
        // between banks are deliberately wider than those between fins.
        for (float dz = -8; dz <= 8; dz += 4) {
            const float top = plant + 27 + dz * .44F;
            y.solid(x, plant + 11, z + dz, 24, top - plant - 11, 1, glass);
            y.art(x, top, z + dz, 24.5F, .58F, 1.28F, orange);
            for (float dx = -11; dx <= 11; dx += 4)
                y.art(x + dx, plant + 11, z + dz, .28F, top - plant - 11, 1.22F, slate);
            for (float h : {15.F, 20.F})
                y.art(x, plant + h, z + dz, 24, .16F, 1.18F, petrol);
        }
        p.finish();
    }
}

void cold_plant(Port &p) {
    auto &y = p.y;
    p.deck(96, plant, 368, 96, 60);
    p.drift(84, plant, 351);
    p.drift(105, plant, 351);
    for (float x : {56.F, 96.F, 136.F})
        for (float z : {344.F, 391.F})
            pier(y, x, plant - 5, z, 1120);
    p.finish();
    for (float s : banks)
        condensers(p, s);
    // Walk the line from the cutoff gear to the intake and oil drains.
    for (float side : banks) {
        const float pump = 96 + 6 * side;
        valve(p, pump, plant, 354.F, orange);
        for (float z : {344.F, 354.F, 364.F, 374.F, 384.F})
            drain(y, 96 + side * 2.75F, plant, z);
        for (float z = 341; z < 393; z += 6)
            y.art(96 + side * 1.95F, plant + .03F, z, .22F, .024F, 5.4F, gold);
        for (float z : {360.F, 368.F, 376.F}) {
            for (float dy : {6.4F, 8.8F, 10.3F})
                y.art(pump, plant + dy, z, 1.47F, .39F, 1.47F, marine);
            y.art(pump, plant + 1.77F, z - 3.17F, 2.96F, 2.8F, .14F, ink);
            for (int k = 0; k < 7; ++k)
                y.art(pump, plant + 1.95F + k * .35F, z - 3.28F, 2.67F, .13F, .16F, slate);
            y.art(pump - side * 2.25F, plant + .14F, z, .14F, .88F, 5.4F, marine);
            for (float dz : {-2.F, 0.F, 2.F})
                y.art(pump - side * 2.34F, plant + .27F, z + dz, .12F, .48F, 1.28F, gold);
        }
        p.finish();
    }
    // Four open doors, two compressor beds and a straight line through
    // the hall. The transverse pipe bridge is a grapple route to the fins.
    for (float s : banks) {
        const float x = 96 + s * 11;
        for (float t : banks) {
            const float z = 368 + t * 13;
            y.solid(x, plant, z, 4, 11.5F, 6, petrol);
            y.art(x, plant + 1, z, 4.24F, .68F, 6.24F, orange);
            y.solid(x, plant + 2, z - 5 * t, 3, 8, 5, ivory);
            y.art(x, plant + 5.6F, z - 5 * t, 3.28F, 2.8F, 5.15F, glass);
            y.solid(x, plant, z - 5 * t, 3, 2, 5, marine);
        }
        y.solid(96 + 6 * s, plant, 368, 4.5F, 1.36F, 23, ink);
        for (float z : {360.F, 368.F, 376.F}) {
            y.solid(96 + 6 * s, plant + 1.36F, z, 3.6F, 3.6F, 6.3F, blue);
            y.solid(96 + 6 * s, plant + 4.96F, z, 2, 1, 6, ivory);
            for (float dz = -2; dz <= 2; dz += 1)
                y.art(96 + 6 * s, plant + 1.82F, z + dz, 3.85F, 2.77F, .35F, marine);
            y.solid(96 + 6 * s, plant + 5.94F, z, 1.2F, 5.1F, 1.2F, orange);
            p.lamp(96 + 4.1F * s, plant + 4.7F, z, cyan);
        }
        y.solid(96 + 7 * s, plant + 11, 368, 14, 1.5F, 34, ivory);
        y.art(96 + 7 * s, plant + 10.8F, 368, 1.4F, .23F, 31, cream);
        y.solid(96 + 17 * s, plant + 9, 368, 8, 1.3F, 5, marine);
        y.solid(96 + 20 * s, plant + 9, 368, 3, 1.3F, 14, marine);
        y.solid(96 + 15 * s, plant + 10.3F, 368, 5, 1.5F, 2, orange);
        y.solid(96 + 7.4F * s, plant, 344, 1.42F, 2.3F, 12, s < 0 ? ivory : orange);
        y.solid(96 + 7.4F * s, plant, 350, 1.63F, 10.F, 1.64F, petrol);
    }
    for (float z : {352.F, 384.F}) {
        y.solid(96, plant + 9.1F, z, 27, 2, 2, petrol);
        y.art(96, plant + 9.F, z, 11, .19F, 2.1F, cyan);
        p.lamp(96, plant + 8.7F, z, cyan, .79F);
    }
    y.solid(96, plant + 12.5F, 368, 12, 3.1F, 23, glass);
    for (float z = 358; z <= 378; z += 4)
        y.art(96, plant + 12.5F, z, 12.6F, 3.4F, .48F, enamel);
    // The vent stack remains legible from the switchback below.
    y.solid(106, plant + 12.5F, 377, 6, 24, 6, petrol);
    for (float h : {16.F, 24.F, 32.F}) {
        y.art(106, plant + h, 377, 6.4F, 1.6F, 6.4F, ivory);
        y.art(106, plant + h + 1.6F, 377, 6.6F, .42F, 6.6F, orange);
    }
    y.solid(106, plant + 36.5F, 377, 7, 2, 7, ink);
    p.lamp(106, plant + 39.F, 377, orange, 1.35F, true);
    p.finish();
}
} // namespace summit

void ridge(Port &p) {
    summit::road(p);
    summit::dispatch(p);
    summit::grade(p, 98, summit::apron, 80, summit::storage - summit::apron, 72);
    summit::tank_farm(p);
    summit::grade(p, 238, summit::storage, 100, summit::plant - summit::storage, 93);
    summit::cold_plant(p);
}
