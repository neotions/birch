// The assault craft holds station facing uphill (+Z). Four lift fans leave
// the entire chin clear for the two independently traversing rotary guns.
void assault_gunship(DrawList &scene, DrawList &alpha, const assault::Target &ship, int tick) {
    constexpr Color navy{.09F, .15F, .21F}, plate{.41F, .51F, .56F}, edge{.71F, .79F, .78F},
        yellow{1.F, .53F, .07F}, blue{.11F, .84F, 1.F}, black{.035F, .05F, .07F};
    const auto opaqueStart = scene.vertices.size(), alphaStart = alpha.vertices.size();
    constexpr float scale = assault::gunshipScale;
    const int age = tick - ship.lastVolley;
    const auto hull = blend(navy, plate, std::clamp(ship.hp / 6100.F, 0.F, 1.F));
    const auto box = [&](Vec3 at, Vec3 dimensions, Color tint, bool lit = false) {
        brick(scene, at, dimensions, tint, lit);
    };
    box({0, 0, -1}, {12, 10, 16}, navy);
    box({0, 1, -1}, {17, 6.6F, 12}, hull);
    box({0, 4.8F, -2}, {10, 2.5F, 12}, navy);
    box({0, 6, -2}, {8, 1, 10}, hull);
    box({0, -4.4F, -1}, {8.8F, 4.4F, 13}, black);
    box({0, -6.4F, -2}, {6.8F, 1.5F, 10}, hull);
    box({0, .6F, 6}, {7, 4, 4}, hull);
    box({0, 1.3F, 8}, {6.7F, 1.45F, .38F}, black);
    box({0, 2.28F, 7}, {7.6F, .55F, 3.5F}, edge);
    box({0, -2.3F, 5.3F}, {4.3F, 2.5F, 4}, black);
    box({0, -2.1F, 7.4F}, {1.7F, .65F, .4F}, blue, true);
    for (float side : {-1.F, 1.F}) {
        box({side * 7.25F, -.8F, -1}, {3.2F, 7.6F, 14}, navy);
        box({side * 7.25F, -4.5F, -2}, {3.4F, .6F, 11}, hull);
        box({side * 5, -4.5F, -3}, {2.7F, 2.5F, 9}, plate);
        box({side * 5, -5.8F, -3}, {1.6F, .24F, 6.6F}, yellow);
        for (int i = -2; i <= 2; ++i) {
            box({side * 8.9F, 0, i * 2.5F - 1}, {.52F, 5.8F, 1.8F}, hull);
            box({side * 9.2F, -1, i * 2.5F - 1}, {.14F, .38F, 1.3F}, blue, true);
        }
        box({side * 1.72F, 1.4F, 8.22F}, {2.85F, .69F, .13F}, blue, true);
        box({side * 5.6F, .1F, 3}, {4.6F, 3.7F, 7}, navy);
        box({side * 5.6F, .5F, 6.6F}, {4.2F, 2.5F, .55F}, hull);
        box({side * 5.6F, .25F, 6.91F}, {3.2F, .46F, .14F}, yellow);
        box({side * 6, 4.5F, -.4F}, {3, 2.4F, 10}, hull);
        for (int i = 0; i < 5; ++i)
            box({side * 6, 5.75F, i * 1.25F - 4}, {2.5F, .25F, .69F}, black);
        strut(scene, {side * 5, 2, -4}, {side * 7, 5, -9}, 1, 3, navy);
        box({side * 7, 5, -9}, {1.1F, .48F, 3}, yellow);
        box({side * 2.35F, 0, -8.5F}, {3.6F, 3.4F, 1}, black);
        for (int i = -1; i <= 1; ++i)
            box({side * 2.35F, i * .77F, -9.05F}, {2.8F, .36F, .21F}, blue, true);
        for (float z : {-5.F, 4.F}) {
            box({side * 9, .9F, z}, {7, 2.3F, 3.3F}, navy);
            const Vec3 hub{side * 12.3F, .8F, z};
            const auto rim = [&](float a) {
                return hub + Vec3{3.5F * std::cos(a), 0, 3.5F * std::sin(a)};
            };
            for (int i = 0; i < 12; ++i) {
                const auto a = rim(i * .523599F), b = rim((i + 1) * .523599F);
                strut(scene, a, b, .96F, 6.4F, i % 4 == 0 ? yellow : hull);
                strut(scene, a - Vec3{0, 3.2F, 0}, b - Vec3{0, 3.2F, 0}, .82F, .25F, blue, true);
            }
            for (int i = 0; i < 4; ++i) {
                const auto blade = (rim(tick * side * .29F + i * .785398F) - hub) * .88F;
                strut(scene, hub - blade, hub + blade, .52F, .28F, black);
            }
            brick(scene, hub, {1.7F, 3.3F, 1.7F}, navy);
            const float plume = 5.8F + .74F * std::sin(.29F * tick + z);
            for (int j = 0; j < 3; ++j) {
                const float width = 4.7F - j * 1.2F;
                strut(alpha, hub - Vec3{0, 3.1F, 0}, hub - Vec3{0, plume + j * 1.8F, 0},
                      width, width, {.14F, .72F, 1.F, .17F - .04F * j}, true);
            }
        }
        const auto joint = (ship.pivot(side) - ship.pos) / scale;
        const auto end = (ship.muzzle(side) - ship.pos) / scale;
        const auto axis = (end - joint) * .1F;
        const auto right = birch::normalized(cross(Vec3{0, 1, 0}, axis));
        const auto up = cross(axis, right);
        const bool firing = (ship.volleys % 2 ? -1.F : 1.F) == side && age < 6;
        brick(scene, joint, {4.9F, 4.8F, 4.9F}, navy);
        strut(scene, joint, joint + axis * 3.8F, 4.2F, 4.2F, hull);
        strut(scene, joint + axis * 3.1F, joint + axis * 3.55F, 4.35F, 4.35F, yellow);
        strut(scene, joint, end - axis, .86F, .86F, black);
        for (int i = 0; i < 6; ++i) {
            const float angle = i * 1.047198F + side * tick * .18F;
            const auto offset = (right * std::cos(angle) + up * std::sin(angle)) * 1.26F;
            const auto tip = end + offset;
            strut(scene, joint + offset, tip, .61F, .61F, black);
            strut(scene, tip - axis * 4.9F, tip - axis * 2.4F, .66F, .66F, plate);
            strut(scene, tip - axis * .85F, tip, .82F, .82F, edge);
            strut(scene, tip, tip + axis * .08F, .52F, .52F, black);
            if (firing && i == age)
                strut(scene, tip, tip + axis * 3.7F, .89F, .89F, {1, .91F, .48F}, true);
            const auto next = (right * std::cos(angle + 1.047198F) +
                               up * std::sin(angle + 1.047198F)) * 1.26F;
            for (float at : {5.F, 8.55F})
                strut(scene, joint + axis * at + offset, joint + axis * at + next, .86F, .86F, navy);
        }
        if (firing)
            strut(alpha, end, end + axis * 5, 3.8F, 3.8F, {1, .46F, .06F, .43F}, true);
    }
    // A fixed armoured cradle takes the recoil. The stepped barrel slides
    // inside it, returning to battery over half a second.
    const int cannonAge = tick - ship.lastCannon;
    const auto mount = (ship.breech() - ship.pos) / scale;
    const auto bore = birch::normalized(ship.cannon() - ship.breech());
    const float recoil = cannonAge < 30 ? 1.5F * (1.F - cannonAge / 30.F) : 0.F;
    const auto muzzle = mount + bore * (assault::cannonLength - recoil);
    const auto lateral = birch::normalized(cross(Vec3{0, 1, 0}, bore));
    const auto vertical = cross(bore, lateral);
    brick(scene, mount + Vec3{0, 2.8F, 0}, {5, .8F, 4.8F}, navy);
    brick(scene, mount + Vec3{0, 2.25F, 0}, {3.7F, .48F, 3.6F}, plate);
    brick(scene, mount, {4.1F, 4.3F, 4.2F}, navy);
    strut(scene, mount, mount + bore * 3.9F, 3.8F, 3.6F, hull);
    strut(scene, mount + bore * 3.2F, mount + bore * 3.6F, 4.F, 3.9F, yellow);
    strut(scene, mount + bore * 3.8F, muzzle - bore, 2.2F, 2.2F, black);
    for (float side : {-1.F, 1.F}) {
        const auto trunnion = mount + Vec3{side * 2.2F, 0, 0};
        brick(scene, trunnion + Vec3{0, 1.1F, 0}, {.76F, 3.8F, 2.6F}, hull);
        brick(scene, trunnion + Vec3{side * .45F, 0, 0}, {.31F, 1.2F, 1.2F}, yellow);
        const auto rail = lateral * (side * 1.23F);
        strut(scene, mount + bore * 3.7F + rail, muzzle - bore * 1.4F + rail, .46F, 1.7F, plate);
        strut(scene, mount + bore * 4 + rail * 1.2F, muzzle - bore * 1.4F + rail * 1.2F,
              .12F, .3F, blue, true);
    }
    for (int j = 0; j < 12; ++j) {
        const float a = j * .523599F;
        const auto radial = lateral * std::cos(a) + vertical * std::sin(a);
        const auto lip = muzzle + radial * 1.47F;
        strut(scene, lip - bore * 2, lip, .86F, .86F, j % 3 ? navy : plate);
        strut(scene, lip - bore * .76F, lip - bore * .48F, .93F, .93F, yellow);
        strut(scene, lip - radial * .39F - bore * 1.2F, lip - radial * .39F - bore * .25F,
              .62F, .62F, cannonAge < 32 ? yellow : blue, true);
    }
    if (cannonAge < 8) {
        const auto blast = muzzle + bore * (8.F - cannonAge);
        strut(scene, muzzle - bore, blast, 1.9F, 1.9F, {1, .95F, .72F}, true);
        strut(alpha, muzzle, blast, 4.F, 4.F, {1, .45F, .08F, .56F}, true);
    }
    transform(scene, opaqueStart, ship.pos, 0, {scale, scale, scale});
    transform(alpha, alphaStart, ship.pos, 0, {scale, scale, scale});
}

void draw_tanks(DrawList &scene, DrawList &alpha, const Game &game) {
    const int tick = game.tick();
    for (const auto &tank : game.tanks()) {
        if (!tank.solid)
            continue;
        const auto &shellMesh = tank.site.shell.vertices;
        scene.vertices.insert(scene.vertices.end(), shellMesh.begin(), shellMesh.end());
        if (tank.hp < tank.health * .5F)
            smoke_column(alpha, tank.site.pos + Vec3{0, 5, 0}, {3, 14, 0}, tick, 12, 1.8F,
                         {.18F, .15F, .13F, .76F}, true);
    }
}

void draw_assault(DrawList &scene, DrawList &alpha, const Game &game) {
    const auto &a = *game.assault_state();
    const int tick = game.tick();
    constexpr Color amber{1, .45F, .06F}, cyan{.09F, .86F, 1}, dark{.09F, .14F, .18F},
        shell{.52F, .59F, .57F};
    draw_tanks(scene, alpha, game);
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
        if (!a.deployed(t))
            continue;
        if (t.hp <= 0) {
            if (t.kind != Kind::turret && t.kind != Kind::core)
                continue;
            smoke_column(alpha, p, {5, 9, 0}, tick, 18, 2, {.14F, .115F, .1F, .85F}, true);
            brick(scene, p, t.half, dark);
            continue;
        }
        if (t.kind == Kind::gunship) {
            assault_gunship(scene, alpha, t, tick);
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
        if (s.cannon) {
            const float fade = 1.F - (tick - s.tick) / 11.F;
            strut(scene, s.from, s.to, 1.6F * fade, 1.6F * fade, {1, .96F, .77F}, true);
            strut(alpha, s.from, s.to, 4.F * fade, 4.F * fade, {1, .44F, .07F, .61F * fade}, true);
            continue;
        }
        if (!s.team) {
            const auto ray = s.to - s.from;
            for (int i = 0; i < 3; ++i) {
                const float u = (tick - s.tick - 2 * i) / 6.F;
                if (u < 0 || u > 1)
                    continue;
                strut(scene, s.from + ray * u, s.from + ray * std::min(1.F, u + .24F),
                      .52F, .52F, {1, .82F, .36F}, true);
            }
            continue;
        }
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
