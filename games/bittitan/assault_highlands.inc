// The foreground and the skyline use the same broken, bedded rock profile.
// Only the distant massif and hand-sized shale chips are scenery.
{
    auto tint = [](Color c, float f) { return Color{c.r * f, c.g * f, c.b * f}; };
    auto noise = [](float v) {
        return .5F + .5F * std::sin(v * 12.81F + std::sin(v * 5.3F) * 4.2F);
    };
    auto crag = [&](float x, float z, float base, float w, float d, float height, float seed,
                    bool solid) {
        constexpr int count = 9;
        auto face = [&](Vec3 a0, Vec3 b0, Vec3 c0, Color paint) {
            if (solid)
                tri(a0, b0, c0, paint);
            else
                facet(y, a0, b0, c0, paint);
        };
        auto ring = [&](int i, float t, float scale) {
            float theta = (i % count) * 6.2831853F / count + seed;
            float r = scale * (.83F + .17F * noise(seed + float(i % count)));
            return Vec3{x + w * (r * .5F * std::cos(theta) + t * .07F),
                        base + height * t * (.92F + .08F * noise(seed - float(i % count))),
                        z + d * (r * .5F * std::sin(theta) - t * .04F)};
        };
        constexpr float layers[] = {0, .42F, .48F, .55F, .81F, .88F, 1};
        constexpr float widths[] = {1.12F, 1.04F, .96F, .95F, .89F, .77F, .64F};
        constexpr Color stone[] = {{.33F, .125F, .083F}, {.46F, .186F, .11F}, {.28F, .11F, .084F},
                                   {.41F, .162F, .097F}, {.55F, .25F, .145F}, {.44F, .196F, .121F}};
        for (int i = 0; i < count; i++) {
            for (int j = 0; j < 6; j++) {
                Vec3 a0 = ring(i, layers[j], widths[j]), b0 = ring(i + 1, layers[j], widths[j]),
                     c0 = ring(i + 1, layers[j + 1], widths[j + 1]),
                     d0 = ring(i, layers[j + 1], widths[j + 1]);
                auto col = tint(stone[j], (.68F + .37F * noise(i + seed)) * (solid ? 1.F : .69F));
                face(a0, d0, c0, col);
                face(a0, c0, b0, tint(col, .92F));
            }
            face({x, base + height, z}, ring(i + 1, 1, .64F), ring(i, 1, .64F), tint(clay, .87F));
        }
    };
    int seam = 0;
    for (auto &f : a::features())
        if (f.kind == "rock") {
            auto b = f.bounds();
            auto p = f.center();
            auto size = b.max - b.min;
            float depth = std::max(size.x, size.z);
            float base = a::surface(p.x, p.z);
            float rise = f.name == "Drop rim" ? 17.F : 5.F + depth * .28F;
            crag(p.x, p.z, base - depth * .42F, size.x, size.z, rise + depth * .42F, float(seam++),
                 true);
            // Interlocking columns break the ledge and create lower firing rests.
            for (int k = 0; k < 5; k++) {
                float angle = 1.2566F * k + seam;
                float x = p.x + .44F * size.x * std::cos(angle),
                      z = p.z + .44F * size.z * std::sin(angle);
                float t = noise(x + z);
                crag(x, z, a::surface(x, z) - 3, 3 + 5 * t, 4 + 5 * t, 4.2F + 4 * t, float(k),
                     true);
            }
        }
    // The volcanic formation continues beyond the playable strip. The door
    // is cut into the cliff, with the largest ribs placed outside the apron.
    for (float side : {-1.F, 1.F}) {
        for (int i = 0; i < 33; i++) {
            float z = -1241 + 41.F * i;
            float x = side < 0 ? -125 - 38 * noise(float(i)) : 347 + 27 * noise(float(i + 1));
            float h = a::surface(side < 0 ? -85.F : 305.F, z);
            crag(x, z, h - 102, 90 + 45 * noise(z), 97, 144 + 98 * noise(x), i * .27F, false);
            crag(x + side * 144, z - 45, h - 120, 235, 225, 264 + 117 * noise(z), z, false);
        }
        for (int i = 0; i < 10; i++) {
            float x = 112 + side * (39 + i * 19.F), z = 152 - 12 * noise(i + side);
            float w = i == 0 ? 22.F : 39.F;
            crag(x, z, 907, w, 33 + noise(x) * 18, 190 + noise(x) * 47, i * .29F, true);
            crag(x + side * 9, z - 12, 916, w * .77F, 25, 62 + 93 * noise(z), i * .52F, true);
        }
    }
    // Broken overhang above the lintel. The buttresses follow the strata
    // on each jamb, leaving the 32 m entrance and the roof exit clear.
    for (int i = -3; i <= 3; ++i) {
        float x = 112 + i * 11.F, v = noise(i * .83F);
        crag(x, 149 + v * 3, 979 - v * 10, 21 + v * 8, 22, 146 + 37 * v, v, true);
        crag(x - 5, 140 + v * 3, 990 + 12 * v, 16, 21, 114 + 20 * noise(x), x, true);
    }
    flush();
    // Each AA mount keeps its armoured footing even after the gun is lost.
    // The firing gallery spans the apron above the infantry approach.
    for (const auto &f : a::features()) {
        if (f.kind != "turret" || f.floor != 2)
            continue;
        const float x = f.p[0].x, z = f.p[0].z, base = a::surface(x, z) - 4;
        constexpr float top = 958.7F;
        y.solid(x, base, z, 4.5F, top - base, 4.5F, slate);
        y.solid(x, top - 1.8F, z, 9, 1.8F, 8, blue);
        for (float sign : {-1.F, 1.F}) {
            girder(y, {x + sign * 1.8F, top - 9, z}, {x + sign * 4.1F, top - 1.5F, z}, .61F, .68F,
                   carbon);
            y.art(x + sign * 3.8F, top - 1.5F, z, .75F, 1.1F, 8.2F, gold);
            y.art(x + sign * 2.F, top - 11, z - 2.3F, .31F, 8.6F, .36F, carbon);
        }
        for (int j = 0; j < 4; j++)
            y.art(x, top - 4 - 2.F * j, z, 4.9F, .35F, 4.9F, j ? carbon : gold);
    }

    // Wind-scoured pebble fans and rust-coloured chunks pick out the banks.
    for (int k = 1; k <= 2100; ++k) {
        float x = -79 + 360 * noise(k * 1.63F), z = -1231 + 1338 * noise(k * 3.92F);
        if (z > -460 && z < -302)
            continue;
        float r = .08F + noise(float(k)) * .34F, h = a::surface(x, z);
        Vec3 apex{x + r * .23F, h + r * .61F, z};
        for (int i = 0; i < 5; i++) {
            auto edge = [&](int q) {
                float theta = q * 1.25664F;
                return Vec3{x + r * std::cos(theta), h - r * .33F, z + r * .77F * std::sin(theta)};
            };
            facet(y, edge(i), apex, edge(i + 1), tint(basalt, .8F + .64F * noise(float(k + i))));
        }
    }

    // A field relay on the first crest. Braced mast, waveguides, twin
    // antennae and a low battery shelter visible from both flanks.
    auto relayMast = [&](float x, float z, float h) {
        float base = a::surface(x, z);
        y.solid(x, base - 2, z, 5, 4, 5, carbon);
        y.solid(x, base + 2, z, 1.7F, h, 1.7F, blue);
        for (int i = 0; i < 4; i++) {
            float ax = i % 2 ? 1.F : -1.F, az = i / 2 ? 1.F : -1.F;
            Vec3 toe{x + ax * 2.2F, base + 1, z + az * 2.2F},
                tip{x + ax * .9F, base + h, z + az * .9F};
            girder(y, toe, tip, .21F, .25F, light);
            for (int j = 0; j < 7; j++) {
                float t = j / 7.F;
                auto p0 = toe + (tip - toe) * t;
                auto p1 = toe + (tip - toe) * (t + 1 / 7.F);
                if (i % 2)
                    p1.x = x - (p1.x - x);
                else
                    p1.z = z - (p1.z - z);
                girder(y, p0, p1, .16F, .14F, j % 3 ? saffron : carbon);
            }
        }
        for (int i = 0; i < 4; i++) {
            y.art(x, base + h - 3 + i, z, 2.6F, .37F, 2.6F, i % 2 ? light : rust);
            y.art(x + (i - 1.5F) * 1.35F, base + h, z, .11F, 4.F + float(i % 3), .11F, light);
        }
        y.art(x, base + h, z, 5.2F, .33F, 4.1F, carbon);
        y.art(x, base + h + 1.7F, z, 2.3F, .44F, 2.3F, gold);
        for (float s : {-1.F, 1.F}) {
            girder(y, {x, base + h - 7, z}, {x + s * 4.4F, base + h - 5, z}, .62F, .62F, carbon);
            y.art(x + s * 4.4F, base + h - 7, z, 2.1F, 5, .88F, cream);
            y.art(x + s * 4.4F, base + h - 4, z, 2.2F, .71F, .92F, saffron);
        }
    };
    relayMast(28, -982, 31);
    relayMast(186, -287, 36);
    // A field power unit and heat exchangers on the sheltered side of
    // the beacon. Alternate low rests and tall breaks on the capture ring.
    for (auto loc : {a::Point{3, -984}, a::Point{25, -1000}, a::Point{38, -977}, a::Point{-7, -999},
                     a::Point{45, -1014}, a::Point{-29, -1085}}) {
        const float x = loc.x, z = loc.z, h = a::surface(x, z);
        const bool tall = x > 30 || x < 0;
        const float roof = h + (tall ? 3.8F : 1.5F);
        y.solid(x, h - 4, z, 5.1F, roof - h + 4, 3.9F, blue);
        y.art(x, roof, z, 5.4F, .19F, 4.25F, light);
        for (float sign : {-1.F, 1.F}) {
            for (int j = 0; j < 8; j++)
                y.art(x + .49F * (j - 3.5F), roof - 1.31F, z + sign * 1.96F, .27F, 1, .2F, carbon);
            y.art(x + sign * 2.36F, roof - 1.25F, z, .34F, 1.3F, 4.03F, saffron);
            if (tall) {
                y.art(x + sign * 1.21F, roof + .12F, z, 1.55F, .37F, 2.8F, slate);
                for (int k = 0; k < 7; k++)
                    y.art(x + sign * 1.21F, roof + .48F, z + (k - 3) * .34F, 1.34F, .15F, .14F,
                          carbon);
            }
        }
        if (tall) {
            y.art(x + 1.9F, roof, z + 1.43F, .23F, 4.8F, .23F, carbon);
            y.art(x + 1.9F, roof + 4.8F, z + 1.43F, .43F, .72F, .43F, gold);
        }
    }
    // Reinforced drop-zone bays. The doors face the two exits around the rim.
    for (float sign : {-1.F, 1.F}) {
        float x = -16 + sign * 17, z = -1184, h = a::surface(x, z);
        for (int i = 0; i < 3; i++) {
            float v = z + i * 5.F;
            y.solid(x, h - 6, v, 5.7F, 10.7F, 4.85F, blue);
            y.art(x, h + 4.7F, v, 5.9F, .33F, 5, cream);
            for (int j = 0; j < 6; ++j)
                y.art(x - sign * 2.89F, h + .7F, v - 1.9F + .76F * j, .16F, 3.4F, .22F, carbon);
            y.art(x - sign * 2.91F, h + 3.6F, v, .18F, .48F, 4.82F, gold);
        }
        for (int i = 0; i < 6; i++) {
            float dx = x - sign * 4.F + (i % 2) * 2.7F, dz = z + 17 + (i / 2) * 3.1F;
            y.solid(dx, a::surface(dx, dz) - 1, dz, 2.55F, 2.7F, 2.5F, i % 2 ? concrete : slate);
        }
        // One service conduit on each side of the ascent, broken for crossings.
        for (int j = 0; j < 41; j++) {
            auto stationPoint = [&](int k) {
                float z0 = -304 + 10.F * k, t = (z0 + 305) / 410;
                float x0 = 100 + 12 * t + 25 * std::sin(6.28F * t) + sign * 14;
                return Vec3{x0, a::surface(x0, z0), z0};
            };
            auto p = stationPoint(j), q = stationPoint(j + 1);
            if (j % 5 == 2)
                continue;
            girder(y, p + Vec3{0, .57F, 0}, q + Vec3{0, .57F, 0}, .32F, .39F, slate);
            y.solid(p.x, p.y - 1, p.z, 1, 2, 1, blue);
            y.art(p.x, p.y + .88F, p.z, 1.15F, .3F, 1.15F, gold);
            if (j % 5 == 0) {
                y.art(p.x, p.y + 1, p.z, .24F, 6, .24F, carbon);
                y.art(p.x, p.y + 6, p.z, .43F, .75F, .44F, light);
            }
        }
    }
    // Inset blast-door lintel with ribs, counterbalanced jaws and a row of
    // tall amber hazard stripes, readable over the intervening crests.
    for (float s : {-1.F, 1.F}) {
        for (int i = 0; i < 4; i++) {
            float x = 112 + s * (18 + 2.5F * i);
            y.solid(x, 939, 144, 2, 34 - 3.F * i, 6, blue);
            for (int j = 0; j < 8; j++)
                y.art(x, 941 + j * 3.F, 140.9F, 2.1F, .73F, .24F, j % 2 ? gold : carbon);
        }
        girder(y, {112 + s * 28, 960, 140}, {112 + s * 18, 978, 140}, 1.9F, 2.4F, light);
    }
    for (float h : {976.F, 989.F}) {
        y.solid(112, h, 141, 60, 1.6F, 5.5F, carbon);
        y.art(112, h + 1.6F, 138.5F, 60, .25F, .32F, gold);
        for (int i = -7; i <= 7; i++) {
            float x = 112 + 4.F * i;
            y.art(x, h + 1.6F, 138.5F, .27F, 1.7F, .29F, slate);
            if (i % 3 == 0)
                y.art(x, h - .4F, 139, 2.6F, .48F, .82F, light);
            girder(y, {x - 2, h + 1.7F, 141}, {x + 2, h + 10, 143}, .36F, .45F, blue);
        }
        y.art(112, h + 3.24F, 138.5F, 60, .19F, .26F, light);
    }
    for (int k = -9; k <= 9; k++)
        y.art(112 + 2.F * k, 961, 144, 1.45F, 10 + 5 * noise(float(k)), 4, k % 3 ? blue : carbon);
}
