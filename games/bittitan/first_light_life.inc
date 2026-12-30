// Central commuter. Author the cabin in carriage space so the wreck carries the same detail.
namespace station_art {
constexpr Color shell{.95F, .59F, .062F}, honey{1, .82F, .31F}, ivory{.89F, .87F, .74F},
    gunmetal{.112F, .157F, .184F}, enamel{.025F, .21F, .25F}, linen{.73F, .72F, .65F},
    glassTint{.41F, .72F, .78F, .039F}, warning{1, .16F, .048F}, mint{.31F, 1, .72F};

// The two pressure doors meet through a split enamel seal. Keep all of the
// applique on its own moving leaf so the seal parts as the train docks.
void saloon_doors(DrawList &d, DrawList &alpha, float door, int strike, int tick, bool rear,
                  Color lamp) {
    constexpr Color ink{.05F, .095F, .14F}, oxide{.65F, .185F, .105F}, brass{.78F, .48F, .26F},
        frost{.37F, .83F, .91F};
    const auto plate = [&](float x, float y, float z, float w, float h, float depth, Color c,
                           bool lit = false) { brick(d, {x, y, z}, {w, h, depth}, c, lit); };
    const Color beacon = strike >= 30 ? lamp : door > 0 ? mint : tick >= 420 ? honey : frost;
    // Recessed pressure casing and broad stepped jambs flank an unobstructed 3.6 m opening.
    plate(0, 2.766F, -1.805F, 4.49F, .39F, .32F, ink);
    plate(0, 2.582F, -1.645F, 3.73F, .042F, .043F, brass);
    plate(0, .015F, -1.75F, 3.66F, .03F, .475F, steel);
    for (float dir : {-1.F, 1.F}) {
        plate(dir * 2.005F, 1.412F, -1.942F, .378F, 2.824F, .133F, oxide);
        plate(dir * 2.064F, 1.384F, -1.597F, .494F, 2.768F, .196F, ink);
        plate(dir * 2.115F, 1.407F, -1.488F, .312F, 2.315F, .04F, linen);
        plate(dir * 1.853F, 1.36F, -1.478F, .055F, 2.312F, .053F, brass);
        plate(dir * 1.911F, 1.65F, -1.483F, .024F, 1.57F, .045F, beacon, true);
        // Upper locking dogs and the guards around each sliding-door drive.
        for (int i = 0; i < 4; ++i) {
            const float offset = .076F * float(i);
            const float w = .365F - offset;
            plate(dir * (1.85F - .5F * w), 2.543F - offset, -1.672F, w, .077F, .293F, ink);
            plate(dir * (1.89F - w), 2.543F - offset, -1.521F, .059F, .076F, .034F, brass);
        }
        plate(dir * 2.071F, 2.644F, -1.486F, .311F, .208F, .082F, steel);
        for (int i = 0; i < 3; ++i)
            plate(dir * (1.977F + .094F * float(i)), 2.644F, -1.437F, .046F, .131F, .027F,
                  i == 1 ? beacon : ink, i == 1);
        for (float y : {.42F, 2.32F}) {
            plate(dir * 2.148F, y, -1.387F, .164F, .075F, .209F, gunmetal);
            plate(dir * 2.148F, y, -1.264F, .095F, .126F, .081F, steel);
        }
        plate(dir * 2.148F, 1.37F, -1.252F, .055F, 1.91F, .055F, brass);
        // Keep the moving leaves behind the upholstered seat backs.
        const float edge = dir * 1.804F * door;
        const auto leaf = [&](float x, float y, float depth, float w, float h, float thickness,
                              Color color, bool lit = false) {
            plate(edge + dir * x, y, -1.903F + depth, w, h, thickness, color, lit);
        };
        leaf(.9F, .378F, 0, 1.798F, .756F, .083F, ink);
        leaf(.9F, 2.51F, 0, 1.798F, .229F, .083F, ink);
        leaf(.036F, 1.59F, 0, .069F, 1.7F, .086F, rubber);
        leaf(1.674F, 1.59F, 0, .248F, 1.7F, .086F, ink);
        leaf(.035F, 1.32F, .047F, .023F, 2.56F, .025F, steel);
        leaf(.88F, .408F, .05F, 1.634F, .486F, .028F, oxide);
        leaf(.89F, .118F, .056F, 1.655F, .048F, .039F, steel);
        leaf(.883F, .717F, .056F, 1.645F, .044F, .034F, brass);
        leaf(1.663F, 1.573F, .051F, .16F, 1.61F, .026F, oxide);
        leaf(.89F, .406F, -.052F, 1.752F, .612F, .04F, oxide);
        for (float end : {-1.F, 1.F}) {
            // Each corner is built in steps, like the pressure collars at the end of the coach.
            const float y = 1.576F + end * .82F;
            leaf(.833F, y, .022F, 1.53F, .044F, .055F, steel);
            for (int k = 0; k < 4; ++k) {
                const float step = float(k) * .065F;
                leaf(1.417F + .5F * step, y - end * (.0325F + step), 0, .268F - step, .066F, .084F,
                     ink);
                leaf(1.307F + step, y - end * (.0325F + step), .044F, .047F, .065F, .026F, steel);
            }
        }
        if (strike < 34 || rear)
            brick(alpha, {edge + dir * .813F, 1.577F, -1.908F}, {1.489F, 1.647F, .01F}, glassTint);
        if (rear)
            continue;
        // Sun seen behind a stepped skyline. The seam runs down the middle of the disc.
        constexpr std::array widths{.071F, .127F, .151F, .176F, .176F, .176F, .151F, .127F, .071F};
        for (std::size_t k = 0; k < widths.size(); ++k) {
            const float w = widths[k];
            const float y = .576F - .04F * float(k);
            const float rock = std::clamp((float(k) - (dir > 0 ? 3.F : 2.F)) * .042F, 0.F, w);
            leaf(.063F + w * .5F, y, .068F, w, .04F, .012F, k == 5 ? brass : ivory);
            if (rock > 0)
                leaf(.063F + w - .5F * rock, y, .076F, rock, .04F, .009F, ink);
        }
        for (int k = 0; k < 6; ++k)
            leaf(1.268F + float(k) * .064F, .349F, .071F, .026F, .187F, .018F, ink);
        for (float y : {.252F, .556F})
            leaf(1.653F, y, .069F, .033F, .033F, .014F, steel);
        for (float z : {-1.615F, -1.482F})
            plate(dir * .905F, .033F, z, 1.781F, .013F, .038F, rubber);
        for (int i = 0; i < 4; ++i)
            plate(dir * (.235F + .438F * float(i)), .016F, -1.366F, .371F, .021F, .043F, beacon,
                  true);
    }
    // A physical line diagram above the doors fills in during the braking run.
    plate(0, 2.761F, -1.626F, 3.26F, .201F, .045F, rubber);
    plate(0, 2.761F, -1.595F, 2.853F, .019F, .021F, steel);
    const int stop = std::clamp(tick / 60, 0, 8);
    for (int i = 0; i < 9; ++i) {
        const float x = (float(i) - 4) * .35F;
        const bool active = i == stop;
        const auto led = strike >= 30 ? lamp : i < stop ? frost : active ? beacon : steel;
        plate(x, 2.761F, -1.575F, .069F, active ? .123F : .069F, .028F, led, i <= stop);
        if (i < 8 && i < stop)
            plate(x + .175F, 2.761F, -1.578F, .292F, .024F, .017F, led, true);
    }
}

void car_mesh(DrawList &d, DrawList &alpha, StationLife::Pose pose, float door, int strike,
              int tick, bool rear) {
    const auto solids = d.vertices.size(), windows = alpha.vertices.size();
    const bool broken = strike >= 34 && !rear;
    const auto light = strike < 30 ? ivory : (tick / 24) % 2 ? warning : shade(warning, .4F);
    constexpr Color hull{.065F, .115F, .159F}, red{.668F, .184F, .111F}, brass{.732F, .432F, .23F},
        fabric{.12F, .247F, .31F}, cyan{.37F, .83F, .91F};
    const auto bar = [&](Vec3 p, Vec3 dim, Color color, bool lit = false) {
        brick(d, p, dim, color, lit);
    };
    bar({0, -.197F, 0}, {20, .39F, 3.81F}, rubber);
    bar({0, .001F, 0}, {19.96F, .013F, 3.97F}, iron);
    bar({0, .01F, 0}, {19.6F, .009F, 1.736F}, hull);
    bar({0, 3.107F, 0}, {20, .272F, 3.85F}, hull);
    bar({0, 3.307F, 0}, {19.15F, .133F, 3.43F}, linen);
    bar({0, 2.972F, 0}, {19.81F, .05F, 3.61F}, linen);
    bar({0, 2.923F, 0}, {19.54F, .08F, .64F}, gunmetal);
    for (int k = -8; k <= 8; ++k) {
        const float x = float(k) * 1.14F;
        bar({x, .018F, 0}, {.014F, .008F, 1.736F}, iron);
        bar({x, 2.876F, 0}, {1.013F, .017F, .517F}, steel);
    }
    saloon_doors(d, alpha, door, strike, tick, rear, light);
    if (!broken) {
        // One uninterrupted observation pane on the planet side, opposite the platform.
        bar({0, .234F, 1.914F}, {3.602F, .466F, .165F}, hull);
        bar({0, .469F, 1.828F}, {3.646F, .061F, .324F}, brass);
        bar({0, .24F, 1.815F}, {3.595F, .27F, .052F}, red);
        brick(alpha, {0, 1.564F, 1.92F}, {3.655F, 2.173F, .012F}, glassTint);
        for (float dir : {-1.F, 1.F}) {
            bar({dir * 1.829F, 1.557F, 1.883F}, {.123F, 2.19F, .235F}, hull);
            bar({dir * 1.781F, 1.561F, 1.752F}, {.035F, 2.182F, .031F}, brass);
            for (float side : {-1.F, 1.F})
                strut(d, {dir * 1.799F, 1.555F + side * .744F, 1.857F},
                      {dir * 1.438F, 1.555F + side * 1.094F, 1.857F}, .179F, .086F, gunmetal);
        }
    }
    for (float s : {-1.F, 1.F}) {
        const float end = s * 9.891F;
        if (!broken) {
            bar({end, 1.487F, 0}, {.208F, 2.97F, 3.95F}, hull);
            bar({end - .112F * s, 1.443F, 0}, {.093F, 2.839F, 3.695F}, red);
            bar({end - .175F * s, 1.296F, 0}, {.087F, 2.592F, 1.783F}, hull);
            for (float f : {-1.F, 1.F}) {
                bar({end - .228F * s, 1.218F, f * .397F}, {.066F, 2.398F, .748F}, linen);
                bar({end - .268F * s, 1.603F, f * .397F}, {.027F, 1.17F, .546F}, gunmetal);
                bar({end - .269F * s, .863F, f * .397F}, {.032F, .059F, .55F}, brass);
                bar({end + .112F * s, 1.703F, f * .725F}, {.066F, 1.41F, 1.364F}, rubber);
                bar({end + .143F * s, .731F, f * 1.2F}, {.052F, .14F, .87F}, light, true);
            }
        } else {
            for (int i = 0; i < 7; ++i)
                bar({end, 2.814F - .036F * float(i), -1.6F + .521F * float(i)},
                    {.134F, .341F + .083F * float(i), .199F}, i % 2 ? red : steel);
        }
        bar({s * 7.3F, -.491F, 0}, {3.2F, .54F, 3.28F}, rubber);
        bar({s * 6.66F, 3.46F, 0}, {4.356F, .229F, 2.69F}, iron);
        for (int i = 0; i < 10; ++i)
            bar({s * (4.941F + .366F * float(i)), 3.59F, 0}, {.162F, .062F, 2.413F}, steel);
        bar({0, 2.806F, s * 1.91F}, {20, .404F, .188F}, hull);
        bar({0, 3.075F, s * 1.94F}, {20, .179F, .118F}, red);
        bar({0, 2.664F, s * 2.011F}, {20, .039F, .019F}, brass);
        bar({0, -.11F, s * 1.948F}, {20, .206F, .144F}, red);
        bar({0, .017F, s * .896F}, {19.95F, .014F, .033F}, brass);
        bar({0, 2.904F, s * .806F}, {19.61F, .126F, .271F}, hull);
        bar({0, 2.874F, s * 1.44F}, {19.66F, .177F, .65F}, gunmetal);
        for (int k = -4; k <= 4; ++k) {
            if (!broken || k % 3)
                bar({float(k) * 2.159F, 2.829F, s * .806F}, {2.058F, .029F, .124F}, light, true);
            bar({float(k) * 2.171F, 2.766F, s * 1.403F}, {2.133F, .047F, .503F}, linen);
        }
        for (float f : {-1.F, 1.F}) {
            // Behind the observation pane the torn upper sill doubles as the wreck exit.
            const bool torn = broken && f > 0;
            const float span = torn ? 6.F : 8.2F;
            const float mid = f * (1.8F + .5F * span);
            bar({mid, .441F, s * 1.92F}, {span, .88F, .16F}, hull);
            bar({mid, .346F, s * 2.005F}, {span, .477F, .024F}, red);
            bar({mid, .832F, s * 1.944F}, {span, .075F, .184F}, brass);
            bar({mid, .835F, s * 1.827F}, {span, .049F, .059F}, linen);
            const int bays = torn ? 3 : 4;
            for (int j = 0; j <= bays; ++j) {
                const float x = f * (1.85F + float(j) * (span - .1F) / float(bays));
                if (!j && s < 0)
                    continue;
                const float web = j % 2 ? .084F : .179F;
                bar({x, 1.745F, s * 1.93F}, {web, 1.757F, .149F}, hull);
                bar({x, 1.75F, s * 2.01F}, {.058F, 1.784F, .024F}, brass);
                if (j % 2 == 0) {
                    bar({x, 2.535F, s * 1.925F}, {.373F, .162F, .17F}, hull);
                    bar({x, .953F, s * 1.925F}, {.373F, .162F, .17F}, hull);
                }
            }
            if (!broken)
                brick(alpha, {mid, 1.748F, s * 1.941F}, {span - .078F, 1.756F, .013F}, glassTint);
            if (rear)
                continue;
            // Cantilevered seat shells and a recessed overhead bag well.
            const int seats = torn ? 7 : 9;
            const float width = float(seats) * .69F;
            const float row = f * (2.245F + .5F * width);
            bar({row, .236F, s * 1.652F}, {width, .374F, .376F}, gunmetal);
            bar({row, .357F, s * 1.455F}, {width, .096F, .648F}, rubber);
            bar({row, .307F, s * 1.165F}, {width - .21F, .027F, .033F}, strike >= 30 ? light : cyan,
                true);
            bar({row, 2.369F, s * 1.489F}, {width, .094F, .582F}, hull);
            bar({row, 2.413F, s * 1.192F}, {width, .159F, .055F}, brass);
            bar({row, 2.277F, s * 1.142F}, {width, .049F, .049F}, steel);
            for (float dx : {-1.F, 1.F}) {
                const float x = row + dx * (width * .5F - .049F);
                bar({x, 2.52F, s * 1.461F}, {.091F, .486F, .617F}, gunmetal);
                bar({x, 2.328F, s * 1.145F}, {.077F, .144F, .124F}, gunmetal);
                bar({x, .582F, s * 1.483F}, {.074F, .532F, .601F}, hull);
                bar({x, .865F, s * 1.483F}, {.096F, .048F, .62F}, brass);
            }
            for (int k = 0; k < seats; ++k) {
                const float x = f * (2.59F + .69F * float(k));
                const auto color = k % 3 ? fabric : shade(fabric, 1.24F);
                bar({x, .433F, s * 1.449F}, {.657F, .122F, .602F}, color);
                bar({x, .77F, s * 1.751F}, {.645F, .662F, .131F}, color);
                bar({x, 1.127F, s * 1.729F}, {.54F, .188F, .131F}, hull);
                bar({x, 1.138F, s * 1.652F}, {.421F, .113F, .033F}, linen);
                bar({x, .42F, s * 1.143F}, {.563F, .037F, .029F}, brass);
                if (k % 2 == 0) {
                    // Pendants follow the braking phase, then swing into the derailment.
                    const float decel = std::clamp((480.F - float(tick)) / 48.F, 0.F, 1.F);
                    const float swing = .034F * decel +
                                        .019F * std::sin(float(tick) * .077F + float(k)) -
                                        (broken ? .097F : 0.F);
                    for (float dx : {-.084F, .084F})
                        strut(d, {x + dx, 2.281F, s * 1.14F}, {x + swing + dx, 2.039F, s * 1.14F},
                              .028F, .034F, rubber);
                    bar({x + swing, 2.036F, s * 1.14F}, {.208F, .041F, .048F}, brass);
                }
                if (k % 4 == 1) {
                    bar({x, 2.557F, s * 1.466F}, {.546F, .272F, .398F}, k == 1 ? red : fabric);
                    bar({x, 2.71F, s * 1.466F}, {.238F, .064F, .058F}, rubber);
                    bar({x + .131F, 2.557F, s * 1.466F}, {.055F, .283F, .416F}, linen);
                }
            }
        }
    }

    const auto apply = [&](DrawList &stream, size_t offset) {
        const float c = std::cos(pose.roll), s = std::sin(pose.roll);
        const auto rotate = [&](Vec3 v) { return Vec3{v.x * c - v.y * s, v.x * s + v.y * c, v.z}; };
        for (auto i = offset; i < stream.vertices.size(); ++i) {
            auto &v = stream.vertices[i];
            v.position = pose.origin + rotate(v.position);
            if (v.normal != kEmissiveWorldNormal)
                v.normal = rotate(v.normal);
        }
    };
    apply(d, solids);
    apply(alpha, windows);
}

void commuter(DrawList &d, const StationLife::Visitor &p, float distance2, int tick, int strike) {
    constexpr std::array skin{Color{.8F, .57F, .43F},   Color{.57F, .34F, .19F},
                              Color{.32F, .18F, .136F}, Color{.86F, .62F, .48F},
                              Color{.65F, .4F, .29F},   Color{.48F, .28F, .17F}};
    constexpr std::array coats{
        Color{.19F, .31F, .396F},  Color{.59F, .194F, .14F}, Color{.335F, .18F, .259F},
        Color{.174F, .283F, .28F}, Color{.715F, .55F, .32F}, Color{.38F, .434F, .363F},
        Color{.188F, .218F, .25F}, Color{.65F, .625F, .59F}, Color{.294F, .323F, .36F},
        Color{.294F, .302F, .47F}, Color{.181F, .356F, .45F}};
    constexpr std::array hair{Color{.14F, .115F, .11F}, Color{.323F, .21F, .167F},
                              Color{.085F, .069F, .061F}, Color{.53F, .47F, .4F},
                              Color{.657F, .476F, .269F}};
    const int i = p.serial;
    const bool officer = p.medic || p.marshal;
    const bool close = distance2 < 27.F * 27;
    const Color face = skin[(i * 5 + i / 6) % skin.size()];
    const auto hairTone = hair[(i * 13 + i / 4) % hair.size()];
    const auto cloth = officer ? (p.marshal ? enamel : pumpCopper) : coats[(i * 3) % coats.size()];
    const auto pants = officer ? gunmetal : shade(coats[(i * 7 + 4) % coats.size()], .54F);
    const float moving = std::clamp(p.pace, 0.F, 1.F);
    const float rush = std::clamp((p.pace - 1.5F) / 2.8F, 0.F, 1.F);
    const float sway = std::sin(p.gait) * moving;
    const float rest = std::sin(tick * .047F + i * 2.F) * (1 - moving);
    const float lean = .149F * rush + p.crouch * .144F;
    const float offset = .04F * std::abs(sway) - .405F * p.seat - .31F * p.crouch;
    const float armSwing = (.22F + .23F * rush) * sway;
    const bool cases =
        !officer && i % 4 == 1 && p.route != StationLife::Route::cabin && strike < 30;
    const auto start = d.vertices.size();

    const Vec3 hips{0, .90F + offset, 0}, chest{0, 1.2F + offset + .009F * rest, -lean};
    const Vec3 head = chest + Vec3{.015F * rest, .384F - .09F * p.crouch, -.046F - .48F * lean};
    const float width = .372F + .021F * (i % 4);
    brick(d, hips, {width * .97F, .194F, .265F}, pants);
    brick(d, chest, {width, .55F, .28F}, cloth);
    brick(d, head, {.29F, .319F, .268F}, face);
    brick(d, head + Vec3{0, .136F, .02F}, {.312F, .11F, .284F}, officer ? ivory : hairTone);
    if (close || officer) {
        brick(d, chest + Vec3{0, .251F, 0}, {width + .026F, .067F, .32F},
              officer ? ivory : shade(cloth, .68F));
        brick(d, chest + Vec3{0, -.036F, -.146F}, {.019F, .48F, .012F}, steel);
        brick(d, head + Vec3{0, -.178F, .04F}, {.184F, .1F, .197F}, shade(face, .73F));
        brick(d, head + Vec3{0, 0, .12F}, {.313F, .216F, .086F}, hairTone);
        if (officer) {
            brick(d, head + Vec3{0, .176F, 0}, {.357F, .126F, .323F}, ivory);
            brick(d, head + Vec3{0, .097F, -.052F}, {.381F, .046F, .451F}, gunmetal);
            brick(d, chest + Vec3{0, -.071F, 0}, {width + .035F, .082F, .319F}, honey);
            brick(d, chest + Vec3{0, .049F, .21F}, {.335F, .388F, .202F}, gunmetal);
            brick(d, chest + Vec3{0, .049F, .32F}, {.305F, .056F, .04F}, honey);
            brick(d, chest + Vec3{.122F, .116F, -.16F}, {.086F, .067F, .049F}, mint, true);
        } else if (i % 3 == 1) {
            brick(d, head + Vec3{0, .152F, .022F}, {.324F, .157F, .313F}, shade(cloth, .68F));
            brick(d, head + Vec3{0, .112F, 0}, {.343F, .065F, .333F}, cloth);
        } else if (i % 3 == 0) {
            brick(d, head + Vec3{0, -.032F, .126F}, {.324F, .364F, .119F}, hairTone);
            brick(d, head + Vec3{0, .175F, .173F}, {.152F, .124F, .128F}, hairTone);
        }
        if (close) {
            for (float f : {-1.F, 1.F}) {
                brick(d, head + Vec3{f * .143F, -.01F, .004F}, {.042F, .084F, .061F}, face);
                brick(d, head + Vec3{f * .066F, .016F, -.14F}, {.049F, .029F, .019F}, rubber);
                brick(d, head + Vec3{f * .068F, .056F, -.14F}, {.071F, .019F, .019F}, hairTone);
                if (i % 3 == 2)
                    brick(d, head + Vec3{f * .158F, 0, 0}, {.066F, .144F, .128F}, gunmetal);
            }
            brick(d, head + Vec3{0, -.021F, -.144F}, {.044F, .056F, .033F}, shade(face, .88F));
            brick(d, head + Vec3{0, -.095F, -.139F}, {.087F, .013F, .012F}, shade(face, .48F));
        }
    }
    if (!officer && i % 3 == 2) {
        brick(d, chest + Vec3{0, -.041F, .209F}, {.32F, .437F, .176F}, pants);
        brick(d, chest + Vec3{0, -.113F, .302F}, {.264F, .167F, .057F}, shade(pants, 1.67F));
        if (close)
            for (float side : {-1.F, 1.F})
                brick(d, chest + Vec3{side * .129F, .1F, 0}, {.06F, .391F, .365F}, pants);
    }
    for (float side : {-1.F, 1.F}) {
        const float kick = std::max(0.F, side * std::cos(p.gait)) * moving;
        const float lift = kick * (.104F + .23F * rush);
        const auto hip = hips + Vec3{side * .109F, 0, 0};
        const Vec3 ankle{side * .124F, .103F + lift,
                         side * (.316F + .144F * rush) * sway - .392F * p.seat + rush * .138F};
        const auto knee =
            lerp(hip, ankle, .5F) +
            Vec3{0, .211F * p.seat, -.068F - .134F * kick - .228F * p.seat - .22F * p.crouch};
        strut(d, hip, knee, .167F, .172F, pants);
        strut(d, knee, ankle, .152F, .144F, pants);
        brick(d, ankle + Vec3{0, -.03F, -.05F}, {.168F, .145F, .277F}, rubber);
        if (close)
            brick(d, ankle + Vec3{0, -.082F, -.05F}, {.174F, .039F, .288F}, steel);

        Vec3 shoulder = chest + Vec3{side * (width * .5F + .063F), .163F, 0};
        Vec3 hand = shoulder + Vec3{side * .024F, -.55F + rush * .216F + p.seat * .177F,
                                    -side * armSwing - .128F - .143F * rush - .237F * p.seat};
        if (p.marshal && side > 0 && tick > 440 && strike < 0)
            hand = shoulder + Vec3{.25F + .164F * std::sin(tick * .124F), .47F, -.074F};
        if (cases && side > 0) {
            hand = shoulder + Vec3{.105F, -.536F, .119F};
            const Vec3 bag{hand.x, .31F, hand.z + .174F};
            strut(d, hand, bag, .037F, .033F, steel);
            brick(d, bag, {.289F, .531F, .344F}, i % 8 == 1 ? shell : gunmetal);
            brick(d, bag + Vec3{0, .08F, 0}, {.3F, .043F, .363F}, linen);
            brick(d, bag + Vec3{0, -.257F, 0}, {.254F, .088F, .192F}, rubber);
        }
        hand = lerp(hand, head + Vec3{side * .196F, .068F, -.117F}, p.crouch);
        const auto elbow = lerp(shoulder, hand, .51F) +
                           Vec3{.049F * side, -.068F - .14F * p.crouch, .064F + .128F * rush};
        strut(d, shoulder, elbow, .142F, .151F, cloth);
        strut(d, elbow, hand, .12F, .134F, shade(cloth, .82F));
        brick(d, hand, {.116F, .125F, .112F}, officer ? rubber : face);
    }
    const float height = .936F + (i * 13 % 15) * .009F;
    transform(d, start, p.feet, p.yaw, {1, height, 1});
}
// Short-haul freighters. The insulated parcel rides in a sling below
// the airframe and settles into a recessed lift before the empty return.
void parcel(DrawList &d, Vec3 center, Color c) {
    brick(d, center, {.88F, .49F, .74F}, c);
    brick(d, center + Vec3{0, .18F, 0}, {.91F, .11F, .77F}, ivory);
    for (float s : {-1.F, 1.F})
        brick(d, center + Vec3{.285F * s, 0, 0}, {.061F, .51F, .77F}, gunmetal);
    brick(d, center + Vec3{0, 0, .38F}, {.26F, .14F, .024F}, linen);
}

void courier(DrawList &d, const delivery::Courier &c, size_t index, Vec3 eye, int tick,
             bool alarm) {
    const auto &lane = delivery::lanes[index];
    const auto parcelColor = index % 2 ? Color{.98F, .36F, .095F} : shell;
    const float distance2 = lengthSquared(eye - c.position);
    if (distance2 > 135 * 135)
        return;

    // A package is on the pickup lift until the aircraft docks. The
    // destination lift lowers the last box while the rotors wind down.
    if (!c.loaded) {
        const int age = c.phase - lane.leg;
        if (age < 42)
            parcel(
                d,
                {lane.drop, lane.y + .26F - std::clamp((age - 10) / 31.F, 0.F, 1.F) * .56F, lane.z},
                parcelColor);
        if (lane.leg - age < 66)
            parcel(d,
                   {lane.pickup,
                    lane.y + .26F - std::clamp((lane.leg - age - 32) / 33.F, 0.F, 1.F) * .56F,
                    lane.z},
                   parcelColor);
    }
    const auto first = d.vertices.size();
    const auto light = alarm ? warning : mint;
    const bool detailed = distance2 < 58 * 58;
    brick(d, {0, 0, 0}, {1.06F, .32F, .79F}, gunmetal);
    brick(d, {0, .15F, 0}, {.94F, .19F, .73F}, ivory);
    brick(d, {0, .26F, 0}, {.53F, .09F, .51F}, parcelColor);
    if (c.loaded)
        parcel(d, {0, -.58F, 0}, parcelColor);
    for (float s : {-1.F, 1.F}) {
        brick(d, {0, 0, s * .412F}, {.73F, .18F, .072F}, parcelColor);
        brick(d, {0, .023F, s * .457F}, {.36F, .086F, .04F}, light, true);
        brick(d, {s * .484F, -.28F, 0}, {.066F, .34F, .45F}, iron);
        brick(d, {s * .57F, -.463F, 0}, {.22F, .064F, .65F}, ivory);
        for (float f : {-1.F, 1.F}) {
            const Vec3 hub{.79F * s, .146F, .59F * f};
            strut(d, {.31F * s, .044F, .18F * f}, hub, .14F, .11F, gunmetal);
            brick(d, hub, {.23F, .26F, .23F}, iron);
            if (!detailed) {
                brick(d, hub + Vec3{0, .14F, 0}, {.69F, .052F, .61F}, ivory);
                continue;
            }
            // Counter-rotating props and four outboard guard rails.
            for (float r : {-1.F, 1.F}) {
                brick(d, hub + Vec3{r * .379F, .146F, 0}, {.058F, .094F, .798F}, ivory);
                brick(d, hub + Vec3{0, .146F, r * .374F}, {.71F, .094F, .064F}, gunmetal);
            }
            strut(d, hub, hub + Vec3{.38F * s, .13F, 0}, .073F, .074F, iron);
            const float a = c.rotor * f * s + float(index);
            const Vec3 tip{.33F * std::cos(a), 0, .33F * std::sin(a)};
            const Vec3 axle = hub + Vec3{0, .142F, 0};
            strut(d, axle - tip, axle + tip, .117F, .043F, gunmetal);
            brick(d, axle, {.125F, .091F, .125F}, parcelColor);
            if ((tick + index * 11) % 54 < 14 || c.parked)
                brick(d, hub + Vec3{.411F * s, .139F, 0}, {.064F, .098F, .14F},
                      s < 0 ? warning : light, true);
        }
    }
    // Lean into acceleration, leaving the package below the centre of lift.
    const float cs = std::cos(c.tilt), sn = std::sin(c.tilt);
    const auto roll = [&](Vec3 v) { return Vec3{v.x * cs - v.y * sn, v.x * sn + v.y * cs, v.z}; };
    for (auto &v : std::span{d.vertices}.subspan(first)) {
        v.position = c.position + roll(v.position);
        if (v.normal != kEmissiveWorldNormal)
            v.normal = roll(v.normal);
    }
}
} // namespace station_art

void fall_life(const Game &game, birch::DrawList &scene, birch::DrawList &alpha, Vec3 at) {
    const auto &m = game.first_light();
    const auto &life = m.report.recording() ? *m.report.playback : m.life;
    const auto age = m.visible_strike();
    const auto tick = m.report.recording() ? m.report.attackTick + age : game.tick();
    const auto pose = StationLife::car(m.train_x(), age);
    const float opening = std::clamp((game.tick() - 480) / 60.F, 0.F, 1.F);
    const float door = opening * opening * (3 - 2 * opening);
    station_art::car_mesh(scene, alpha, pose, door, age, tick, false);
    station_art::car_mesh(scene, alpha, {{m.train_x() + 20.58F, 10, 52}, 0}, door, age, tick, true);
    if (life.shortCircuit > 0) {
        // A blown isolator throws a pulsing shower across the west airlock threshold.
        const Vec3 fault{-29.72F, 13.71F, 41.34F};
        for (int k = 0; k < 46; ++k) {
            const float t = ((age + k * 41) % 51) / 60.F;
            const Vec3 launch{.74F + (k * 3 % 13) * .23F, .28F * (k % 8),
                              1.24F + (k * 7 % 17) * .23F};
            const Vec3 end = fault + launch * t - Vec3{0, 7.6F * t * t, 0};
            if (end.y > 10.07F && k < life.shortCircuit * 46)
                strut(scene, end - (launch - Vec3{0, 15.2F * t, 0}) * .031F, end, .018F, .018F,
                      k % 4 ? station_art::honey : visor, true);
        }
    }
    for (float s : {-1.F, 1.F}) {
        const bool open = s < 0 ? life.west_clear() : life.eastOpen;
        const float x = s < 0 ? -29.76F : 35.76F;
        brick(scene, {x, 13.84F, 43}, {.22F, .164F, 4.98F},
              open ? station_art::mint : station_art::warning, true);
    }
    for (size_t i = 0; i < life.couriers.size(); ++i)
        station_art::courier(scene, life.couriers[i], i, at, tick, age >= 30);
    for (const auto &p : life.people) {
        const float distance2 = lengthSquared(p.feet - at);
        if (!p.safe && distance2 > .32F && distance2 < 135.F * 135.F)
            station_art::commuter(scene, p, distance2, tick, age);
    }
}
