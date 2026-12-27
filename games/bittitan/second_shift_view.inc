static void draw_second_shift(const SecondShift &flight, DrawList &d, DrawList &alpha,
                              birch::CameraView &camera) {
    const auto p = flight.hull();
    const float t = flight.seconds();
    constexpr Color red{1, .055F, .015F, 1}, blue{.08F, .64F, 1, 1};
    constexpr Color cream{.83F, .81F, .7F, 1}, amber{1, .43F, .06F, 1};
    const auto lamp = flight.ticks < SecondShift::hit ? blue : red;
    const auto flash = [&](Vec3 at, float radius, Color color) {
        const auto right = normalized(cross(camera.target - camera.eye, Vec3{0, 1, 0}));
        soft_disc(alpha, at, right * radius, {0, radius, 0}, color);
    };
    const auto [forward, right, up] = camera.axes();
    const auto ring = [&](Vec3 center, float r, float width, Color c) {
        Vec3 prev = center + right * r;
        for (int i = 1; i <= 64; ++i) {
            const float a = i * .09817477F;
            const auto next = center + (right * std::cos(a) + up * std::sin(a)) * r;
            strut(d, prev, next, width, width, c, true);
            prev = next;
        }
    };
    const float strike = flight.since(SecondShift::hit);
    const float warp = flight.since(SecondShift::warp);
    const auto sunlight = normalized(Vec3{1080, 139, 1750});
    camera.atmosphere.sun = {sunlight.x, sunlight.y, sunlight.z, 1};
    if (strike < 0) {
        // The disk sits behind the frigate. A narrow blue shock front
        // silhouettes the hull against the warm limb of the planet.
        const auto sun = camera.eye + sunlight * 2050;
        flash(sun, 540, {1, .36F, .08F, .58F});
        flash(sun, 244, {1, .78F, .36F, .95F});
        flash(sun, 160, {1, .94F, .65F, .95F});
        const auto portal = p + Vec3{299, 68, 532};
        if (warp > -.65F && warp < 1.4F) {
            const float power = std::exp(-std::abs(warp) * 3);
            const float r = std::max(1.F, 105 * SecondShift::ease((warp + .65F) / .7F) + warp * 94);
            ring(portal, r, .7F + power * 4, blue);
            ring(portal, r * .92F, .55F, visor);
            flash(portal, r * 1.5F, {.08F, .47F, 1, .89F});
            soft_disc(alpha, portal, right * (60 + 460 * power), up * (3 + 25 * power),
                      {.52F, .93F, 1, 1});
            for (int i = 0; i < 64; ++i) {
                const float a = i * 2.4F;
                const auto ray = right * std::sin(a) + up * std::cos(a);
                strut(d, portal + ray * r, portal + ray * (r + power * (10 + i % 13 * 7)), .66F,
                      .66F, blue, true);
            }
        }
        if (warp >= 0) {
            const auto e = flight.interceptor();
            // Paired armored rails, dorsal bridge, segmented radiator banks.
            const auto first = d.vertices.size();
            brick(d, {}, {148, 15, 25}, rubber);
            brick(d, {-13, 10, 0}, {89, 7, 19}, steel);
            brick(d, {15, 17, 0}, {26, 10, 13}, iron);
            brick(d, {15, 20, -7}, {23, 1, 1}, blue, true);
            for (float side : {-1.F, 1.F}) {
                for (int i = 0; i < 7; ++i) {
                    const float x = -68 + i * 20.F;
                    brick(d, {x, 3, side * 13}, {18, 12, 5}, i == 2 ? iron : cream);
                    brick(d, {x, -5, side * 13}, {17, 1, 6}, blue, true);
                    for (int j = 0; j < 4; ++j)
                        brick(d, {x - 6 + 4.F * j, 4, side * 15.6F}, {2, 3, .6F}, iron);
                }
                strut(d, {-22, 0, 0}, {47, -3, side * 39}, 12, 6, iron);
                brick(d, {46, -2, side * 38}, {60, 9, 10}, steel);
                brick(d, {77, -2, side * 38}, {3, 7, 8}, blue, true);
                brick(d, {-67, 0, side * 8}, {48, 8, 6}, steel);
                brick(d, {6, -10, side * 10}, {54, 5, 8}, iron);
            }
            for (int i = -3; i <= 3; ++i)
                brick(d, {-28, 3 + i * 1.45F, -16}, {10.F - .88F * i * i, 1.5F, .4F}, blue, true);
            strut(d, {-36, 1, -16.4F}, {-20, 5, -16.4F}, .7F, .7F, cream, true);
            transform(d, first, e, -.46F, {1, 1, 1});
            const auto muzzle = e + Vec3{0, -8, -22};
            const float fired = flight.since(SecondShift::launch);
            if (fired > -.8F)
                flash(muzzle, 49 * std::exp(-std::abs(fired) * 2.8F), amber);
            if (fired >= 0) {
                const auto nose = flight.missile();
                const auto axis = normalized(Vec3{.43F, .19F, 1});
                const auto tail = nose + axis * 22;
                strut(d, nose, tail, 5.4F, 5.4F, cream);
                strut(d, nose - axis * 4, nose, 3.6F, 3.6F, red, true);
                strut(d, nose + axis * 4, nose + axis * 7, 5.8F, 5.8F, iron);
                strut(d, tail - axis * 5, tail, 6, 6, steel);
                for (float side : {-1.F, 1.F}) {
                    strut(d, tail - axis * 7, tail + right * (side * 6), 1, 3, iron);
                    strut(d, tail - axis * 7, tail + up * (side * 6), 1, 3, iron);
                }
                strut(d, tail, tail + axis * 14, 3, 3, amber, true);
                flash(tail, 14, amber);
                for (int i = 0; i < 50; ++i) {
                    const float u = i * .02F;
                    const auto at =
                        tail + (muzzle - tail) * u + Vec3{0, 6 * std::sin(u * 3.14F), 0};
                    flash(at, 5 + 9 * u, {.92F, .67F, .46F, .45F * (1 - u)});
                }
            }
        }
    }
    if (!flight.exterior()) {
        brick(d, p + Vec3{0, -.2F, -1}, {14, .4F, 21}, iron);
        brick(d, p + Vec3{0, 10, -1}, {14, .6F, 21}, rubber);
        brick(d, p + Vec3{0, 1.5F, -11}, {14, 3, .5F}, iron);
        brick(d, p + Vec3{0, 9, -11}, {14, 2, .5F}, iron);
        for (float side : {-1.F, 1.F})
            brick(d, p + Vec3{side * 5, 5.5F, -11}, {4, 5, .5F}, iron);
        brick(d, p + Vec3{0, 6.5F, 8}, {14, 4, 1}, iron);
        brick(d, p + Vec3{0, .28F, 8}, {14, .56F, 1}, rubber);
        for (float s : {-1.F, 1.F}) {
            brick(d, p + Vec3{6.6F * s, 5, -1}, {.6F, 10, 21}, steel);
            strut(d, p + Vec3{s * 3.6F, 0, 8}, p + Vec3{s * 2.6F, 5, 8}, .55F, .6F, iron);
            strut(d, p + Vec3{s * 3.5F, 0, 7.65F}, p + Vec3{s * 2.5F, 5, 7.65F}, .07F, .08F, lamp,
                  true);
            for (int i = 0; i < 7; ++i) {
                const float z = 7.F - 2.8F * i;
                brick(d, p + Vec3{s * 5.8F, 5, z}, {1, 10, .4F}, iron);
                brick(d, p + Vec3{s * 5.25F, 4, z}, {.12F, 4, .24F}, lamp, true);
                brick(d, p + Vec3{s * 1.7F, .018F, z}, {.17F, .03F, 2.4F}, amber);
                brick(d, p + Vec3{s * 3.6F, .032F, z}, {2.8F, .06F, 2.68F}, steel);
                brick(d, p + Vec3{s * 3.6F, 9.6F, z}, {.4F, .1F, 2.2F}, lamp, true);
            }
            brick(d, p + Vec3{s * 3.8F, 4, -8}, {.4F, 8, 1}, amber);
            brick(d, p + Vec3{s * 3.8F, 4, -7.4F}, {.18F, 7, .12F}, blue, true);
        }
        if (flight.boarding() < .78F)
            mech(d, Chassis::medium, p + Vec3{0, 0, -7}, 3.141593F, {}, 0);
        else {
            // The canopy closes around the pilot as the restraint locks.
            const auto eye = camera.eye;
            for (float s : {-1.F, 1.F}) {
                strut(d, eye + Vec3{s * .78F, -.6F, -.75F}, eye + Vec3{s * .49F, .55F, -.75F}, .13F,
                      .14F, rubber);
                for (int i = 0; i < 5; ++i)
                    brick(d, eye + Vec3{s * (.14F + i * .064F), -.29F, -.62F}, {.046F, .018F, .02F},
                          blue, true);
            }
            brick(d, eye + Vec3{0, -.48F, -.72F}, {2, .34F, .18F}, iron);
            brick(d, eye + Vec3{0, .52F, -.72F}, {2, .24F, .18F}, rubber);
        }
        if (strike >= 0) {
            for (int i = 0; i < 34; ++i) {
                const float age = std::fmod(strike + i * .17F, 1.F);
                const auto a =
                    p + Vec3{4 * std::sin(i * 2.F), 9 - 10 * age, -5 + 8 * std::cos(i * 3.F)};
                strut(d, a, a + Vec3{.09F, .44F, 0}, .035F, .035F, amber, true);
            }
        }
        return;
    }
    const float age = std::max(0.F, flight.since(SecondShift::impact));
    const auto first = d.vertices.size();
    brick(d, p + Vec3{0, 4, 0}, {13, 9, 20}, iron);
    brick(d, p + Vec3{0, 4, -10}, {11, 6, 5}, cream);
    brick(d, p + Vec3{0, 5, -12.6F}, {10, 2, .35F}, rubber);
    for (float s : {-1.F, 1.F}) {
        for (int i = 0; i < 5; ++i)
            brick(d, p + Vec3{s * 6.5F, 4, 7.F - i * 3.6F}, {.8F, 7, 3.2F}, i == 2 ? amber : steel);
        strut(d, p + Vec3{0, 5, -4}, p + Vec3{s * 13, 5, 4}, 5, 1, iron);
        brick(d, p + Vec3{s * 12, 5, 4}, {4, 4, 13}, steel);
        brick(d, p + Vec3{s * 12, 5, -2.6F}, {3, 3, .5F}, rubber);
        brick(d, p + Vec3{s * 12, 5, 6}, {4.1F, 4.1F, 2}, amber);
    }
    pitch_parts(d, first, p, -.47F + .39F * std::min(1.F, age * 5));
    if (strike < 0)
        return;
    if (strike < 2 || flight.ticks >= SecondShift::impact) {
        const float a = strike < 2 ? strike : age;
        const auto center = p + (strike < 2 ? Vec3{10, 5, 7} : Vec3{0, 2, 0});
        const float scale = 1 - std::exp(-a * 6);
        const float radius = scale * 23;
        if (a < .9F)
            ring(center, 2 + 65 * a, .45F, amber);
        for (int i = 0; i < 90; ++i) {
            const float angle = i * 2.4F;
            const auto dir = normalized(right * std::cos(angle) + up * std::sin(angle) +
                                        forward * std::sin(i * 5.F));
            const auto at = center + dir * (radius * (.25F + .062F * (i % 11))) + Vec3{0, 8 * a, 0};
            const float heat = std::clamp(1.3F - a * .85F - .045F * (i % 9), 0.F, 1.F);
            flash(at, 5 + scale * (i % 8),
                  blend({.11F, .07F, .06F, .65F}, {1, .3F, .025F, .98F}, heat));
            const auto fragment = center + dir * (a * (16 + i % 32)) + Vec3{0, -6 * a * a, 0};
            strut(d, fragment, fragment - dir * (.5F + i % 6), .16F, .14F, i % 3 ? amber : iron,
                  i % 3 != 0);
        }
        flash(center, 82 * std::exp(-a * 1.9F), {1, .96F, .73F, 1});
        soft_disc(alpha, center - forward * 8, right * (74 * std::exp(-a)),
                  up * (9 * std::exp(-a)), {1, .82F, .43F, .88F});
    }
    if (flight.jumped >= 0) {
        const auto feet = flight.titan();
        mech(d, Chassis::medium, feet, 1.57F, {}, 0);
        if (flight.since(SecondShift::impact) < 1.2F) {
            for (float s : {-1.F, 1.F}) {
                const auto jet = feet + Vec3{-1.5F, 4.6F, s * 1.3F};
                const auto exhaust = jet + Vec3{2.2F, -6 + std::sin(42 * t), 0};
                strut(d, jet, exhaust, .38F, .38F, blue, true);
                flash(jet, 2.8F, blue);
            }
        }
    }
    for (int i = 0; i < 42; ++i) {
        const float u = std::fmod(t * 1.4F + .031F * i, 1.F);
        const auto smoke =
            p + Vec3{10 + 3 * std::sin(i * 5.F), 7 + u * 27, 5 + u * 8 + 3 * std::cos(i * 2.F)};
        flash(smoke, 4 + u * 7, u < .23F ? amber : Color{.11F, .09F, .08F, .64F * (1 - u)});
        if (age > 0) {
            const float r = age * (8 + i % 12);
            const auto a = p + Vec3{r * std::sin(i * 4.F), 1 + age * (8 + i % 9) - 8 * age * age,
                                    r * std::cos(i * 4.F)};
            brick(d, a, {.4F, .6F, .65F}, i % 3 ? steel : amber);
            flash(a, 4, {.63F, .45F, .3F, .44F});
        }
    }
    if (age > 0)
        flash(p + Vec3{9, 4, 4}, 30 * std::exp(-age * 3), {1, .68F, .32F, 1});
}
