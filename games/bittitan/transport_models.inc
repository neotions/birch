// Local +X faces the nose. The bays and rope guides use the same offsets as the host.
void draw_transport(DrawList &d, DrawList &alpha, const Transport &t, int tick, bool friendly) {
    if (t.phase == Transport::idle)
        return;
    constexpr Color shell{.19F, .22F, .29F, 1}, plate{.32F, .36F, .44F, 1},
        dark{.07F, .085F, .12F, 1}, trim{.98F, .38F, .06F, 1}, glass{.19F, .88F, 1, 1},
        light{.67F, .94F, 1, 1};
    const Color livery = friendly ? Color{.08F, .57F, .64F, 1} : Color{.86F, .20F, .09F, 1};
    const float open = float(t.doors) / 45;
    if (t.active()) {
        auto first = d.vertices.size();
        auto box = [&](Vec3 at, Vec3 size, Color color, bool lit = false) {
            brick(d, at, size, color, lit);
        };
        float nose = t.carrier ? 11.F : 5.F;
        box({nose - 1, 0, 0}, {3, 3.6F, 4.6F}, shell);
        box({nose + .45F, -.42F, 0}, {1.45F, 1.65F, 3.72F}, plate);
        box({nose - .5F, 1.89F, 0}, {2.6F, .46F, 4}, plate);
        for (int j = -1; j <= 1; ++j) {
            box({nose + .6F, .93F, j * 1.14F}, {.3F, 1, 1.03F}, glass, true);
            box({nose + 1.2F, -.35F, j * 1.16F}, {.13F, 1.16F, 1.06F}, shell);
        }
        box({nose, -1.6F, 0}, {2, .69F, 3.5F}, dark);
        for (float s : {-1.F, 1.F}) {
            box({nose + .97F, -1.52F, s * 1.1F}, {.13F, .25F, .68F}, light, true);
            box({nose - .1F, .94F, s * 2.33F}, {1.15F, .78F, .12F}, glass, true);
        }
        if (t.carrier) {
            box({-1, 0, 0}, {21, 5.6F, 6}, dark);
            box({-.5F, 2.4F, 0}, {19, 1.2F, 8.9F}, shell);
            box({-1, 3.4F, 0}, {12, .93F, 5}, plate);
            box({3, 4.28F, 0}, {3, 1.32F, 4}, dark);
            box({3, 4.68F, 0}, {3.12F, .32F, 4.1F}, glass, true);
            box({3, 5.11F, 0}, {3.52F, .51F, 4.6F}, shell);
            for (int j = 0; j < 3; ++j)
                box({2, 5.7F, j * .82F}, {.14F, 1.2F + j * .45F, .14F}, plate);
            for (float s : {-1.F, 1.F}) {
                box({-.6F, 2.11F, 4.65F * s}, {18.4F, .5F, .5F}, trim);
                for (float x : {-9.F, 7.7F}) {
                    box({x, 0, s * 3.9F}, {2.7F, 5.4F, 2.1F}, shell);
                    box({x, 0, s * 5}, {1.8F, 4.14F, .34F}, plate);
                    box({x, 1.14F, s * 5.2F}, {1.8F, .64F, .14F}, livery);
                }
                for (float y : {-1.95F, 1.69F}) {
                    box({-.65F, y, 4 * s}, {14, .4F, 2.4F}, plate);
                    box({-.65F, y, 5.22F * s}, {13.8F, .15F, .08F}, trim);
                }
                for (int j = -3; j <= 3; ++j) {
                    float x = 2 * j - .65F;
                    box({x, -2.43F, 3.63F * s}, {1.88F, .78F, 2.5F}, shell);
                    box({x, 1.42F, 4 * s}, {1.05F, .11F, .7F}, glass, true);
                    box({x, 0, 3.04F * s}, {1.8F, .26F, .09F}, glass, true);
                    if (open < 1)
                        box({x, 1.56F * open, 4.81F * s}, {1.95F, 3.14F * (1 - open), .24F}, shell);
                    box({x, -2.84F, 3.63F * s}, {.88F, .1F, .28F}, light, true);
                }
                strut(d, {-8, 1, 3 * s}, {-10, 6, 3 * s}, 1.12F, 2, shell);
                box({-9.5F, 4.62F, 3 * s}, {2.24F, .53F, 1.25F}, trim);
                for (float y : {-1.38F, 1.38F}) {
                    box({-11, y, s * 3}, {3, 2.54F, 3}, shell);
                    box({-12.55F, y, s * 3}, {.34F, 1.91F, 2.4F}, dark);
                    box({-12.78F, y, s * 3}, {.28F, 1.28F, 1.86F}, t.stall ? trim : glass, true);
                }
            }
        } else {
            box({-.7F, 0, 0}, {8.9F, 4.2F, 5}, shell);
            box({-.7F, 2.14F, 0}, {7.7F, .63F, 4}, plate);
            box({-4.8F, 0, 0}, {2.8F, 3, 3.6F}, dark);
            box({0, 1, 0}, {2.8F, .89F, 12}, plate);
            for (float s : {-1.F, 1.F}) {
                box({-1, -.4F, 2.56F * s}, {4.9F, 2.7F, .24F}, dark);
                for (float x : {-3.F, -1.F, 1.F}) {
                    box({x, -.4F, 2.7F * s}, {1.75F, 2.38F, .22F}, shell);
                    box({x, .24F, 2.84F * s}, {1.26F, .42F, .12F}, livery);
                }
                box({2.94F, .13F, s * 2.55F}, {2.3F, .47F, .34F}, trim);
                strut(d, {4, .13F, 2.55F * s}, {4.91F, -1.54F, 2.55F * s}, .32F, .45F, trim);
                for (float x : {-3.5F, 2.8F})
                    box({x, -2.12F, 1.9F * s}, {1.36F, .99F, .87F}, dark);
                box({0, -2.1F, s * (1.65F - open)}, {3, .35F, 1.18F}, plate);
                box({-5, 1.32F, 2 * s}, {2.6F, 2, 1.2F}, plate);
                box({-6.32F, 1.32F, 2 * s}, {.13F, 1.18F, .82F}, glass, true);
                const Vec3 hub{0, 1, 6.35F * s};
                float tilt = t.fan_angle();
                Vec3 up{-std::sin(tilt), std::cos(tilt), 0};
                auto spoke = [&](float a, float r) {
                    return hub + up * (std::cos(a) * r) + Vec3{0, 0, r * std::sin(a)};
                };
                for (int j = 0; j < 8; ++j) {
                    float a = j * .78539816F;
                    strut(d, spoke(a - .393F, 3.15F), spoke(a + .393F, 3.15F), .68F, 1.02F,
                          j % 4 == 2 ? trim : plate);
                    float b = a + s * (t.stall ? 0 : tick * .107F);
                    if (j % 2 == 0)
                        strut(d, hub, spoke(b, 2.85F), .38F, .5F, dark);
                }
                box(hub, {1.24F, 1.28F, 1.28F}, shell);
                box(hub + Vec3{.64F, 0, 0}, {.11F, .59F, .59F}, t.stall ? trim : glass, true);
            }
        }
        if (t.stall)
            pitch_parts(d, first, {}, t.bank());
        transform(d, first, t.position, t.yaw(), {1, 1, 1});
    }
    if (t.stall || t.phase == Transport::wreck || t.hull < 950) {
        for (int i = 0; i < 12; ++i) {
            float f = float((tick + 7 * i) % 84) / 84;
            auto at = t.position + Vec3{-t.direction() * (3 + 7 * f), f * 9, 2 * std::sin(i * 7.F)};
            float r = 1 + 3 * f;
            brick(alpha, at, {r, r, r}, {.16F, .17F, .2F, .62F * (1 - f)});
        }
    }
    if (!t.carrier)
        for (int j = 0; j < 2; ++j) {
            auto top = t.rope(j);
            if (t.phase == Transport::unloading)
                strut(d, top, t.feet[j], .095F, .095F, {.78F, .58F, .3F, 1});
            if (t.riders[j].actor) {
                Defender u;
                u.feet = {top.x, t.riders[j].height, top.z + .22F};
                soldier(d, u, InfantryRole::grunt, friendly);
            }
        }
}
