// The rear waveguide, the lower trunk of the dish and two outer trusses carry
// the switching deck. All four descents use a continuous, traversable slope.
namespace exchange_deck {

constexpr float pierY = -1.2F, canopyY = -2.25F;
constexpr Color saltSteel{.37F, .47F, .48F}, midnight{.063F, .108F, .123F};

void handrail(Block &b, Vec3 from, Vec3 to, int bays, Color paint) {
    b.bar(from + up * .91F, to + up * .91F, .108F, paint, true);
    b.bar(from + up * .45F, to + up * .45F, .062F, iron, true);
    if (!b.draw)
        return;
    for (int i = 0; i <= bays; ++i) {
        const auto p = from + (to - from) * (float(i) / float(bays));
        b.box(p.x, p.y - .09F, p.z, .115F, 1.01F, .115F, graphite);
        b.box(p.x, p.y + .67F, p.z, .136F, .16F, .136F, powder);
        if (i % 3 == 0)
            b.bulb(p + up, warmWork, .104F, 0.F);
    }
}

void descent(Block &b, float x, float width, float start, float end, Color paint) {
    const auto at = [&](float t, float dx) {
        return Vec3{x + dx, std::lerp(pierY, exchangeY, t), std::lerp(start, end, t)};
    };
    const auto drop = up * .32F;
    const float w = width * .5F;
    const auto a = at(0, -w), d = at(0, w), c = at(1, w), e = at(1, -w);
    b.quad(e, c, d, a, graphite, iron, true);
    b.quad(e - drop, a - drop, d - drop, c - drop, coal, coal, true);
    b.quad(a - drop, e - drop, e, a, coal, iron, true);
    b.quad(c - drop, d - drop, d, c, coal, iron, true);
    for (float s : sides) {
        handrail(b, at(0, s * (w - .1F)), at(1, s * (w - .1F)), 9, paint);
        if (!b.draw)
            continue;
        const auto edge = [&](float t) { return at(t, s * (w - .09F)); };
        b.bar(edge(0) - up * .12F, edge(1) - up * .12F, .26F, oxideRed);
        b.bar(edge(0) - up * .36F, edge(1) - up * .36F, .16F, graphite);
        b.bar(at(0, s * (w - .32F)), at(1, s * (w - .32F)), .065F, paint);
    }
    if (!b.draw)
        return;

    // Narrow strips give the stairs a readable rhythm at oblique angles
    // without introducing individual ledges into the capsule sweep.
    constexpr int steps = 36;
    for (int i = 0; i < steps; ++i) {
        const auto step = [&](float fraction, float dx) {
            return at((float(i) + fraction) / steps, dx) + up * .018F;
        };
        const float edge = w - .4F;
        const auto paintStep = i % 6 ? saltSteel : powder;
        b.quad(step(.87F, -edge), step(.87F, edge), step(.33F, edge), step(.33F, -edge), iron,
               paintStep);
        if (i % 6 == 0) {
            const Vec3 sill = step(.35F, 0.F) - up * .47F;
            b.bar(sill - east * w, sill + east * w, .25F, iron);
        }
    }
}

// Box trusses carry the cantilever back to the cliff anchors and the dish
// pedestal. Keep their lowest members below the open shooting surface.
void trusses(Block &b, float s) {
    const auto beam = [&](Vec3 a, Vec3 d, int bays) {
        constexpr Vec3 depth{0.F, 1.55F, 0.F};
        b.bar(a, d, .43F, graphite);
        b.bar(a - depth, d - depth, .32F, oxideRed);
        for (int i = 0; i < bays; ++i) {
            const auto p = a + (d - a) * (float(i) / float(bays));
            const auto q = a + (d - a) * (float(i + 1) / float(bays));
            b.bar(p, p - depth, .18F, coal);
            b.bar(i % 2 ? p : p - depth, i % 2 ? q - depth : q, .17F, saltSteel);
        }
    };
    constexpr float beamY = exchangeY - .75F;
    for (float z : {38.65F, 49.48F})
        beam({0.F, beamY, z}, {s * 23.2F, beamY, z}, 10);
    for (float x : {6.13F, 16.F, 23.17F}) {
        const Vec3 anchor{s * x, -16.8F, 16.7F};
        const Vec3 tip{s * x, beamY, 49.48F};
        b.bar(anchor, tip, .56F, graphite);
        b.bar(anchor + up * 6.4F, {anchor.x, beamY, 38.65F}, .45F, oxideRed);
        b.bar({anchor.x, beamY, 38.65F}, tip, .35F, iron);
        b.bar({anchor.x, beamY, 38.65F}, anchor + (tip - anchor) * .67F, .32F, iron);
    }
    b.bar({s * 1.8F, -12.7F, 34.F}, {s * 6.13F, beamY, 49.48F}, .74F, graphite);
    for (float t : sides) {
        const float x = 22.05F * s + 1.12F * t;
        beam({x, pierY - .69F, 24.47F}, {x, beamY, 38.F}, 7);
        b.bar({x, pierY - .69F, 24.47F}, {x, -8.6F, 17.4F}, .29F, oxideRed);
    }
}

void landings(Block &b, float s) {
    const float x = s * 14.8F;
    // Leave sockets for the inboard flights so the lower floor cannot form
    // a second, tapering corridor underneath either ramp.
    b.box(x, exchangeY - .60F, 44.F, 18.4F, .60F, 12.F, iron, true);
    descent(b, s * 22.05F, 3.4F, 24.5F, 38.F, safety);
    descent(b, s * 4.1F, 3.F, 32.F, 45.F, cryoCyan);
    handrail(b, {23.87F * s, exchangeY, 38.F}, {23.87F * s, exchangeY, 49.86F}, 7, safety);
    handrail(b, {23.87F * s, exchangeY, 49.86F}, {6.4F * s, exchangeY, 49.86F}, 9, safety);
    handrail(b, {20.32F * s, exchangeY, 38.14F}, {5.6F * s, exchangeY, 38.14F}, 8, graphite);
    if (!b.draw)
        return;
    trusses(b, s);
    b.box(x, exchangeY - .52F, 50.F, 18.4F, .36F, .19F, oxideRed);
    b.box(x, exchangeY - .22F, 50.11F, 18.F, .08F, .054F, safety);
    for (int i = 0; i < 12; ++i) {
        const float u = (6.40F + 1.52F * float(i)) * s;
        for (int j = 0; j < 8; ++j) {
            const float z = 38.75F + 1.5F * float(j);
            const auto paint = i < 5 ? graphite : asphalt;
            const float gain = .81F + .036F * float(hash(unsigned(i + j * 17)) % 8);
            b.plane(u, exchangeY + .012F, z, 1.47F, 1.45F, tint(paint, gain));
        }
        for (float z : {38.43F, 49.52F})
            b.plane(u, exchangeY + .026F, z, 1.41F, .109F, safety);
        for (int j = -2; j <= 2; ++j)
            b.plane(u + .24F * float(j), exchangeY + .025F, 49.06F, .14F, .44F, iron);
    }
    // Straight landing strips change to a diagonal as the route bends around
    // the fin stacks. Match the fork in the actual walking path.
    for (float t : sides) {
        const Vec3 outer{22.05F * s + t * 1.31F, exchangeY + .015F, 38.F};
        const Vec3 bend{16.F * s, outer.y, 41.F + t * .77F};
        const Vec3 exit{10.F * s, outer.y, 47.F + t * .77F};
        b.bar(outer, outer + north * 2.19F, .06F, safety);
        b.bar({20.25F * s, bend.y, bend.z}, bend, .066F, saltSteel);
        b.bar(bend, exit, .066F, saltSteel);
        b.bar(exit, {5.61F * s, exit.y, exit.z}, .066F, cryoCyan);
    }
    for (float u : {7.3F, 15.1F, 22.5F})
        b.bulb({u * s, exchangeY - .27F, 50.19F}, vermilion, .16F, 0.F, Block::Kind::beacon);
}

// The narrow throat between the downlink switch and the intercooler makes the
// outside run bend. A second pilot can slip behind the switch along the railing.
void switching_yard(Block &b, float s) {
    const Color accent = s < 0.F ? cryoCyan : telemetryAmber;
    const float x = s * 18.9F;
    constexpr float z = 45.65F;
    b.box(x, exchangeY, z, 1.52F, 3.66F, 6.12F, graphite, true);
    for (float t : sides) {
        const auto normal = east * t;
        const Facade cabinet{b, {x + t * .76F, exchangeY, z}, normal, 6.12F};
        cabinet.relief(0.F, .22F, 5.93F, 3.2F, .047F, petroleum);
        for (int i = -2; i <= 2; ++i) {
            const float u = float(i) * 1.14F;
            cabinet.pane(u, .42F, 1.06F, 2.75F, .06F, coal, saltSteel);
            cabinet.pane(u, .67F, .92F, .81F, .069F, midnight, graphite);
            for (int j = 0; j < 5; ++j)
                cabinet.pane(u, .78F + float(j) * .13F, .86F, .055F, .081F, iron, saltSteel);
            cabinet.pane(u, 2.25F, 1.05F, .48F, .075F, oxideRed, safety);
            cabinet.pane(u, 2.37F, .75F, .27F, .088F, coal, midnight);
            cabinet.pane(u, 2.46F, .39F, .074F, .10F, accent, powder);
            cabinet.relief(u + .31F, 1.65F, .066F, .39F, .116F, graphite);
        }
        b.glow(cabinet.at(0.F, .32F, .067F), normal, 5.87F, .065F, accent);
        b.box(x, exchangeY + .1F, z + t * 2.83F, 1.74F, 3.57F, .28F, oxideRed);
        const Facade end{b, {x, exchangeY, z + t * 3.06F}, north * t, 1.52F};
        end.pane(0.F, .32F, 1.16F, 3.26F, .022F, iron, petroleum);
        end.pane(0.F, .62F, .83F, 2.68F, .045F, midnight, coal);
        for (int j = 0; j < 4; ++j)
            end.pane(0.F, 1.64F + float(j) * .36F, .72F, .25F, .067F, copperBus, powder);
        b.glow(end.at(0.F, 1.18F, .068F), north * t, .59F, .113F, accent);
        b.bulb(end.at(0.F, 3.23F, .12F), warmWork, .127F, 6.8F);
    }
    // The discharge side is high cover. The return side is a lower, vaultable
    // compressor feeding a pair of copper pressure lines under the deck.
    const float hx = s * 10.7F;
    b.box(hx, exchangeY, 40.41F, 4.49F, 1.35F, 3.09F, iron, true);
    for (float t : sides) {
        const float px = hx + t * 1.04F;
        b.drum({px, exchangeY + 1.35F, 40.41F}, .88F, t * s > 0.F ? 1.65F : .29F, petroleum, true,
               12);
        if (!b.draw)
            continue;
        const float top = exchangeY + (t * s > 0.F ? 3.F : 1.64F);
        b.drum({px, top - .16F, 40.41F}, .922F, .15F, safety);
        b.drum({px, top, 40.41F}, .79F, .06F, midnight);
        for (int k = 0; k < 4; ++k) {
            const float a = float(k) * (std::numbers::pi_v<float> / 4.F);
            const Vec3 ray{.78F * std::cos(a), 0, .78F * std::sin(a)};
            const Vec3 hub{px, top + .069F, 40.41F};
            b.bar(hub - ray, hub + ray, .072F, saltSteel);
        }
        b.bar({px, exchangeY + .74F, 41.91F}, {px, exchangeY + .74F, 42.13F}, .2F, copperBus);
        b.bar({px, exchangeY + .74F, 42.13F}, {px, exchangeY, 42.13F}, .2F, copperBus);
        b.box(px, exchangeY, 42.13F, .34F, .13F, .34F, coal);
        b.glow({px, exchangeY + 1.13F, 41.98F}, north, 1.51F, .092F, accent);
    }
    flight_case(b, {s * 14.58F, exchangeY, 47.86F}, 2.85F, 1.21F, 1.72F, oxideRed);
    flight_case(b, {s * 21.86F, exchangeY, 47.19F}, 1.97F, 1.11F, 1.54F, petroleum);
}

void waveguide(Block &b) {
    // Close the sides of both ramp pockets down to deck level. Without the
    // cheeks a pilot could walk through a narrowing gap into the gorge.
    b.box(0.F, exchangeY - .6F, 41.5F, 5.2F, .6F, 7.F, iron, true);
    const float top = std::lerp(pierY, exchangeY, 6.F / 13.F) - .32F;
    for (float s : sides) {
        for (float x : {2.6F, 5.6F}) {
            const Vec3 f{x * s, exchangeY - .6F, 38.F};
            const Vec3 h{x * s, top, 38.F};
            const Vec3 d{x * s, exchangeY - .32F, 45.F};
            const Vec3 end{x * s, exchangeY - .6F, 45.F};
            if ((x > 3.F) == (s > 0.F))
                b.quad(f, h, d, end, midnight, iron, true);
            else
                b.quad(end, d, h, f, midnight, iron, true);
        }
    }

    // The return trunk hooks directly into the rear face of the reflector
    // pedestal at z=35.27. The two bends are visible when looking up the stairs.
    b.box(0.F, exchangeY, 38.97F, 5.2F, 1.69F, 1.94F, graphite, true);
    b.box(0.F, exchangeY + 1.69F, 39.25F, 3.63F, 3.89F, 2.15F, petroleum, true);
    b.box(0.F, -1.74F, 36.73F, 3.63F, .82F, 2.92F, graphite, true);
    if (!b.draw)
        return;
    for (float s : sides) {
        for (int k = 0; k < 3; ++k) {
            const float x = s * (.37F + float(k) * .54F);
            const float y = -.88F + .13F * float(k);
            b.bar({x, y, 35.25F}, {x, y, 40.38F}, .23F, copperBus);
            b.bar({x, y, 40.38F}, {x, y - .43F, 40.81F}, .23F, copperBus);
            b.bar({x, y - .43F, 40.81F}, {x, -4.73F, 40.81F}, .23F, copperBus);
            b.bar({x, -4.72F, 40.81F}, {x, -4.72F, 40.29F}, .23F, copperBus);
            b.bar({x, -3.98F, 40.81F}, {x, -3.71F, 40.81F}, .28F, powder);
        }
        const Facade flank{b, {1.815F * s, -4.81F, 39.25F}, east * s, 2.15F};
        flank.pane(0.F, .15F, 1.96F, 3.5F, .023F, coal, midnight);
        for (int k = 0; k < 8; ++k)
            flank.pane(0.F, .35F + float(k) * .39F, 1.87F, .18F, .044F, iron, saltSteel);
        b.bulb(flank.at(0.F, 3.39F, .16F), cryoCyan, .16F, 6.F);
    }
    for (float z : {35.51F, 37.21F, 39.3F})
        b.box(0.F, -1.91F, z, 3.81F, 1.47F, .19F, iron);
    for (float y : {-4.45F, -2.54F, -1.42F})
        b.box(0.F, y, 40.68F, 3.69F, .19F, .64F, graphite);
    b.glow({0.F, -2.45F, 41.025F}, north, 3.16F, .073F, cryoCyan);
    b.bulb({0, -3.38F, 41.06F}, telemetryAmber, .15F, 7.8F);
}

void ventilator(Block &b, Vec3 p, Vec3 face) {
    const auto spoke = [&](float angle) {
        return cross(face, up) * std::cos(angle) + up * std::sin(angle);
    };
    constexpr float step = std::numbers::pi_v<float> / 10.F;
    for (int i = 0; i < 20; ++i) {
        const float angle = step * float(i);
        const Vec3 a = spoke(angle), d = spoke(angle + step);
        b.bar(p + a * 1.31F, p + d * 1.31F, .13F, iron);
        b.bar(p + a * 1.18F, p + d * 1.18F, .054F, i % 5 ? saltSteel : safety);
        if (i % 2 == 0) {
            const Vec3 root = p + face * .038F;
            b.quad(root + spoke(angle - step) * .22F, root + a * .22F, p + d * 1.14F, p + a * 1.14F,
                   petroleum, saltSteel);
        }
        if (i % 5 == 0)
            b.bar(p + face * .11F, p + a * 1.3F + face * .11F, .084F, coal);
    }
    b.bulb(p + face * .18F, telemetryAmber, .19F, 4.4F);
}

void relay(Block &b) {
    // The dry bay lets the two return stairs meet behind the dish. The low
    // approach sills make a second vault possible onto the flat canopy.
    b.box(0.F, exchangeY - .60F, 47.5F, 11.2F, .60F, 5.F, iron, true);
    b.box(0.F, canopyY - .35F, 47.25F, 13.F, .35F, 5.5F, petroleum, true);
    b.box(0.F, exchangeY, 49.34F, 4.F, canopyY - exchangeY - .35F, 1.32F, graphite, true);
    b.box(0.F, exchangeY, 45.36F, 3.28F, 1.19F, 1.34F, iron, true);
    for (float s : sides) {
        const auto accent = s < 0.F ? cryoCyan : telemetryAmber;
        for (float z : {44.98F, 49.57F}) {
            b.box(s * 6.12F, exchangeY, z, .56F, 3.9F, .56F, petroleum, true);
            b.box(s * 6.12F, exchangeY, z, .65F, .84F, .65F, oxideRed);
            b.box(s * 6.12F, exchangeY + .81F, z, .66F, .11F, .66F, powder);
            b.glow({s * 6.414F, -4.22F, z}, east * s, .16F, 1.74F, accent);
            b.bar({s * 6.12F, -3.64F, z}, {s * 5.01F, -2.58F, z}, .25F, iron);
        }
        handrail(b, {s * 2.F, exchangeY, 49.86F}, {s * 6.4F, exchangeY, 49.86F}, 3, graphite);
        flight_case(b, {s * 7.98F, exchangeY, 48.97F}, 2.36F, 1.66F, 1.43F, petroleum);
        b.box(s * 6.23F, canopyY - .61F, 47.25F, .56F, .61F, 5.54F, oxideRed);
        b.glow({s * 6.53F, canopyY - .29F, 47.25F}, east * s, 5.14F, .108F, accent);
        b.bulb({s * 5.88F, -3.04F, 47.F}, warmWork, .19F, 7.1F);
    }
    if (!b.draw)
        return;
    // Ventilator grille on both sides of the heat exchanger. The rear face
    // is a large enough landmark to read from the upper gondola and gorge.
    for (float s : sides) {
        const Vec3 face = north * s;
        const Vec3 p{0.F, exchangeY + 1.92F, 49.34F + .67F * s};
        b.panel(p - up * 1.66F, face, 3.53F, 3.32F, obsidian, midnight);
        ventilator(b, p + face * .09F, face);
        for (float t : sides) {
            const Vec3 light = p + east * (t * 1.77F) + face * .04F;
            b.glow(light, face, .089F, 2.86F, cryoCyan);
        }
        b.box(0.F, canopyY - .49F, 47.25F + s * 2.71F, 12.4F, .43F, .18F, graphite);
        b.glow({0.F, canopyY - .27F, 47.25F + s * 2.83F}, face, 10.88F, .093F, warmWork);
        const Facade console{b, {0.F, exchangeY, 45.36F + s * .67F}, face, 3.28F};
        console.pane(0.F, .105F, 3.12F, .95F, .019F, coal, midnight);
        for (int k = -2; k <= 2; ++k) {
            const float u = .61F * float(k);
            console.pane(u, .22F, .54F, .71F, .033F, iron, saltSteel);
            console.pane(u, .31F, .38F, .32F, .053F, coal, midnight);
            b.glow(console.at(u, .81F, .066F), face, .35F, .077F,
                   k == 1 ? telemetryAmber : cryoCyan);
        }
    }
    for (int i = -4; i <= 4; ++i) {
        const float x = 1.22F * float(i);
        b.plane(x, exchangeY + .011F, 47.5F, 1.16F, 4.85F, graphite);
        b.plane(x, canopyY + .011F, 47.25F, 1.16F, 5.38F, iron);
        for (float s : sides) {
            b.plane(x, exchangeY + .026F, 47.F + .77F * s, 1.14F, .08F, cryoCyan);
            b.plane(x, canopyY + .027F, 47.25F + 2.51F * s, 1.14F, .13F, powder);
            b.box(x, canopyY - .48F, 47.27F + s * 1.16F, .25F, .17F, 2.34F, iron);
        }
    }
    b.box(0, exchangeY - .52F, 50.F, 11.2F, .36F, .19F, oxideRed);
    b.bulb({0.F, canopyY - .53F, 46.88F}, warmWork, .21F, 7.F);
}

} // namespace exchange_deck

void build_underpass(Block &b) {
    for (float s : sides) {
        exchange_deck::landings(b, s);
        exchange_deck::switching_yard(b, s);
    }
    exchange_deck::waveguide(b);
    exchange_deck::relay(b);
}
