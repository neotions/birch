// Central station. Positions here are architectural coordinates. scale_downtown
// projects all horizontal dimensions once, for the render mesh and physics alike.
namespace office {
using namespace city_layout::hq;
constexpr Color bronze{.73F, .43F, .18F}, oak{.63F, .32F, .15F}, walnut{.31F, .145F, .085F},
    slate{.10F, .17F, .235F}, teal{.035F, .405F, .42F}, brass{1.F, .73F, .34F},
    jade{.115F, .52F, .32F}, linen{.91F, .866F, .735F}, pearl{.93F, .945F, .91F};
constexpr float stairX = 29.F, stairWidth = 5.F, stairEnd = 11.F;
constexpr float ceiling = rooftop - .7F;

void planter_bench(Block &b, float x, float y, float at, float width, unsigned seed, bool tree) {
    b.box(x, y, at, width, .76F, 3.6F, slate, true);
    b.box(x, y + .76F, at, width, .18F, 3.6F, pearl, true);
    b.plane(x, y + .96F, at, width - .46F, 3.12F, pine);
    const int count = int(width);
    for (int i = 0; i < count; ++i) {
        const unsigned n = hash(seed + i);
        const float u = x - width * .5F + i + .56F;
        const float h = .18F + .085F * (n % 5);
        const auto leaf = mix(pine, jade, .18F * (n % 6));
        b.box(u, y + .96F, at + .48F, .88F, h, 1.5F, leaf);
        b.box(u, y + .96F, at - .77F, .91F, h * .72F, 1.F, tint(leaf, 1.26F));
        if (n % 3 == 0)
            b.box(u, y + .96F + h * .72F, at - .78F, .34F, .2F, .35F, n % 2 ? brass : vermilion);
    }
    if (tree)
        street_tree(b, x, y + 1.13F, at, seed);
    b.box(x, y, at + 2.44F, width - .5F, .45F, 1.28F, walnut, true);
    for (int j = 0; j < 3; ++j)
        b.box(x, y + .45F, at + 1.99F + j * .43F, width - .45F, .085F, .38F, oak);
}

void lounge(Block &b, float x, float y, float at, Color cloth) {
    b.plane(x, y + .071F, at, 10, 6.9F, teal);
    for (float s : {-1.F, 1.F}) {
        const float seat = at + s * 2.45F;
        b.box(x, y, seat, 7, .45F, 1.72F, walnut, true);
        b.box(x, y + .45F, seat + s * .64F, 7, .56F, .44F, cloth, true);
        for (int i = -1; i <= 1; ++i)
            b.box(x + i * 1.98F, y + .45F, seat - s * .18F, 1.92F, .15F, 1.23F, cloth);
        for (float t : {-1.F, 1.F})
            b.box(x + t * 3.25F, y + .45F, seat, .48F, .31F, 1.67F, cloth);
    }
    b.box(x, y, at, 3, .42F, 1.42F, bronze, true);
    b.box(x, y + .42F, at, 4.2F, .11F, 1.9F, linen);
    b.box(x - .8F, y + .53F, at, .82F, .05F, .59F, slate);
    b.drum({x + 1, y + .53F, at}, .26F, .36F, pearl);
    b.box(x + 1, y + .89F, at, .69F, .28F, .55F, jade);
}

void desk(Block &b, float x, float y, float at, float w, float facing) {
    b.box(x, y, at, w - 1, .98F, 2, walnut, true);
    b.box(x, y + .98F, at, w, .12F, 2.4F, oak, true);
    b.box(x, y + .16F, at + facing * 1.02F, w - 1.2F, .095F, .06F, brass);
    for (float s : {-1.F, 1.F}) {
        const float px = x + s * w * .25F;
        b.box(px, y + 1.10F, at, .22F, .26F, .28F, iron);
        b.box(px, y + 1.35F, at, 1.46F, .69F, .13F, coal);
        b.panel({px, y + 1.39F, at - facing * .07F}, -north * facing, 1.35F, .61F, solar, ice);
        b.box(px, y + 1.11F, at - facing * .61F, 1.12F, .055F, .39F, iron);
    }
}

// Lift landings are offset from the stairs. The screen opposite the doors
// keeps a shot from crossing between arrivals and leaves two ways around it.
void landing(Block &b, float s, float y) {
    const auto stripe = s < 0 ? amber : mint;
    const bool upper = y == executive;
    const float h = upper ? ceiling - y : 10.F;
    b.box(s * 41.8F, y + 3.5F, center, .4F, h - 3.5F, 8, slate, true);
    for (float f : {-1.F, 1.F}) {
        b.box(s * 41.8F, y, center + f * 3.25F, .4F, 3.5F, 1.5F, iron, true);
        b.box(s * 41.54F, y, center + f * 2.63F, .12F, 3.52F, .2F, stripe);
        b.box(s * 41.49F, y + 1.18F, center + f * 3.38F, .18F, .63F, .41F, coal);
        b.box(s * 41.36F, y + 1.37F, center + f * 3.38F, .1F, .16F, .2F, brass);
    }
    b.plane(s * 39.8F, y + .075F, center, 3.6F, 3.46F, slate);
    for (int j = 0; j < 4; ++j)
        for (float f : {-1.F, 1.F})
            b.bar({s * (38.3F + j * .82F), y + .092F, center + f * 1.37F},
                  {s * (38.86F + j * .82F), y + .092F, center}, .1F, stripe);
    b.box(s * 33.65F, y, center, .88F, 2.45F, 5.5F, teal, true);
    b.box(s * 33.65F, y + 2.4F, center, 1.08F, .09F, 5.6F, brass);
    b.box(s * 33.14F, y + .08F, center, .16F, 2.3F, 5.54F, slate);
    for (int j = -4; j <= 4; ++j) {
        b.box(s * 34.13F, y + .12F, center + j * .56F, .1F, 2.23F, .16F, bronze);
        b.box(s * 33.F, y + .15F, center + j * .57F, .13F, 2.13F, .3F, j % 3 ? oak : teal);
    }
    for (float f : {-1.F, 1.F})
        b.box(s * 33.65F, y + .12F, center + f * 2.78F, .8F, 2.12F, .08F, stripe);
    lettering(b, {s * 41.56F, y + 4.19F, center}, -east * s, "LIFT", .19F, pearl);
}

// The station concourse doubles as the lobby. Keep the flag on the open
// central floor, with a pair of paths around each protected lift landing.
void reception(Block &b) {
    constexpr float y = ground;
    b.plane(0, y + .014F, center, 92, 32, slate);
    for (int i = -11; i <= 11; ++i)
        for (int j = -4; j <= 4; ++j) {
            const float x = i * 4.F, at = j * 3.55F;
            const auto tile = (std::abs(j) < 2 || std::abs(i) < 2) ? linen
                              : (i + j) % 2                        ? Color{.43F, .48F, .52F}
                                                                   : Color{.38F, .42F, .46F};
            // The car carries its own floor across the sill.
            if (std::abs(i) < 11 || std::abs(j) > 1)
                b.plane(x, y + .035F, at, 3.94F, 3.49F, tile);
        }
    for (float s : {-1.F, 1.F}) {
        const auto stripe = s < 0 ? amber : mint;
        landing(b, s, y);
        for (float f : {-1.F, 1.F}) {
            // The aisles in front of the counters line up with the ramp
            // approaches. Keep the existing benches and four stair mouths.
            desk(b, s * 29.8F, y, f * 12.25F, 7, -f);
            planter_bench(b, s * 9.6F, y, f * 12.3F, 6.4F, unsigned(54 + s * 4 + f), true);
            for (int j = 0; j < 5; ++j)
                b.plane(s * (32 + 1.97F * j), y + .061F, f * 5.86F, 1.66F, .32F, stripe);
            // Bronze fins and light strips on both sides of the lift portals.
            for (int i = 0; i < 7; ++i)
                b.box(s * 41.8F, y + 4.8F, f * (4.4F + i * .93F), .34F, 5.2F, .29F,
                      i % 3 ? bronze : stripe);
            b.box(s * 41.8F, y + 4.62F, f * 7.39F, .44F, .18F, 6.78F, slate);
            b.box(s * 41.8F, y + 4.54F, f * 7.39F, .38F, .08F, 6.69F, stripe);
            for (int i = 0; i < 5; ++i)
                b.box(s * (13.F + i * 3.9F), y + 9.44F, f * 9.F, .21F, .56F, 15.93F, oak);
        }
    }
    // Suspended light rings above the polished central aisle.
    for (int j = 0; j < 3; ++j) {
        const float h = y + 7.35F + j * .78F, r = 3.12F + j * .91F;
        for (int i = 0; i < 16; ++i) {
            const auto p = [&](int k) {
                float a = k * std::numbers::pi_v<float> / 8;
                return Vec3{r * std::cos(a), h, center + r * std::sin(a)};
            };
            b.bar(p(i), p(i + 1), .22F, j == 1 ? brass : pearl);
            if (i % 4 == 0)
                b.bar(p(i), p(i) + up * (y + 10 - h), .055F, bronze);
        }
    }
}

// Executive level. A conference room faces the skyline. Both stairs climb
// away from the city and emerge behind cover at opposite ends of the roof.
void boardroom(Block &b) {
    constexpr float y = executive;
    b.box(0, y - 1, center, 84, 1, 36, slate, true);
    b.plane(0, y + .025F, center, 82.8F, 35.6F, linen);
    b.plane(0, y + .043F, center - 1, 24, 14, teal);
    b.box(0, y, center - 1, 15, .83F, 3.5F, walnut, true);
    b.box(0, y + .83F, center - 1, 16.6F, .15F, 4.25F, oak, true);
    b.box(0, y + .98F, center - 1, 14, .035F, .53F, slate);
    for (float s : {-1.F, 1.F}) {
        landing(b, s, y);
        const auto stripe = s < 0 ? amber : mint;
        for (int j = -2; j <= 2; ++j) {
            const float x = j * 3.F, seat = center - 1 + s * 3.55F;
            b.box(x, y, seat, 1.36F, .48F, 1.32F, iron, true);
            b.box(x, y + .48F, seat, 1.5F, .14F, 1.51F, slate);
            b.box(x, y + .61F, seat + s * .66F, 1.48F, .79F, .19F, slate, true);
            b.box(x, y + .995F, center - 1 + s * 1.32F, 1.F, .045F, .53F, coal);
        }
        // Suspended screens and bronze frames. The end doors are open.
        b.box(s * 11.8F, y + 1.26F, center - 1, .26F, 2.54F, 6.2F, coal, true);
        b.panel({s * 11.65F, y + 1.41F, center - 1}, -east * s, 5.8F, 2.21F, teal, solar);
        for (int j = -1; j <= 1; ++j)
            b.box(s * 11.8F, y + 3.8F, center - 1 + j * 2.8F, .16F, 1.5F, .16F, bronze);
        // Offices to the rear, lounge on the city side.
        desk(b, s * 19, y, center - 10.6F, 8, 1);
        b.box(s * 19, y, center - 14.7F, 10, 1.9F, 1.65F, walnut, true);
        for (int i = 0; i < 3; ++i)
            b.box(s * 19, y + .41F + i * .64F, center - 13.84F, 9.77F, .085F, .12F, bronze);
        lounge(b, s * 19, y, center + 6.9F, s < 0 ? linen : walnut);
        b.box(s * 22, y, center - 5.4F, 6, 3.22F, .45F, teal, true);
        for (float t : {-1.F, 1.F}) {
            const float wall = center + t * 17.8F;
            b.box(s * 41.8F, y, center + t * 10.9F, .4F, 5.3F, 13.8F, solar, true);
            b.box(s * 33, y, wall, 18, 1.2F, .4F, slate, true);
            b.box(s * 33, y + 1.2F, wall, 18, .12F, .42F, stripe);
        }
        const float x = s * stairX;
        ramp_z(b, x - stairWidth / 2, x + stairWidth / 2, center - stairEnd, center + stairEnd,
               rooftop, y, y, slate, true);
        stair_treads(b, x, center - stairEnd, center + stairEnd, rooftop, y, stairWidth, stripe);
        b.box(s * 36.75F, ceiling, center, 10.5F, .7F, 36, porcelain, true);
        for (float t : {-1.F, 1.F})
            b.box(x, ceiling, center + t * 14.5F, 5, .7F, 7, porcelain, true);
        // There is a second exit on the window side of each landing.
        for (int i = -2; i <= 2; ++i)
            b.box(s * 36.8F, y + .035F, center + i * 3.9F, 8.2F, .02F, .16F, stripe);
    }
    // The two openings at the ends of the boardroom lead to the observation balcony.
    for (int i = -6; i <= 6; ++i) {
        b.box(i * 4.F, y, center + 11.65F, .19F, 5.3F, .21F, bronze, true);
        b.box(i * 4.F, y, center - 17.75F, .19F, 5.3F, .23F, bronze, true);
    }
    for (float t : {-1.F, 1.F}) {
        b.box(0, y, center - 1 + t * 6.4F, 23.6F, .29F, .22F, walnut, true);
        b.box(0, y + 4.75F, center - 1 + t * 6.4F, 23.6F, .55F, .23F, bronze, true);
        for (int i = -3; i <= 3; ++i)
            b.box(i * 3.8F, y + .29F, center - 1 + t * 6.4F, .15F, 4.46F, .23F, bronze);
        for (int i = -5; i <= 5; ++i)
            b.box(i * 4.65F, ceiling - .11F, center + t * 7.2F, .19F, .11F, 12, brass);
    }
    b.box(0, y, center + 17.8F, 48, 1.05F, .4F, slate, true);
    b.box(0, y + 1.05F, center + 17.8F, 48, .08F, .4F, bronze);
    for (int i = 0; i < 10; ++i)
        b.plane(0, y + .055F, center + 12.1F + i * .54F, 47, .49F, i % 2 ? oak : walnut);
    b.box(0, ceiling, center, 53, .7F, 36, porcelain, true);
}

void helipad(Block &b) {
    constexpr float y = rooftop;
    b.plane(0, y + .015F, center, 52.6F, 35.65F, slate);
    for (int j = 0; j < 40; ++j) {
        const float a = j * std::numbers::pi_v<float> / 20.F;
        const Vec3 at{0, y + .045F, center};
        const auto ring = [&](float angle, float r) {
            return at + Vec3{r * std::cos(angle), 0, r * std::sin(angle)};
        };
        const float end = a + .155F;
        b.quad(ring(a, 13), ring(a, 12.15F), ring(end, 12.15F), ring(end, 13), brass, brass);
        if (j % 2 == 0) {
            auto p = ring(a, 14.25F);
            b.drum(p, .36F, .16F, iron);
            b.drum(p + up * .16F, .25F, .085F, ice);
            b.bulb(p + up * .28F, ice, .38F);
        }
    }
    b.plane(0, y + .04F, center, 6, 1.8F, pearl);
    for (float s : {-1.F, 1.F}) {
        b.plane(s * 4, y + .04F, center, 2, 13, pearl);
        // A marked maintenance path runs between the stairheads and the equipment.
        for (int i = -6; i <= 6; ++i)
            b.plane(s * 17, y + .054F, center + i * 2.4F, .35F, 1.44F, brass);
        for (float t : {-1.F, 1.F}) {
            b.box(s * 21, y, center + t * 17.6F, 42, .84F, .76F, iron, true);
            b.box(s * 21, y + .84F, center + t * 17.6F, 42, .1F, .76F, bronze);
            b.box(s * 24.8F, y, center + t * 5.F, 1, 1.25F, 9, porcelain, true);
            b.box(s * 24.8F, y + 1.25F, center + t * 5.F, 1, .13F, 9, amber);
            const float x = s * 20.7F, v = center + t * 7;
            b.box(x, y, v, 5.9F, 1.91F, 4.1F, iron, true);
            fan_bank(b, x, y + 1.91F, v, ice);
            for (int i = 0; i < 6; ++i)
                b.box(x, y + .25F + i * .27F, v + t * 2.08F, 5.23F, .115F, .13F, stone);
        }
        b.box(s * 41.65F, y, center, .7F, 1.05F, 34.82F, iron, true);
        b.box(s * 41.65F, y + 1.05F, center, .7F, .15F, 34.82F, brass);
        // Raised observation platform on the south edge and a radio mast aft.
        b.box(s * 36.6F, y, center + 10, 8.9F, .29F, 11, slate, true);
        for (int i = 0; i < 12; ++i)
            b.plane(s * 36.6F, y + .31F, center + 5 + i * .89F, 8.7F, .82F, oak);
        const float m = s * 36.5F, v = center - 7;
        b.box(m, y, v, 5.4F, 1.7F, 5.4F, iron, true);
        b.drum({m, y + 1.7F, v}, .54F, 8.2F, porcelain, true);
        for (int j = 0; j < 3; ++j) {
            b.drum({m, y + 3 + j * 2.F, v}, .61F, .42F, vermilion);
        }
        for (float t : {-1.F, 1.F})
            b.bar({m + t * 2, y + 1.7F, v}, {m, y + 5.F, v}, .18F, bronze);
        b.drum({m, y + 9.9F, v}, .38F, .55F, vermilion);
        b.bulb({m, y + 10.45F, v}, vermilion, 1.F, 5.F, Block::Kind::beacon);
    }
}

// The office bands step back in groups. A dark vertical slot and bronze
// sunshades separate the two banks of blue curtain wall.
void tower(Block &b) {
    constexpr float base = ground + 11.F;
    // The canopy carries the tower. Stop short of both station roof parapets.
    b.box(0, base - 1, center, 84, 1, 35.2F, porcelain, true);
    b.box(0, base, center, 82, 132, 18, slate, true);
    constexpr Color blue{.19F, .45F, .65F};
    for (int tier = 0; tier < 4; ++tier) {
        const float y = base + 33.F * tier;
        for (float s : {-1.F, 1.F}) {
            const float deep = 15.5F - tier * 1.45F + (s > 0 ? .95F : 0.F);
            const float x = s * 20, w = 34.F;
            b.box(x, y, center, w, 33, deep * 2, solar);
            b.hull(x, y, center, w + 1.12F, 33, deep * 2 + 1.12F);
            for (float f : {-1.F, 1.F}) {
                const Facade wall{b, {x, y, center + deep * f}, north * f, w};
                for (int j = 0; j < 8; ++j) {
                    const float v = .38F + j * 4.F;
                    const float reflect = .24F + .17F * tier + .018F * j;
                    for (int i = 0; i < 8; ++i) {
                        const float p = (i - 3.5F) * 4.12F;
                        const unsigned n = hash(tier * 379 + j * 17 + i + int(s * 13 + f * 9) + 50);
                        const auto col = mix(solar, blue, reflect + .033F * (n % 8));
                        wall.pane(p, v, 4, 3.61F, .065F, tint(col, .72F), tint(col, 1.38F));
                        if (n % 7 == 0)
                            wall.pane(p, v + 1.65F, 4, 1.88F, .105F, mix(col, linen, .39F), col);
                        b.window(wall.at(p, v + 1.7F, .13F), wall.normal, 3.85F, 3.F, n, i);
                    }
                    wall.relief(0, v - .26F, 33, .25F, .26F, iron);
                }
                for (int i = -4; i <= 4; ++i)
                    wall.relief(i * 4.12F, 0, i % 2 ? .23F : .47F, 33, .48F,
                                i % 2 ? bronze : porcelain);
                wall.relief(0, 32.19F, w, .81F, .56F, pearl);
                wall.relief(0, 31.94F, w, .25F, .53F, bronze);
                const Facade flank{b, {x + f * w * .5F, y, center}, east * f, deep * 2};
                flank.pane(0, .2F, deep * 2 - .2F, 32.4F, .05F, solar, blue);
                for (int j = 0; j < 8; ++j)
                    flank.relief(0, .18F + 4.F * j, deep * 2, .24F, .24F, iron);
                for (int i = -2; i <= 2; ++i)
                    flank.relief(i * deep * .42F, .15F, .32F, 32.8F, .36F, bronze);
                // Shallow projecting gardens, clear of the two lift tracks.
                if (tier < 3) {
                    const float shelf = deep * f + f * .93F;
                    b.box(x, y + 32.2F, center + shelf, 35.2F, .8F, 3.4F, porcelain, true);
                    b.box(x, y + 33, center + shelf, 33.8F, .55F, 2.25F, bronze, true);
                    for (int j = -9; j <= 9; ++j) {
                        const float h = .55F + .16F * (hash(j + 19 * tier + 17) % 6);
                        b.box(x + j * 1.74F, y + 33.55F, center + shelf, 1.7F, h, 1.72F,
                              j % 3 ? jade : pine);
                    }
                }
            }
        }
    }
    for (float s : {-1.F, 1.F}) {
        for (int i = -2; i <= 2; ++i)
            b.box(float(i), base, center + 9.45F * s, .37F, 132, .82F, i % 2 ? bronze : teal);
        // Exposed guide rails flank a transparent shaft. Keep all cross
        // members outside the swept volume of the car.
        b.box(s * 41.45F, base - 1, center, 1.1F, 133, 8, slate, true);
        for (float t : {-1.F, 1.F}) {
            for (float x : {42.14F, 49.85F})
                b.box(s * x, ground, center + t * 4, .39F, 150, .41F, pearl, true);
            b.box(s * 42.39F, ground, center + t * 3.69F, .22F, 150, .19F, bronze);
            for (int i = 1; i <= 11; ++i)
                b.box(s * shaft, ground + 12 * i, center + t * 4.1F, 8, .2F, .19F, iron);
            // Front and back edges of the panoramic level.
            b.box(s * 21, executive + 4.97F, center + t * 17.88F, 42, .33F, .24F, bronze);
        }
        b.box(s * shaft, rooftop - .7F, center, 8, .7F, 8.4F, porcelain, true);
        for (int i = 1; i <= 11; ++i)
            b.box(s * 50.08F, ground + 12 * i, center, .19F, .2F, 8.3F, iron);
        // The outer half projects beyond the deck, above the subway approach.
        b.box(s * (shaft + 2), ground - 1.1F, center, 4, 1.1F, 8, iron, true);
        // Long bronze ribs give the underside a warm soffit.
        for (int j = 0; j < 7; ++j) {
            b.box(s * 21, executive - 1.24F, center + 10.F + j * 1.2F, 42, .24F, .28F, bronze);
            b.box(s * 21, executive - 1.24F, center - 10.F - j * 1.2F, 42, .24F, .28F, bronze);
        }
    }
}
// The two lower plazas frame the station ramps. Stay outside the central
// carriageway, the four subway stairs and the tier change to the north.
void forecourts(Block &b) {
    constexpr float y = ground - 2.F;
    constexpr Color water{.105F, .56F, .66F};
    for (float f : {-1.F, 1.F})
        for (float s : {-1.F, 1.F}) {
            const float x = s * 25.F, at = f * 45.F;
            // Follow the grade of both pairs of station ramps.
            const auto paint = [&](Vec3 top, Vec3 foot, Color light) {
                b.bar(top, foot, .23F, slate);
                for (int i = 0; i < 6; ++i) {
                    const auto step = (foot - top) / 6.F;
                    const auto start = top + step * float(i) + up * .075F;
                    b.bar(start, start + step * .77F, .15F, light);
                }
            };
            paint({s * 10.9F, ground, f * 38}, {s * 10.9F, y, f * 52}, f > 0 ? amber : mint);
            for (float t : {-1.F, 1.F}) {
                const float lane = f * 27.F + t * 7.52F;
                paint({s * 46, ground, lane}, {s * 64, y, lane}, s > 0 ? mint : amber);
            }
            b.plane(s * 30.F, y + .014F, f * 46.F, 33.8F, 15.76F, slate);
            for (int i = 0; i < 8; ++i)
                for (int j = 0; j < 4; ++j)
                    b.plane(s * (15.36F + 4.18F * i), y + .035F, f * (40.2F + 3.87F * j), 4.1F,
                            3.79F, j == 3 ? linen : stone);
            planter_bench(b, s * 40.F, y, at, 8, unsigned(43 + 6 * f + s), true);
            b.box(x, y, at, 18, .32F, 6, walnut, true);
            b.plane(x, y + .34F, at, 17.4F, 5.45F, water);
            for (int i = -8; i <= 8; ++i)
                b.plane(x + i, y + .358F, at - 2.1F + float(hash(i + 19) % 14) * .33F, .79F, .09F,
                        ice);
            b.box(x, y + .32F, at, 6.4F, .84F, 3.5F, slate, true);
            // A folded metal sculpture rises out of each pool.
            for (int i = -1; i <= 1; ++i) {
                const float v = at + i * .9F;
                const Color ribbon = i ? bronze : brass;
                b.bar({x - 2 * s, y + 1.16F, v}, {x + 2 * s, y + 4.7F, v}, .78F, ribbon, true);
                b.bar({x + 2 * s, y + 4.7F, v}, {x - s, y + 7.3F, v}, .78F, ribbon, true);
                b.bar({x - s, y + 7.3F, v}, {x + 2 * s, y + 9.65F, v}, .78F, ribbon, true);
            }
        }
}
} // namespace office

void headquarters(Block &b) {
    office::forecourts(b);
    office::reception(b);
    office::tower(b);
    office::boardroom(b);
    office::helipad(b);
}

void headquarters_glass(Block &b) {
    using namespace city_layout::hq;
    const auto pane = [&](Vec3 foot, Vec3 normal, float w, float h) {
        constexpr Color low{.13F, .48F, .65F, .26F}, high{.56F, .89F, .98F, .115F};
        b.panel(foot, normal, w, h, low, high);
        b.panel(foot, -normal, w, h, low, high);
        b.hull(foot.x, foot.y, foot.z, normal.x ? .1F : w, h, normal.x ? w : .1F);
    };
    for (float s : {-1.F, 1.F}) {
        pane({s * 50.F, ground, center}, east * s, 8, 149.3F);
        for (float t : {-1.F, 1.F})
            pane({s * shaft, ground, center + t * 4}, north * t, 8, 149.3F);
        pane({s * 33, executive + 1.2F, center - 17.75F}, -north, 18, 4.1F);
        pane({0, executive + .29F, center - 1 + s * 6.4F}, north * s, 23.6F, 4.46F);
    }
    pane({0, executive, center + 11.65F}, north, 48, 5.3F);
    pane({0, executive, center - 17.75F}, -north, 48, 5.3F);
}
