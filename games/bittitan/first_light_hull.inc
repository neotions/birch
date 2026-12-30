// The inhabited cylinder ends at the last terrace, not at the local
// play boundary. Both bulkheads face inwards. Each carries a recessed
// transfer lock, concentric equipment galleries and radial load paths.
constexpr float hullEnd = 336.F;
void bulkhead(Block &b, float side) {
    constexpr int bays = 48;
    const auto normal = east * -side;
    const auto point = [&](int bay, float r, float depth) {
        return ring_city::deck(bay * (4 * turn / bays), side * (hullEnd - depth),
                               ring_city::radius - r);
    };
    const auto plate = [&](int bay, float inner, float outerRadius, float d, Color c,
                           bool solid = false) {
        const int i = side < 0 ? bay : bay + 1, j = side < 0 ? bay + 1 : bay;
        b.quad(point(i, inner, d), point(i, outerRadius, d), point(j, outerRadius, d),
               point(j, inner, d), tint(c, .71F), c, solid);
    };
    const auto band = [&](int bay, float r, float d, float w, Color c) {
        b.bar(point(bay, r, d), point(bay + 1, r, d), w, c);
    };
    const auto accent = side < 0 ? brassEdge : ice;
    for (int i = 0; i < bays; ++i) {
        plate(i, 12, 146, 0, i % 2 ? railBlue : iron, true);
        // Return the outer skin around the cylinder lip.
        b.quad(point(i, 146, 0), point(i + 1, 146, 0), point(i + 1, 146, 9), point(i, 146, 9), iron,
               midnight);
        plate(i, 14, 31, 1, i % 3 ? iron : patina);
        plate(i, 35, 57, 1, i % 4 ? midnight : railBlue);
        plate(i, 64, 100, 1, i % 3 == 0 ? iron : railBlue);
        band(i, 123, 3, 7, patina);
        band(i, 106, 3, 4, opalWhite);
        band(i, 102, 3, 1, accent);
        band(i, 62, 4, 5, midnight);
        band(i, 58, 4, 1.32F, accent);
        band(i, 33, 6, 4.4F, opalWhite);
        band(i, 29, 6, 1.6F, bronze);
        band(i, 17, 8, 3.75F, iron);
        band(i, 14.6F, 8, .86F, ice);
        if (i % 4 == 0) {
            b.bar(point(i, 31, 5), point(i, 127, 2), 5, midnight);
            b.bar(point(i, 34, 8), point(i, 103, 5), 2.1F, opalWhite);
            b.bar(point(i, 66, 8), point(i, 96, 6), .73F, bronze);
            b.bar(point(i, 23, 7), point(i, 35, 7), 3.5F, patina);
        }
        if (i % 4 == 1 || i % 4 == 2) {
            band(i, 46, 3, 5.3F, glass);
            band(i, 46, 5.8F, 1.26F, accent);
            band(i, 87, 3, 3, midnight);
            band(i, 87, 4.7F, .86F, ice);
        }
        if (i % 4 == 2) {
            b.bulb(point(i, 46, 6.5F), accent, 1.44F);
            b.bulb(point(i, 87, 5), ice, 1.26F);
        }
    }
    const Vec3 hub{hullEnd * side, ring_city::axisHeight, 0};
    b.box(hub.x, hub.y - 12.5F, 0, 2, 25, 25, midnight, true);
    for (int j = -3; j <= 3; ++j) {
        const float h = 22.F - 2.F * std::abs(j);
        const auto p = hub + normal * 1.1F + Vec3{0, -h * .5F, j * 3.1F};
        b.panel(p, normal, 2.87F, h, midnight, j % 2 ? iron : stone);
    }
    b.box(hub.x - side * 1.25F, hub.y - 1, 0, 1, 2, 19, bronze);
    b.box(hub.x - side * 2.F, hub.y - .24F, 0, .6F, .48F, 14, accent);
}

// Join the exact two chord ends to the flat transit deck. The east-facing
// observation wall has sealed glazing between its sill and header. The
// rest of the circumference carries continuous opaque plating.
void lower_hull(Block &b) {
    using namespace ring_city;
    for (float s : sides) {
        const float edge = s < 0 ? angle(4) - sector * .5F : angle(24) + sector * .5F;
        const auto crown = deck(edge, 0, radius - radius / std::cos(sector * .5F));
        const Vec3 toe{0, 0, 94 * s};
        const auto frame = [&](float x, float t) { return toe + (crown - toe) * t + east * x; };
        for (int j = -10; j <= 10; ++j) {
            const float l = j * 32.F - 16, r = l + 32;
            const bool window = s > 0 && j >= -4 && j <= 4;
            const auto skin = [&](float lo, float hi, Color c, bool draw = true) {
                const float a = s < 0 ? l : r, d = s < 0 ? r : l;
                b.quad(frame(a, lo), frame(d, lo), frame(d, hi), frame(a, hi), c, tint(c, .7F),
                       true, draw);
            };
            skin(0, .14F, railBlue);
            skin(.14F, .84F, iron, !window);
            skin(.84F, 1.F, midnight);
            for (float t : {.12F, .85F, 1.F})
                b.bar(frame(l, t), frame(r, t), t == 1 ? 3.F : 1.68F, patina);
            for (float t : {.15F, .82F})
                b.bar(frame(l, t), frame(r, t), .46F, brassEdge);
            b.bar(frame(l, 0), frame(l, 1), 2.07F, opalWhite);
            b.bar(frame(l, 0) - north * s, frame(l, 1) - north * s, .67F, bronze);
            if (window)
                continue;
            for (int k = 1; k < 5; ++k) {
                const auto a = frame(l + 1, k * .154F + .063F) - north * (s * .54F);
                b.bar(a, a + east * 30, 2.67F, midnight);
                b.bar(a - north * (1.44F * s), a + east * 30 - north * (1.44F * s), .52F,
                      k == 2 ? ice : stone);
            }
        }
        // The playable district occupies the flat floor between the docks.
        b.box(243.F * s, -5, 0, 186, 5, 188, railBlue, true);
        for (float x : {213.F, 254.F, 295.F}) {
            for (float z : {-66.F, 0.F, 66.F}) {
                const float h = z == 0 ? 15.F : 23.F;
                b.box(x * s, 0, z, 34, h, 49, iron);
                for (int k = 0; k < 4; ++k) {
                    b.box(x * s, 2.2F + k * 3, z, 35, .79F, 50, opalWhite);
                    b.box((x - 17.13F) * s, 3.15F + k * 3, z, .28F, 1.46F, 47, glass);
                }
                b.box(x * s, h, z, 31, 1.4F, 46, patina);
            }
        }
    }
}
