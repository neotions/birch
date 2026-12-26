// Fixed steelwork around the moving cages. The boarding sill belongs to
// the static deck. All parts beyond the sill are kept clear of the car.
namespace incline {
void stop(Port &p, float h) {
    auto &y = p.y;
    p.deck(168, h, -106, 32, 20);
    if (h == 560)
        p.deck(149, h, -116.5F, 6, 33);
    if (h == 1050)
        p.deck(162, h, -72, 16, 48);

    for (float x : olympus::shafts) {
        y.art(x, h, -112, 10, .03F, 8, petrol);
        for (float s : {-1.F, 1.F}) {
            y.art(x + 5 * s, h, -112, .22F, .07F, 8, cyan);
            for (float z = -108.8F; z > -115.9F; z -= 1.24F)
                y.art(x + 5.53F * s, h, z, .56F, .055F, .46F, ivory);
            p.lamp(x + s * 5, h + .5F, -115, cyan, .64F);
            y.art(x + 6.6F * s, h, -103, .21F, .03F, 8, cream);
        }
        for (float z : {-109.F, -112.F, -115.F}) {
            for (int k = -3; k <= 3; ++k)
                y.art(x + k * .6F, h + .03F, z + .3F * std::abs(k), .64F, .04F, .51F, cyan);
        }
        y.art(x, h, -106.8F, 10, .04F, .14F, cream);
        for (float dx = -4.5F; dx < 5; dx += 1.5F)
            y.art(x + dx, h, -106.2F, .65F, .05F, .3F, cream);
    }
    p.finish();

    // Recessed gate guides, hydraulic cylinders and a lintel with a light
    // over each entrance. The control boxes face the queue.
    for (float x : {152.F, 168.F, 184.F}) {
        y.solid(x, h - 5, -114.22F, 1.82F, 14, 1.92F, petrol);
        y.solid(x, h, -113.42F, 2.55F, 1.6F, 2.5F, marine);
        y.art(x, h + 1.6F, -113.42F, 2.65F, .28F, 2.6F, orange);
        y.art(x, h + 2, -113.24F, 1.18F, 5.9F, .22F, ink);
        for (float s : {-1.F, 1.F}) {
            y.art(x + s * .86F, h + 1.88F, -113.12F, .28F, 6.37F, .44F, cream);
            y.art(x + s * .86F, h + 2.24F, -113.12F, .38F, 1.22F, .54F, orange);
            girder(y, {x, h + 6.14F, -114}, {x, h + 8.73F, -111.18F}, .52F, .56F, marine);
        }
        y.art(x, h + 1.17F, -112.13F, 1.7F, .25F, .18F, ivory);
        y.art(x, h + .4F, -112.12F, 1.45F, .56F, .17F, glass);
        for (float dx : {-.46F, 0.F, .46F})
            y.art(x + dx, h + .53F, -112, .22F, .23F, .16F, dx == 0 ? orange : mint);
        for (int k = 0; k < 6; ++k)
            y.art(x, h + 4.2F + k * .44F, -113, .86F, .13F, .33F, slate);
    }
    y.solid(168, h + 8.25F, -112.75F, 35, 1.54F, 5.88F, petrol);
    y.art(168, h + 8.26F, -109.76F, 35.15F, .37F, .22F, orange);
    y.art(168, h + 9.65F, -109.78F, 35.28F, .46F, .47F, ivory);
    for (float x : olympus::shafts) {
        y.art(x, h + 8.72F, -109.76F, 11, .68F, .32F, ink);
        y.art(x, h + 8.9F, -109.58F, 8, .28F, .13F, cream);
        for (float dx : {-4.F, 0.F, 4.F}) {
            y.art(x + dx, h + 8, -111, 3, .28F, .8F, ink);
            y.art(x + dx, h + 7.87F, -111, 2.5F, .15F, .53F, ivory);
            p.lamp(x + dx, h + 7.78F, -111, ivory, .5F);
        }
    }
    // The outer parapet follows the short side of the waiting area.
    y.solid(183.5F, h, -104, 1, 1.32F, 15, petrol);
    y.art(183.5F, h + 1.32F, -104, 1.12F, .17F, 15, orange);
    for (float z = -110; z < -96; z += 3)
        y.art(183.44F, h, z, 1.25F, 1.5F, .4F, ivory);
    y.solid(177, h, -96.45F, 13.8F, 1.34F, .85F, marine);
    y.art(177, h + 1.34F, -96.45F, 13.8F, .16F, .94F, gold);
    if (h != 1050) {
        y.solid(161, h, -96.45F, 17.85F, 1.34F, .85F, marine);
        y.art(161, h + 1.34F, -96.45F, 17.85F, .16F, .94F, gold);
    }
    p.finish();
}

void bridge(Port &p) {
    auto &y = p.y;
    for (float s : {-1.F, 1.F}) {
        const float x = 162 + 7.62F * s;
        y.solid(x, 1050, -72, .64F, 1.3F, 47.6F, petrol);
        y.art(x, 1051.3F, -72, .73F, .16F, 47.85F, orange);
        y.art(x - s * .41F, 1050.71F, -72, .26F, .29F, 47.8F, cream);
        y.art(x - s * 2, 1050, -72, .16F, .04F, 47.9F, ivory);
        for (float z = -92; z < -48; z += 8) {
            y.solid(x, 1042, z, 1.2F, 9.65F, 1.6F, marine);
            y.art(x, 1051.65F, z, 1.21F, .19F, 1.61F, cream);
            y.art(x - s * .61F, 1050.52F, z, .21F, .38F, .7F, cyan);
            p.lamp(x - s * .79F, 1050.71F, z, cyan, .46F);
            y.art(x - s * 1.45F, 1050, z, .85F, .06F, .22F, gold);
            girder(y, {x, 1043, z}, {x, 1036, z + 4}, 1.05F, 1, marine);
            girder(y, {x, 1043, z}, {x, 1036, z - 4}, 1.05F, 1, marine);
        }
        y.solid(x, 1035, -72, 1.8F, 1.54F, 50, orange);
    }
    // A pair of blast screens leave alternate sightlines to the lift.
    for (float s : {-1.F, 1.F}) {
        const float x = 162 + 5.5F * s, z = -72 + 10 * s;
        y.solid(x, 1050, z, 3.7F, 2.55F, 6, marine);
        for (float dz : {-2.36F, 2.36F})
            y.art(x, 1050, z + dz, 3.95F, 2.55F, .51F, petrol);
        y.art(x, 1052.55F, z, 4, .31F, 6.12F, ivory);
        for (int k = 0; k < 6; ++k)
            y.art(x - 1.86F * s, 1050.27F + k * .34F, z, .16F, .16F, 3.6F, k == 4 ? orange : slate);
    }
    p.finish();
}

void frame(Port &p) {
    auto &y = p.y;
    // The rear rails reach all the way to the caissons. Dense brackets go
    // only along the working length of the tower.
    for (float x : {152.F, 168.F, 184.F}) {
        y.solid(x, 90, -134, 2, 980, 3, marine);
        y.art(x, 527, -132.46F, .69F, 542, .33F, cream);
        for (float h = 536; h < 1066; h += 24) {
            y.art(x, h, -134, 2.5F, 3, 3.4F, orange);
            y.art(x, h + 3, -134, 2.6F, .44F, 3.41F, ink);
            y.art(x, h + 5, -132.24F, .42F, 3, .21F, ivory);
        }
    }
    for (int i = 0; i < 30; ++i) {
        const float h = 344.F + 24.F * i;
        const float dx = i % 2 ? 16.F : -16.F;
        girder(y, {168 - dx, h, -134}, {168 + dx, h + 24, -134}, 1.4F, 1.4F, slate);
        if (i % 2 == 1)
            y.solid(168, h, -134, 32, 1.47F, 2, petrol);
    }
    p.finish(false);
    for (float s : {-1.F, 1.F}) {
        const float x = 168 + 17.2F * s;
        y.solid(x, 530, -114, 1.35F, 540, 1.76F, marine);
        for (int i = 0; i < 22; ++i) {
            const float h = 536.F + i * 24.F;
            const float z = i % 2 ? -114.F : -134.F;
            girder(y, {x, h, z}, {x, h + 24, -248 - z}, 1.04F, 1.16F, petrol);
            y.solid(x, h, -124, 1.58F, 1.24F, 22, marine);
            y.art(x, h, -114, 1.83F, 2.4F, 2.06F, orange);
            if (i % 4 == 1)
                p.lamp(x + s, h + 1, -114, orange, .89F, true);
        }
        // Tie the stops into the truss beneath the moving sill.
        for (float h : {560.F, 804.F, 1050.F}) {
            y.solid(x, h - 6, -105, 2.72F, 3, 23, petrol);
            girder(y, {x, h - 21, -114}, {x, h - 5, -97}, 1.3F, 1.48F, cream);
        }
    }
    p.finish(false);

    y.solid(168, 1068.7F, -124, 38, 2.3F, 24, marine);
    y.art(168, 1069.1F, -124, 38.4F, .69F, 24.4F, orange);
    for (float x : olympus::shafts) {
        y.solid(x, 1071, -124, 10, 3.55F, 22, petrol);
        y.art(x, 1074.55F, -124, 10.39F, .48F, 22.3F, ivory);
        for (float z : {-131.F, -117.5F}) {
            for (float s : {-1.F, 1.F}) {
                const float dx = x + 6.22F * s;
                y.solid(dx, 1071, z, 2, 5.7F, 3.5F, orange);
                y.solid(dx, 1072.16F, z, 2, 3.5F, 5.7F, orange);
                y.art(dx + s, 1072.51F, z, .34F, 2.82F, 2.82F, ink);
                y.art(dx + 1.24F * s, 1073.16F, z, .35F, 1.56F, 1.56F, ivory);
            }
            y.solid(x, 1073, z, 15, 1.6F, 1.6F, slate);
        }
        y.solid(x, 1075, -124, 5, 2, 7, marine);
        for (int i = -2; i <= 2; ++i)
            y.art(x, 1077, -124 + i * 1.17F, 4.73F, .41F, .54F, cream);
        p.lamp(x, 1077.8F, -124, orange, .94F, true);
    }
    p.finish();
}
} // namespace incline

void hoists(Port &p) {
    for (int i = 0; i < olympus::floors; ++i)
        incline::stop(p, olympus::levels[i]);
    incline::bridge(p);
    incline::frame(p);
}
