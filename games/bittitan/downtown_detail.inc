// Included in city.cpp beside the block builder. This is baked into the same culled
// terrain sections as the supporting architecture. No new bodies or per-frame work.
enum class Quarter { citadel, rail, exchange, market, foundry };

struct HallStyle {
    Quarter quarter;
    Color wall, trim, stripe, glazing;
};

HallStyle hall_style(float z, unsigned seed, Color accent) {
    const float variation = .91F + .03F * (hash(seed) % 6);
    if (z < -1.5F * block)
        return {Quarter::citadel, tint(chalk, variation), iron, amber, {.45F, .69F, .75F}};
    if (z < -half)
        return {Quarter::rail, tint(stone, variation), chalk, accent, {.40F, .69F, .83F}};
    if (z < half)
        return {Quarter::exchange,
                tint({.43F, .52F, .59F}, variation),
                foam,
                accent,
                {.57F, .77F, .83F}};
    if (z < 1.5F * block)
        return {Quarter::market,
                tint({.76F, .51F, .36F}, variation),
                chalk,
                seed % 2 ? vermilion : mint,
                {1.F, .67F, .32F}};
    return {
        Quarter::foundry, tint({.36F, .42F, .45F}, variation), coal, vermilion, {.99F, .54F, .13F}};
}

// Square housings with stepped blades and a contrasting hub, readable from the air.
void fan_bank(Block &b, float x, float y, float z, Color trim) {
    b.box(x, y, z, 5.6F, .23F, 2.8F, iron);
    for (float s : {-1.F, 1.F}) {
        const float cx = x + s * 1.36F;
        b.box(cx, y + .23F, z, 2.48F, .08F, 2.48F, stone);
        b.box(cx, y + .31F, z, 2.18F, .06F, 2.18F, coal);
        for (float t : {-1.F, 1.F}) {
            b.box(cx + t * .60F, y + .37F, z + t * .21F, .78F, .06F, .39F, iron);
            b.box(cx - t * .21F, y + .37F, z + t * .60F, .39F, .06F, .78F, iron);
        }
        b.box(cx, y + .37F, z, .48F, .11F, .48F, trim);
    }
}

void stair_treads(Block &b, float x, float z0, float z1, float a, float c, float width,
                  Color edge) {
    const int steps = std::max(2, int(std::abs(z1 - z0) * 1.75F));
    const float rise = std::abs(c - a) / steps;
    for (int i = 0; i < steps; ++i) {
        const float t = (i + .5F) / steps;
        const float y = std::lerp(a, c, t);
        b.box(x, y - rise * .55F, std::lerp(z0, z1, t), width, rise * .89F,
              std::abs(z1 - z0) / steps, i % 5 ? stone : chalk);
    }
    for (float s : {-1.F, 1.F}) {
        const float px = x + s * (width * .5F - .12F);
        b.bar({px, a + .08F, z0}, {px, c + .08F, z1}, .16F, edge);
    }
}

// Local street coordinates. Forward is distance out from the intersection.
// Pavement stops at the cuts and ramps instead of bridging them with a flat quad.
void approach(Block &b, float x, float y, float z, Vec3 dir, float start, float end, Color accent) {
    if (end <= start)
        return;
    const auto across = cross(dir, up);
    const auto at = [&](float u, float v) { return Vec3{x, y, z} + dir * v + across * u; };
    auto paint = [&](float u, float v, float w, float d, float lift, Color color) {
        const auto p = at(u, v);
        b.plane(p.x, y + lift, p.z, dir.x ? d : w, dir.x ? w : d, color);
    };
    const float length = end - start, mid = (start + end) * .5F;
    paint(0, mid, 22.F, length, .014F, tint(asphalt, .85F));
    for (float s : {-1.F, 1.F}) {
        paint(s * .24F, mid, .14F, length, .029F, amber);
        paint(s * 10.32F, mid, .22F, length, .031F, chalk);
        paint(s * 11.42F, mid, 1.14F, length, .026F, iron);
        for (float v = start + 7.F; v + 2.F < end; v += 8.F)
            paint(s * 5.48F, v, .24F, 3.38F, .034F, chalk);
        // Separate curb stones, drainage slots, sidewalk paving and tactile edging.
        const int slabs = std::max(1, int(length / 4.F));
        const float pitch = length / slabs;
        for (int i = 0; i < slabs; ++i) {
            const float v = start + pitch * (i + .5F);
            const auto p = at(s * 11.39F, v);
            const float d = pitch - .08F;
            b.box(p.x, y + .026F, p.z, dir.x ? d : .61F, .12F, dir.x ? .61F : d,
                  i % 4 ? stone : chalk);
            paint(s * 14.F, v, 4.56F, d, .058F, tint(stone, i % 3 ? .87F : .81F));
            if (i % 4 == 1) {
                paint(s * 10.8F, v, .43F, 1.83F, .04F, coal);
                for (int k = -2; k <= 2; ++k)
                    paint(s * 10.8F, v + k * .32F, .41F, .12F, .055F, stone);
            }
        }
        paint(s * 12.38F, mid, .24F, length, .074F, accent);
        if (start < 13.F && length > 7.F) {
            paint(s * 5.28F, start + 4.44F, 9.5F, .41F, .04F, chalk);
            for (int k = 0; k < 7; ++k)
                paint(s * (1.02F + k * 1.42F), start + 1.86F, .77F, 3.25F, .047F, chalk);
        }
    }
}

void street_signal(Block &b, float x, float y, float z, float sx, float sz, Color accent) {
    // Keep masts in the curb strip. Signals and lanterns hang above the running line.
    const float u = x + sx * 12.55F, v = z + sz * 12.55F;
    b.box(u, y, v, .64F, .67F, .64F, iron);
    b.box(u, y + .67F, v, .28F, 7.82F, .28F, coal);
    b.box(u, y + 1.12F, v, .33F, .52F, .33F, amber);
    b.box(u - sx * 2.39F, y + 7.84F, v, 5.14F, .28F, .35F, iron);
    b.box(u, y + 8.14F, v + sz * 1.59F, .46F, .35F, 3.48F, iron);
    b.box(u, y + 8.02F, v + sz * 2.93F, .83F, .25F, 1.68F, foam);
    b.bulb({u, y + 7.93F, v + sz * 2.95F}, mix(accent, foam, .62F), .94F, 19.F,
           Block::Kind::street);
    const float t = u - sx * 4.53F;
    b.box(t, y + 5.82F, v, .82F, 2.03F, .52F, coal);
    const int active = sx == sz ? 0 : 2;
    for (int i = 0; i < 3; ++i) {
        const float a = y + 5.98F + i * .62F;
        const auto lamp = i == 0 ? mint : vermilion;
        b.box(t, a, v, .47F, .41F, .63F, active == i ? lamp : iron);
        b.box(t, a + .41F, v, .61F, .1F, .88F, coal);
        if (i == active)
            b.glow({t, a + .2F, v + sz * .34F}, north * sz, .46F, .41F, lamp);
    }
    // Stepped district pennant, visible from either direction of travel.
    b.box(u + sx * .94F, y + 3.4F, v, 1.68F, 4.26F, .18F, iron);
    for (int i = -2; i <= 2; ++i) {
        const float offset = std::abs(i) * .31F;
        b.box(u + sx * .94F + i * .31F, y + 4.35F + offset, v, .31F, 2.22F, .23F, accent);
        b.box(u + sx * .94F + i * .31F, y + 3.81F + offset, v, .31F, .31F, .23F, foam);
    }
}

void terrace_wall(Block &b, float a, float c, float y, float z, float h, Color accent) {
    const float width = c - a;
    Facade f{b, {(a + c) * .5F, y, z}, north, width};
    f.relief(0, 0, width, .46F, .22F, iron);
    f.relief(0, h - .29F, width, .29F, .28F, chalk);
    const int bays = std::max(1, int(width / 7.F));
    const float pitch = width / bays;
    for (int i = 0; i < bays; ++i) {
        const float u = (i + .5F) * pitch - width * .5F;
        f.relief(u, .56F, pitch - .41F, h * .34F, .06F, tint(iron, 1.37F));
        f.relief(u, h * .71F, pitch - .41F, h * .15F, .07F, iron);
        f.relief(u - pitch * .5F, .25F, .32F, h - .42F, .2F, stone);
        if (i % 3 == 0)
            f.relief(u, h * .76F, pitch * .54F, .14F, .13F, accent);
    }
}

void streets(Block &b, int ix, int iz, float x, float y, float z, float x0, float x1, float z0,
             float z1, Color accent) {
    if (iz > -2) {
        const float a = row_grade(iz - 1);
        terrace_wall(b, x0, x - 13.F, y, z0 + .6F, a - y, accent);
        terrace_wall(b, x + 13.F, x1, y, z0 + .6F, a - y, accent);
        for (float s : {-1.F, 1.F}) {
            stair_treads(b, x + s * 48.F, z0, z0 + 14.F, a, y, 5.6F, accent);
            for (float offset : {.26F, 5.6F, 11.45F}) {
                const float at = x + s * offset;
                b.bar({at, a + .03F, z0}, {at, y + .03F, z0 + 24.F}, .16F,
                      offset < 1.F ? amber : chalk);
            }
        }
    }
    if (ix == 0 && (iz == -2 || iz == 0))
        return;
    const float start = iz == 2 ? 13.5F : 11.F;
    approach(b, x, y, z, -north, start, z - z0 - (iz == -2 ? 0.F : 24.F), accent);
    approach(b, x, y, z, north, start, z1 - z, accent);
    if (iz != 2) {
        b.plane(x, y + .014F, z, 22, 22, tint(asphalt, .85F));
        approach(b, x, y, z, -east, 11.F, x - x0, accent);
        approach(b, x, y, z, east, 11.F, x1 - x, accent);
        for (float s : {-1.F, 1.F})
            street_signal(b, x, y, z, s, s, accent);
    }
}

// Framed floor inlays in the Citadel and the station. The stepped corners are
// built to the same square module as the light coffers overhead.
void court(Block &b, float x, float y, float z, Color accent) {
    for (float s : {-1.F, 1.F}) {
        for (int j = 0; j < 3; ++j) {
            const float offset = 4.32F + .51F * j;
            b.plane(x + s * offset, y, z, .42F, 6.4F - j * .93F, j == 1 ? accent : iron);
            b.plane(x, y, z + s * offset, 6.4F - j * .93F, .42F, j == 1 ? accent : iron);
        }
        for (float t : {-1.F, 1.F}) {
            for (int i = 0; i < 4; ++i)
                b.plane(x + s * (3.14F + .51F * i), y + .012F, z + t * (4.67F - .51F * i), .54F,
                        .54F, iron);
            for (int i = 0; i < 7; ++i)
                b.plane(x + s * (8.18F + 3.7F * i), y, z + t * 5.86F, 3.51F, .51F, accent);
        }
    }
}

// A planting trough built from stepped, overlapping leaf clusters.
void planter(const Facade &f, float x, float y, float width, unsigned seed) {
    f.solid(x, y, width, .41F, .38F, .76F, iron);
    f.solid(x, y + .33F, width + .12F, .13F, .39F, .84F, chalk);
    const int count = std::max(3, int(width / .73F));
    const float pitch = (width - .14F) / count;
    for (int i = 0; i < count; ++i) {
        const auto n = hash(seed + i);
        const float u = x + (i - (count - 1) * .5F) * pitch;
        const float h = .2F + .09F * (n % 5);
        const auto leaf = mix(pine, {.56F, .72F, .25F}, .1F * ((n >> 5) % 8));
        f.solid(u, y + .46F, pitch, h, .38F, .66F, leaf);
        if (n % 3)
            f.solid(u + .06F, y + .46F + h, pitch * .62F, .17F, .33F, .45F,
                    n % 7 ? tint(leaf, 1.18F) : vermilion);
    }
}

void tower_front(const Facade &f, int bays, float pitch, float height, Color accent, Color frame,
                 unsigned seed, bool beacon) {
    for (int i = 0; i < bays; ++i) {
        const float u = (i - (bays - 1) * .5F) * pitch;
        f.relief(u, .1F, pitch - .18F, .37F, .22F, iron);
        f.relief(u, .47F, .16F, 3.4F, .17F, coal);
        f.relief(u, 3.02F, pitch - .3F, .14F, .19F, coal);
        f.relief(u, 3.83F, pitch - .14F, .27F, .52F, (i + seed) % 3 ? frame : accent);
        if ((seed + i) % 3 == 0)
            planter(f, u, 0, pitch * .72F, seed + i);
        if (i) {
            const float post = u - pitch * .5F;
            f.relief(post, 0, .44F, 4.2F, .33F, frame);
            if (beacon || (i + seed) % 2)
                f.relief(post, 5.25F, beacon ? .48F : .27F, height - 5.25F, .41F, frame);
        }
    }
    for (float v = 5.38F; v < height - 1.F; v += 18.F) {
        f.relief(0, v, f.width - .28F, .54F, .48F, iron);
        f.relief(0, v + .38F, f.width - .2F, .16F, .55F, beacon ? amber : frame);
    }
    for (float s : {-1.F, 1.F}) {
        const float edge = s * (f.width * .5F - 1.04F);
        f.relief(edge, 0, 1.48F, 4.23F, .45F, iron);
        for (int i = 0; i < 4; ++i)
            f.relief(edge, .52F + i * .39F, 1.19F, .14F, .52F, stone);
    }
}

void tower_roof(Block &b, float x, float y, float z, float w, float d, int floors, bool beacon,
                Color accent) {
    const bool tall = floors >= 12;
    const float cx = tall ? x : x + w * .16F, cz = tall ? z : z + d * .15F;
    const float scale = tall ? .62F : .28F;
    const float h = beacon ? 18.F : tall ? 7.F : 2.8F;
    for (auto n : {east, -east, north, -north}) {
        const float width = (n.x ? d : w) * scale;
        Facade f{b, Vec3{cx, y, cz} + n * ((n.x ? w : d) * scale * .5F), n, width};
        f.relief(0, .25F, width, .42F, .29F, iron);
        f.relief(0, h - .55F, width, .52F, .34F, accent);
        for (int i = -3; i <= 3; ++i)
            f.relief(width * i / 7.5F, .67F, width * .0625F, h - 1.22F, .25F,
                     beacon ? foam : stone);
        b.glow(f.at(0, h - .29F, .38F), n, width, .22F, accent);
    }
    for (float s : {-1.F, 1.F}) {
        fan_bank(b, x + s * 7.F, y, z - d * .407F, accent);
        b.box(x + s * 10.F, y, z - d * .35F, .57F, .18F, d * .16F, iron);
        b.box(x, y, z + s * (d * .5F - .36F), w - .4F, .13F, .55F, chalk);
        if (beacon)
            for (int i = 0; i < 4; ++i)
                b.box(x + s * w * .18F, y + h + 1.F + i * 2.4F, z, 1.35F, .62F, 1.35F,
                      i % 2 ? vermilion : foam);
    }
    b.box(x, y, z - d * .43F, 20.F, .16F, .51F, stone);
}

void door_frame(const Facade &f, float width, float height, Color stripe) {
    for (float s : {-1.F, 1.F}) {
        const float j = s * (width * .5F + .31F);
        f.relief(j, 0, .62F, height, .22F, coal);
        f.relief(j, .13F, .31F, height - .13F, .29F, stripe);
        f.relief(j, .15F, .51F, .92F, .33F, iron);
        f.relief(j, 1.28F, .19F, .49F, .32F, foam);
    }
    f.relief(0, height, width + 1.24F, .4F, .29F, coal);
    f.relief(0, height + .09F, width * .73F, .17F, .33F, foam);
    f.b.glow(f.at(0, height + .18F, .35F), f.normal, width * .73F, .17F, stripe);
}

void hall_front(const Facade &f, float doorW, float doorH, float height, const HallStyle &style,
                unsigned seed) {
    door_frame(f, doorW, doorH, style.stripe);
    const float run = (f.width - doorW) * .5F - 1.54F;
    const int count = std::max(1, int(run / 5.F));
    const float pitch = run / count;
    for (float s : {-1.F, 1.F}) {
        const float edge = s * (f.width * .5F - .37F);
        f.relief(edge, 0, .72F, height, .28F, style.trim);
        f.relief(edge, .21F, .39F, 3.69F, .34F, iron);
        f.relief(edge, 4.98F, .38F, height - 5.24F, .33F, style.stripe);
        for (int i = 0; i < count; ++i) {
            const float u = s * (doorW * .5F + .74F + pitch * (i + .5F));
            const float w = pitch - .32F;
            f.relief(u, .06F, w, .43F, .22F, iron);
            f.relief(u, .5F, w, 3.3F, .07F, coal);
            if (style.quarter == Quarter::foundry || (i + seed) % 5 == 0) {
                // Ribbed roll-up shutters with recessed kick plates.
                for (int row = 0; row < 7; ++row)
                    f.relief(u, .58F + row * .45F, w - .33F, .37F, .14F,
                             row == 4 ? style.stripe : tint(iron, 1.3F));
                f.relief(u, .78F, .91F, .15F, .22F, coal);
            } else if (style.quarter == Quarter::citadel) {
                for (int j = -1; j <= 1; ++j)
                    f.relief(u + j * w * .29F, .56F, w * .21F, 3.23F, .39F, chalk);
                f.relief(u, 3.7F, w, .31F, .46F, style.trim);
            } else {
                f.pane(u, .67F, w - .31F, 2.91F, .09F, glass, style.glazing);
                f.relief(u, .57F, .14F, 3.12F, .18F, iron);
                f.relief(u, 2.94F, w - .18F, .14F, .2F, iron);
                f.b.window(f.at(u, 1.84F, .12F), f.normal, w - .46F, 2.16F, seed, i);
                if (style.quarter == Quarter::market) {
                    for (int j = -2; j <= 2; ++j)
                        f.solid(u + j * w / 5.F, 3.44F, w / 5.F, j % 2 ? .46F : .61F, .39F, .78F,
                                j % 2 ? chalk : style.stripe);
                    f.relief(u, .57F, w, .54F, .4F, style.trim);
                    for (int j = -1; j <= 1; ++j)
                        f.relief(u + w * j * .29F, 1.11F, w * .25F, .32F + .16F * (j == 0), .33F,
                                 j < 0 ? amber
                                 : j   ? vermilion
                                       : pine);
                } else if ((seed + i) % 3 == 1) {
                    planter(f, u, 0, w * .76F, seed + i);
                }
            }
            f.relief(u - s * pitch * .5F, 0, .24F, 4.1F, .27F, style.trim);
        }
    }
    f.relief(0, height - .44F, f.width, .4F, .32F, style.trim);
    if (doorH < 5.F) {
        f.relief(0, 4.72F, f.width, .38F, .28F, iron);
        // A built-up keystone with a different skyline on each type of hall.
        for (int i = -2; i <= 2; ++i) {
            const float h = .38F + .22F * (2 - std::abs(i));
            f.relief(i * .61F, 4.67F, .55F, h, .39F, i % 2 ? style.trim : style.stripe);
        }
    }
}

void hall_lining(const Facade &f, float doorW, float doorH, float height, const HallStyle &style) {
    door_frame(f, doorW, doorH, style.stripe);
    const float span = (f.width - doorW) * .5F - 1.49F;
    for (float s : {-1.F, 1.F}) {
        const float u = s * (doorW * .5F + .7F + span * .5F);
        f.relief(u, 0, span, .48F, .1F, coal);
        f.relief(u, 1.24F, span, .31F, .07F, style.stripe);
        f.relief(u, 3.61F, span, .23F, .14F, iron);
        const int panels = std::max(1, int(span / 4.F));
        for (int i = 0; i < panels; ++i) {
            const float p = u + ((i + .5F) / panels - .5F) * span;
            f.relief(p, 3.88F, .33F, height - 4.F, .19F, style.trim);
            f.pane(p, 1.83F, span / panels - .26F, 1.5F, .05F, iron, glass);
            f.relief(p, 3.12F, span / panels - .44F, .13F, .11F, stone);
        }
    }
    f.relief(0, height - .53F, f.width - 1.4F, .48F, .26F, coal);
}

void hall_fittings(Block &b, float x, float y, float z, float w, float d, float span,
                   const HallStyle &style) {
    for (float s : {-1.F, 1.F}) {
        const float u = x + s * .15F * w, v = z + s * .12F * d;
        // The baffles become double-sided equipment racks. Keep their cover height.
        b.box(u, y + 2.56F, v, span + .06F, .19F, .72F, style.stripe);
        for (float t : {-1.F, 1.F}) {
            Facade f{b, {u, y, v + t * .275F}, north * t, span};
            f.relief(0, .23F, span - .42F, 2.13F, .07F, coal);
            for (int i : {-1, 0, 1}) {
                const float at = i * span * .30F;
                f.relief(at, .37F, span * .27F, 1.85F, .12F, iron);
                f.relief(at, 1.73F, span * .22F, .21F, .15F, i ? glass : style.stripe);
                f.relief(at, .55F, span * .22F, .12F, .15F, coal);
            }
        }
        b.box(x + s * .88F, y + .08F, z, .22F, 1.21F, 3.65F, style.trim);
        b.box(x, y + .81F, z + s * 1.81F, 1.32F, .21F, .09F, style.stripe);
        b.plane(x, y + .049F, z + s * 1.76F, w - 1.5F, .19F, style.stripe);
        b.plane(x + s * 1.73F, y + .054F, z, .18F, d - 1.5F, chalk);
        for (int j = -1; j <= 1; ++j) {
            const float at = x + s * w * .24F + j * 1.47F;
            b.plane(at, y + .05F, z, .13F, d - 1.5F, iron);
        }
    }
    b.box(x, y + 1.25F, z, 1.36F, .06F, 2.94F, iron);
}

void hall_roof(Block &b, float x, float y, float z, float w, float d, const HallStyle &style,
               unsigned seed) {
    // Keep the west stair slot, central crossings and bridge approaches clear.
    for (float s : {-1.F, 1.F}) {
        const float v = z + s * (d * .5F - .28F);
        const float wing = (w - 4.6F) * .5F;
        for (float t : {-1.F, 1.F}) {
            const float u = x + t * (wing + 4.6F) * .5F;
            b.box(u, y + 1.08F, v, wing, .12F, .68F, style.trim);
            b.box(u, y + .27F, v, wing - .22F, .24F, .61F, style.stripe);
        }
        b.plane(x + 1.9F, y + .025F, z + s * 2.19F, w - 5.25F, .19F, iron);
        b.plane(x + s * 2.19F, y + .031F, z, .19F, d - 1.14F, style.stripe);
        b.box(x + s * (w * .5F - .28F), y + .72F, z + 2.72F, .64F, .33F, .67F, foam);
    }
    const float u = x + w * .26F, v = z + d * .5F - 2.59F;
    fan_bank(b, u, y, v, style.stripe);
    for (float t : {-1.F, 1.F})
        b.box(u + t * .51F, y, z, .32F, .12F, d - 5.F, stone);
    const Facade planterWall{b, {x, y, z - d * .5F + .56F}, north, w};
    if (style.quarter == Quarter::market || style.quarter == Quarter::exchange)
        planter(planterWall, -w * .25F, 0, w * .28F, seed);
    else
        fan_bank(b, u, y, z - d * .5F + 2.59F, style.trim);
}

void bridge_detail(Block &b, Vec3 mid, float width, float span, bool alongX, Color accent) {
    const auto axis = alongX ? east : north;
    const auto side = alongX ? north : east;
    for (float s : {-1.F, 1.F}) {
        Facade f{b, mid + side * (s * width * .5F), side * s, span};
        f.relief(0, -.48F, span, .19F, .12F, coal);
        f.relief(0, .91F, span, .16F, .09F, accent);
        const int bays = std::max(2, int(span / 3.F));
        const float pitch = span / bays;
        for (int i = 0; i < bays; ++i) {
            const float u = (i + .5F) * pitch - span * .5F;
            f.relief(u, -.28F, pitch - .21F, 1.17F, .03F, iron);
            f.relief(u, .72F, pitch * .73F, .1F, .09F, foam);
            f.relief(u - pitch * .5F, -.53F, .19F, 1.59F, .16F, coal);
        }
        const auto p = mid + side * (s * (width * .5F - .56F)) + up * .025F;
        b.bar(p - axis * (span * .5F), p + axis * (span * .5F), .1F, amber);
    }
}

void rail_detail(Block &b, float x, float z, float y, float deck, bool station) {
    for (int i = -36; i <= 36; ++i)
        b.box(x + i * 2.06F, deck, z, .36F, .1F, 7.7F, coal);
    for (float s : {-1.F, 1.F}) {
        for (float offset : {1.1F, 3.25F})
            b.box(x, deck + .08F, z + s * offset, block, .14F, .23F, stone);
        b.box(x, deck - 1.47F, z + s * 4.92F, block, .27F, .43F, iron);
        b.box(x, deck - 1.68F, z + s * 3.58F, block, .31F, .45F, amber);
        for (int i = -9; i <= 9; ++i)
            b.box(x + i * 8.F, deck - 1.62F, z + s * 4.96F, .45F, 2.72F, .35F, coal);
        if (!station)
            continue;
        const float pz = z + 7.6F * s;
        b.box(x, deck + .65F, pz - s * 2.04F, 66.F, .06F, .48F, amber);
        b.box(x, deck + 5.26F, pz, 68.F, .34F, .86F, iron);
        b.box(x, deck + 5.57F, pz + s * 3.36F, 68.F, .51F, .34F, mint);
        for (int i = -2; i <= 2; ++i) {
            const float u = x + i * 13.F;
            b.box(u, deck + 5.18F, pz, 4.F, .16F, .62F, foam);
            b.box(u, deck + 5.14F, pz + s * 1.4F, .69F, .47F, 3.66F, iron);
            b.box(u, deck + 6.02F, pz, 11.7F, .09F, 5.41F, glass);
            for (int t = -2; t <= 2; ++t)
                b.box(u + t * 2.26F, deck + 6.11F, pz, .12F, .07F, 5.41F, stone);
        }
    }
    for (int i : {-2, -1, 1, 2}) {
        const float at = x + i * 32.F;
        b.box(at, y, z, 2.85F, .82F, 2.47F, iron);
        for (float s : {-1.F, 1.F}) {
            b.box(at, y + .82F, z + s * 1.15F, 1.47F, deck - y - 3.47F, .18F, iron);
            b.box(at, y + 2.31F, z + s * 1.27F, 1.47F, .44F, .12F, amber);
        }
    }
}

void street_tree(Block &b, float x, float y, float z, unsigned seed) {
    const Color leaf =
        seed % 5 ? mix(pine, {.55F, .76F, .25F}, .09F * (seed % 6)) : Color{.86F, .37F, .11F};
    const float crown = y + 4.6F + .25F * (seed % 6);
    b.box(x, y + .04F, z, 2.67F, .14F, 2.67F, iron);
    b.box(x, y + .18F, z, 2.19F, .08F, 2.19F, coal);
    b.box(x, y + .26F, z, .41F, crown - y, .41F, {.32F, .23F, .18F});
    b.box(x, crown - .76F, z, 2.86F, 2.33F, 2.86F, leaf);
    for (int i = 0; i < 4; ++i) {
        const float dx = i == 0 ? 1.F : i == 1 ? -1.F : 0.F;
        const float dz = i == 2 ? 1.F : i == 3 ? -1.F : 0.F;
        const float v = crown + .29F * (hash(seed + i) % 4);
        b.box(x + dx * 1.27F, v - .8F, z + dz * 1.27F, 1.85F, 1.74F, 1.85F,
              tint(leaf, .91F + .08F * i));
        b.box(x + dx * .89F, v + .94F, z + dz * .89F, 1.48F, .62F, 1.48F, tint(leaf, 1.23F));
    }
    b.box(x, crown + 1.57F, z, 1.76F, 1.28F, 1.76F, tint(leaf, 1.38F));
}

void avenue_trees(Block &b, float x, float y, float z, unsigned seed) {
    for (float s : {-1.F, 1.F})
        street_tree(b, x + s * 14.28F, y, z - s * 14.28F, hash(seed + (s > 0)));
}

// Structural frames, dropped lighting and exposed roof ribs on the existing canopies.
void canopy(Block &b, float z, float y, float w, float d, float bottom, Color trim, Color light) {
    const int bays = int(w / 4.F);
    const float pitch = w / bays;
    for (int i = 0; i < bays; ++i) {
        const float x = (i + .5F) * pitch - .5F * w;
        b.box(x, y + .55F, z, pitch - .23F, .13F, d - .66F, trim);
        b.box(x, y - .31F, z, .34F, .31F, d, iron);
        for (float s : {-1.F, 1.F}) {
            const float v = z + s * (d * .25F);
            b.box(x, y - .44F, v, .86F, .18F, 4.6F, coal);
            b.box(x, y - .49F, v, .55F, .06F, 4.27F, foam);
            b.bulb({x, y - .51F, v}, light, .58F);
        }
    }
    for (float s : {-1.F, 1.F}) {
        b.box(0, y - .22F, z + s * (d * .5F - .16F), w, .88F, .48F, coal);
        b.box(0, y + .13F, z + s * (d * .5F + .1F), w, .27F, .12F, light);
        b.box(s * (w * .5F - .13F), y - .25F, z, .46F, .91F, d, trim);
        for (float t : {-1.F, 1.F}) {
            const float x = s * (w > 30 ? 24.F : 12.F), v = z + t * (d > 30 ? 16.F : 10.F);
            b.box(x, bottom, v, 1.29F, .86F, 1.29F, iron);
            b.box(x, bottom + .86F, v, 1.26F, .29F, 1.26F, light);
            b.box(x, y - .88F, v, 1.61F, .88F, 1.61F, trim);
            b.box(x, y - 1.23F, v, 1.3F, .35F, 1.3F, iron);
        }
    }
}

void station_detail(Block &b) {
    court(b, 0, 6.065F, 0, mint);
    canopy(b, 0, 16.F, 56.F, 38.F, 6.F, {.24F, .46F, .52F}, mint);
    for (float s : {-1.F, 1.F}) {
        const auto light = s < 0 ? mint : amber;
        // Continuous conduits, metro wall tiles and square vent housings.
        Facade wall{b, {0, -6.F, s * 16.F}, -north * s, 75.F};
        wall.relief(0, .05F, 75.F, .54F, .22F, iron);
        wall.relief(0, 4.11F, 75.F, .66F, .16F, light);
        for (int i = -7; i <= 7; ++i) {
            const float u = i * 5.F;
            wall.relief(u, .69F, 4.87F, 2.35F, .07F, i % 2 ? chalk : stone);
            wall.relief(u, 5.06F, 4.22F, 3.6F, .14F, coal);
            for (int j = 0; j < 5; ++j)
                wall.relief(u, 5.33F + j * .63F, 3.91F, .29F, .26F, iron);
        }
        for (int i = 0; i < 3; ++i)
            b.box(0, 4.42F, s * (12.F + i * .61F), 91.84F, .46F, .45F, i ? iron : light);
        for (int i = -5; i <= 5; ++i) {
            b.box(i * 8.F, 4.62F, s * 8.38F, .56F, .28F, 15.12F, stone);
            b.box(i * 8.F, 4.33F, s * 7.F, 4.78F, .29F, .74F, iron);
            b.box(i * 8.F, 4.24F, s * 7.F, 4.41F, .09F, .47F, light);
            b.plane(i * 8.F, -5.96F, s * 9.33F, 7.86F, 12.97F, tint(asphalt, .84F));
        }
        for (float x : {-16.F, 0.F, 16.F}) {
            Facade column{b, {x, -6.F, s * 2.3F}, north * s, 2.4F};
            column.relief(0, .1F, 2.44F, .78F, .14F, coal);
            column.relief(0, 1.23F, 1.93F, 7.9F, .14F, glass);
            column.relief(0, 1.47F, .4F, 7.31F, .18F, light);
            column.relief(0, 9.39F, 2.57F, 1.36F, .24F, stone);
        }
        b.plane(0, -5.93F, s * 4.37F, 91.9F, .31F, light);
        for (float t : {-1.F, 1.F}) {
            stair_treads(b, t * 39.5F, s * 16.F, s * 34.F, -6.F, 6.F, 4.F, light);
            // Slatted seats on the existing deck cover, with recessed plinths.
            const float u = t * 18.F, v = s * 11.F;
            b.box(u, 6.F, v, 5.29F, .48F, 1.31F, iron);
            for (int j = 0; j < 4; ++j)
                b.box(u, 6.62F + .31F * j, v, 5.24F, .22F, 1.3F, {.66F, .39F, .18F});
        }
    }
}

void citadel_detail(Block &b, float z) {
    court(b, 0, 20.07F, z, amber);
    for (float s : {-1.F, 1.F}) {
        const Facade f{b, {s * 64.F, 16.F, -306.F}, east * s, 112.F};
        for (float t : {-1.F, 1.F}) {
            const float side = t * 33.F;
            f.relief(side, 0, 44.F, .55F, .35F, iron);
            f.relief(side, 3.57F, 44.F, .43F, .38F, chalk);
            for (int i = -3; i <= 3; ++i) {
                f.relief(side + i * 6.F, .55F, 5.61F, 2.81F, .12F, chalk);
                f.relief(side + i * 6.F, 2.64F, 4.9F, .44F, .19F, iron);
            }
            b.plane(s * 19.F, 20.054F, z + t * 16.F, 24.F, 1.66F, stone);
            for (int i = 0; i < 5; ++i)
                b.plane(s * (8.F + 4.37F * i), 20.068F, z + t * 16.F, 3.69F, .66F, chalk);
            street_tree(b, s * 31.F, 20.F, z + t * 24.F, hash(int(10 + s + t * 3)));
        }
        const float u = s * 11.F, v = z + s * 9.F;
        b.box(u, 20.F, v, 5.65F, .4F, 1.71F, stone);
        b.box(u, 21.87F, v, 5.63F, .34F, 1.72F, chalk);
        for (int i = -3; i <= 3; ++i)
            b.box(u + i * .71F, 20.47F, v, .28F, 1.29F, 1.68F, i ? stone : amber);
    }
}

void lock_detail(Block &b, float x, float z, float x0, float x1, bool center) {
    const float outer = center ? 18.F : 13.F;
    if (center) {
        canopy(b, z, 3.6F, 28.F, 24.F, -6.F, iron, amber);
        court(b, 0, -5.92F, z, amber);
    }
    for (float s : {-1.F, 1.F}) {
        const float v = z + s * 13.F;
        Facade wall{b, {(x0 + x1) * .5F, -10.F, v}, north * -s, x1 - x0};
        wall.relief(0, .17F, wall.width, .43F, .23F, iron);
        wall.relief(0, 3.72F, wall.width, .25F, .21F, coal);
        b.box((x0 + x1) * .5F, -6.F, v + s * .27F, x1 - x0, .16F, .6F, stone);
        for (float t : {-1.F, 1.F}) {
            const float side = t < 0 ? x0 : x1;
            const float run = std::abs(side - x) - outer - 16.F;
            const float mid = side - t * run * .5F;
            const int bays = std::max(1, int(run / 6.F));
            for (int j = 0; j < bays; ++j) {
                const float at = side - t * (j + .5F) * run / bays;
                Facade drain{b, {at, -10.F, v}, north * -s, 4.F};
                drain.relief(0, .59F, 4.5F, 1.81F, .12F, coal);
                for (int i = -3; i <= 3; ++i)
                    drain.relief(i * .56F, .6F, .21F, 1.8F, .22F, iron);
                drain.relief(0, 3.03F, 3.76F, .41F, .13F, j % 2 ? amber : stone);
            }
            b.plane(mid, -9.97F, z + s * 6.F, run, 9.9F, tint(asphalt, .82F));
            b.plane(mid, -9.95F, z + s * 10.8F, run, .2F, amber);
        }
        b.plane(x + s * (outer - 1.1F), -5.938F, z, .56F, 25.F, coal);
        for (int k = -8; k <= 8; ++k)
            b.plane(x + s * (outer - 1.1F), -5.921F, z + k * 1.43F, .54F, .66F, amber);
        if (center)
            for (int i = 0; i < 5; ++i)
                b.box(s * 8.F, -5.85F + .35F * i, z, 1.54F, .23F, 5.23F, i == 3 ? amber : iron);
    }
}

// Give the first ring outside the flight boundary a street frontage and a
// stepped silhouette. Distant blocks keep the cheaper skyline mesh.
void skyline_detail(Block &b, Vec3 foot, Vec3 normal, float w, float height, Color trim,
                    unsigned seed) {
    const Facade f{b, foot + normal * (w * .5F), normal, w};
    f.relief(0, 0, w, 5.9F, .52F, stone);
    f.relief(0, 5.62F, w, .61F, 1.29F, trim);
    for (int i = -2; i <= 2; ++i) {
        const float u = w * i * .19F;
        f.relief(u, .31F, w * .17F, 4.81F, .64F, glass);
        f.relief(u, 3.87F, w * .17F, .24F, .87F, chalk);
        if ((i + 2) % 2 == 0)
            f.relief(u, 6.25F, 1.06F, height - 6.25F, .48F, iron);
    }
    for (float s : {-1.F, 1.F}) {
        const auto p = f.at(s * w * .38F, 0, 5.5F);
        street_tree(b, p.x, p.y, p.z, seed + (s > 0));
    }
    const int tiers = 1 + seed % 3;
    for (int i = 0; i < tiers; ++i) {
        const float span = w * (.82F - i * .2F), level = foot.y + height + 4.F * i;
        b.box(foot.x, level, foot.z, span, 3.61F, span, i % 2 ? iron : glass);
        b.box(foot.x, level + 3.61F, foot.z, span, .39F, span, i ? trim : stone);
    }
    const float top = foot.y + height + tiers * 4.F;
    b.box(foot.x, top, foot.z, .79F, 5.4F, .79F, iron);
    b.bulb({foot.x, top + 5.64F, foot.z}, vermilion, .96F, 0, Block::Kind::beacon);
}
