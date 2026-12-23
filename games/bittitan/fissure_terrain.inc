// Cross sections through the glacial cut. Every reachable rock face goes into
// the very same section mesh on the dedicated host and on the local client.
namespace {
namespace fjord {

void andean_peak(Block &b, float x, float baseY, float z, float rx, float rz, float h,
                 unsigned seed) {
    const Vec3 peak{x + (rand01(seed) - .5F) * rx * .24F, baseY + h,
                    z + (rand01(seed + 5u) - .5F) * rz * .24F};
    constexpr int n = 12;
    std::array<Vec3, n> ring{}, mid{}, upper{};
    for (int i = 0; i < n; ++i) {
        const unsigned h1 = hash(seed + unsigned(i) * 41u);
        const unsigned h2 = hash(seed + unsigned(i) * 73u);
        const float a = float(i) * (tau / float(n)) + rand01(seed + 9u) * .30F;
        const float spur = (i & 1) ? 1.18F : .74F;
        const float s = spur * (.82F + .28F * rand01(h1));
        const float dy = (rand01(h2) - .5F) * .12F;
        ring[i] = {x + std::cos(a) * rx * s, baseY, z + std::sin(a) * rz * s};
        mid[i] = {x + std::cos(a) * rx * s * .60F, baseY + h * (.46F + dy),
                  z + std::sin(a) * rz * s * .60F};
        upper[i] = {x + std::cos(a) * rx * s * .25F, baseY + h * (.79F + dy * .7F),
                    z + std::sin(a) * rz * s * .25F};
    }
    for (int i = 0; i < n; ++i) {
        const int j = (i + 1) % n;
        const Vec3 midFace = (ring[i] + ring[j]) * .5F;
        const bool sunFace = (midFace.x - x) * .68F + (midFace.z - z) * .32F > -6.F;
        const Color rockLow = sunFace ? weatheredGranite : wetSlate;
        const Color rockMid = sunFace ? mix(foldedRock, snowShade, .45F) : darkBasalt;
        const Color snowMid = sunFace ? snowBright : snowShade;
        const Color snowTop = sunFace ? snowSun : snowBright;
        b.quad(ring[j], ring[i], mid[i], mid[j], rockLow, rockMid, true);
        b.quad(mid[j], mid[i], upper[i], upper[j], rockMid, snowMid, true);
        facet(b, upper[j], upper[i], peak, snowTop, true);
    }
}

// A strip of folded gneiss. Keep displacements smooth and bounded along the
// surface normal so adjacent cells never fold over or invert their normals.
template <class Profile>
void cliff(Block &b, int columns, int rows, unsigned seed, Profile sample) {
    std::vector<Vec3> last(columns + 1);
    for (int j = 0; j <= rows; ++j) {
        Vec3 left{}, below{};
        for (int i = 0; i <= columns; ++i) {
            const unsigned k = seed + unsigned(i * 379 + j * 1249);
            const float ridge = .55F * std::sin(i * .24F + j * .11F) +
                                .30F * std::cos(i * .13F - j * .27F) +
                                .18F * std::sin(i * .41F - j * .16F);
            const auto p = sample(float(i) / columns, float(j) / rows,
                                  ridge + .22F * (rand01(k) - .5F), rand01(k + 13));
            if (j && i) {
                auto face = [&](Vec3 a, Vec3 c, Vec3 d) {
                    const Vec3 normal = normalized(cross(c - a, d - a));
                    const float fold = .5F + .5F * std::sin(.42F * j - i * .16F);
                    const float light = .32F + .27F * fold + .21F * rand01(k + 2);
                    Color rock = mix(wetSlate, weatheredGranite, light);
                    const bool snow = p.y > 182.F + 16.F * ridge && normal.y > .26F;
                    if (snow)
                        rock = mix(snowShade, snowBright, normal.y);
                    else if (p.y < 104.F && p.y > 4 && p.x < -55.F && normal.y > .24F)
                        rock = mix(beechDark, lichenStone, .18F + .58F * fold);
                    else if (p.y < 5.F)
                        rock = mix(wetSlate, glacialSea, .18F);
                    const float grain =
                        snow ? (.93F + .08F * rand01(k + 1)) : (.85F + .18F * rand01(k + 1));
                    facet(b, a, c, d, tint(rock, grain), true);
                };
                face(below, last[i], p);
                face(below, p, left);
            }
            below = last[i];
            last[i] = left = p;
        }
    }
}

// Clumps rooted on the actual ledges. Keep the small distal canopy inexpensive.
void grove(Block &b, Vec3 root, float size, unsigned seed) {
    for (int i = 0; i < 5; ++i) {
        const auto k = seed + unsigned(i * 143);
        const auto p = root + ring_dir(i * 2.4F) * (size * .41F);
        const float h = size * (.55F + .64F * rand01(k));
        duct(b, p, lift(p, h * .73F), h * .052F, beechBark, true, 6, true);
        for (int tier = 0; tier < 4; ++tier) {
            const float w = h * (.47F - .067F * tier);
            b.box(p.x + tier * h * .045F, p.y + (.43F + .14F * tier) * h, p.z, w * 1.36F, h * .18F,
                  w, mix(beechDark, beechBright, tier * .15F + .21F * rand01(k + tier)));
        }
    }
}

// A broken curtain with a denser teal core, separated foamy edges and a fan of
// spray. The culvert through the rock is just seaward of the gallery windows.
void cascade(Block &b, Vec3 source, float width, unsigned seed) {
    if (!b.draw)
        return;
    for (int i = 0; i < 44; ++i) {
        const float f = float(i) / 43.F - .5F;
        const unsigned k = seed + i * 41;
        const float span = width * (.015F + .038F * rand01(k));
        auto point = [&](int j) {
            const float t = float(j) / 22.F;
            const float sway = std::sin(7 * t + i * .44F);
            return source + Vec3{width * f * (1 + .45F * t * t) + t * sway, -source.y * t * t,
                                 3.6F * t + .64F * sway + rand01(k + 9)};
        };
        for (int j = 0; j < 22; ++j) {
            const auto a = point(j), c = point(j + 1);
            const auto d = east * (span * (.72F + .035F * j));
            const auto col =
                mix(glacierDeep, waterFoam, .24F + .56F * rand01(k + j / 3) + .19F * j / 22);
            b.quad(c - d, c + d, a + d, a - d, col, tint(col, 1.08F));
            b.quad(a - d, a + d, c + d, c - d, col, col);
        }
        const auto spray = point(22);
        for (int j = 0; j < 5; ++j) {
            const auto p = spray + ring_dir(i * 2.4F) * (j * .14F * width);
            b.plane(p.x, .08F + .006F * i, p.z, .8F + rand01(k + j) * 2, .7F,
                    mix(glacialShallow, waterFoam, 1.F - j * .17F));
        }
    }
}

void build_headwall(Block &b) {
    auto smooth01 = [](float v) {
        v = std::clamp(v, 0.F, 1.F);
        return v * v * (3.F - 2.F * v);
    };
    // Smooth glacial headwall behind Falls Gallery & Crown. Keep Z displacement
    // bounded and Y strictly monotonic so no cliff triangles fold or invert.
    cliff(b, 164, 46, 3487, [smooth01](float u, float t, float ridge, float jitter) {
        const float x = 680.F * (u - .5F);
        const float y = -5.F + t * 224.F + .45F * (jitter - .5F);
        const float edge = smooth01((std::abs(x) - 64.F) / 36.F);
        const float lip = smooth01((y - 178.F) / 36.F);
        const float z = std::lerp(-85.F + ridge * 3.0F + lip * 24.F, -116.F + ridge * 3.2F, edge);
        return Vec3{x, y, z};
    });
    // The crest runs inland to meet the range. A snow shelf closes the back
    // of the gallery as well as the upper surface behind the dish.
    b.box(0, 211.F, -130.F, 210.F, 8.F, 64.F, snowShade, true);
    cliff(b, 146, 24, 2551, [](float u, float t, float ridge, float jitter) {
        const float x = 740.F * (u - .5F);
        const float z = -124.F - 180.F * t;
        const float crest = 42.F * std::sin(x * .025F) + 22.F * std::cos(x * .058F);
        const float y = 212.F + t * (164.F + crest) + (2.4F + 4.8F * t) * ridge + 1.2F * jitter;
        return Vec3{x, y, z};
    });
    for (int i = -9; i <= 9; ++i) {
        const unsigned k = hash(4102u + unsigned(i + 9) * 43u);
        const float x = i * 11.F;
        const float z = std::abs(x) > 69.F ? -100.F : -82.F;
        basalt_formation(b, {x, -5, z}, 8.F + rand01(k) * 6, 11, 58 + 100 * rand01(k + 1), k, true,
                         7, false, x < 0);
    }
    // A real back wall and deep rock-anchored buttresses tie the arched passage to the headwall.
    b.box(0, fallsY - 2, -75, 196, 12, 8, foldedRock, true);
    for (int i = -4; i <= 4; ++i) {
        float x = i * 14.F;
        b.box(x, fallsY - 16, -77, 4, 15, 24, concreteDark, true);
        b.bar({x, fallsY - 15, -71}, {x, fallsY - 1, -61}, 2.1F, concreteWet, true);
    }
    for (float side : sides) {
        b.box(side * 87, 213, -97, 22, 6, 12, foldedRock, true);
        for (int i = 0; i < 8; ++i) {
            const float x = side * (111.F + i * 17.F);
            const unsigned k = hash(731u + i * 91u);
            const float h = 220 + 76 * rand01(k);
            basalt_formation(b, {x, -5, -121}, 21, 18, h, k, true, 10, true, false);
            andean_peak(b, x, h - 37, -129, 22, 20, 44 + rand01(k + 17) * 63, k);
        }
    }
    // Twin spillways beside the Petrel, leaving the midship hoist cables clear.
    for (float side : sides) {
        float x = side * 62;
        b.box(x, 181, -62, 14, 8, 19, concreteDark, true);
        b.box(x, 182, -52, 11, 6, 2, wetSlate, true);
        for (int i = -2; i <= 2; ++i)
            b.box(x + i * 2, 182, -51, .32F, 6, .55F, gunmetal, true);
        cascade(b, {x, 186, -50.8F}, side < 0 ? 10.F : 6.F, side < 0 ? 832u : 1103u);
    }
    constexpr std::array<std::array<float, 6>, 19> peaks{{
        {-430, 120, -230, 110, 92, 168},
        {-320, 148, -265, 102, 86, 182},
        {-215, 162, -285, 96, 80, 174},
        {-112, 170, -305, 98, 82, 186},
        {8, 174, -325, 112, 92, 198},
        {124, 168, -298, 100, 82, 180},
        {228, 160, -278, 96, 80, 172},
        {332, 145, -255, 104, 86, 180},
        {440, 118, -225, 112, 92, 164},
        {-290, 190, -430, 154, 120, 242},
        {-95, 198, -465, 164, 128, 258},
        {115, 194, -450, 158, 122, 248},
        {310, 185, -420, 150, 118, 232},
        // Dramatic alpine range ridges framing the fjord flanks.
        {-475, 94, -90, 124, 104, 185},
        {480, 90, -82, 124, 104, 182},
        {-460, 72, 85, 118, 100, 162},
        {465, 68, 92, 118, 100, 158},
        {-390, 158, -370, 136, 110, 215},
        {395, 152, -365, 136, 110, 210},
    }};
    for (size_t i = 0; i < peaks.size(); ++i) {
        const auto &p = peaks[i];
        andean_peak(b, p[0], p[1], p[2], p[3], p[4], p[5], hash(7700u + unsigned(i) * 131u));
    }
}

void build_fjord_walls(Block &b, float side) {
    const bool west = side < 0;
    const unsigned seed = west ? 521u : 821u;
    // The abutment, apron and outboard berths are solids. Leave an open slot
    // seaward of the apron for the descent to the tidal terminal.
    b.box(side * 212, -5, 0, 176, 117, 88, foldedRock, true);
    b.box(side * 250, -5, 0, 90, 117, 136, darkBasalt, true);
    for (float sz : sides)
        railing(b, {side * 126.F, midY, sz * 43.4F}, {side * 204.F, midY, sz * 43.4F}, 16,
                safetyOrange);
    // A stepped retaining wall flanks the launch bays. A dark service
    // gallery halfway up the sea face carries the outfall pipes.
    for (int i = 0; i < 6; ++i) {
        const float x = side * (218.F + i * 13.F);
        const unsigned k = seed + i * 31;
        const float h = 128.F + 30.F * rand01(k);
        basalt_formation(b, {x, -6, 82}, 14, 16, h, k, true, 8, false, west);
        basalt_formation(b, {x, -6, -86}, 14, 17, h + 24.F, k + 16, true, 8, false, false);
        if (west)
            grove(b, {x, h - 6, 82}, 8, k + 34);
    }
    for (int j = 0; j < 5; ++j) {
        float y = 12 + j * 20.F;
        b.box(side * 123, y, 0, 3.4F, 3.6F, 82, concreteDark, true);
        for (int i = -6; i <= 6; ++i) {
            b.box(side * 121.26F, y + .4F, i * 6.F, .35F, 2.4F, 4.7F, navySteel, true);
            b.box(side * 121.F, y + 1, i * 6.F, .24F, 1.F, 3.7F, i % 3 ? glass : amberGlow);
        }
    }
    for (float z : {-34.F, 34.F}) {
        b.box(side * 121, 0, z, 8, 112, 9.6F, concreteWet, true);
        b.box(side * 116.9F, 5, z, 1, 98, 6.7F, navySteel, true);
        for (float f : sides)
            duct(b, {side * 115, 0, z + f * 1.63F}, {side * 115, 108, z + f * 1.63F}, 1.26F,
                 west ? rustOrange : glacierDeep, true, 10, true);
        for (int j = 0; j < 9; ++j)
            b.box(side * 115.5F, 5 + j * 12.F, z, 4.1F, 1.25F, 8, gunmetal, true);
    }
    b.box(side * 295, midY, 0, 4, 14, 60, gunmetal, true);
    for (int i = -4; i <= 4; ++i) {
        const auto k = seed + unsigned(i + 4) * 61;
        const float h = 48 + 62 * rand01(k);
        basalt_formation(b, {side * 126, -5, i * 9.F}, 13, 11, h, k, true, 6, false, west);
        if (west && i > 0)
            grove(b, {-123, h - 5, i * 9.F}, 7, k);
    }
    // Front edge of the rock cut. Vertical scoring and narrow terraces keep
    // the machinery legible against the natural face even from bridge height.
    for (float bank : sides) {
        for (int i = 0; i < 11; ++i) {
            const auto k = seed + unsigned(i * 127) + (bank > 0 ? 109 : 0);
            const float x = side * (126.F + i * 7.5F);
            const float h = 30 + 84 * rand01(k);
            basalt_formation(b, {x, -5, bank * 42}, 8, 8, h, k, true, 5, false, west);
            if (west && bank > 0 && h < 95)
                grove(b, {x, h - 5, 45}, 6, k);
        }
    }
    // The outer walls recede from the footpath, then close again beyond the
    // railway. Keep vertical spacing monotonic so cliff triangles never fold over.
    auto smooth01 = [](float v) {
        v = std::clamp(v, 0.F, 1.F);
        return v * v * (3.F - 2.F * v);
    };
    cliff(b, 110, 38, seed, [=](float u, float t, float ridge, float jitter) {
        const float z = (west ? 1.F - u : u) * 565.F - 155.F;
        const float front = smooth01((z - 55.F) / 95.F);
        const float turn = smooth01((z - 185.F) / 185.F);
        const float foot = 316.F - 146.F * front + turn * 116.F;
        const float height = 262.F - 96.F * front + 28.F * std::sin(z * .028F);
        return Vec3{side * (foot + 54.F * t * t + 3.4F * ridge),
                    -6.F + t * (height + 3.2F * ridge) + .45F * (jitter - .5F), z};
    });
    for (int i = -4; i <= 5; ++i) {
        unsigned k = seed + unsigned(i + 5) * 23u;
        basalt_formation(b, {side * 315, -5, i * 22.F}, 20, 25, 162 + 94 * rand01(k), k, true, 9,
                         true, false);
    }
    for (int i = 0; i < 17; ++i) {
        const unsigned k = hash(seed + unsigned(i * 47));
        const float z = 104 + i * 10.F;
        const float x = side * (156.F + std::max(0.F, z - 155) * .59F + rand01(k) * 11.F);
        const float h = 30.F + 108.F * rand01(k + 5);
        basalt_formation(b, {x, -6, z}, 20, 20, h, k, true, 7, false, west);
        const float shelf = 10.F + rand01(k + 24) * 38.F;
        const float edge = x - side * 18;
        basalt_formation(b, {edge, -5, z}, 11, 13, shelf, k + 3, true, 4, false, west);
        if (west) {
            grove(b, {edge, shelf - 5, z}, 9, k);
            grove(b, {x, h - 6, z}, 11, k + 15);
        }
    }
}

void build_fjord_seabed_and_horizon(Block &b) {
    b.plane(0.F, -2.6F, 210.F, 1160.F, 880.F, seabed, true);

    // Faceted glacial blue ice floes & brash ice drifting in the silty turquoise fjord channel.
    constexpr std::array<std::array<float, 4>, 18> shards{{
        {-74, 114, 4.2F, 1.5F},
        {-56, 132, 5.8F, 1.9F},
        {-92, 148, 3.9F, 1.3F},
        {-42, 165, 6.6F, 2.2F},
        {52, 126, 4.9F, 1.6F},
        {78, 144, 5.9F, 2.0F},
        {34, 184, 7.4F, 2.4F},
        {-18, 210, 8.6F, 2.6F},
        {18, 156, 3.6F, 1.2F},
        {-84, 96, 2.8F, 1.0F},
        {-66, 92, 2.3F, .85F},
        {92, 174, 4.6F, 1.6F},
        {-110, 190, 6.4F, 2.1F},
        {64, 218, 7.9F, 2.5F},
        {-12, 138, 3.4F, 1.1F},
        {24, 112, 2.9F, .95F},
        {-48, 102, 2.5F, .85F},
        {-34, 122, 3.1F, 1.0F},
    }};
    for (size_t i = 0; i < shards.size(); ++i) {
        const auto &sh = shards[i];
        place(b, {sh[0], -.15F, sh[1]}, float(i) * .73F, .04F, -.03F, [&] {
            b.box(0.F, .02F, 0.F, sh[2] * .88F, sh[3] * .52F, sh[2] * .72F, glacierIce, true);
            b.box(sh[2] * .14F, sh[3] * .44F, 0.F, sh[2] * .52F, sh[3] * .48F, sh[2] * .44F,
                  iceShard, true);
            b.box(-sh[2] * .16F, sh[3] * .38F, sh[2] * .12F, sh[2] * .38F, sh[3] * .36F,
                  sh[2] * .32F, snowBright, true);
        });
    }

    place(b, {28.F, .12F, 168.F}, -.18F, 0.F, 0.F, [&] {
        b.box(0.F, 0.F, 0.F, 4.4F, 1.45F, 11.2F, hullGraphite, true);
        b.box(0.F, .45F, -6.4F, 2.6F, 1.15F, 2.2F, hullGraphite, true);
        b.box(0.F, 1.15F, 0.F, 4.6F, .32F, 11.4F, safetyOrange, true);
        b.box(0.F, 1.45F, -.9F, 3.4F, 1.95F, 4.8F, hullIvory, true);
        b.box(0.F, 2.15F, 1.55F, 2.8F, .82F, .16F, amberGlow);
        b.box(0.F, 2.15F, -3.35F, 2.8F, .82F, .16F, warmWindow);
        b.box(0.F, 3.4F, -1.6F, .32F, 2.6F, .32F, safetyOrange, true);
        b.box(0.F, 5.1F, -1.6F, 2.1F, .22F, .22F, hullIvory, true);
        b.bulb({0.F, 6.1F, -1.6F}, amberGlow, .42F, 10.F);
        for (int k = 0; k < 8; ++k) {
            const float wz = 7.F + float(k) * 3.4F;
            const float spread = 1.6F + float(k) * .72F;
            b.plane(-spread, -.02F, wz, 1.2F, 3.6F, waterFoam);
            b.plane(spread, -.02F, wz, 1.2F, 3.6F, waterFoam);
        }
    });

    // Distant snow-mantled fjord arms stretching out toward the Beagle Channel (+Z).
    for (float s : sides) {
        for (int i = 0; i < 8; ++i) {
            const float rz = 265.F + float(i) * 95.F;
            const float rx = s * (255.F + float(i) * 34.F + std::sin(float(i) * .9F) * 28.F);
            const float h = 158.F + float((i * 37) % 68);
            andean_peak(b, rx, -4.F, rz, 92.F, 82.F, h,
                        hash(8200u + (s < 0 ? 0u : 100u) + unsigned(i) * 29u));
        }
    }
    for (int i = -3; i <= 3; ++i)
        andean_peak(b, float(i) * 188.F, -6.F, 1080.F, 152.F, 104.F, 148.F + float((i * i) * 14),
                    hash(8800u + unsigned(i + 5) * 43u));

    b.plane(0.F, -2.65F, 760.F, 1800.F, 820.F, seabed);
}

// Separate translucent glacial fjord water surface with animated wave shimmer.
void build_fjord_water(Block &b) {
    if (!b.draw)
        return;
    const auto start = b.draw->vertices.size();
    for (int ix = -9; ix <= 8; ++ix) {
        for (int iz = -2; iz <= 20; ++iz) {
            const float cx = (float(ix) + .5F) * 60.F;
            const float cz = (float(iz) + .5F) * 58.F + 40.F;
            const float nearShore = std::clamp(1.F - (cz - 20.F) / 360.F, 0.F, 1.F);
            auto col = mix(glacialSea, glacialShallow, nearShore * .68F);
            col.a = .82F;
            b.plane(cx, seaY, cz, 60.F, 58.F, col);
        }
    }
    for (int i = 0; i < 640; ++i) {
        const unsigned seed = hash(i * 37u);
        const float x = 246.F * rand01(seed) - 123.F;
        const float z = 315.F * rand01(seed + 1) - 49.F;
        const float length = .67F + 6.F * rand01(seed + 3);
        b.plane(x, .043F, z, length, .10F + .32F * rand01(seed + 6),
                mix(glacialSea, glacierIce, .13F + .44F * rand01(seed + 7)));
    }
    const auto current = birch::encode_liquid_face(up, {.14F, .26F, .48F});
    for (auto i = start; i < b.draw->vertices.size(); ++i)
        b.draw->vertices[i].normal = current;
}
} // namespace fjord
} // namespace
