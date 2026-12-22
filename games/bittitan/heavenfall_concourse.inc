// The original maglev platform is still lit below street level. The
// shutters are down, except for one wedged up by the evacuation trolley.
void lift_lobby(Block &b, float x, std::string_view destination, bool jammed) {
    place(b, {x, -8, -22}, 0, 0, [&] {
        b.box(0, 0, .12F, 7.25F, 6.87F, .27F, bronze, true);
        b.box(0, 0, .26F, 6.67F, 6.48F, .12F, deepBlue);
        b.panel({0, .04F, .34F}, north, 4.45F, 4.87F, soot, iron);
        for (float s : sides) {
            b.box(s * 2.66F, 0, .49F, .82F, 4.9F, .96F, travertine, true);
            b.box(s * 2.66F, 0, .5F, .93F, .74F, 1.08F, basalt);
            b.box(s * 2.66F, .75F, .51F, .97F, .15F, 1.11F, copper);
            b.box(s * 2.66F, 1.3F, .988F, .22F, 3.04F, .081F, brass);
            b.glow({s * 2.66F, 2.82F, 1.04F}, north, .11F, 2.86F, jammed ? vermilion : ice);
            b.bar({s * 2.77F, 4.26F, .61F}, {s * 1.84F, 5.19F, .61F}, .65F, ivory, true);
            const float offset = jammed && s < 0 ? 1.56F : 0.F;
            b.box(s * 1.11F, offset, .48F, 2.16F, 4.88F - offset, .21F, stone, true);
            b.panel({s * 1.11F, 2, .61F}, north, 1.83F, 2.22F, deepBlue, sea);
            b.panel({s * 1.11F, 3.78F, .63F}, north, 1.83F, .37F, azure, glass);
            b.box(s * 1.11F, 1.58F, .62F, 2.17F, .31F, .06F, jammed ? vermilion : jade);
            b.box(s * .12F, offset, .62F, .1F, 4.76F - offset, .1F, soot);
            for (int i = 0; i < 5; ++i)
                b.box(s * 1.11F, .22F + i * .135F, .61F, 1.26F, .064F, .05F, iron);
        }
        b.box(0, 4.94F, .52F, 6.25F, 1.31F, 1.13F, ivory, true);
        b.box(0, 5.11F, 1.11F, 5.9F, .96F, .14F, deepBlue);
        lettering(b, {0, 5.58F, 1.19F}, north, destination, .147F, honey);
        b.box(0, 6.25F, .79F, 6.7F, .18F, 1.84F, copper, true);
        b.box(0, 6.43F, .8F, 6.79F, .085F, 1.94F, ivory);
        b.bulb({0, 4.71F, 1.22F}, jammed ? apricot : ice, .23F, 7);
        b.plane(0, .042F, 1.73F, 4.6F, 1.87F, iron);
        for (int i = -6; i <= 6; ++i)
            b.plane(.33F * i, .046F, 1.64F, .21F, 1.59F, stone);
        if (!jammed)
            return;
        place(b, {-1.22F, 0, 1.62F}, .36F, 0, [&] {
            for (float s : sides) {
                for (float f : sides)
                    b.box(s * .57F, .05F, f * .71F, .19F, .38F, .3F, basalt);
                b.box(s * .55F, .43F, .93F, .066F, 1.04F, .07F, copper);
            }
            b.box(0, .33F, 0, 1.46F, .14F, 2.19F, iron, true);
            b.box(0, 1.45F, .93F, 1.15F, .086F, .09F, copper);
            b.box(0, .47F, -.27F, 1.18F, .91F, 1.26F, lacquer, true);
            for (float s : sides)
                b.box(s * .36F, .48F, -.27F, .086F, .92F, 1.29F, brass);
            b.box(.3F, .78F, .39F, .41F, .27F, .04F, ivory);
        });
    });
}

void platform_seats(Block &b, Vec3 p, int count, Color paint, float yaw) {
    place(b, p, yaw, 0, [&] {
        const float width = count * 1.12F;
        for (float s : sides)
            b.box(s * (width * .5F - .41F), 0, 0, .19F, .53F, .74F, iron);
        b.box(0, .46F, 0, width, .14F, .88F, copper, true);
        b.box(0, .58F, -.38F, width, .73F, .13F, oak, true);
        for (int i = 0; i < count; ++i) {
            const float x = 1.12F * (i + .5F) - width * .5F;
            b.box(x, .58F, 0, 1.02F, .12F, .92F, paint);
            b.box(x, .71F, -.33F, 1.02F, .71F, .19F, paint);
            b.box(x + .49F, .68F, .04F, .073F, .17F, .71F, copper);
            b.box(x, 1.29F, -.21F, .46F, .046F, .067F, ivory);
        }
    });
}

void lower_platform(Block &b) {
    for (float s : sides) {
        const float mid = s < 0 ? -24.F : 16.5F, width = s < 0 ? 16.F : 17.F;
        b.panel({mid, -8, -21.98F}, north, width, 7.12F, basalt, azure);
        for (float h : {-7.68F, -5.63F, -2.14F, -1.68F})
            b.box(mid, h, -21.91F, width, .14F, .14F, h < -3 ? copper : honey);
        for (int i = 0; i < 4; ++i) {
            const float x = mid + (i - 1.5F) * width * .25F;
            b.box(x, -7.99F, -21.86F, .25F, 7.22F, .28F, iron);
            b.box(x, -.95F, -20.33F, 3.52F, .26F, .46F, coal);
            b.box(x, -1.034F, -20.33F, 3.22F, .11F, .27F, ivory);
            b.glow({x, -1.11F, -20.33F}, north, 3.2F, .1F, tungsten);
        }
        for (int j = 0; j < 49; ++j) {
            const float x = mid + width * (j / 49.F - .5F);
            b.plane(x, -7.914F, -18.98F, .19F, .59F, j % 8 ? tungsten : ivory);
        }
        for (float v : {-1.F, 1.F}) {
            const float x = s < 0 ? -41.F + v * 6 : 35.F + v * 5;
            const float y = cut(x);
            b.box(x, y, -21.61F, .87F, -y, .79F, stone, true);
            b.bar({x, y + .23F, -21.12F}, {x, -.6F, -21.12F}, .12F, jade);
        }
        for (int i = 0; i < 3; ++i) {
            const float a = s < 0 ? -54.F : 25.F, e = s < 0 ? -32.F : 48.F;
            b.bar({a, cut(a) + .41F + i * .38F, -21.37F}, {e, cut(e) + .41F + i * .38F, -21.37F},
                  .21F, i ? bronze : sea);
        }
    }
    lift_lobby(b, -27.45F, "ORBIT 01", false);
    lift_lobby(b, 12.1F, "PORT 02", true);
    platform_seats(b, {-20, -8, -20.21F}, 5, jade, 0);
    platform_seats(b, {20, -8, -20.21F}, 6, lacquer, 0);
    // A relief map of the shuttle ring with the last two stops blacked out.
    b.box(20, -5.9F, -21.72F, 7.17F, 3.69F, .35F, oak, true);
    b.panel({20, -5.69F, -21.51F}, north, 6.82F, 3.29F, basalt, deepBlue);
    lettering(b, {20, -3.02F, -21.41F}, north, "TRANSIT", .123F, ivory);
    for (int i = 0; i < 8; ++i) {
        const Vec3 p{17.48F + i * .72F, -4.76F + (i > 3 ? .62F : 0), -21.38F};
        if (i < 7)
            b.bar(p, p + Vec3{.72F, i == 3 ? .62F : 0, 0}, .09F, i < 5 ? tram : iron);
        b.box(p.x, p.y - .11F, p.z + .05F, .21F, .21F, .12F, i < 6 ? ivory : vermilion);
        b.box(p.x, p.y - .36F, p.z, .46F, .061F, .1F, stone);
    }
    // Fluted retaining walls and continuous brass rails lead from below
    // the derailed train to a view of the waterfall, 17 metres higher.
    for (float s : sides) {
        const Vec3 a{s * 7.57F, -8, -22}, q{s * 7.57F, 9, -47};
        baluster(b, a, q);
        for (float d : {.74F, 1.07F})
            ribbon(b, a + up * .069F - east * (d * s), q + up * .069F - east * (d * s), .17F,
                   honey);
        for (int i = 0; i < 10; ++i) {
            const auto p = a + (q - a) * (i * .1F);
            const float height = 7.88F - .8F * i;
            b.box(s * 7.95F, p.y - 1, p.z - .98F, .31F, height + 1, 2.14F, i % 2 ? deepBlue : glass,
                  true);
            b.box(s * 7.71F, p.y + .08F, p.z, .19F, height, .13F, copper);
            b.box(s * 7.54F, p.y + 1.2F, p.z, .21F, .24F, .39F, tungsten);
        }
    }
}

// The old observation kiosk has a suspended mechanical model of the two
// planets. The rings are fixed to the curved canopy above the ticket window.
void ticket_office(Block &b) {
    place(b, {-15, 9, 6.18F}, 0, 0, [&] {
        b.box(0, 0, 0, 5.2F, .28F, 3.44F, basalt, true);
        b.box(0, .24F, 0, 4.81F, 1.14F, 3.13F, lacquer, true);
        b.box(0, 1.37F, 0, 5.27F, .17F, 3.44F, oak, true);
        b.box(0, 1.54F, -.91F, 4.72F, 2.11F, 1.22F, deepBlue, true);
        for (float s : sides) {
            for (float f : sides) {
                b.box(s * 2.3F, 1.44F, f * 1.44F, .16F, 2.4F, .16F, copper, true);
                b.box(s * 2.3F, 3.34F, f * 1.44F, .39F, .33F, .39F, brass);
            }
            b.box(s * 2.23F, .29F, 0, .15F, 1.07F, 3.2F, copper);
            b.box(s * 1.86F, 1.54F, .97F, .64F, .54F, .53F, basalt);
            b.panel({s * 1.86F, 1.64F, 1.26F}, north, .58F, .36F, azure, ice);
            b.box(s * 1.16F, .46F, 1.57F, 1.82F, .71F, .16F, mulberry);
            for (int i = 0; i < 5; ++i) {
                b.box(s * 1.15F, 2.12F + .21F * i, -.21F, 1.92F, .076F, .1F,
                      i == 2 ? vermilion : honey);
                b.box(s * 1.15F, 2.12F + .21F * i, -.13F, .14F, .09F, .11F, soot);
            }
            b.box(0, 3.55F, s * 1.72F, 5.28F, 1.22F, .26F, lacquer, true);
            lettering(b, {0, 4.14F, s * 1.88F}, north * s, "TICKETS", .163F, ivory);
            b.bulb({s * 1.74F, 3.31F, .72F}, tungsten, .19F, 5);
        }
        for (int i = 0; i < 5; ++i)
            b.plane(.28F * i - .69F, 1.55F, 1.24F - i * .067F, .23F, .44F, i % 3 ? ivory : honey);
        b.panel({0, 1.82F, -1.54F}, north * -1.F, 4.13F, 1.42F, basalt, glass);
        lettering(b, {0, 2.72F, -1.56F}, north * -1.F, "MARS", .175F, vermilion);
        for (int i = 0; i < 7; ++i)
            b.box(i * .58F - 1.74F, 1.99F, -1.57F, .43F, .13F, .06F, i < 4 ? honey : bronze);
        b.box(0, 3.54F, 0, 5.92F, .19F, 4.2F, brass, true);
        b.box(0, 3.74F, 0, 5.48F, .86F, 3.4F, oak, true);
        b.box(0, 4.66F, 0, 5.8F, .21F, 3.85F, ivory, true);
        for (int i = 0; i < 5; ++i) {
            const float extent = 3.65F - i * .62F;
            b.box(0, 4.87F + .24F * i, 0, extent + 1.97F, .25F, extent, i % 2 ? copper : bronze,
                  true);
        }
        b.box(0, 5.98F, 0, .22F, 1.79F, .22F, brass);
        for (float s : sides) {
            const auto rim = [&](int i) {
                float a = i * .2617994F;
                return Vec3{1.95F * std::cos(a), 7.61F + std::sin(a) * s, .45F * std::sin(a)};
            };
            for (int i = 0; i < 24; ++i)
                b.bar(rim(i), rim(i + 1), .085F, s > 0 ? brass : ivory);
        }
        b.box(0, 7.11F, 0, 1.1F, 1.1F, 1.1F, sea);
        b.box(-1.68F, 7.94F, .26F, .53F, .53F, .53F, vermilion);
    });
}

void departures(Block &b) {
    using Range = std::array<float, 2>;
    for (auto [l, r] :
         {Range{-49, -20}, Range{-20, -9}, Range{5, 15}, Range{15, 21}, Range{31, 45}}) {
        const Vec3 a{l, orbital::viaduct(l), 4.23F}, q{r, orbital::viaduct(r), 4.23F};
        baluster(b, a, q);
        for (int k = 0; k < int((r - l) / 3); ++k) {
            if ((k + int(l)) % 3 == 0)
                continue;
            auto start = a + (q - a) * (3 * k / (r - l));
            auto end = a + (q - a) * ((3 * k + 2.6F) / (r - l));
            b.quad(start + up * .32F, end + up * .32F, end + up * .96F, start + up * .96F, deepBlue,
                   sea, true);
            b.bar(start + up * .54F, end + up * .54F, .077F, brass);
        }
    }
    ticket_office(b);
    orchard_island(b, {-5.8F, 9, 17.87F}, 6.36F, 2.43F, 1.19F, 443);
    garden_tree(b, {-6, 10.12F, 17.81F}, 8.28F, 733, true);
    platform_seats(b, {-6, 9, 14.77F}, 5, deepBlue, 3.14159F);
    planter(b, 10.48F, 9, 6.28F, 6.64F, 3.54F, 32);
    garden_tree(b, {11.38F, 10.11F, 5.85F}, 5.16F, 101, false);
    // The inlaid solar compass marks the centre of the public gallery.
    const Vec3 origin{1, 9.049F, 10.76F};
    auto mark = [&](float angle, float r) {
        return origin + Vec3{r * std::cos(angle), 0, r * std::sin(angle)};
    };
    for (int i = 0; i < 48; ++i) {
        const float a = i * .13089969F, q = a + .13089969F;
        for (float radius : {1.24F, 4.38F, 4.76F})
            ribbon(b, mark(a, radius), mark(q, radius), .114F, copper);
        ribbon(b, mark(a, 4.38F), mark(a, i % 3 ? 4.67F : 4.91F), .12F, brass);
        if (i % 3)
            continue;
        const auto p = mark(a, i % 6 ? 2.72F : 4.22F);
        const auto c = mark(a, 1.32F);
        b.quad(mark(a - .15F, 1.33F), p, c, c, brass, honey);
        b.quad(c, p, mark(a + .15F, 1.33F), mark(a + .15F, 1.33F), copper, oak);
    }
    // A snapped length of rail hangs into the cut. The surviving sections
    // above leave a clear jump from the concourse to the carriage roof.
    for (float h : {.21F, 1.07F}) {
        b.bar({-9, 9 + h, 4.23F}, {-7.92F, 8.98F + h, 3.26F}, .16F, bronze, true);
        b.bar({-7.92F, 8.98F + h, 3.26F}, {-5.43F, 6.41F + h, 3.07F}, .16F, copper, true);
    }
    for (int i = 0; i < 48; ++i) {
        const auto n = hash(883 + i);
        const float x = -4.71F + int(n % 123) * .047F, z = 6.F + int((n >> 7) % 97) * .067F;
        place(b, {x, 9.063F, z}, i * 1.47F, 0, [&] {
            const float w = .055F + (n % 8) * .037F;
            b.plane(0, 0, 0, w, w * .57F, i % 3 ? solar : ice);
            b.plane(0, .002F, -w * .24F, w, .027F, ivory);
        });
    }
}
