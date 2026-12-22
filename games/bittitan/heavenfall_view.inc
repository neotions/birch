// A ruptured traction pack below the broken hinge and a pair of fires
// venting from the freight-side roofs. Keep the smoke out of the firing lanes.
void station_fire(DrawList &scene, DrawList &alpha, const birch::CameraView &camera, Vec3 base,
                  float size, float seconds) {
    const auto [forward, right, vertical] = camera.axes();
    if (dot(base - camera.eye, forward) < -size * 16)
        return;
    const float t = seconds + base.x * 1.37F + 350;
    for (int i = 0; i < 19; ++i) {
        const float theta = i * 7.14F;
        const float k = std::fmod(t * (.78F + .039F * (i % 8)) + i * .19F, 1.F);
        const float radial = (.29F + (i % 6) * .19F) * (1 - k * .55F);
        const Vec3 v{std::cos(theta) * radial + .48F * k, 0, std::sin(theta) * radial};
        const float h = (.55F + .51F * (i % 4)) * (1 - k);
        const auto p = base + (v + Vec3{0, 2.59F * k, 0}) * size;
        strut(scene, p, p + Vec3{.16F, h, -.15F} * size, .49F * size * (1 - k),
              .53F * size * (1 - k), {2.2F, 1.24F - k, .13F}, true);
        if (i % 2)
            continue;
        const auto center = base + (v + Vec3{k * 1.31F, 1.6F + 6 * k, -k * .85F}) * size;
        const float r = (1.12F + 1.5F * k) * size;
        soft_disc(alpha, center, right * r, vertical * (r * 1.37F),
                  {.16F, .14F, .15F, .47F * (1 - k)});
        const auto spark = base + (v + Vec3{1.61F * k, 5.1F * k, -k}) * size;
        strut(scene, spark, spark + Vec3{.06F, .16F, 0} * size, .041F * size, .05F * size,
              {2.F, 1.2F, .18F}, true);
    }
    birch::draw_world_glow(scene, alpha, base + Vec3{0, 1, 0} * size, {1, .38F, .07F}, camera.eye,
                           {0, 3.4F * size, 1.41F}, .71F + .17F * std::sin(t * 13));
}

void station_gardens(DrawList &scene, float t) {
    // Each jet accelerates into the next pool, then splits into droplets
    // which rebound a short distance from the surface.
    auto spray = [&](Vec3 lip, float width, float fall, float reach) {
        for (int i = 0; i < 28; ++i) {
            const float k = std::fmod(t * (1.43F + (i % 4) * .098F) + i * .371F, 1.F);
            const float range = reach * (.92F + .025F * (i % 7));
            const auto a = lip + Vec3{width * (i / 28.F - .49F), .11F, 0};
            const auto p = a + Vec3{0, -fall * k * k, range * k};
            strut(scene, p, p + Vec3{0, -.15F * k, .066F}, .048F, .042F, {.55F, .96F, 1.13F}, true);
            const auto drop = a + Vec3{.25F * std::cos(i * 14.22F) * k, -fall + 3 * k * (1 - k),
                                       range + k * .95F};
            brick(scene, drop, {.069F, .077F, .069F}, {.78F, .94F, 1.02F}, true);
        }
    };
    spray({-1, 18.64F, -74.35F}, 6, 4.44F, 1.38F);
    spray({-1, 14.2F, -72.22F}, 7.5F, 2.7F, 1.48F);
    for (float s : {-1.F, 1.F})
        spray({-1 + s * 2.37F, 11.5F, -68.81F}, 4, 1.92F, 1.48F);
    for (Vec3 p : {Vec3{-23, 21, -66}, Vec3{34, 18, -51}, Vec3{-6, 16, 17.8F}})
        for (int i = 0; i < 28; ++i) {
            const float a = i * 11.71F + t * 1.4F;
            const float f = std::fmod(t * (.1F + .013F * (i % 4)) + i * .383F, 1.F);
            const auto at =
                p + Vec3{std::sin(i * 4.7F) * 2.7F + f * 3.6F + .37F * std::sin(a),
                         (9 - p.y) * f + .3F * std::cos(a), 2.1F * std::cos(i * 9.31F) - f * 3.42F};
            const auto d = Vec3{std::sin(a), std::cos(a), .51F} * .12F;
            strut(scene, at, at + d, .083F, .021F, {1, .42F, .57F});
        }
}

// Unreachable scenery beyond the hull follows the replicated round clock.
void station_exterior(DrawList &scene, DrawList &alpha, const Game &game,
                      const birch::CameraView &camera) {
    const float t = game.match().elapsed / 60.F;
    station_gardens(scene, t);
    station_fire(scene, alpha, camera, {-7.1F, -5.67F, -5.26F}, 1.12F, t);
    station_fire(scene, alpha, camera, {-43, 38.6F, 39}, 3.45F, t);
    station_fire(scene, alpha, camera, {54, 43.9F, 38}, 2.71F, t);
    const Color trainYellow{.94F, .61F, .105F}, enamel{.85F, .87F, .79F}, navy{.045F, .12F, .20F};
    // A severed carriage gently tumbles clear of the freight deck.
    const float pitch = .32F + t * .037F;
    const Vec3 axis{std::cos(pitch), std::sin(pitch), 0}, up{-axis.y, axis.x, 0};
    const Vec3 hub{54.F - .24F * t, 23.F + .12F * t, 129.F + .22F * t};
    const auto slab = [&](float x, float y, float z, float w, float h, float d, Color color,
                          bool lit = false) {
        const auto rotate = [&](Vec3 v) { return axis * v.x + up * v.y + Vec3{0, 0, v.z}; };
        const auto start = scene.vertices.size();
        brick(scene, {x, y, z}, {w, h, d}, color);
        for (auto i = start; i < scene.vertices.size(); ++i) {
            auto &v = scene.vertices[i];
            v.position = hub + rotate(v.position);
            v.normal = lit ? kEmissiveWorldNormal : rotate(v.normal);
        }
    };
    slab(0, 0, 0, 26, 5, 5.6F, trainYellow);
    slab(0, .48F, 0, 25.4F, 2.3F, 5.74F, navy);
    slab(0, 2.41F, 0, 25.5F, .43F, 5.7F, enamel);
    slab(0, -2.32F, 0, 26, .6F, 5.7F, iron);
    for (int i = -6; i <= 6; ++i) {
        slab(i * 2.F, .5F, 0, .15F, 2.3F, 5.81F, trainYellow);
        if (i % 3 == 1)
            slab(i * 2.F - .91F, .34F, 0, 1.47F, 1.9F, 5.76F, {.82F, .46F, .18F}, true);
    }
    for (float side : {-1.F, 1.F}) {
        slab(9 * side, -3, 0, 4, 1.2F, 4, iron);
        slab(13 * side, -1, -1.7F, .24F, .36F, .76F, {1, .15F, .03F}, true);
    }
    // An expanding debris fan silhouetted against Earth. All transforms are
    // computed from absolute time so late arrivals see the same fracture.
    for (int i = 0; i < 95; ++i) {
        const float phase = i * 83.117F, size = .18F + .19F * (i % 13);
        const Vec3 p{std::sin(phase) * (127 + .07F * t), 12 + std::cos(i * 7.7F) * (40 + .064F * t),
                     125.F + (i % 17) * 6 + .13F * t};
        const float a = phase + t * (.08F + .01F * (i % 5));
        const Vec3 edge = Vec3{std::cos(a), std::sin(a), .4F} * size;
        strut(scene, p - edge, p + edge, .38F * size, .74F * size,
              i % 5 == 0 ? trainYellow
              : i % 2    ? enamel
                         : iron);
    }
    // Warm, partly shattered glass in the vault. Gaps between the bare
    // ribs remain open for traversal and Titan drops.
    for (int i = -3; i < 3; ++i)
        for (float s : {-1.F, 1.F})
            for (int j = 0; j < 12; ++j) {
                if ((s > 0 && i >= -1 && i <= 1 && j > 2) || (i + 5 + j * 7) % 13 == 0)
                    continue;
                const auto arch = [&](int k) {
                    const float a = k * std::numbers::pi_v<float> / 24;
                    return Vec3{i * 18.F, 19.8F + 15.5F * std::sin(a), s * 20.8F * std::cos(a)};
                };
                const Vec3 a = arch(j), b = arch(j + 1), dx{18, 0, 0};
                const Color glass{1.F, .65F, .21F, (j == 3 || j == 4 || j == 9) ? .33F : .092F};
                for (auto v : {a, b, b + dx, a, b + dx, a + dx})
                    alpha.vertices.push_back({v, kEmissiveWorldNormal, glass});
            }
    // Short cascades from the broken traction cables. They never enter the deck.
    for (int emitter = 0; emitter < 3; ++emitter) {
        const float slide = .14F + emitter * .32F;
        const Vec3 p{-18 + 54 * slide,
                     28 + slide * 3 - (8 + emitter * 1.16F) * std::sin(slide * 3.141593F),
                     15 - 6 * slide + emitter * .48F};
        const float pulse = std::fmod(t + emitter * 1.71F, 4.3F);
        if (pulse > 1.7F)
            continue;
        for (int i = 0; i < 17; ++i) {
            const float age = pulse - i * .032F;
            if (age < 0 || age > 1.05F)
                continue;
            const Vec3 initial{std::cos(i * 24.3F) * 3, -.7F, std::sin(i * 19.3F) * 3};
            const Vec3 at = p + initial * age - Vec3{0, 9 * age * age, 0};
            strut(scene, at, at + (initial - Vec3{0, 18 * age, 0}) * .018F, .046F, .046F,
                  {1.9F, 1.27F - age, .26F}, true);
        }
    }
}
