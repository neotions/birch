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
        return {Quarter::citadel, tint(porcelain, variation), iron, amber, {.36F, .59F, .67F}};
    if (z < -half)
        return {Quarter::rail, tint(solar, variation), porcelain, ice, {.40F, .69F, .83F}};
    if (z < half)
        return {Quarter::exchange,
                tint({.59F, .68F, .72F}, variation),
                porcelain,
                accent,
                {.57F, .77F, .83F}};
    if (z < 1.5F * block)
        return {Quarter::market,
                tint({.68F, .42F, .29F}, variation),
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
    // Only the motor sees the slope. Build each riser up to the high end
    // of its interval so the tread never cuts across a visible ramp face.
    if (!b.draw)
        return;
    const int steps = std::max(2, int(std::ceil(std::abs(c - a) / .23F)));
    const float run = std::abs(z1 - z0) / steps;
    const float downhill = (c - a) * (z1 - z0) > 0 ? -1.F : 1.F;
    for (int i = 0; i < steps; ++i) {
        const float t = (i + .5F) / steps;
        const float y0 = std::lerp(a, c, float(i) / steps);
        const float y1 = std::lerp(a, c, float(i + 1) / steps);
        const float y = std::max(y0, y1), at = std::lerp(z0, z1, t);
        const float lip = at + downhill * run * .5F;
        b.plane(x, y, at, width, run, i % 5 ? stone : chalk);
        b.panel({x, std::min(y0, y1), lip}, north * downhill, width, std::abs(y1 - y0), iron, iron);
        b.plane(x, y + .008F, lip - downhill * .04F, width - .22F, .075F, edge);
        for (float s : {-1.F, 1.F}) {
            const float side = x + s * width * .5F;
            const Vec3 corner{side, y, lip}, normal = east * s;
            Vec3 back{side, y, lip - downhill * run}, bottom{side, std::min(y0, y1), lip};
            if (downhill == s)
                std::swap(back, bottom);
            b.draw->vertices.insert(
                b.draw->vertices.end(),
                {{corner, normal, iron}, {back, normal, iron}, {bottom, normal, iron}});
        }
    }
    for (float s : {-1.F, 1.F}) {
        const float px = x + s * (width * .5F - .12F);
        b.bar({px, a + .16F, z0}, {px, c + .16F, z1}, .14F, edge);
        if (width >= 4.5F) {
            b.bar({px, a + 1.F, z0}, {px, c + 1.F, z1}, .11F, iron);
            b.bar({px, a + 1.065F, z0}, {px, c + 1.065F, z1}, .07F, edge);
            for (int j = 0; j <= steps; j += 5) {
                const float t = float(j) / steps;
                b.box(px, std::lerp(a, c, t) + .12F, std::lerp(z0, z1, t), .1F, .9F, .1F, iron);
            }
        }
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
    b.box(u, y + .67F, v, .35F, 7.82F, .35F, coal);
    b.box(u, y + .67F, v, .53F, 1.84F, .53F, porcelain);
    b.box(u, y + 2.51F, v, .47F, .21F, .47F, accent);
    b.box(u - sx * 2.61F, y + 7.84F, v, 5.78F, .48F, .58F, porcelain);
    b.box(u, y + 8.14F, v + sz * 1.59F, .52F, .35F, 3.48F, iron);
    b.box(u, y + 8.02F, v + sz * 2.93F, .83F, .25F, 1.68F, foam);
    b.bulb({u, y + 7.93F, v + sz * 2.95F}, mix(accent, foam, .62F), .94F, 19.F,
           Block::Kind::street);
    // Double-sided lane indicators and a recessed sensor strip in the mast.
    const float t = u - sx * 4.14F;
    b.box(t, y + 6.05F, v, 2.44F, 1.79F, .41F, coal);
    b.box(t, y + 5.88F, v, 2.08F, .17F, .49F, porcelain);
    for (int i = -2; i <= 2; ++i) {
        const float cx = t + i * .36F, cy = y + 7.11F - std::abs(i) * .28F;
        b.box(cx, cy, v, .34F, .42F, .45F, mint);
        b.glow({cx, cy + .21F, v + sz * .24F}, north * sz, .33F, .41F, mint);
    }
    b.box(u - sx * 1.34F, y + 7.46F, v, 2.79F, .38F, .48F, iron);
    b.box(u - sx * .66F, y + 7.03F, v, 1.56F, .43F, .43F, iron);
    b.box(u + sx * .33F, y + 3.35F, v, .42F, 4.97F, .54F, porcelain);
    b.box(u + sx * .37F, y + 4.08F, v, .22F, 2.62F, .57F, accent);
    b.box(u + sx * .37F, y + 6.85F, v, .36F, .36F, .62F, solar);
    b.glow({u + sx * .37F, y + 5.39F, v + sz * .3F}, north * sz, .21F, 2.59F, accent);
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
    if (ix == 0 && (iz == -2 || iz == 0 || iz == 2))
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

// Five-storey sections share one service chase. Stepping the cladding in opposite
// directions between sections breaks up the silhouette without adding balconies.
void tower_spine(const Facade &f, float side, float height, Color shell, Color accent) {
    const float edge = f.width * .5F - 1.6F;
    const float x = side * (edge - 2.15F);
    f.relief(x, 5.2F, 4.25F, height - 5.2F, .49F, coal);
    f.relief(x, 5.2F, .54F, height - 5.2F, .55F, solar);
    int section = 0;
    for (float y = 5.2F; y < height - .1F; y += 18.F, ++section) {
        const float h = std::min(18.F, height - y);
        const float sign = section % 2 ? -side : side;
        f.relief(x + sign * 1.23F, y + .14F, 1.71F, h - .28F, .68F, shell);
        f.relief(x - sign * 1.22F, y + .14F, 1.68F, h * .63F, .63F, shell);
        f.relief(x - sign * .79F, y + h * .63F, .82F, h * .16F, .63F, shell);
        f.relief(x, y + h * .16F, .32F, h * .70F, .59F, accent);
        f.b.glow(f.at(x, y + h * .51F, .61F), f.normal, .31F, h * .7F, accent);
        f.relief(x - sign * 1.22F, y + h * .86F, 1.68F, h * .06F, .64F, accent);
    }
}

void tower_front(const Facade &f, int bays, float pitch, float height, Color accent, Color frame,
                 unsigned seed, bool beacon) {
    for (int i = 0; i < bays; ++i) {
        const float u = (i - (bays - 1) * .5F) * pitch;
        f.relief(u, .1F, pitch - .18F, .37F, .22F, iron);
        f.relief(u, .47F, .16F, 3.4F, .17F, coal);
        f.relief(u, 3.02F, pitch - .3F, .14F, .19F, coal);
        f.relief(u, 3.62F, pitch - .18F, .27F, .61F, solar);
        f.relief(u, 3.89F, pitch - .14F, .25F, .76F, (i + seed) % 3 ? frame : accent);
        if ((seed + i) % 3 == 0)
            planter(f, u, 0, pitch * .72F, seed + i);
        if (i) {
            const float post = u - pitch * .5F;
            f.relief(post, 0, .44F, 4.2F, .33F, frame);
            f.relief(post, 2.98F, .78F, .64F, .50F, frame);
            if (!beacon && (i + seed) % 2)
                f.relief(post, 5.25F, .27F, height - 5.25F, .41F, frame);
        }
    }
    for (float v = 5.38F; v < height - 1.F; v += 18.F) {
        f.relief(0, v, f.width - .28F, .54F, .45F, iron);
        f.relief(0, v + .38F, f.width - .2F, .16F, .47F, beacon ? amber : frame);
    }
    for (float s : {-1.F, 1.F}) {
        if (!beacon && (s < 0) == (seed % 2 == 0))
            tower_spine(f, s, height, beacon ? foam : mix(frame, porcelain, .55F), accent);
        const float edge = s * (f.width * .5F - 1.04F);
        f.relief(edge, 0, 1.48F, 4.23F, .45F, coal);
        f.relief(edge, .28F, 1.27F, 1.87F, .52F, frame);
        f.relief(edge, 2.32F, 1.27F, 1.83F, .52F, frame);
        f.relief(edge, 1.64F, .53F, 1.19F, .58F, solar);
        f.relief(edge, 2.43F, .36F, .21F, .61F, accent);
    }
    if (beacon)
        for (int i = 0; i < 6; ++i)
            f.shell(5.2F + i * 14.4F, 14.4F, i % 2 ? -1.F : 1.F, accent);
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
        for (float s : {-1.F, 1.F}) {
            for (int i = 0; i < 3; ++i) {
                const float length = (h - 1.22F) * (1.F - .22F * i);
                f.relief(s * width * (.45F - i * .09F), h - .55F - length, width * .076F, length,
                         .42F, beacon ? foam : porcelain);
            }
            f.relief(s * width * .17F, .67F, width * .04F, h - 1.22F, .33F, accent);
        }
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
    // Split blast-door tracks sit entirely outside the clear opening, including
    // the tall through-bays. The two lights above each jamb face into the street.
    for (float s : {-1.F, 1.F}) {
        const float j = s * (width * .5F + .31F);
        f.relief(j, 0, .62F, height, .22F, coal);
        f.relief(j, .15F, .54F, .92F, .33F, iron);
        f.relief(j, 1.14F, .52F, .65F, .29F, solar);
        f.relief(j, 1.51F, .32F, .11F, .32F, ice);
        f.relief(j + s * .13F, 1.86F, .28F, height - 1.86F, .36F, porcelain);
        f.relief(j - s * .15F, 1.86F, .16F, height - 1.86F, .27F, stripe);
        f.relief(j + s * .15F, height - .42F, .83F, .82F, .39F, porcelain);
    }
    f.relief(0, height, width + 1.24F, .4F, .29F, coal);
    f.relief(0, height + .06F, width * .83F, .23F, .33F, stripe);
    f.b.glow(f.at(0, height + .18F, .35F), f.normal, width * .83F, .21F, stripe);
}

void hall_window(const Facade &f, float x, float y, float step, const HallStyle &style,
                 unsigned floor, int bay) {
    // Deep ribbon glazing under a stepped sun hood. Alternate fixed louvers
    // with clear bays, leaving the warm market windows exposed.
    const float w = step * .91F;
    f.relief(x, y - .15F, w, 2.83F, .07F, coal);
    f.pane(x, y + .08F, w - .35F, 2.24F, .10F, solar, style.glazing);
    f.relief(x, y + 2.53F, w, .33F, .42F, style.trim);
    const float s = (floor + bay) % 2 ? -1.F : 1.F;
    f.relief(x + s * (w * .5F - .21F), y + 1.91F, .42F, .62F, .36F, style.trim);
    if (style.quarter != Quarter::market && (floor + bay) % 3 == 0) {
        for (int i = 0; i < 3; ++i)
            f.relief(x, y + .33F + i * .73F, w - .24F, .26F, .31F, i == 2 ? style.stripe : iron);
    } else {
        f.relief(x - s * w * .24F, y, .16F, 2.46F, .18F, iron);
        f.b.window(f.at(x, y + 1.15F, .13F), f.normal, w - .52F, 2.0F, floor, bay);
    }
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
            } else if (i == 0 && style.quarter != Quarter::market) {
                // Automated parcel lockers flank the main lobby. A dark inset
                // scanner and its status slit sit between the two stacks.
                f.relief(u, .58F, w - .24F, 3.1F, .12F, solar);
                for (float t : {-1.F, 1.F})
                    for (int row = 0; row < 3; ++row)
                        f.relief(u + t * w * .28F, .66F + row, w * .34F, .91F, .23F,
                                 row == 2 ? style.trim : stone);
                f.relief(u, 1.15F, w * .17F, 1.16F, .2F, coal);
                f.relief(u, 1.93F, w * .12F, .22F, .23F, ice);
                f.relief(u, 3.69F, w, .3F, .49F, style.stripe);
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
        for (float s : {-1.F, 1.F}) {
            const float w = (f.width - doorW) * .5F - .94F;
            const float x = s * (doorW * .5F + .2F + w * .5F);
            f.relief(x, 4.65F, w, .66F, .44F, style.trim);
            f.relief(x + s * w * .12F, 5.31F, w * .76F, .26F, .37F, style.trim);
            f.relief(x - s * w * .28F, 4.82F, w * .35F, .22F, .49F, style.stripe);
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
            f.relief(u, -.28F, pitch - .21F, 1.17F, .03F, solar);
            f.relief(u, .56F, pitch - .22F, .32F, .09F, porcelain);
            f.relief(u, -.29F, pitch - .23F, .42F, .08F, porcelain);
            f.relief(u - pitch * .5F, -.53F, .19F, 1.59F, .16F, coal);
        }
        const auto p = mid + side * (s * (width * .5F - .56F)) + up * .025F;
        b.bar(p - axis * (span * .5F), p + axis * (span * .5F), .1F, amber);
    }
}

void rail_detail(Block &b, float x, float z, float y, float deck, bool station) {
    // Paired induction beds, with guide lights set between the cladding panels.
    constexpr int segments = 18;
    constexpr float pitch = block / segments;
    for (float s : {-1.F, 1.F}) {
        const float line = z + s * 2.16F;
        b.box(x, deck, line, block, .05F, 3.96F, coal);
        for (float t : {-1.F, 1.F}) {
            b.box(x, deck + .05F, line + t * 1.67F, block, .10F, .32F, porcelain);
            b.box(x, deck + .05F, line + t * 1.36F, block, .04F, .14F, ice);
        }
        b.box(x, deck - 1.47F, z + s * 4.92F, block, .27F, .43F, iron);
        b.box(x, deck - 1.68F, z + s * 3.58F, block, .31F, .45F, solar);
        b.box(x, deck - .56F, z + s * 5.F, block, .42F, .09F, solar);
        for (int i = 0; i < segments; ++i) {
            const float u = x - block * .5F + (i + .5F) * pitch;
            b.box(u, deck + .05F, line, pitch - .17F, .065F, 2.31F, solar);
            b.box(u, deck - .14F, z + s * 5.F, pitch - .19F, 1.19F, .24F, porcelain);
            b.box(u, deck - 1.23F, z + s * 5.F, pitch - .19F, .67F, .18F, stone);
            b.box(u + s * pitch * .32F, deck + .19F, z + s * 5.12F, 1.38F, .38F, .09F,
                  i % 3 == 0 ? amber : solar);
        }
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
            b.box(u, deck + 6.02F, pz, 11.7F, .09F, 5.41F, solar);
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

// Structural frames and recessed station lighting under the office tower.
void canopy(Block &b, float z, float y, float w, float d, float bottom, Color trim, Color light) {
    const int bays = int(w / 4.F);
    const float pitch = w / bays;
    for (int i = 0; i < bays; ++i) {
        const float x = (i + .5F) * pitch - .5F * w;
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

void station_canopy(Block &b) {
    canopy(b, 0, 16.F, 84.F, 35.2F, 6.F, solar, mint);
    // The roof is approached along X. Carry the stepped ends down the four
    // existing pillars and leave the full central transit opening clear.
    for (float s : {-1.F, 1.F}) {
        for (float t : {-1.F, 1.F}) {
            Facade rim{b, {s * 42.F, 16.F, t * 10.9F}, east * s, 13.2F};
            rim.relief(0, -.48F, 13.2F, 1.12F, .28F, coal);
            rim.relief(0, -.15F, 12.8F, .26F, .32F, ice);
            b.glow(rim.at(0, -.02F, .36F), rim.normal, 12.8F, .24F, ice);
            for (int i = 0; i < 4; ++i) {
                const float y = 15.48F - i * .46F;
                b.box(s * 25.64F, y - .46F, t * (13.F + i), 5.F, i == 0 ? .98F : .46F,
                      11.F - i * 2.F, i == 2 ? mint : porcelain);
            }
            const float x = s * 24.F, z = t * 16.F;
            b.box(x, 7.15F, z, 1.32F, 6.49F, 1.32F, porcelain);
            b.box(x, 7.15F, z, 1.38F, 6.49F, .55F, solar);
            b.box(x, 8.F, z, 1.42F, 4.7F, .21F, mint);
            b.glow({x + s * .73F, 10.35F, z}, east * s, .21F, 4.7F, mint);
        }
    }
}

void station_detail(Block &b) {
    court(b, 0, 6.065F, 0, mint);
    station_canopy(b);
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
            // Keep the subway's narrow tread width clear. Mount both
            // handrails and the recessed lighting on the shaft walls.
            for (float side : {-1.F, 1.F}) {
                const float px = t * 39.5F + side * 1.94F;
                b.bar({px, -4.92F, s * 16}, {px, 7.08F, s * 34}, .12F, iron);
                b.bar({px, -4.82F, s * 16}, {px, 7.18F, s * 34}, .08F, light);
                for (int i = 0; i < 9; ++i) {
                    const float h = -6.F + i * (12.F / 9.F), at = s * (17.F + i * 2.F);
                    if (i < 7) {
                        b.box(px + side * .03F, h + 1.92F, at, .1F, 4.9F - (h + 1.92F), 1.93F,
                              i % 2 ? solar : glass);
                        b.box(px - side * .035F, h + 2.14F, at, .07F, .13F, 1.41F, light);
                    } else {
                        b.box(px, h + .62F, at, .1F, 1.16F, .11F, iron);
                    }
                }
                b.box(px, 6.F, s * 34, .1F, 1.17F, .1F, iron);
            }
            // Slatted seats on the existing deck cover, with recessed plinths.
            const float u = t * 18.F, v = s * 11.F;
            b.box(u, 6.F, v, 5.29F, .48F, 1.31F, iron);
            for (int j = 0; j < 4; ++j)
                b.box(u, 6.62F + .31F * j, v, 5.24F, .22F, 1.3F, {.66F, .39F, .18F});
        }
    }
}

// B. Four open galleries frame a cross of clear Titan lanes. The galleries
// and their parapets use the same boxes for collision and drawing. Thin
// painted details are restricted to exposed faces of the stonework.
void citadel_detail(Block &b, float z) {
    b.plane(0, 20.02F, z, 46.F, 46.F, tint(chalk, .93F));
    court(b, 0, 20.045F, z, amber);
    for (float s : {-1.F, 1.F}) {
        const Color accent = s < 0 ? amber : mint;
        for (float t : {-1.F, 1.F}) {
            const float x = s * 40.F, v = z + t * 20.F;
            b.box(x, 26.F, v, 30.F, .82F, 18.F, porcelain, true);
            b.box(x, 26.82F, v, 27.F, .18F, 15.F, solar, true);
            for (float end : {-1.F, 1.F}) {
                const float px = x + end * 12.F;
                b.box(px, 20.F, v, 2.F, 6.F, 10.F, iron, true);
                b.panel({px, 20.55F, v - t * 5.04F}, -north * t, 1.3F, 4.9F, accent, accent);
            }
            // Broken back wall, with a gap to the rear archive and side street.
            b.box(x, 20.F, v + t * 7.F, 15.F, 3.6F, 1.6F, stone, true);
            b.box(x, 23.6F, v + t * 7.F, 15.F, .24F, 1.6F, accent, true);
            b.box(x, 20.F, v - t * 6.F, 10.F, 1.1F, 1.7F, chalk, true);
            b.glow({x, 26.16F, v - t * 9.03F}, -north * t, 26.F, .31F, accent);
            b.bulb({x, 25.62F, v}, accent, .9F, 9.F);
            // Put the high cover outside the ring. Keep the center posts and
            // approach stripes clear of the corner barricades.
            const float bx = s * 15.F, bz = z + t * 15.F;
            b.box(bx, 20.F, bz, 7.F, 2.35F, 2.F, iron, true);
            b.box(bx, 22.35F, bz, 7.F, .32F, 2.F, chalk, true);
            b.panel({bx, 21.55F, bz - t * 1.03F}, -north * t, 5.6F, .25F, accent, accent);
            b.box(s * 19.5F, 20.F, z + t * 12.F, 2.F, 1.12F, 8.F, stone, true);
            for (int j = 0; j < 7; ++j)
                b.plane(s * (27.F + 5.F * j), 20.04F, z + t * 7.2F, 3.5F, .32F, accent);
        }
        // An offset pair of low walls inside the ring leaves a straight
        // route from all three ramps and breaks up the long east-west view.
        b.box(s * 8.F, 20.F, z + s * 8.F, 6.F, 1.28F, 1.5F, stone, true);
        b.box(s * 8.F, 21.28F, z + s * 8.F, 6.F, .16F, 1.5F, accent, true);
        for (int j = 0; j < 5; ++j)
            b.plane(s * 7.2F, 20.04F, z + 27.F + j * 5.F, .32F, 3.5F, amber);
        for (int j = 0; j < 3; ++j) {
            const float x = s * (22.F + 13.F * j);
            b.box(x, 20.F, z + 39.F, 10.F, 2.15F, 3.F, iron, true);
            b.box(x, 22.15F, z + 39.F, 10.F, .32F, 3.F, chalk, true);
        }
    }
}

// D. Horizontal dimensions are architectural units. The center of the lobby
// remains open from the north promenade to the south loading court.
void canal_tower(Block &b, float z) {
    using namespace city_layout;
    constexpr float base = lobby + 13.F, cap = roof - 1.25F;
    constexpr Color jade{.18F, .55F, .39F}, bronze{.72F, .42F, .24F}, deep{.055F, .14F, .22F};
    const auto grove = [&](float x, float y, float at, unsigned seed) {
        b.box(x, y, at, 8.F, .84F, 4.4F, porcelain, true);
        b.box(x, y + .84F, at, 7.55F, .21F, 4.F, pine, true);
        b.box(x, y + .38F, at, 8.2F, .12F, 4.6F, bronze);
        tree(b, x - 1.3F, at, 4.1F + float(seed % 3), seed, y + 1.05F);
        for (int j = 0; j < 8; ++j) {
            const float h = .31F + float(hash(seed + j) % 8) * .09F;
            b.box(x - 3.F + .85F * j, y + 1.05F, at + (j % 2 ? 1.F : -.9F), .84F, h, 1.6F,
                  mix(jade, pine, h));
        }
        for (float t : {-1.F, 1.F}) {
            b.box(x, y, at + t * 2.85F, 7.F, .45F, 1.3F, iron, true);
            for (int j = 0; j < 3; ++j)
                b.box(x, y + .45F, at + t * (2.47F + j * .38F), 7.F, .09F, .31F, bronze);
        }
    };

    // Recess the office floors behind a broad cantilever at each end.
    const auto slab = [&](float y, float halfDepth, Color finish) {
        b.box(0, y, z, 64, 1.5F, halfDepth * 2, finish, true);
        for (float side : {-1.F, 1.F}) {
            b.box(side * 44.F, y, z, 8, 1.5F, halfDepth * 2, finish, true);
            const float start = side * 10.F - 4.F, end = start + 8.F;
            b.box(side * 36.F, y, z + (start - halfDepth) * .5F, 8, 1.5F, halfDepth + start, finish,
                  true);
            b.box(side * 36.F, y, z + (end + halfDepth) * .5F, 8, 1.5F, halfDepth - end, finish,
                  true);
        }
    };
    slab(base, 36.F, porcelain);
    b.box(0, base + 1.5F, z, 64, deck - base - 3.F, 58, solar, true);
    slab(deck - 1.5F, 38.F, stone);
    b.plane(0, deck + .027F, z, 47, 47, porcelain);
    b.box(0, cap, z, 62, roof - cap, 58, porcelain, true);
    // A photovoltaic crown and a broad, two-tone compass are visible to
    // pilots banking over D. All roof inlays share the solid canopy below.
    b.plane(0, roof + .016F, z, 58, 54, deep);
    for (int i = -5; i <= 5; ++i)
        for (int j = -5; j <= 5; ++j) {
            if (std::abs(i) < 3 && std::abs(j) < 3)
                continue;
            const auto color = mix(solar, glass, (hash(231 + i * 11 + j) % 4) / 4.F);
            b.plane(i * 5.1F, roof + .032F, z + j * 4.76F, 4.82F, 4.51F, color);
            b.plane(i * 5.1F, roof + .048F, z + j * 4.76F, .1F, 4.45F, iron);
        }
    for (int j = 0; j < 32; ++j) {
        const float a = j * .19634954F;
        const Vec3 ax{std::cos(a), 0, std::sin(a)};
        const Vec3 end{std::cos(a + .179F), 0, std::sin(a + .179F)};
        const Vec3 p{0, roof + .052F, z};
        const auto rim = ax.x < 0 ? amber : mint;
        b.quad(p + ax * 11.5F, p + ax * 10.6F, p + end * 10.6F, p + end * 11.5F, rim, rim);
    }
    for (float s : {-1.F, 1.F}) {
        b.bar({0, roof + .07F, z - 7.F}, {s * 6.F, roof + .07F, z + 5.F}, .82F, foam);
        b.bar({0, roof + .07F, z - 1.F}, {s * 3.F, roof + .07F, z + 5.F}, .75F, ice);
    }
    // A stepped eave intercepts oblique fire over the outer edge of the
    // 12 m capture ring while leaving the perimeter walk open to the sky.
    for (float s : {-1.F, 1.F}) {
        b.box(0, cap - 3.F, z + s * 28.F, 62, 3.F, 2, glass, true);
        b.box(s * 30.F, cap - 3.F, z, 2, 3.F, 54, glass, true);
        b.glow({0, cap - 2.6F, z + s * 29.03F}, north * s, 60, .24F, ice);
        b.glow({s * 31.03F, cap - 2.6F, z}, east * s, 53, .24F, ice);
    }
    b.plane(0, lobby + .058F, z, 96, 72, stone);
    b.plane(0, lobby + .068F, z, 19, 72, coal);
    court(b, 0, deck + .06F, z, ice);
    for (float s : {-1.F, 1.F}) {
        const Color accent = s < 0 ? amber : mint;
        const float shaft = z + s * 10.F;
        // Continuous gallery paving and contrasting deck boards make the
        // two outside flanks easy to follow from either elevator.
        b.plane(s * 40.F, deck + .03F, z, 12.F, 73.F, deep);
        b.plane(0, deck + .03F, z + s * 32.F, 67.9F, 8.F, deep);
        for (int j = -24; j <= 24; ++j) {
            const float offset = j * 1.45F;
            const auto wood = mix(bronze, iron, j % 3 ? .32F : .42F);
            b.plane(s * 40.F, deck + .045F, z + offset, 11.6F, 1.37F, wood);
            if (std::abs(j) < 23)
                b.plane(offset, deck + .045F, z + s * 32.F, 1.37F, 7.7F, wood);
        }
        b.plane(s * 45.25F, deck + .075F, z, .22F, 72, accent);
        b.plane(0, deck + .075F, z + s * 35.35F, 68, .22F, accent);
        b.box(s * 39.F, deck, z - s * 8.F, 4.4F, .86F, 11.F, chalk, true);
        for (int i = -2; i <= 2; ++i) {
            const auto c = i % 2 ? jade : pine;
            b.box(s * 39.F, deck + .86F, z - s * 8.F + i * 2.F, 4.F, 1.2F - .3F * std::abs(i),
                  1.95F, c);
        }
        tree(b, s * 39.F, z - s * 8.F, 5.95F, 16, deck + .86F);
        // Recessed bands of greenery on each windbreak, with bright route chevrons.
        for (int j = -9; j <= 9; ++j) {
            const float x = j * 1.48F;
            const float h = .6F + .32F * float(hash(81 + j) % 9);
            b.box(x, deck + 4.4F - h, z + s * 20.9F, 1.42F, h, .38F, j % 3 ? jade : pine);
            b.box(x, deck + 4.45F, z + s * 20.78F, .46F, 3.7F, .25F, bronze);
            b.box(x, deck + .35F, z + s * 19.21F, 1.38F, 2.45F, .15F, j % 2 ? glass : solar);
        }
        b.box(0, deck + 4.22F, z + s * 20.99F, 30, .22F, .62F, accent);
        for (int j = -1; j <= 1; ++j) {
            const Vec3 tip{s * (9.7F + 1.1F * j), deck + 2.2F, z + s * 20.85F};
            for (float m : {-1.F, 1.F})
                b.bar(tip, tip + Vec3{-s * .78F, .83F * m, 0}, .23F, accent);
        }
        // Matte tile joints, copper thresholds and suspended timber baffles.
        for (int j = -8; j <= 8; ++j) {
            const float at = z + 4.F * j;
            b.plane(s * 16.1F, lobby + .075F, at, 13.F, .078F, iron);
            b.plane(s * 4.72F, lobby + .075F, at, 9.4F, .064F, iron);
            b.box(s * 17.F, base - .42F, at, 11.F, .4F, .55F, bronze);
            b.box(s * 18.F, base - .45F, at, 6.F, .035F, .34F, foam);
        }
        for (int j = 0; j < 5; ++j) {
            b.plane(s * (1.F + 4.F * j), lobby + .077F, z, .071F, 71.F, iron);
            b.box(s * (3.F + j * 1.3F), base - .24F, z, .45F, .2F, 68.F, bronze);
        }
        // Frame each portal and keep a 12 m clear lane through the atrium.
        b.box(s * 8.6F, lobby + .08F, z, .25F, .01F, 71.F, accent);
        for (float t : {-1.F, 1.F}) {
            const float edge = z + t * 35.F;
            b.box(s * 18.F, lobby, edge, 15, 13, 2, glass, true);
            b.box(s * 39.F, lobby, edge, 18, 13, 2, glass, true);
            b.box(s * 27.75F, lobby + 3.4F, edge, 4.5F, 9.6F, 2, porcelain, true);
            for (float x : {11.F, 25.F, 30.5F, 46.F}) {
                b.box(s * x, lobby, edge, .85F, 13, 2.45F, porcelain, true);
                b.glow({s * x, lobby + .48F, edge + t * 1.25F}, north * t, .32F, 11.6F, accent);
            }
            for (int j = 0; j < 9; ++j) {
                const float x = s * (12.F + j * 1.45F);
                b.box(x, lobby + 1.F, edge - t * 1.13F, .32F, 10.7F, .25F, bronze);
                b.box(x, lobby + 1.F, edge + t * 1.13F, .32F, 10.7F, .25F, bronze);
            }
            b.box(s * 18.F, lobby + 4.2F, edge, 14.F, .38F, 2.8F, accent);
            b.box(s * 39.F, lobby + 4.2F, edge, 17.F, .38F, 2.8F, accent);
            // Recessed parking, reception islands and light wells flank the central route.
            b.drum({s * 12.F, lobby, z + t * 19.F}, 1.4F, 13, porcelain, true, 8);
            b.drum({s * 12.F, lobby, z + t * 19.F}, 1.54F, .51F, iron, true, 8);
            b.drum({s * 12.F, lobby + 2.35F, z + t * 19.F}, 1.43F, .18F, accent, false, 8);
            b.drum({s * 12.F, lobby + 2.68F, z + t * 19.F}, 1.43F, .09F, bronze, false, 8);
            b.drum({s * 12.F, lobby + 10.5F, z + t * 19.F}, 1.47F, .32F, accent, false, 8);
            b.bar({s * 12.F, lobby + 7.F, z + t * 19.F}, {s * 20.F, base, z + t * 25.F}, .9F, chalk,
                  true);
            b.box(s * 16.F, lobby, z + t * 9.F, 9.F, 1.15F, 2.4F, deep, true);
            b.box(s * 16.F, lobby + 1.15F, z + t * 9.F, 9.3F, .16F, 2.6F, chalk, true);
            b.panel({s * 16.F, lobby + .17F, z + t * 10.22F}, north * t, 8.F, .34F, accent, foam);
            for (float u : {-1.F, 1.F}) {
                const float x = s * (16.F + 2.F * u);
                b.box(x, lobby + 1.31F, z + t * 9.F, .24F, .46F, .24F, iron);
                b.box(x, lobby + 1.61F, z + t * 9.F, 1.55F, .78F, .14F, iron);
                b.glow({x, lobby + 1.99F, z + t * 9.09F}, north * t, 1.37F, .59F, ice);
            }
            grove(s * 16.F, lobby, z + t * 27.F, s == t ? 8 : 5);
            // Infantry galleries. Low soffits and narrow entries keep walkers out.
            b.box(s * 24.F, lobby, z + t * 20.F, 1.1F, 4.6F, 16, solar, true);
            b.box(s * 28.F, lobby + 4.1F, z + t * 21.F, 9, .5F, 23, porcelain, true);
            b.box(s * 47.F, lobby, z + t * 25.F, 2, 13, 18, glass, true);
            b.box(s * 47.F, lobby + 3.6F, z + t * 8.F, 2, 9.4F, 16, glass, true);
            b.plane(s * 27.5F, lobby + .08F, z + t * 19.F, .55F, 31, accent);
            b.box(s * 29.F, lobby + 3.96F, z + t * 22.F, .6F, .12F, 18, accent);
            b.bulb({s * 28.F, lobby + 3.85F, z + t * 22.F}, accent, .55F, 8.F);
            // An upper ledge overlooks reception from the wall of the atrium.
            b.box(s * 22.8F, lobby + 4.1F, z + t * 20.F, 1.4F, .5F, 17, porcelain, true);
            b.box(s * 22.2F, lobby + 4.6F, z + t * 21.F, .4F, .9F, 13, iron, true);
        }
        ramp_z(b, s * 28.F - 2.6F, s * 28.F + 2.6F, z - 9.5F, z + 9.5F, lobby + 4.6F, lobby, lobby,
               stone);
        b.box(s * 24.F, lobby + 4.1F, z, 2.5F, .5F, 19, iron, true);
        // Suspended ribs and a luminous ceiling spine between portal beams.
        for (int j = -5; j <= 5; ++j) {
            const float at = z + 6.F * j;
            b.bar({s * 2.F, base - .32F, at}, {s * 11.F, base - 1.25F, at}, .44F, chalk);
            b.box(s * 1.2F, base - .26F, at, .38F, .21F, 5.45F, accent);
            b.box(s * 1.2F, base - .39F, at, .21F, .04F, 5.F, foam);
        }
        b.bulb({0, base - 1.4F, z + s * 15.F}, foam, 1.2F, 23.F);

        // Twin suspended arrow signs lead to the recessed passenger galleries.
        b.box(s * 14.F, lobby + 6.F, z, 10, 1.95F, .46F, deep);
        for (float t : {-1.F, 1.F}) {
            b.box(s * 14.F + t * 4.5F, lobby + 7.95F, z, .12F, 5.05F, .12F, iron);
            b.box(s * 13.7F, lobby + 6.87F, z + t * .3F, 5.6F, .19F, .12F, foam);
            for (float u : {-1.F, 1.F})
                b.bar({s * 18.F, lobby + 7.F, z + t * .3F},
                      {s * 16.5F, lobby + 7.F + u * .7F, z + t * .3F}, .24F, accent);
        }
        // A continuous glass skin, layered floor plates, faceted outriggers and vertical fins.
        for (int j = 0; j < 35; ++j) {
            const float y = base + 1.7F + j * 4.92F;
            const auto tone = mix(deep, glass, .25F + .17F * float(j % 5));
            b.panel({0, y, z + s * 29.04F}, north * s, 63.9F, 4.54F, tone, solar);
            b.panel({s * 32.04F, y, z}, east * s, 57.9F, 4.54F, tone, glass);
            for (int bay = -5; bay <= 5; ++bay) {
                b.window({bay * 5.6F, y + 2.45F, z + s * 29.1F}, north * s, 4.82F, 3.35F, 439 + j,
                         10 + bay);
                if (std::abs(bay - s * 2.F) > 1.F)
                    b.window({s * 32.1F, y + 2.4F, z + bay * 5.F}, east * s, 4.3F, 3.35F, 791 + j,
                             10 + bay);
            }
            b.box(0, y + 4.55F, z + s * 29.12F, 64.F, .24F, .25F, iron);
            b.box(s * 32.12F, y + 4.55F, z, .25F, .24F, 58.F, iron);
            if (j % 7 == 6) {
                b.box(0, y + 4.05F, z + s * 29.4F, 64, .62F, .73F, porcelain);
                b.glow({0, y + 4.31F, z + s * 29.82F}, north * s, 63, .21F, accent);
                for (float t : {-1.F, 1.F})
                    b.bar({t * 31.F, y + 4.F, z + s * 29.44F}, {t * 20.F, y - 10.F, z + s * 29.44F},
                          .93F, porcelain);
            }
        }
        for (int i = -6; i <= 6; ++i) {
            const float x = i * 5.26F;
            b.box(x, base + 1.5F, z + s * 29.23F, .5F, deck - base - 3.F, .46F, chalk);
            if (std::abs(i * 4.7F - s * 10.F) > 5.F)
                b.box(s * 32.22F, base + 1.5F, z + 4.7F * i, .45F, deck - base - 3.F, .42F, iron);
        }
        // The shaft is offset along the canal. Each car opens outward in the
        // lobby and inward upstairs. Nothing protrudes into the moving volume.
        b.box(s * 31.7F, lobby, shaft, .6F, base - lobby, 8, iron, true);
        b.box(s * 40.3F, lobby + 4.F, shaft, .6F, roof - lobby - 4.F, 8, iron, true);
        b.box(s * 36.F, cap, shaft, 8, roof - cap, 8, porcelain, true);
        b.box(s * 31.4F, deck + 4.F, shaft, 1.2F, cap - deck - 4.F, 8, iron, true);
        for (float t : {-1.F, 1.F}) {
            b.box(s * 36.F, lobby, shaft + t * 4.5F, 8, roof - lobby, 1, iron, true);
            b.box(s * 40.F, base + 1.5F, shaft + t * 4.4F, .7F, deck - base - 3.F, .7F, accent);
            for (int i = 1; i < 38; ++i)
                b.panel({s * 36.F, lobby + 5.F * i, shaft + t * 3.94F}, -north * t, 6.F, .44F,
                        accent, foam);
        }
        for (bool top : {false, true}) {
            const float floor = top ? deck : lobby;
            const float x = s * (top ? 30.F : 42.F);
            const Vec3 face = east * (top ? -s : s);
            b.plane(x, floor + .095F, shaft, 4.F, 8.F, deep);
            for (int j = -3; j <= 3; ++j)
                b.plane(x, floor + .116F, shaft + j, 3.8F, .43F, accent);
            const Vec3 tip{s * (top ? 31.32F : 40.14F), floor + (top ? 4.5F : 6.F), shaft};
            for (float t : {-1.F, 1.F})
                b.bar(tip, tip + Vec3{0, top ? 1.15F : -1.15F, t * 2.F}, .34F, accent);
            b.glow(tip + face * .1F + up * (top ? -.34F : .34F), face, 6.F, .19F, accent);
        }
        // Open sky garden. The ring sits under a deeper canopy; planted islands
        // and staggered windbreaks let attackers cross between the two terraces.
        b.box(0, deck, z + s * 37.5F, 96, 1.15F, 1.F, porcelain, true);
        b.box(s * 47.5F, deck, z, 1.F, 1.15F, 74, porcelain, true);
        b.box(0, deck + 1.15F, z + s * 37.5F, 96, .13F, 1.F, bronze);
        b.box(s * 47.5F, deck + 1.15F, z, 1.F, .13F, 74, bronze);
        b.box(0, deck, z + s * 20.F, 30.F, cap - deck, 1.4F, deep, true);
        b.box(s * 21.F, deck, shaft, 1.5F, cap - deck, 14.F, porcelain, true);
        b.box(s * 21.F, deck, z - s * 7.F, 1.5F, cap - deck, 10.F, glass, true);
        b.box(s * 27.F, deck, z, 1.5F, 4.8F, 9.F, iron, true);
        b.box(s * 27.F, deck + 4.8F, shaft, 10.F, .65F, 13.F, deep, true); // Lift vestibule
        b.box(s * 17.F, deck, z - s * 22.F, 6, 2.3F, 2.2F, porcelain, true);
        b.bar({s * 21.F, deck, z + s * 15.F}, {s * 17.F, deck + 7.8F, z + s * 19.F}, 1.15F, chalk,
              true);
        b.glow({s * 21.8F, deck + 2.9F, shaft}, east * s, 12.F, .4F, accent);
        b.glow({0, deck + 3.15F, z + s * 19.25F}, -north * s, 26.F, .34F, accent);
        b.box(0, cap - .36F, z + s * 23.5F, 48.F, .36F, .86F, accent);
        b.bulb({s * 14.F, deck + 6.8F, z}, foam, 1.2F, 18.F);
        for (float t : {-1.F, 1.F}) {
            grove(s * 34.F, deck, z + t * 25.F, s == t ? 8 : 11);
            grove(s * 9.F, deck, z + t * 29.F, s == t ? 3 : 4);
            b.box(s * 10.F, deck, z + t * 9.F, 6, 1.12F, 2.4F, iron, true);
            b.box(s * 10.F, deck + 1.12F, z + t * 9.F, 6.1F, .18F, 2.5F, bronze);
            b.drum({s * 18.F, deck, z + t * 16.F}, 1.1F, cap - deck, chalk, true, 8);
            for (int j = 0; j < 6; ++j)
                b.box(s * (32 + 2.F * j), deck + 7.F, z + t * 25.F, .48F, .38F, 12.F, bronze);
            for (float u : {-1.F, 1.F})
                b.box(s * 37.F, deck + 6.65F, z + t * 25.F + u * 5.4F, 11.F, .38F, .54F, iron);
            b.box(s * 40.F, deck, z + t * 30.4F, .62F, 6.65F, .62F, iron, true);
            b.box(s * 32.F, deck, z + t * 19.6F, .62F, 6.65F, .62F, iron, true);
        }
    }
}

void lock_detail(Block &b, float x, float z, float x0, float x1, bool center) {
    const float outer = center ? city_layout::bridgeHalf : 13.F;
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
    // The tallest perimeter buildings have open crowns. Keep the large cutouts
    // beyond the flight boundary, where the skyline can vary freely.
    if (height > 61.F && seed % 3 != 0) {
        const Facade crown{b, foot + up * (height - .02F), normal, w};
        const float h = w * .56F;
        for (float s : {-1.F, 1.F}) {
            crown.solid(s * w * .32F, 0, w * .23F, h, 0, w * .61F, solar);
            crown.solid(s * w * .38F, 0, w * .13F, h, 0, w * .71F, porcelain);
            crown.solid(s * w * .38F, h, w * .13F, s > 0 ? 4.F : 1.F, 0, w * .47F, iron);
        }
        crown.solid(0, h - 4.5F, w * .64F, 4.5F, 0, w * .52F, porcelain);
        crown.solid(0, h - 5.1F, w * .41F, .6F, 0, w * .53F, trim);
        b.glow(crown.at(0, h - 4.8F, w * .27F), normal, w * .41F, .6F, trim);
        b.bulb(crown.at(w * .38F, h + 4.31F, 0), vermilion, 1.3F, 0, Block::Kind::beacon);
        return;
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
