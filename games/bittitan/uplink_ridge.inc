// Hydro intake service access. The long spine carries paired conduits from
// the pressure house, through the spray of both falls, to the condenser roof.
namespace ridge {
constexpr Color enamel{.175F, .355F, .33F}, hazard{.95F, .57F, .105F}, chalkGreen{.71F, .82F, .71F};
constexpr float roof = uplink::roofY;

void edge(Block &b, Vec3 a, Vec3 c, Color signal, int bays) {
    b.bar(a - up * .17F, c - up * .17F, .26F, graphite);
    b.bar(a + up * .92F, c + up * .92F, .10F, signal, true);
    b.bar(a + up * .47F, c + up * .47F, .065F, iron, true);
    if (!b.draw)
        return;
    for (int k = 0; k <= bays; ++k) {
        const Vec3 p = birch::lerp(a, c, float(k) / bays);
        b.bar(p, p + up * .96F, .115F, coal);
        if (k % 3 == 0) {
            b.bar(p + up * .65F, p + up * .80F, .124F, chalkGreen);
            b.bulb(p + up * .99F, warmWork, .098F, 3.45F);
        }
    }
}

// A single continuous tread plane even where the bottom joins a cross slope.
// The ramps are thin enough to shoot, jump or wall-run underneath them.
template <class Height>
void span(Block &b, float x, float hw, float z0, float z1, Height height, Color paint) {
    const auto point = [&](float offset, float t) {
        const float z = std::lerp(z0, z1, t);
        return Vec3{x + offset, height(x + offset, z), z};
    };
    constexpr auto soffit = up * .32F;
    // Subdivide a change of crossfall so the diagonal of a single quad
    // cannot form a 12 cm ridge beneath the painted treads.
    const int slices = std::abs(point(-hw, 1).y - point(hw, 1).y) > .01F ? 8 : 1;
    for (int j = 0; j < slices; ++j) {
        const float t = float(j) / slices, u = float(j + 1) / slices;
        const auto a = point(-hw, u), c = point(hw, u), d = point(hw, t), e = point(-hw, t);
        b.quad(a, c, d, e, iron, wetConcrete, true);
        b.quad(e - soffit, d - soffit, c - soffit, a - soffit, obsidian, asphalt, true);
    }
    const int bays = std::max(3, int((z1 - z0) * .43F));
    for (float s : sides) {
        const auto lo = point(s * hw, s > 0 ? 1.F : 0.F), hi = point(s * hw, s > 0 ? 0.F : 1.F);
        b.quad(lo - soffit, hi - soffit, hi, lo, coal, iron, true);
        edge(b, point(s * (hw - .09F), 0), point(s * (hw - .09F), 1), paint, bays);
        const auto track = [&](float t) { return point(s * (hw - .4F), t); };
        b.bar(track(0), track(1), .082F, paint);
        b.bar(track(0) - up * .45F, track(1) - up * .45F, .29F, copperBus);
        if (!b.draw)
            continue;
        for (int k = 0; k < bays; ++k) {
            const auto foot = track((k + .5F) / bays);
            b.box(foot.x, foot.y - .65F, foot.z, .42F, .33F, .18F, graphite);
            if (k % 2)
                b.bulb(foot - up * .67F, cryoCyan, .118F, 5.4F);
        }
    }
    if (!b.draw)
        return;
    const int count = bays * 5;
    for (int j = 0; j < count; ++j) {
        const float t = (j + .5F) / count;
        b.bar(point(.29F - hw, t), point(hw - .29F, t), .058F, j % 5 == 0 ? stone : graphite);
    }
}

void roof_stair(Block &b, float side) {
    const float x = stairX * side;
    const auto colors = side < 0 ? cryoCyan : telemetryAmber;
    span(b, x, 1.6F, -10.4F, -1.8F, [](float, float z) { return stair_y(z); }, colors);
    b.box(side * 18.925F, roof - .33F, -12.1F, 5.15F, .33F, 3.4F, iron, true);
    edge(b, {side * 16.44F, roof, -13.67F}, {side * 21.4F, roof, -13.67F}, colors, 3);
    edge(b, {side * 21.4F, roof, -13.64F}, {side * 21.4F, roof, -10.4F}, colors, 2);
    for (float u : {17.3F, 22.76F}) {
        const float v = side * u;
        b.box(v, bridgeY, -1.72F, 1.8F, .83F, .15F, iron, true);
        b.box(v, bridgeY + .83F, -1.72F, 1.8F, .09F, .16F, colors);
    }
    for (float z : {-10.8F, -13.35F}) {
        b.bar({side * 16.F, 5.2F, z}, {side * 21.19F, 8.13F, z}, .36F, graphite);
        b.bar({side * 16.28F, 7.91F, z}, {side * 21.21F, 7.91F, z}, .28F, oxideRed);
        b.box(side * 18.9F, roof + .008F, z, 4.55F, .014F, .13F, colors);
    }
    // Low heat exchangers divide the roof, leaving an open north crossing.
    flight_case(b, {side * 9.45F, roof, -5.92F}, 3.1F, 1.36F, 1.48F, enamel);
    flight_case(b, {side * 7.18F, roof, 8.7F}, 2.4F, 1.11F, 1.8F, iron);
    b.box(side * 11.65F, roof, 11.87F, 7.3F, .75F, .35F, graphite, true);
    b.box(side * 11.65F, roof + .75F, 11.87F, 7.32F, .085F, .36F, colors);
}

// Pair of cable saddles and a tensioned upper span. The gaps between
// hangers give a clean view across the intake and onto the lower approaches.
void suspension(Block &b) {
    const auto y = [](float, float z) { return spillway_y(z); };
    span(b, 0, 2.2F, -46.5F, -32.F, y, hazard);
    span(b, 0, 2.2F, -32.F, -12.35F, y, hazard);
    for (float z : {-36.F, -18.F}) {
        float h = spillway_y(z);
        for (float side : sides) {
            const float x = side * 2.31F;
            b.box(x, h - 1.45F, z, .48F, 7.35F, .58F, oxideRed, true);
            b.box(x, h - .12F, z, .63F, 1.6F, .73F, graphite, true);
            b.box(x, h + 4.93F, z, .62F, .21F, .77F, chalkGreen);
            b.box(x, h + 5.72F, z, .58F, .39F, .82F, coal);
            b.bulb({x, h + 6.17F, z}, vermilion, .17F, 0, Block::Kind::beacon);
            b.bar({x, h + 2.7F, z}, {x * .41F, h + 4.32F, z}, .26F, oxideRed);
            b.bar({x, h - 1.35F, z}, {x, h - .49F, z - 3.F}, .21F, iron);
            if (z < -30.F) {
                b.box(x, 5.35F, z, .64F, h - 6.66F, .86F, graphite, true);
                b.bar({x, 6.65F, z}, {x, h - .57F, z + 3.8F}, .38F, iron);
            } else
                b.bar({x, h - .93F, z}, {x, 5.65F, -12.13F}, .34F, iron);
        }
        b.box(0, h + 4.17F, z, 5.12F, .61F, .54F, oxideRed, true);
        b.box(0, h + 4.31F, z, 2.34F, .33F, .61F, graphite);
        b.glow({0, h + 4.48F, z + .32F}, north, 1.85F, .096F, warmWork);
        b.glow({0, h + 4.48F, z - .32F}, -north, 1.85F, .096F, warmWork);
        b.bulb({0, h + 4.04F, z}, cryoCyan, .19F, 6.8F);
    }
    for (float s : sides) {
        const auto saddle = [&](float t) {
            return Vec3{s * 2.31F,
                        std::lerp(spillway_y(-36.F), spillway_y(-18.F), t) + 5.74F -
                            12.F * t * (1.F - t),
                        -36.F + 18.F * t};
        };
        for (int i = 0; i < 12; ++i) {
            auto a = saddle(float(i) / 12.F);
            b.bar(a, saddle(float(i + 1) / 12.F), .124F, coal);
            if (i % 2)
                b.bar(a, {a.x, spillway_y(a.z) - .2F, a.z}, .055F, iron);
        }
        b.bar({s * 5.F, ridgeY + 3.8F, -47.F}, saddle(0), .13F, graphite);
        b.bar({s * 6.8F, roof + .18F, -10.84F}, saddle(1), .12F, graphite);
        const float z = s > 0 ? -39.9F : -24.5F, h = spillway_y(z);
        b.box(s * 1.56F, h - .19F, z, 1.18F, 1.46F, 1.83F, enamel, true);
        b.box(s * 1.56F, h + 1.27F, z, 1.22F, .14F, 1.86F, stone);
        b.box(s * 1.56F, h + .94F, z, 1.2F, .12F, 1.85F, hazard);
    }
}

// Gatehouse masks the full ridge sightline. Each approach runs behind a
// heat sink, through a shed, and out onto the suspension bridge or far bank.
void pressure_house(Block &b) {
    b.box(0, ridgeY + 3.91F, -50.F, 10.6F, .34F, 7.F, iron, true);
    b.box(0, ridgeY + 4.24F, -50.F, 10.66F, .06F, 7.05F, karstMoss);
    b.box(0, ridgeY + 3.41F, -46.61F, 10.55F, .63F, .32F, enamel, true);
    b.glow({0, ridgeY + 3.76F, -46.42F}, north, 3.15F, .095F, warmWork);
    b.box(0, ridgeY, -52.59F, 5.F, 3.96F, 1.46F, coal, true);
    for (float s : sides) {
        for (float z : {-47.F, -52.88F}) {
            const float x = 4.82F * s;
            b.box(x, ridgeY, z, .55F, 3.94F, .56F, oxideRed, true);
            b.box(x, ridgeY, z, .78F, .79F, .85F, graphite);
            b.bar({x, ridgeY + 2.44F, z}, {x - s * 1.32F, ridgeY + 3.91F, z}, .24F, oxideRed);
        }
        b.box(s * 3.78F, ridgeY, -46.87F, 2.76F, 1.17F, .53F, iron, true);
        b.bulb({s * 3.59F, ridgeY + 3.65F, -49.5F}, warmWork, .19F, 7.5F);
        for (int k = 0; k < 3; ++k) {
            float x = s * (.4F + float(k) * .77F);
            b.drum({x, ridgeY + .1F, -51.81F}, .29F, 3.54F, k == 1 ? copperBus : enamel);
            for (float dy : {.45F, 2.66F, 3.36F})
                b.drum({x, ridgeY + dy, -51.81F}, .336F, .125F, iron);
            b.glow({x, ridgeY + 1.66F, -51.5F}, north, .123F, 1.45F, cryoCyan);
            b.bar({x, ridgeY + 3.67F, -51.81F}, {x, ridgeY + 3.67F, -46.78F}, .21F, graphite);
        }
        const float x = 13.F * s;
        b.box(x, ridgeY, -48.59F, 3.26F, 2.65F, 3.23F, enamel, true);
        b.box(x, ridgeY + 2.65F, -48.59F, 3.46F, .14F, 3.3F, iron);
        b.drum({x, ridgeY + 2.79F, -48.59F}, 1.28F, .23F, graphite);
        for (int i = -5; i <= 5; ++i)
            b.box(x + .18F * i, ridgeY + 3.02F, -48.59F, .096F, .046F, 1.71F, stone);
        for (float t : sides) {
            const Vec3 face{x + t * 1.64F, ridgeY, -48.59F};
            b.panel(face + up * .27F, east * t, 2.87F, 1.91F, obsidian, graphite);
            for (int k = 0; k < 7; ++k)
                b.panel(face + east * (t * .025F) + up * (.36F + .24F * k), east * t, 2.62F, .085F,
                        iron, stone);
            b.glow(face + east * (t * .026F) + up * 2.36F, east * t, 2.79F, .094F, telemetryAmber);
        }
        flight_case(b, {s * 21.56F, ridgeY, -52.14F}, 3.52F, 1.58F, 1.66F, oxideRed);
        b.drum({s * 30.88F, ridgeY, -52.F}, 1.13F, 1.69F, iron, true, 12);
        b.drum({s * 30.88F, ridgeY + 1.23F, -52.F}, 1.155F, .22F, hazard, false, 12);
    }
}

void high_bank(Block &b, float side) {
    // These are the solid backs of the two spillways in intake_forest.
    b.hull(12.F * side, -20.F, -41.F, 6.8F, side < 0 ? 44.82F : 36.82F, 10.5F);
    const float x = side * climbX;
    span(b, x, climbHalf, -46.5F, -25.5F, [](float u, float z) { return ground(u, z); }, hazard);
    edge(b, {side * 2.24F, ridgeY, -46.63F}, {side * 26.F, ridgeY, -46.63F}, enamel, 9);
    b.box(side * 32.82F, ridgeY, -50.F, .36F, 2.67F, 7.F, karstDark, true);
    b.box(side * 31.9F, ridgeY, -46.72F, 2.F, 1.27F, .43F, karstDark, true);
    for (int k = 0; k < 5; ++k) {
        const float u = side * (3.65F + 5.F * k);
        b.box(u, 1.9F, -47.72F, .72F, 8.54F, 1.28F, graphite, true);
        b.bar({u, 5.5F, -47.5F}, {u + side * 3.88F, 10.32F, -47.5F}, .37F, oxideRed);
        b.box(u, 9.87F, -46.81F, .85F, .56F, .71F, iron);
        b.bulb({u, 10.03F, -46.38F}, warmWork, .166F, 6.3F);
    }
    // Following the feeder mains reveals the turn up to the crest.
    for (int i = 0; i <= 3; ++i) {
        const float z = -28.1F - 5.55F * float(i), h = ground(x, z);
        b.box(x, h - .69F, z, 5.73F, .29F, .54F, oxideRed);
        for (float s : sides) {
            const float u = x + s * 2.6F;
            b.box(u, -2.F, z, .41F, h + 1.5F, .47F, bunkerConcrete, true);
            if (i > 0)
                b.bar({u, h - 3.9F, z}, {u, h - 2.99F, z + 5.55F}, .21F, iron);
        }
        if (i % 2)
            continue;
        const float u = x + side * 2.54F;
        b.box(u, h - .51F, z, .34F, 4.41F, .39F, graphite, true);
        b.box(u - side * .76F, h + 3.76F, z, 1.8F, .24F, .41F, hazard);
        b.bulb({u - side * 1.37F, h + 3.57F, z}, warmWork, .19F, 8.F);
    }
    if (!b.draw)
        return;
    for (int j = 0; j < 16; ++j) {
        const float px = side * (1.02F + 2.04F * j);
        b.plane(px, ridgeY + .014F, -50.F, 1.99F, 6.63F, j % 4 == 0 ? asphalt : graphite);
        b.plane(px, ridgeY + .025F, -47.F, 1.95F, .13F, hazard);
        if (j < 13) {
            vine(b, {px, ridgeY + .01F, -46.38F}, 1.17F + .49F * (j % 5), hash(17U + j));
            if (j % 2 == 0)
                rainforest_rosette(b, px, ridgeY + .025F, -46.88F, 133U + j, 0);
        }
        if (j > 3) {
            b.box(px, ridgeY + 3.71F, -53.33F, 2.15F, .33F, .74F, karstMoss);
            vine(b, {px, ridgeY + 3.82F, -52.94F}, .49F + .36F * (j % 4), hash(47U + j));
        }
    }
    for (int i = 0; i < 22; ++i) {
        const float u = side * (2.54F + 1.17F * i);
        const Vec3 p{u, ridgeY + .032F, ridge_path(std::abs(u))};
        const Vec3 q{u + side * 1.13F, p.y, ridge_path(std::abs(u) + 1.13F)};
        b.bar(p, q, .048F, i % 3 ? enamel : chalkGreen);
    }
}
} // namespace ridge

void build_ridge(Block &b) {
    b.box(0, ridgeY - .49F, -50.F, 66.F, .49F, 7.F, iron, true);
    running_plate(b, {0, ridgeY, -53.46F}, north, 66.F, 3.9F, karstDark, telemetryAmber);
    spillway_ledges(b);
    ridge::pressure_house(b);
    ridge::suspension(b);
    for (float side : sides) {
        ridge::roof_stair(b, side);
        ridge::high_bank(b, side);
    }
}
