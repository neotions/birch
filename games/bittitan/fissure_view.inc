// Drive transport and weather from the replicated match clock.
void draw_fissure_world(DrawList &scene, DrawList &alpha, const Game &game,
                        const birch::CameraView &camera) {
    using namespace fissure;
    const int elapsed = game.match().elapsed;
    const float sec = float(elapsed) / 60.F;
    const float storm = storm_intensity(elapsed);

    constexpr Color orange{.93F, .42F, .08F}, rust{.74F, .32F, .11F}, deckSteel{.22F, .26F, .31F},
        dark{.12F, .15F, .19F}, ivory{.88F, .89F, .87F}, ready{.22F, .94F, .84F},
        amber{1.F, .67F, .22F}, red{.96F, .21F, .12F}, mist{.84F, .91F, .96F, .22F};

    // 1. Four outer rail incline cars (wide 14.6 x 14.6 m platform carrying pilots & heavy Titans).
    for (int idx = 0; idx < 4; ++idx) {
        const Incline inc(elapsed, idx);
        const Vec3 pos = inc.position();
        const bool parked = inc.at_mid() || inc.at_dest();
        const Color status = parked ? ready : amber;

        // Heavy steel chassis deck raised cleanly above station pavement so parked cars read
        // clearly.
        brick(scene, pos + Vec3{0.F, -.44F, 0.F}, {14.6F, 1.08F, 14.6F}, deckSteel);
        for (float sz : {-1.F, 1.F}) {
            brick(scene, pos + Vec3{0.F, .18F, sz * 7.15F}, {14.6F, .18F, .46F}, orange);
            // Status light bar along the car flank.
            brick(scene, pos + Vec3{0.F, .29F, sz * 7.15F}, {6.8F, .10F, .50F}, status, true);
            // Bogie wheels riding the outer steel incline rails.
            for (float ox : {-4.8F, 4.8F})
                brick(scene, pos + Vec3{ox, -1.25F, sz * 7.8F}, {2.4F, .75F, 1.2F}, dark);
        }
        for (float sx : {-1.F, 1.F})
            for (float sz : {-1.F, 1.F})
                brick(scene, pos + Vec3{sx * 7.05F, .65F, sz * 7.05F}, {.44F, 1.1F, .44F}, orange);
        // Active haulage cable pulling the car along the incline.
        const Vec3 anchor = inc.upper() ? inc.dest_pos() : inc.mid_pos();
        if (lengthSquared(pos - anchor) > .01F)
            strut(scene, pos + Vec3{0.F, -1.1F, 0.F}, anchor + Vec3{0.F, -1.1F, 0.F}, .24F, .24F,
                  dark);
    }

    for (int idx = 0; idx < 2; ++idx) {
        const Cage cage(elapsed, idx);
        const float s = cage.side();
        const Vec3 pos = cage.position();
        const Color status = cage.dwelling() ? ready : amber;

        // Open steel cage platform (10.4 x 10.4 m) raised cleanly above waiting pads with glowing
        // curbs.
        brick(scene, pos + Vec3{0.F, -.38F, 0.F}, {10.4F, .96F, 10.4F}, deckSteel);
        for (float f : {-1.F, 1.F}) {
            brick(scene, pos + Vec3{f * 5.F, .18F, 0.F}, {.38F, .18F, 10.4F}, orange);
            brick(scene, pos + Vec3{0.F, .18F, f * 5.F}, {10.4F, .18F, .38F}, status, true);
        }
        // Open hoist. Keep the solid frame on the static tower and leave
        // the rider's view unobstructed when the platform crosses a landing.
        for (float f : {-1.F, 1.F}) {
            Vec3 attachment = pos + Vec3{s * 4.95F, .1F, f * 4.95F};
            strut(scene, attachment, {s * (Cage::towerX + 5.6F), crownY + 12.F, attachment.z}, .18F,
                  .18F, dark);
        }

        const float cwY = std::clamp(crownY + 4.F - pos.y, 8.F, crownY - 2.F);
        const Vec3 cwPos{s * (Cage::towerX + 8.4F), cwY, Cage::towerZ};
        brick(scene, cwPos, {2.8F, 9.5F, 4.8F}, orange);
        brick(scene, cwPos + Vec3{0.F, 0.F, 0.F}, {3.0F, 1.4F, 5.0F}, rust);
        brick(scene, cwPos + Vec3{0.F, 4.9F, 0.F}, {1.6F, .55F, 1.6F}, amber, true);
        strut(scene, cwPos + Vec3{0.F, 4.8F, 0.F}, {cwPos.x, crownY + 12.F, cwPos.z}, .24F, .24F,
              dark);
    }

    const auto [forward, right, upAxis] = camera.axes();
    for (float side : {-1.F, 1.F}) {
        for (int i = 0; i < 32; ++i) {
            const float u = std::fmod(sec * .22F + i / 32.F, 1.F);
            const float drift = std::sin(i * 1.58F + sec * 1.7F);
            const float w = 1.3F + u * 3.9F;
            const Vec3 p{side * 62.F + drift * (w + 1), 186.F * (1 - u * u), -50.F + 4 * u};
            soft_disc(alpha, p, right * w, upAxis * (w * 2.2F), {.76F, .91F, .96F, .2F});
        }
        for (int i = 0; i < 10; ++i) {
            float t = std::fmod(sec * .27F + i * .1F, 1.F);
            Vec3 p{side * 62 + std::sin(i * 1.8F) * 7.F, 2 + t * 13, -45 + 5 * t};
            soft_disc(alpha, p, right * (10 + t * 7), upAxis * (6 + t * 9),
                      {.86F, .94F, .98F, .21F * (1 - t)});
        }
    }
    // Thin drifting austral cloud ribbons hugging the chasm flanks below C (y = 78..94 m)
    // and high against the Andean headwall (y = 248 m), thickening into storm banks during squalls.
    for (int i = 0; i < 14; ++i) {
        const float speed = std::lerp(2.4F, 14.5F, storm);
        const float drift = std::fmod(sec * speed + float(i) * 47.F, 480.F) - 240.F;
        const bool high = i >= 8;
        const float cy = high ? (245.F + float(i % 3) * 14.F) : (84.F + float(i % 4) * 5.F);
        const float cz = high ? (-165.F - float(i % 3) * 18.F) : (-68.F + float(i % 3) * 14.F);
        const float rx = (high ? 48.F : 28.F) * (1.F + .45F * storm);
        const float ry = (high ? 14.F : 9.F) * (1.F + .35F * storm);
        const Color cloudCol = {mist.r, mist.g, mist.b, std::lerp(.22F, .38F, storm)};
        soft_disc(alpha, {drift, cy, cz}, right * rx, upAxis * ry, cloudCol);
    }

    // 4. Periodic Petrel distress beacon event (every 36 seconds, 8-second luminous sweep).
    // Purely atmospheric: sweeps twin warm rescue lights up the cliff face past C and
    // pulses the Crown parabolic dish feed horn in reply. Zero gameplay impact.
    const float cycle = std::fmod(sec, 36.F);
    if (cycle < 8.F) {
        const float t = cycle / 8.F;
        const float sweepY = std::lerp(shipY + 20.F, crownY + 18.F, t);
        const float intensity = std::sin(t * std::numbers::pi_v<float>) * (1.F + .35F * storm);
        for (float sx : {-14.F, 14.F}) {
            const Vec3 emitter{sx, shipY + 18.F, shipZ + 3.F};
            const Vec3 spot{sx * 1.4F, sweepY, -72.F};
            strut(alpha, emitter, spot, .42F, .42F, {1.F, .72F, .24F, .18F * intensity}, true);
            soft_disc(alpha, spot, right * 10.F, upAxis * 10.F,
                      {1.F, .78F, .34F, .34F * intensity});
        }
        // Summit tracking dish feed horn pulses warm ivory/red in answer.
        if (cycle > 2.2F) {
            const float pulse =
                std::sin(std::clamp((cycle - 2.2F) / 5.8F, 0.F, 1.F) * std::numbers::pi_v<float>);
            soft_disc(alpha, {12.F, crownY + 46.F, -104.F}, right * (8.F * pulse),
                      upAxis * (8.F * pulse), {ivory.r, ivory.g, ivory.b, .48F * pulse});
            soft_disc(alpha, {12.F, crownY + 46.F, -104.F}, right * (3.5F * pulse),
                      upAxis * (3.5F * pulse), {red.r, red.g, red.b, .62F * pulse});
        }
    }

    // 5. Rolling Patagonian mountain snowstorm: wind-driven 3D snowfall, diagonal blizzard
    //    streaks, summit spindrift plumes and wide alpine squall curtains rushing down the fjord.
    if (storm > .01F) {
        const int squalls = 20;
        for (int i = 0; i < squalls; ++i) {
            const float phase =
                std::fmod(sec * (.12F + .02F * float(i % 4)) + float(i) / float(squalls), 1.F);
            const float sx =
                std::lerp(-240.F, 240.F, std::fmod(phase * 1.35F + float(i) * .17F, 1.F));
            const bool brow = i < 10;
            const float sy = brow ? (crownY + 4.F - phase * 42.F + float(i % 3) * 7.F)
                                  : (158.F - phase * 138.F + float(i % 4) * 14.F);
            const float sz = brow ? (-92.F + phase * 115.F) : (-54.F + phase * 175.F);
            const float fade = std::sin(phase * std::numbers::pi_v<float>);
            const float rx = (brow ? 38.F : 46.F) * (.75F + .45F * storm);
            const float ry = (brow ? 13.F : 20.F) * (.75F + .35F * storm);
            const Color squallCol{.86F, .91F, .96F, .13F * storm * fade};
            soft_disc(alpha, {sx, sy, sz}, right * rx, upAxis * ry, squallCol);
        }

        const Vec3 eye = camera.eye;
        const float elevBoost = std::clamp((eye.y - 10.F) / 210.F, .45F, 1.F);
        const Vec3 wind{15.5F * (.75F + .35F * elevBoost), -8.8F - 2.6F * elevBoost, 6.8F};
        const Vec3 streakDir = normalized(wind);
        const Vec3 streakSide = normalized(cross(streakDir, forward));
        const int count = std::clamp(int(520.F * storm * (.76F + .34F * elevBoost)), 32, 520);
        constexpr float spanXZ = 36.F, spanY = 22.F;
        for (int i = 0; i < count; ++i) {
            const unsigned h = unsigned(i) * 2654435761u + 1013904223u;
            const float jx = float(h & 1023u) / 1023.F;
            const float jy = float((h >> 10) & 1023u) / 1023.F;
            const float jz = float((h >> 20) & 1023u) / 1023.F;
            const float speedVar = .82F + .38F * float((h >> 3) & 15u) / 15.F;
            // Smooth world-anchored modulo box centered on camera.eye (zero popping on motion).
            const float gustX = std::sin(sec * 1.9F + jy * 6.28F) * 1.8F;
            const float gustZ = std::cos(sec * 1.5F + jx * 6.28F) * 1.4F;
            const float wx = jx * spanXZ + (wind.x * speedVar * sec) + gustX;
            const float wy = jy * spanY + (wind.y * speedVar * sec);
            const float wz = jz * spanXZ + (wind.z * speedVar * sec) + gustZ;
            auto wrap = [](float v, float center, float span) {
                const float rel = std::fmod(v - (center - span * .5F), span);
                return center - span * .5F + (rel < 0.F ? rel + span : rel);
            };
            const Vec3 pos{wrap(wx, eye.x, spanXZ), wrap(wy, eye.y + 1.5F, spanY),
                           wrap(wz, eye.z, spanXZ)};
            if (pos.y < seaY + .2F || sheltered(pos))
                continue;
            const Vec3 toFlake = pos - eye;
            const float fwd = dot(toFlake, forward);
            if (fwd < 1.2F || fwd > 32.F)
                continue;
            const float dist = length(toFlake);
            const float nearFade = std::clamp((dist - 1.2F) / 2.2F, 0.F, 1.F);
            const float farFade = std::clamp(1.F - (dist - 18.F) / 14.F, 0.F, 1.F);
            const float a = (.48F + .34F * (i % 3 == 0 ? 1.F : .5F)) * storm * nearFade * farFade;
            if (a <= .02F)
                continue;
            const float len = (.24F + .22F * speedVar) * (.65F + .55F * storm);
            const float thick = .045F + .035F * float(i & 3) / 3.F;
            const Color flake{.93F, .97F, 1.F, a};
            // Wind-sheared diagonal snowflake streak oriented along the Patagonian mountain gale.
            soft_disc(alpha, pos, streakDir * len, streakSide * thick, flake);
        }
    }
}
