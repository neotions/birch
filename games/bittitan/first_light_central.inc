// Central is built around an armillary showing the colony and its two moons.
// The meridian hangs from the roof truss; the whole pedestrian axis stays open.
constexpr Color midnight{.047F, .096F, .145F}, patina{.071F, .31F, .34F}, rust{.61F, .18F, .108F},
    opalWhite{.83F, .84F, .77F}, brassEdge{.94F, .61F, .29F}, floorBlue{.205F, .29F, .33F};

void armillary(Block &b) {
    constexpr Vec3 hub{0, 19.18F, 35.15F};
    const auto orbit = [&](Vec3 a, Vec3 c, float thickness, Color color) {
        auto last = hub + a;
        for (int i = 1; i <= 48; ++i) {
            const float theta = i * turn / 12;
            const auto next = hub + a * std::cos(theta) + c * std::sin(theta);
            b.bar(last, next, thickness, color);
            last = next;
        }
    };
    orbit({4.45F, 0, 0}, {0, 4.45F, 0}, .29F, bronze);
    orbit({4.12F, 0, 0}, {0, 4.12F, 0}, .084F, brassEdge);
    orbit({2.34F, -.88F, 2.36F}, {1.08F, 3.29F, 0}, .115F, brassEdge);
    orbit({4.87F, 1.48F, 0}, {-.4F, 1.26F, 4.77F}, .14F, copper);
    for (int i = 0; i < 36; ++i) {
        const float theta = i * turn / 9;
        const Vec3 n{std::cos(theta), std::sin(theta), 0};
        b.bar(hub + n * 4.15F, hub + n * (i % 3 ? 4.38F : 4.77F), i % 3 ? .069F : .148F, honey);
    }
    // Equal stepped slices form the curved relief. Separate the ice cap and
    // western escarpment in the cast copper so they read from inside the car.
    for (int j = -8; j <= 8; ++j)
        for (int i = -8; i <= 8; ++i) {
            const float d = 76.F - i * i - j * j;
            if (d <= 0)
                continue;
            const auto n = hash((j + 13) * 117 + i);
            const int z = int(std::sqrt(d));
            const bool rock = (j < 1 + i * .3F && j > -3 + i * .3F && i < 6) || (i < -3 && j > 2);
            const auto c = std::abs(j) == 8 ? ivory
                           : rock           ? lacquer
                                            : (n % 5 == 0 ? apricot : rust);
            b.box(.304F * i, hub.y + .304F * (j - .5F), hub.z, .305F, .306F, .304F * (2 * z + 1),
                  tint(c, .83F + .038F * (n % 8)));
        }
    for (float s : sides) {
        b.box(4.87F * s, hub.y + 1.48F * s - .34F, hub.z, .68F, .68F, .68F, ivory);
        b.box(s * 2.78F, 22.55F, hub.z, .18F, 7.7F, .18F, bronze);
        b.box(s * 2.78F, 22.35F, hub.z, .46F, .66F, .46F, brassEdge);
    }
    b.box(0, 23.38F, 35.15F, .58F, 6.9F, .58F, midnight);
    b.bulb({0, 16.14F, 37.54F}, tungsten, .29F, 8);
}

// Deep planters and long drip lines soften the edge of the terraces. Clip the
// hanging foliage above the commuter lanes and the path of the derailing car.
void winter_garden(Block &b, float x, float y, float z, int bays) {
    b.box(x, y, z, float(bays), .68F, 1.67F, midnight, true);
    b.box(x, y + .12F, z, bays + .08F, .085F, 1.73F, brassEdge);
    for (int k = 0; k < bays * 2; ++k) {
        const auto h = hash(k + unsigned((x + 170) * 37));
        const float p = x - bays * .5F + .25F + .5F * k;
        const auto c = mix(pine, fern, (h % 17) / 20.F);
        b.box(p, y + .66F, z, .62F, .39F + .07F * (h % 9), 1.45F, c);
        if (h % 3) {
            const float l = .17F * ((h >> 9) % 10);
            b.box(p, y + .4F - l, z + .9F, .29F, .55F + l, .21F, tint(c, .84F));
        }
        if (h % 5 == 0)
            b.box(p, y + 1.04F, z + .45F, .24F, .28F, .28F, apricot);
    }
}

void platform(Block &b) {
    b.box(3, 9.21F, 42, 66, .79F, 16, midnight, true);
    paving(b, {-30, 10, 42}, {36, 10, 42}, 16, floorBlue, 1.81F);
    b.plane(3, 10.035F, 49.4F, 66, .78F, basalt);
    for (int i = -29; i <= 35; ++i) {
        b.plane(float(i), 10.046F, 49.44F, .98F, .34F, bronze);
        for (int k = -2; k <= 2; ++k)
            b.plane(i + .184F * k, 10.058F, 49.44F, .109F, .28F, brassEdge);
    }
    // Inlaid brass meridian, mirroring the suspended orrery.
    for (float r : {2.85F, 3.06F, 4.12F}) {
        auto last = Vec3{r, 10.048F, 42};
        for (int i = 1; i <= 64; ++i) {
            const float a = i * turn / 16;
            const auto n = Vec3{std::cos(a), 0, std::sin(a)};
            const auto p = Vec3{0, 10.048F, 42} + n * r;
            ribbon(b, last, p, r < 3 ? .15F : .042F, brassEdge);
            if (r > 4 && i % 2 == 0)
                ribbon(b, p - n * .1F, p - n * (i % 8 ? .31F : .84F), .085F, brassEdge);
            last = p;
        }
    }
    for (float x : {-26.F, -10.F, 10.F, 30.F}) {
        b.box(x, 0, 42, 2.6F, 9.25F, 11.9F, iron, true);
        for (float s : sides)
            b.bar({x, 4.2F, 36.9F}, {x + 5.3F * s, 9.32F, 36.9F}, .94F, bronze, true);
    }
    b.box(-15.5F, 9.32F, 33, 5, .68F, 2, stone, true);
    for (const auto &[l, r] :
         {std::pair{-30.F, -18.F}, std::pair{-13.F, -4.5F}, std::pair{4.5F, 36.F}})
        baluster(b, {l, 10, 34.21F}, {r, 10, 34.21F});
    shelter(b, {-30, 10, 43}, -1, 5, 4);
    shelter(b, {36, 10, 43}, 1, 5, 4);
    for (float s : sides) {
        const auto x = s < 0 ? -30.F : 36.F;
        for (float z : {36.25F, 48.25F})
            b.box(x - s * .11F, 10, z, .37F, 1.13F, z > 43 ? 3.5F : 4.5F, bronze, true);
        platform_seats(b, {s * 10.F, 10, 36.2F}, 4, patina, 0);
        platform_seats(b, {s * 25.F, 10, 36.2F}, 3, patina, 0);
        winter_garden(b, s * 9.9F, 10, 35.05F, 5);
        winter_garden(b, s * 24.8F, 10, 35.05F, 6);
        const float treeX = s > 0 ? 16.4F : -27.5F;
        planter(b, treeX, 10, 36, 2.73F, 2.26F, 42);
        garden_tree(b, {treeX, 11.15F, 36}, 6.6F, s > 0 ? 6 : 12, false);
        for (float j : {5.48F, 5.64F, 18.68F})
            b.plane(s * j, 10.033F, 41.5F, .057F, 14.95F, brassEdge);
    }
}

void terminal(Block &b) {
    // Broad, faceted train shed. Deep side galleries leave a strip of sky
    // down the middle and an opening for the coach to fall out to the west.
    for (float s : sides) {
        for (int i = 0; i < 3; ++i) {
            const float x = s * (6.14F + 11.92F * i);
            for (float z : {34.22F, 57.9F}) {
                // The western gallery is cantilevered above the coach derailment.
                const bool suspended = s < 0 && z < 40 && i < 2;
                const float foot = suspended ? 18.F : z < 40 ? 10.F : 0.F;
                if (!suspended) {
                    b.box(x, foot, z, 1.49F, 19.54F - foot, 1.42F, midnight, true);
                    b.box(x, foot, z, 1.88F, 1.45F, 1.8F, patina, true);
                    for (float f : sides) {
                        b.box(x + f * .59F, foot + 1.4F, z, .14F, 18.4F - foot, 1.64F, bronze);
                        b.box(x, foot + 1.52F, z + f * .733F, .39F, 16.6F - foot, .093F, opalWhite);
                    }
                }
                b.box(x, 18.39F, z, 1.99F, 1.54F, 2, patina);
                const float d = z < 40 ? 1.F : -1.F;
                const Vec3 p{x, 19, z}, q{x, 26.38F, z + d * 7.14F}, tip{x, 27.41F, 46};
                b.bar(p, q, 1.62F, midnight, true);
                b.bar(q, tip, 1.62F, midnight, true);
                b.bar(p - up * .98F, q - up * .98F, .32F, brassEdge);
                b.bar(q - up * .98F, tip - up * .98F, .32F, brassEdge);
                if (i == 2)
                    continue;
                for (int k = 0; k < 7; ++k) {
                    const auto at = p + (q - p) * (k / 7.F);
                    b.box(at.x + s * 5.96F, at.y, at.z, 11.94F, .28F, 1.07F, k % 3 ? iron : patina);
                }
            }
        }
        for (float z : {34.22F, 57.9F}) {
            b.box(18.1F * s, 17.96F, z, 25.6F, 1.26F, 2.76F, midnight, true);
            b.box(18.1F * s, 17.68F, z, 25.64F, .28F, 2.79F, copper);
            if (z < 40) {
                winter_garden(b, s * 17.96F, 18.93F, z + 1.18F, 24);
                for (int j = 0; j < 8; ++j) {
                    const float x = s * (7.9F + j * 2.89F);
                    b.box(x, 17.26F, z + 1.2F, 2.65F, .22F, .66F, ivory);
                    b.bulb({x, 17.15F, z + 1.2F}, tungsten, .23F, 6);
                }
            }
        }
        // Piers widen into two pressure door jambs around the bridge.
        for (int j = 0; j < 4; ++j) {
            const float x = s * (5.12F + .43F * j);
            b.box(x, 10, 35.34F - j * .26F, .41F, 5.13F + j * .8F, .64F, j == 0 ? copper : patina,
                  true);
            b.box(x, 10.26F, 35.68F - j * .26F, .094F, 4.61F + j * .8F, .061F,
                  j == 0 ? ice : brassEdge);
        }
        b.box(6.14F * s, 14.94F, 34.22F, 1.39F, 3.53F, 1.32F, midnight, true);
        b.bar({s * 6.14F, 19, 34.22F}, {s * 3.36F, 26.48F, 35.15F}, .58F, bronze);
    }
    b.box(0, 26, 35.15F, 12.73F, 1.18F, 1.14F, midnight, true);
    b.box(0, 25.92F, 35.15F, 12.86F, .21F, 1.18F, copper);
    armillary(b);
    // Open approach. The moving train passes a set of hanging conservatories
    // with the rail line and the far half of the city visible between them.
    for (int i = 0; i < 4; ++i) {
        const float x = 46.F + i * 26;
        b.box(x, 0, 36, 3.2F, 22, 4.6F, midnight, true);
        b.bar({x, 12, 37}, {x - 6, 17.5F, 37}, 1.04F, bronze);
        b.bar({x, 12, 37}, {x + 6, 17.5F, 37}, 1.04F, bronze);
        b.box(x, 17.3F, 36, 20, 1.31F, 9.4F, opalWhite, true);
        winter_garden(b, x, 18.56F, 40.2F, 19);
        for (int j = -1; j <= 1; ++j)
            garden_tree(b, {x + j * 5.8F, 18.62F, 37}, 5.2F + j, 14 + i + j, i == 1);
        for (float s : sides)
            b.box(x + s * 1.13F, .74F, 38.4F, .29F, 16.55F, .24F, brassEdge);
    }
}
