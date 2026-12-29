// The condenser heads visible above the trees sit directly on the four cold columns.
// The main intersection is below them, with a second crossing on the service bridge.
constexpr Color obsidian{.075F, .095F, .125F}, bunkerConcrete{.36F, .38F, .37F},
    wetConcrete{.24F, .265F, .27F}, copperBus{.76F, .43F, .20F}, cryoCyan{.16F, .88F, .96F},
    telemetryAmber{1.F, .64F, .16F}, mraCrimson{.90F, .24F, .16F}, warmWork{1.F, .86F, .66F};

namespace cluster {
constexpr float gallery = uplink::bridgeY, soffit = gallery - .25F, ceiling = 7.98F, roof = 8.4F;
constexpr Color casework{.68F, .75F, .73F}, ceramic{.48F, .59F, .58F}, oxide{.58F, .225F, .09F},
    shade{.038F, .055F, .072F}, phosphor{.33F, 1.F, .77F}, blueSteel{.17F, .34F, .42F};

// Keep markings on the static mesh. Only a few of the inlaid status bars need
// a lamp, and only the working lights participate in local illumination.
void inlay(const Facade &f, float x, float y, float w, float h, Color c, float depth) {
    f.pane(x, y, w, h, depth, tint(c, .68F), c);
    f.b.glow(f.at(x, y + h * .5F, depth + .008F), f.normal, w, h, c);
}

void antistatic_floor(Block &b) {
    if (!b.draw)
        return;
    b.plane(0.F, .006F, 0.F, 31.5F, 23.5F, shade);
    for (int i = -10; i < 10; ++i)
        for (int j = -8; j < 8; ++j) {
            const float x = (float(i) + .5F) * 1.56F, z = (float(j) + .5F) * 1.46F;
            const auto seed = hash(unsigned((i + 10) * 197 + j + 8));
            const bool aisle = j == 4 || j == -5 || std::abs(x) < 1.F;
            const bool edge = std::abs(z) > 8.F || std::abs(x) > 14.F;
            const float gain = (edge ? .70F : .88F) + float(seed % 8) * .022F;
            b.plane(x, .012F, z, 1.532F, 1.432F, tint(aisle ? ceramic : iron, gain));
            if (aisle || seed % 4 == 0)
                b.plane(x + .56F, .018F, z + .58F, .19F, .045F, obsidian);
        }

    for (float sign : sides) {
        const float z = sign * 6.57F;
        // Return-air registers along the rack faces. A double stripe distinguishes
        // the outdoor loading side from the single stripe on the cold intake side.
        b.plane(0.F, .022F, sign * 5.27F, 31.F, .60F, shade);
        for (int i = -70; i <= 70; ++i)
            b.plane(float(i) * .218F, .026F, sign * 5.27F, .13F, .54F, iron);
        for (float side : sides) {
            const auto paint = sign > 0.F ? telemetryAmber : cryoCyan;
            b.plane(0.F, .024F, z + side * .83F, 31.F, .068F, paint);
            if (sign > 0.F)
                b.plane(0.F, .024F, z + side * .97F, 31.F, .036F, paint);
            for (int i = 0; i < 6; ++i) {
                const float x = side * (14.95F - .33F * float(i));
                b.plane(x, .022F, z, .125F, 1.05F, obsidian);
            }
        }
    }
}

void cold_column(Block &b, Vec3 axis, float radius, bool fullHeight) {
    const float height = fullHeight ? ceiling : soffit;
    constexpr int ribs = 12;
    b.hull_drum(axis, radius, height, ribs);
    if (!b.draw)
        return;
    b.drum(axis, radius * .80F, height, obsidian, false, ribs);
    // Each vacuum stage narrows into a bundle of optical fibres. Vary the pitch
    // on the return lines so the concentric collars read from across the room.
    const int stages = fullHeight ? 2 : 1;
    for (int stage = 0; stage < stages; ++stage) {
        const Vec3 base = axis + up * (gallery * float(stage));
        b.drum(base, radius, .38F, iron);
        b.drum(base + up * .38F, radius * .94F, .14F, copperBus);
        b.drum(base + up * .52F, radius * .88F, .34F, ceramic);
        b.drum(base + up * 2.82F, radius * .93F, .16F, copperBus);
        b.drum(base + up * 2.98F, radius, .16F, casework);
        b.drum(base + up * 3.14F, radius * .96F, .46F, iron);
        for (int i = 0; i < ribs; ++i) {
            const float angle = (float(i) + .5F) * (2.F * std::numbers::pi_v<float> / ribs);
            const Vec3 n{std::cos(angle), 0.F, std::sin(angle)};
            const Facade f{b, base + n * (radius * .78F), n, radius * .407F};
            const float w = f.width;
            f.pane(0.F, .88F, w * .86F, 1.92F, .009F, blueSteel, shade);
            const bool service = i % 3 == 0;
            if (service) {
                for (float sign : sides) {
                    const float x = sign * w * .21F;
                    b.bar(f.at(x, .72F, .12F), f.at(x, 2.92F, .12F), .095F, copperBus);
                    b.bar(f.at(x, 1.62F, .12F), f.at(x, 1.84F, .12F), .126F, casework);
                }
            } else {
                // A soft pedestal under each fibre flute, then the emitting spine.
                const auto light = fullHeight ? cryoCyan : phosphor;
                const float peak = 2.42F + float((i * 7 + stage) % 5) * .068F;
                f.pane(0.F, .92F, w * .67F, peak - .92F, .025F, tint(light, .33F), light);
                inlay(f, 0.F, 1.02F, w * .27F, peak - 1.02F, light, .04F);
                for (int k = 0; k < 4; ++k)
                    f.pane(0.F, 1.16F + float(k) * .15F, w * .85F, .037F, .06F, iron, shade);
            }
            b.bar(f.at(w * .51F, .78F, .055F), f.at(w * .51F, 2.86F, .155F), .066F, ceramic);
            f.pane(0.F, 3.25F, w * .81F, .16F, radius * .16F, shade, obsidian);
        }
    }
    if (fullHeight) {
        b.drum(axis + up * soffit, radius * .87F, gallery - soffit, oxide);
        b.drum(axis + up * (gallery + soffit), radius * .9F, ceiling - gallery - soffit, copperBus);
    }
}

// Cabinet cooling manifolds face the service passage, away from the blade drawers.
// Both ends of each rack are usable jump-up points onto the window bridge.
void blade_stack(Block &b, float x, float z, unsigned seed) {
    constexpr float width = 5.6F, height = 2.65F, depth = 1.62F;
    b.box(x, 0.F, z, width, height, depth, obsidian, true);
    if (!b.draw)
        return;
    b.box(x, .08F, z, width + .08F, .15F, depth + .08F, iron);
    b.box(x, height - .17F, z, width + .055F, .165F, depth + .055F, ceramic);
    for (float s : sides) {
        const Facade f{b, {x, 0.F, z + s * depth * .5F}, north * s, width};
        for (unsigned i = 0; i < 6; ++i) {
            const float u = .91F * (float(i) - 2.5F);
            const unsigned serial = hash(seed + i * 257U);
            const auto light = serial % 6 == 0 ? telemetryAmber : cryoCyan;
            f.relief(u - .42F, .24F, .06F, 2.24F, .09F, iron);
            f.pane(u, .26F, .77F, 2.19F, .012F, shade, obsidian);
            inlay(f, u - .18F, 2.29F, .30F, .048F, light, .044F);
            if (s * z > 0.F) {
                for (unsigned j = 0; j < 10; ++j) {
                    const float h = .34F + float(j) * .19F;
                    const unsigned state = hash(serial + j);
                    f.pane(u, h, .72F, .135F, .024F, coal, state % 5 ? iron : blueSteel);
                    f.pane(u + .23F, h + .04F, .115F, .065F, .032F, obsidian, shade);
                    if (state % 7)
                        f.pane(u - .23F, h + .04F, .055F * float(state % 4 + 1), .048F, .034F,
                               light, foam);
                }
            } else {
                for (float side : sides) {
                    const float u0 = u + side * .25F;
                    f.relief(u0, .28F, .065F, 1.94F, .09F, side > 0.F ? copperBus : ceramic);
                    for (int j = 0; j < 5; ++j)
                        f.pane(u + side * .12F, .41F + float(j) * .36F, .20F, .10F, .072F, iron,
                               blueSteel);
                }
            }
        }
        const Facade end{b, {x + s * width * .5F, 0.F, z}, east * s, depth};
        end.pane(0.F, .29F, 1.45F, 2.12F, .02F, iron, ceramic);
        for (int k = 0; k < 7; ++k)
            end.pane(0.F, .43F + float(k) * .12F, 1.19F, .064F, .033F, shade, iron);
        inlay(end, 0.F, 2.12F, .94F, .067F, cryoCyan, .048F);
        for (int k = -4; k <= 4; ++k)
            b.plane(x + float(k) * .56F, height + .01F, z + s * .51F, .45F, .37F, iron);
    }
}

void portal(const Facade &f, float x, float y, float width, float height, Color signal) {
    const float side = width * .5F;
    for (float s : sides) {
        const float post = x + s * (side + .16F);
        f.relief(post, y, .32F, height, .12F, shade);
        f.relief(post, y + .84F, .23F, height - .84F, .165F, ceramic);
        f.pane(post, y + .20F, .22F, .53F, .145F, oxide, signal);
        inlay(f, post, y + height - 1.06F, .108F, .91F, signal, .182F);
    }
    f.relief(x, y + height, width + .64F, .32F, .15F, coal);
    inlay(f, x, y + height + .07F, width * .64F, .095F, signal, .165F);
}

// The upper bridge exits share one sill elevation with the external crossings.
// Offset the ground-level airlocks so the galleries overlook both firing lanes.
void end_wall(Block &b, float side) {
    const Vec3 outward = east * side;
    constexpr float span = 24.64F;
    const Facade outside{b, outward * 16.32F, outward, span};
    const Facade inside{b, outward * 15.68F, -outward, span};
    const Color marker = side < 0.F ? cryoCyan : telemetryAmber;
    outside.solid(0.F, 0.F, 9.4F, gallery, -.32F, .64F, bunkerConcrete, true);
    outside.solid(0.F, 6.85F, 4.8F, ceiling - 6.85F, -.32F, .64F, iron, true);
    for (float s : sides) {
        outside.solid(s * 10.31F, 0.F, 4.02F, ceiling, -.32F, .64F, bunkerConcrete, true);
        outside.solid(s * 3.55F, gallery, 2.3F, ceiling - gallery, -.32F, .64F, iron, true);
        outside.solid(s * 6.5F, 3.4F, 3.6F, ceiling - 3.4F, -.32F, .64F, iron, true);
        outside.solid(s * 6.5F, 3.55F, 4.4F, .25F, .44F, .88F, obsidian, true);
    }
    if (!b.draw)
        return;
    portal(outside, 0.F, gallery, 4.8F, 3.F, warmWork);
    portal(inside, 0.F, gallery, 4.8F, 3.F, marker);
    for (const auto &wall : {outside, inside}) {
        for (float s : sides) {
            portal(wall, s * 6.5F, 0.F, 3.6F, 3.4F, marker);
            wall.relief(s * 2.1F, .16F, 4.12F, 3.14F, .048F, coal);
            for (int k = 0; k < 4; ++k) {
                const float x = s * (.55F + 1.02F * float(k));
                wall.pane(x, .58F, .96F, 2.68F, .058F, iron, ceramic);
                wall.pane(x, 2.73F, .96F, .12F, .082F, oxide, copperBus);
                wall.pane(x, .62F, .96F, .16F, .078F, obsidian, iron);
            }
            wall.relief(s * 3.5F, gallery, .52F, 3.78F, .20F, casework);
            wall.pane(s * 3.5F, gallery + .08F, .35F, 2.26F, .208F, oxide, copperBus);
            wall.pane(s * 6.5F, 4.04F, 4.76F, 3.43F, .028F, shade, glass);
            for (int k = 0; k < 9; ++k)
                wall.relief(s * 6.5F, 4.36F + float(k) * .33F, 4.62F, .13F, .14F, blueSteel);
            for (int k = 0; k < 3; ++k) {
                const float u = s * (9.26F + float(k) * 1.17F);
                wall.pane(u, .25F, 1.095F, 7.22F, .024F, coal, iron);
                wall.relief(u, 1.06F, .72F, 6.66F, .14F, k == 1 ? oxide : ceramic);
                wall.pane(u, 1.48F, .22F, 4.1F, .15F, shade, coal);
            }
        }
        wall.relief(0.F, 7.61F, span, .37F, .094F, obsidian);
        wall.relief(0.F, 3.36F, 9.25F, .42F, .19F, iron);
    }
    for (float s : sides) {
        inlay(outside, s * 6.5F, 3.605F, 4.32F, .14F, marker, .904F);
        b.bulb(outside.at(s * 6.5F, 3.35F, .60F), warmWork, .16F, 6.2F);
        // Floor-to-ceiling chilled-water risers next to the shutters.
        for (float t : sides) {
            const float x = s * (3.91F + t * .092F);
            b.bar(outside.at(x, .1F, .16F), outside.at(x, 7.65F, .16F), .13F,
                  t > 0.F ? copperBus : iron);
        }
    }
}

void long_wall(Block &b, float side) {
    const bool south = side > 0.F;
    const Vec3 outward = north * side;
    constexpr float span = 31.36F;
    const Facade outside{b, outward * 12.32F, outward, span};
    const Facade inside{b, outward * 11.68F, -outward, span};
    const Color marker = south ? telemetryAmber : cryoCyan;
    for (float s : sides)
        outside.solid(s * 9.04F, 0.F, 13.28F, ceiling, -.32F, .64F, bunkerConcrete, true);
    outside.solid(0.F, 3.4F, 4.8F, (south ? gallery : ceiling) - 3.4F, -.32F, .64F, iron, true);
    if (south)
        outside.solid(0.F, 6.85F, 4.8F, ceiling - 6.85F, -.32F, .64F, iron, true);
    if (!b.draw)
        return;

    for (const auto &wall : {outside, inside}) {
        for (float s : sides) {
            wall.pane(s * 9.1F, .18F, 12.82F, 3.22F, .02F, coal, iron);
            for (int k = 0; k < 6; ++k) {
                const float u = s * (3.89F + float(k) * 2.12F);
                wall.pane(u, .67F, 2.04F, 2.58F, .045F, wetConcrete, ceramic);
                wall.pane(u, 2.86F, 2.04F, .12F, .062F, oxide, marker);
                if (k % 3 == 1) {
                    wall.pane(u, .81F, 1.76F, 1.86F, .058F, shade, coal);
                    for (int j = 0; j < 7; ++j)
                        wall.pane(u, .98F + .22F * float(j), 1.54F, .09F, .066F, iron, stone);
                }
            }
            wall.relief(s * 9.1F, 3.4F, 12.70F, .32F, .094F, obsidian);
            wall.relief(s * 9.1F, 7.56F, 12.70F, .42F, .11F, coal);
            for (int k = 0; k < 4; ++k) {
                const float u = s * (4.37F + float(k) * 3.15F);
                wall.pane(u, 3.72F, 3.07F, 3.84F, .024F, iron, casework);
                wall.pane(u, 5.27F, 2.9F, 1.77F, .046F, glass, blueSteel);
                wall.pane(u, 5.38F, 2.80F, .12F, .052F, shade, iron);
                for (float t : sides)
                    wall.relief(u + t * 1.34F, 3.8F, .16F, 3.68F, .10F, obsidian);
            }
        }
        portal(wall, 0.F, 0.F, 4.8F, 3.4F, marker);
        if (south)
            portal(wall, 0.F, gallery, 4.8F, 3.F, warmWork);
    }
    // The rain-side upper panels have flush collision for a continuous wall run.
    if (south) {
        for (float s : sides)
            wallrun_strip(b, outside.at(s * 9.1F, 4.66F, .092F), outward, 12.6F, marker);
    } else {
        wallrun_strip(b, outside.at(0.F, 4.66F, .092F), outward, span - .3F, marker);
    }
    for (float s : sides) {
        for (int i = 0; i < 4; ++i) {
            const float x = s * (4.37F + float(i) * 3.15F);
            b.bar(outside.at(x - s * 1.31F, 5.28F, .094F), outside.at(x + s * .43F, 7.54F, .094F),
                  .15F, ceramic);
        }
        b.bulb(inside.at(1.86F * s, 3.26F, .34F), marker, .10F, 5.5F);
    }
}

void bridge_barrier(const Facade &rail, Color stripe) {
    // Solid waist-height ballistic panels with a separate, recessed cable tray below.
    rail.solid(0.F, 0.F, rail.width, .96F, 0.F, .18F, coal, true);
    if (!rail.b.draw)
        return;
    const int count = std::max(2, int(rail.width / 1.5F));
    const float step = rail.width / float(count);
    for (float s : sides) {
        const Facade face{rail.b, rail.base + rail.normal * (s * .09F), rail.normal * s,
                          rail.width};
        for (int i = 0; i < count; ++i) {
            const float x = (float(i) + .5F) * step - rail.width * .5F;
            face.pane(x, .11F, step - .1F, .67F, .015F, iron, ceramic);
            face.pane(x, .17F, step - .17F, .20F, .022F, obsidian, iron);
            face.pane(x, .47F, step * .58F, .048F, .027F, stripe, stripe);
        }
    }
    rail.solid(0.F, .84F, rail.width, .12F, 0.F, .23F, copperBus);
    rail.solid(0.F, -.44F, rail.width, .16F, -.16F, .32F, shade);
    inlay(rail, 0.F, -.40F, rail.width - .08F, .069F, stripe, .018F);
}

void transfer_gallery(Block &b) {
    // A thin cross keeps both axes connected at window height. The gaps next to
    // each rack let a pilot drop into the firing lanes without retracing the ramps.
    b.box(0.F, soffit, 0.F, 4.6F, .25F, 16.2F, iron, true);
    b.box(0.F, soffit, 9.89F, 11.2F, .25F, 3.58F, iron, true);
    b.box(0.F, soffit, -9.89F, 14.7F, .25F, 3.58F, iron, true);
    for (float s : sides) {
        b.box(s * 8.99F, soffit, 0.F, 13.38F, .25F, 3.2F, iron, true);
        b.box(s * 10.48F, soffit, -10.89F, 6.26F, .25F, 1.58F, iron, true);
        // The chiller housing makes the north ledge a two-stage jump route.
        const float x = s * 10.45F;
        b.box(x, 0.F, -9.2F, 4.6F, 1.55F, 1.8F, ceramic, true);
        const Facade chiller{b, {x, 0.F, -8.3F}, north, 4.6F};
        chiller.pane(0.F, .13F, 4.34F, 1.29F, .02F, iron, obsidian);
        for (int i = 0; i < 6; ++i)
            chiller.pane(0.F, .29F + .17F * float(i), 3.98F, .08F, .034F, iron, stone);
        b.plane(x, 1.56F, -9.2F, 4.36F, 1.58F, coal);
        b.plane(x, 1.57F, -9.91F, 4.36F, .10F, telemetryAmber);
        bridge_barrier({b, {s * 4.68F, gallery, -8.2F}, north, 4.76F}, cryoCyan);
        bridge_barrier({b, {s * 3.95F, gallery, 8.2F}, -north, 3.3F}, telemetryAmber);
        for (float t : sides) {
            bridge_barrier({b, {s * 2.2F, gallery, t * 5.F}, east * s, 6.F}, cryoCyan);
            bridge_barrier({b, {s * 5.64F, gallery, t * 1.50F}, north * t, 6.68F}, telemetryAmber);
            bridge_barrier({b, {s * 13.62F, gallery, t * 1.50F}, north * t, 3.84F}, telemetryAmber);
        }
        const float x0 = s < 0.F ? -13.6F : 5.6F;
        const float x1 = x0 + 8.F;
        ramp_x(b, x0, x1, 8.5F, 11.5F, s < 0.F ? 0.F : gallery, s < 0.F ? gallery : 0.F, -.2F,
               iron);
        // Solid cheek at the foot of the incline, with a low end to vault across.
        b.box(s * 9.6F, 0.F, 8.38F, 8.F, 1.32F, .24F, coal, true);
        const Facade rail{b, {s * 9.6F, 0.F, 8.26F}, -north, 8.F};
        rail.pane(0.F, .25F, 7.74F, .88F, .02F, iron, blueSteel);
        inlay(rail, 0.F, 1.06F, 7.74F, .075F, telemetryAmber, .043F);
        if (!b.draw)
            continue;
        for (int i = 0; i < 24; ++i) {
            const float u = (float(i) + .5F) / 24.F;
            const Vec3 step{s * (13.6F - 8.F * u), gallery * u + .015F, 10.F};
            b.bar(step - north * 1.24F, step + north * 1.24F, .045F,
                  i % 6 ? obsidian : telemetryAmber);
        }
        for (float t : sides) {
            const float z = 10.F + t * 1.34F;
            b.bar({s * 13.6F, .025F, z}, {s * 5.6F, gallery + .025F, z}, .074F, casework);
            b.plane(s * 8.95F, gallery + .021F, t * 1.25F, 13.2F, .068F, telemetryAmber);
            b.plane(s * 1.89F, gallery + .021F, t * 5.F, .068F, 6.40F, cryoCyan);
        }
    }
    if (!b.draw)
        return;
    for (int i = -9; i <= 9; ++i) {
        const float d = float(i) * 1.62F;
        b.plane(d, gallery + .011F, 0.F, 1.586F, 2.9F, coal);
        b.plane(d, gallery + .022F, .08F, 1.53F, .16F, iron);
        if (std::abs(i) >= 2 && std::abs(i) <= 6)
            b.plane(0.F, gallery + .011F, d, 4.18F, 1.586F, coal);
    }
    b.drum({0.F, gallery + .024F, 0.F}, 1.36F, .012F, copperBus, false, 16);
    b.drum({0.F, gallery + .036F, 0.F}, 1.23F, .012F, shade, false, 16);
    for (int i = -5; i <= 5; ++i)
        b.plane(0.F, gallery + .055F, .19F * float(i),
                2.F * std::sqrt(1.27F - .0361F * float(i * i)), .086F, iron);
}

void control_room(Block &b) {
    for (float s : sides) {
        const Facade desk{b, {s * 4.8F, gallery, -10.36F}, north, 4.45F};
        desk.solid(0.F, 0.F, desk.width, .96F, -.47F, .94F, iron, true);
        desk.solid(0.F, .94F, desk.width, .092F, -.44F, 1.04F, shade);
        desk.pane(0.F, .15F, 4.14F, .70F, .024F, coal, obsidian);
        for (int i = -1; i <= 1; ++i) {
            const float x = float(i) * 1.37F;
            desk.solid(x, 1.F, 1.3F, .74F, -.78F, .09F, shade, true);
            if (!b.draw)
                continue;
            desk.pane(x, 1.06F, 1.18F, .63F, -.719F, blueSteel, solar);
            for (int k = 0; k < 6; ++k) {
                const float u = x - .49F + float(k) * .19F;
                const float h = .09F + float(hash(unsigned(k + i * 53)) % 9) * .05F;
                desk.pane(u, 1.12F, .105F, h, -.71F, mint, k == 4 ? telemetryAmber : ice);
            }
            inlay(desk, x, 1.07F, 1.04F, .04F, cryoCyan, -.702F);
            b.plane(desk.at(x, 0.F, 0.F).x, gallery + 1.04F, -10.67F, .88F, .28F, ceramic);
        }
    }
    if (!b.draw)
        return;

    // Orbit projection above the bridge. Its diverging traces and tracking
    // stations are physical graphics on the display, visible from either airlock.
    const Facade chart{b, {0.F, gallery, -11.68F}, north, 8.F};
    chart.relief(0.F, .58F, 8.F, 3.14F, .18F, shade);
    chart.pane(0.F, .70F, 7.78F, 2.89F, .19F, obsidian, solar);
    for (int i = -6; i <= 6; ++i)
        chart.pane(float(i) * .60F, .74F, .024F, 2.82F, .20F, iron, blueSteel);
    for (int j = 0; j <= 6; ++j)
        chart.pane(0.F, .82F + float(j) * .43F, 7.66F, .026F, .204F, iron, blueSteel);
    for (float s : sides) {
        auto point = [&](float u) {
            return chart.at(u * 3.66F, 2.16F + s * std::sin(3.55F * u + .21F * s) * 1.10F, .24F);
        };
        const Color signal = s > 0.F ? cryoCyan : telemetryAmber;
        for (int i = -20; i < 20; ++i)
            b.bar(point(float(i) * .05F), point(float(i + 1) * .05F), .046F, signal);
        for (float u : {-.66F, -.12F, .43F, .82F}) {
            const auto p = point(u);
            b.panel(p - up * .10F + north * .04F, north, .20F, .20F, signal, foam);
            b.glow(p + north * .06F, north, .14F, .14F, signal);
        }
    }
}

void wiring(Block &b) {
    if (!b.draw)
        return;
    for (float s : sides) {
        // Exposed bus under the lateral galleries. The low lights also pick out
        // silhouettes in the service passages between the cabinet banks.
        for (int k = -2; k <= 2; ++k) {
            const float z = .24F * float(k);
            b.box(s * 8.65F, 3.38F, z, 14.06F, .145F, .13F, k == 0 ? ceramic : copperBus);
        }
        for (int k = 1; k <= 6; ++k)
            b.box(s * (1.4F + 2.1F * float(k)), 3.31F, 0.F, .17F, .29F, 1.66F, iron);
        b.bulb({s * 2.02F, 2.48F, 0.F}, cryoCyan, .14F, 8.5F);
        b.bulb({s * 10.F, 3.28F, 0.F}, warmWork, .12F, 6.2F);

        for (float t : sides) {
            const float x = s * 3.9F, z = t * 3.6F;
            // Insulated feed lines turn down from the ceiling into each cold column.
            for (int k = -1; k <= 1; ++k) {
                const float dz = float(k) * .36F;
                const auto sheath = k == 0 ? ceramic : copperBus;
                const Vec3 elbow{x + 2.F * s, 7.45F, z + dz};
                b.bar({s * 15.68F, 7.45F, z + dz}, elbow, .24F, sheath);
                b.bar(elbow, {x + s, 6.55F, z + dz}, .24F, sheath);
            }
            b.bulb({x, 4.96F, z + t * 1.53F}, cryoCyan, 0.F, 7.6F);
            b.bulb({s * 8.45F, 6.76F, t * 6.5F}, warmWork, .16F, 9.7F);
        }
    }

    // Alternate cable trunks and narrow work lights above the return grates.
    for (int k = -3; k <= 3; ++k) {
        const float x = float(k) * 4.22F;
        b.box(x, 7.54F, 0.F, .27F, .44F, 23.36F, obsidian);
        b.box(x, 7.52F, 0.F, .39F, .10F, 23.36F, ceramic);
        for (float s : sides) {
            const float z = s * 6.5F;
            for (float t : sides)
                b.bar({x + t * .88F, ceiling, z}, {x + t * .88F, 7.F, z}, .055F, iron);
            b.box(x, 6.90F, z, 2.56F, .20F, .57F, coal);
            b.box(x, 6.84F, z, 2.18F, .09F, .48F, warmWork);
            for (float t : sides)
                b.glow({x, 6.88F, z + .25F * t}, north * t, 2.16F, .085F, warmWork);
        }
    }
}

void condenser(Block &b, Vec3 base) {
    b.hull_drum(base, 1.55F, 2.25F, 12);
    if (!b.draw)
        return;
    b.drum(base, 1.55F, .37F, iron);
    b.drum(base + up * .37F, 1.38F, 1.40F, ceramic);
    b.drum(base + up * 1.77F, 1.53F, .35F, oxide);
    b.drum(base + up * 2.12F, 1.54F, .13F, casework);
    b.drum(base + up * 2.25F, 1.30F, .012F, shade);
    for (int i = 0; i < 12; ++i) {
        const float angle = (float(i) + .5F) * (std::numbers::pi_v<float> / 6.F);
        const Vec3 n{std::cos(angle), 0.F, std::sin(angle)};
        const Vec3 fan = base + up * 2.28F;
        b.bar(fan, fan + n * 1.29F, .11F, iron);
        const Vec3 vent = base + n * 1.35F + up * .48F;
        b.panel(vent, n, .55F, 1.23F, shade, iron);
        for (int j = 0; j < 3; ++j)
            b.panel(vent + up * (.21F + .32F * float(j)) + n * .018F, n, .56F, .09F, iron, ceramic);
    }
    b.drum(base + up * 2.29F, .28F, .074F, copperBus);
}

void receiver(Block &b) {
    constexpr Vec3 foot{10.7F, 11.4F, -.6F};
    b.box(foot.x, foot.y, foot.z, 2.2F, 1.4F, 2.2F, iron, true);
    b.box(foot.x, foot.y + 1.4F, foot.z, .38F, 9.4F, .38F, oxide, true);
    if (!b.draw)
        return;
    // Laced triangular mast with a forked set of signal receivers. Keep the
    // narrow lattice open to shots, with a solid central conduit to hook onto.
    constexpr std::array<Vec3, 3> legs{
        {{.88F, 0.F, 0.F}, {-.44F, 0.F, .762F}, {-.44F, 0.F, -.762F}}};
    const auto node = [&](unsigned i, int tier) {
        const float y = float(tier) * 1.28F;
        return foot + up * (1.4F + y) + legs[i % legs.size()] * (1.F - y * .06F);
    };
    for (unsigned i = 0; i < legs.size(); ++i) {
        b.bar(node(i, 0), node(i, 7), .125F, casework);
        for (int j = 0; j < 7; ++j) {
            b.bar(node(i, j), node(i + 1, j), .10F, iron);
            b.bar(node(i, j), node(i + 1, j + 1), .08F, copperBus);
        }
    }
    for (float s : sides) {
        const Vec3 arm = foot + up * (7.35F + s * 1.54F);
        const Vec3 tip = arm + east * (1.63F * s);
        b.bar(arm, tip, .22F, iron);
        b.bar(arm - up, tip, .125F, iron);
        b.box(tip.x, tip.y - .52F, tip.z, .42F, 1.9F, .76F, casework);
        b.box(tip.x, tip.y + .96F, tip.z, .445F, .26F, .79F, oxide);
        b.bar(tip + up, tip + up * 2.4F, .084F, ceramic);
    }
    b.bulb(foot + up * 10.92F, vermilion, .32F, 4.F, Block::Kind::beacon);
}

void roof_plant(Block &b) {
    b.box(0.F, ceiling, 0.F, 32.7F, roof - ceiling, 24.7F, iron, true);
    for (float s : sides) {
        // Structural radiator banks double as cover on the exposed roof.
        const float x = 11.F * s;
        b.box(x, roof, 0.F, 6.F, 3.F, 4.F, obsidian, true);
        for (float t : sides)
            condenser(b, {3.9F * s, roof, 3.6F * t});
        if (!b.draw)
            continue;
        for (float t : sides) {
            const Facade panel{b, {x, roof, 2.F * t}, north * t, 6.F};
            panel.pane(0.F, .16F, 5.7F, 2.6F, .026F, shade, glass);
            for (int i = -9; i <= 9; ++i)
                panel.relief(float(i) * .28F, .34F, .11F, 2.34F, .12F, ceramic);
            panel.relief(0.F, 2.71F, 5.92F, .26F, .145F, casework);
            panel.relief(0.F, .14F, 5.92F, .20F, .145F, oxide);
            b.bar(panel.at(-1.F, .2F, .16F), panel.at(1.F, 2.78F, .16F), .15F, copperBus);
            b.plane(x + t * 1.43F, 11.41F, 0.F, 2.74F, 3.61F, iron);
            const Facade cheek{b, {x + 3.F * t, roof, 0.F}, east * t, 4.F};
            cheek.pane(0.F, .29F, 3.73F, 2.46F, .03F, ceramic, casework);
            for (int i = 0; i < 8; ++i)
                cheek.pane(0.F, .51F + float(i) * .27F, 3.29F, .17F, .045F, shade, iron);
            // The headers feed the fins from the inboard face of each bank.
            const Vec3 pipe{6.73F * s, roof + .18F, 3.6F * t};
            b.bar(pipe, {4.9F * s, pipe.y, pipe.z}, .26F, copperBus);
            b.bar(pipe, {pipe.x, pipe.y, t}, .26F, copperBus);
            b.bar({pipe.x, pipe.y, t}, {8.F * s, pipe.y, t}, .26F, copperBus);
        }
        for (int i = -7; i <= 7; ++i) {
            const float u = float(i) * 2.12F;
            b.plane(u, roof + .012F, s * 8.4F, 2.05F, 5.81F, wetConcrete);
            b.plane(u, roof + .02F, s * 9.96F, 2.F, .113F, casework);
            b.plane(u, roof + .02F, s * 10.85F, 2.F, .33F, iron);
        }
        b.box(0.F, roof - .23F, s * 12.35F, 32.67F, .24F, .16F, ceramic);
        b.box(s * 16.35F, roof - .23F, 0.F, .16F, .24F, 24.64F, ceramic);
    }
    receiver(b);
}

} // namespace cluster

void build_compute_cluster(Block &b) {
    using namespace cluster;
    b.box(0.F, -1.6F, 0.F, 32.F, 1.6F, 24.F, wetConcrete, true);
    antistatic_floor(b);
    cold_column(b, {}, 1.74F, false);
    for (float s : sides) {
        end_wall(b, s);
        long_wall(b, s);
        for (float t : sides) {
            cold_column(b, {3.9F * s, 0.F, 3.6F * t}, 1.28F, true);
            blade_stack(b, 9.95F * s, 3.05F * t, unsigned(548.F + 29.F * s + 43.F * t));
        }
    }
    transfer_gallery(b);
    control_room(b);
    wiring(b);
    roof_plant(b);
}
