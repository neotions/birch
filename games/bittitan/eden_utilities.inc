// The Iceworks is a covered through-route. Its two cold stores carry on
// through the roof, so the same landmark is legible from the valley and
// from a pilot's position amongst the pumps.
void cold_store(Block &b, Vec3 foot, float height) {
    b.drum(foot, 10.3F, 1.6F, iron, true, 24);
    b.drum(raised(foot, 1.6F), 9.8F, height - 1.6F, milk, true, 24);
    for (float h : {.13F, .39F, .82F, .953F})
        b.drum(raised(foot, h * height), 9.89F, .24F, stone, false, 24);
    b.drum(raised(foot, .63F * height), 9.96F, 5.7F, navy, false, 24);
    b.drum(raised(foot, .63F * height - .37F), 9.97F, .38F, pool, false, 24);
    auto roof = raised(foot, height);
    b.drum(roof, 9.96F, .6F, iron, true, 24);
    b.drum(raised(roof, .6F), 5.5F, 1.3F, porcelain, true, 16);
    b.drum(raised(roof, 1.9F), 3.6F, .55F, navy, false, 16);
    for (int j = 0; j < 24; ++j) {
        Vec3 n = spoke(circle * j / 24);
        auto a = raised(roof, .6F) + n * 9.62F;
        auto c = raised(roof, .6F) + spoke(circle * (j + 1) / 24) * 9.62F;
        railing(b, a, c, 1, 1.65F);
        if (j % 3 == 0) {
            auto toe = foot + n * 9.9F;
            b.bar(raised(toe, .9F), raised(toe, 4.4F), .84F, stone);
            b.bar(raised(toe, 4.4F), raised(toe, height - .6F), .11F, chalk);
            b.bulb(raised(a, 1.74F), amber, .56F, 6, Block::Kind::beacon);
        }
    }
    for (float s : {-1.F, 1.F}) {
        Vec3 mast = roof + east * (s * 1.86F);
        b.drum(raised(mast, 2.38F), .44F, 5, stone, false, 8);
        b.drum(raised(mast, 7.38F), .45F, .96F, amber, false, 8);
        b.bulb(raised(mast, 8.38F), vermilion, .94F, 10, Block::Kind::beacon);
    }
}

void iceworks(Block &b, Block &windows, eden::Building site) {
    const Vec3 center{site.x, site.base, site.z};
    const auto [x, y, z] = center;
    const float w = site.w, d = site.d;
    Room hall{b, x, y, z};
    b.plane(x, y + .085F, z, w, d, iron);
    b.plane(x, y + .092F, z, w, 14, asphalt);
    b.plane(x, y + .099F, z, 14, d, asphalt);
    for (int i = 0; i < 12; ++i)
        band(b, raised(center, .115F), 9.65F, 10.2F, i * circle / 12, (i + .89F) * circle / 12, ice,
             4);
    band(b, raised(center, .11F), 10.5F, 10.77F, 0, circle, porcelain, 48);
    for (float s : {-1.F, 1.F}) {
        // Glass clerestory between the two lower loading roofs. The sloped
        // panels have separate collision faces above and below the rafters.
        hall.box(21 * s, 15.5F, 0, 20, 1, 52, milk, true);
        Vec3 a = center + Vec3{s * 11, 16.5F, -25}, c = center + Vec3{s * 5, 20, -25};
        Vec3 span = north * 50;
        if (s < 0)
            std::swap(a, c);
        b.quad(a, c, c + span, a + span, porcelain, milk, true);
        b.quad(a - up, a - up + span, c - up + span, c - up, navy, iron, true);
        for (int i = -3; i <= 3; ++i) {
            float v = 7.8F * i;
            Vec3 tee = center + Vec3{s * 10.9F, 15.3F, v}, knee = center + Vec3{s * 5, 18.7F, v};
            b.bar(tee, knee, .62F, porcelain);
            b.bar(knee, raised(center, 18.7F) + north * v, .62F, porcelain);
            b.bar(tee, tee + east * (s * 18), .5F, stone);
            b.bar(knee - up * .38F, tee - up * .38F, .16F, ice);
        }
        hall.box(11 * s, 15.5F, 0, .52F, 1.1F, 50, navy, true);
        hall.box(5 * s, 18.75F, 0, .56F, 1.31F, 50, milk, true);
        for (float t : {-1.F, 1.F}) {
            Vec3 gable = center + north * (t * 25);
            pane(b, gable + Vec3{s * 11, 15.5F, 0}, gable + Vec3{s * 5, 15.5F, 0},
                 gable + Vec3{s * 5, 20, 0}, gable + Vec3{s * 11, 16.5F, 0}, porcelain);
        }
        // A daylight ribbon wraps the four corners. Reinforced frames,
        // side sills and lintels make the doors read from a distance.
        for (bool end : {false, true}) {
            float extent = end ? 31.F : 25.F;
            auto out = (end ? north : east) * s, along = end ? east : north;
            auto door = center + out * (end ? 25.F : 31.F);
            auto piece = [&](float u, float v, float len, float rise, float depth, Color col,
                             bool solid = false) {
                auto p = door + along * u;
                b.box(p.x, y + v, p.z, end ? len : depth, rise, end ? depth : len, col, solid);
            };
            piece(0, 14, 18, 1.6F, 1.5F, navy, true);
            piece(0, 14, 18, .36F, 2.5F, ice);
            piece(0, 15.33F, 20, .7F, 3.2F, porcelain);
            b.bulb(raised(door, 13.86F), ice, .91F, 17);
            for (float t : {-1.F, 1.F}) {
                float length = extent - 9, mid = t * (extent + 9) / 2;
                piece(mid, 0, length, 7.4F, 1, milk, true);
                piece(mid, .15F, length, 1.41F, 1.48F, navy);
                piece(mid, 7.03F, length, .38F, 1.6F, stone);
                piece(mid, 11.2F, length, 4.3F, 1, milk, true);
                piece(mid, 11.2F, length, .61F, 2, navy);
                piece(mid, 14.4F, length, .86F, 1.21F, navy);
                auto p = raised(door + along * (9 * t), 7.4F), q = p + along * (length * t);
                pane(windows, p, q, raised(q, 3.8F), raised(p, 3.8F), {.07F, .31F, .47F, .76F});
                for (int j = 0; j <= 5; ++j)
                    piece(t * (9 + length * j / 5), 7.4F, .26F, 3.8F, .51F, iron);
                piece(9 * t, 0, 1.73F, 15.8F, 2.8F, navy, true);
                piece(9 * t, 1.5F, 1.12F, 12.5F, 3.03F, pool);
                piece(9 * t, 1.7F, .22F, 11.47F, 3.12F, ice);
                piece(9 * t, 0, 2.24F, 1.53F, 3.27F, amber, true);
                b.bar(raised(door + along * (t * 8.65F), 12),
                      raised(door + along * (t * 6.66F), 14.7F), .83F, milk, true);
            }
        }
        cold_store(b, center + Vec3{20.9F * s, 16.5F, -9}, s < 0 ? 42.F : 35.F);
        // A pair of polished feed lines roll over the south facade and
        // split through the wall to the lower centrifugal pumps.
        for (float k : {-1.F, 1.F}) {
            float u = s * 20.9F + k * 1.32F;
            std::array<Vec3, 8> pipe{{{u, 37, -1},
                                      {u, 37, 4},
                                      {u, 35, 6},
                                      {u, 21, 6},
                                      {u, 19, 8},
                                      {u, 19, 25},
                                      {u, 17, 27},
                                      {u, 0, 27}}};
            for (size_t i = 1; i < pipe.size(); ++i)
                duct(b, center + pipe[i - 1], center + pipe[i], 1.04F, i % 2 ? stone : porcelain,
                     true);
            for (float v : {1.6F, 6.2F, 13.5F})
                b.drum(center + Vec3{u, v, 27}, 1.24F, .68F, amber, false, 8);
            hall.box(u, 0, 27, 2.55F, 1.57F, 2.84F, iron, true);
        }
        // Walkable inspection deck. Two staircases enter from the lateral
        // approaches, retaining a full-height crossing in the middle.
        hall.box(19.5F * s, 5.49F, 21.5F, 20, .51F, 6.5F, porcelain, true);
        steps(b, x + s * 26, y, z + 7.21F, 6, 4, -1);
        railing(b, center + Vec3{9.8F * s, 6, 18.43F}, center + Vec3{23.85F * s, 6, 18.43F}, 5);
        railing(b, center + Vec3{9.8F * s, 6, 18.43F}, center + Vec3{9.8F * s, 6, 24}, 2);
        for (float u : {11.F, 23.F, 29.F})
            hall.box(s * u, 0, 19, .68F, 5.5F, .68F, navy, true);
        Room gallery{b, x + 18 * s, y + 6, z + 22};
        gallery.desk(0, 0, stone);
        gallery.desk(4 * s, 0, stone);
        gallery.rack(-5 * s, 1.73F, false);
        auto pump = center + Vec3{19 * s, 0, -16};
        b.drum(pump, 6.46F, 1.4F, navy, true, 16);
        b.drum(raised(pump, 1.4F), 5.97F, 13.98F, porcelain, true, 16);
        for (float v : {1.9F, 4.F, 11.F, 13.F})
            b.drum(raised(pump, v), 6.13F, .62F, v == 4 ? ice : navy, false, 16);
        for (int j = 0; j < 12; ++j) {
            auto p = pump + spoke(circle * j / 12) * 6.17F;
            b.bar(raised(p, 5), raised(p, 10.25F), .46F, navy);
            b.bar(raised(p, 5.55F), raised(p, 9.7F), .24F, ice);
        }
        for (int j = 0; j < 3; ++j) {
            auto v = center + Vec3{s * (12.2F + j * 4.2F), 0, 13};
            b.drum(v, 1.79F, 2.1F, navy, true);
            b.drum(raised(v, 2.1F), 1.64F, 1.8F, stone, true);
            b.drum(raised(v, 3.9F), 1.79F, .62F, pool, true);
            b.drum(raised(v, 4.52F), 1.42F, .45F, milk, true);
            duct(b, raised(v, 4.97F), raised(v, 11), .56F, stone, true);
            duct(b, raised(v, 11), raised(v, 11) + north * 11.7F, .56F, porcelain, true);
        }
        b.bulb(raised(pump, 8) + north * 6.72F, ice, 1.26F, 13);
        b.plane(x + s * 6.7F, y + .109F, z, .17F, d, ice);
        b.plane(x, y + .109F, z + s * 6.7F, w, .17F, ice);
    }
    for (float t : {-1.F, 1.F})
        hall.box(0, 15.5F, 25 * t, 10, 4.5F, 1, navy, true);
    auto light = center + Vec3{-5, 19.8F, -25};
    b.quad(light, light + east * 10, light + east * 10 + north * 50, light + north * 50, iron, iron,
           true, false);
    light = raised(light, .2F);
    b.quad(light, light + north * 50, light + east * 10 + north * 50, light + east * 10, iron, iron,
           true, false);
    pane(windows, light, light + north * 50, light + east * 10 + north * 50, light + east * 10,
         {.34F, .8F, .93F, .47F}, false);
}

// The collector uses radial panels on a shallow paraboloid. The graphite
// ribs and copper rear skin remain distinct landmarks from the airfield.
void solar_collector(Block &b, Vec3 hub, Color copper) {
    const auto axis = normalized(Vec3{-.28F, .6F, -.78F});
    const auto u = normalized(cross(axis, up)), v = cross(axis, u);
    constexpr int slices = 28;
    const auto point = [&](int i, float r) {
        const float t = circle * i / slices;
        return hub + (u * std::cos(t) + v * std::sin(t)) * r + axis * (r * r * .017F);
    };
    const Vec3 backing = axis * .58F;
    const auto focus = hub + axis * 14.7F;
    for (int i = 0; i < slices; ++i) {
        for (int j = 0; j < 5; ++j) {
            float inner = 1.1F + 3 * j, outer = inner + 3;
            Vec3 a = point(i, inner), c = point(i, outer), d = point(i + 1, outer),
                 e = point(i + 1, inner);
            const Color panel = mix(ice, porcelain, .31F + .55F * noise(i * 8 + j));
            b.quad(a, c, d, e, tint(panel, .75F), panel, true);
            b.quad(e - backing, d - backing, c - backing, a - backing, iron, j % 2 ? copper : rust,
                   true);
            b.bar(a, c, .14F, navy);
            b.bar(c, d, .12F, iron);
            b.bar(a - backing, c - backing, .34F, coal);
            b.bar(c - backing, d - backing, .22F, stone);
            if (j == 4) {
                b.quad(c, c - backing, d - backing, d, copper, amber, true);
                b.bar(c, d, .52F, i % 7 ? copper : amber);
                if (i % 7 == 0) {
                    b.bar(c, focus, .31F, navy, true);
                    b.bulb(c, amber, .73F, 6, Block::Kind::beacon);
                }
            }
        }
    }
    duct(b, hub - axis * 2, hub + axis * 2, 1.4F, iron, true);
    duct(b, hub + axis, focus, .43F, copper, true);
    duct(b, focus - axis * 2, focus + axis, 1.4F, navy, true);
    duct(b, focus + axis, focus + axis * 1.45F, 1.49F, amber);
    b.bulb(focus + axis * 1.52F, amber, 1.15F, 8);
    // Cap the aperture at the receiver.
    for (int i = 0; i < 12; ++i) {
        const auto rim = [&](int j) {
            return focus + axis * 1.45F +
                   (u * std::cos(circle * j / 12) + v * std::sin(circle * j / 12)) * 1.47F;
        };
        facet(b, focus + axis * 1.45F, rim(i), rim(i + 1), i % 2 ? milk : amber);
    }
}

void switch_room(Block &b, Block &windows, Vec3 floor, Color copper) {
    const auto [x, y, z] = floor;
    Room cab{b, x, y, z};
    b.plane(x, y + .11F, z, 18, 12, stone);
    cab.box(0, 5.51F, 0, 19, .49F, 13, milk, true);
    cab.box(0, 5.31F, 0, 19.2F, .2F, 13.2F, copper);
    for (float s : {-1.F, 1.F}) {
        for (bool front : {false, true}) {
            Vec3 out = (front ? north : east) * s, along = front ? east : north;
            Vec3 edge = floor + out * (front ? 6.F : 9.F);
            for (float t : {-1.F, 1.F}) {
                float l = front ? 2.4F : 0.F, end = front ? 9.F : 6.F;
                Vec3 a = edge + along * (t * l), c = edge + along * (t * end), mid = (a + c) * .5F;
                float w = front ? end - l : .43F, d = front ? .43F : end - l;
                b.box(mid.x, y, mid.z, w, 1.48F, d, porcelain, true);
                b.box(mid.x, y + 4.14F, mid.z, w, 1.46F, d, navy, true);
                pane(windows, raised(a, 1.48F), raised(c, 1.48F), raised(c, 4.14F),
                     raised(a, 4.14F), {.1F, .3F, .43F, .62F});
                b.bar(raised(a, 1.48F), raised(c, 1.48F), .55F, copper);
                for (int i = 0; i < 3; ++i) {
                    auto p = a + (c - a) * (i / 3.F);
                    b.box(p.x, y + 1.48F, p.z, .19F, 2.7F, .19F, navy);
                }
                if (front)
                    b.box(a.x, y, a.z, .48F, 4.2F, .76F, copper, true);
            }
        }
        cab.box(0, 4, 6 * s, 5, 1.52F, .56F, navy, true);
        cab.box(0, 4.13F, s * 6.54F, 5.7F, .34F, 1.62F, copper, true);
        cab.box(0, 4.48F, s * 6.83F, 4.83F, .16F, .58F, foam);
        b.bulb({x, y + 4.68F, z + s * 6.87F}, amber, .46F, 8);
        cab.box(5 * s, 5.16F, 0, .88F, .28F, 6, foam);
        cab.desk(5 * s, -2.6F, navy);
        cab.rack(5 * s, 4.2F, false);
        cab.box(8.3F * s, 0, 0, .8F, 2.84F, 3.2F, iron, true);
        for (int i = 0; i < 6; ++i)
            cab.box(7.84F * s, .42F + i * .37F, 0, .16F, .14F, 2.5F, i % 2 ? amber : mint);
    }
}

void solar_station(Block &b, Block &windows, eden::Building site) {
    constexpr Color copper{.96F, .38F, .10F};
    const Vec3 base{site.x, site.base, site.z};
    const auto [x, y, z] = base;
    Room yard{b, x, y, z};
    b.plane(x, y + .085F, z, site.w, site.d, asphalt);
    // The centre of the switching court is a low, flush rotary pad.
    b.drum(base, 10.78F, .095F, iron, false, 32);
    band(b, raised(base, .112F), 9.45F, 9.69F, 0, circle, porcelain, 48);
    for (int i = 0; i < 24; ++i) {
        band(b, raised(base, .112F), 9.92F, 10.64F, i * circle / 24, (i + .71F) * circle / 24,
             i % 3 ? copper : amber, 2);
        auto a = raised(base, .112F);
        auto dir = spoke(circle * i / 24);
        b.bar(a + dir * 2.4F, a + dir * 9.32F, .044F, stone);
    }
    for (float s : {-1.F, 1.F}) {
        b.plane(x + 7.35F * s, y + .094F, z, .17F, site.d, amber);
        b.plane(x, y + .094F, z + 7.35F * s, site.w, .17F, amber);
        // Opposite the cabin, capacitor banks surround two heat exchangers.
        auto bank = base + Vec3{s * 18, 0, -16};
        yard.box(18 * s, 0, -16, 17, .52F, 12, stone, true);
        for (int i = -1; i <= 1; ++i) {
            auto p = bank + east * (4.8F * i);
            b.drum(raised(p, .52F), 2.08F, 3, iron, true);
            for (int j = 0; j < 7; ++j)
                b.drum(raised(p, .7F + j * .39F), 2.23F, .19F, j % 2 ? copper : stone, false);
            b.drum(raised(p, 3.52F), 1.92F, .36F, copper, true);
            b.drum(raised(p, 3.88F), 1.21F, .47F, navy, true);
            b.drum(raised(p, 4.35F), .83F, 1.1F, porcelain, true);
            duct(b, raised(p, 5.45F), raised(p, 6.47F), .34F, amber);
            b.box(p.x, y + .52F, p.z + 4, 3.68F, 1.57F, 1.48F, navy, true);
            for (int k = 0; k < 5; ++k)
                b.box(p.x + .63F * k - 1.26F, y + 1.31F, p.z + 4.78F, .4F, .84F, .22F,
                      i == k - 2 ? mint : stone);
        }
        b.bar(raised(bank, 6.49F) - east * 5, raised(bank, 6.49F) + east * 5, .46F, stone, true);
        for (float t : {-1.F, 1.F}) {
            auto leg = bank + Vec3{7.3F * t, 0, -4};
            b.box(leg.x, y, leg.z, .67F, 9.72F, .67F, iron, true);
            b.bar(raised(leg, 7.69F), raised(leg, 10) + north * 2, .54F, copper);
        }
        // Canted heat shields slope toward the arrays behind the site.
        Vec3 a = bank + Vec3{-8, 8, 2}, c = bank + Vec3{-8, 11, -7};
        auto span = east * 16;
        b.quad(a, a + span, c + span, c, solar, solar, true);
        b.quad(c - up * .4F, c + span - up * .4F, a + span - up * .4F, a - up * .4F, iron, navy,
               true);
        b.bar(a, a + span, .49F, copper);
        b.bar(c, c + span, .52F, copper);
        for (int k = 0; k <= 6; ++k) {
            auto offset = span * (k / 6.F);
            b.bar(a + offset, c + offset, k % 6 ? .12F : .45F, k % 6 ? porcelain : amber);
        }
        for (int k = 1; k < 4; ++k) {
            auto q = a + (c - a) * (k * .25F);
            b.bar(q, q + span, .13F, stone);
        }
    }
    // Pilots climb along the control room's outside wall, then over the
    // centre approach to the maintenance platform on the dish's yoke.
    switch_room(b, windows, base + Vec3{-19, 0, 16}, copper);
    steps(b, x - 30.4F, y, z + 8.46F, 6, 3.6F, -1);
    yard.box(-30.4F, 5.49F, 21.5F, 3.8F, .51F, 4, milk, true);
    railing(b, base + Vec3{-32.1F, 6, 19.5F}, base + Vec3{-32.1F, 6, 23.5F}, 2);
    railing(b, base + Vec3{-32.1F, 6, 23.5F}, base + Vec3{-25, 6, 23.5F}, 3);
    railing(b, base + Vec3{-28, 6, 9.69F}, base + Vec3{-10, 6, 9.69F}, 6);
    for (int i = 0; i < 32; ++i) {
        float u = -23.72F + (i + .5F) * .46F;
        yard.box(u, 5.59F + i * .25F, 20, .46F, .66F, 4, i % 5 ? porcelain : amber, true);
    }
    for (float s : {-1.F, 1.F}) {
        auto a = base + Vec3{-23.72F, 6, 20 + s * 2}, c = a + Vec3{14.72F, 8, 0};
        railing(b, a, c, 8);
        b.bar(a - up * .5F, c - up * .5F, .56F, iron, true);
        railing(b, c, c + east * 20, 8);
        b.bar(c - up * .49F, c - up * .49F + east * 20, .68F, copper);
    }
    yard.box(1, 13.36F, 20, 20, .64F, 4, iron, true);
    yard.box(16.7F, 13.36F, 19.5F, 11.4F, .64F, 7, porcelain, true);
    railing(b, base + Vec3{11, 14, 22.87F}, base + Vec3{22.3F, 14, 22.87F}, 4);
    railing(b, base + Vec3{22.3F, 14, 22.87F}, base + Vec3{22.3F, 14, 16}, 3);
    auto pivot = base + Vec3{17, 0, 13};
    b.drum(pivot, 5.62F, 1, iron, true, 16);
    b.drum(raised(pivot, 1), 4.72F, 2, copper, true, 16);
    b.drum(raised(pivot, 3), 2.71F, 23, iron, true, 12);
    for (float k : {4.F, 9.F, 15.F, 21.F, 25.F})
        b.drum(raised(pivot, k), 3.34F, .86F, amber, true, 12);
    for (float t : {-1.F, 1.F}) {
        auto toe = pivot + east * (t * 6);
        auto knee = raised(pivot, 19) + east * (t * 2.71F);
        auto joint = raised(pivot, 29) + east * (t * 3.65F);
        b.box(toe.x, y, toe.z, 3.84F, 1.2F, 4.36F, iron, true);
        b.bar(toe, knee, 2.22F, copper, true);
        b.bar(knee, joint, 2.38F, porcelain, true);
        duct(b, joint, raised(pivot, 29), 1.55F, copper, true);
        b.bulb(joint, amber, .83F, 9, Block::Kind::beacon);
    }
    solar_collector(b, raised(pivot, 30), copper);
}
