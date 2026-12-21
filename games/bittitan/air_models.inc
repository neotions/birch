// Included in visuals.cpp's anonymous namespace. Model-space Z points towards the tail.
void orient_airframe(DrawList &d, size_t first, const birch::FlightState &flight) {
    const auto f = birch::flight_frame(flight);
    const auto rotate = [&](Vec3 p) { return f.right * p.x + f.up * p.y - f.forward * p.z; };
    for (auto i = first; i < d.vertices.size(); ++i) {
        auto &v = d.vertices[i];
        v.position = flight.position + rotate(v.position);
        if (v.normal != kEmissiveWorldNormal)
            v.normal = rotate(v.normal);
    }
}

void gunship(DrawList &d, const birch::FlightState &flight, int tick, float health = 1.F) {
    const auto first = d.vertices.size();
    constexpr Color ochre{.97F, .63F, .21F}, panel{.29F, .33F, .34F};
    const Color hull = blend(panel, rubber, std::clamp(.8F - health, 0.F, 1.F));
    brick(d, {0, 0, 0}, {4.16F, 3.22F, 13.6F}, hull);
    brick(d, {0, -.15F, -7.12F}, {3.5F, 2.43F, 2.6F}, iron);
    brick(d, {0, -.28F, -8.53F}, {2.75F, 1.34F, 1.22F}, panel);
    brick(d, {0, 1.12F, -7.3F}, {3.4F, .75F, 1.69F}, rubber);
    brick(d, {0, 1.48F, -7.25F}, {3.5F, .19F, 1.82F}, steel);
    brick(d, {0, -1.53F, -1.F}, {2.81F, .81F, 10.57F}, iron);
    strut(d, {0, 0, 6.1F}, {0, 1.33F, 9.52F}, 2.35F, 1.89F, iron);
    brick(d, {0, 1.71F, 8.58F}, {10.14F, .38F, 2.25F}, hull);
    for (float side : {-1.F, 1.F}) {
        brick(d, {side * .82F, 1.17F, -8.16F}, {1.35F, .37F, .08F}, visor, true);
        brick(d, {side * 1.72F, 1.15F, -7.39F}, {.07F, .34F, 1.31F}, visor, true);
        brick(d, {side * 2.11F, .12F, .24F}, {.18F, .89F, 10.15F}, rubber);
        for (int j = -3; j <= 3; ++j)
            brick(d, {side * 2.22F, .23F, j * 1.44F}, {.1F, .3F, .74F},
                  health < .25F ? signal[2] : visor, true);
        strut(d, {side * 3.75F, 1.57F, 7.72F}, {side * 3.88F, 3.7F, 9.46F}, .51F, 1.32F, hull);
        brick(d, {side * 3.88F, 3.65F, 9.3F}, {.59F, .3F, 1.1F}, ochre);
        brick(d, {side * 4.35F, 1.57F, -.81F}, {7.85F, .64F, 4.35F}, hull);
        brick(d, {side * 10.22F, 1.57F, -.54F}, {5.57F, .48F, 3.12F}, panel);
        brick(d, {side * 12.3F, 1.57F, -.54F}, {.67F, .51F, 3.13F}, ochre);
        brick(d, {side * 12.92F, 1.58F, -.54F}, {.19F, .57F, 3.2F},
              side < 0 ? signal[2] : signal[0], true);
        for (float x : {6.F, 10.F}) {
            const auto hub = Vec3{side * x, .42F, -3.55F};
            brick(d, {side * x, .47F, -1.32F}, {1.45F, 1.62F, 4.F}, iron);
            brick(d, {side * x, .47F, -2.85F}, {1.58F, 1.73F, .25F}, ochre);
            brick(d, {side * x, .47F, .68F}, {1.22F, 1.25F, .32F}, rubber);
            brick(d, {side * x, .47F, .86F}, {.91F, .74F, .1F}, signal[5], true);
            brick(d, hub, {.59F, .59F, .84F}, steel);
            for (int j = 0; j < 2; ++j) {
                float angle = side * tick * .35F + x + j * std::numbers::pi_v<float> * .5F;
                Vec3 blade{1.78F * std::cos(angle), 1.78F * std::sin(angle), 0};
                strut(d, hub - blade, hub + blade, .16F, .21F, rubber);
            }
        }
        for (int j = 0; j < 3; ++j)
            strut(d, {side * 1.97F, -.53F, 1.47F * j - 1.F},
                  {side * (3.13F + .47F * j), -1.17F, 1.47F * j - 1.F}, .44F, .41F, steel);
    }
    orient_airframe(d, first, flight);
}

void gunship_effects(DrawList &d, DrawList &alpha, const Player &p, int tick) {
    const auto axes = birch::flight_frame(p.flight);
    const auto center = p.flight.position;
    if (p.shieldTicks) {
        for (int i = 0; i < 32; ++i) {
            auto pos = [&](int step) {
                float theta = step * std::numbers::pi_v<float> / 16.F;
                return center + axes.transform({14.F * std::cos(theta),
                                                .35F * std::sin(tick * .1F + 2 * theta),
                                                11.F * std::sin(theta)});
            };
            strut(alpha, pos(i), pos(i + 1), .13F, .3F, {.31F, .91F, 1, .65F}, true);
        }
    }
    if (p.flareTicks) {
        float t = 1.F - float(p.flareTicks) / Player::flareDuration;
        for (float s : {-1.F, 1.F})
            for (int k = 0; k < 5; ++k) {
                auto trail = axes.transform({s * (10.F + k), 4.F - k * 2.F, -8.F});
                auto spark = center + axes.right * s * 5.F + trail * t;
                strut(d, spark, spark - trail * .14F, .21F, .21F, {1, .84F, .32F}, true);
            }
    }
}

void aircraft_damage(DrawList &alpha, const Player &p, int tick) {
    const auto fraction = p.hull_fraction();
    if (fraction > .75F)
        return;
    const bool dart = p.chassis == Chassis::aircraft;
    const auto axes = birch::flight_frame(p.flight);
    const int trails = fraction <= .25F ? (dart ? 2 : 3) : 1;
    for (int j = 0; j < trails; ++j) {
        const auto offset = dart ? Vec3{j ? .64F : -.64F, .21F, -2.35F}
                                 : Vec3{j == 2 ? -10.F : (j ? 6.F : -6.F), .45F, -.93F};
        const auto source = p.flight.position + axes.transform(offset);
        for (int k = 0; k < (fraction <= .5F ? 12 : 4); ++k) {
            float t = float((tick + k * 7 + j * 3) % 84) / 84.F;
            auto pos = source - p.velocity * (.78F * t) +
                       Vec3{std::sin(13.F * t) * t, 4.F * t * t, std::cos(17.F * t) * t};
            const float r = (.47F + 1.82F * t) * (dart ? .63F : 1.F);
            bool fire = t < .19F && fraction <= .25F;
            brick(alpha, pos, {r, r, r},
                  fire ? Color{1, .34F, .05F, .86F} : Color{.13F, .14F, .16F, .64F * (1.F - t)},
                  true);
        }
    }
}

void drone_model(DrawList &d, const Drone &u, int tick, float distanceSquared) {
    const auto first = d.vertices.size();
    const float phase = tick * .11F + u.slot * .12F;
    const Color amber = u.team < 0 ? Color{1, .48F + .32F * std::sin(phase), .12F}
                        : u.team ? Color{1, .16F, .06F} : Color{.06F, .68F, 1};
    if (u.hornet) {
        brick(d, {}, {.96F, .61F, 2.58F}, iron);
        if (u.diving)
            brick(d, {0, -.36F, -.4F}, {.8F, .17F, 1.3F}, {1, .76F, .19F}, true);
        brick(d, {0, .15F, -1.28F}, {.67F, .19F, .37F}, amber, true);
        for (float s : {-1.F, 1.F}) {
            strut(d, {s * .29F, 0, -.8F}, {s * 1.83F, .07F, .94F}, .56F, .18F, bone);
            strut(d, {s * 1.14F, 0, .57F}, {s * 1.34F, .63F, 1.22F}, .22F, .25F, iron);
            brick(d, {s * .49F, .08F, .62F}, {.32F, .47F, 1.54F}, rubber);
            strut(d, {s * .49F, .08F, 1.4F}, {s * .49F, .08F, 2.63F + .32F * std::sin(phase)}, .13F,
                  .13F, amber, true);
        }
    } else if (distanceSquared < 115.F * 115.F) {
        brick(d, {}, {.52F, .46F, .47F}, rubber);
        brick(d, {0, 0, -.23F}, {.29F, .23F, .12F}, amber, true);
        // A pulsing band around the underside stays visible from the street
        // even when the front sensor is pointing away.
        brick(d, {0, -.18F, 0}, {.55F, .085F, .51F}, amber, true);
        brick(d, {0, -.235F, 0}, {.21F, .06F, .21F}, {1, .86F, .45F}, true);
        for (float s : {-1.F, 1.F}) {
            brick(d, {s * .27F, 0, .03F}, {.11F, .34F, .39F}, bone);
            strut(d, {s * .3F, .04F, 0}, {s * .57F, .1F + .16F * std::sin(phase * 4.F), .21F},
                  .082F, .056F, amber, true);
        }
    } else {
        brick(d, {}, {.52F, .47F, .52F}, amber, true);
    }
    birch::FlightState f{};
    f.position = u.position;
    f.heading = std::atan2(u.velocity.x, -u.velocity.z);
    f.pitch = std::clamp(u.velocity.y * .028F, -.63F, .63F);
    f.bank = .18F * std::sin(phase * .26F);
    orient_airframe(d, first, f);
}

void relay_model(DrawList &d, const AirRelay &relay) {
    const auto center = AirRelay::location;
    brick(d, center, {4.1F, .15F, 4.1F}, iron);
    Color tint = !relay.remaining ? signal[0] : relay.active() ? signal[3] : signal[2];
    for (int i = 0; i < 32; ++i) {
        auto rim = [&](int step, float r, float y) {
            float phi = step * std::numbers::pi_v<float> / 16.F;
            return center + Vec3{r * std::cos(phi), y, r * std::sin(phi)};
        };
        auto line = [&](float radius, float y, float size) {
            strut(d, rim(i, radius, y), rim(i + 1, radius, y), size, size, tint, true);
        };
        line(AirRelay::triggerRadius, .16F, .13F);
        if (relay.active()) {
            line(AirRelay::radius, .16F, .18F);
            line(AirRelay::radius, AirRelay::height, .15F);
            if (i % 4 == 0)
                strut(d, rim(i, AirRelay::radius, .16F), rim(i, AirRelay::radius, AirRelay::height),
                      .09F, .09F, tint, true);
        }
    }
}
