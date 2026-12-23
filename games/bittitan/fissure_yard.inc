// Close-range fittings use the same steelwork as the freight routes. Keep
// paint and fasteners thin. Machinery and overhead frames support impacts.
namespace {
namespace fjord {
void hazard_strip(Block &b, Vec3 start, int count, float spacing) {
    if (!b.draw)
        return;
    for (int i = 0; i < count; ++i) {
        Vec3 p = start + east * (i * spacing);
        const auto skew = Vec3{spacing * .36F, 0, spacing * .81F};
        const auto stripe = east * (.46F * spacing);
        b.quad(p, p + skew, p + skew + stripe, p + stripe, amberGlow, safetyOrange);
    }
}

void service_lane(Block &b, float x, float y, float z, int bays, float halfWidth, Color accent) {
    if (!b.draw)
        return;
    for (int i = 0; i < bays; ++i) {
        const float cx = x + 4.F * (i - .5F * (bays - 1));
        const auto seed = hash(501u + i * 683u);
        for (float side : sides) {
            const float edge = z + side * halfWidth;
            b.plane(cx, y, edge, 3.94F, .94F, navySteel);
            b.plane(cx, y + .012F, edge, 3.6F, .64F, wetSlate);
            for (int j = -5; j <= 5; ++j)
                b.plane(cx + j * .3F, y + .021F, edge, .12F, .6F, concreteDark);
            b.plane(cx, y + .016F, edge - side * .64F, 3.86F, .1F, accent);
            b.plane(cx, y + .01F, edge + side * .47F, 3.94F, .08F, concreteLight);
            if (i % 3 == 0) {
                b.plane(cx, y + .032F, edge - .91F * side, 1.3F, .28F, coal);
                b.plane(cx, y + .035F, edge - .91F * side, 1.F, .16F, accent);
            }
            // Tire wear, chipped border paint and expansion seams raised cleanly above deck.
            for (int j = 0; j < 6; ++j) {
                const float wear = rand01(seed + j * 71);
                b.plane(cx - 1.5F + j * .59F, y + .006F, edge - side * (1.4F + wear * .74F), .75F,
                        .035F + wear * .12F, mix(asphalt, concreteDark, .32F * wear));
            }
        }
        if (i % 2 == 0)
            b.plane(cx - 1.99F, y + .003F, z, .055F, halfWidth * 2, concreteDark);
    }
}

// Overhead sheave supports at each end of the open central span.
void crosshead_frame(Block &b, float x) {
    for (float s : sides) {
        const float z = s * 15.7F;
        b.box(x, midY, z, 3.8F, 2.7F, 2.3F, concreteLight, true);
        b.box(x, midY + 2.7F, z, 2.8F, 16.5F, 1.9F, safetyOrange, true);
        b.box(x, midY + .45F, z, 3.95F, .47F, 2.4F, navySteel);
        b.bar({x, midY + 9.4F, z}, {x, midY + 17.F, s * 7.F}, 1.22F, rustOrange, true);
        for (float f : sides) {
            b.box(x + f * 1.4F, midY + 3, z, .18F, 14.F, 1.2F, rustOrange);
            for (int j = 0; j < 9; ++j)
                b.box(x + f * 1.49F, midY + 4 + j * 1.42F, z, .12F, .24F, 1.35F, gunmetal);
        }
        b.box(x, midY + 6.4F, z - s * .98F, 1.6F, 5, .14F, hullIvory);
        b.box(x, midY + 6.7F, z - s * 1.06F, 1.22F, 4.4F, .06F, navySteel);
        b.bulb({x, midY + 19.9F, z}, beaconRed, .83F, 16, Block::Kind::beacon);
    }
    for (float y : {midY + 15.8F, midY + 18.6F})
        b.box(x, y, 0, 3.1F, .8F, 33.F, safetyOrange, true);
    for (int j = -5; j < 5; ++j) {
        float z = j * 3.F;
        b.bar({x, midY + 16.2F, z}, {x, midY + 18.8F, z + 3}, .67F, gunmetal, true);
        b.box(x, midY + 16.3F, z, .85F, 2.6F, .4F, gunmetal, true);
        if (j % 2 == 0) {
            b.box(x, midY + 15.45F, z, 2.75F, .46F, 1.44F, navySteel);
            b.box(x, midY + 15.39F, z, 2.34F, .22F, .89F, warmWindow);
            b.bulb({x, midY + 14.9F, z}, warmWindow, .55F, 18);
        }
    }
}

void cable_reel(Block &b, Vec3 p, float r, float width) {
    const Vec3 off = east * (width * .5F);
    duct(b, p - off, p + off, r, cableBlack, true, 16, true);
    for (int j = 0; j < 15; ++j) {
        Vec3 a = p - off + east * (width * (j + .2F) / 15);
        duct(b, a, a + east * (width * .035F), r + .045F, gunmetal, false, 16);
    }
    for (float sign : sides) {
        const Vec3 a = p + off * sign;
        duct(b, a, a + east * (sign * .28F), r * 1.18F, safetyOrange, true, 16, true);
        duct(b, a + east * (sign * .3F), a + east * (sign * .42F), r * .87F, navySteel, false, 16,
             true);
        auto hub = a + east * (sign * .47F);
        for (int i = 0; i < 8; ++i) {
            const float angle = i * tau / 8;
            b.bar(hub, hub + Vec3{0, std::cos(angle) * r, std::sin(angle) * r}, .16F, rustOrange);
        }
        duct(b, hub, hub + east * (sign * .34F), r * .32F, hullIvory, true, 10, true);
    }
}

void build_yard(Block &b) {
    service_lane(b, 0, midY + .064F, 0, 62, 11.9F, snowBright);
    service_lane(b, 0, undertrussY + .04F, -9, 58, 3.6F, safetyOrange);
    service_lane(b, 0, shipY + .05F, shipZ, 30, 2.04F, glacierIce);
    service_lane(b, 0, fallsY + .045F, fallsZ, 44, 3.62F, amberGlow);
    service_lane(b, 0, dockY + .07F, 76, 38, 7.4F, amberGlow);
    for (float s : sides) {
        const Color team = s < 0 ? glacierIce : rustOrange;
        service_lane(b, s * 181, midY + .065F, 0, 27, 7.3F, team);
        // Recessed cooling vanes in the inner blast screen. Split the floor
        // markings at the barrier and carry both lines through the open bays.
        b.box(s * 249.17F, midY + .22F, 0, .32F, 11.5F, 16.4F, navySteel, true);
        for (int n = -3; n <= 3; ++n) {
            const float z = n * 2.24F;
            b.box(s * 249.36F, midY + 1.2F, z, .18F, 9.45F, 2.1F, concreteDark);
            b.box(s * 249.47F, midY + 2.5F, z, .14F, 5.8F, 1.7F, coal);
            for (int j = 0; j < 12; ++j)
                b.box(s * 249.55F, midY + 2.7F + j * .46F, z, .24F, .24F, 1.63F, gunmetal);
            b.box(s * 249.5F, midY + 9, z, .26F, 1.12F, 2.1F, team);
            b.box(s * 249.5F, midY + 1.22F, z, .22F, .33F, 2.1F, team);
        }
        for (float f : sides) {
            service_lane(b, s * 265, midY + .055F, f * 16.F, 12, 5.2F, team);
            b.box(s * 249.45F, midY + .12F, f * 8.54F, .54F, 11.8F, .86F, gunmetal, true);
            for (int j = 0; j < 6; ++j)
                b.box(s * 249.76F, midY + .62F + j * 1.76F, f * 8.54F, .18F, .74F, .92F,
                      safetyOrange);
            b.box(s * 246, midY + 10.2F, f * 9.45F, 5.2F, 1.26F, .56F, gunmetal, true);
            b.box(s * 246, midY + 10.04F, f * 9.45F, 4.55F, .28F, .56F, warmWindow);
            b.bulb({s * 246, midY + 9.63F, f * 9.68F}, warmWindow, .84F, 16);
            for (int j = 0; j < 5; ++j) {
                float x = s * (252.F + 7.F * j);
                b.plane(x, midY + .076F, f * 16.F, 3, .19F, hullIvory);
                b.plane(x, midY + .082F, f * 16.48F, 3, .19F, team);
            }
        }
        crosshead_frame(b, s * 57);
        cable_reel(b, {s * 32, midY + 10.25F, s * 6.8F}, 1.88F, 9.8F);
        for (float f : sides) {
            // White ribs and yellow warning paint on each winch's end plate.
            const float x = s * 32 + f * 7.23F;
            b.box(x, midY + .3F, s * 6.8F, .16F, 6.4F, 8.9F, navySteel);
            b.box(x + f * .1F, midY + 1.2F, s * 6.8F, .12F, 4.8F, 6.2F, concreteDark);
            for (int k = 0; k < 12; ++k)
                b.box(x + f * .2F, midY + 1.4F + .36F * k, s * 6.8F, .19F, .17F, 5.6F, gunmetal);
            b.box(x + f * .2F, midY + 6.34F, s * 6.8F, .15F, .28F, 5.5F, amberGlow);
            hazard_strip(b, {x - 1.55F, midY + .08F, s * 6.8F + f * 5.4F}, 6, .54F);
        }
        // Strain reliefs, deck fixings and cable runs in the undertruss.
        for (int i = -7; i <= 7; ++i) {
            const float x = i * 15.F;
            const float z = -9.F + s * 5.05F;
            b.box(x, undertrussY + .1F, z, 9.55F, .68F, .21F, concreteDark);
            b.box(x, undertrussY + 1.65F, z, 5.6F, 1.8F, .23F, concreteDark);
            for (int k = -3; k <= 3; ++k)
                b.box(x + k * .74F, undertrussY + 1.82F, z - s * .14F, .44F, 1.4F, .12F, navySteel);
            for (float f : sides)
                b.box(x + f * 4.5F, undertrussY, z, .46F, 8.4F, .55F, concreteLight, true);
            b.box(x, undertrussY + 7.65F, -9, 1.24F, .7F, 10.5F, navySteel, true);
            b.box(x, undertrussY + 7.52F, -9, .62F, .2F, 4.1F, warmWindow);
            if (s < 0)
                b.bulb({x, undertrussY + 7.3F, -9}, warmWindow, .56F, 13);
        }
        // A split loading portal in each bunker, a colored electrical trunk,
        // equipment drawers and a lit passage around either side of the baffle.
        for (float f : sides) {
            const float z = f * 25.7F;
            for (int k = 0; k < 5; ++k) {
                const float x = s * (253.F + 8.F * k);
                b.box(x, midY, z, 1.28F, 12, 1.76F, concreteWet, true);
                b.bar({x, midY + 7.6F, z}, {x, midY + 11.7F, z - f * 5.6F}, .97F, gunmetal, true);
                b.box(x, midY + 2.2F, z, 1.4F, 1.27F, 1.85F, team);
                b.box(x, midY + 11.1F, f * 13.F, 1.29F, .84F, 24.F, gunmetal, true);
                b.box(x, midY + 10.89F, f * 14.F, .84F, .26F, 7.4F, warmWindow);
                b.bulb({x, midY + 10.65F, f * 14}, warmWindow, .48F, 16.F);
                if (k < 4)
                    gear_rack(b, x + s * 4.F, midY, f * 26.F, f > 0 ? tau * .5F : 0.F, team);
            }
            duct(b, {s * 250, midY + 4.6F, z}, {s * 291, midY + 4.6F, z}, .34F, team, true, 8,
                 true);
            hazard_strip(b, {s * 246 - 3, midY + .09F, f * 12}, 11, .58F);
            // Retroreflective shoulder bars. Clear the two open dive lanes.
            for (int i = 0; i < 13; ++i) {
                float x = s * (5 + i * 9.F);
                if (std::abs(std::abs(x) - 46) < 9 || std::abs(std::abs(x) - 86) < 8)
                    continue;
                b.box(x, midY + .25F, f * 17.1F, 6.1F, .83F, .15F, concreteDark);
                for (int j = -2; j <= 2; ++j)
                    b.box(x + j * .94F, midY + .42F, f * 17.F, .46F, .43F, .08F, hullIvory);
            }
        }
        // Ribbed dry dock frontage and a cable drum at each pen. The rails
        // are outside the east-west heavy route and the broad landing apron.
        const float hx = s * 36.F;
        for (int i = -2; i <= 2; ++i) {
            const float x = hx + i * 6.F;
            b.box(x, dockY + 21.F, 94.52F, 5.86F, 2.2F, .72F, navySteel, true);
            for (int k = -2; k <= 2; ++k)
                b.box(x + k * 1.05F, dockY + 21.48F, 94.92F, .89F, 1.1F, .16F,
                      (i + k) % 3 ? amberGlow : glass);
            b.box(x, dockY + 23.42F, 94.F, 5.96F, .42F, 2.7F, safetyOrange, true);
            b.box(x, dockY + 24.F, 89.F, 4.2F, 1.7F, 6.2F, navySteel, true);
        }
        for (float f : sides) {
            float x = hx + f * 16.2F;
            b.box(x, dockY, 95.1F, 3.F, 17.8F, 1.38F, navySteel, true);
            b.box(x, dockY + 3.1F, 95.85F, 2.35F, 12.5F, .22F, safetyOrange);
            for (int k = 0; k < 8; ++k)
                b.box(x, dockY + 4 + k * 1.4F, 96.F, 2.49F, .24F, .23F, gunmetal);
            duct(b, {x + 1.72F, dockY, 95.F}, {x + 1.72F, dockY + 17.9F, 95.F}, .36F, concreteLight,
                 true, 10, true);
        }
        cable_reel(b, {s * 20, dockY + 1.76F, 98.F}, 1.45F, 4.25F);
        hazard_strip(b, {hx - 12, dockY + .1F, 94.F}, 28, .87F);
        // Life support cabinets and inset wall panels break up the rescue deck.
        for (int k = -5; k < 5; ++k) {
            float x = (k + .5F) * 11.5F;
            float z = shipZ + s * 7.56F;
            b.box(x, shipY + .2F, z, 9.75F, 6.95F, .34F, navySteel, true);
            b.box(x, shipY + 2, z - s * .21F, 9.35F, 3.5F, .16F, k < 0 ? hullIvory : gunmetal);
            b.box(x, shipY + 4.78F, z - s * .35F, 9.36F, .54F, .18F,
                  k < 0 ? glacierDeep : safetyOrange);
            for (int j = -2; j <= 2; ++j)
                b.box(x + j * 1.8F, shipY + 5.8F, z - s * .24F, 1.48F, .67F, .13F, glass);
            b.bar({x - 4.78F, shipY + 5.7F, z}, {x - 4.78F, shipY + 7.95F, shipZ + s * 4.15F}, .47F,
                  concreteDark, true);
            if (k < 0) {
                b.box(x, shipY + 2.28F, z - s * .4F, .53F, 2.2F, .18F, rustOrange);
                b.box(x, shipY + 3.08F, z - s * .4F, 2.2F, .53F, .19F, rustOrange);
            }
        }
    }
    // Banded concrete bulkheads and sluice inspection panels behind the falls.
    for (int i = -6; i <= 6; ++i) {
        const float x = i * 14.F;
        b.box(x, fallsY, -70.8F, 1.4F, 6.5F, 1.15F, concreteWet, true);
        b.box(x, fallsY + 6, -66, 1.22F, .5F, 10.5F, concreteWet, true);
        b.box(x, fallsY + 1.26F, -70.1F, 1.44F, .57F, .14F, safetyOrange);
        b.bar({x, fallsY + 4.8F, -70.15F}, {x, fallsY + 6.0F, -68.4F}, .48F, navySteel, true);
        if (i < 6) {
            b.box(x + 7, fallsY + .34F, -70.9F, 10.8F, 3.85F, .48F, navySteel, true);
            for (int k = -3; k <= 3; ++k)
                b.box(x + 7 + k * 1.42F, fallsY + .76F, -70.56F, 1.24F, 2.98F, .3F, gunmetal);
            b.box(x + 7, fallsY + 3.93F, -70.56F, 10.F, .16F, .22F, glacierIce);
        }
    }
}
} // namespace fjord
} // namespace
