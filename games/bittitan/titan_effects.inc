// Ability visuals are rebuilt from the authoritative age even for a late join.
// None of these meshes participate in collision or target selection.
constexpr float turn = 2.F * std::numbers::pi_v<float>;

void field_ring(DrawList &alpha, Vec3 at, Vec3 x, Vec3 z, float radius, float width, Color tint,
                int sides = 48) {
    const auto edge = [&](int i, float size) {
        const float a = turn * i / sides;
        return DrawVertex{at + (x * std::cos(a) + z * std::sin(a)) * size, kEmissiveWorldNormal,
                          tint};
    };
    for (int i = 0; i < sides; ++i) {
        const auto a = edge(i, radius), b = edge(i + 1, radius);
        const auto c = edge(i, radius + width), d = edge(i + 1, radius + width);
        alpha.vertices.insert(alpha.vertices.end(), {a, b, c, c, b, d});
    }
}

void shield_field(DrawList &alpha, const Player &p, int tick) {
    if (p.armor <= 0)
        return;
    if (p.dome) {
        const auto center = dome_center(p);
        const float radius = dome_radius(p) * dome_growth(p);
        const auto vertex = [&](int i, int j) {
            const float lat = turn * (i / 36.F - .25F), lon = turn * j / 40.F;
            Vec3 normal{std::cos(lat) * std::cos(lon), std::sin(lat),
                        std::cos(lat) * std::sin(lon)};
            return DrawVertex{
                center + normal * radius, kEmissiveWorldNormal, {.11F, .68F, 1.F, .12F}};
        };
        for (int i = 0; i < 18; ++i) {
            for (int j = 0; j < 40; ++j) {
                auto a = vertex(i, j), b = vertex(i + 1, j), c = vertex(i, j + 1),
                     d = vertex(i + 1, j + 1);
                alpha.vertices.insert(alpha.vertices.end(), {a, b, c, c, b, d});
            }
            if (i % 3 == 0 && i > 0) {
                float lat = turn * (i / 36.F - .25F);
                field_ring(alpha, center + Vec3{0, radius * std::sin(lat), 0}, {1, 0, 0}, {0, 0, 1},
                           radius * std::cos(lat), .035F, {.11F, .68F, 1.F, .5F}, 40);
            }
        }
    }
    if (p.barrierTicks) {
        const auto at = barrier_center(p);
        const auto normal = barrier_normal(p);
        const auto x = normalized(cross(Vec3{0, 1, 0}, normal)), y = cross(normal, x);
        const auto pane = [&](float u, float v) {
            return DrawVertex{at + x * u + y * v, kEmissiveWorldNormal, {.11F, .68F, 1.F, .14F}};
        };
        const auto a = pane(-3.5F, -3.5F), b = pane(3.5F, -3.5F);
        const auto c = pane(-3.5F, 3.5F), d = pane(3.5F, 3.5F);
        alpha.vertices.insert(alpha.vertices.end(), {a, b, c, c, b, d});
        for (float s : {-3.5F, 3.5F}) {
            strut(alpha, at + x * s - y * 3.5F, at + x * s + y * 3.5F, .06F, .06F, shieldInk, true);
            strut(alpha, at + y * s - x * 3.5F, at + y * s + x * 3.5F, .06F, .06F, shieldInk, true);
        }
        const auto sweep = at + y * (7.F * (tick % 90) / 90.F - 3.5F);
        strut(alpha, sweep - x * 3.5F, sweep + x * 3.5F, .01F, .055F, {.4F, .92F, 1, .23F}, true);
    }
    if (p.conversionTicks) {
        const auto at = p.feet + Vec3{0, frame(p.chassis).height * .5F, 0};
        // The rising bands contract towards each pole of the conversion field.
        for (int j = 0; j < 9; ++j) {
            const float t = (tick * 2 + j * 20) % 180 / 180.F;
            const float arc = std::sin(t * turn * .5F);
            field_ring(alpha, at + Vec3{0, 3.9F * std::cos(t * turn * .5F), 0}, {1, 0, 0},
                       {0, 0, 1}, 3.8F * arc, .08F, {.16F, .95F, .89F, arc * .65F}, 24);
        }
    }
    if (p.chassis == Chassis::ion && p.ion.vortex) {
        const auto at = vortex_center(p);
        const auto normal = vortex_normal(p);
        const auto x = normalized(cross(Vec3{0, 1, 0}, normal)), y = cross(normal, x);
        const float heat = std::clamp(float(p.ion.vortexCount) / 8.F, 0.F, 1.F);
        const Color rim = blend({.18F, .78F, 1.F, .74F}, {.68F, .92F, 1.F, .94F}, heat);
        const Color core = blend({.10F, .46F, 1.F, .20F}, {.38F, .76F, 1.F, .34F}, heat);
        soft_disc(alpha, at, x * 2.85F, y * 2.85F, core);
        for (int r = 0; r < 3; ++r) {
            const float phase = float((tick * 3 + r * 20) % 60) / 60.F;
            const float rad = 2.65F * (1.F - .68F * phase);
            field_ring(alpha, at, x, y, rad, .10F + .06F * heat,
                       {rim.r, rim.g, rim.b, rim.a * (1.F - .5F * phase)}, 28);
        }
        const int orbs = std::min(p.ion.vortexCount, 10);
        for (int k = 0; k < orbs; ++k) {
            const float angle = float(tick) * .16F + k * 2.399963F;
            const float dist = .45F + 1.35F * (float(k % 5) / 4.F);
            const Vec3 spot = at + (x * std::cos(angle) + y * std::sin(angle)) * dist;
            brick(alpha, spot, {.22F, .22F, .22F}, {.76F, .95F, 1.F, .96F}, true);
        }
    }
    if (p.chassis == Chassis::ion && p.ion_core_active()) {
        const auto normal = vortex_normal(p);
        const auto x = normalized(cross(Vec3{0, 1, 0}, normal)), y = cross(normal, x);
        const auto chest = p.feet + Vec3{0, frame(Chassis::ion).height * .66F, 0} + normal * 1.35F;
        const bool firing = p.ion_laser_firing();
        const float pulse = .5F + .5F * std::sin(tick * .55F);
        const float windup =
            firing ? 1.F
                   : 1.F - float(p.coreTicks - IonKit::coreDuration) / float(IonKit::coreWindup);
        // Tilted accretion-disk basis around the chest singularity.
        const float tilt = .36F;
        const Vec3 diskX = x * std::cos(tilt) + normal * std::sin(tilt);
        const Vec3 diskY = y * .82F + normal * .26F;
        const Color cobalt{.10F, .38F, 1.F, firing ? .76F : .62F};
        const Color plasma{.32F, .84F, 1.F, firing ? .92F : .84F};
        const Color whiteBlue{.84F, .96F, 1.F, firing ? .64F : .54F * windup};
        if (!firing) {
            // Gravitational collapse: accretion rings contract into the chest lens.
            const float rOuter = 2.75F * (1.F - .58F * windup);
            const float rInner = 1.65F * (1.F - .52F * windup);
            field_ring(alpha, chest, diskX, diskY, rOuter, .18F, cobalt, 28);
            field_ring(alpha, chest, x, y, rInner, .14F, plasma, 24);
            soft_disc(alpha, chest, x * (.55F + .35F * windup), y * (.55F + .35F * windup),
                      {.05F, .10F, .28F, .72F * (1.F - .4F * windup)});
            soft_disc(alpha, chest, x * (1.1F + .7F * windup), y * (1.1F + .7F * windup),
                      whiteBlue);
            for (int k = 0; k < 4; ++k) {
                const float a = float(tick) * .22F + k * (turn * .25F);
                const Vec3 rim = chest + (diskX * std::cos(a) + diskY * std::sin(a)) * rOuter;
                strut(alpha, rim, chest, .06F, .06F, plasma, true);
            }
        } else {
            // Quasar blast: blazing accretion halo + relativistic shock collars down the jet.
            field_ring(alpha, chest, diskX, diskY, 2.05F + .28F * pulse, .26F, cobalt, 32);
            field_ring(alpha, chest, x, y, 1.12F + .22F * pulse, .18F, plasma, 24);
            soft_disc(alpha, chest, x * (1.95F + .25F * pulse), y * (1.95F + .25F * pulse),
                      {.14F, .52F, 1.F, .42F});
            soft_disc(alpha, chest, x * 1.15F, y * 1.15F, whiteBlue);
            for (int k = 0; k < 4; ++k) {
                const float phase = float((tick * 4 + k * 15) % 60) / 60.F;
                const float dist = 1.2F + phase * 14.5F;
                const float ringRad = .68F + .55F * std::sin(phase * 3.14159F);
                const float fade = (1.F - phase) * .85F;
                field_ring(alpha, chest + normal * dist, x, y, ringRad, .11F,
                           {.36F, .86F, 1.F, fade}, 20);
            }
        }
    }
}

void cloaked_model(DrawList &alpha, const Player &p, const birch::CameraView &view, int tick,
                   bool thermal) {
    const auto first = alpha.vertices.size();
    if (p.chassis == Chassis::pilot)
        draw_infantry(alpha, p, InfantryRole::pilot, DominationMatch::team(p.actor) == 0);
    else if (is_aircraft(p.chassis))
        airframe(alpha, p.flight);
    else
        mech(alpha, p.chassis, p.feet, p.hullYaw, p.gait, 0, p.pitch, 0, false, p.yaw - p.hullYaw);

    // Keep this out of the shadow pass, including when a thermal observer sees it.
    // Thin glancing faces and the moving interference band still obey world depth.
    const auto toEye = normalized(view.eye - p.feet);
    for (size_t i = first; i < alpha.vertices.size(); ++i) {
        auto &v = alpha.vertices[i];
        const float wave = std::sin(3.2F * v.position.y - tick * .13F + v.position.x);
        const float rim = 1.F - std::clamp(std::abs(dot(v.normal, toEye)), 0.F, 1.F);
        v.color = thermal ? Color{.98F, .98F, .98F, .90F}
                          : Color{.59F, .87F, .91F, .003F + rim * rim * (.031F + wave * .014F)};
        v.normal = kEmissiveWorldNormal;
    }
}

// Project the animated actor's silhouette into the scan overlay. Only the owner
// of an active scan gets this pass. Cover still occludes the original mesh.
struct ReconOverlay {
    DrawList &ui;
    const birch::CameraView &camera;
    const Player &scanner;
    float w, h;
    size_t remaining{60000};

    void reveal(const DrawList &model, size_t first, Vec3 at, Chassis c,
                const birch::FlightState *flight = nullptr, float height = 0, float radius = 0,
                bool echo = false, float yaw = 0, bool airborne = false) {
        const bool radar = scanner.chassis == Chassis::viper;
        const float range = radar ? ViperKit::radar : 250.F;
        if (!remaining || (!echo && (!scanner.scanTicks || lengthSquared(scanner.feet - at) > range * range ||
                                     (radar && !airborne && (!flight || flight->grounded)))))
            return;
        const auto axes = camera.axes();
        const float focal = .5F * h / std::tan(camera.fov_deg * .00872664626F);
        const auto project = [&](Vec3 point) {
            const auto delta = point - camera.eye;
            const float z = dot(axes.forward, delta), size = focal / std::max(.05F, z);
            return Vec3{.5F * w + size * dot(axes.right, delta),
                        .5F * h - size * dot(axes.up, delta), z};
        };
        const auto blip = project(at);
        if (blip.z <= .1F || blip.x < -h || blip.x > w + h || blip.y < -h || blip.y > 2 * h)
            return;
        const auto silhouette = [&](const auto &mesh, size_t start, Color shade) {
            for (size_t i = start; i + 2 < mesh.size() && remaining >= 3; i += 3) {
                auto a = project(mesh[i].position), b = project(mesh[i + 1].position);
                auto d = project(mesh[i + 2].position);
                if (std::min({a.z, b.z, d.z}) < .12F || std::max({a.x, b.x, d.x}) < 0 ||
                    std::min({a.x, b.x, d.x}) > w || std::max({a.y, b.y, d.y}) < 0 ||
                    std::min({a.y, b.y, d.y}) > h)
                    continue;
                a.z = b.z = d.z = 0;
                if (cross(b - a, d - a).z > .015F) {
                    tri(ui, a, b, d, shade);
                    remaining -= 3;
                }
            }
        };
        silhouette(model.vertices, first, {1.F, .28F, .08F, .39F});
        if (c == Chassis::pilot || (echo && !scanner.scanTicks))
            return;
        if (height <= 0) {
            height = frame(c).height;
            radius = frame(c).radius;
        }
        const auto bounds = weak_point(c, radius, height);
        DrawList cab;
        brick(cab, (bounds.max + bounds.min) * .5F, bounds.max - bounds.min, paper);
        if (flight) {
            const auto basis = birch::flight_frame(*flight);
            for (auto &v : cab.vertices)
                v.position = flight->position + basis.transform(v.position);
        } else {
            transform(cab, 0, at, yaw, {1, 1, 1});
        }
        silhouette(cab.vertices, 0, {1.F, .96F, .22F, .82F});
    }
};

namespace fields {
constexpr Vec3 east{1, 0, 0}, north{0, 0, -1}, vertical{0, 1, 0};

void warning_area(DrawList &alpha, Vec3 at, float radius, float remaining, int tick) {
    const float pulse = .5F + .5F * std::sin(.23F * tick);
    const Color hot{1, .18F, .024F, .46F + .48F * pulse};
    at.y += .22F;
    field_ring(alpha, at, east, north, radius - .6F, .6F, hot);
    field_ring(alpha, at, east, north, radius * remaining, .22F, hot);
    soft_disc(alpha, at, east * radius, north * radius, {1, .16F, .025F, .24F + .18F * pulse});
    // The perimeter beacons remain visible above uneven roads at eye level.
    for (int i = 0; i < 24; ++i) {
        const float a = i * turn / 24.F;
        const auto foot = at + Vec3{std::cos(a), 0, std::sin(a)} * radius;
        strut(alpha, foot - vertical, foot + vertical * (2 + 2 * pulse), .15F, .15F, hot, true);
    }
    strut(alpha, at, at + vertical * 130, .65F, .65F, {1, .36F, .08F, .48F}, true);
}

void fire_field(DrawList &alpha, Vec3 at, int age, unsigned seed, bool nearby) {
    const float fade = std::clamp((600 - age) / 55.F, 0.F, 1.F);
    soft_disc(alpha, at + vertical * .14F, east * 15.F, north * 15.F, {1, .19F, .01F, .78F * fade});
    const int pieces = nearby ? 57 : 19;
    for (int i = 0; i < pieces; ++i) {
        const float a = i * 2.399963F + (seed & 255u);
        const float r = 14.F * std::sqrt((i + .5F) / pieces);
        const Vec3 origin = at + Vec3{std::cos(a) * r, .13F, std::sin(a) * r};
        const float phase = (age + 17 * i) % 60 / 60.F;
        const float wave = std::sin(.14F * age + a * 4);
        const auto rising = origin + Vec3{.57F * phase + wave * .2F, 3.9F * phase, 0};
        const float size = (nearby ? 1.75F : 3.3F) * (1.F - .70F * phase);
        brick(alpha, rising, {size, size * 1.4F, size},
              {1.F, .12F + .77F * (1 - phase), .018F, .91F * fade * (1 - phase)}, true);
        if (nearby && !(i % 2)) {
            const float drift = (age + 47 * i) % 180 / 180.F;
            const auto ember = origin + Vec3{2.F * drift + .7F * wave, 10.F * drift, .5F * wave};
            brick(alpha, ember, {.12F, .24F, .12F}, {1, .63F, .06F, fade * (1 - drift)}, true);
            brick(alpha, ember + vertical * 2, Vec3{1, 1, 1} * (1.1F + drift * 2.2F),
                  {.16F, .15F, .14F, fade * .24F * (1 - drift)}, true);
        }
    }
}

// As in Dangerous Cavern's cloud banks, combine noisy lobes and keep only
// exposed voxel faces. The moving column and shock front are separate meshes.
const std::vector<DrawVertex> &cloud_cap() {
    static const auto cap = [] {
        const auto inside = [](Vec3 v) {
            const float r = std::hypot(v.x, v.z);
            const float rim = std::sin(8 * std::atan2(v.z, v.x));
            const float grain = std::sin(13 * v.x + 23 * v.y + 31 * v.z);
            return r * r / 58.F + v.y * v.y / 10.F < 1.F + .16F * rim + .10F * grain;
        };
        std::vector<DrawVertex> result;
        DrawList cube;
        brick(cube, {}, {1, 1, 1}, paper);
        for (int y = -3; y <= 3; ++y)
            for (int x = -8; x <= 8; ++x)
                for (int z = -8; z <= 8; ++z) {
                    const Vec3 p{float(x), float(y), float(z)};
                    if (!inside(p))
                        continue;
                    const float grain = .92F + .08F * std::sin(x * 23.F + z * 17.F + y);
                    for (size_t i = 0; i < cube.vertices.size(); i += 6) {
                        if (inside(p + cube.vertices[i].normal))
                            continue;
                        for (size_t j = i; j < i + 6; ++j) {
                            auto v = cube.vertices[j];
                            v.position += p;
                            v.color = shade(
                                blend({.24F, .20F, .18F, 1}, {.79F, .74F, .66F, 1}, (y + 3) / 6.F),
                                grain * (.85F + .15F * v.normal.y));
                            result.push_back(v);
                        }
                    }
                }
        return result;
    }();
    return cap;
}

void mushroom_cloud(DrawList &alpha, const birch::CameraView &camera, Vec3 origin, int age) {
    const auto axes = camera.axes();
    if (age < 90) {
        const float t = age / 90.F;
        const auto center = origin + vertical * (16 + t * 25);
        soft_disc(alpha, center, axes.right * 102.F, axes.up * 102.F, {1, .89F, .64F, 1 - t});
        field_ring(alpha, origin + vertical * .9F, east, north, 94 * std::sqrt(t), 5 * (1 - t),
                   {1, .72F, .35F, 1 - t}, 64);
        for (int i = 0; i < 28; ++i) {
            const auto out = Vec3{std::cos(2.4F * i), 0, std::sin(2.4F * i)};
            const auto position = [&](float s) {
                return origin + out * (s * (i % 7 + 4) * 10) + vertical * (4 + 128 * s * (1 - s));
            };
            strut(alpha, position(t), position(t + .09F), .58F, .58F, {1, .55F, .11F, 1 - t}, true);
        }
    }
    const float rise = 1.F - std::exp(-age / 175.F);
    const float fade = std::clamp((1200 - age) / 480.F, 0.F, 1.F);
    const float hot = std::exp(-age / 130.F);
    const float height = 14.F + rise * 108.F + .014F * age;
    const auto ash = [&](Color c, float amount) {
        auto tint = blend(c, {1, .45F, .08F, 1}, hot * amount);
        tint.a = .88F * fade;
        return tint;
    };
    for (int i = 0; i < 26; ++i) {
        const float t = (i * 17 + age) % 442 / 442.F;
        const float size = (11 + 6 * std::cos(6 * t)) * (1 + rise * .48F);
        const Vec3 drift{std::cos(i * 2.4F) * 6, t * height, std::sin(i * 2.4F) * 6};
        brick(alpha, origin + drift, {size, size, size}, ash(shade(iron, 1.F + t), .96F), true);
        const auto edge = Vec3{std::cos(i * 2.4F), 0, std::sin(i * 2.4F)} * (12.F + rise * 34);
        const float billow = 12.F + 4.F * std::sin(i * 11.F + age * .016F);
        brick(alpha, origin + edge, {13, billow, 13}, ash(bone, .66F), true);
    }
    const auto top = origin + vertical * height;
    for (auto v : cloud_cap()) {
        v.color = ash(v.color, std::clamp(1.1F - v.position.y * .18F, .2F, 1.F));
        v.position = top + v.position * (2.2F + 5.7F * rise);
        v.normal = kEmissiveWorldNormal;
        alpha.vertices.push_back(v);
    }
}

void fallout_field(DrawList &alpha, Vec3 at, int age, bool detailed) {
    const float fade = std::min(1.F, (7200.F - age) / 90.F);
    const float pulse = fade * (.64F + .18F * std::sin(age * .11F));
    const Color hazard{.82F, 1, .07F, pulse};
    at.y += .24F;
    field_ring(alpha, at, east, north, 49, 1, hazard);
    soft_disc(alpha, at, east * 50, north * 50, {.68F, .86F, .08F, fade * .5F});
    if (!detailed)
        return;
    for (int i = 0; i < 67; ++i) {
        const Vec3 out{std::cos(i * 2.4F), 0, std::sin(i * 2.4F)};
        const auto spot = at + out * (i < 27 ? 49.7F : float(11 * i % 49));
        const float t = (age + 23 * i) % 178 / 178.F;
        brick(alpha, spot + vertical * (6 * t), {.16F, .28F, .16F}, {.85F, 1, .17F, fade * (1 - t)},
              true);
        if (i < 27) {
            const auto across = cross(out, vertical) * 6;
            soft_disc(alpha, spot + vertical * 1.5F, across, vertical * 5,
                      {.70F, .92F, .05F, pulse * .45F});
        }
    }
}

void submunitions(const Game &game, DrawList &alpha, const FieldEffect &field, int age) {
    const bool mortar = field.kind == FieldKind::barrage;
    const int travel = mortar ? 90 : 15, step = mortar ? 30 : 15;
    const int start = mortar ? 180 : 15, count = mortar ? 90 : 6;
    if (mortar && age < start)
        warning_area(alpha, field.point, 30, 1.F - float(age) / start, game.tick());
    for (int i = std::max(0, (age - start) / step); i < count; ++i) {
        const int remaining = start + i * step - age;
        if (remaining > travel)
            break;
        if (remaining < 1)
            continue;
        const auto hit = game.field_site(field, i);
        if (!hit)
            continue;
        const auto site = *hit;
        // A high arc enters from beyond the map and becomes nearly vertical
        // as it reaches the same roof or ground point used by impact damage.
        const auto position = [&](float t) {
            if (!mortar)
                return lerp(site, field.point, t) + vertical * (t * (1 - t) * 21);
            const float offset = (field.seed % 2 ? 1.F : -1.F) * (Arena::extent + 110) - site.x;
            return site + east * (offset * t * t * t) + vertical * (t * (515 - 120 * t));
        };
        const float t = float(remaining) / travel;
        const auto now = position(t);
        strut(alpha, now, position(t + 2.F / travel), .19F, .19F, {1, .47F, .08F, .92F}, true);
        brick(alpha, now, {.43F, .43F, .43F}, paper, true);
        if (mortar && remaining < 30)
            field_ring(alpha, site + vertical * .18F, east, north, 2.4F, .24F, signal[2], 16);
    }
}
} // namespace fields

// One repeating Life board for jammer pulses and the small afterimages at
// disrupted aircraft. Snapshots can enter at any age without replaying ticks.
namespace jamming {
constexpr int side = 32, interval = 4;
using Board = std::array<std::array<bool, side>, side>;
const auto &patterns() {
    static const auto frames = [] {
        std::array<Board, ViperKit::waveTicks / interval + 2> result{};
        // Scatter gliders and R-pentominoes across the torus.
        for (int y = 0; y < side; y += 8)
            for (int x = 0; x < side; x += 8) {
                auto &seed = result.front();
                const int i = x + (y / 8 + x / 4) % 4;
                const int j = y + (x / 8 + y / 4) % 5;
                seed[j][i + 1] = seed[j + 2][i + 1] = true;
                if ((x + y) % 16 == 0) {
                    seed[j + 1][i + 2] = true;
                    seed[j + 2][i] = seed[j + 2][i + 2] = true;
                } else {
                    seed[j][i + 2] = seed[j + 1][i] = seed[j + 1][i + 1] = true;
                }
                // Let some of the gliders collide with a neighboring blinker.
                if ((x / 8 + y / 4) % 3)
                    seed[y + 5][x + 5] = seed[y + 5][x + 6] = seed[y + 5][x + 7] = true;
            }
        for (size_t n = 1; n < result.size(); ++n) {
            const auto &previous = result[n - 1];
            for (int y = 0; y < side; ++y)
                for (int x = 0; x < side; ++x) {
                    int neighbors = 0;
                    for (int dy = -1; dy <= 1; ++dy)
                        for (int dx = -1; dx <= 1; ++dx)
                            if (dx || dy)
                                neighbors += previous[(y + dy + side) % side][(x + dx + side) % side];
                    result[n][y][x] = neighbors == 3 || (neighbors == 2 && previous[y][x]);
                }
        }
        return result;
    }();
    return frames;
}

void pulse(DrawList &alpha, const Burst &b, const birch::CameraView &camera) {
    const int age = b.duration - b.life;
    const float t = float(age + 1) / b.duration;
    const bool echo = b.contact == Contact::jamHit;
    const float radius = echo ? b.radius * (1.F + t) : 3.F + (b.radius - 3.F) * t * (.22F + .78F * t);
    const Vec3 center = b.position + Vec3{0, echo ? 0.F : 2.8F, 0};
    if (length(center - camera.eye) > camera.far_distance + radius)
        return;
    const int generation = age / interval;
    const float phase = float(age % interval) / interval;
    const auto &board = patterns()[generation], &next = patterns()[generation + 1];
    const auto cell = [&](int x, int y, Vec3 at, Vec3 right, Vec3 up, float fade) {
        const bool live = board[y % side][x % side], future = next[y % side][x % side];
        if (!live && !future)
            return;
        const float gain = fade * (live == future ? 1.F : live ? 1.F - phase : phase);
        if (gain < .015F)
            return;
        const Color color = live && !future ? Color{.43F, .08F, .91F, gain * .63F}
                            : !live ? Color{.92F, .57F, 1.F, gain}
                                    : Color{.68F, .16F, 1.F, gain * .87F};
        const auto vertex = [&](Vec3 v) { return DrawVertex{v, kEmissiveWorldNormal, color}; };
        const auto a = vertex(at - right - up), c = vertex(at + right + up);
        const auto p = vertex(at + right - up), q = vertex(at - right + up);
        alpha.vertices.insert(alpha.vertices.end(), {a, p, q, q, p, c});
    };
    if (echo) {
        const auto forward = normalized(camera.target - camera.eye);
        const auto right = normalized(cross(forward, Vec3{0, 1, 0}));
        const auto up = cross(right, forward);
        const float step = radius * .32F;
        for (int y = 0; y < 7; ++y)
            for (int x = 0; x < 7; ++x)
                cell(x + 8, y, center + (right * (x - 3.F) + up * (y - 3.F)) * step,
                     right * (.44F * step), up * (.44F * step), 1.F - t);
        return;
    }
    // Sweep up the sky as the front travels out. The tiles occupy a narrow
    // band of latitude so a target is only briefly behind the interference.
    constexpr int columns = 6 * side;
    constexpr float step = 2.F * std::numbers::pi_v<float> / columns;
    const float half = radius * step * .44F;
    const auto view = normalized(camera.target - camera.eye);
    for (int y = 0; y < 52; ++y) {
        const float latitude = (y - 9) * step;
        const float band = 1.F - std::abs(latitude - (1.89F * t - .23F)) / .37F;
        if (band <= 0)
            continue;
        const float fade = std::min(1.F, band * 1.8F) * std::min(1.F, (1.F - t) * 5);
        const float rise = std::sin(latitude), span = std::cos(latitude);
        for (int x = 0; x < columns; ++x) {
            if (!board[y % side][x % side] && !next[y % side][x % side])
                continue;
            const float a = step * x;
            const Vec3 radial{std::sin(a), 0, std::cos(a)};
            const auto at = center + (radial * span + Vec3{0, rise, 0}) * radius;
            if (dot(at - camera.eye, view) < -half)
                continue;
            cell(x, y, at, Vec3{radial.z, 0, -radial.x} * (half * span),
                 (Vec3{0, span, 0} - radial * rise) * half, fade);
        }
    }
}
} // namespace jamming

// The flash collapses before the next round. Slower smoke fragments mark
// where the fuse tripped, leaving the center clear to track the airframe.
void flak_burst(DrawList &scene, DrawList &alpha, Vec3 eye, const Burst &b) {
    const float t = float(b.duration - b.life + 1) / b.duration;
    const float flash = std::max(0.F, 1.F - 4.F * t);
    if (flash > 0)
        birch::draw_world_glow(scene, alpha, b.position, {1.F, .55F, .12F, 1.F}, eye,
                               {flash * 1.2F, b.radius * 1.7F, 2.5F}, flash);
    const float spin = b.position.x * .51F + b.position.z * .32F;
    const float travel = 1.F - (1.F - t) * (1.F - t) * (1.F - t);
    for (int i = 0; i < 16; ++i) {
        const float azimuth = spin + i * 2.4F;
        const float height = (i - 7.5F) / 8.F;
        const float span = std::sqrt(1.F - height * height);
        const Vec3 dir{span * std::cos(azimuth), height, span * std::sin(azimuth)};
        const auto path = dir * (b.radius * (1.1F + .18F * (i % 5)));
        if (t < .46F) {
            const float heat = 1.F - t / .46F;
            const auto tip = b.position + path * travel;
            strut(alpha, tip - path * std::min(travel, .34F * heat), tip, .22F, .22F,
                  {1.F, .38F + .51F * heat, .13F, std::sqrt(heat)}, true);
        }
        if (i % 2 == 0) {
            const auto at = b.position + path * (.4F * travel) + Vec3{0, 1.5F * t, 0};
            const float size = (.42F + t) * (1.F + .24F * (i % 3));
            brick(alpha, at, {size, size * .81F, size},
                  {.14F + flash * .86F, .12F + flash * .45F, .13F, .69F * (1.F - t)});
        }
    }
}

void emp_wave(DrawList &alpha, Vec3 at, float range, int age, int duration, bool voxel = false) {
    using namespace fields;
    const float radius = age * (range / duration);
    const float width = range * (3.F / 200.F);
    const Color pulse{.25F, .82F, 1, 1.F - float(age) / duration};
    const float step = range / duration;
    if (voxel && !age) {
        brick(alpha, at, {step, step, step}, pulse, true);
        return;
    }
    const auto band = [&](Vec3 x, Vec3 y) {
        if (!voxel) {
            field_ring(alpha, at, x, y, radius, width, pulse);
            return;
        }
        // At pilot scale the wave advances one block per tick along each axis.
        for (int i = 1; i < age; ++i)
            for (float sx : {-1.F, 1.F})
                for (float sy : {-1.F, 1.F})
                    brick(alpha, at + x * (sx * i * step) + y * (sy * (age - i) * step),
                          {step, step, step}, pulse, true);
    };
    band(east, north);
    band(east, vertical);
    band(north, vertical);
    // Each axis belongs to two bands. Draw its tips only once.
    if (voxel)
        for (auto axis : {east, north, vertical})
            for (float sign : {-1.F, 1.F})
                brick(alpha, at + axis * (sign * radius), {step, step, step}, pulse, true);
}

void world_fields(const Game &game, DrawList &scene, DrawList &alpha,
                  const birch::CameraView &view) {
    using namespace fields;
    const auto first = alpha.vertices.size();
    for (const auto &effect : game.effects()) {
        const int age = game.tick() - effect.start;
        const auto at = effect.point;
        const auto range = lengthSquared(at - view.eye);
        if (age < 0 || range > (view.far_distance + 200) * (view.far_distance + 200))
            continue;
        // Reduce particles before dropping a critical warning or a boundary.
        const bool detailed = alpha.vertices.size() - first < 100000;
        switch (effect.kind) {
        case FieldKind::smoke: {
            // Fan the aircraft smoke columns out from the canister. Keep the
            // collapsing edge in step with the simulation's sight test.
            const float fade = std::min(1.F, (smokeDuration - age) / 90.F);
            const float spread = std::min(.12F + age / 60.F, fade) * (smokeGrenade.radius / 5.F);
            const bool nearSmoke = detailed && range < 140.F * 140.F;
            const int columns = nearSmoke ? 24 : 10;
            const float size = (nearSmoke ? 1.55F : 2.15F) * spread;
            for (int i = 0; i < columns; ++i) {
                const float angle = i * 2.399963F + (effect.seed % 628) * .01F;
                const Vec3 out{std::cos(angle), 0, std::sin(angle)};
                const float radius = 4.2F * std::sqrt(float(i) / columns);
                const float wave = age * .039F + angle;
                const auto source = at + (out * (radius + .32F * std::sin(wave)) +
                                          vertical * .34F) * spread;
                const auto drift = out * (.85F + .54F * std::cos(wave)) +
                                   vertical * (.73F * std::sin(wave * 1.47F));
                const float grey = .37F + .045F * (i % 4);
                smoke_column(alpha, source, drift * spread, age + 17 * i, 12,
                             size * (1.F + .14F * std::cos(wave)),
                             {grey, grey + .02F, grey + .04F, .82F * fade}, false, spread);
            }
            break;
        }
        case FieldKind::mine: {
            brick(scene, at + vertical * .09F, {1.25F, .18F, .87F}, rubber);
            brick(scene, at + vertical * .21F, {.91F, .14F, .76F}, steel);
            const auto lamp =
                age < 60 ? signal[1] : blend(teamRed, paper, .28F * std::sin(.22F * age) + .28F);
            for (int side : {-1, 1})
                brick(scene, at + Vec3{side * .48F, .24F, 0}, {.12F, .17F, .69F}, lamp, true);
            break;
        }
        case FieldKind::cluster:
        case FieldKind::barrage:
            submunitions(game, alpha, effect, age);
            break;
        case FieldKind::napalm:
            fire_field(alpha, at, age, effect.seed, detailed && range < 180 * 180);
            break;
        case FieldKind::fallout:
            if (age < 480)
                warning_area(alpha, at, 50.F, 1.F - age / 480.F, game.tick());
            else {
                if (age < 1680 && detailed)
                    mushroom_cloud(alpha, view, at, age - 480);
                fallout_field(alpha, at, age - 480, detailed && range < 300 * 300);
            }
            break;
        case FieldKind::emp:
            emp_wave(alpha, at, 200.F, age, 60);
            break;
        case FieldKind::tripwire: {
            const auto pylons = game.tripwire_pylons(effect);
            const bool armed = age >= 30;
            const float pulse = .65F + .35F * std::sin(.24F * age);
            const Color beam = armed ? Color{.16F, .66F, 1.F, .92F * pulse}
                                     : Color{.24F, .52F, .95F, .55F};
            for (const Vec3 &p : pylons) {
                brick(scene, p + vertical * .14F, {.62F, .28F, .62F}, rubber);
                brick(scene, p + vertical * .48F, {.34F, .52F, .34F}, steel);
                brick(scene, p + vertical * .78F, {.24F, .16F, .24F}, beam, true);
            }
            for (int seg = 0; seg < 2; ++seg) {
                const Vec3 a = pylons[seg] + vertical * .72F;
                const Vec3 b = pylons[seg + 1] + vertical * .72F;
                strut(alpha, a, b, armed ? .12F : .05F, armed ? .12F : .05F, beam, true);
                if (armed)
                    strut(alpha, a, b, .045F, .045F, {.82F, .96F, 1.F, .96F}, true);
            }
            break;
        }
        }
    }
}
