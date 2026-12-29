// The match clock drives the front, leaf motion, rain impacts and lightning.
namespace uplink_fx {

struct RainforestTuft {
    Vec3 root;
    float height, phase;
    unsigned seed;
    bool fern;
};

inline float unit_hash(unsigned v) noexcept {
    return static_cast<float>(v & 255U) / 255.F;
}

inline float grid_noise(int x, int z, unsigned salt) noexcept {
    unsigned h =
        static_cast<unsigned>(x) * 0x77783b23U + static_cast<unsigned>(z) * 0x9e3779b9U + salt;
    h = (h ^ (h >> 16U)) * 0x85ebca6bU;
    return static_cast<float>((h ^ (h >> 13U)) & 65535U) / 65536.F;
}

// Immutable world-anchored tropical grass and fern tufts across the North rainforest
// terrace and arrival clearings. Sampled once; bent dynamically each frame by wind_at().
inline const std::vector<RainforestTuft> &rainforest_tufts() {
    static const std::vector<RainforestTuft> tufts = [] {
        std::vector<RainforestTuft> out;
        out.reserve(520);
        for (int ix = -62; ix <= 62; ++ix) {
            for (int iz = -44; iz <= 34; ++iz) {
                const unsigned seed = static_cast<unsigned>(
                    birch::CellHash::mix(unsigned((ix + 97) * 313 + iz + 89)));
                const float x = (float(ix) + unit_hash(seed) - .5F) * .82F;
                const float z = (float(iz) + unit_hash(seed >> 8U) - .5F) * .82F;
                const float ax = std::abs(x), az = std::abs(z);
                // Keep paved indoor halls, catwalks, stairs and cooling pools clear.
                const bool northTerrace =
                    ax < 23.2F && z < -20.2F && z > -34.0F &&
                    !(ax < 5.2F && z > -31.2F && z < -21.8F) &&    // Hydro pavilion floor
                    !(ax > 5.2F && ax < 19.0F && z < -28.3F) &&    // Cooling pools
                    std::abs(z - uplink::intake_path(ax)) > 1.25F; // Dry dirt footpath
                const bool junglePerimeter = ax > 33.5F && ax < 50.2F && az > 12.2F && az < 24.6F &&
                                             std::abs(ax - 46.F) > 1.8F &&
                                             std::abs(az - 20.4F) > 1.F; // Keep spawn pads clear
                if (!northTerrace && !junglePerimeter)
                    continue;
                const float patch =
                    .5F + .25F * (std::sin(x * .52F + z * .21F) + std::cos(z * .74F));
                if (unit_hash(seed >> 16U) > .28F + .52F * patch)
                    continue;
                const float y = uplink::ground(x, z);
                const bool fern = (seed & 7U) == 0U;
                const float h = (fern ? .42F : .22F) + .38F * patch + .27F * unit_hash(seed >> 24U);
                out.push_back({{x, y - .03F, z}, h, x * .61F + z * .83F, seed, fern});
            }
        }
        return out;
    }();
    return tufts;
}

// The hall keeps its own fill level when the sky opens up. Restrict the volume
// to the inside faces so the shell and service roof still receive sun and rain.
inline void shade_hall(birch::LightingVolume &lights, const birch::CameraView &camera) {
    lights.bounds = {{-15.85F, -.15F, -11.85F}, {15.85F, 7.99F, 11.85F}};
    lights.ambient = .20F + .11F * camera.atmosphere.ambient[1];
    lights.hazeDensity = .006F;
    lights.hazeColor = {.11F, .25F, .31F};
}

// Each tuft of segmented blades shares a root. As a gust climbs a bank
// the upper segments bend further than the first, without tearing at the joints.
inline void append_wind_flora(DrawList &scene, const birch::WeatherSample &weather, Vec3 eye,
                              Vec3 forward, float seconds) {
    constexpr std::array<Vec3, 5> fan{
        {{.95F, 0, .31F}, {-.58F, 0, -.81F}, {-.1F, 0, .99F}, {.73F, 0, -.68F}, {-.93F, 0, .38F}}};
    for (const auto &plant : rainforest_tufts()) {
        const Vec3 delta = plant.root - eye;
        const float d2 = lengthSquared(delta);
        if (d2 > 40.F * 40.F || dot(delta, forward) < -1.5F)
            continue;
        const float distance = std::sqrt(d2);
        const float h = plant.height * std::clamp((40.F - distance) * .19F, 0.F, 1.F);
        const Vec3 wind = weather.wind_at(plant.root);
        const Vec3 lean = wind * (.023F + .004F * std::sin(plant.phase + seconds * 4.3F));
        const float drop = .62F * lengthSquared(lean);
        const Color tip =
            blend({.22F, .48F, .27F}, {.59F, .73F, .21F}, unit_hash(plant.seed >> 13U));
        const int count = distance > 22.F ? 3 : 5;
        for (int j = 0; j < count; ++j) {
            const Vec3 axis = fan[(plant.seed + j) % fan.size()];
            const float scale = h * (.6F + .45F * unit_hash(plant.seed >> (j * 5)));
            const Vec3 across = Vec3{axis.z, 0, -axis.x} * (plant.fern ? .118F : .066F);
            const Vec3 n = normalized(Vec3{axis.x, .75F, axis.z});
            const float spread = plant.fern ? .68F : .39F;
            const Vec3 mid =
                plant.root +
                (axis * (.27F * spread) + lean * .21F + Vec3{0, .61F - .17F * drop, 0}) * scale;
            const Vec3 end =
                plant.root +
                (axis * spread + lean + Vec3{0, (plant.fern ? .69F : 1.F) - drop, 0}) * scale;
            const DrawVertex root{plant.root, n, {.055F, .18F, .14F}};
            const DrawVertex a{mid - across, n, shade(tip, .63F)};
            const DrawVertex b{mid + across, n, shade(tip, .78F)};
            const DrawVertex c{end, n, tip};
            scene.vertices.insert(scene.vertices.end(), {root, a, b, b, a, c});
        }
    }
}

// One world-space, depth-tested channel per strike. Subdivide each span
// independently of time so its forks stay still as the flash dies.
inline void draw_lightning_bolt(DrawList &alpha, Vec3 eye, std::size_t strike, float intensity) {
    const Vec3 foot = uplink::lightningSites[strike];
    const int site = static_cast<int>(strike);
    const auto section = [&](Vec3 a, Vec3 b, float width) {
        const Vec3 across = normalized(cross(b - a, eye - a));
        for (float scale : {7.F, 2.25F, 1.F}) {
            const Vec3 side = across * (width * scale);
            const Color col{.94F, .98F, 1.F,
                            intensity * (scale > 3.F   ? .1F
                                         : scale > 1.F ? .4F
                                                       : 1.F)};
            for (Vec3 p : {a - side, a + side, b + side, b + side, b - side, a - side})
                alpha.vertices.push_back({p, kEmissiveWorldNormal, col});
        }
    };
    Vec3 point = foot;
    for (int i = 1; i <= 32; ++i) {
        const float bend = std::sin(float(i + site * 11) * .42F);
        const Vec3 next =
            foot + Vec3{bend * 5.F + grid_noise(i, site, 4) * 5.F - 2.5F, float(i) * 4.8F,
                        float(i) * .66F + grid_noise(i, site, 9) * 4.F};
        section(point, next, .37F);
        point = next;
        if (i % 6 != 0)
            continue;
        const float dir = i % 12 ? 1.F : -1.F;
        Vec3 fork = point;
        for (int j = 1; j <= 7; ++j) {
            const Vec3 end =
                fork + Vec3{(grid_noise(i, j, 19) * 5.F + .66F) * dir, -grid_noise(i, j, 32) * 5.8F,
                            grid_noise(i, j, 11) * 4.F - 2.F};
            section(fork, end, .20F - .017F * float(j));
            fork = end;
        }
    }
}

// Emissive quad helper sharing the translucent pass's depth test against buildings & roofs.
inline void emit_quad(DrawList &out, Vec3 a, Vec3 b, Vec3 c, Vec3 d, Color base, float topAlpha) {
    Color tip = base;
    tip.a = topAlpha;
    out.vertices.insert(out.vertices.end(), {{a, kEmissiveWorldNormal, base},
                                             {b, kEmissiveWorldNormal, base},
                                             {c, kEmissiveWorldNormal, tip},
                                             {a, kEmissiveWorldNormal, base},
                                             {c, kEmissiveWorldNormal, tip},
                                             {d, kEmissiveWorldNormal, tip}});
}

// The bank has a dark leading edge and a paler wake. Sample along the
// oblique front so rain on the far side of the gorge arrives in sequence.
inline void append_bank(DrawList &alpha, const birch::WeatherSample &weather,
                        const birch::CameraView &camera, float night) {
    if (weather.overcast < .001F)
        return;
    const auto [forward, right, vertical] = camera.axes();
    const Vec3 along = weather.profile.direction, across{along.z, 0, -along.x};
    const float front = weather.profile.frontOrigin + weather.seconds * weather.profile.frontSpeed;
    const float time = static_cast<float>(weather.elapsedSeconds);
    for (int i = -12; i <= 12; ++i) {
        const int row = dot(forward, along) > 0 ? -i : i;
        const float x = float(row) * 13.F;
        const float leading = std::max(0.F, 1.F - std::abs(front - x - 31.F) / 47.F);
        const float wet = weather.rain_at(along * x) * weather.overcast;
        if (wet < .005F)
            continue;
        const Color tint = blend({.43F, .60F, .67F}, {.19F, .28F, .39F}, leading);
        for (int j = -10; j <= 10; ++j) {
            const float wave = std::sin(.53F * time + float(row * 9 + j));
            const Vec3 center =
                along * (x + wave * 2.6F) + across * (float(j) * 16.F) + Vec3{0, 10.F, 0};
            const Vec3 delta = center - camera.eye;
            // Keep the wide skirt of each distant sheet outside the compound.
            // Nearer drops are individually clipped to the roofline below.
            const float outside = std::max(std::abs(center.x) - 62.F, std::abs(center.z) - 63.F);
            if (outside <= 0.F || dot(delta, forward) < -10.F || lengthSquared(delta) < 25.F * 25.F)
                continue;
            const float fade = std::min({1.F, outside / 14.F, (length(delta) - 25.F) / 32.F});
            const float power =
                wet * fade * (.058F + .12F * grid_noise(row, j, 81)) * (1.F + leading * .61F);
            const Vec3 slope = Vec3{0.F, 39.F, 0.F} - weather.wind_at(center) * .84F;
            const float gain = 1.F - .47F * night;
            soft_disc(alpha, center, right * 16.F, slope,
                      {tint.r * gain, tint.g * gain, tint.b * gain, power});
        }
    }
}

inline float impact_y(float x, float z) {
    const auto s = uplink::surface_at(x, z);
    return s.roofY < 500.F ? s.roofY : s.groundY;
}

inline float fract(float v) {
    return v - std::floor(v);
}

// A drop picks up the colour of a nearby exposed fixture. Keep a short
// candidate list per view instead of testing the entire compound per drop.
struct RainLights {
    static constexpr std::size_t capacity = 8;
    std::array<const Arena::Lamp *, capacity> fixtures{};

    RainLights(const Arena &arena, Vec3 eye, Vec3 forward) {
        std::array<float, capacity> distance{};
        distance.fill(18.F * 18.F);
        for (const auto &lamp : arena.lamps()) {
            if (lamp.radius < 3.F)
                continue;
            const Vec3 d = lamp.center - eye;
            const float d2 = lengthSquared(d);
            if (d2 > 18.F * 18.F || dot(d, forward) < -2.F || uplink::sheltered(lamp.center))
                continue;
            const auto farthest = std::max_element(distance.begin(), distance.end());
            if (d2 >= *farthest)
                continue;
            *farthest = d2;
            fixtures[farthest - distance.begin()] = &lamp;
        }
    }

    Color scatter(Vec3 p, Color drop) const {
        float best = 9.F;
        const Arena::Lamp *source = nullptr;
        for (const auto *lamp : fixtures) {
            if (!lamp)
                break;
            const float d2 = lengthSquared(lamp->center - p);
            if (d2 >= best)
                continue;
            source = lamp;
            best = d2;
        }
        if (!source)
            return drop;
        const float t = 1.F - best / 9.F;
        auto lit = source->color;
        lit.a = drop.a * 1.45F;
        return blend(drop, lit, t * t);
    }
};

inline void append_rain(DrawList &alpha, const birch::WeatherSample &weather,
                        const birch::CameraView &camera, float seconds, float night,
                        const Arena &arena) {
    const auto [forward, side, vertical] = camera.axes();
    const Vec3 eye = camera.eye;
    const Vec3 extent = weather.profile.direction * 22.F;
    if (weather.rain_at(eye) + weather.rain_at(eye - extent) + weather.rain_at(eye + extent) <= 0.F)
        return;
    const RainLights lights(arena, eye, forward);
    constexpr float spacing = .51F, maxRange = 16.F;
    constexpr int radiusCells = static_cast<int>(maxRange / spacing) + 1;
    const int ex = static_cast<int>(std::floor(eye.x / spacing));
    const int ez = static_cast<int>(std::floor(eye.z / spacing));
    unsigned splashCount = 0;
    constexpr std::array<Vec3, 8> ringLoop{{{1, 0, 0},
                                            {.707F, 0, .707F},
                                            {0, 0, 1},
                                            {-.707F, 0, .707F},
                                            {-1, 0, 0},
                                            {-.707F, 0, -.707F},
                                            {0, 0, -1},
                                            {.707F, 0, -.707F}}};

    for (int cz = ez - radiusCells; cz <= ez + radiusCells; ++cz) {
        for (int cx = ex - radiusCells; cx <= ex + radiusCells; ++cx) {
            const Vec3 p{(float(cx) + grid_noise(cx, cz, 3U)) * spacing, eye.y,
                         (float(cz) + grid_noise(cx, cz, 7U)) * spacing};
            const float d2 = lengthSquared(p - eye);
            if (d2 > maxRange * maxRange || dot(forward, p - eye) < -4.F)
                continue;
            const float dist = std::sqrt(d2);
            const float wet = weather.rain_at(p) * std::clamp((maxRange - dist) / 3.F, 0.F, 1.F);
            if (wet <= .01F)
                continue;
            const auto surface = uplink::surface_at(p.x, p.z);
            const float y = surface.roofY < 500.F ? surface.roofY : surface.groundY;
            if (y > eye.y + 4.F && forward.y < .05F)
                continue;
            const float rate = 1.5F + .44F * grid_noise(cx, cz, 27);
            const float t = fract(seconds * rate + grid_noise(cx, cz, 33));
            const float streak = .25F + grid_noise(cx, cz, 11) * .36F;
            const Vec3 wind = weather.wind_at(p);
            const Vec3 lean = Vec3{0, 1, 0} - wind * (.62F / (11.F * rate));
            // Over a void, start the visible column just below the lower path.
            // Extrapolating the drift from the distant river would carry the
            // entire column outside the camera's sampling radius.
            const float base = std::max(y, uplink::exchangeY - 4.F);
            const int firstBand = std::max(0, int((eye.y - base) / 11.F - .5F));
            for (int layer = firstBand; layer < firstBand + 2; ++layer) {
                const float fall = (1.F + float(layer) - t) * 11.F;
                if (base + fall - eye.y > 11.F && forward.y < .05F)
                    continue;
                const Vec3 bottom = Vec3{p.x, base, p.z} + lean * fall;
                const float depth = dot(bottom - eye, forward);
                const Vec3 top = bottom + lean * std::min(streak, .069F * depth);
                if (depth < 1.F || bottom.y < impact_y(bottom.x, bottom.z) ||
                    top.y < impact_y(top.x, top.z))
                    continue;
                const Vec3 w = side * std::min(.00142F * depth, .0045F + .0012F * dist);
                const float fade = std::min(1.F, (depth - 1.F) / 2.5F);
                const Color drop{.77F - night * .10F, .90F - night * .09F, .98F, .51F * wet * fade};
                emit_quad(alpha, bottom - w, bottom + w, top + w, top - w,
                          lights.scatter(bottom, drop), .035F * wet);
            }
            // Flat, exposed surfaces throw a short-lived crown before
            // the spreading ring. Pool impacts last longer and spread wider.
            const bool pool = surface.water;
            const bool deck = surface.roofY < 500.F || (p.z >= -19.5F && p.z < 24.3F) ||
                              y == uplink::exchangeY || y == uplink::ridgeY;
            if (t > .42F || splashCount >= 74 || y > eye.y || dot(p - eye, forward) < .15F ||
                (!pool && (!deck || grid_noise(cx, cz, 89) > .17F || std::abs(p.x) > 24.F)))
                continue;
            const float radius = .018F + t * (pool ? .56F : .27F);
            if (impact_y(p.x + radius, p.z) != y || impact_y(p.x, p.z + radius) != y)
                continue;
            ++splashCount;
            const Vec3 center{p.x, y + .032F, p.z};
            const float ringAlpha = wet * (.43F - t) * (pool ? 1.35F : .75F);
            if (t < .13F) {
                const Vec3 tip = center + Vec3{0.F, .13F, 0.F} + wind * .002F;
                emit_quad(alpha, center - side * .02F, center + side * .02F, tip + side * .052F,
                          tip - side * .052F, {.78F, .9F, .95F, ringAlpha}, 0.F);
            }
            for (unsigned k = 0; k < ringLoop.size(); ++k) {
                const Vec3 a = ringLoop[k], b = ringLoop[(k + 1U) % ringLoop.size()];
                emit_quad(alpha, center + a * radius, center + b * radius,
                          center + b * (radius + .024F), center + a * (radius + .024F),
                          {.84F, .96F, 1.F, ringAlpha}, 0.F);
            }
        }
    }

    // Short, broken streams from the roof edges. The top stays pinned to
    // the lip while the lower end responds to local gusts.
    for (float sx : {-1.F, 1.F}) {
        for (float sz : {-1.F, 1.F}) {
            for (Vec3 eave :
                 {Vec3{sx * 16.45F, 8.36F, sz * 6.5F}, Vec3{sx * 2.45F, 8.36F, sz * 12.46F},
                  Vec3{sx * 17.26F, 3.76F, sz * 6.5F}}) {
                const float wet = weather.rain_at(eave);
                if (lengthSquared(eye - eave) > 34.F * 34.F || wet < .07F)
                    continue;
                const Vec3 tangent = std::abs(eave.x) > 10 ? Vec3{0, 0, 1} : Vec3{1, 0, 0};
                for (int k = 0; k < 22; ++k) {
                    const float seed = grid_noise(k, int(sz), 17);
                    const float u = fract(seconds * (1.06F + .49F * seed) + 31.F * seed);
                    const Vec3 source = eave + tangent * ((seed - .5F) * 1.48F);
                    const float stop = impact_y(source.x, source.z);
                    const Vec3 fall =
                        Vec3{0, stop - source.y + .035F, 0} + weather.wind_at(source) * .028F;
                    const Vec3 a = source + fall * (u * u);
                    const Vec3 b = source + fall * (u * u * .87F);
                    if (a.y < impact_y(a.x, a.z) || b.y < impact_y(b.x, b.z))
                        continue;
                    const Vec3 w = side * (.014F + .013F * seed);
                    emit_quad(alpha, a - w, a + w, b + w, b - w, {.75F, .90F, 1.F, .41F * wet},
                              0.F);
                }
            }
        }
    }
}

// Use Birch's liquid normals for both the spillway curtain and the pool.
// Flow is strongest at the impact and fans out toward the heat exchangers.
inline void append_cascades(DrawList &alpha, const birch::CameraView &camera,
                            const birch::WeatherSample &weather, float seconds, float night) {
    const auto [forward, right, upAxis] = camera.axes();
    const auto water = [&](Vec3 a, Vec3 b, Vec3 c, Vec3 d, Vec3 normal, Vec3 flow, Color pigment) {
        const Vec3 n = birch::encode_liquid_face(normal, flow);
        for (Vec3 p : {a, b, c, a, c, d})
            alpha.vertices.push_back({p, n, pigment});
    };
    const float daylight = 1.F - .49F * night;
    const float flow = .6F + .4F * weather.overcast;
    for (float sign : {-1.F, 1.F}) {
        const float x = sign * 12.F;
        const float y = uplink::poolY + .012F;
        const Vec3 origin{x, y, -33.85F};
        if (dot(origin - camera.eye, forward) < -16.F)
            continue;
        const Vec3 wind = weather.wind_at(origin);
        for (int i = -6; i <= 6; ++i) {
            const float u = float(i) / 6.F;
            const Vec3 a{sign * 12.1F + float(i) - .5F, y, -34.2F};
            const Vec3 dx{1.F, 0, 0}, dz{0, 0, 5.4F};
            const float pulse = flow * std::exp(-u * u * 5.F);
            water(a, a + dz, a + dz + dx, a + dx, {0, 1, 0},
                  {u * pulse + .012F * wind.x, pulse, .16F + .7F * pulse},
                  {.10F, .42F, .39F, .54F});
        }
        const Vec3 lip{x, 6.81F, -34.76F};
        const Vec3 top{1.36F, 0, 0}, bottom{1.6F, 0, 0};
        water(origin - bottom, origin + bottom, lip + top, lip - top, {0, 0, 1}, {0, 1, 0},
              {.24F, .66F, .68F, .56F});
        const Color spray{.74F * daylight, .94F * daylight, .98F * daylight, .58F};
        for (int column = 0; column < 2; ++column) {
            const float head = column ? (sign < 0 ? 25.F : 17.F) : lip.y;
            const Vec3 foot = column ? Vec3{x, 6.83F, -35.38F} : origin;
            const Vec3 crest{x, head, column ? -35.38F : -34.7F};
            const float span = head - foot.y;
            for (int i = 0; i < 32; ++i) {
                const float u = grid_noise(i, column, 313) * 2.F - 1.F;
                const float rate = (8.F + 3.2F * grid_noise(i, column, 141)) / span;
                const float t = fract(rate * seconds + grid_noise(i, column, 162));
                const auto stream = [&](float f) {
                    const Vec3 p = birch::lerp(crest, foot, f * f);
                    return p + Vec3{u * (1.29F + .11F * f), 0.F, .054F + .048F * f};
                };
                const Vec3 a = stream(t);
                const Vec3 b = stream(std::max(0.F, t - .49F / span));
                const Vec3 w{.025F + .059F * grid_noise(i, column, 71), 0.F, 0.F};
                emit_quad(alpha, a - w, a + w, b + w, b - w, spray, 0.F);
            }
            // The ledge and pool throw separate arcs of aerated water. Give
            // each droplet a short velocity trail, clearest from the high walk.
            if (lengthSquared(foot - camera.eye) < 38.F * 38.F) {
                for (int i = 0; i < 31; ++i) {
                    const float offset = grid_noise(i, column, 93) * 2.F - 1.F;
                    const float life = .29F + .56F * grid_noise(i, column, 49);
                    const float t = fract(seconds / life + grid_noise(i, column, 61));
                    const float age = t * life;
                    const Vec3 initial{offset * 1.4F, 4.905F * life,
                                       1.17F + grid_noise(i, column, 19) * 1.62F};
                    const Vec3 acceleration = wind * .13F - Vec3{0, 9.81F, 0};
                    const Vec3 p = foot + Vec3{offset * 1.34F, .06F, 0} +
                                   (initial + acceleration * (.5F * age)) * age;
                    if (dot(p - camera.eye, forward) < .85F)
                        continue;
                    const Vec3 trail = (initial + acceleration * age) * .026F;
                    const Vec3 half = right * (.009F + .011F * life);
                    Color foam = spray;
                    foam.a = flow * .78F * (1.F - t * t);
                    emit_quad(alpha, p - half, p + half, p + half - trail, p - half - trail, foam,
                              0.F);
                }
            }
            for (int i = 0; i < 16; ++i) {
                const float t = fract(seconds * .47F + float(i) / 16.F);
                const float phase = 11.F * float(i) + float(column) * 3.F;
                const float r = .43F + t * 1.24F;
                const Vec3 p = foot +
                               Vec3{1.33F * std::cos(phase), .21F + 1.45F * t,
                                    .33F + t * (1.06F + .57F * std::sin(phase))} +
                               wind * (t * t * .21F);
                const float fade = std::clamp((dot(p - camera.eye, forward) - .6F) / 3.F, 0.F, 1.F);
                const float density = flow * .27F * std::sin(t * std::numbers::pi_v<float>) * fade;
                soft_disc(alpha, p, right * r, upAxis * (.81F * r),
                          {spray.r, spray.g, spray.b, density});
            }
        }
        // Eddies leave the plunge pool in low, broken ribbons.
        for (int i = 0; i < 52; ++i) {
            const float t = fract(seconds * .34F + float(i) / 52.F);
            const float drift = (grid_noise(i, 13, 7) - .5F) * (3.F + 6.F * t);
            const Vec3 p = origin + Vec3{drift, .014F, 4.62F * t};
            const Vec3 dx{.04F + .27F * grid_noise(i, 31, 14), 0, 0};
            const Vec3 dz{0, 0, .033F + .11F * (1.F - t)};
            const Color foam{spray.r, spray.g, spray.b, .57F * (1.F - t)};
            emit_quad(alpha, p - dx, p + dx, p + dx + dz, p - dx + dz, foam, 0.F);
        }
    }
}

// Keep the sheen after a shower. Each patch wets when the front actually
// reaches it, including rooftops. Pools only receive Birch's water lighting.
inline void append_wet_decks(DrawList &alpha, const birch::CameraView &camera,
                             const birch::WeatherSample &weather, const Arena &arena,
                             float lampGain) {
    auto film = weather;
    film.profile.hold += 9.F;
    constexpr Vec3 dx{1, 0, 0}, dz{0, 0, 1};
    const auto sky = camera.atmosphere.horizon;
    const auto forward = camera.axes().forward;
    const auto patch = [&](Vec3 center, float rx, float rz, Color tint) {
        const Vec3 delta = center - camera.eye;
        if (delta.y > 0 || dot(delta, forward) < -1.F || lengthSquared(delta) > 41.F * 41.F)
            return;
        const float wet = film.rain_at(center);
        if (wet <= .01F)
            return;
        const float grazing = 1.F - std::abs(delta.y) / std::max(.01F, length(delta));
        tint.a *= wet * (.19F + .81F * grazing * grazing);
        soft_disc(alpha, center, dx * rx, dz * rz, tint);
    };
    for (int i = -5; i <= 5; ++i) {
        for (int j = -4; j <= 4; ++j) {
            const float x = (float(i) + .49F * grid_noise(i, j, 87)) * 3.92F;
            const float z = (float(j) + .49F * grid_noise(i, j, 36)) * 4.42F;
            const float y = impact_y(x, z);
            if (impact_y(x - 1.5F, z - .65F) != y || impact_y(x + 1.5F, z + .65F) != y)
                continue;
            const Vec3 p{x, y + .045F, z};
            const Color color{std::sqrt(sky[0]), std::sqrt(sky[1]), std::sqrt(sky[2]), .41F};
            patch(p, 1.47F, .69F, color);
            patch(p + dz * .51F, .55F, .14F, color);
        }
    }
    for (const auto &lamp : arena.lamps()) {
        if (lamp.radius < 3.F)
            continue;
        const auto s = uplink::surface_at(lamp.center.x, lamp.center.z);
        if (s.water || s.sheltered(lamp.center.y))
            continue;
        const float y = impact_y(lamp.center.x, lamp.center.z);
        const float h = lamp.center.y - y;
        if (h < .38F || h > lamp.radius || impact_y(lamp.center.x + 1.F, lamp.center.z) != y ||
            impact_y(lamp.center.x, lamp.center.z + 1.F) != y)
            continue;
        const float size = std::min(1.54F, h * .6F);
        Color tint = lamp.color;
        tint.a = lampGain * .56F * (1.F - h / lamp.radius);
        patch({lamp.center.x, y + .048F, lamp.center.z}, size, size, tint);
    }
}

// The river feeds a deep inversion below the cables and the upslope wind
// pulls much thinner wisps through the crowns. The strips fold in world
// space so the high walk sees their backs and the gorge sees their bellies.
inline void append_cloud_forest(DrawList &alpha, const birch::CameraView &camera,
                                const birch::WeatherSample &weather, float night) {
    struct Drift {
        int count;
        float y, z, spreadY, spreadZ, reach, height, density;
    };
    constexpr std::array layers{
        Drift{22, -30.F, 76.F, 12.F, 19.F, 32.F, 9.2F, .31F},
        Drift{16, -12.F, 48.F, 3.F, 10.F, 17.F, 2.4F, .22F},
        Drift{18, 21.F, -73.F, 11.F, 14.F, 26.F, 5.1F, .19F},
        Drift{15, 15.F, -49.F, 3.F, 8.F, 14.F, 1.8F, .15F},
    };
    const Vec3 forward = camera.axes().forward;
    const float seconds = static_cast<float>(weather.elapsedSeconds);
    const auto &sky = camera.atmosphere.horizon;
    const float gain = .48F - .23F * night;
    const Color vapour{gain + .39F * std::sqrt(sky[0]), gain + .56F * std::sqrt(sky[1]),
                       gain + .57F * std::sqrt(sky[2]), 0};
    int seed = 0;
    for (const auto &layer : layers) {
        for (int i = 0; i < layer.count; ++i, ++seed) {
            const float reach = layer.reach * (.68F + .51F * grid_noise(seed, 1, 73));
            // Integrate the steady part of the wind. A gust deforms a wisp
            // locally without jumping the entire layer forward in time.
            const float speed = weather.profile.wind.x * (.61F + grid_noise(seed, 7, 11));
            const float u =
                fract((float(i) + grid_noise(seed, 3, 13)) / layer.count + seconds * speed / 220.F);
            const Vec3 p{(u - .5F) * 220.F,
                         layer.y + layer.spreadY * (grid_noise(seed, 5, 97) * 2.F - 1.F),
                         layer.z + layer.spreadZ * (grid_noise(seed, 8, 43) * 2.F - 1.F)};
            const Vec3 d = p - camera.eye;
            if (dot(d, forward) < -reach || lengthSquared(d) < reach * reach)
                continue;
            const float fade =
                std::min({1.F, u * 8.F, (1.F - u) * 8.F, (length(d) - reach) / 12.F});
            const float power = layer.density * fade * (.65F + .49F * weather.overcast);
            const Vec3 wind = weather.wind_at(p);
            const float phase = float(seed) * 2.4F + .32F * seconds;
            const float slope = .19F * wind.z;
            std::array<DrawVertex, 3> previous{};
            for (int k = -4; k <= 4; ++k) {
                const float t = float(k) * .25F;
                const float crest = std::sin(phase + 4.3F * t);
                const float swell = std::cos(phase * .66F - t * 6.2F);
                const float h = layer.height * (1.F + .31F * swell);
                const Vec3 centre =
                    p + Vec3{t * reach + wind.x * .12F, layer.height * (.41F * crest + .32F * t),
                             slope * t + layer.height * .48F * swell};
                const Vec3 fold{0, h, h * (.93F + .44F * crest)};
                Color tint = vapour;
                tint.a = power * (1.F - t * t) * (.78F + .22F * swell);
                const std::array<DrawVertex, 3> row{{
                    {centre - fold, kEmissiveWorldNormal, vapour},
                    {centre, kEmissiveWorldNormal, tint},
                    {centre + fold, kEmissiveWorldNormal, vapour},
                }};
                if (k > -4)
                    for (int j = 0; j < 2; ++j)
                        alpha.vertices.insert(alpha.vertices.end(),
                                              {previous[j], row[j], row[j + 1], previous[j],
                                               row[j + 1], previous[j + 1]});
                previous = row;
            }
        }
    }
}

// Steam rises vertically out of each rooftop condenser before the wind
// carries it down the ridge.
inline void append_exhaust(DrawList &alpha, const birch::CameraView &camera,
                           const birch::WeatherSample &weather, float night) {
    const auto [forward, right, vertical] = camera.axes();
    const float seconds = static_cast<float>(weather.elapsedSeconds);
    for (float x : {-3.9F, 3.9F}) {
        for (float z : {-3.6F, 3.6F}) {
            const Vec3 top{x, 10.68F, z};
            if (dot(top - camera.eye, forward) < -10.F)
                continue;
            const Vec3 wind = weather.wind_at(top);
            for (int i = 0; i < 23; ++i) {
                const float phase = float(i) * 2.4F + x - z;
                const float t = fract(.40F * seconds + float(i) / 23.F);
                const float r = .35F + t * 2.15F;
                const Vec3 wobble{std::cos(phase), 0, std::sin(phase)};
                const Vec3 p =
                    top + wind * (.64F * t * t) + Vec3{0, 5.1F * t, 0} + wobble * (.48F + .33F * t);
                const float a = (.24F - .08F * night) * (1.F - t) * std::min(1.F, 12.F * t);
                soft_disc(alpha, p, right * r, vertical * (r * 1.22F),
                          {.61F - .22F * night, .85F - .25F * night, .88F - .22F * night, a});
            }
        }
    }
}

inline void append_atmosphere_particles(DrawList &alpha, const birch::CameraView &camera,
                                        const birch::WeatherSample &weather, int tick,
                                        float night) {
    const auto [forward, right, upAxis] = camera.axes();
    const float sec = tick / 60.F;
    const float rainHere = weather.rain_at(camera.eye);

    // Condensation hugs the floor below the service bridge.
    if (lengthSquared(camera.eye) < 28.F * 28.F) {
        for (int i = 0; i < 18; ++i) {
            const float u = std::fmod(sec * .24F + float(i) / 18.F, 1.F);
            const float a = float(i) * 2.39996F + sec * .35F;
            const float r = 1.75F + u * 1.45F;
            const Vec3 p{std::cos(a) * r, .14F + u * 1.15F, std::sin(a) * r};
            if (dot(p - camera.eye, forward) < .4F)
                continue;
            const float sz = .35F + u * .85F;
            const float fade = std::sin(u * std::numbers::pi_v<float>) * .16F;
            soft_disc(alpha, p, right * (sz * 1.35F), upAxis * (sz * .65F),
                      {.52F, .92F, .98F, fade});
        }
    }

    // The transceiver and its optical pulse share a focus even when the
    // alignment of the reflector changes.
    const float dishCycle = std::fmod(sec, 18.F);
    if (dishCycle < 4.5F) {
        const float pulse = std::sin((dishCycle / 4.5F) * std::numbers::pi_v<float>);
        const Vec3 horn = uplink::dishFocus;
        const Vec3 target = horn + uplink::dishAim * 164.F;
        const float power = pulse * (.15F + .18F * weather.overcast + .23F * night);
        const Vec3 w = normalized(cross(uplink::dishAim, camera.eye - horn));
        emit_quad(alpha, horn - w * .084F, horn + w * .084F, target + w * 1.15F, target - w * 1.15F,
                  {.51F, .98F, 1.F, power}, 0.F);
        light_disc(alpha, horn, right * 2.24F, upAxis * 2.24F, {.63F, 1.F, 1.F, power});
    }

    // Rain knocks leaves loose from the canopy and sweeps them across the
    // walkways. Their shared drift follows the same wind as the rooted plants.
    if (weather.overcast > .05F) {
        for (int i = 0; i < 84; ++i) {
            const float u = fract(.19F * sec + grid_noise(i, 31, 1));
            const float angle = sec * 5.6F + float(i);
            const bool ridge = (i % 4) == 0;
            const float z = ridge ? -49.F : i % 2 ? -21.F : 21.F;
            const Vec3 start{96.F * grid_noise(i, 17, 3) - 52.F, ridge ? uplink::ridgeY + 6.F : 8.F,
                             z + 12.F * grid_noise(i, 23, 8) - 3.F};
            if (lengthSquared(start - camera.eye) > 54.F * 54.F)
                continue;
            const Vec3 p = start + weather.wind_at(start) * u +
                           Vec3{0.F, -6.F * u + std::sin(angle) * .47F, std::cos(angle)};
            if (dot(p - camera.eye, forward) < 1.F || impact_y(p.x, p.z) >= p.y)
                continue;
            const Vec3 dx = right * (.063F * std::cos(angle)) + upAxis * .041F;
            const Vec3 dy = right * .033F - upAxis * (.062F * std::sin(angle));
            const float a = weather.overcast * std::sin(u * std::numbers::pi_v<float>) * .86F;
            emit_quad(alpha, p - dx, p - dy, p + dx, p + dy, {.39F, .47F, .17F, a}, .65F * a);
        }
    }

    // Pollen by day and fireflies at night, only in fair weather.
    const float fairCalm = std::clamp(1.F - rainHere * 3.5F, 0.F, 1.F);
    if (fairCalm > .05F) {
        const Color moteTint =
            night > .5F ? Color{.64F, 1.F, .38F, 1.F} : Color{1.F, .93F, .68F, 1.F};
        for (int i = 0; i < 42; ++i) {
            const unsigned h = unsigned(i) * 2654435761U + 97U;
            const float ox = (float(h & 1023U) / 1023.F - .5F) * 49.F;
            const float oz = -33.F + (float((h >> 10U) & 1023U) / 1023.F) * 16.F;
            if (uplink::sheltered({ox, 2.5F, oz}))
                continue;
            const Vec3 p{ox + std::sin(sec * .65F + float(i) * 1.7F) * 1.1F,
                         uplink::ground(ox, oz) + .75F + float((h >> 20U) & 255U) / 255.F * 2.6F +
                             std::cos(sec * .9F + float(i)) * .35F,
                         oz + std::cos(sec * .55F + float(i) * 2.1F) * 1.1F};
            const Vec3 d = p - camera.eye;
            const float dist2 = lengthSquared(d);
            if (dist2 > 26.F * 26.F || dot(d, forward) < .6F)
                continue;
            const float blink =
                night > .5F ? std::max(0.F, std::sin(sec * 2.3F + float(i) * 1.9F)) : .65F;
            const float a = fairCalm * blink * std::clamp(1.F - std::sqrt(dist2) / 26.F, 0.F, 1.F) *
                            (night > .5F ? .78F : .34F);
            if (a <= .015F)
                continue;
            const float r = night > .5F ? .095F : .055F;
            soft_disc(alpha, p, right * r, upAxis * r, {moteTint.r, moteTint.g, moteTint.b, a});
        }
    }
}

inline void draw_uplink_world(birch::CameraView &camera, DrawList &scene, DrawList &alpha,
                              std::vector<DrawVertex> &clouds, const Game &game, int width,
                              int height, float &outLampDusk) {
    // During the flyover elapsed is still zero. Count up from -5 s until
    // the same clock reaches live play, so rain never hangs in midair.
    const int simTick = game.match().opening() ? -game.match().remaining : game.match().elapsed;
    const auto weather = uplink::sample_storm(simTick);
    const bool isNight = game.harborTime == HarborTime::night;
    const float night = isNight ? 1.F : 0.F;

    auto &sky = camera.atmosphere;
    const auto fair =
        birch::sample_atmosphere(isNight ? 22.F : 8.15F, 1.F,
                                 isNight ? birch::AtmosphereLighting{1.45F, 1.F, 1.38F}
                                         : birch::AtmosphereLighting{.92F, 1.47F, 1.04F});
    sky = weather.shade(fair);
    const float cloud = weather.overcast;
    // Retain cool skylight on the trees and floor even in a moonless squall.
    // The hall gets a separate volume so cover doesn't light up with the sky.
    constexpr std::array moonFill{.15F, .215F, .315F};
    constexpr std::array nightHorizon{.032F, .071F, .112F};
    constexpr std::array stormTint{.71F, .88F, .96F};
    for (unsigned i = 0; i < 3; ++i) {
        if (isNight) {
            sky.ambient[i] = std::lerp(moonFill[i], moonFill[i] * .92F, cloud);
            sky.horizon[i] = nightHorizon[i] * (1.F - .18F * cloud);
            sky.zenith[i] *= 1.F - .86F * cloud;
        } else {
            sky.ambient[i] *= std::lerp(1.F, stormTint[i], cloud);
        }
    }
    // Gullrock's soft, single pulse per thunder event. The same channel also
    // lights the cloud base beyond the trees when the strike itself is hidden.
    const auto [forward, right, vertical] = camera.axes();
    std::size_t strike = 0;
    float boltIntensity = 0.F;
    for (std::size_t i = 0; i < uplink::lightningSeconds.size(); ++i) {
        const float dt = weather.seconds - uplink::lightningSeconds[i];
        if (dt < 0.F || dt >= 2.F)
            continue;
        const float strength = std::min(dt * 6.F, 1.F) * std::exp(-2.F * dt);
        const Vec3 corona = uplink::lightningSites[i] + Vec3{0, 77.F, 9.F};
        soft_disc(alpha, corona, right * 82.F, vertical * 69.F, {.61F, .81F, 1.F, .47F * strength});
        if (dt < .75F) {
            strike = i;
            boltIntensity = std::min(1.F, strength * 1.85F) * (1.F - dt / .75F);
        }
        constexpr std::array boltTint{.64F, .80F, 1.F};
        for (unsigned c = 0; c < 3; ++c) {
            const float flash = strength * boltTint[c];
            sky.zenith[c] += .13F * flash;
            sky.horizon[c] += .16F * flash;
            sky.ambient[c] += .19F * flash;
        }
    }

    const float localRain = weather.rain_at(camera.eye);
    camera.precipitation = localRain;
    const float stormMix = std::max(cloud * .74F, localRain);
    camera.far_distance = std::max(camera.far_distance, 1550.F);
    camera.waterMotion = true;
    camera.surfaceSeconds = static_cast<float>(weather.elapsedSeconds);
    camera.haze_scale = std::lerp(isNight ? .72F : .52F, 1.13F, stormMix);
    camera.graphics.saturation = std::lerp(1.14F, 1.03F, stormMix);
    camera.graphics.darkWarmth = std::lerp(-.04F, -.088F, stormMix);
    camera.graphics.lightWarmth = std::lerp(isNight ? .08F : .14F, .015F, stormMix);
    camera.graphics.shadows = std::lerp(.95F, .46F, stormMix);
    camera.graphics.bloom = std::lerp(isNight ? .36F : .14F, isNight ? .42F : .27F, stormMix);
    camera.graphics.emissiveFogScale = .58F;
    outLampDusk = isNight ? .98F : std::lerp(.63F, .91F, stormMix);

    static thread_local birch::CloudLayer cloudLayer{
        birch::WeatherState{.seed = 73U, .coverage = {.48F, .24F, .34F}}};
    const float aspect = float(std::max(1, width)) / float(std::max(1, height));
    clouds.clear();
    cloudLayer.append(clouds, camera.eye, forward, 1600.F, camera.fov_deg, aspect, &weather);

    const float seconds = static_cast<float>(weather.elapsedSeconds);
    append_wind_flora(scene, weather, camera.eye, forward, seconds);
    append_cloud_forest(alpha, camera, weather, night);
    append_bank(alpha, weather, camera, night);
    if (boltIntensity > 0.F)
        draw_lightning_bolt(alpha, camera.eye, strike, boltIntensity);
    append_cascades(alpha, camera, weather, seconds, night);
    append_wet_decks(alpha, camera, weather, game.mission(), outLampDusk);
    append_exhaust(alpha, camera, weather, night);
    append_atmosphere_particles(alpha, camera, weather, uplink::storm_tick(simTick), night);
    append_rain(alpha, weather, camera, seconds, night, game.mission());
}

} // namespace uplink_fx
