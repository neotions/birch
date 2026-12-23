// A high ice shelf drains past the biosphere into the southern solar basin.
// Leave surveyed strips along the truck routes. The two washes cut under the spans.
float sample(float x, float z) {
    const float u = std::abs(x), v = std::abs(z), base = eden::grade(x, z);
    float fade =
        std::clamp(std::min({std::abs(x - eden::flank_x(x < 0 ? -1.F : 1.F, z)) - 32,
                             std::abs(v - 288) - 44, std::max(u - 264, std::abs(z - 344) - 40),
                             v - 28, std::max(u - 64, v - 272), std::hypot(u, v) - 104}) /
                       28,
                   0.F, 1.F);
    float relief = std::sin(x * .039F + z * .027F) * 6 + std::sin(.058F * z - .018F * x) * 5 +
                   3 * std::cos(.079F * x) + noise(unsigned(int(z) * 143 + int(x))) * 2;
    if (z < 0)
        relief += std::max(0.F, 1 - std::hypot((x + 185) * .008F, (z + 165) * .010F)) * 55;
    float rim = std::clamp((std::max(u, v) - 384) / 136, 0.F, 1.F);
    const float ridge = std::clamp(std::max((-z - 310) / 140, (-x - 350) / 190), 0.F, 1.F);
    relief += rim * (-27 + ridge * 108 + (13 + 19 * ridge) * std::sin(.02F * (x + z)) +
                     (7 + 15 * ridge) * std::cos(.046F * (x - z)));
    float height = base + relief * fade;
    const float channel =
        std::clamp((64 - std::abs(u - 184 + std::sin(z * .043F) * 13)) / 34, 0.F, 1.F);
    const float mouth = std::clamp((140 - v) / 70, 0.F, 1.F);
    // Blend back to the full width of the deck at both abutments.
    if (u > 120 && u < 248)
        height -= channel * mouth * std::min({1.F, (u - 120) / 16, (248 - u) / 16}) *
                  (48 + 7 * std::cos(.07F * x + z * .08F) + noise(unsigned(int(x - z))) * 5);
    // Level each landing, with a longer apron at the foot of hillside stairs.
    for (auto site : eden::buildings) {
        const float rise = eden::stair_rise(site.use);
        const float margin = std::max(std::abs(site.x - x) - site.w / 2 - 9,
                                      std::abs(z - site.z - rise) - site.d / 2 - 10 - rise);
        if (margin < 16)
            height = std::lerp(height, site.base - rise, std::clamp(1 - margin / 16, 0.F, 1.F));
    }
    if (x >= 96 && x <= 144 && v <= 72 && (z >= 16 || x <= 120))
        height = 0;
    if (x >= 224 && x < 248 && z >= 8 && z <= 24)
        height = std::min(28.F, height);
    if (x >= 192 && x < 248 && z > 24 && z <= 112)
        height = std::min(27.F, height);
    if (x >= 248 && x <= 368 && v <= 96)
        height = 28;
    if (x <= -248 && x >= -368 && v <= 96)
        height = 28;
    if (x < 0 && x >= -144 && z > 24 && z <= 144) {
        float margin = std::max(std::abs(x + 99) - 31, std::abs(z - 86) - 28);
        height = std::lerp(height, 0.F, std::clamp(1 - margin / 14, 0.F, 1.F));
    }
    return height;
}
float ground(float x, float z) {
    // The shuttle berth and both transfer slabs span the eastern wash.
    if ((x >= 230 && x <= 260 && z >= 14 && z <= 70) ||
        (x >= 246 && x <= 262 && z >= 62.5F && z <= 93.5F) || std::hypot(x - 226, z - 68) < 33.9F)
        return 28;
    if (std::abs(z - eden::bridge_z(x)) < 14 && std::abs(x) >= 120 && std::abs(x) <= 248)
        return eden::grade(x, z);
    const float a = 8 * std::floor(x / 8), c = 8 * std::floor(z / 8), u = (x - a) / 8,
                v = (z - c) / 8;
    // Same diagonal as the collision tiles.
    return sample(a, c) * (1 - std::max(u, v)) + sample(a + 8, c + 8) * std::min(u, v) +
           sample(a + 8, c) * std::max(u - v, 0.F) + sample(a, c + 8) * std::max(v - u, 0.F);
}
// Broken sandstone columns. Every stratum keeps the previous ring's edge,
// so even the narrow shelves on the climbing routes have a real tread.
void butte(Block &b, Vec3 foot, float width, float depth, float h, unsigned seed, bool solid,
           int levels = 3) {
    constexpr int n = 9;
    std::array<Vec3, n> ring{};
    for (int j = 0; j <= levels * 2; ++j) {
        const float t = j % 2 ? (j / 2 + .84F) / levels : (j / 2) / float(levels);
        const float r = (1 - .46F * t) * (j % 2 || j == levels * 2 ? .92F : 1.F);
        const float lean = (noise(seed) - .5F) * .28F * t;
        auto old = ring;
        for (int i = 0; i < n; ++i) {
            const auto q = spoke((i + noise(seed + i) * .41F) * circle / n);
            float k = r * (.79F + .37F * noise(seed + i * 41) + .12F * noise(seed + i + 181 * j));
            ring[i] =
                foot + Vec3{width * (k * q.x + lean),
                            h * (t + (j == 0 || j == levels * 2
                                          ? 0.F
                                          : (noise(seed + 7 * i + 21 * j) - .5F) * .13F / levels)),
                            depth * k * q.z};
        }
        if (!j)
            continue;
        for (int i = 0; i < n; ++i) {
            int next = (i + 1) % n;
            Color clay = mix(Color{.43F, .18F, .145F}, Color{.84F, .39F, .235F},
                             .15F + .5F * t + .31F * noise(seed + 13 * j));
            if (j % 2 == 0)
                clay = tint(clay, 1.16F);
            clay = tint(clay, .78F + .3F * noise(seed + i + j * 13));
            facet(b, old[next], old[i], ring[i], clay, solid);
            facet(b, old[next], ring[i], ring[next], tint(clay, 1.045F), solid);
            if (j == levels * 2)
                facet(b, raised(foot, h), ring[next], ring[i],
                      tint(sand, .88F + .08F * noise(seed)), solid);
        }
    }
}
void terrain(Block &b, int i, int j) {
    for (int ix = i * 14; ix < (i + 1) * 14; ++ix)
        for (int iz = j * 14; iz < (j + 1) * 14; ++iz) {
            float x = ix * 8.F, z = iz * 8.F;
            if (x >= 32 && x < 48 && ((z >= 184 && z < 248) || (z >= -248 && z < -184)))
                continue;
            const Vec3 a{x, sample(x, z), z}, c{x, sample(x, z + 8), z + 8},
                d{x + 8, sample(x + 8, z + 8), z + 8}, e{x + 8, sample(x + 8, z), z};
            const unsigned seed = hash(unsigned(ix * 379 + iz * 71));
            float variation = std::sin(x * .073F + .052F * z) + std::cos(z * .033F - x * .021F);
            float exposure = std::clamp((a.y - eden::grade(x, z) + 42) / 42, .03F, 1.F);
            Color soil = mix(Color{.39F, .16F, .15F}, Color{.83F, .404F, .243F}, exposure);
            soil = tint(soil, .94F + .044F * variation + .078F * noise(seed));
            facet(b, a, c, d, soil, true);
            facet(b, a, d, e, tint(soil, 1.012F + .03F * noise(seed + 1)), true);
            if (!b.draw || seed % 13 || std::abs(x) < 60 || std::abs(z) < 29 ||
                std::abs(x - eden::flank_x(x < 0 ? -1.F : 1.F, z)) < 22 ||
                std::abs(std::abs(z) - 288) < 44 ||
                (std::abs(x) > 244 && std::abs(x) < 368 && std::abs(z) < 104) ||
                (x > 180 && x < 260 && z > 8 && z < 120))
                continue;
            if (std::hypot(x, z) < 134 || (x < 0 && x > -174 && z < 154 && z > -235))
                continue;
            bool clear = true;
            for (auto site : eden::buildings)
                if (std::abs(x - site.x) < site.w / 2 + 16 &&
                    std::abs(z - site.z) < site.d / 2 + 16)
                    clear = false;
            if (!clear)
                continue;
            for (int k = 0; k < 3; ++k) {
                const float u = x + noise(seed + 3 * k) * 5, v = z + noise(seed + 3 * k + 1) * 5,
                            r = (.22F + noise(seed + 3 * k + 2) * .68F) / (1 + .4F * k);
                Vec3 p{u, ground(u, v) - r * .4F, v};
                for (int l = 0; l < 5; ++l)
                    facet(b, p + spoke((l + 1) * circle / 5) * r, p + spoke(l * circle / 5) * r,
                          p + Vec3{.38F * r, 1.06F * r, 0}, k == 0 ? oxide : rust);
            }
        }
}
// The maintenance line follows the same grade as the surface rather than
// disappearing into the hillside. The last 64 m at each end are daylight cuts.
void underpass(Block &b) {
    const auto depth = [](float z) { return std::min(12.F, (248 - std::abs(z)) * .1875F); };
    for (int i = -31; i < 31; ++i) {
        const float z = i * 8.F, t = z + 8, y = eden::grade(40, z), h = eden::grade(40, t);
        Vec3 a{32, y - depth(z), z}, c{32, h - depth(t), t};
        auto w = east * 16;
        b.quad(a, c, c + w, a + w, stone, stone, true);
        bool covered = std::abs(z + 4) < 184;
        if (covered) {
            Vec3 u{32, y - 1, z}, v{32, h - 1, t};
            b.quad(u, u + w, v + w, v, iron, iron, true);
            b.box(40, y - 2, z, 16, 1, .64F, navy, true);
            b.box(40, y - 2.14F, z, 5, .15F, .7F, ice);
            b.bulb({40, y - 2.3F, z}, ice, .55F, 13);
        }
        for (float s : {-1.F, 1.F}) {
            float x = 40 + s * 8;
            // A continuous retaining wall follows the slope all the way to
            // the ramp lip. Flat-topped panels protrude through the street.
            const Vec3 near{x, y, z}, far{x, h, t};
            const auto side = east * .21F;
            for (float face : {-1.F, 1.F}) {
                Vec3 u = near + side * face, v = far + side * face;
                if (face > 0)
                    std::swap(u, v);
                b.quad(raised(u, -12.5F), raised(v, -12.5F), v, u, iron, stone, true);
            }
            b.quad(near - side, far - side, far + side, near + side, stone, stone, true);
            b.bar(raised(a + east * (8 + 3 * s), .025F), raised(c + east * (8 + 3 * s), .025F), .1F,
                  amber);
            if (!covered) {
                railing(b, {x, y, z}, {x, h, t}, 2);
                continue;
            }
            for (float k : {4.F, 6.F, 7.F})
                duct(b, {x - s * .74F, y - k, z}, {x - s * .74F, h - k, t}, .38F,
                     k == 6 ? amber : porcelain);
            b.box(x - s * .68F, y - 12, z, .9F, 10, 1, navy, true);
            b.box(x - s * 1.15F, y - 6, z, .38F, 3, .74F, mint);
            if (i % 3 == 0 && s == (i % 2 ? -1 : 1)) {
                b.box(x - s * 3, y - 13, z, 5, 5, 3, navy, true);
                for (int k = 0; k < 5; ++k)
                    b.box(x - s * 5.55F, y - 11 + k * .65F, z, .17F, .28F, 2.7F,
                          k == 4 ? amber : stone);
            }
        }
        if (std::abs(z) == 176) {
            b.box(40, y - 8, z, 16, 7, .95F, navy, true);
            b.box(40, y - 8, z, 16, .28F, 1.04F, amber);
            b.box(40, y - 7.6F, z, 4, .24F, 1.1F, ice);
        }
    }
}

void highlands(Block &b) {
    // The steepest escarpment lies behind the stepped pilot housing. The
    // eastern shore breaks into isolated stacks above the opposite ravine.
    struct Stack {
        float x, z, w, d, top;
    };
    constexpr Stack stacks[] = {
        {-179, -125, 42, 29, 64},   {-211, -159, 44, 64, 89},  {-186, -163, 29, 20, 77},
        {-107, -196, 20, 41, 61},   {-187, -213, 23, 39, 97},  {-237, -197, 29, 55, 76},
        {-55, -201, 28, 35, 63},    {-22, -229, 13, 20, 49},   {-151, -100, 18, 22, 33},
        {140, -201, 45, 36, 67},    {192, -180, 48, 63, 84},   {208, -109, 32, 43, 43},
        {137, -79, 24, 33, 39},     {221, 161, 39, 32, 35},    {185, 182, 28, 63, 29},
        {124, 125, 42, 41, 31},     {85, 208, 20, 32, 5},      {-244, 142, 30, 38, 30},
        {-268, -156, 36, 49, 69},   {-264, 194, 23, 46, 40},   {246, 211, 26, 32, 26},
        {-84, -387, 74, 62, 159},   {40, -389, 72, 88, 145},   {190, -412, 83, 69, 183},
        {-270, -437, 108, 98, 178}, {-399, -323, 49, 59, 103}, {394, -260, 38, 76, 108},
        {-418, 145, 46, 72, 65},    {441, 95, 68, 90, 86},     {327, 403, 72, 57, 21}};
    unsigned seed = 731;
    for (auto a : stacks) {
        seed = hash(seed);
        float y = std::min(ground(a.x, a.z) - 16, a.top - 17);
        butte(b, {a.x, y, a.z}, a.w, a.d, a.top - y, seed, true, 4);
        for (int j = 0; j < 5; ++j) {
            Vec3 v = spoke(j * 2.4F + noise(seed) * 4);
            float x = a.x + a.w * v.x * .72F, z = a.z + a.d * v.z * .72F;
            if (std::abs(x - eden::flank_x(x < 0 ? -1.F : 1.F, z)) < 44 ||
                std::abs(std::abs(z) - 288) < 40 || (x > 188 && x < 302 && z > 8 && z < 120))
                continue;
            bool clear = true;
            for (auto site : eden::buildings)
                if (std::abs(site.x - x) < site.w / 2 + 18 &&
                    std::abs(site.z - z) < site.d / 2 + 25)
                    clear = false;
            if (!clear || (std::abs(x) < 64 && std::abs(z) < 265))
                continue;
            float h = ground(x, z) - 10;
            butte(b, {x, h, z}, a.w * .31F, a.d * .32F,
                  std::max(13.F, (a.top - h) * (.48F + noise(seed + j) * .47F)), seed + j, true);
        }
    }
    // Undercut banks at both sides of the high crossings. Keep scree
    // below the roadway and leave open ground at each end of the wash.
    for (float s : {-1.F, 1.F})
        for (int k = 0; k < 39; ++k) {
            float z = -90.F + 4.6F * k;
            for (float t : {-1.F, 1.F}) {
                float x = s * (184 + t * (43 + noise(k + 312) * 9) - std::sin(z * .043F) * 13);
                float y = sample(x, z) - 10;
                float top = std::min(eden::grade(x, z) - 4, y + 12 + noise(k + 78) * 7);
                if (top > y)
                    butte(b, {x, y, z}, 6 + noise(k + 17) * 5, 5.6F, top - y, k + 17, true, 2);
            }
        }
    for (float s : {-1.F, 1.F})
        for (int j = -3; j <= 3; ++j) {
            float x = s * (j % 2 ? 206.F : 154.F), z = j * 22.F + 9;
            float y = sample(x, z) - 10;
            float h = 13 + noise(j + 5) * 11;
            if (x > 180 && z > 16)
                continue;
            if (std::abs(z - eden::bridge_z(x)) < 28)
                h = std::min(h, eden::grade(x, 0) - 5 - y);
            if (h > 0)
                butte(b, {x, y, z}, 10, 12, h, j + 41, true, 2);
        }
}
