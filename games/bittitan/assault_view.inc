void draw_assault(DrawList &scene, DrawList &alpha, const Game &game) {
    const auto &a = *game.assault_state();
    const int tick = game.tick();
    constexpr Color amber{1, .45F, .06F}, cyan{.09F, .86F, 1}, dark{.09F, .14F, .18F},
        shell{.52F, .59F, .57F};
    using enum assault::Part;
    for (const auto &d : a.devices) {
        auto p = d.pos;
        if (d.part == vent) {
            brick(scene, p, {2, 2, 2}, dark);
            brick(scene, p + Vec3{0, 1, 0}, {2, .2F, 2}, cyan, true);
            if (tick < d.until)
                smoke_column(alpha, p, {2, 5, 0}, tick, 38, 5, {.8F, .91F, 1, .86F}, false, 2);
            continue;
        }
        if (d.part == cable) {
            strut(scene, d.start, d.end, .15F, .15F, shell);
            brick(scene, p, {4, .45F, .6F}, amber, true);
            continue;
        }
        brick(scene, p, d.size, d.part == gate ? dark : shell);
        if (d.part == lift || d.part == cage || d.part == returnCar) {
            const auto half = d.size * .5F;
            const Vec3 roof = p + Vec3{0, half.y, 0};
            const auto stripe = d.part == lift ? amber : cyan;
            // Carried plates, sockets and tread markings stay on the same
            // transform as the support surface through both docking phases.
            for (int k = -3; k <= 3; ++k) {
                float u = k * half.x * .245F;
                brick(scene, roof + Vec3{u, .013F, 0}, {.065F, .021F, d.size.z - .3F}, dark);
            }
            for (float sign : {-1.F, 1.F}) {
                brick(scene, roof + Vec3{0, .03F, sign * (half.z - .31F)},
                      {d.size.x - .42F, .05F, .53F}, dark);
                if (d.part != lift)
                    continue;
                for (int j = -7; j <= 7; j++) {
                    float x = j * 1.96F;
                    auto mid = roof + Vec3{x, .067F, sign * 14.67F};
                    strut(scene, mid - Vec3{.21F, 0, .24F}, mid + Vec3{.21F, 0, .24F}, .86F, .035F,
                          a.dock < 0 ? stripe : cyan, true);
                }
                for (float z : {-12.F, -5.F, 5.F, 12.F}) {
                    auto pad = roof + Vec3{sign * 13, .03F, z};
                    brick(scene, pad, {3, .042F, 3}, dark);
                    for (int j = -2; j <= 2; j++)
                        brick(scene, pad + Vec3{.49F * j, .034F, 0}, {.32F, .045F, 2.36F}, shell);
                }
                brick(scene, p + Vec3{sign * 12, -.6F, 0}, {1.13F, .26F, 28}, dark);
                for (int j = -3; j <= 3; j++)
                    brick(scene, p + Vec3{sign * 7, -.55F, 4.F * j}, {13, .2F, .56F}, dark);
            }
        }
        if (d.part == gate) {
            // Recessed armoured leaves with a visible moving seam.
            for (float x : {-7.5F, 7.5F})
                brick(scene, p + Vec3{x, 0, -2.18F}, {.67F, 16.92F, .42F}, shell);
            for (int i = -1; i <= 1; ++i) {
                auto c = p + Vec3{0, i * 4.42F + 2.17F, -2.15F};
                for (float x : {-3.42F, 3.42F}) {
                    brick(scene, c + Vec3{x, 0, 0}, {6.56F, 3.42F, .31F}, {.15F, .26F, .31F});
                    strut(scene, c + Vec3{x - 2.87F, -1.44F, -.21F},
                          c + Vec3{x + 2.87F, 1.44F, -.21F}, .28F, .34F, dark);
                }
            }
        }
        for (float s : {-1.F, 1.F}) {
            auto edge = p + Vec3{s * (d.size.x * .5F - .45F), d.size.y * .5F, 0};
            brick(scene, edge, {.48F, .15F, d.size.z}, cyan, true);
            if (d.part == gate || d.part == shutter || d.part == shuttle) {
                for (int i = -1; i <= 1; i++)
                    brick(scene, p + Vec3{0, d.size.y * i * .26F, s * d.size.z * .5F},
                          {d.size.x, .27F, .15F}, amber, true);
            } else {
                for (float z : {-1.F, 1.F}) {
                    auto corner = edge + Vec3{0, 0, z * (d.size.z * .5F - .45F)};
                    strut(scene, corner, {corner.x, 1110, corner.z}, .29F, .29F, dark);
                }
            }
        }
    }
    for (float x : {92.F, 132.F}) {
        brick(scene, {x, 941, 140}, {1.7F, 2, 1.7F}, dark);
        brick(scene, {x, 942, 140}, {1.8F, .44F, 1.8F}, a.open ? cyan : amber, true);
    }
    if (tick % 1080 < 765)
        smoke_column(alpha, {165, 940, 169}, {0, 25, 1}, tick, 20, 1.5F, {.62F, .83F, 1, .35F});
    using Kind = assault::Kind;
    for (auto &t : a.targets) {
        auto p = t.pos;
        auto color = t.team ? amber : cyan;
        if (t.kind == Kind::gunship && !a.battery())
            continue;
        if (t.hp <= 0) {
            if (t.kind != Kind::turret && t.kind != Kind::core)
                continue;
            smoke_column(alpha, p, {5, 9, 0}, tick, 18, 2, {.14F, .115F, .1F, .85F}, true);
            brick(scene, p, t.half, dark);
            continue;
        }
        if (t.kind == Kind::gunship) {
            birch::FlightState f{};
            f.position = p;
            f.heading = 3.14F + .43F * std::cos(tick * .004F);
            gunship(scene, f, tick, t.hp / 6100);
            if (t.hp < 3000)
                smoke_column(alpha, p, {6, 8, -7}, tick, 16, 1.9F, {.15F, .13F, .115F, .8F}, true);
        } else if (t.kind == Kind::core) {
            brick(scene, p, t.half * 2, dark);
            for (int i = -3; i <= 3; i++) {
                brick(scene, p + Vec3{2.F * i, 0, -4}, {1.2F, 7, .3F}, a.stage == 6 ? amber : shell,
                      a.stage == 6);
                brick(scene, p + Vec3{2.F * i, 0, 4}, {1.2F, 7, .3F}, a.stage == 6 ? amber : shell,
                      a.stage == 6);
            }
        } else if (t.kind == Kind::turret) {
            brick(scene, p - Vec3{0, 1.3F, 0}, {4.8F, 2, 4.8F}, dark);
            brick(scene, p, {3.6F, 2.2F, 3.6F}, shell);
            auto dir =
                lengthSquared(t.aim - p) > .01F ? birch::normalized(t.aim - p) : Vec3{0, 0, -1};
            for (float s : {-1.F, 1.F}) {
                auto joint = p + Vec3{s * 1.4F, .9F, 0};
                strut(scene, joint, joint + dir * 5, .5F, .6F, dark);
                brick(scene, joint + dir * 4.85F, {.6F, .6F, .6F}, color, true);
            }

        } else if (t.pos.y > 0) {
            brick(scene, p, {3, .7F, 1.7F}, dark);
            for (float s : {-1.F, 1.F})
                brick(scene, p + Vec3{s * 1.5F, 0, 0}, {.8F, .45F, 2.5F}, color, true);
        }
    }
    for (auto &s : a.shots) {
        auto c = s.team ? amber : cyan;
        Vec3 q = (s.to - s.from) / 11;
        strut(scene, s.from + q * float(tick - s.tick), s.from + q * float(tick - s.tick + 1), .19F,
              .19F, c, true);
    }
    for (int i = 0; i < 6; i++)
        if (a.active(i)) {
            auto c = a.goal(i);
            auto extent = a.zone(i).bounds();
            const auto half = (extent.max - extent.min) * .5F;
            auto edge = [&](float angle) {
                float x = std::cos(angle), z = std::sin(angle);
                float scale = a.paired() ? 1 / std::max(std::abs(x), std::abs(z)) : 1.F;
                auto v = c + Vec3{half.x * scale * x, .18F, half.z * scale * z};
                if (v.z < 145 || i >= 4)
                    v.y = assault::surface(v.x, v.z) + .31F;
                return v;
            };
            for (int k = 0; k < 48; k++)
                strut(scene, edge(k * .1309F), edge((k + .83F) * .1309F), .25F, .34F,
                      k < 48 * a.progress[i] ? cyan : amber, true);
        }
}
void assault_strip(DrawList &ui, float w, const Game &g) {
    const auto &a = *g.assault_state();
    float x = w * .5F - 125;
    ui.rect(x - 9, 13, 268, 36, {.03F, .045F, .06F, .83F});
    const float pulse = .6F + .35F * std::sin(g.tick() * .12F);
    centered(ui, w * .5F, 17, elapsed(a.time), 1.7F, a.time ? paper : Color{1.F, pulse, .14F});
    if (!a.time)
        ui.rect(x, 13, 250, 2, {1.F, pulse, .14F});
    for (int i = 0; i < 6; i++) {
        const auto c = a.active(i) ? Color{1, .48F, .13F} : Color{.28F, .33F, .35F};
        const int count = a.approaches[i] + 1;
        const float step = 40.F / count;
        const int locked = a.stage > i || a.progress[i] >= 1 ? count : a.stage == i ? a.line : 0;
        for (int j = 0; j < count; j++) {
            const float u = x + 42 * i + j * step;
            const float span = step - (count > 1 ? 1.F : 0.F);
            const float fraction = j < locked ? 1.F : j == locked ? a.progress[i] : 0.F;
            ui.rect(u, 37, span, 6, j == locked ? c : Color{.28F, .33F, .35F});
            if (fraction > 0)
                ui.rect(u, 37, span * fraction, 6, {.12F, .84F, 1});
        }
    }
    if (a.stage == 6)
        ui.rect(x, 49, 250 * std::max(0.F, a.targets.front().hp / 6000), 5, {1, .37F, .09F});
}
