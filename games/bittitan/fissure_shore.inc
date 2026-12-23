// West shore trail, pier approaches and east pump trench.
namespace {
namespace fjord {

// Dense cluster of round Gunnera magellanica leaves and wet moss cushions on stepped basalt.
void gunnera_cluster(Block &b, Vec3 center, unsigned seed, int count = 12) {
    if (!b.draw)
        return;
    b.box(center.x, center.y - .08F, center.z, 2.8F, .24F, 2.4F, mossGreen);
    for (int i = 0; i < count; ++i) {
        const unsigned h = hash(seed + unsigned(i) * 43u);
        const float a = float(i) * 2.39996F + rand01(h) * .5F;
        const float dist = .28F + rand01(h + 1u) * 1.15F;
        const float r = .20F + rand01(h + 2u) * .18F;
        const float stemH = .18F + rand01(h + 3u) * .32F;
        const Vec3 pos = center + ring_dir(a) * dist;
        b.bar(pos, lift(pos, stemH), .055F, beechDark);
        const Color leafCol = mix(beechMid, beechSun, .25F + .70F * rand01(h + 4u));
        b.drum(lift(pos, stemH), r, .055F, leafCol, false, 8);
        // Subtle lighter rim vein on each rounded leaf pad.
        b.drum(lift(pos, stemH + .052F), r * .52F, .02F, tint(leafCol, 1.15F), false, 8);
    }
}

// Draped wet wine-red Mazzaella laminarioides intertidal seaweed fronds clinging to tidal cobbles.
void red_seaweed_drape(Block &b, Vec3 stoneTop, unsigned seed, int fronds = 7) {
    if (!b.draw)
        return;
    for (int f = 0; f < fronds; ++f) {
        const unsigned n = hash(seed + unsigned(f) * 31u);
        const float ox = (rand01(n) - .5F) * 2.2F;
        const float oz = (rand01(n + 1u) - .5F) * 1.4F;
        Vec3 cur = stoneTop + Vec3{ox, .04F, oz};
        for (int seg = 0; seg < 4; ++seg) {
            const Vec3 next =
                cur + Vec3{(rand01(n + unsigned(seg) * 7u) - .5F) * .32F, -.26F - .06F * float(seg),
                           .26F + .12F * rand01(n + unsigned(seg) * 11u)};
            const Color c = (seg & 1) ? redAlgae : algaeDark;
            b.bar(cur, next, .16F - .022F * float(seg), c);
            cur = next;
        }
    }
}

// Stepped charcoal hexagonal-ish Patagonian coastal basalt cobble cluster with moss & lichen.
void coastal_cobbles(Block &b, Vec3 center, float radius, float height, unsigned seed,
                     bool tidalRedAlgae, bool mossTop) {
    for (int i = 0; i < 6; ++i) {
        const unsigned h = hash(seed + unsigned(i) * 53u);
        const float a = float(i) * (tau / 6.F) + rand01(h) * .35F;
        const float dist = radius * (.22F + .55F * rand01(h + 1u));
        const float cr = radius * (.28F + .22F * rand01(h + 2u));
        const float ch = height * (.55F + .52F * rand01(h + 3u));
        const Vec3 p = center + ring_dir(a) * dist;
        const Color rock = (i % 3 == 0) ? wetSlate : (i % 3 == 1 ? darkBasalt : foldedRock);
        b.drum({p.x, center.y - 1.2F, p.z}, cr, ch + 1.2F, rock, true, 7);
        if (mossTop && (i % 2 == 0))
            b.drum({p.x, center.y + ch, p.z}, cr * .82F, .14F, i == 0 ? paleLichen : mossGreen,
                   false, 7);
        if (tidalRedAlgae && ch < 1.85F)
            red_seaweed_drape(b, {p.x, center.y + ch, p.z}, h + 19u, 4);
    }
}

void mooring_bollard(Block &b, float x, float y, float z, bool withFenders, bool chainEast) {
    // Stepped concrete quay plinth raised cleanly above dock deck to avoid coplanar Z-fighting.
    b.box(x, y - 4.0F, z, 4.4F, 4.06F, 4.4F, concreteWet, true);
    {
        b.box(x, y - .20F, z, 4.62F, .28F, 4.62F, concreteLight);
        b.box(x, y - 3.6F, z, 4.52F, .85F, 4.52F, wetSlate);
        b.box(x, y - 2.75F, z, 4.50F, .42F, 4.50F, redAlgae);
        b.box(x, y - 2.33F, z, 4.48F, .28F, 4.48F, mossGreen);
        // Rust drip streaks running down the sea face below the bollard base.
        for (float ox : {-.75F, .15F, .85F})
            b.box(x + ox, y - 1.4F, z + 2.24F, .24F, 1.35F, .06F, rustOrange);
    }
    // Cast-iron base flange with bolt heads, tapered barrel, wide safety-orange cap & crown.
    b.drum({x, y + .08F, z}, 1.08F, .22F, gunmetal, true, 12);
    b.drum({x, y + .30F, z}, .74F, 1.15F, rustOrange, true, 12);
    b.drum({x, y + 1.40F, z}, .98F, .28F, safetyOrange, true, 12);
    b.drum({x, y + 1.68F, z}, .66F, .14F, gunmetal, false, 12);
    if (!b.draw)
        return;
    for (int k = 0; k < 6; ++k) {
        const Vec3 bolt = Vec3{x, y + .22F, z} + ring_dir(float(k) * tau / 6.F) * .92F;
        b.box(bolt.x, bolt.y, bolt.z, .16F, .12F, .16F, concreteLight);
    }
    const float dir = chainEast ? 1.F : -1.F;
    Vec3 prev{x + dir * .72F, y + .82F, z + .25F};
    for (int i = 1; i <= 14; ++i) {
        const float t = float(i) / 14.F;
        const Vec3 next{x + dir * (.72F + t * 3.6F),
                        y + .82F - std::sin(t * 2.5F) * .85F - t * .95F, z + .25F + t * 1.95F};
        b.bar(prev, next, (i & 1) ? .28F : .20F, (i % 3 == 0) ? rustOrange : gunmetal);
        prev = next;
    }
    // Ribbed cylindrical black rubber pier fenders hung on chains along the sea wall.
    if (withFenders) {
        for (float ox : {-1.18F, 1.18F}) {
            const float fx = x + ox, fz = z + 2.38F;
            b.drum({fx, y - 2.45F, fz}, .62F, 1.85F, cableBlack, false, 10);
            for (float ry : {-2.2F, -1.6F, -1.0F})
                b.drum({fx, y + ry, fz}, .68F, .14F, gunmetal, false, 10);
            b.bar({fx, y - .6F, fz}, {fx, y, z + 2.1F}, .14F, gunmetal);
        }
    }
}

void build_west_shore_trail(Block &b) {
    b.box(-126.F, -2.F, 142.F, 26.F, 9.2F, 22.F, wetSlate, true);
    b.box(-114.F, -2.F, 128.F, 22.F, 8.2F, 18.F, darkBasalt, true);
    for (int i = 0; i < 4; ++i)
        b.box(-119.F + float(i) * 1.1F, 6.2F, 134.F - float(i) * 1.1F, 5.F, 1.0F - float(i) * .25F,
              4.F, foldedRock, true);

    {
        // Level gravel path pads seated cleanly on each basalt terrace (no diagonal Z-fighting).
        b.plane(-126.F, 7.24F, 142.F, 14.F, 12.F, wetDirt);
        b.plane(-114.F, 6.24F, 128.F, 12.F, 12.F, gravelWet);
        b.plane(-102.F, 5.24F, 114.F, 12.F, 12.F, wetDirt);
        b.plane(-88.F, 4.44F, 97.F, 12.F, 12.F, gravelWet);
    }

    patagonian_beech(b, {-132.F, 7.2F, 144.F}, 10.8F, .32F, 301u, true, true);
    patagonian_beech(b, {-124.F, 6.8F, 131.F}, 10.2F, .24F, 307u, true, true);
    patagonian_beech(b, {-116.F, 6.2F, 121.F}, 9.5F, .18F, 311u, true, true);
    patagonian_beech(b, {-109.F, 5.8F, 113.F}, 8.6F, .14F, 317u, true, true);
    patagonian_beech(b, {-103.F, 5.4F, 105.F}, 7.8F, .28F, 323u, true, true);
    patagonian_beech(b, {-136.F, 7.8F, 136.F}, 11.4F, .42F, 329u, true, true);
    patagonian_beech(b, {-129.F, 7.4F, 122.F}, 10.0F, .36F, 333u, true, true);
    {
        // Clogged concrete storm drain filled with fallen rust-orange autumn leaves + rubbed cable.
        b.box(-128.5F, 7.1F, 138.5F, 2.4F, .72F, 1.8F, concreteWet, true);
        b.box(-127.8F, 7.35F, 138.5F, 1.4F, .26F, 1.2F, rustOrange);
        b.bar({-134.F, 9.6F, 142.F}, {-124.F, 8.9F, 131.F}, .11F, safetyOrange);
        duct(b, {-122.F, 7.45F, 143.F}, {-116.5F, 6.45F, 138.5F}, .36F, beechBark, true, 8, true);
        b.box(-119.2F, 7.22F, 140.8F, 2.4F, .22F, .85F, mossGreen);
        for (int s = 0; s < 10; ++s) {
            const float sx = -124.F + float(s) * 4.4F;
            const float sz = 140.F - float(s) * 4.2F;
            const float sy = std::lerp(7.24F, 4.52F, float(s) / 9.F);
            b.drum({sx + (s % 2 ? .9F : -.8F), sy - .10F, sz}, 1.05F, .16F,
                   (s % 3 == 0) ? foldedRock : gravelWet, false, 7);
        }
        gunnera_cluster(b, {-125.F, 7.22F, 141.F}, 331u, 16);
        gunnera_cluster(b, {-121.F, 7.10F, 135.F}, 335u, 14);
        gunnera_cluster(b, {-119.F, 6.25F, 130.F}, 337u, 16);
        gunnera_cluster(b, {-112.F, 6.22F, 122.F}, 341u, 14);
        gunnera_cluster(b, {-115.F, 6.25F, 128.F}, 343u, 12);
        coastal_cobbles(b, {-118.F, 6.0F, 137.F}, 4.2F, 1.6F, 345u, true, true);
        coastal_cobbles(b, {-112.F, 5.4F, 132.F}, 3.8F, 1.5F, 349u, true, true);
    }

    b.box(-102.F, -2.F, 114.F, 22.F, 7.2F, 20.F, darkBasalt, true);
    for (int i = 0; i < 4; ++i)
        b.box(-109.F + float(i) * 1.1F, 5.2F, 121.F - float(i) * 1.1F, 6.F, 1.0F - float(i) * .25F,
              4.F, foldedRock, true);

    basalt_formation(b, {-95.F, 5.0F, 104.F}, 2.4F, 2.2F, 2.5F, 367u, true, 2, false, true);
    {
        // Water leaves the moraine cleanly in front of each basalt riser (no rock clipping).
        for (int st = 0; st < 8; ++st) {
            const float x = -108.F + float(st) * 1.15F;
            const float y = 10.6F - float(st) * 1.32F;
            const float z = 120.F + float(st) * 2.5F;
            b.box(x, -2.6F, z, 5.4F, y + 2.6F, 2.55F, st & 1 ? wetSlate : darkBasalt, true);
            b.plane(x, y + .05F, z, 3.5F, 2.5F, glacierIce);
            waterfall_curtain(b, {x + .45F, y + .05F, z + 1.48F}, 2.6F, 1.4F, .55F,
                              3700u + unsigned(st) * 29u, 3);
            b.drum({x - 2, -2.6F, z}, 1.2F, y + 3.2F, foldedRock, true, 7);
            if (st % 2 == 0)
                gunnera_cluster(b, {x - 2, y + .55F, z}, 379u + unsigned(st) * 17u, 9);
        }
        gunnera_cluster(b, {-105.F, 5.22F, 117.F}, 383u, 14);
        gunnera_cluster(b, {-101.F, 5.22F, 113.F}, 389u, 12);
        coastal_cobbles(b, {-106.F, 5.0F, 122.F}, 3.4F, 1.5F, 391u, false, true);
    }
    // Scraped vertical basalt wall-run face on the inland edge of the moraine cut.
    basalt_formation(b, {-113.F, 5.0F, 103.F}, 3.6F, 9.0F, 10.2F, 397u, true, 3, false, true);

    b.box(-88.F, -2.F, 97.F, 22.F, 6.4F, 20.F, darkBasalt, true);
    for (int i = 0; i < 3; ++i)
        b.box(-95.F + float(i) * 1.2F, 4.4F, 104.F - float(i) * 1.2F, 7.F, .8F - float(i) * .26F,
              4.F, foldedRock, true);
    basalt_formation(b, {-86.F, 4.2F, 99.F}, 4.8F, 1.6F, 2.1F, 401u, true, 2, false, false);
    basalt_formation(b, {-92.F, 4.2F, 90.F}, 5.2F, 2.0F, 3.3F, 409u, true, 2, false, false);
    {
        coastal_cobbles(b, {-89.F, 4.2F, 104.F}, 4.0F, 1.6F, 415u, true, true);
        coastal_cobbles(b, {-82.F, 4.0F, 101.F}, 3.6F, 1.5F, 419u, true, true);
    }

    // Continuous dry concrete dock apron linking West Dock incline station (-88, 4, 76),
    // dock link bridge (-86, 4, -35..81) and the main Tide Dock pier (-60, 4, 26..102).
    b.box(-72.F, -2.F, 76.F, 24.F, 6.0F, 36.F, concreteWet, true);
    b.box(-88.F, -2.F, 76.F, 24.F, 6.0F, 28.F, concreteWet, true);
    for (int c = 0; c < 15; ++c) {
        const unsigned ch = hash(430u + unsigned(c) * 41u);
        const float cx = -112.F + float(c) * 4.2F;
        const float cz = 124.F - float(c) * 2.35F;
        const float chgt = 1.45F + rand01(ch) * 1.15F;
        b.drum({cx, -1.0F, cz}, 2.1F + rand01(ch + 1u) * .8F, chgt + 1.0F,
               (c & 1) ? wetSlate : darkBasalt, true, 7);
        {
            red_seaweed_drape(b, {cx, chgt, cz}, ch + 7u, 6);
            if (c % 2 == 0)
                b.drum({cx, chgt + .02F, cz - .35F}, 1.35F, .12F, paleLichen, false, 7);
        }
    }
    mooring_bollard(b, -66.F, dockY, 90.F, true, true);
    mooring_bollard(b, -55.F, dockY, 89.F, true, false);

    b.box(-67.F, dockY, 65.0F, 10.6F, 5.6F, 8.4F, concreteWet, true);
    b.box(-67.F, dockY + 5.6F, 65.0F, 11.2F, .52F, 9.0F, gunmetal, true);
    railing(b, {-72.2F, dockY + 6.12F, 69.3F}, {-61.8F, dockY + 6.12F, 69.3F}, 5, safetyOrange);
    railing(b, {-61.8F, dockY + 6.12F, 69.3F}, {-61.8F, dockY + 6.12F, 60.7F}, 4, safetyOrange);
    {
        // Concrete pilaster ribs, salt/tide scar, ventilation louver & rooftop exhaust unit.
        b.box(-67.F, dockY + .04F, 69.28F, 10.8F, 1.05F, .12F, wetSlate);
        for (float px : {-71.8F, -67.0F, -62.2F})
            b.box(px, dockY, 69.26F, .55F, 5.6F, .26F, concreteDark);
        for (int v = 0; v < 5; ++v)
            b.box(-70.2F, dockY + 2.4F + float(v) * .28F, 69.28F, 1.6F, .14F, .14F, gunmetal);
        b.box(-69.5F, dockY + 6.12F, 64.0F, 2.8F, 1.4F, 2.2F, concreteDark, true);
        b.drum({-69.5F, dockY + 7.52F, 64.0F}, .75F, .35F, gunmetal, true, 10);
        for (int k = 0; k < 12; ++k) {
            const float a = float(k) * (tau / 12.F);
            const Color c = (k % 3 == 0) ? hullIvory : safetyOrange;
            b.box(-66.8F + std::cos(a) * .72F, dockY + 2.75F + std::sin(a) * .72F, 69.38F, .28F,
                  .28F, .24F, c);
        }
        // Wooden workbench with drying orange work gloves beside the shack door.
        b.box(-64.2F, dockY, 69.9F, 2.2F, .95F, .85F, beechBark, true);
        b.box(-64.5F, dockY + .96F, 69.9F, .42F, .12F, .32F, safetyOrange);
        b.box(-63.8F, dockY + .96F, 69.9F, .42F, .12F, .32F, safetyOrange);
        duct(b, {-62.F, dockY + .16F, 69.5F}, {-50.F, dockY + .16F, 69.2F}, .14F, safetyOrange);
        duct(b, {-62.F, dockY + .14F, 70.0F}, {-50.F, dockY + .14F, 69.9F}, .11F, cableBlack);
        b.box(-63.0F, dockY + 3.55F, 69.36F, 1.45F, .58F, .34F, gunmetal);
        b.box(-63.0F, dockY + 3.52F, 69.44F, 1.25F, .38F, .24F, amberGlow);
        b.bulb({-63.0F, dockY + 3.52F, 69.85F}, amberGlow, .62F, 16.F);
        b.box(-62.0F, dockY + 6.12F, 68.9F, .55F, 1.35F, .55F, gunmetal);
        b.bulb({-62.0F, dockY + 7.65F, 68.9F}, amberGlow, .52F, 12.F, Block::Kind::beacon);
    }
}

// A pilot who misses the apron can walk out from either side of the pier.
void build_tide_steps(Block &b) {
    constexpr float bottom = -2.6F, run = .75F;
    constexpr int steps = 22;
    for (float side : sides) {
        for (float dir : sides) {
            const float x = side * (dir < 0 ? 42.F : 28.F);
            const float edge = dir < 0 ? 26.F : 102.F;
            for (int i = 0; i < steps; ++i) {
                const float z = edge + dir * (float(i) + .5F) * run;
                const float rise = (dockY - bottom) * float(steps - i) / steps;
                b.box(x, bottom, z, 8, rise, run, i % 2 ? concreteDark : concreteWet, true);
                b.plane(x, bottom + rise + .012F, z + dir * .29F, 8, .12F,
                        i % 4 ? concreteLight : safetyOrange);
            }
            for (float offset : sides) {
                const float post = x + offset * 4;
                b.bar({post, dockY + .95F, edge}, {post, bottom + 1.25F, edge + dir * steps * run},
                      .2F, safetyOrange, true);
                for (int j = 0; j <= steps; j += 2)
                    b.box(post, bottom, edge + dir * float(j) * run, .22F,
                          1.05F + .3F * (steps - j), .22F, gunmetal, true);
                b.bulb({post, dockY + 1.12F, edge}, amberGlow, .45F, 9.F);
            }
        }
    }
}

// East shore concrete pump hall, sea-water intake manifold pipes, and bare wind-scoured basalt
// benches.
void build_east_shore_pump_trench(Block &b) {
    b.box(78.F, -2.F, 76.F, 48.F, 6.0F, 34.F, concreteWet, true);
    b.box(86.F, -2.F, 102.F, 42.F, 6.0F, 26.F, darkBasalt, true);
    b.box(102.F, dockY, 96.F, 13.F, 6.8F, 17.F, gunmetal, true);
    b.box(102.F, dockY + 6.8F, 96.F, 13.8F, .65F, 17.8F, concreteWet, true);
    {
        for (int r = -2; r <= 2; ++r)
            b.box(95.4F, dockY, 96.F + float(r) * 3.4F, .45F, 6.8F, .65F, concreteDark);
        b.box(102.F, dockY + 7.45F, 92.F, 4.2F, 2.2F, 3.8F, concreteDark, true);
        b.drum({102.F, dockY + 9.65F, 92.F}, 1.1F, .45F, safetyOrange, true, 10);
    }
    // Cylindrical sea-water intake pipes with bolted flange rings & pressure valves.
    for (float pz : {90.F, 96.F, 102.F}) {
        duct(b, {63.F, dockY + 1.55F, pz}, {96.F, dockY + 1.55F, pz}, .78F, gunmetal, true, 10,
             true);
        {
            for (float px : {70.F, 80.F, 90.F}) {
                b.box(px, dockY, pz, 1.2F, 1.4F, 2.2F, concreteDark, true);
                b.box(px, dockY + .65F, pz, .55F, 1.85F, 1.85F, safetyOrange, true);
            }
        }
    }
    mooring_bollard(b, 62.F, dockY, 90.F, true, false);
    mooring_bollard(b, 74.F, dockY, 94.F, false, true);
    // Keep the storage container completely clear of the East Dock incline station (x=78..98,
    // z=66..86) and the east-west heavy lane (z=76).
    container(b, 69.F, dockY, 64.5F, 8.2F, 3.4F, 3.6F, navySteel, true);
    {
        b.bulb({95.0F, dockY + 5.2F, 96.F}, amberGlow, .68F, 18.F);
        shipyard_mast(b, 102.F, dockY + 7.45F, 100.F, 6.5F, beaconRed, true);
    }
}
} // namespace fjord
} // namespace
