// Moving surfaces and barriers are sized by the same parts that own collision.
void draw_hoists(DrawList &scene, int tick) {
    constexpr Color safety{1, .53F, .09F}, hoistSteel{.11F, .17F, .20F}, pale{.77F, .82F, .78F},
        ready{.23F, .97F, 1}, stop{1, .24F, .055F};
    for (int i = 0; i < 2; ++i) {
        const olympus::Car car(tick, i);
        const auto c = car.deck;
        for (const auto &part : car.hulls())
            brick(scene, part.center, part.size, part.center.y < c.y ? hoistSteel : safety);
        // Herringbone tread, guard caps and the paired suspension ropes.
        for (float s : {-1.F, 1.F}) {
            for (float z = -6; z < 7; z += 1.5F) {
                brick(scene, c + Vec3{s * 3.55F, .01F, z}, {6.65F, .02F, 1.38F},
                      {.33F, .41F, .44F});
                strut(scene, c + Vec3{0, .04F, z - .4F}, c + Vec3{s * 1.65F, .04F, z + .35F}, .11F,
                      .045F, pale);
            }
            brick(scene, c + Vec3{s * 7.25F, 1.6F, 0}, {.55F, .12F, 16}, hoistSteel);
            brick(scene, c + Vec3{s * 6.9F, 1.15F, 0}, {.25F, .12F, 15}, ready, true);
            for (float z : {-7.F, 6.5F}) {
                brick(scene, c + Vec3{s * 7.22F, 4, z}, {.49F, 8, .65F}, hoistSteel);
                brick(scene, c + Vec3{s * 7.22F, 8, z}, {.52F, .46F, .68F}, safety, true);
                const float length = 1070.F - c.y;
                brick(scene, c + Vec3{s * 7.22F, length * .5F, z}, {.13F, length, .13F},
                      hoistSteel);
                for (float band = 12; band < length; band += 24)
                    brick(scene, c + Vec3{s * 7.22F, band, z}, {.21F, 1.44F, .21F}, safety);
            }
        }
        brick(scene, c + Vec3{0, 1.59F, -7.75F}, {14, .14F, .52F}, hoistSteel);
        brick(scene, c + Vec3{0, 1.27F, -7.46F}, {12, .15F, .1F}, ready, true);
        for (int floor = 0; floor < olympus::floors; ++floor) {
            const float y = olympus::levels[floor];
            const auto gate = car.gate(y);
            const bool open = car.docked(y);
            // The segmented header empties during boarding. Once the car
            // leaves, a single amber light follows it up or down the shaft.
            for (int lamp = 0; lamp < 8; ++lamp) {
                const bool lit =
                    open ? (car.time >= olympus::leg - olympus::transfer ||
                            8 * car.time < olympus::dwell * (8 - lamp))
                         : int(std::round(7.F * (c.y - olympus::levels[0]) /
                                          (olympus::levels[2] - olympus::levels[0]))) == lamp;
                brick(scene, {c.x + lamp - 3.5F, y + 9.04F, -109.48F}, {.81F, .32F, .09F},
                      lit ? (open ? ready : safety) : hoistSteel, lit);
            }
            if (!open) {
                brick(scene, gate.center, gate.size, hoistSteel);
                for (float x = -7; x <= 7; x += 2)
                    strut(scene, gate.center + Vec3{x - .38F, -.66F, .29F},
                          gate.center + Vec3{x + .38F, .66F, .29F}, .59F, .09F, safety);
                brick(scene, gate.center + Vec3{0, .83F, 0}, {15.8F, .16F, .6F}, stop, true);
            }
            for (float dx : {-6.3F, 6.3F})
                brick(scene, {c.x + dx, y + .09F, -111.5F}, {.26F, .12F, 8.5F}, open ? ready : stop,
                      true);
        }
    }
}

// Cold gas rolls away from the service couplings in the same crosswind
// as the airborne dust. Each source is local to its part of the mountain.
void draw_purges(DrawList &alpha, Vec3 eye, Vec3 forward, Vec3 right, Vec3 up, float seconds,
                 float gale) {
    struct Vent {
        Vec3 at;
        float scale, phase;
    };
    constexpr std::array vents{
        Vent{{106, 1204, 377}, 1.65F, 0}, Vent{{68, 1165, 193}, .73F, 1.2F},
        Vent{{68, 1165, 222}, .68F, 5.F}, Vent{{77, 1090, -64}, 1.13F, 2.2F},
        Vent{{97, 1055, -63}, .67F, .6F}, Vent{{128, 810, -63.4F}, .34F, 3.1F}};
    for (const auto &vent : vents) {
        if (lengthSquared(vent.at - eye) > 225.F * 225.F || dot(vent.at - eye, forward) < -25)
            continue;
        for (int i = 0; i < 32; ++i) {
            const float age = std::fmod(seconds + vent.phase + .125F * i, 4.F);
            const float pulse = .5F + .5F * std::sin((seconds - age + vent.phase) * .92F);
            const float fade = std::min(1.F, age * 5.F) * (1.F - age * .25F);
            const float drift = age * age * (.89F + 1.5F * gale);
            const Vec3 path = {-drift + .52F * age * std::cos(i * 5.F),
                               5.1F * age / (1.F + .29F * age) + .44F * age * std::sin(i * 5.7F),
                               .6F * drift + .48F * age * std::sin(i * 3.3F)};
            const Vec3 pos = vent.at + path * vent.scale;
            if (dot(pos - eye, forward) < .7F)
                continue;
            const float r = vent.scale * (.38F + 1.54F * age);
            soft_disc(alpha, pos, right * (r * 1.42F), up * r,
                      {.64F, .86F, 1.F, fade * (.06F + .29F * pulse)});
        }
    }
}

// A repeating field in world space keeps individual grains moving past a
// stationary pilot. Fade each face before wrapping, even when looking up.
void draw_olympus(birch::CameraView &camera, DrawList &alpha, int tick, bool clear = false) {
    const auto storm = clear ? olympus::Storm{tick / 60.F, 395.F, .02F, 0, 0}
                             : olympus::weather(tick, camera.eye);
    const float t = storm.seconds, veil = storm.immersion;
    camera.far_distance = 14000.F;
    camera.haze_scale = .026F;
    camera.graphics.shadows = .86F;
    auto &sky = camera.atmosphere;
    const auto sun = birch::normalized(Vec3{.57F, .135F, -.81F});
    const float beam = 1.F - .97F * veil;
    sky.sun = {sun.x, sun.y, sun.z, 1};
    sky.horizon = {1.F, .34F, .135F, beam};
    sky.zenith = {.00075F, .00042F, .00225F, 0};
    sky.key = {2.85F * beam, 1.43F * beam, .74F * beam, beam};
    sky.ambient = {.33F + .08F * veil, .29F - .15F * veil, .51F - .34F * veil, 1};
    camera.altitudeSky = {.132F,
                          .093F,
                          .84F,
                          .00029F,
                          storm.height,
                          335.F,
                          storm.slope,
                          364.F,
                          {-13.F * t, 3.F * t, 19.F * t},
                          veil,
                          {.28F, .094F, .112F},
                          {1.F, .64F, .35F}};
    if (clear)
        return;
    const auto [forward, right, up] = camera.axes();
    draw_purges(alpha, camera.eye, forward, right, up, t, storm.gale);
    unsigned seed = 83732;
    const auto random = [&] {
        seed = seed * 1664525U + 1013904223U;
        return float(seed >> 8) / 16777216.F;
    };
    const auto wrap = [](float d, float radius) { return std::remainder(d, 2.F * radius); };
    const Vec3 wind{-.82F, .16F, .55F};
    for (int i = 0; i < 4200; ++i) {
        const float q = random(), grain = random(), size = random();
        const float speed = 5.F + 15.F * q;
        const float travel = speed * t + 1.2F * std::sin(t * 1.6F + q * 7.F);
        const Vec3 local{
            wrap(random() * 38.F + wind.x * travel - camera.eye.x, 19.F),
            wrap(random() * 20.F + wind.y * travel + std::sin(t * 2.F + i) - camera.eye.y, 10.F),
            wrap(random() * 38.F + wind.z * travel - camera.eye.z, 19.F)};
        if (grain > storm.gale || dot(local, forward) < .45F)
            continue;
        const float fade =
            std::min({1.F, (19.F - std::abs(local.x)) * .35F, (19.F - std::abs(local.z)) * .35F,
                      (10.F - std::abs(local.y)) * .5F, (storm.gale - grain) * 10.F});
        const Vec3 p = camera.eye + local;
        if (i % 21 == 0) {
            soft_disc(alpha, p, right * (1.F + size * 2.F), up * (.14F + .48F * q),
                      {1.F, .55F, .29F, .15F * fade});
            continue;
        }
        const Vec3 axis = wind * (.028F + q * .15F) + up * (.021F * std::sin(i + t * 4.F));
        const Vec3 width = up * (.005F + size * .023F);
        const Color color =
            size > .7F ? Color{1.F, .76F, .47F, .64F * fade} : Color{.26F, .11F, .09F, .66F * fade};
        alpha.vertices.push_back({p - axis, kEmissiveWorldNormal, color});
        alpha.vertices.push_back({p + width, kEmissiveWorldNormal, color});
        alpha.vertices.push_back({p + axis, kEmissiveWorldNormal, color});
    }

    // Shear at the lip sends short trains of grit up out of the gorge.
    // Launch each train from a fixed point so it stays behind when walking.
    if (lengthSquared(camera.eye - Arena::olympus_spawn()) > 65.F * 65.F)
        return;
    const birch::ParticleBurst spray{.count = 54,
                                     .lifetime = 2.7F,
                                     .minimumVelocity = {-6, 3.7F, .8F},
                                     .maximumVelocity = {-2, 6, 3.2F},
                                     .acceleration = {-1.3F, -3.7F, .5F},
                                     .size = {.028F, .006F},
                                     .tint = {{1, .68F, .42F}, {.55F, .22F, .11F}}};
    std::array<birch::ParticleSample, 54> grains;
    for (int event = tick / 26; event >= 0 && event > tick / 26 - 7; --event) {
        const float age = (tick - 26 * event) / 60.F;
        const Vec3 at = Arena::olympus_spawn() + Vec3{4.F + 3.F * std::sin(event * 3.8F), -2, -4};
        const auto burst = birch::sample_burst(spray, at, 1757U * event, age, grains);
        const float gain =
            std::sin(age * std::numbers::pi_v<float> / spray.lifetime) * (.24F + .76F * storm.gale);
        for (size_t j = 0; j < burst.written; ++j) {
            const auto &g = grains[j];
            if (dot(g.position - camera.eye, forward) < .35F)
                continue;
            const float size = j % 8 == 0 ? .19F + .46F * age : g.size;
            const float opacity = gain * (j % 8 == 0 ? .12F : .91F);
            soft_disc(alpha, g.position, right * size, up * (.59F * size),
                      {g.tint.x, g.tint.y, g.tint.z, opacity});
        }
    }
}
