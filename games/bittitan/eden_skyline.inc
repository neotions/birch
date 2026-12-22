// The outer basins are beyond the flight boundary. The first ring shares
// every sample with the collision tiles, including the four corner seams.
namespace outlands {
void basin_floor(Block &b, int sector) {
    constexpr float edge = eden::flightLimit;
    constexpr int spans = 35;
    constexpr std::array<Vec3, 4> outward{{-north, east, north, -east}};
    constexpr float distance[]{edge, 590, 635, 710, 805, 960, 1190, 1520, 2150};
    Vec3 out = outward[sector / 4], tangent = cross(out, up);
    const auto column = [&](int k) {
        std::array<Vec3, std::size(distance)> line{};
        auto rim = out * edge + tangent * ((sector % 4 * spans + k) * 8.F - edge);
        line[0] = raised(rim, sample(rim.x, rim.z));
        for (size_t j = 1; j < line.size(); ++j) {
            const float r = distance[j];
            Vec3 p = rim * (r / edge);
            // The plain falls away in long benches, then disappears in dust.
            const float folds = 7 * std::sin(p.x * .036F + p.z * .019F) +
                                12 * std::cos(p.z * .022F - p.x * .007F) +
                                4 * std::sin(p.x * .157F + p.z * .114F);
            const float shelf = std::clamp((-p.z / r - .35F) * 2, 0.F, 1.F);
            const float height = folds + 83 * shelf - 24 - .048F * (r - edge);
            line[j] = raised(p, std::lerp(line[0].y, height, std::min(1.F, (r - edge) / 217)));
        }
        return line;
    };
    auto a = column(0);
    for (int k = 1; k <= spans; ++k) {
        auto c = column(k);
        for (size_t j = 1; j < c.size(); ++j) {
            const auto p = a[j];
            float shade = .86F + .055F * std::sin(p.z * .049F - p.x * .011F) +
                          .046F * std::cos(p.x * .026F + p.z * .027F) +
                          .061F * noise(unsigned(k + 29 * j));
            Color dust = tint(sand, shade);
            facet(b, a[j - 1], c[j - 1], c[j], dust);
            facet(b, a[j - 1], c[j], a[j], tint(dust, .973F));
        }
        a = c;
    }
}

// The hard bands break into vertical fins above a softer talus slope.
// Keep fracture lines aligned across the seams of the beds.
struct Mesa {
    float x, z, top, rx, rz;
};
void scarp(Block &b, Mesa m, unsigned seed) {
    constexpr std::array<Vec3, 16> rim{{{1, 0, -.61F},
                                        {1, 0, -.16F},
                                        {.96F, 0, .27F},
                                        {.88F, 0, .81F},
                                        {.57F, 0, 1},
                                        {.24F, 0, .93F},
                                        {-.33F, 0, 1},
                                        {-.78F, 0, .9F},
                                        {-1, 0, .57F},
                                        {-.89F, 0, .21F},
                                        {-1, 0, -.24F},
                                        {-.94F, 0, -.69F},
                                        {-.55F, 0, -.94F},
                                        {-.1F, 0, -1},
                                        {.36F, 0, -.91F},
                                        {.79F, 0, -.97F}}};
    struct Bed {
        float y, r;
        Color clay;
    };
    constexpr Bed beds[]{{0, 1, {.47F, .20F, .17F}},       {.31F, .88F, {.68F, .29F, .19F}},
                         {.47F, .74F, {.79F, .37F, .22F}}, {.49F, .67F, {.94F, .52F, .28F}},
                         {.69F, .65F, {.54F, .22F, .18F}}, {.75F, .54F, {.78F, .39F, .24F}},
                         {.94F, .52F, {.63F, .27F, .20F}}, {.958F, .49F, {.87F, .43F, .25F}},
                         {1, .48F, {.72F, .34F, .22F}}};
    std::array<Vec3, rim.size()> ring{};
    for (size_t j = 0; j < std::size(beds); ++j) {
        auto last = ring;
        auto layer = beds[j];
        for (size_t k = 0; k < ring.size(); ++k) {
            auto p = rim[k];
            const unsigned id = seed + unsigned(k) * 43;
            const float fracture = .78F + .19F * noise(id) + .03F * noise(id + unsigned(j) * 15);
            const float r = layer.r * fracture;
            const float h = layer.y + (layer.y == 1 ? 0.F : (noise(id + 57) - .5F) * .041F);
            ring[k] = {m.x + p.x * m.rx * r, std::lerp(-132.F, m.top, h), m.z + p.z * m.rz * r};
        }
        if (!j)
            continue;
        for (size_t k = 0; k < ring.size(); ++k) {
            size_t n = (k + 1) % ring.size();
            auto color = tint(layer.clay, .74F + .38F * noise(seed + unsigned(k) * 19));
            facet(b, last[n], last[k], ring[k], tint(color, .94F));
            facet(b, last[n], ring[k], ring[n], color);
            if (j + 1 == std::size(beds))
                facet(b, {m.x, m.top, m.z}, ring[n], ring[k], tint(sand, .91F));
        }
    }
}

// In plan these are deliberately asymmetric. The northern escarpment
// forks behind the Iceworks, the southeast opens into a salt pan.
void ranges(Block &b, int sector) {
    struct Range {
        int sector;
        Mesa crest;
        int spurs;
    };
    constexpr Range landforms[]{
        {0, {-583, -983, 369, 352, 316}, 7},  {0, {-462, -732, 242, 184, 155}, 5},
        {1, {-247, -913, 431, 273, 337}, 9},  {1, {-137, -774, 295, 143, 166}, 5},
        {2, {42, -980, 337, 361, 356}, 7},    {2, {132, -736, 235, 145, 169}, 4},
        {3, {360, -874, 281, 268, 303}, 6},   {3, {610, -1041, 157, 301, 273}, 4},
        {4, {852, -570, 168, 284, 326}, 4},   {4, {730, -394, 113, 154, 126}, 3},
        {5, {1152, -190, 149, 352, 212}, 4},  {5, {909, -127, 93, 57, 98}, 2},
        {6, {996, 114, 76, 99, 71}, 2},       {6, {1028, 173, 111, 78, 83}, 1},
        {7, {1266, 554, 159, 374, 299}, 4},   {7, {872, 676, 62, 122, 99}, 2},
        {8, {545, 908, 89, 208, 147}, 4},     {8, {427, 1053, 106, 108, 153}, 2},
        {9, {138, 1135, 63, 223, 172}, 3},    {10, {-285, 1261, 167, 418, 316}, 5},
        {10, {-249, 799, 80, 61, 120}, 2},    {11, {-565, 893, 142, 219, 235}, 4},
        {12, {-783, 441, 167, 207, 255}, 6},  {13, {-972, 157, 272, 342, 242}, 6},
        {13, {-701, 92, 140, 131, 107}, 3},   {14, {-810, -170, 187, 213, 162}, 5},
        {15, {-945, -465, 325, 309, 277}, 7}, {15, {-764, -579, 264, 199, 198}, 5}};
    for (auto range : landforms) {
        if (range.sector != sector)
            continue;
        const auto m = range.crest;
        const auto seed = hash(unsigned(int(m.x) * 673 + int(m.z)));
        scarp(b, m, seed);
        // Place the outcrops along the inward face without crossing
        // the playable boundary, even at the widest toe of the slope.
        const bool alongX = std::abs(m.z) > std::abs(m.x);
        for (int k = 0; k < range.spurs; ++k) {
            unsigned id = seed + k * 123;
            const float u = ((k + .25F + noise(id) * .48F) / range.spurs - .5F) * 1.34F;
            const float v = .32F + noise(id + 1) * .28F;
            float rx = m.rx * (.12F + noise(id + 2) * .17F);
            float rz = m.rz * (.12F + noise(id + 3) * .17F);
            float x = m.x + m.rx * (alongX ? u : -std::copysign(v, m.x));
            float z = m.z + m.rz * (alongX ? -std::copysign(v, m.z) : u);
            if (alongX)
                z = std::copysign(std::max(std::abs(z), eden::flightLimit + rz + 2), m.z);
            else
                x = std::copysign(std::max(std::abs(x), eden::flightLimit + rx + 2), m.x);
            scarp(b, {x, z, m.top * (.53F + .45F * noise(id + 4)), rx, rz}, id + 55);
        }
    }
}

// Utility galleries follow the terrace fronts, with a supporting truss
// and piers that descend into the rock on both sides of each gap.
void aqueduct(Block &b, Vec3 a, Vec3 c) {
    const Vec3 side = normalized(cross(c - a, up));
    for (float s : {-1.F, 1.F}) {
        const auto v = side * (s * 3.6F);
        duct(b, a + v, c + v, 2.4F, porcelain);
        b.bar(raised(a + v, -8), raised(c + v, -8), 1.8F, navy);
    }
    for (int k = 0; k <= 12; ++k) {
        auto p = a + (c - a) * (k / 12.F);
        if (k % 3 == 0) {
            b.box(p.x, -65, p.z, 6, p.y + 62, 6, stone);
            b.box(p.x, p.y - 5, p.z, 13, 4, 13, amber);
        }
        if (k < 12)
            b.bar(raised(p, k % 2 ? -8.F : -2.F), raised(p + (c - a) / 12.F, k % 2 ? -2.F : -8.F),
                  2, iron);
    }
}
void habitat(Block &b, Vec3 p, float w, int floors, Color bandColor) {
    const float h = floors * 11.F;
    b.box(p.x, p.y, p.z, w, h, 22, milk);
    for (int i = 0; i < floors; ++i) {
        float y = p.y + i * 11.F;
        b.box(p.x, y + 3, p.z, w + .8F, 4.7F, 22.75F, bandColor);
        b.box(p.x, y + 8, p.z, w + 3, 1.48F, 25, porcelain);
        for (float s : {-1.F, 1.F})
            b.glow({p.x, y + 4.2F, p.z + s * 11.5F}, north * s, w * .77F, 2, amber,
                   Block::Kind::window);
    }
    b.box(p.x + w * .19F, p.y + h, p.z, w * .42F, 4, 14, stone);
    b.box(p.x - w * .32F, p.y, p.z + 12, 2.4F, h + 2, 2.5F, amber);
}
void terraces(Block &b, int sector) {
    // A stepped refinery against the great northern wall. Each cut pad
    // has full-depth foundations under its outer retaining apron.
    struct Pad {
        int sector;
        Vec3 p;
        float width;
    };
    constexpr Pad pads[]{{0, {-416, 186, -622}, 157},
                         {1, {-206, 248, -672}, 156},
                         {2, {6, 207, -621}, 171},
                         {3, {260, 157, -652}, 122}};
    for (size_t k = 0; k < std::size(pads); ++k) {
        auto [id, p, w] = pads[k];
        if (id != sector)
            continue;
        scarp(b, {p.x, p.z, p.y - 6, w * 1.36F, 57}, 193 + unsigned(k));
        b.box(p.x, 0, p.z, w - 6, p.y - 6, 38, oxide);
        b.box(p.x, p.y - 8, p.z, w, 8, 48, porcelain);
        b.box(p.x, p.y - 5, p.z + 24, w, 2.6F, 1, navy);
        for (float s : {-1.F, 1.F}) {
            b.box(p.x + s * w * .4F, p.y - 23, p.z + 22, 6, 24, 7, stone);
            b.box(p.x + s * w * .4F, p.y - 6, p.z + 24, 9, 7, 7, amber);
        }
        if (k)
            aqueduct(b, pads[k - 1].p + Vec3{pads[k - 1].width * .42F, 5, 17},
                     p + Vec3{-w * .42F, 5, 17});
        if (k == 1) {
            for (int i = -1; i <= 1; ++i) {
                auto u = p + east * (i * 41.F);
                float h = i == 0 ? 78.F : i < 0 ? 62.F : 47.F;
                b.drum(u, 16, h, milk, false, 16);
                b.drum(raised(u, .64F * h), 16.5F, 9, navy, false, 16);
                b.drum(raised(u, h), 16.2F, 2.7F, amber, false, 16);
                b.drum(raised(u, h + 2.7F), 11, 4, iron);
                b.bar(raised(u, h + 5), raised(u, h + 27), 1.7F, porcelain);
                b.bulb(raised(u, h + 27), vermilion, 2, 0, Block::Kind::beacon);
                duct(b, u + north * 16, raised(u + north * 16, h * .46F), 2.35F, stone);
            }
        } else {
            habitat(b, p - east * (w * .23F), w * .45F, k == 0 ? 5 : 2, navy);
            habitat(b, p + east * (w * .23F), w * .36F, k == 2 ? 6 : 3, glass);
            b.bar(p + north * 18, p + north * 18 + up * 34, 2.1F, amber);
        }
    }
}

void launch_site(Block &b) {
    // A launch cradle, supply train and service gantry, on the west rim.
    Vec3 pad{-648, 109, 151};
    scarp(b, {pad.x, pad.z, pad.y - 7, 84, 230}, 87);
    b.box(pad.x, -47, pad.z, 57, 151, 154, oxide);
    b.box(pad.x, pad.y - 6, pad.z, 72, 6, 168, stone);
    b.drum(pad, 11, 91, milk, false, 16);
    b.drum(raised(pad, 75), 11.2F, 7, navy, false, 16);
    b.drum(raised(pad, 91), 9, 12, porcelain);
    b.drum(raised(pad, 103), 5, 6, amber);
    for (float s : {-1.F, 1.F}) {
        const auto v = pad + north * (s * 14);
        b.drum(v, 5, 56, vermilion);
        b.drum(raised(v, 56), 4, 6, milk);
        const auto p = pad + north * (s * 27);
        for (float side : {-1.F, 1.F}) {
            auto u = p + east * (side * 7);
            b.bar(u, raised(u, 137), 3, iron);
            b.bulb(raised(u, 138), vermilion, 2, 0, Block::Kind::beacon);
        }
        for (int i = 0; i < 8; ++i) {
            auto u = raised(p, i * 17.F);
            auto v1 = east * (i % 2 ? 7.F : -7.F);
            b.bar(u + v1, raised(u - v1, 17), 2.2F, porcelain);
            b.bar(u - v1, u + v1, 3.4F, amber);
        }
        b.bar(raised(p, 86), raised(pad, 86), 5, stone);
        habitat(b, pad + north * (s * 59), 44, s > 0 ? 1 : 3, navy);
    }
    b.bar(raised(pad, 130) - north * 31, raised(pad, 130) + north * 31, 7, amber);
    aqueduct(b, pad + Vec3{29, 5, -54}, {-660, 131, -92});
    scarp(b, {-660, -92, 126, 97, 115}, 526);
    habitat(b, {-660, 126, -92}, 51, 4, iron);
}
} // namespace outlands

void horizon(Block &b, int i) {
    outlands::basin_floor(b, i);
    outlands::ranges(b, i);
    outlands::terraces(b, i);
    if (i == 13)
        outlands::launch_site(b);
}
