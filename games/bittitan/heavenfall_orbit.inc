// The visible cap is sampled in a plane tangent to the substation point.
// Keep the atmosphere, coast, weather and light network in that same frame.
namespace limb {
constexpr float pi = std::numbers::pi_v<float>;
const Vec3 axis = normalized(Vec3{.48F, -.37F, .8F});
const Vec3 horizontal = normalized(cross(up, axis));
const Vec3 vertical = cross(axis, horizontal);
float ease(float a, float b, float v) {
    const float t = std::clamp((v - a) / (b - a), 0.F, 1.F);
    return t * t * (3 - 2 * t);
}
float unit(unsigned key) {
    return (hash(key) & 65535u) / 65535.F;
}
float noise(float u, float v) {
    const float x = std::floor(u), y = std::floor(v);
    const unsigned k = unsigned(int(x)) * 65713u + unsigned(int(y));
    const float dx = ease(0, 1, u - x);
    return std::lerp(std::lerp(unit(k), unit(k + 65713u), dx),
                     std::lerp(unit(k + 1), unit(k + 65714u), dx), ease(0, 1, v - y));
}
float layers(float u, float v) {
    float field = 0;
    for (float weight : {.48F, .26F, .14F, .08F, .04F}) {
        field += weight * noise(u, v);
        const float x = u;
        u = 1.6F * x - 1.31F * v + 21;
        v = 1.31F * x + 1.6F * v;
    }
    return field;
}
Vec3 surface(float u, float v) {
    constexpr float radius = 1840, extent = 858;
    const float depth = 2380 - std::sqrt(radius * radius - extent * extent * (u * u + v * v));
    return axis * depth + horizontal * (u * extent) + vertical * (v * extent);
}
float incidence(float u, float v) {
    return -.82F * u + .51F * v - .18F;
}
float coast(float u, float v) {
    const float ridge = layers(u * 6 + 100, v * 7 + 11);
    return ridge + .45F * layers(u * 17, v * 11) + .26F * u + .1F * v;
}
// Differential rotation winds the soft fronts into narrow cloud streets and a clear eye.
float cyclone(float &u, float &v, float x, float y, float radius, float turn) {
    const float dx = u - x, dy = v - y;
    const float r = std::sqrt(dx * dx + dy * dy) / radius;
    if (r > 1)
        return 1;
    const float angle = turn * (1 - r) * (1 - r);
    const float c = std::cos(angle), s = std::sin(angle);
    u = x + c * dx - s * dy;
    v = y + c * dy + s * dx;
    return ease(.05F, .12F, r);
}
Color surface_light(float u, float v, float radius) {
    const float shore = coast(u, v);
    const float land = ease(.745F, .772F, shore);
    const float reefs = ease(.69F, .75F, shore);
    const float sunlight = incidence(u, v);
    const float day = ease(-.11F, .27F, sunlight);
    const auto ocean = mix(Color{.046F, .18F, .39F}, Color{.17F, .43F, .55F}, reefs);
    auto earth =
        mix(ocean, mix(Color{.26F, .42F, .43F}, Color{.58F, .51F, .4F}, ease(.79F, 1.09F, shore)),
            land);
    float eye = cyclone(u, v, -.51F, .38F, .31F, 9.8F);
    eye *= cyclone(u, v, -.025F, .72F, .26F, -7.7F);
    eye *= cyclone(u, v, -.62F, -.27F, .23F, -8.5F);
    float x = u + .18F * (layers(9 * u, 8 * v) - .5F);
    float y = v + .28F * (layers(6 * v + 7, 5 * u) - .5F);
    float vapor = layers(14 * x + y * 7, 29 * y - 7 * x);
    vapor += .65F * layers(6 * x, 11 * y + 13) + .38F * noise(x * 75, y * 116);
    const float cloud = eye * ease(.9F, 1.26F, vapor);
    earth = mix(earth, mix(Color{.49F, .65F, .82F}, foam, ease(.92F, 1.22F, vapor)), cloud);
    const auto night = mix(Color{.014F, .031F, .079F}, Color{.048F, .096F, .17F}, cloud);
    const auto twilight =
        mix(night, Color{.79F, .51F, .44F}, .45F * cloud * ease(-.11F, .135F, sunlight));
    auto lit = mix(twilight, earth, day);
    // Blue aerial perspective thickens as we look through the edge of the atmosphere.
    const auto haze = mix(Color{.049F, .13F, .32F}, Color{.32F, .61F, .91F}, day);
    lit = mix(lit, haze, .54F * ease(.48F, 1.F, radius));
    return mix(lit, mix(Color{.12F, .35F, .72F}, Color{.73F, .91F, 1}, day),
               ease(.925F, 1.F, radius));
}
// Sunlight rakes across the western escarpment. Keep the canyon and crater
// relief in the same projection as the settlements so a moving camera sees
// the same features from the train and from the departing pod.
float mars_sun(float u, float v) {
    return -.74F * u + .48F * v + .17F;
}

Color mars_light(float u, float v, float radius) {
    const float warp = layers(7 * u + 19, 8 * v - 31) - .5F;
    const float rocky = layers(28 * u + 8 * warp, 34 * v);
    const float sand = layers(5 * u + 2 * warp, 7 * v - 1.4F * u);
    const float plateau = ease(.27F, .68F, sand + .22F * warp + .25F * (rocky - .5F));
    auto regolith = mix(Color{.33F, .178F, .135F}, Color{.95F, .505F, .257F}, plateau);
    regolith = tint(regolith, .78F + .39F * rocky + .14F * noise(u * 93, v * 96));

    // Overlapping troughs split into a fan at the eastern end. A narrow
    // bright wall and a broad shadow remain visible at the orbital scale.
    const float reach = ease(-.68F, -.37F, u) * ease(.36F, -.025F, u);
    const float trough = v - .079F + .155F * u + .11F * warp + .023F * (rocky - .5F);
    const float fork = .11F * ease(-.4F, .09F, u);
    for (int branch : {-1, 0, 1}) {
        const float d = trough + branch * (.033F + fork);
        const float w = (branch ? .014F : .033F) * reach;
        const float slope = ease(w + .013F, w, std::abs(d + .012F)) * reach;
        regolith = mix(regolith, Color{1, .68F, .38F}, .73F * slope);
        const float trench = ease(w + .006F, .24F * w, std::abs(d)) * reach;
        regolith = mix(regolith, Color{.23F, .095F, .066F}, .91F * trench);
    }

    // Crater rims catch the light on the far wall. The bowls blend into
    // the surrounding regolith instead of reading as circles drawn on top.
    struct Basin {
        float x, y, size;
    };
    constexpr Basin basins[]{{-.48F, .54F, .123F}, {-.235F, .36F, .068F}, {-.17F, .392F, .031F},
                             {-.61F, -.19F, .15F}, {.046F, -.17F, .108F}, {.184F, -.07F, .042F},
                             {.34F, .58F, .088F},  {-.37F, -.28F, .047F}, {-.07F, .757F, .051F}};
    for (auto basin : basins) {
        const float dx = (u - basin.x) / basin.size;
        const float dy = (v - basin.y) / basin.size;
        const float r2 = dx * dx + dy * dy;
        if (r2 > 2.25F)
            continue;
        const float r = std::sqrt(r2) + .22F * (rocky - .5F);
        const float slope =
            ease(.27F, .02F, std::abs(r - .81F)) - .62F * ease(.31F, .02F, std::abs(r - 1.14F));
        regolith = tint(regolith, 1.F - .18F * ease(1.F, .4F, r) + slope * (.46F * dx - .31F * dy));
    }
    const float polarCap = ease(.874F, .926F, v - .115F * u + .13F * warp + .065F * (rocky - .5F));
    regolith = mix(regolith, Color{.99F, .935F, .85F}, .92F * polarCap);
    const float dust = layers(8 * u, 47 * v + 10 * warp - 5 * u);
    const float plume = ease(.42F, .77F, dust) * ease(.32F, .68F, sand);
    regolith = mix(regolith, Color{1, .79F, .535F}, .49F * plume);
    const float sun = mars_sun(u, v);
    const float day = ease(-.13F, .28F, sun);
    const auto night = mix(Color{.033F, .027F, .041F}, Color{.14F, .066F, .053F}, sand);
    const auto surfaceColor = mix(night, regolith, day);
    const auto haze = mix(Color{.153F, .064F, .046F}, Color{1, .69F, .416F}, day);
    return mix(surfaceColor, haze,
               .27F * ease(.58F, .96F, radius) + .54F * ease(.97F, 1.F, radius));
}

enum class Planet { earth, mars };
template <Planet body> void globe(Block &b) {
    // Cache adjacent rings. Spend most samples above the local horizon.
    constexpr bool martian = body == Planet::mars;
    constexpr int steps = martian ? 204 : 136, slices = martian ? 560 : 368;
    constexpr int upper = martian ? 440 : 312;
    constexpr std::array edge{1.003F, 1.007F, 1.015F, 1.031F, 1.05F};
    constexpr std::array rim{Color{.96F, 1, 1}, Color{.46F, .85F, 1}, Color{.14F, .43F, .92F},
                             Color{.055F, .154F, .38F}, Color{.021F, .035F, .075F}};
    constexpr std::array marsRim{Color{1, .897F, .731F}, Color{1, .625F, .326F},
                                 Color{.646F, .225F, .108F}, Color{.18F, .063F, .045F},
                                 Color{.022F, .023F, .042F}};
    std::array<birch::DrawVertex, slices> ring{};
    for (int i = 0; i <= steps + int(edge.size()); ++i) {
        auto prev = ring;
        const float r = i <= steps ? float(i) / steps
                                   : std::lerp(1.F, edge[i - steps - 1], martian ? .53F : 1.F);
        for (int j = 0; j < slices; ++j) {
            const float a = j < upper ? -2.58F + j * (4.23F / upper)
                                      : 1.65F + (j - upper) * ((2 * pi - 4.23F) / (slices - upper));
            const float u = r * std::sin(a), v = r * std::cos(a);
            Color c;
            if (i <= steps)
                c = martian ? mars_light(u, v, r) : surface_light(u, v, r);
            else {
                const auto hue = (martian ? marsRim : rim)[i - steps - 1];
                const float sunlight = martian ? mars_sun(u, v) : incidence(u, v);
                c = tint(hue, .42F + .58F * ease(-.65F, .25F, sunlight));
            }
            ring[j] = {surface(u, v), up, c};
        }
        if (i == 0)
            continue;
        for (int j = 0; j < slices; ++j) {
            const int next = (j + 1) % slices;
            b.draw->vertices.insert(b.draw->vertices.end(), {prev[j], ring[j], ring[next], prev[j],
                                                             ring[next], prev[next]});
        }
    }
}

void fleck(Block &b, Vec3 p, Vec3 x, Vec3 y, Color c) {
    for (auto corner : {p - x, p + y, p + x, p - x, p + x, p - y})
        b.draw->vertices.push_back({corner, up, c});
}
void cities(Block &b) {
    // Each urban core has a dense centre and several strings of smaller towns.
    for (unsigned i = 1; i <= 225; ++i) {
        const float u = unit(i * 907) - .22F, v = unit(i * 9181) - .13F;
        if (incidence(u, v) > -.01F || u * u + v * v > .89F || coast(u, v) < .76F)
            continue;
        for (unsigned j = 0; j < 38; ++j) {
            const float a = (j % 5) * 2.39F + i * .61F;
            const float r = j * j * .000047F;
            const float x = u + r * std::cos(a) + .006F * (unit(i * 70 + j) - .5F);
            const float y = v + r * std::sin(a) + .006F * (unit(i * 90 + j) - .5F);
            const float glow = ease(.03F, -.16F, incidence(x, y));
            const float scale = (j < 2 ? 1.5F : .34F + unit(i * 67 + j) * .71F) * glow;
            if (scale < .2F || x * x + y * y > .94F)
                continue;
            fleck(b, surface(x, y) - axis * .7F, horizontal * scale, vertical * (.79F * scale),
                  tint(j % 3 ? honey : foam, glow * (j < 3 ? 1.F : .8F)));
        }
    }
}

void settlements(Block &b) {
    // Distant street grids follow the night side of the terminator.
    for (unsigned i = 1; i <= 23; ++i) {
        const float u = .12F + .67F * unit(710 + i);
        const float v = 1.21F * unit(801 + i) - .69F;
        const float light = ease(.08F, -.19F, mars_sun(u, v));
        if (u * u + v * v > .77F || light < .15F)
            continue;
        for (int j = -6; j <= 6; ++j)
            for (int k = -2; k <= 2; ++k) {
                if (unit(i * 103 + j * 5 + k) > .78F - .076F * std::abs(j))
                    continue;
                const float x = u + .0042F * j - .0017F * k;
                const float y = v + .0017F * j + .0042F * k;
                const auto p = surface(x, y) - axis * .74F;
                const float size = j == 0 ? 1.33F : .76F;
                fleck(b, p, horizontal * size, vertical * size, tint(k == 0 ? foam : honey, light));
            }
    }
}

void stars(Block &b) {
    for (unsigned i = 1; i < 3200; ++i) {
        const float a = unit(i) * 2 * pi;
        const float y = unit(i + 3277) * 1.6F - .6F;
        const float r = std::sqrt(std::max(0.F, 1 - y * y));
        const Vec3 p = Vec3{r * std::sin(a), y, r * std::cos(a)} * 1220;
        const auto x = normalized(cross(up, p));
        const auto h = normalized(cross(p, x));
        const float shine = unit(i + 8192);
        const float size = .48F + shine * shine * .99F;
        auto c = tint(i % 7 ? Color{.74F, .84F, 1.F} : Color{1, .86F, .67F}, .39F + shine * .61F);
        fleck(b, p, x * size, h * size, c);
        if (i % 71 == 0) {
            fleck(b, p, x * .51F, h * 5, c);
            fleck(b, p, x * 4, h * .48F, c);
        }
    }
}
} // namespace limb

namespace ring_city {
constexpr float radius = 134, axisHeight = 109;
constexpr float sector = 11.4F * limb::pi / 180;
constexpr Color slateBlue{.17F, .265F, .36F}, opal{.98F, .912F, .78F}, lightGold{1, .735F, .35F},
    juniper{.215F, .43F, .21F};
float angle(int row) {
    return 61.F * limb::pi / 180 + (row - 4) * sector;
}
Vec3 rotate(float a, Vec3 p) {
    const float c = std::cos(a), s = std::sin(a);
    return {p.x, p.y * c - p.z * s, p.y * s + p.z * c};
}
Vec3 deck(float a, float x, float height) {
    return rotate(a, {x, height - radius, 0}) + up * axisHeight;
}

// A double expressway traces the spin radius all the way around the city.
// Cars straddle two structural bents to give the arc a human scale.
void railway(Block &b, int row, float x) {
    const float a = angle(row);
    for (int i = 0; i < 3; ++i) {
        auto p = [&](int n, float dx, float h) {
            return deck(a + (n / 3.F - .5F) * sector, x + dx, h);
        };
        b.bar(p(i, 0, 16), p(i + 1, 0, 16), 5, slateBlue);
        for (float s : sides) {
            b.bar(p(i, s * 2.55F, 15), p(i + 1, s * 2.55F, 15), .9F, opal);
            b.bar(p(i, s * 2.55F, 17), p(i + 1, s * 2.55F, 17), .73F, lightGold);
            if ((x < 0 && row >= 9 && row <= 11) || (x > 0 && row >= 16 && row <= 18)) {
                b.bar(p(i, s * 1.09F, 20), p(i + 1, s * 1.09F, 20), 3.1F, slateBlue);
                b.bar(p(i, s * 2.65F, 19), p(i + 1, s * 2.65F, 19), 1.05F, brass);
                b.bar(p(i, s * 2.65F, 21.5F), p(i + 1, s * 2.65F, 21.5F), .59F, enamel);
            }
        }
        if (!i) {
            b.bar(p(i, 0, 0), p(i, 0, 14), 2.5F, opal);
            b.bar(p(i, 0, 7), p(i + 1, 0, 15), 1.3F, opal);
        }
    }
}

// Terrace stacks at the waterline give way to tall glass blades at the crown.
// Windows are cut into broad continuous bands, avoiding subpixel window grids.
void tower(Block &b, float x, float height, unsigned seed) {
    const float w = 12.F + seed % 13, d = std::min(15.F, 10 + float((seed >> 8) % 7));
    const Color finish = seed % 7 == 0 ? slateBlue : seed % 3 ? opal : porcelain;
    const Color panes = mix(glass, Color{.29F, .46F, .58F}, limb::unit(seed + 9));
    const Color light = (seed % 7 < 5) ? lightGold : ice;
    const float side = (seed & 2) ? 1.F : -1.F;
    const float offset = side * (w * .5F - 1.F);
    b.box(x, -.4F, 0, w, height, d, panes);
    b.box(x + offset, 0, 0, 2.6F, height + 1.1F, d + .78F, finish);
    b.box(x - offset * .94F, 0, 0, .92F, height, d + .73F, finish);
    b.box(x, height - .65F, 0, w + 1.22F, 1.65F, d + .95F, finish);
    const float face = x > 0 ? -1.F : 1.F;
    for (float y = 1; y < height - 4; y += 6.F) {
        const unsigned n = hash(seed + unsigned(y) * 11);
        if (n % 3)
            b.panel({x + face * (w * .5F + .36F), y + .25F, 0}, east * face, d - .35F, .81F, finish,
                    finish);
        for (float s : sides) {
            const auto at = Vec3{x, y, s * (.5F * d + .1F)};
            b.panel(at, north * s, w, .74F, iron, finish);
            if (n % 5 != 1) {
                const float window = 2.75F + float(n % 6);
                b.panel(at + Vec3{float(int(n % 5) - 2), 1.46F, 0}, north * s, window, 2.23F,
                        n % 3 ? light : panes, n % 3 ? enamel : porcelain);
            }
        }
    }
    if (height > 44) {
        // Narrow service fin, spire and an interrupted ribbon of gold at the cap.
        b.box(x + offset, 0, 0, .84F, height + 5, d + 1.08F, light);
        b.box(x + offset, height, 0, .55F, 7.F + seed % 11, .62F, foam);
        b.box(x, height + 1, 0, w * .6F, 2.1F, d * .68F, iron);
        b.box(x, height - 5, 0, w + 1, .92F, d + 1.16F, light);
    } else if (seed % 3) {
        b.box(x, height + .98F, 0, w * .75F, 1.17F, d * .79F, juniper);
        for (int j = -1; j <= 1; ++j) {
            const float h = 2 + (hash(seed + j) % 5) * .68F;
            b.box(x + j * 4.F, height + 1.9F, j * 1.6F, 4.2F, h, 4.8F,
                  mix(juniper, Color{.58F, .68F, .18F}, limb::unit(seed + j)));
        }
    }
}
void terrace(Block &b, int row, int j, Condition condition) {
    const unsigned seed = hash(unsigned(row * 43 + j));
    const float x = j * 32.F;
    const float curve = std::abs(float(row - 14));
    const bool exterior = std::abs(j) >= 6;
    const bool lip = condition == Condition::breached && row >= 18 && !exterior;
    const float span = 2 * radius * std::tan(.5F * sector);
    // Stagger the torn edge to break the regular spacing of the ring sections.
    if (lip && row >= 18 + int(hash(j + 41) % 4))
        return;
    // The only moving panel in the occupied cylinder is the escape lock.
    // All other bays, including the inverted neighbourhood, have a deck.
    if (condition == Condition::intact && row == 22 && j == -4) {
        for (float s : sides) {
            b.box(x + s * 14, -8, 0, 4, 9, span + .4F, iron);
            b.box(x + s * 12, .91F, 0, .85F, .37F, span, lightGold);
            b.box(x, -8, s * (span * .5F - 1), 25, 9, 2.2F, slateBlue);
        }
        return;
    }
    b.box(x, -8, 0, 32, 8, span + .22F, basalt);
    b.box(x, 0, 0, 32, .42F, span, stone);
    if (lip) {
        b.box(x, -7, -span * .5F, 31.6F, 6.7F, .65F, iron);
        for (int i = -2; i < 3; ++i) {
            const float start = x + 6.1F * i;
            const float length = 4.F + hash(seed + i) % 10;
            b.box(start, -5, -span * .5F, 3, 3, length, i % 2 ? stone : brass);
        }
    }
    const float shift = float(int(seed % 7) - 3);
    // The railway cuts through service yards between the residential blocks.
    if (j == -6 || j == 7 || (row == 4 && !exterior)) {
        b.box(x, 0, 0, 23, 2, 12, slateBlue);
        b.box(x, 2, 0, 21, .24F, 10, brass);
        return;
    }
    const float energy = std::max(0.F, 1.F - curve * .148F);
    const float low = 6.F + float(seed % 19);
    float h = low + energy * (.2F + .8F * limb::unit(seed + 3)) * 63;
    if (exterior)
        h += 7 + (seed >> 13) % 13;
    if (!exterior && row == 5)
        h = std::min(h, 15.F);
    if (row >= 22 && !exterior)
        h = std::min(h, 9.F);
    if (condition == Condition::breached && row == 14 && (j == 8 || j == -8))
        h = 125;
    tower(b, x + shift, h, seed);
    if (seed % 3 == 0) {
        const float z = (seed % 2 ? 1.F : -1.F) * 10.F;
        b.box(x, .3F, z, 23, 2.5F, 4, opal);
        b.box(x, 2.8F, z, 21, 1.3F, 3.7F, juniper);
    }
}

constexpr float rimPitch = 2 * limb::pi / outer_ring::count;
Vec3 rim_point(float index, float h, float z, float pitch) {
    const float a = index * pitch;
    const float r = outer_ring::radius - h;
    return outer_ring::hub + Vec3{std::sin(a) * r, -std::cos(a) * r, z};
}

void rim_modules(Block &b, int begin, int end, Condition condition) {
    const float pitch = condition == Condition::intact ? rimPitch : .079F;
    for (int i = begin; i < end; ++i) {
        const float k = float(i);
        const float a = (k + .5F) * pitch;
        const auto at = rim_point(k + .5F, 0, 0, pitch);
        place(b, at, 0, a, [&] {
            b.box(0, 0, 0, 22, 16, 31, slateBlue);
            b.box(0, 1, 0, 22, 2, 32, porcelain);
            b.box(0, 13, 0, 22, 2, 32, opal);
            b.box(0, 12, -16, 22, .65F, .6F, honey);
            for (int j = -3; j <= 3; ++j) {
                const auto n = hash(unsigned(i * 53 + j));
                b.box(j * 2.8F, 8, -15.64F, 2.03F, 2.1F, .41F, n % 4 == 0 ? lightGold : glass);
                b.box(j * 2.8F, 4.5F, -15.64F, 2.03F, 2.1F, .41F, n % 6 == 1 ? ice : basalt);
            }
            b.box(-9, 0, 0, 2.4F, 17, 33, porcelain);
            b.box(-9, 1, -16.6F, 1.84F, 11, .52F, brass);
            b.box(0, 16, 0, 17, 3, 22, iron);
            // A service spine runs across the outer face, interrupted only
            // where a module separates. The panel roots bolt to both spars.
            if (condition == Condition::intact) {
                for (float s : sides) {
                    b.box(0, -1.75F, 12.7F * s, 22.5F, 1.8F, 2.9F, iron);
                    b.box(0, -.77F, 14.31F * s, 22.5F, .51F, .44F, brass);
                    b.box(0, 10.7F, 15.82F * s, 21.95F, .6F, .7F, ice);
                }
                b.box(0, 18.75F, 0, 15, 2.7F, 5.26F, slateBlue);
                b.box(0, 21.4F, 0, 14, .46F, 5.5F, porcelain);
            }
            if (i % 3 == 0) {
                b.box(0, -8, 0, 13, 8, 23, basalt);
                b.box(0, -8, 0, 12, 1, 24, amber);
            }
            if (i == 8 || i == 4 || (i >= 16 && i % 8 == 0)) {
                // Folded solar wings catching the last sunlight over the dock.
                b.box(0, -43, 0, 2.4F, 43, 2.4F, stone);
                if (condition == Condition::intact) {
                    for (float y : {-40.F, -11.F}) {
                        b.box(0, y, 0, 46, 1.17F, 1.4F, porcelain);
                        b.box(0, y - .64F, 0, 4.1F, 2.5F, 3.7F, iron);
                    }
                    b.box(0, -3, 0, 5, 3.2F, 6, bronze);
                }
                for (float s : sides) {
                    b.box(13 * s, -43, 0, 20, 36, .84F, brass);
                    for (int j = 0; j < 6; ++j)
                        b.box(13 * s, -42.6F + j * 5.9F, 0, 19.3F, 5.55F, 1.02F,
                              j % 3 ? solar : slateBlue);
                    for (int j = -1; j < 2; ++j)
                        b.box(13 * s + j * 5, -43, 0, .21F, 36, 1.1F, amber);
                }
            }
        });
    }
}

// The multiplayer battle starts after the break, with a static debris field.
void torn_arc(Block &b) {
    rim_modules(b, -3, 12, Condition::breached);
    const auto point = [](float index, float h, float z) { return rim_point(index, h, z, .079F); };
    const auto end = point(12, 5, 0);
    for (int j = -6; j <= 6; ++j) {
        const auto n = hash(j + 39);
        const float q = 12.F + .1F * (2 + n % 12);
        b.bar(point(11.8F, 5, j * 2.F), point(q, 1.F + n % 13, j * 2.5F), 1.11F,
              j % 2 ? coal : brass);
    }
    for (unsigned j = 0; j < 105; ++j) {
        const auto p = end + Vec3{124 * limb::unit(75 + j) - 41, 145 * limb::unit(j + 3) - 23,
                                  65 * limb::unit(540 + j) - 32};
        const float size = .6F + 4 * limb::unit(190 + j);
        place(b, p, j * 8.31F, j * 3.87F, [&] {
            b.box(0, 0, 0, size, 1.5F * size, size * .35F,
                  j % 4 == 0 ? brass
                  : j % 3    ? porcelain
                             : iron);
        });
    }
}
} // namespace ring_city

void skyline(Block &b, int row, Condition condition) {
    using namespace ring_city;
    const float a = angle(row), c = std::cos(a), s = std::sin(a);
    const auto first = b.draw->vertices.size();
    for (int j = -10; j <= 10; ++j)
        terrace(b, row, j, condition);
    // Draw the straight architecture in each chord's local gravity frame.
    const Vec3 origin = deck(a, 0, 0);
    auto rotateLocal = [&](Vec3 p) { return Vec3{p.x, p.y * c - p.z * s, p.z * c + p.y * s}; };
    for (auto i = first; i < b.draw->vertices.size(); ++i) {
        auto &v = b.draw->vertices[i];
        v.position = origin + rotateLocal(v.position);
        v.normal = rotateLocal(v.normal);
        if (v.color.r > .93F && v.color.b < .55F)
            v.normal = up;
    }
    railway(b, row, -192);
    railway(b, row, 224);
}

void orbital_sky(Block &b) {
    limb::globe<limb::Planet::earth>(b);
    limb::cities(b);
    limb::stars(b);
}

void martian_sky(Block &b) {
    limb::globe<limb::Planet::mars>(b);
    limb::settlements(b);
    limb::stars(b);
}

void orbit(Block &b) {
    orbital_sky(b);
    ring_city::torn_arc(b);
}
