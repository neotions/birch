// All transients are sampled from mission time. Rewinding to the ejection
// checkpoint replays the same debris without spawning a second particle system.
namespace {
namespace first_light_fx {
constexpr Vec3 impact{0, 18, -78.4F}, breach{50, 8, -66.7F};
constexpr Color sodium{1.8F, .62F, .09F}, ignition{2.9F, 1.78F, .53F};

float ramp(float t) {
    t = std::clamp(t, 0.F, 1.F);
    return t * t * (3.F - 2.F * t);
}

struct Pass {
    DrawList &scene, &alpha;
    birch::CameraView &camera;
    birch::CameraAxes axes;

    // Use the venue's existing fixture budget. Leave the combat and weapon
    // light slots available for the pilot and the boarding party.
    void lamp(Vec3 pos, float radius, Vec3 power) const {
        if (!camera.lighting)
            camera.lighting.emplace();
        const auto rank = [&](const birch::PointLight &light) {
            const auto c = light.color;
            return std::max({c.x, c.y, c.z}) * light.radius * light.radius /
                   (5.F + lengthSquared(camera.eye - light.position));
        };
        const birch::PointLight candidate{pos, radius, power, true};
        auto &lights = camera.lighting->lights;
        auto weakest =
            std::min_element(lights.begin(), lights.end(),
                             [&](const auto &a, const auto &b) { return rank(a) < rank(b); });
        if (rank(*weakest) < rank(candidate))
            *weakest = candidate;
    }

    void mist(Vec3 at, float w, float h, Color color) const {
        if (dot(at - camera.eye, axes.forward) > .15F && color.a > .005F)
            soft_disc(alpha, at, axes.right * w, axes.up * h, color);
    }

    // The only solid part visible in flight is a short, fast-moving core.
    // A longer, cooling wake makes the six-tick crossing legible after impact.
    void streak(float ticks) const {
        if (ticks > 64)
            return;
        constexpr Vec3 entry{-44, 86, 27};
        const auto nose = impact + entry * std::max(0.F, 1.F - ticks / 6.F);
        if (ticks < 6) {
            strut(scene, nose, nose + entry * .28F, .59F, .59F, ignition, true);
            strut(scene, nose, nose + entry * .12F, .87F, .87F, {3.4F, 3.1F, 2.4F}, true);
            birch::draw_world_glow(scene, alpha, nose, sodium, camera.eye, {0, 5, 1.36F});
        }
        for (int i = 0; i < 39; ++i) {
            const float u = i / 38.F;
            const float age = ticks - 6 * (1 - u);
            if (age <= 0)
                continue;
            const auto p = impact + entry * u +
                           Vec3{.066F * std::sin(i * 3.8F), .03F, .04F * std::cos(i * 3.1F)} * age;
            const float width = 1.45F + age * .096F;
            mist(p, width, width * 1.5F, {1.F, .83F, .65F, .38F * (1 - ramp(age / 58.F))});
        }
    }

    // A rolling front of dust reaches the bridge after the light and before
    // the falling fragments. Keep the advancing edge in world coordinates.
    void pressure(float seconds) const {
        if (seconds < .04F || seconds > .74F)
            return;
        const float radius = 234.F * seconds;
        const float density = ramp((radius - 9) / 36) * (1 - ramp((radius - 126) / 47));
        for (int i = -28; i <= 28; ++i) {
            const float a = i * .045F;
            const Vec3 edge{std::sin(a) * radius, 0, impact.z + std::cos(a) * radius};
            const float h = 3 + 3 * std::sin(7.2F * i + seconds * 18);
            mist(edge + Vec3{0, h, 0}, 9, 14, {.88F, .77F, .60F, .51F * density});
            mist(edge + Vec3{0, 13 + h, -2}, 7, 9, {.86F, .91F, 1, .13F * density});
        }
    }

    // The inner laminate holds after the surface cracks. Keeping the sheet in
    // place matches the solid bridge rail, even after the outer chips fly off.
    void glazing(float ticks) const {
        if (std::abs(camera.eye.x) > 88 || std::abs(camera.eye.z - 10) > 85)
            return;
        for (float s : {-1.F, 1.F}) {
            for (int i = 0; i < 8; ++i) {
                const float z = -11.F + 6 * i;
                const float age = (ticks - 6 - (z - impact.z) / 3.9F) / 60.F;
                const auto pane = [&](float y, float dz) { return Vec3{s * 4.43F, y, z + dz}; };
                const auto a = pane(10.34F, -3), b = pane(10.34F, 3);
                const auto c = pane(14.1F, 3), d = pane(14.1F, -3);
                for (const auto v : {a, b, c, a, c, d}) {
                    const float tint = v.y > 12 ? .17F : .063F;
                    alpha.vertices.push_back({v, kEmissiveWorldNormal, {.47F, .78F, .94F, tint}});
                }
                if (age < 0 || (i + int(s)) % 3 == 0)
                    continue;
                const auto p = pane(12 + .45F * std::cos(3.2F * i + s), .96F * std::sin(i + s));
                for (int j = 0; j < 9; ++j) {
                    const float angle = 2.4F * j + s * i;
                    const Vec3 dir{0, std::sin(angle), std::cos(angle)};
                    const Vec3 bend{0, dir.z, -dir.y};
                    const auto elbow = p + dir * (.24F + .10F * (j % 4));
                    const auto tip = elbow + dir * .49F + bend * (.16F * std::sin(j * 8.4F));
                    constexpr Color glass{.63F, .84F, .94F, .56F};
                    strut(alpha, p, elbow, .012F, .012F, glass, true);
                    strut(alpha, elbow, tip, .008F, .008F, glass, true);
                    if (age < 1.26F) {
                        const auto piece =
                            elbow + Vec3{s * (2 + j), dir.y * 3 - age * 9, 4 + dir.z * 3} * age;
                        const float spin = angle + age * (j + 9);
                        const auto edge = Vec3{std::cos(spin), .46F, std::sin(spin)} * .08F;
                        strut(alpha, piece - edge, piece + edge, .066F, .013F, glass, true);
                    }
                }
            }
        }
    }

    // Conduit and strip lamps hang below the bridge's structural crossbars.
    // The advancing front tears the fixtures loose in sequence. Fragments travel
    // toward the platform while the surviving tether swings over the walkway.
    void bridge_failure(float ticks) const {
        if (std::abs(camera.eye.x) > 85 || std::abs(camera.eye.z - 10) > 85)
            return;
        for (int i = 0; i < 7; ++i) {
            const float z = -8.F + 6.F * i;
            const float side = i % 2 ? 1.F : -1.F;
            const float age = (ticks - 6 - (z - impact.z) / 3.9F) / 60.F;
            const float time = std::max(age, 0.F);
            const bool torn = i == 0 || i == 2 || i == 3 || i == 6;
            const float swing =
                torn ? ramp(time * 4) * (.64F + std::sin(time * 7) * std::exp(-time * 1.7F) * .64F)
                     : 0;
            const auto base = Vec3{4.02F * side, 14.F, z};
            const auto axis =
                Vec3{-side * std::cos(swing), -std::sin(swing) * .67F, std::sin(swing) * .74F};
            const auto tip = base + axis * 2.2F;
            strut(scene, base, tip, .18F, .26F, iron);
            const bool live = age < 0 || (age < 1.35F && std::sin(time * 72 + i) > .65F);
            const Vec3 diffuserOffset{0, -.093F, 0};
            strut(scene, base + diffuserOffset, tip + diffuserOffset, .053F, .135F,
                  live ? ignition : steel, live);
            if (age < 0 || age > 2.5F || !torn)
                continue;
            const float flash = std::exp(-age * 12.F);
            if (flash > .004F) {
                lamp(tip, 13, Vec3{4.7F, 7.2F, 10.6F} * flash);
                mist(tip, 4, 3, {.69F, .83F, 1.3F, flash});
            }
            for (int j = 0; j < 48; ++j) {
                const float a = 2.41F * j + i;
                const float t = age - (j % 5 == 0 ? .18F * (j % 9) : .004F * (j % 7));
                if (t <= 0 || t > 1.12F)
                    continue;
                const Vec3 speed{-side * (3 + 6 * std::cos(a)), 2 * std::sin(a) - .64F * (j % 6),
                                 4.F + 2.47F * (j % 9)};
                const auto p = tip + speed * t - Vec3{0, 9 * t * t, 0};
                if (p.y < 10)
                    continue;
                if (j % 4) {
                    const auto tail = p - (speed - Vec3{0, 18 * t, 0}) * (.01F + .008F * (j % 5));
                    strut(scene, p, tail, .022F, .022F, j % 3 ? sodium : ignition, true);
                } else {
                    const float spin = 15 * t + a;
                    const auto edge = Vec3{std::sin(spin), std::cos(spin), .6F} * .16F;
                    strut(scene, p - edge, p + edge, .19F, .039F, j % 8 ? iron : steel);
                }
            }
        }
    }

    void explosion(Vec3 center, float t, float scale, unsigned seed) const {
        if (t < 0 || t > 3.F || dot(center - camera.eye, axes.forward) < -scale * 74)
            return;
        const float pulse = std::exp(-8.8F * t);
        const float heat = 1 - ramp((t - .08F) / .98F);
        const float swell = 1 - std::exp(-t * 8.6F);
        const float radius = (3 + 11 * swell) * scale;
        const auto origin = center + Vec3{0, 5 * t * scale, radius * .35F};
        if (heat > 0) {
            lamp(origin, (65 + 117 * pulse) * scale,
                 Vec3{16.F, 5.F + pulse * 6, 1.F + pulse * 4} * (heat + pulse));
            mist(origin, radius * 3, radius * 2, {1.7F, .61F, .17F, .62F * heat});
            mist(origin, 76 * scale, 4 * scale, {2.2F, 1.8F, 1.33F, pulse});
            // Expanding pockets of fuel light the darker smoke from below.
            for (int i = 0; i < 52; ++i) {
                const float a = i * 2.4F;
                const float d = .18F * (i % 7);
                const float hot = heat * (1.F - .087F * (i % 5));
                const auto p = origin + Vec3{std::sin(a) * d, std::cos(a) * d,
                                             .25F + .37F * std::sin(8.1F * i)} *
                                            radius;
                const float size = radius * (.19F + .11F * (i % 4)) * hot;
                brick(scene, p, Vec3{1.21F, 1, .89F} * size,
                      {1.89F, .13F + hot * hot, .036F + hot * hot * .39F}, true);
                if (i % 3 == 0)
                    mist(p + Vec3{0, 0, size}, size * 1.82F, size * 2,
                         {1.22F, .31F, .02F, .52F * hot});
            }
        }
        constexpr birch::ParticleBurst burst{
            .count = 158,
            .lifetime = 3,
            .minimumVelocity = {-50, -11, 2},
            .maximumVelocity = {50, 47, 40},
            .acceleration = {0, -28, 0},
            .size = {.17F, .05F},
            .tint = {{2.9F, 1.95F, .82F}, {1.F, .14F, .01F}, birch::AnimationCurve::smooth}};
        std::array<birch::ParticleSample, burst.count> fragments;
        const auto batch = birch::sample_burst(burst, {}, seed, t, fragments);
        for (size_t i = 0; i < batch.written; ++i) {
            const auto &f = fragments[i];
            const auto p = center + f.position * scale;
            if (p.y < 0 || (i % 3 && t > .54F + .15F * (i % 6)))
                continue;
            if (i % 3) {
                const auto tail = p - f.velocity * (scale * (.012F + .007F * (i % 7)));
                strut(scene, p, tail, f.size * scale, f.size * scale,
                      {f.tint.x, f.tint.y, f.tint.z}, true);
            } else {
                const float a = float(i) * .76F + t * (3 + i % 8);
                const float side = scale * (.19F + .08F * (i % 9)) * (1 - ramp(t - 2));
                const auto edge = Vec3{std::sin(a), std::cos(a), .32F} * side;
                strut(scene, p - edge, p + edge, side, .27F * side, i % 2 ? steel : iron);
                mist(p - f.velocity * (.08F * scale), side * 5, side * 5,
                     {.17F, .14F, .14F, .43F * (1 - ramp(t * .7F))});
            }
        }
    }

    // Rolling, buoyant smoke with a broad sooty core, a pale windward edge
    // and smaller, hotter cells near the fire. Do not respawn at the top.
    void plume(Vec3 base, float seconds, float size) const {
        if (seconds < 0 || dot(base - camera.eye, axes.forward) < -size * 45.F)
            return;
        for (int i = 47; i >= 0; --i) {
            const float life = 4.1F + .38F * (i % 6);
            const float age = seconds - i * .095F;
            if (age < 0)
                continue;
            const float k = std::fmod(age, life) / life;
            const float a = i * 2.4F + 3 * k;
            const float r = 1.4F + k * 4;
            const Vec3 offset{std::cos(a) * r + 18 * k * k, k * 36, std::sin(a) * r + 3 * k};
            const auto p = base + offset * size;
            const float width = size * (2.5F + 8 * k + .28F * (i % 5));
            const float fire = 1 - ramp(k * 4);
            const float density = ramp(k * 12) * (1 - ramp((k - .60F) * 2.5F));
            const float grey = .094F + .058F * std::sin(a + .5F) + .17F * k;
            mist(p, width, width * 1.18F,
                 {grey + .83F * fire, grey + .22F * fire, grey + .02F, .89F * density});
            mist(p + Vec3{-.61F, .42F, .26F} * width, .67F * width, .63F * width,
                 {.47F, .47F, .49F, density * .27F});
        }
        station_fire(scene, alpha, camera, base, size * 1.45F, seconds);
        lamp(base + Vec3{0, size, size}, 14 * size,
             Vec3{8, 2.2F, .21F} * (.84F + .16F * std::sin(seconds * 13.F)));
    }

    void scar(float t) const {
        if (t < 0 || dot(impact - camera.eye, axes.forward) < -15)
            return;
        // A torn edge follows the original facade's 2.68 m window grid.
        // Leave the sides of the building recognizable through the smoke.
        constexpr Color charred{.075F, .064F, .069F};
        for (int x = -3; x <= 3; ++x) {
            const float y = 5.8F - .31F * x * x;
            const auto spine = impact + Vec3{2.68F * x, .56F * std::sin(6.7F * x), .34F};
            brick(scene, spine, {2.68F, 2 * y, .63F}, charred);
            for (float side : {-1.F, 1.F}) {
                const auto edge = spine + Vec3{0, side * y, .23F};
                const float buckle = .61F + .36F * std::sin(2.17F * x + side);
                const auto lip = edge + Vec3{.44F * side, -side * 1.75F, buckle * 2};
                strut(scene, edge, lip, .31F, 2.22F, iron);
                strut(scene, lip, lip + Vec3{-.82F, .18F, .4F}, .15F, .11F, x % 2 ? steel : sodium,
                      x % 2 == 0);
                brick(scene, edge, {2.69F, .3F, .3F}, rubber);
            }
        }
    }

    void fracture(float age) const {
        if (age < 0)
            return;
        // A pierced pressure door. Torn, bent ribs sit proud of the black
        // opening, while scraps and condensate accelerate toward its centre.
        brick(scene, breach, {7, 6.8F, .11F}, {.013F, .019F, .039F}, true);
        for (int i = 0; i < 28; ++i) {
            const float a = i * .2244F;
            const Vec3 edge{std::cos(a), std::sin(a), 0};
            const auto lip = breach + edge * (3.1F + .16F * (i % 4));
            strut(scene, lip - Vec3{0, 0, .14F}, lip + edge * 1.85F + Vec3{0, 0, .3F * (i % 5)},
                  .44F, .98F, i % 3 ? iron : steel);
            brick(scene, lip + Vec3{0, 0, .17F}, {.24F, .24F, .24F}, sodium, true);
        }
        const float drag = 1 - .81F * ramp((age - 3) / 8);
        for (int i = 0; i < 62; ++i) {
            const float k = std::fmod(age * (.49F + .037F * (i % 7)) + i * .391F, 1.F);
            const float a = i * 2.4F + 5.8F * k;
            const Vec3 radial{std::sin(a), std::cos(a), 0};
            const float u = 1 - k * k * k;
            const auto p = breach + radial * (1 + u * 5) + Vec3{0, -1.8F, 8.2F} * u;
            mist(p, 2.35F, 1.6F, {.68F, .85F, .97F, .38F * k * drag});
            if (i % 3 == 0 && i < 62 * drag) {
                const float length = (.12F + .07F * (i % 5)) * ramp(k * 4);
                strut(scene, p, p + radial * length, length * .48F, .036F,
                      i % 2 ? bone : pumpCopper);
            }
        }
        lamp(breach + Vec3{0, 0, 2}, 18, {1, 3.4F, 6.5F});
    }

    void occupation(float t) const {
        // The first formation crosses the gap above Freight just after the
        // impact. Following flights come out of the smoke at long intervals.
        if (t < .8F)
            return;
        const float travel = std::fmod(t - .8F, 19.F);
        if (travel > 9.F)
            return;
        for (int i = 0; i < 4; ++i) {
            birch::FlightState flight{};
            flight.position = {-202 + travel * 61 - 23 * i,
                               55 - 6 * std::sin(.68F * travel) + 4 * i, -42 + i * 12.F};
            flight.heading = 1.5707963F;
            flight.bank = .28F * std::sin(.68F * travel);
            if (dot(flight.position - camera.eye, axes.forward) < -7)
                continue;
            airframe(scene, flight);
            const auto frameAxes = birch::flight_frame(flight);
            for (float s : {-1.F, 1.F}) {
                const auto tip = flight.position + frameAxes.transform({.59F * s, -.11F, -3});
                strut(scene, tip, tip - frameAxes.forward * 2.1F, .38F, .34F, {.32F, 1.16F, 2.F},
                      true);
                mist(tip, 2.2F, 1.5F, {.43F, .73F, 1, .61F});
            }
        }
    }

    // Fixed launch hardware stays in the bay, even after the pilot is aboard.
    void clamps(const DropPod &pod) const {
        const auto seat = DropPod::cradle;
        if (dot(seat - camera.eye, axes.forward) < -28 ||
            lengthSquared(seat - camera.eye) > 270 * 270)
            return;
        const float release = ramp((pod.time + .23F) * 4.8F);
        brick(scene, seat - Vec3{0, 3.02F, 0}, {6.65F, 1.15F, 7.9F}, iron);
        brick(scene, seat - Vec3{0, 3.68F, 0}, {6.21F, .26F, 8.1F}, pumpCopper);
        for (int k = -4; k <= 4; ++k)
            brick(scene, seat + Vec3{3.34F, -3.04F, .8F * k}, {.17F, .45F, .54F},
                  k % 2 ? steel : sodium, k % 2 != 0);
        for (float s : {-1.F, 1.F}) {
            const auto root = seat + Vec3{0, -3.F, s * 3.73F};
            for (float f : {-1.F, 1.F}) {
                const auto post = root + Vec3{f * 2.32F, 0, 0};
                brick(scene, post - Vec3{0, 5.9F, 0}, {1.17F, 11.8F, 1.24F}, steel);
                brick(scene, post - Vec3{-.61F, 5.9F, 0}, {.16F, 9.6F, .84F}, pumpCopper);
                for (int j = 0; j < 3; ++j)
                    strut(scene, post - Vec3{0, 4.F * j, 0},
                          post - Vec3{f * 4.64F, 4.F * j + 3.9F, 0}, .45F, .43F, iron);
                const auto elbow = post + Vec3{0, 3.44F - release * 3.3F, s * (1.9F * release)};
                const auto shoe = elbow - Vec3{0, 0, s * 1.42F};
                strut(scene, post, elbow, .85F, .84F, iron);
                strut(scene, elbow, shoe, .7F, .71F, steel);
                brick(scene, shoe, {1.27F, 1.48F, .68F}, pumpCopper);
                brick(scene, shoe + Vec3{.65F, 0, 0}, {.06F, .96F, .24F}, sodium, true);
            }
            const auto origin = seat + Vec3{-2.42F, -2.F, s * 1.6F};
            strut(scene, origin - DropPod::rail * 9, origin + DropPod::rail * 25, .66F, .96F,
                  steel);
            strut(scene, origin - DropPod::rail * 9 + Vec3{.36F, 0, 0},
                  origin + DropPod::rail * 25 + Vec3{.36F, 0, 0}, .074F, .098F, sodium, true);
            for (int j = -2; j <= 7; ++j) {
                const auto p = origin + DropPod::rail * (j * 3.43F);
                brick(scene, p, {.97F, .77F, 1.07F}, iron);
                brick(scene, p + Vec3{.5F, 0, 0}, {.05F, .36F, .85F}, pumpCopper);
                if (j > 0)
                    strut(scene, p, p + Vec3{-3.4F, -3.F, -1.6F * s}, .47F, .47F, steel);
            }
        }
        strut(scene, seat + Vec3{-5.82F, -5.F, 0},
              seat + Vec3{-5.82F, -5.F, 0} + DropPod::rail * 24, 1.9F, 1.42F, iron);
        strut(scene, seat + Vec3{-5.82F, -5.F, 0}, seat + Vec3{-5.82F, -14.8F, 0}, 2, 2, steel);
        // A launch carriage spans the twin pylons. The steel fingers rotate
        // down out of the capsule's path only after the hatch dogs engage.
        for (float side : {-1.F, 1.F}) {
            const auto base = seat + Vec3{.7F, -3.67F, 4.84F * side};
            brick(scene, base - Vec3{0, 5.57F, 0}, {3.92F, 11.14F, 1.64F}, iron);
            brick(scene, base + Vec3{2.04F, -5.57F, 0}, {.19F, 10.61F, 1.08F}, pumpCopper);
            brick(scene, base + Vec3{2.16F, -5.18F, 0}, {.08F, 8.7F, .33F}, steel);
            for (int j = 0; j < 5; ++j) {
                const auto collar = base - Vec3{0, 2.51F * float(j), 0};
                brick(scene, collar, {4.53F, .62F, 2.25F}, rubber);
                brick(scene, collar + Vec3{2.31F, 0, 0}, {.13F, .18F, 1.58F}, sodium, true);
            }
            const auto hinge = base + Vec3{1.29F, .52F, 0};
            const auto fork = hinge + Vec3{0, 4.44F * (1 - release), side * 4.44F * release};
            const auto grab = fork - Vec3{0, .38F, side * 2.18F};
            strut(scene, hinge, fork, .9F, 1.06F, steel);
            strut(scene, fork, grab, .92F, .93F, iron);
            brick(scene, hinge, {1.91F, 1.67F, 1.76F}, iron);
            brick(scene, fork, {1.28F, 1.44F, 1.65F}, pumpCopper);
            brick(scene, grab, {1.38F, 1.97F, 1.08F}, steel);
            brick(scene, grab + Vec3{.71F, 0, 0}, {.084F, 1.6F, .53F}, rubber);
            for (int j = -1; j <= 1; ++j)
                brick(scene, grab + Vec3{.765F, .44F * float(j), 0}, {.074F, .16F, .35F},
                      release > .16F ? ignition : sodium, true);
            strut(scene, base + Vec3{0, -4.4F, 1.04F * side}, fork, .51F, .51F, pumpCopper);
            if (pod.time > -.21F && pod.time < .67F) {
                const float elapsed = pod.time + .21F;
                for (int j = 0; j < 15; ++j) {
                    const float phase = elapsed - float(j) * .019F;
                    if (phase < 0 || phase > .55F)
                        continue;
                    const auto at = grab + Vec3{phase * 3.7F, phase * 5.6F, phase * side * 8};
                    mist(at, .39F + phase * 2, .42F + phase * 3,
                         {.69F, .83F, .96F, .21F * (1 - phase / .55F)});
                }
            }
        }
        if (pod.time >= 0 && pod.time < 1.3F) {
            explosion(seat - DropPod::rail * 3.5F, pod.time, .38F, 239);
            const float wave = pod.time * 49.F;
            if (wave < 19)
                for (int i = 0; i < 34; ++i) {
                    const float a = float(i) * .18479957F;
                    const auto p = seat + Vec3{std::cos(a) * wave, -3.38F + .7F * std::sin(4 * a),
                                               std::sin(a) * wave};
                    mist(p, 1.38F + .11F * wave, .66F + .087F * wave,
                         {1.29F, .87F, .58F, .51F * (1 - wave / 19)});
                }
        }
    }

    void exhaust(const DropPod &pod) const {
        if (pod.time < 0 || pod.time > 4.18F)
            return;
        const float throttle = 1.F - ramp((pod.time - 2.83F) / 1.12F);
        const float power = throttle * (.95F + .045F * std::sin(pod.time * 91));
        for (const auto bell : escapeBells) {
            const auto jet = pod.position + pod.transform(bell);
            const auto axis = pod.transform({0, 0, 1});
            // Bright inner cores and a much wider diffuse wake. In vacuum
            // the plume expands past the bell, leaving the silhouette legible.
            if (throttle > .004F) {
                lamp(jet - axis * .65F, 5.7F, Vec3{.49F, 1.38F, 2.73F} * power);
                const float flare = .41F * power;
                strut(scene, jet, jet - axis * (1.5F * power), flare, flare, {1.4F, 1.8F, 2.F},
                      true);
                for (int i = 0; i < 24; ++i) {
                    const float k = i / 24.F;
                    const float pulse = std::cos(29 * k - 12 * pod.time);
                    const float r = (.68F + 1.14F * k + .055F * pulse) * power;
                    const float glow = (1 - k) * (1 - k) * power;
                    const auto center = jet - axis * (12.4F * k * power);
                    mist(center, r, r,
                         {.48F + .38F * glow, .8F, 1.55F, glow * (.58F + .08F * pulse)});
                    mist(center, 2.31F * r, 2.31F * r, {.15F, .41F, 1.12F, glow * .095F});
                }
            }
            // Sample older nozzle poses so the residual trails follow the turn.
            for (int i = 0; i < 17; ++i) {
                const float age = i * .009F;
                const DropPod wake(DropPod::ignition + int((pod.time - age) * 60));
                if (wake.time < 0)
                    break;
                const auto tail =
                    wake.position + wake.transform(bell) - wake.direction * (age * 72);
                mist(tail, 1.2F + age * 11, 1.2F + age * 11,
                     {.36F, .65F, 1.F, .103F * (1 - i / 17.F) * power});
            }
        }
    }

    // Pressure panels tumble past the escape path, timed by the same
    // slowed simulation clock as the pilot. Leave the grab bar reachable.
    void shrapnel(Vec3 wreck, float t) const {
        if (t < 0 || t > 1.84F)
            return;
        // A torn service duct disintegrates in the opposite direction to
        // Orion's ejecta. The rider passes through the middle of the spray.
        for (int i = 0; i < 16; ++i) {
            const float side = i % 2 ? 1.F : -1.F;
            const float dt = t - .14F - .019F * float(i);
            if (dt < 0)
                continue;
            const Vec3 launch = DropPod::cradle +
                                Vec3{2.7F + float(i % 5), 2.94F + .51F * float(i % 4), side * 6.1F};
            const Vec3 velocity{6.8F + float((i * 3) % 9), .43F * float(i % 5), -side * 5.68F};
            const Vec3 p = launch + velocity * dt - Vec3{0, 8.62F * dt * dt, 0};
            if (dot(p - camera.eye, axes.forward) < .94F || lengthSquared(p - camera.eye) < 1.44F)
                continue;
            const float spin = float(i) * .91F + dt * (3.F + float(i % 8));
            const float span = i % 4 == 1 ? .98F : .43F;
            const Vec3 axle = Vec3{std::sin(spin), std::cos(spin), .46F * side} * span;
            const Vec3 offset{.24F * std::cos(spin), -.24F * std::sin(spin), 0};
            strut(scene, p - axle, p + axle, .41F, .16F, iron);
            strut(scene, p - axle + offset, p + axle + offset, .09F, .088F, pumpCopper);
            strut(scene, p + axle, p + axle - offset * 2.F, .144F, .21F, steel);
            for (int j = 0; j < 3; ++j) {
                const auto spark =
                    p - axle + offset * float(j) + Vec3{.28F * float(j), -.15F * float(j), 0};
                strut(scene, spark, spark - velocity * .024F, .027F, .026F, sodium, true);
            }
        }
        for (int i = 0; i < 87; ++i) {
            const float k = i * 2.39996F;
            const float s = i % 2 ? 1.F : -1.F;
            const float age = t - .026F * (i % 19);
            if (age < 0)
                continue;
            const Vec3 velocity{-13.2F - (i * 17 % 11), 7.F + (i * 19 % 13), s * (.43F + i % 6)};
            const Vec3 p = wreck + Vec3{-2.4F - i % 9, 6.F + i % 6, s * (1.35F + .34F * (i % 11))} +
                           velocity * age - Vec3{0, 8.8F * age * age, 0};
            if (dot(p - camera.eye, axes.forward) < 1.22F)
                continue;
            const float a = k + age * (4 + i % 9);
            const float span = i % 11 == 0 ? .97F : .114F + (i % 7) * .11F;
            const Vec3 axis{std::cos(a), std::sin(a), std::sin(.61F * a)};
            const Vec3 edge{-.36F * std::sin(a), .36F * std::cos(a), .3F};
            strut(scene, p - axis * span, p + axis * span, span * .67F, .086F,
                  i % 4 ? steel : iron);
            strut(scene, p - axis * span + edge * span, p + axis * span + edge * span, .048F, .072F,
                  i % 3 ? pumpCopper : sodium, i % 3 == 0);
            if (i % 4 == 0)
                strut(scene, p + axis * span, p + axis * span - edge * span * 1.7F, .126F, .18F,
                      iron);
        }
    }

    void bay(Vec3 latch, int reel, bool armed) const {
        if (dot(latch - camera.eye, axes.forward) < -6 ||
            lengthSquared(latch - camera.eye) > 125.F * 125.F)
            return;
        const auto piece = [&](Vec3 p, Vec3 size, Color c, bool lit = false) {
            brick(scene, latch + p, size, c, lit);
        };
        const auto rail = [&](Vec3 a, Vec3 b, float width, Color c, bool lit = false) {
            strut(scene, latch + a, latch + b, width, width, c, lit);
        };
        const Color ceramic{.85F, .82F, .72F}, red{.8F, .182F, .055F}, matte{.037F, .054F, .072F};
        const float seal = ramp((float(reel) - 76) / 20.F);
        const Color cabin = blend({.53F, .83F, 1.06F}, {1.38F, .31F, .063F}, seal);
        const auto rim = [](int i, float x, float r) {
            const float a = float(i) * std::numbers::pi_v<float> * .25F;
            return Vec3{x, r * std::cos(a), r * std::sin(a)};
        };
        // The collar is recessed into a tapered pressure cell. A central
        // grab bar spans the rear wall; the light cuts on a confirmed hit.
        for (int i = 0; i < 8; ++i) {
            rail(rim(i, 2.18F, 1.92F), rim(i + 1, 2.18F, 1.92F), .78F, iron);
            rail(rim(i, 2.61F, 1.95F), rim(i + 1, 2.61F, 1.95F), .53F, ceramic);
            rail(rim(i, 2.94F, 2.02F), rim(i + 1, 2.94F, 2.02F), .23F, red);
            rail(rim(i, 2.96F, 1.81F), rim(i + 1, 2.96F, 1.81F), .156F, matte);
            piece(rim(i, 3.01F, 1.99F), {.27F, .37F, .37F}, iron);
            piece(rim(i, 3.17F, 1.99F), {.059F, .164F, .164F}, cabin, true);
            rail(rim(i, -.26F, 1.45F), rim(i + 1, -.26F, 1.45F), .21F, steel);
            if (armed)
                rail(rim(i, .01F, 1.35F), rim(i + 1, .01F, 1.35F), .113F, {.27F, 2.F, 1.81F}, true);
        }
        for (float s : {-1.F, 1.F}) {
            piece({.71F, 1.71F * s, 0}, {2.78F, .19F, 2.95F}, matte);
            piece({.71F, 0, 1.71F * s}, {2.78F, 2.95F, .19F}, matte);
            piece({1.04F, 1.91F * s, 0}, {2.74F, .56F, 2.11F}, iron);
            piece({1.05F, 0, 1.84F * s}, {2.72F, 2.27F, .38F}, red);
            for (float f : {-1.F, 1.F}) {
                piece({.73F, 1.44F * s, 1.4F * f}, {2.78F, .55F, .53F}, matte);
                piece({2.51F, 1.58F * s, 1.57F * f}, {.44F, .72F, .63F}, iron);
                piece({2.78F, 1.55F * s, 1.57F * f}, {.23F, .42F, .46F}, pumpCopper);
                piece({-.22F, .73F * s, .7F * f}, {.28F, .74F, .88F}, rubber);
            }
            for (float x : {.12F, .84F, 1.56F, 2.21F}) {
                piece({x, 0, 1.58F * s}, {.12F, 2.55F, .096F}, steel);
                piece({x, 1.58F * s, 0}, {.12F, .096F, 2.54F}, steel);
                piece({x, 0, 1.52F * s}, {.084F, 1.06F, .048F}, cabin, true);
                for (float f : {-1.F, 1.F}) {
                    rail({x, 1.16F * f, 1.58F * s}, {x, 1.58F * f, 1.16F * s}, .15F, iron);
                    piece({x, 1.5F * f, .78F * s}, {.5F, .067F, .14F}, cabin, true);
                }
            }
            piece({-.04F, 0, 1.11F * s}, {.34F, .58F, .22F}, steel);
        }
        piece({-.12F, 0, 0}, {.25F, .34F, 2.36F}, iron);
        piece({.027F, 0, 0}, {.067F, .152F, 2.17F}, armed ? Color{.21F, 2.3F, 1.88F} : pumpCopper,
              armed);
        if (armed)
            mist(latch + Vec3{.17F, 0, 0}, 2.1F, 1.42F, {.15F, 1.01F, .98F, .34F});
        if (reel < DropPod::ignition + 9)
            lamp(latch + Vec3{1.22F, .81F, 0}, 5.16F,
                 birch::lerp({1.05F, 2.64F, 3.09F}, {3.1F, .48F, .14F}, seal));

        // A guillotine pair closes around a real strip of window. Recessed
        // pressure dogs slide home after the halves have met their stops.
        if (reel >= 76) {
            for (float s : {-1.F, 1.F}) {
                const float gap = 1.86F - 1.32F * seal;
                const float height = 1.86F - gap;
                if (height > .001F) {
                    const float y = s * (gap + height * .5F);
                    piece({2.57F, y, 0}, {.29F, height, 3.4F}, matte);
                    piece({2.4F, y, 0}, {.094F, height * .88F, 2.98F}, steel);
                    piece({2.34F, y, 0}, {.05F, height * .74F, 2.63F}, iron);
                    piece({2.31F, s * gap, 0}, {.11F, .16F, 2.93F}, rubber);
                    piece({2.23F, s * gap, 0}, {.06F, .038F, 2.41F}, cabin, true);
                    piece({2.74F, y, 0}, {.12F, height * .83F, 2.81F}, ceramic);
                    piece({2.81F, y, 0}, {.04F, height * .36F, 2.83F}, red);
                    for (int j = -4; j <= 4; ++j) {
                        const float z = float(j) * .227F;
                        piece({2.28F, y, z}, {.069F, height * .44F, .112F}, matte);
                    }
                }
                const float bolt = ramp((float(reel) - 94) / 6.F);
                const float z = s * (1.67F - .47F * seal);
                piece({2.58F, 0, z}, {.34F, 2.51F, .76F}, iron);
                piece({2.34F, 0, z}, {.18F, 2.23F, .5F}, matte);
                piece({2.22F, 0, z}, {.12F, 1.65F, .28F}, pumpCopper);
                piece({2.16F, .49F * (1 - bolt), z}, {.11F, .58F, .36F}, steel);
                piece({2.08F, .49F * (1 - bolt), z}, {.07F, .14F, .21F},
                      bolt > .8F ? ignition : cabin, true);
                piece({2.8F, 0, z}, {.12F, 2.57F, .64F}, ceramic);
                for (float f : {-1.F, 1.F})
                    rail({2.19F, .24F * f, z - s * .35F}, {2.19F, gap * f, z - s * .69F}, .128F,
                         iron);
            }
        }
        if (reel >= 0 && reel < 46) {
            const auto hook = latch + Vec3{.12F, 0, 0};
            const auto wrist =
                camera.eye + axes.forward * .49F - axes.right * .24F - axes.up * .21F;
            strut(scene, wrist, hook, .034F, .034F, matte);
            const auto trim = axes.right * .018F;
            strut(scene, wrist + trim, hook + trim, .009F, .009F, steel);
            brick(scene, hook, {.22F, .17F, .26F}, red);
            const auto elbow = wrist - axes.forward * .28F - axes.up * .29F;
            strut(scene, elbow, wrist, .142F, .119F, matte);
            strut(scene, elbow + axes.up * .05F, wrist + axes.up * .043F, .119F, .052F, steel);
            strut(scene, wrist, wrist + axes.forward * .13F, .109F, .096F, rubber);
        }
    }
    void ejection(Vec3 feet, float seconds) const {
        // The existing Titan death draws Orion's actual components. The
        // ejection charge adds a cone of light scrap rising with the pilot.
        const auto seat = feet + Vec3{0, 5, 0};
        plume(feet + Vec3{1, 1, 0}, seconds, 1.58F);
        if (seconds > 1.45F)
            return;
        constexpr birch::ParticleBurst spray{
            .count = 110,
            .lifetime = 1.45F,
            .minimumVelocity = {-19, 13, -17},
            .maximumVelocity = {14, 37, 17},
            .acceleration = {0, -21, 0},
            .size = {.062F, .01F},
            .tint = {{2.8F, 1.64F, .5F}, {1.F, .11F, .01F}, birch::AnimationCurve::smooth}};
        std::array<birch::ParticleSample, spray.count> sparks;
        const auto batch = birch::sample_burst(spray, seat, 453, seconds, sparks);
        for (size_t i = 0; i < batch.written; ++i) {
            const auto &p = sparks[i];
            if (i % 4) {
                strut(scene, p.position, p.position - p.velocity * .017F, p.size, p.size,
                      {p.tint.x, p.tint.y, p.tint.z}, true);
            } else {
                const float a = seconds * (6 + i % 5) + float(i);
                const auto edge = Vec3{std::sin(a), std::cos(a), .32F} * p.size * 3;
                strut(scene, p.position - edge, p.position + edge, .072F, .16F,
                      i % 8 ? steel : iron);
            }
        }
        lamp(seat, 19, Vec3{8, 3.7F, .74F} * std::exp(-seconds * 3.4F));
    }
};
} // namespace first_light_fx
} // namespace

static void fall_effects(const Game &game, birch::CameraView &camera, birch::DrawList &scene,
                         birch::DrawList &alpha) {
    using namespace first_light_fx;
    const auto &m = game.first_light();
    const Pass effects{scene, alpha, camera, camera.axes()};
    const int strike = m.visible_strike();
    const float hatch = m.report.on_air() ? 0.F : ramp((m.reel - 46.F) / 60.F);
    outer_ring::draw_hull(scene, alpha, hatch);
    const Vec3 rim = outer_ring::center();
    const float separation = (strike - outer_ring::impactTick) / 60.F;
    if (dot(rim - camera.eye, effects.axes.forward) > -80.F) {
        outer_ring::draw_spans(scene, strike);
        if (separation >= 0)
            effects.explosion(rim, separation, 2.6F, 149);
    }
    if (!m.report.on_air()) {
        const DropPod pod(m.reel);
        effects.clamps(pod);
        const auto first = scene.vertices.size();
        effects.bay(pod.position, m.reel, m.aiming());
        if (dot(pod.position - camera.eye, effects.axes.forward) >= -6.F &&
            lengthSquared(pod.position - camera.eye) < 125.F * 125.F)
            drop_pod_shell(scene, pod.position, pod.time);
        if (pod.time > .09F) {
            for (auto &v : std::span{scene.vertices}.subspan(first)) {
                v.position = pod.position + pod.transform(v.position - pod.position);
                if (v.normal != kEmissiveWorldNormal)
                    v.normal = pod.transform(v.normal);
            }
        }
        effects.exhaust(pod);
        if (pod.time > 1.18F) {
            // The camera has cleared the pressurised bay into vacuum.
            camera.haze_scale = 0;
            camera.graphics.saturation = 1.04F;
            camera.graphics.darkWarmth = -.11F;
            camera.graphics.lightWarmth = .09F;
            return;
        }
    }
    // Reflected light from the platform canopy and the upper gantry.
    // Both go out with the station circuit when the pressure wave hits.
    if (lengthSquared(camera.eye - Vec3{0, 12, 42}) < 30 * 30) {
        effects.lamp({-3.8F, 15.3F, 45.4F}, 11, {3.51F, 2.65F, 1.82F});
        effects.lamp({4.6F, 15.3F, 40.6F}, 10, {1.38F, 2.58F, 3.33F});
        effects.lamp({.7F, 22.8F, 39.1F}, 8, {3.83F, 2.7F, 1.84F});
    }
    if (lengthSquared(camera.eye - FirstLight::hangar) < 45 * 45) {
        effects.lamp({85.F, 8.3F, -50.4F}, 13, {9.8F, 6.47F, 3.6F});
        effects.lamp({92.6F, 6.1F, -57.4F}, 12, {2.96F, 7.81F, 11.2F});
    }
    effects.glazing(float(strike));
    effects.bridge_failure(float(strike));
    if (strike < 30 && lengthSquared(camera.eye - Vec3{m.train_x(), 11, 52}) < 24 * 24)
        for (float x : {-1.85F, 1.85F})
            effects.lamp({m.train_x() + x, 12.48F, 52}, 5.2F, {1.37F, 1.81F, 2.04F});
    if (strike < 0)
        return;

    // The initial flash, loss of station power and slower emergency circuit
    // recovery share the same clock as the impact and the carriage failure.
    const float ticks = float(strike);
    const float t = (ticks - 6) / 60.F;
    const float flash = t >= 0 ? std::exp(-10.F * t) : 0.F;
    const float loss = ramp((ticks - 30) / 4.F);
    const float emergency = ramp((ticks - 51) / 66.F);
    const float recovery = 1 - .89F * loss + .61F * emergency;
    auto &sky = camera.atmosphere;
    constexpr std::array reflectance{1.37F, .87F, .51F};
    for (int i = 0; i < 3; ++i) {
        sky.key[i] *= recovery;
        sky.ambient[i] = sky.ambient[i] * recovery + reflectance[i] * flash;
    }
    camera.graphics.darkWarmth = std::lerp(camera.graphics.darkWarmth, -.22F, loss);
    camera.graphics.lightWarmth = std::lerp(camera.graphics.lightWarmth, .12F, loss);
    camera.graphics.saturation = std::lerp(camera.graphics.saturation, .79F, loss);
    if (camera.lighting && loss > 0) {
        for (auto &lamp : camera.lighting->lights)
            lamp.color *= recovery;
    }
    if (emergency > 0) {
        for (float z : {-10.F, 26.F}) {
            for (float s : {-1.F, 1.F}) {
                const Vec3 beacon{3.28F * s, 8.8F, z};
                const float pulse = emergency * (.58F + .41F * std::cos(t * 5.4F + z));
                effects.lamp(beacon, 14, Vec3{8.4F, .39F, .088F} * pulse);
                birch::draw_world_glow(scene, alpha, beacon, {1, .09F, .018F}, camera.eye,
                                       {.26F, 2.7F, 1.25F}, pulse);
            }
        }
    }

    // A moving barricade separates the active boarding lane from the
    // withdrawal lane. Its beacons turn green as the rear guard passes.
    if (m.sortie >= 0 && m.eject < 0) {
        const float opened = ramp(m.retreat / 42.F);
        for (float z : {-1.F, 12.7F}) {
            brick(scene, {-94, 2.1F, z}, {.95F, 4.2F, .92F}, iron);
            const Color beacon = m.retreat < 0 ? Color{2.6F, .12F, .04F} : Color{.15F, 2.F, 1.5F};
            brick(scene, {-94, 4.2F, z}, {1, .45F, 1}, beacon, true);
            effects.lamp({-93.4F, 4.27F, z}, 7.F, {beacon.r, beacon.g, beacon.b});
        }
        if (opened < 1) {
            for (int k = 0; k < 18; ++k)
                brick(scene, {-94, 2.8F - 3.6F * opened, -.65F + .77F * k}, {.39F, .78F, .762F},
                      k % 2 ? sodium : iron, k % 2 == 1);
        }
        if (m.impact > 0) {
            const auto blast = game.player().feet + Vec3{-5, 5.2F, -1.2F};
            effects.explosion(blast, m.impact / 60.F, .34F, 322);
            effects.plume(blast, m.impact / 60.F - .18F, .64F);
        }
    }
    // Each rear-guard walker gets its own lock. Roll the shutter into
    // place in strips so the exit stays open until the walker is inside.
    if (!m.report.on_air() && m.hold >= 0 && camera.eye.x < 36) {
        for (size_t i=0;i<m.column.size();++i) {
            const auto &unit=m.column[i];
            const float x=FirstLight::Escort::berth_x(i);
            const float s=FirstLight::Escort::side(i);
            const float z=10+s*12.54F;
            const auto c=unit.departed ? Color{.15F,1.65F,.94F} : sodium;
            const float shut=ramp(unit.sealing/57.F);
            for(int k=0;k<12;++k) {
                const float y=11.6F - shut*11.28F+.94F*k;
                if(y>=11.6F) break;
                brick(scene,{x,y+.47F,z},{6.2F,.95F,.42F},k%3?steel:iron);
                brick(scene,{x,y+.87F,z-.22F*s},{6.09F,.12F,.18F},k<2?c:iron,k<2);
            }
            brick(scene,{x,11.89F,z-.68F*s},{3.2F,.28F,.14F},c,true);
            effects.lamp({x,9.5F,z-s*1.62F},10.F,{c.r*3,c.g*3,c.b*3});
        }
    }
    effects.streak(ticks);
    effects.scar(t);
    effects.explosion(impact, t, 1.63F, 602);
    // The exposed power trunk runs up the outside of the bridge. These
    // short secondary flashes pass the pilot with the pressure wave.
    effects.explosion({-6.2F, 12, -10}, t - .29F, .49F, 351);
    effects.explosion({5.8F, 10.1F, 5}, t - .355F, .34F, 352);
    effects.plume({-5.1F, 9, -10}, t - .6F, .78F);
    effects.pressure(t);
    effects.plume(impact + Vec3{0, 0, 1.6F}, t - .27F, 2.5F);
    effects.occupation(t);
    effects.explosion(breach, t - 1.3F, .49F, 712);
    effects.fracture(t - 1.3F);
    effects.plume(breach + Vec3{5.8F, -2.7F, 1.5F}, t - 1.52F, .86F);
    effects.explosion({-31, 2, 29}, t - 1.9F, .36F, 309);
    effects.plume({-31, 1.7F, 27.8F}, t - 2, 1.1F);
    if (m.eject >= 0 && !m.report.on_air()) {
        effects.ejection(m.wreck, m.flight_time() / 60.F);
        effects.shrapnel(m.wreck, m.flight_time() / 60.F);
    }
}
