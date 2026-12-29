// Cloud forest at the limit of the clearing. Use Hazardous Realm's forest strata
// and species colours, with finer branching along the edges pilots see up close.
constexpr Color terraceSoil{.47F, .32F, .24F}, leafLitter{.43F, .35F, .23F},
    shadeLitter{.35F, .40F, .26F}, dryTrail{.67F, .48F, .29F}, bankClay{.46F, .38F, .31F},
    marshMoss{.37F, .45F, .31F}, oxbowSilt{.34F, .36F, .28F};
constexpr Color buttressBark{.39F, .29F, .20F}, ridgesBark{.54F, .42F, .31F},
    canopyShadow{.105F, .29F, .22F}, canopyMid{.24F, .49F, .27F}, canopyBright{.45F, .66F, .27F};
constexpr Color aguajeBark{.50F, .40F, .32F}, aguajeRing{.66F, .53F, .41F},
    aguajeFrond{.30F, .57F, .30F}, aguajeFruit{.65F, .26F, .24F};
constexpr Color bambooCulm{.46F, .54F, .26F}, bambooNode{.65F, .65F, .34F},
    bambooLeaf{.36F, .54F, .27F};
constexpr Color fernFrond{.22F, .52F, .29F}, fernTip{.50F, .73F, .35F},
    bromeliadRosette{.21F, .48F, .34F}, bromeliadBract{.99F, .28F, .12F};
constexpr Color stingStem{.54F, .31F, .20F}, stingBlade{.56F, .62F, .25F},
    stingTip{.99F, .60F, .20F}, berryLeaf{.34F, .57F, .39F}, berryFruit{.84F, .76F, .56F};
constexpr Color karstDark{.145F, .20F, .20F}, karstStone{.37F, .40F, .36F},
    karstMoss{.22F, .38F, .22F};

float forest_noise(unsigned seed) {
    return float(hash(seed) & 65535U) / 65535.F;
}

Vec3 radial(float angle) {
    return {std::cos(angle), 0.F, std::sin(angle)};
}

// Birch draws both faces. Narrow leaflets need one strip; the broad leaves
// fold along a raised rib so each half catches the key light differently.
void leaflet(Block &b, Vec3 p, Vec3 q, Vec3 side, float w0, float w1, Color low, Color high) {
    if (cross(q - p, side).y < 0.F)
        side = -side;
    const auto root = side * w0, tip = side * w1;
    if (std::max(w0, w1) < .16F) {
        b.quad(p + root, p - root, q - tip, q + tip, low, high);
        return;
    }
    const auto stem = p + up * (w0 * .36F), vein = q + up * (w1 * .36F);
    b.quad(p + root, stem, vein, q + tip, low, high);
    b.quad(stem, p - root, q - tip, vein, tint(low, .82F), tint(high, .90F));
}

void rainforest_rosette(Block &b, float x, float y, float z, unsigned seed, int kind) {
    if (!b.draw)
        return;
    const Vec3 base{x, y, z};
    const bool flower = kind == 1, sting = kind == 2, berry = kind == 3;
    const Color blade = flower  ? bromeliadRosette
                        : sting ? stingBlade
                        : berry ? berryLeaf
                                : fernFrond;
    const Color top = sting ? stingTip : flower ? mix(bromeliadRosette, fernTip, .52F) : fernTip;
    float height = (sting ? .92F : berry ? .68F : .53F) * (.85F + forest_noise(seed) * .29F);
    b.box(x, y, z, .13F, height, .13F, sting ? stingStem : blade);
    for (int i = 0; i < 9; ++i) {
        const auto axis = radial(2.4F * float(i) + forest_noise(seed) * 5.F);
        const auto side = cross(up, axis);
        const float reach = (.64F + .46F * forest_noise(seed + i)) * (flower  ? .75F
                                                                      : berry ? .61F
                                                                              : 1.F);
        const float lift = height * (.61F + .42F * forest_noise(seed + 13 * i));
        const auto crown = base + axis * (reach * .48F) + up * lift;
        const auto tip = base + axis * reach + up * (lift * (sting ? 1.15F : flower ? .80F : .43F));
        const float width = reach * (berry ? .19F : .115F);
        leaflet(b, base + up * (height * .28F), crown, side, .024F, width, canopyShadow, blade);
        leaflet(b, crown, tip, side, width, .012F, blade, top);
        if (kind == 0)
            for (float s : sides)
                leaflet(b, crown, crown + (tip - crown) * .58F + side * (s * .22F), axis, .08F,
                        .01F, blade, top);
        if (berry && i % 2 == 0)
            b.box(crown.x, crown.y, crown.z, .095F, .12F, .095F, berryFruit);
    }
    if (flower) {
        b.box(x, y + height, z, .145F, .36F, .145F, bromeliadBract);
        for (float sign : sides)
            b.bar(base + up * height, base + Vec3{sign * .19F, height + .24F, sign * .08F}, .105F,
                  bromeliadBract);
        b.box(x, y + height + .36F, z, .09F, .13F, .09F, stingTip);
    }
}

void vine(Block &b, Vec3 anchor, float drop, unsigned seed) {
    const Vec3 end = anchor + Vec3{.28F * std::sin(float(seed % 29)), -drop, .07F};
    b.bar(anchor, end, .065F, karstMoss);
    for (int i = 1; i <= 6; ++i) {
        const auto p = anchor + (end - anchor) * (float(i) * .147F);
        const float s = i % 2 ? .24F : -.24F;
        const auto c = mix(canopyMid, canopyBright, forest_noise(seed + i));
        leaflet(b, p, p + Vec3{s, -.38F, .12F}, east, .15F, .05F, c, tint(c, .74F));
    }
}

void canopy_lobe(Block &b, Vec3 p, float r, unsigned seed) {
    const float v = .77F + forest_noise(seed) * .33F;
    const float d = r * (1.45F + forest_noise(seed + 1) * .49F);
    // Offset, intersecting masses leave a dark serrated edge against the sky.
    b.box(p.x, p.y - r * .44F, p.z, r * 1.66F, r * .58F, d * .87F, tint(canopyShadow, v));
    b.box(p.x, p.y, p.z, r * 2.F, r * .43F, d, tint(canopyMid, v));
    b.box(p.x - r * .18F, p.y + r * .41F, p.z + r * .13F, r * 1.31F, r * .32F, d * .65F,
          tint(canopyBright, v));
    for (float s : sides) {
        const auto lateral = p + radial(float(seed % 43) + s * 1.27F) * (.89F * r);
        b.box(lateral.x, lateral.y - .25F * r, lateral.z, r * .74F, r * .61F, r * .64F,
              tint(canopyMid, v * .87F));
    }
}

void emergent_tree(Block &b, float x, float y, float z, unsigned seed, bool solidTrunk,
                   float scale = 1.F) {
    const float h = (12.5F + 5.F * forest_noise(seed)) * scale;
    const Vec3 base{x, y, z};
    b.box(x, y, z, 1.10F * scale, h, 1.10F * scale, buttressBark, solidTrunk);
    if (!b.draw && !solidTrunk)
        return;
    const auto angle = forest_noise(seed + 1) * 6.28F;
    for (int i = 0; i < 5; ++i) {
        const auto key = seed + 49 * i;
        const auto axis = radial(angle + 1.257F * float(i));
        const auto foot = base + axis * (.48F * scale);
        b.bar(foot, foot + up * (h * .81F), .34F * scale, i % 2 ? ridgesBark : karstMoss);
        b.bar(foot + up * (3.5F * scale), base + axis * (2.35F * scale) - up * (.1F * scale),
              .62F * scale, buttressBark, solidTrunk);
        if (!b.draw)
            continue;
        const auto fork = base + up * (h - (5.6F + forest_noise(key) * 2.4F) * scale);
        const auto branch = base + up * (h - (1.6F + forest_noise(key + 1) * 2.8F) * scale) +
                            axis * ((2.4F + forest_noise(key + 2) * 2.8F) * scale);
        b.bar(fork, branch, .45F * scale, buttressBark);
        canopy_lobe(b, branch, (2.3F + forest_noise(key + 3) * 1.3F) * scale, key);
        if (i % 2)
            vine(b, branch + axis * scale, scale * (2.F + 5.F * forest_noise(key + 4)), key);
    }
    canopy_lobe(b, base + up * h, scale * 3.3F, seed + 2);
}

void understory_tree(Block &b, float x, float y, float z, unsigned seed, bool solidTrunk) {
    const float h = 4.6F + forest_noise(seed) * 3.2F;
    b.box(x, y, z, .46F, h, .46F, ridgesBark, solidTrunk);
    if (!b.draw)
        return;
    const Vec3 crown{x, y + h, z};
    for (float s : sides) {
        const auto p = crown + Vec3{s * 1.24F, s * .66F, s * .50F};
        b.bar(crown - up * 2.6F, p, .28F, buttressBark);
        canopy_lobe(b, p, 1.76F, seed + unsigned(s > 0));
    }
}

// A ringed aguaje with fronds that arc over the footpath. Each leaf splits
// into a feathered fringe so that a pilot below can still see the sky.
void aguaje_palm(Block &b, float x, float y, float z, unsigned seed, bool solidTrunk,
                 float scale = 1.F) {
    const float h = (7.8F + 4.2F * forest_noise(seed)) * scale;
    b.box(x, y, z, .46F * scale, h, .46F * scale, aguajeBark, solidTrunk);
    if (!b.draw)
        return;
    for (float ry = scale; ry < h; ry += scale * .80F)
        b.box(x, y + ry, z, .50F * scale, .11F * scale, .50F * scale, aguajeRing);
    const Vec3 crown{x, y + h, z};
    b.box(x, y + h - .59F * scale, z, .84F * scale, .71F * scale, .84F * scale, aguajeFruit);
    for (unsigned i = 0; i < 10; ++i) {
        const auto axis = radial(2.4F * float(i) + forest_noise(seed) * 5.F);
        const auto side = cross(up, axis);
        const float size = (2.7F + forest_noise(seed + i) * 1.4F) * scale;
        const auto arch = [&](float t) {
            return crown + axis * (size * t) +
                   up * (size * t * (1.18F - (1.15F + float(i % 3) * .26F) * t));
        };
        const auto mid = mix(aguajeFrond, canopyBright, forest_noise(seed + 37 * i));
        leaflet(b, crown, arch(.43F), side, .11F * scale, .41F * scale, canopyShadow, mid);
        leaflet(b, arch(.43F), arch(.72F), side, .41F * scale, .33F * scale, mid, aguajeFrond);
        leaflet(b, arch(.72F), arch(1.F), side, .33F * scale, .035F * scale, aguajeFrond, fernTip);
        for (int j = 0; j < 4; ++j) {
            const auto p = arch(.30F + .14F * float(j));
            for (float s : sides)
                leaflet(b, p, p + (axis * .38F + side * (s * .56F) - up * .43F) * scale, axis,
                        .17F * scale, .05F * scale, mid, canopyMid);
        }
    }
}

void bamboo_clump(Block &b, float x, float y, float z, unsigned seed, bool solidBase) {
    if (solidBase)
        b.hull(x, y, z, 1.05F, 4.6F, 1.05F);
    if (!b.draw)
        return;
    for (int i = 0; i < 5; ++i) {
        const auto axis = radial(1.257F * float(i) + forest_noise(seed) * 3.F);
        const float h = 4.4F + forest_noise(seed + i) * 3.2F;
        const auto base = Vec3{x, y, z} + axis * .32F;
        const auto reach = axis * (.14F + forest_noise(seed + 7 * i) * .69F) + up * h;
        b.bar(base, base + reach, .165F, bambooCulm);
        for (float lift = .9F; lift < h; lift += 1.12F) {
            const auto p = base + reach * (lift / h);
            b.box(p.x, p.y, p.z, .22F, .10F, .22F, bambooNode);
            if (lift < 2.3F)
                continue;
            const auto spray = radial(lift * 2.F + float(i));
            const auto tip = p + spray * 1.08F + up * .25F;
            b.bar(p, tip, .06F, bambooLeaf);
            for (int j = 0; j < 4; ++j) {
                const auto knot = p + (tip - p) * (.48F + .16F * float(j));
                const auto end = knot + spray * .57F + cross(up, spray) * (j % 2 ? .31F : -.31F) -
                                 up * (.12F * float(j));
                leaflet(b, knot, end, cross(up, spray), .13F, .018F, bambooLeaf, fernTip);
            }
        }
    }
}

void karst_outcrop(Block &b, float x, float y, float z, float w, float h, float d, unsigned seed,
                   bool solid = false) {
    b.box(x, y, z, w, h * .70F, d, karstDark, solid);
    const float offset = (seed & 1 ? .14F : -.14F) * w;
    b.box(x + offset, y + h * .42F, z, w * .74F, h * .58F, d * .76F, karstStone, solid);
    if (!b.draw)
        return;
    b.box(x + offset, y + h * .96F, z, w * .77F, .10F, d * .81F, karstMoss);
    b.box(x - offset * 1.7F, y + h * .66F, z, w * .39F, .12F, d * .88F, marshMoss);
    rainforest_rosette(b, x + offset, y + h * .96F + .10F, z, seed, (seed >> 3) & 1);
}

// Broken limestone spurs with a wet, fluted face and a shelf of cloud forest.
// Flat centres give each ledge a known planting height. Taper and vary the
// outline at every level so that the silhouette breaks up in the mist.
void limestone(Block &b, Vec3 summit, float rx, float rz, float base, unsigned seed,
               bool forested = true, bool solid = false) {
    constexpr int n = 11;
    constexpr std::array levels{0.F, .42F, .51F, .84F, .94F, 1.F};
    constexpr std::array widths{1.F, .93F, .80F, .72F, .63F, .49F};
    constexpr std::array colours{karstDark, karstStone, karstMoss,
                                 karstDark, karstMoss,  canopyShadow};
    const float rotation = forest_noise(seed) * 2.F;
    std::array<Vec3, n> ring{}, last{};
    for (unsigned j = 0; j < levels.size(); ++j) {
        for (unsigned i = 0; i < n; ++i) {
            const auto key = seed + 43 * i;
            const auto axis = radial(rotation + float(i) * 6.2831853F / n);
            const float r =
                widths[j] * (.68F + .23F * forest_noise(key) + .09F * forest_noise(key + j));
            const float t =
                levels[j] +
                (j == 0 || j + 1 == levels.size() ? 0.F : .072F * (forest_noise(key + j) - .5F));
            ring[i] = {summit.x + axis.x * rx * r, std::lerp(base, summit.y, t),
                       summit.z + axis.z * rz * r};
        }
        if (j) {
            for (unsigned i = 0; i < n; ++i) {
                const unsigned next = (i + 1) % n;
                const float gain = .75F + .40F * forest_noise(seed + 31 * i + j);
                b.quad(last[next], last[i], ring[i], ring[next], tint(colours[j - 1], gain),
                       tint(colours[j], gain), solid);
            }
        }
        last = ring;
    }
    for (unsigned i = 0; i < n; ++i) {
        const auto p = ring[(i + 1) % n], q = ring[i];
        const auto c = tint(karstMoss, .84F + .28F * forest_noise(seed + i));
        if (solid) {
            const auto k = static_cast<unsigned>(b.shape.collisionVertices.size());
            b.shape.collisionVertices.insert(b.shape.collisionVertices.end(), {summit, p, q});
            b.shape.collisionIndices.insert(b.shape.collisionIndices.end(), {k, k + 1, k + 2});
        }
        if (b.draw)
            for (auto v : {summit, p, q})
                b.draw->vertices.push_back({v, up, c});
    }
    if (!forested)
        return;
    // Distant crowns coalesce into the treeline; trunks would be subpixel here.
    for (unsigned i = 0; i < 7; ++i) {
        const auto p = summit + (ring[i * 3 % n] - summit) * .83F;
        const float r = std::min(rx, rz) * (.09F + .14F * forest_noise(seed + 43 * i));
        b.box(p.x, p.y - .13F * r, p.z, r * 2.1F, r * 1.12F, r * 1.8F,
              tint(canopyShadow, .88F + forest_noise(seed + i) * .5F));
        b.box(p.x + r * .14F, p.y + .93F * r, p.z, r * 1.6F, r * .55F, r * 1.25F,
              mix(canopyMid, canopyBright, .55F * forest_noise(seed + i * 3)));
    }
}

// Rope-like roots hanging between two trunks or over the lip of a shelf.
// Only place these in the recesses outside the traversal routes.
void liana(Block &b, Vec3 a, Vec3 end, float sag, unsigned seed) {
    Vec3 last = a;
    for (int j = 1; j <= 9; ++j) {
        const float t = float(j) / 9.F;
        const Vec3 p = a + (end - a) * t - up * (4.F * sag * t * (1.F - t));
        b.bar(last, p, .103F, tint(buttressBark, .76F));
        if (j % 2 == 0)
            vine(b, p, .44F + 2.84F * forest_noise(seed + j), seed + j);
        last = p;
    }
}

void spillway_ledges(Block &b) {
    // Two split ridges frame the bridge. Keep the middle clear from the
    // crest all the way out over the lower spillway and cooling basins.
    for (float side : sides) {
        const unsigned seed = side < 0 ? 733U : 513U;
        const float x = 6.8F * side, z = -39.0F, y = 8.9F + forest_noise(seed) * 1.9F;
        limestone(b, {x, y, z}, 3.96F, 4.6F, -20.F, seed, false, true);
        aguaje_palm(b, x, y, z, seed, true, .85F);
        if (b.draw)
            liana(b, {x, y + 4.5F, z}, {side * 9.54F, 15.F, -41.6F}, 1.35F, seed);
        rainforest_rosette(b, x - side * .72F, y, z + .54F, seed, 1);
        const float outX = side * 19.12F, outY = 9.5F + forest_noise(seed + 1) * 3.9F;
        limestone(b, {outX, outY, z}, 6.45F, 6.3F, -20.F, seed + 1, false, true);
        emergent_tree(b, outX, outY, z, seed + 1, true, .65F);
        limestone(b, {side * 23.2F, 7.1F, -41.8F}, 2.52F, 3.45F, -20.F, seed + 2, false, true);
        bamboo_clump(b, side * 22.66F, 7.1F, -41.8F, seed + 2, true);
        if (b.draw)
            liana(b, {outX, outY + 2.8F, z}, {side * 14.85F, 14.5F, -41.1F}, 2.3F, seed + 8);
    }
}

void intake_forest(Block &b) {
    // Below the high crossing the cut drops to a dark flooded ravine.
    // The far bank rises beyond the back rail of the crest at z=-53.5.
    b.box(0, -74, -53, 126, 54, 55, karstDark);
    b.plane(0, -19.F, -45.F, 115.F, 36.F, {.068F, .20F, .192F});
    for (unsigned i = 0; i < 96; ++i) {
        const float x = (forest_noise(i * 23U) - .5F) * 77.F;
        const float z = -27.F - forest_noise(i + 1) * 27.F;
        b.plane(x, -18.95F, z, .58F + 2.F * forest_noise(i), .14F, {.16F, .37F, .32F});
    }
    b.box(0, -20.F, -34.42F, 48.F, 21.9F, 1.68F, karstDark);
    for (int i = -6; i <= 6; ++i) {
        const unsigned k = hash(unsigned(i + 9) * 773);
        const float x = float(i) * 3.64F;
        const float y = -4.4F - 4.5F * forest_noise(k);
        limestone(b, {x, y, -35.9F}, 3.91F, 3.09F, -20.F, k, false);
        canopy_lobe(b, {x, y + .11F, -36.44F}, 1.92F, k + 1);
        vine(b, {x, y + .42F, -37.86F}, 4.6F + forest_noise(k + 2) * 2.F, k);
    }
    // The upper cascade splits into ribbons at the ridge and rejoins in the
    // concrete catchment. Spray and animated streaks use the same two chutes.
    for (float side : sides) {
        const float x = 12.F * side, y = side < 0 ? 25.F : 17.F;
        const unsigned seed = side < 0 ? 335U : 187U;
        b.box(x, -20, -41, 6.8F, y + 19.82F, 10.5F, karstDark);
        b.box(x, y - .20F, -40, 2.9F, .21F, 9.12F, {.30F, .66F, .64F});
        b.box(x, 6.52F, -35.28F, 3.6F, .28F, 1.04F, karstStone);
        b.plane(x, 6.81F, -35.28F, 3.6F, 1.04F, {.73F, .92F, .87F});
        for (int i = 0; i < 17; ++i) {
            const auto k = seed + unsigned(i) * 57;
            const auto c = mix(Color{.18F, .59F, .63F}, foam, .20F + .71F * forest_noise(k));
            const float dx = float(i - 8) * .16F;
            const float z = -35.46F - .14F * forest_noise(k + 1);
            b.quad({x + dx - .13F, 6.80F, z}, {x + dx + .13F, 6.80F, z},
                   {x + dx * .93F + .11F, y, z}, {x + dx * .93F - .11F, y, z}, mix(c, foam, .46F),
                   c);
        }
        for (float edge : sides) {
            const float x0 = x + edge * 2.62F;
            b.box(x0, -20.F, -40.70F, 2.60F, y + 20.4F, 9.86F, karstMoss);
            for (int i = 0; i < 8; ++i) {
                const unsigned k = seed + unsigned(i) * 37U + unsigned(edge > 0);
                const float h = std::lerp(7.F, y + 1.F, float(i) / 8.F);
                const float w = 1.14F + forest_noise(k) * 1.53F;
                b.box(x0, h, -36.26F, w, 1.8F + forest_noise(k + 1) * 1.4F, 2.4F,
                      mix(karstStone, karstMoss, forest_noise(k + 2)));
                if (i % 2)
                    vine(b, {x0, h + .12F, -35.09F}, 1.2F + forest_noise(k + 3) * 2.F, k);
            }
            rainforest_rosette(b, x0, y + .38F, -36.1F, seed, 1);
        }
        // The upper path exposes the back of the intake. Thin beds and
        // hanging roots interrupt the wet vertical masonry at head height.
        for (unsigned i = 0; i < 9; ++i) {
            const unsigned key = seed + i * 13;
            const float px = x + (float(i) - 4.F) * .77F;
            const float top = y - .18F - forest_noise(key) * 3.2F;
            const float edge = -45.76F - forest_noise(key + 1) * .34F;
            b.box(px, -19.F, edge + .30F, .86F, top + 19.F, .60F,
                  mix(karstDark, karstMoss, forest_noise(key + 2)));
            const float ledge = 12.4F + forest_noise(key + 3) * 2.4F;
            b.box(px, ledge - .31F, edge + .06F, .98F, .31F, .57F, karstMoss);
            vine(b, {px, ledge, edge - .22F}, 1.6F + forest_noise(key + 4) * 2.8F, key);
            if (i % 3 == 1) {
                b.bar({px, ledge, edge}, {px + .09F, ledge + .54F, edge - .14F}, .095F,
                      bromeliadRosette);
                b.box(px + .09F, ledge + .50F, edge - .14F, .17F, .21F, .17F, bromeliadBract);
            }
        }
    }
    for (float x : {-21.F, -17.F, -5.8F, 5.8F, 17.F, 21.F}) {
        const unsigned k = hash(unsigned(x + 35.F) * 53U);
        b.box(x, -20.F, -36.3F, 4.22F, 26.93F, 2.F, karstDark);
        canopy_lobe(b, {x, 7.5F, -35.8F}, 1.65F, k + 1);
        for (int j = -2; j <= 2; ++j) {
            const auto key = k + unsigned(j + 2);
            const float px = x + float(j) * .81F;
            const float dy = .2F + forest_noise(key);
            b.box(px, 6.51F, -35.22F, 1.F, dy + .13F, 1.13F, karstMoss);
            if (j % 2)
                rainforest_rosette(b, px, 6.62F + dy, -35.1F, key, int(key % 4));
            vine(b, {px, 6.65F, -34.72F}, .45F + forest_noise(key + 1) * 1.52F, key);
        }
    }
    // Dense undergrowth at the crest, a band of hanging vines, then the
    // taller trunks. Keep gaps between the crowns for the storm skyline.
    for (int i = -9; i <= 9; ++i) {
        const auto k = hash(unsigned(i + 13) * 731U);
        const float x = 4.26F * float(i);
        const float z = -58.9F - 1.34F * forest_noise(k + 1);
        const float y = 10.9F + forest_noise(k) * 5.2F;
        limestone(b, {x, y, z}, 5.82F, 4.3F, -20.F, k, false);
        if (i % 3 == 0)
            understory_tree(b, x, y, z, k, false);
        else if ((i + 9) % 4 == 1)
            bamboo_clump(b, x, y, z, k, false);
        const auto ledge = Vec3{x, y + .15F, z + 1.12F};
        canopy_lobe(b, ledge, 1.85F, k);
        for (int j = -1; j <= 1; ++j) {
            const auto key = k + unsigned(j + 1) * 31;
            const auto p = ledge + Vec3{float(j) * 1.08F, .14F, 1.35F};
            vine(b, p, 1.F + forest_noise(key) * 4.F, key);
            if (j == 0)
                rainforest_rosette(b, x, y + 1.48F, ledge.z + 1.F, key, int(key % 3));
        }
    }
    for (int i = -6; i <= 6; ++i) {
        const auto k = hash(unsigned(i + 11) * 113);
        const float x = float(i) * 9.F, z = -67.F - forest_noise(k + 1) * 3.5F,
                    y = 18.F + 11.F * forest_noise(k) + 7.F * std::sin(x * .15F);
        limestone(b, {x, y, z}, 12.F, 10.F, -20.F, k);
        if (i % 2)
            emergent_tree(b, x, y, z, k, false, 1.2F);
    }
}

void flank_forest(Block &b, float side) {
    const unsigned seed = side < 0 ? 1381U : 312U;
    b.box(side * 42.F, -74.F, 0, 32.F, 70.5F, 57.F, karstDark);
    for (int i = -4; i <= 4; ++i) {
        const auto k = hash(seed + unsigned(i + 7) * 19);
        const float z = float(i) * 7.F, y = 5.F + forest_noise(k) * 10.F;
        limestone(b, {side * 59.F, y, z}, 6.5F, 7.3F, -71.F, k, false);
        if (i % 3)
            emergent_tree(b, side * 59.F, y, z, k, false, 1.19F);
        else
            aguaje_palm(b, side * 59.F, y, z, k, false, 1.12F);
        understory_tree(b, side * 56.F, -3.5F, z, k + 1, false);
    }
    // The approach cuts across a fold in the hillside. Stagger the roots
    // uphill so the slope gets windows onto the valley between the trees.
    for (int i = 0; i < 5; ++i) {
        const unsigned k = hash(seed + unsigned(i) * 223);
        const float z = -32.6F - 5.6F * float(i);
        const float x = side * (i < 3 ? 36.9F : 39.2F);
        const float y = 3.1F + 2.2F * float(i) + 2.6F * forest_noise(k);
        limestone(b, {x, y, z}, 5.28F, 6.2F, -20.F, k, false);
        if (i % 2)
            aguaje_palm(b, x, y, z, k, false, .86F);
        else
            understory_tree(b, x, y, z, k, false);
        const auto root = Vec3{x - side * 1.12F, y, z};
        canopy_lobe(b, root, 1.9F, k);
        for (int j = -1; j <= 1; ++j) {
            const Vec3 p = root + Vec3{-side * 1.71F, .12F, float(j) * 1.08F};
            vine(b, p, 1.68F + forest_noise(k + j) * 3.4F, k + j);
        }
        const Vec3 high{side * 46.1F, y + 4.1F, z - 1.7F};
        limestone(b, high, 8.3F, 7.5F, -20.F, k + 1, false);
        if (i % 2 == 0) {
            emergent_tree(b, high.x, high.y, high.z, k + 1, false, 1.15F);
            liana(b, {x, y + 3.F, z}, high + up * 5.F, 3.8F, k + 2);
        }
    }
    for (float end : sides) {
        // Round the compound edges into small headlands. Keep the ledge narrow
        // near the cable so the drop is still visible down the south walkway.
        for (int i = end < 0 ? 2 : 0; i < 7; ++i) {
            const auto k = hash(seed + unsigned(i + 1) * 339U + unsigned(end > 0) * 613U);
            const float x = side * (30.4F + 3.8F * float(i));
            // Pull the first south headland seaward so the crown frames the
            // upper deck without growing over the approach.
            const float reach = end > 0 && i == 0 ? 33.7F : 29.7F;
            const float z = end * (reach + forest_noise(k) * 2.9F),
                        y = 1.F + forest_noise(k + 1) * 5.F;
            limestone(b, {x, y, z}, 4.3F, 4.F, -71.F, k, false);
            if (i >= 3 && (i + int(side > 0)) % 3 == 0)
                emergent_tree(b, x, y, z, k, false, 1.F + .16F * forest_noise(k + 2));
            else if (i % 2)
                aguaje_palm(b, x, y, z, k, false);
            else
                understory_tree(b, x, y, z, k, false);
            for (int j = 0; j < 2; ++j) {
                const float dx = 1.F * float(j) - .5F;
                canopy_lobe(b, {x + dx, y + .25F, z - end * .92F},
                            1.38F + forest_noise(k + j) * .73F, k + j);
            }
            if (i == 2)
                bamboo_clump(b, x - side * .91F, y - .26F, z + end * .62F, k, false);
            const float edge = 26.5F * end;
            b.box(x, -3.5F, edge, 4.4F, 7.98F, 2.4F, karstMoss);
            for (int j = -1; j <= 1; ++j) {
                const auto key = k + unsigned(j + 1) * 39;
                const float px = x + float(j) * 1.34F;
                const float top = 4.49F + .93F * forest_noise(key);
                b.box(px, 4.14F, edge, 1.60F, top - 4.14F, 1.74F, canopyShadow);
                if (j != 0)
                    rainforest_rosette(b, px, top, edge, key, int(key % 4U));
                vine(b, {px, 4.45F, edge - end * 1.21F}, .53F + 1.7F * forest_noise(key + 1), key);
            }
        }
    }
}

void gorge(Block &b) {
    // Keep a shadowed recess behind the cantilevers; narrow shelves of trees
    // descend the cliff toward the bends of the river far below the dish.
    b.box(0, -74.F, -9.F, 57.F, 71.3F, 53.F, karstDark);
    for (int i = -7; i <= 7; ++i) {
        const auto k = hash(unsigned(i + 47) * 97);
        const float x = 3.95F * float(i), z = 17.1F + 2.F * forest_noise(k);
        limestone(b, {x, -3.65F, z}, 5.8F, 6.F, -74.F, k, false);
        // The floor of the lower maintenance walk is at -6.5m. Keep the
        // tallest palm fans below the open span, including their lifted tips.
        const float shelf = -21.F - forest_noise(k + 3) * 9.F;
        limestone(b, {x, shelf, z + 6.F}, 4.25F, 7.F, -74.F, k + 1, false);
        if (i % 3 == 0)
            aguaje_palm(b, x, shelf, z + 6.F, k, false, .85F);
        else
            understory_tree(b, x, shelf, z + 6.F, k, false);
        canopy_lobe(b, {x, shelf + .15F, z + 7.2F}, 2.2F, k);
        vine(b, {x, shelf + .37F, z + 8.42F}, 3.1F + forest_noise(k + 2) * 5.F, k);
    }
    b.plane(0, -74.F, 0, 1160.F, 1160.F, canopyShadow);
    const auto bend = [](float x) {
        return 103.F + 28.F * std::sin(.028F * x) + 11.F * std::sin(.055F * x + .40F);
    };
    const auto first = b.draw->vertices.size();
    for (int i = -32; i < 32; ++i) {
        const float a = float(i) * 8.F, d = a + 8.F;
        const float wa = 16.F + 6.F * std::sin(.045F * a), wd = 16.F + 6.F * std::sin(.045F * d);
        for (float s : sides) {
            const float z0 = bend(a) + s * wa, z1 = bend(d) + s * wd;
            const Vec3 bank0{a, -68.F, z0}, bank1{d, -68.F, z1};
            const Vec3 middle0{a, -68.F, bend(a)}, middle1{d, -68.F, bend(d)};
            constexpr Color shallows{.30F, .64F, .52F}, deep{.07F, .33F, .34F};
            if (s > 0)
                b.quad(bank0, bank1, middle1, middle0, shallows, deep);
            else
                b.quad(bank1, bank0, middle0, middle1, shallows, deep);
        }
    }
    const auto current = birch::encode_liquid_face(up, {.62F, .35F, .15F});
    for (auto i = first; i < b.draw->vertices.size(); ++i)
        b.draw->vertices[i].normal = current;
    for (int i = -18; i <= 18; ++i) {
        const unsigned k = hash(unsigned(i + 27) * 19U);
        const float x = float(i) * 11.F, z = bend(x), w = 16.F + 6.F * std::sin(.045F * x);
        for (float s : sides) {
            const auto key = k + unsigned(s > 0) * 23U;
            const float r = 6.F + forest_noise(key) * 4.F;
            const float cz = z + s * (w + 5.F);
            b.box(x, -74, cz, 13.F, 6.F + forest_noise(key + 1) * 3.5F, r * 1.5F,
                  mix(marshMoss, bankClay, forest_noise(key + 3)));
            b.box(x, -68.F + forest_noise(key + 1) * 3.5F, cz, 1.6F * r, .47F * r, r * 1.28F,
                  canopyMid);
            b.plane(x, -67.93F, z + s * (w - 6.F), 1.F + r * .63F, .4F, {.56F, .86F, .79F});
        }
    }
    // The cable terminates at the lower transfer house instead of disappearing
    // into the valley floor. Its only light is a red obstruction beacon.
    limestone(b, {88, -50, 142}, 19, 16, -75.F, 403U, false);
    b.box(88, -50, 142, 11, 1.2F, 10, bunkerConcrete);
    for (float sx : sides)
        for (float sz : sides)
            b.box(88 + sx * 4.5F, -48.8F, 142 + sz * 3.7F, .58F, 7.5F, .58F, iron);
    b.box(88, -42.65F, 142, 9.8F, 1.22F, 1.2F, coal);
    b.box(88, -41.5F, 142, 11, .60F, 10, telemetryAmber);
    b.box(88, -40.91F, 142, 11.6F, .38F, 10.6F, coal);
    b.bar({91, -40.6F, 144}, {91, -34, 144}, .48F, iron);
    b.bulb({91, -33.92F, 144}, vermilion, .56F, 0.F, Block::Kind::beacon);
}

void cordillera(Block &b) {
    // Three scales of relief. Leave a low notch down the river, flanked by
    // high green stacks, to open up the view of the storm front from the pier.
    for (int belt = 0; belt < 2; ++belt) {
        constexpr int count = 173;
        std::array<Vec3, 4> prev{};
        for (int i = 0; i <= count; ++i) {
            const int j = i % count;
            const unsigned seed = unsigned(j * 337 + belt * 71);
            const float a = float(j) * 2.F * std::numbers::pi_v<float> / count;
            const auto axis = radial(a);
            const float fold = std::sin(5.F * a + 1.4F * belt) + .48F * std::sin(11.F * a) +
                               .28F * std::sin(29.F * a);
            const float radius = 236.F + 176.F * belt + fold * 21.F + 31.F * forest_noise(seed);
            const float h = 93.F + 84.F * belt + 35.F * fold + 37.F * forest_noise(seed + 3) -
                            47.F * std::max(0.F, axis.z);
            const auto col = mix(Color{.105F, .26F, .24F}, Color{.25F, .40F, .42F},
                                 float(belt) * .40F + forest_noise(seed + 6) * .42F);
            const auto base = axis * radius;
            const std::array<Vec3, 4> section{base * (axis.z > .46F ? .77F : .55F) - up * 76.F,
                                              base * .84F + up * (h * .48F),
                                              base * .94F + up * (h * .81F), base + up * h};
            if (i) {
                for (int t = 0; t < 3; ++t)
                    b.quad(prev[t], section[t], section[t + 1], prev[t + 1],
                           tint(col, .73F + .10F * t), tint(col, .95F + .08F * t));
            }
            prev = section;
        }
    }
    for (int i = 0; i < 34; ++i) {
        const unsigned seed = hash(unsigned(i + 1) * 193U);
        const auto axis = radial(float(i) * 6.2831853F / 34.F);
        const float radius = 100.F + forest_noise(seed) * 46.F + (axis.z > .35F ? 108.F : 0.F);
        const float y = 21.F + forest_noise(seed + 41) * 51.F + 15.F * std::sin(float(i) * 1.7F);
        const float size = 22.F + forest_noise(seed + 17) * 17.F;
        limestone(b, axis * radius + up * y, size, size * .92F, -75.F, seed);
    }
    // Buttresses along the gorge frame the lower station while clearing the
    // diagonal span of the suspended cable.
    for (float s : sides) {
        for (int i = 0; i < 10; ++i) {
            const auto seed = hash(unsigned(i + 7) * 117U + unsigned(s > 0) * 371U);
            const float z = float(i) * 16.F + 24.F;
            const float x = s * (70.F + z * .41F + forest_noise(seed) * 12.F);
            const float y = -22.F + forest_noise(seed + 1) * 63.F;
            const float r = 19.F + forest_noise(seed + 2) * 8.F;
            limestone(b, {x, y, z}, r, r * .88F, -75.F, seed);
        }
    }
    limestone(b, {-94.F, 8.F, 138.F}, 23.F, 28.F, -75.F, 271U);
    limestone(b, {86.F, 2.F, 170.F}, 16.F, 21.F, -75.F, 197U);
    limestone(b, {112.F, 46.F, -124.F}, 42.F, 38.F, -75.F, 79U);
    limestone(b, {-118.F, 55.F, -108.F}, 33.F, 36.F, -75.F, 113U);
}
