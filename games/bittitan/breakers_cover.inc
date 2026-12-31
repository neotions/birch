namespace roadside {
// Compression at the seams leaves a rounded lip. Use one hull per course so
// pilot movement doesn't catch on the stitching between adjacent sacks.
void bags(Block &b, float u, float v, float angle, int count) {
    LocalFrame placement{b, u, v, angle};
    constexpr Color webbing{.41F, .335F, .205F};
    constexpr std::array corners{Vec3{-.48F, 0, -.21F}, Vec3{-.36F, 0, -.32F}, Vec3{.36F, 0, -.32F},
                                 Vec3{.48F, 0, -.21F},  Vec3{.48F, 0, .21F},   Vec3{.36F, 0, .32F},
                                 Vec3{-.36F, 0, .32F},  Vec3{-.48F, 0, .21F}};
    b.box(0, -.53F, 0, float(count) * .96F, .61F, .59F, oxide, true);
    for (int tier = 0; tier < 4; ++tier) {
        const int n = count - tier % 2;
        const float y = .08F + .29F * float(tier);
        b.hull(0, y, 0, float(n) * .96F, .29F, .61F);
        for (int i = 0; i < n; ++i) {
            const float x = .96F * (float(i) - float(n - 1) * .5F);
            const Color canvas = mix(webbing, sand, .1F * float((i + tier * 2) % 4));
            const Vec3 base{x, y, (i + tier) % 2 ? .023F : -.023F};
            const auto edge = [&](size_t j, float h, float scale) {
                return base + corners[j] * scale + up * h;
            };
            for (size_t j = 0; j < corners.size(); ++j) {
                const size_t k = (j + 1) % corners.size();
                const auto a = edge(j, .15F, 1.F), c = edge(k, .15F, 1.F);
                b.quad(edge(k, 0.F, .87F), edge(j, 0.F, .87F), a, c, webbing, canvas);
                b.quad(c, a, edge(j, .29F, .88F), edge(k, .29F, .88F), canvas, tint(canvas, 1.15F));
                for (const auto point :
                     {base + up * .31F, edge(k, .29F, .88F), edge(j, .29F, .88F)})
                    b.draw->vertices.push_back({point, up, tint(canvas, 1.15F)});
            }
            b.box(x, y + .126F, base.z, .57F, .037F, .65F, tint(webbing, .76F));
        }
    }
}

void divider(Block &b, float u, float v, float angle, Color paint) {
    LocalFrame placement{b, u, v, angle};
    b.box(0, -.46F, 0, 4.35F, .79F, .83F, steel, true);
    b.box(0, .33F, 0, 4.35F, .78F, .36F, stone, true);
    for (float s : sides) {
        b.bar({s * 1.46F, 1.11F, -.07F}, {s * 1.46F, 1.11F, .07F}, .1F, graphite);
        b.box(0, .67F, s * .191F, 4.33F, .35F, .045F, paint);
        for (int i = -3; i <= 3; ++i) {
            const float x = float(i) * .57F;
            b.bar({x, .705F, s * .216F}, {x + .21F, .985F, s * .216F}, .12F, graphite);
        }
        b.box(s * 1.99F, .74F, 0, .12F, .18F, .45F, foam);
        b.box(s * 1.36F, .05F, 0, .4F, .16F, .84F, graphite);
    }
}

void drums(Block &b, float u, float v, float angle, Color paint) {
    LocalFrame placement{b, u, v, angle};
    for (auto base : {Vec3{-.48F, 0, 0}, Vec3{.48F, 0, .12F}, Vec3{.14F, 0, -.8F}}) {
        b.drum(base - up * .29F, .429F, 1.45F, base.z < 0 ? steel : paint, true);
        for (float h : {.08F, .39F, .81F, 1.11F})
            b.drum(base + up * h, .45F, .05F, graphite);
        b.drum(base + up * .6F, .435F, .13F, enamel);
        b.drum(base + Vec3{.2F, 1.16F, 0}, .085F, .047F, graphite);
    }
}

void spool(Block &b, float u, float v) {
    LocalFrame placement{b, u, v, 0};
    b.hull_drum({0, -.56F, 0}, 1.2F, 2.07F, 16);
    b.drum({0, -.56F, 0}, 1.22F, .75F, rust, false, 16);
    for (int i = 0; i < 10; ++i)
        b.drum({0, .19F + float(i) * .118F, 0}, 1.04F, .108F, graphite, false, 16);
    b.drum({0, 1.36F, 0}, 1.22F, .15F, pump, false, 16);
    b.drum({0, 1.51F, 0}, .33F, .085F, steel);
    b.drum({0, 1.595F, 0}, .23F, .01F, graphite);
    for (int i = 0; i < 8; ++i) {
        const float a = float(i) * .78539816F;
        b.drum({.7F * std::cos(a), 1.51F, .7F * std::sin(a)}, .075F, .045F, iron, false, 6);
    }
}

// Axial rings for the tread, pressed rims and exposed hub on the stripped
// front axle. A rubber strip is missing on the side facing the road.
void wheel(Block &b, float side, float z) {
    const Vec3 hub{side * 1.27F, .58F, z};
    constexpr Color tire{.066F, .058F, .064F};
    const bool stripped = z < 0 && side < 0;
    const auto ring = [&](float radius, float start, float end, Color color) {
        const auto p = [&](int i, float x) {
            const float angle = float(i) * std::numbers::pi_v<float> / 8.F;
            return hub + Vec3{side * x, radius * std::cos(angle), side * radius * std::sin(angle)};
        };
        for (int i = 0; i < 16; ++i) {
            b.quad(p(i, start), p(i + 1, start), p(i + 1, end), p(i, end),
                   i % 2 ? color : tint(color, .74F), color);
            for (auto point : {hub + east * (side * end), p(i, end), p(i + 1, end)})
                b.draw->vertices.push_back({point, east * side, color});
        }
    };
    if (!stripped)
        ring(.75F, -.31F, .23F, tire);
    ring(.46F, -.25F, .25F, stripped ? oxide : steel);
    ring(.32F, .25F, .29F, graphite);
    ring(.18F, .29F, .32F, stripped ? rust : pump);
}

void hauler(Block &b) {
    LocalFrame placement{b, 118.F, 140.F, -8.F};
    // A grounded bogie and a crushed forward cab break up the long approach.
    b.box(0, -.25F, .15F, 1.99F, 1.34F, 6.7F, graphite, true);
    b.box(0, 1.06F, .1F, 2.86F, .36F, 7.12F, rust, true);
    b.box(0, .65F, -3.49F, 3.12F, .48F, .32F, steel, true);
    b.box(0, 1.42F, -2.25F, 2.55F, .51F, 2.38F, pump, true);
    b.box(0, 1.74F, -2.16F, 2.47F, .26F, 2.26F, oxide);
    b.box(0, 1.92F, -1.26F, 2.51F, 1.08F, .28F, graphite, true);
    b.box(.45F, 2.95F, -2.17F, 1.92F, .19F, 2.16F, rust, true);
    for (float s : sides) {
        for (float z : {-2.38F, .94F, 2.56F}) {
            wheel(b, s, z);
            const float radius = z < 0 && s < 0 ? .46F : .75F;
            b.hull(s * 1.27F, .58F - radius, z, .53F, 2.F * radius, 1.76F * radius);
        }
        b.box(s * 1.09F, 1.29F, -3.46F, .28F, .19F, .09F, s < 0 ? graphite : foam);
        b.box(s * 1.12F, 1.23F, 3.71F, .35F, .13F, .09F, vermilion);
        b.box(s * 1.33F, 1.42F, 1.32F, .18F, .36F, 4.5F, steel, true);
        for (float z : {-.69F, .7F, 2.09F, 3.44F})
            b.box(s * 1.29F, 1.41F, z, .19F, .73F, .16F, iron);
        b.bar({s * 1.14F, 1.92F, -3.24F}, {s * 1.14F, s < 0 ? 2.41F : 3.F, -2.79F}, .12F, graphite,
              true);
    }
    for (int i = -4; i <= 4; ++i)
        b.box(float(i) * .16F, 1.29F, -3.46F, .1F, .44F, .06F, graphite);
    // Split roof and a torn panel hanging off the road side.
    b.bar({-.47F, 3.F, -2.8F}, {-1.34F, 2.44F, -2.77F}, .14F, steel, true);
    b.bar({-.48F, 3.F, -1.3F}, {-1.31F, 2.71F, -1.33F}, .17F, steel, true);
    b.box(-1.49F, .62F, -1.F, .14F, 1.1F, 1.16F, oxide, true);
    b.box(-1.58F, 1.28F, -1.F, .07F, .24F, 1.08F, pump);
    b.box(.18F, 1.42F, .85F, 1.8F, .82F, 2.8F, steel, true);
    for (float z : {-.18F, 1.87F})
        b.box(.18F, 1.43F, z, 1.86F, .86F, .14F, pump);
}
} // namespace roadside

void cover(Block &b) {
    using namespace roadside;
    // Survey road, north staging apron and the fork at the wreck.
    divider(b, 147, 87, 14, pump);
    drums(b, 115, 94, 6, rust);
    spool(b, 106, 119);
    hauler(b);
    bags(b, 85, 139, -14, 5);
    divider(b, 131, 101, -68, pump);

    // Leave the centre of the curved approach open for walkers. The short
    // returns cover different angles of the pump pad and its exit.
    divider(b, 62, 180, 82, pump);
    bags(b, 65, 204, 9, 5);
    drums(b, 61, 225, 22, pump);
    bags(b, 91, 225, 46, 4);
    spool(b, 82, 242);

    // Centre crossing, blind corner behind the depot and the upper spur.
    bags(b, 156, 209, 21, 5);
    drums(b, 111, 165, -19, pump);
    divider(b, 133, 228, -74, scrap);
    spool(b, 165, 247);
    drums(b, 114, 260, -12, rust);
    divider(b, 192, 139, 21, scrap);
    bags(b, 236, 159, 56, 4);
    drums(b, 251, 180, -9, scrap);

    // Keep the slipway and the east firing line open.
    divider(b, 268, 211, 76, scrap);
    bags(b, 269, 254, 79, 4);
}
