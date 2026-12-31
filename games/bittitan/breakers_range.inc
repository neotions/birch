// Passive target carriers, recessed into the east backstop. The target faces
// and paint are trim on the solid backing, not actor or damage proxies.
void firing_line(Block &b) {
    for (int bay = 0; bay < 6; ++bay) {
        LocalFrame placement{b, 302.F, 209.F + float(bay) * 11.F, 0.F};
        const auto accent = bay % 2 ? pump : scrap;
        b.box(-.54F, -.45F, 0, .78F, 5.35F, 5.5F, graphite, true);
        b.box(-.12F, .36F, 0, .12F, 3.79F, 5.31F, tint(oxide, .77F));
        for (int i = -3; i <= 3; ++i)
            b.box(-.02F, .44F, .73F * float(i), .1F, 3.6F, .685F, i % 2 ? sand : rust);
        // Grated recovery trough, splash plates, top rail and maintenance lamps.
        b.plane(1.07F, .042F, 0, .95F, 5.46F, graphite);
        for (int i = -10; i <= 10; ++i)
            b.plane(1.07F, .048F, float(i) * .25F, .89F, .1F, steel);
        b.plane(1.68F, .045F, 0, .13F, 5.42F, pump);
        for (float side : sides) {
            b.plane(2.54F, .043F, side * 2.6F, 1.58F, .1F, enamel);
            b.plane(3.25F, .044F, side * 2.33F, .11F, .48F, enamel);
        }
        b.box(.12F, -.35F, 0, .75F, .96F, 5.5F, iron, true);
        b.box(.51F, .35F, 0, .09F, .17F, 5.45F, accent);
        b.box(.19F, 4.09F, 0, .68F, .47F, 5.49F, steel);
        b.box(.55F, 4.24F, 0, .1F, .12F, 5.49F, graphite);
        const auto upright = [&](float end) {
            b.box(.22F, -.36F, end, .54F, 6.53F, .34F, iron, true);
            b.bar({.22F, 4.63F, end}, {2.44F, 6.F, end}, .17F, steel);
        };
        upright(-2.75F);
        if (bay == 5)
            upright(2.75F);
        b.box(.94F, 6.F, 0, 3.94F, .24F, 5.5F, steel, true);
        b.box(2.85F, 5.72F, 0, .22F, .58F, 5.48F, accent);
        b.box(2.35F, 5.89F, 0, .33F, .12F, 2.28F, foam);
        b.bulb({2.35F, 5.82F, 0}, ice, .15F, 5.F);
        b.bar({.25F, 4.68F, -2.7F}, {.25F, 5.87F, 2.7F}, .09F, graphite);
        b.bar({.25F, 5.87F, -2.7F}, {.25F, 4.68F, 2.7F}, .09F, graphite);
        const float z = bay % 2 ? -.68F : .55F;
        const float y = bay % 3 == 1 ? 1.58F : 2.04F;
        b.box(.51F, 4.03F, z, .32F, .51F, 1.12F, accent);
        for (float s : sides)
            b.box(.38F, y + .32F, z + s * .41F, .095F, 3.78F - y, .1F, iron);
        b.box(.42F, y - .85F, z, .095F, 1.64F, 1.34F, graphite);
        b.box(.42F, y + .77F, z, .095F, .57F, .59F, graphite);
        b.box(.48F, y + 1.F, z, .04F, .12F, .39F, accent);
        // Concentric painted scoring rings on the steel plates.
        for (int ring = 0; ring < 4; ++ring) {
            const float r = .54F - float(ring) * .14F;
            const Vec3 center{.475F + float(ring) * .006F, y, z};
            const Color paint = ring == 3 ? vermilion : ring == 1 ? graphite : enamel;
            for (int i = 0; i < 16; ++i) {
                const float angle = float(i) * std::numbers::pi_v<float> / 8.F;
                const auto edge = [&](float a) {
                    return center + Vec3{0, r * std::cos(a), r * std::sin(a)};
                };
                for (auto p : {center, edge(angle), edge(angle + std::numbers::pi_v<float> / 8.F)})
                    b.draw->vertices.push_back({p, east, paint});
            }
        }
        for (int i = 0; i < 6; ++i) {
            const auto seed = hash(unsigned(bay * 7 + i));
            b.panel({.503F, y - .34F + .01F * float(seed % 69),
                     z - .44F + .01F * float((seed >> 8) % 88)},
                    east, .047F, .052F, graphite, steel);
        }
    }
}
