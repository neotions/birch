// A narrow strip of the old terminal has survived on each side of the cut.
// The upstairs fronts open to the gallery; service alleys enter below.
enum class Shop { coffee, florist, books, clinic, hotel, baggage, signal, port };
struct Plot {
    float x, s, width;
    Shop use;
    int floors;
    Color paint;
    std::string_view sign;
};
constexpr std::array quarter{Plot{-99, -1, 34, Shop::hotel, 6, deepBlue, "HOTEL"},
                             Plot{-47, -1, 22, Shop::coffee, 2, lacquer, "LUNA"},
                             Plot{-19, -1, 20, Shop::books, 3, fern, "BOOKS"},
                             Plot{19, -1, 20, Shop::florist, 1, plum, "IRIS"},
                             Plot{48, -1, 23, Shop::clinic, 4, glass, "CLINIC"},
                             Plot{96, -1, 31, Shop::signal, 3, bronze, "RELAY"},
                             Plot{-97, 1, 33, Shop::baggage, 2, bronze, "BAGS"},
                             Plot{-45, 1, 33, Shop::port, 4, deepBlue, "PORT"},
                             Plot{-17, 1, 16, Shop::clinic, 1, mulberry, "AID"},
                             Plot{25, 1, 30, Shop::coffee, 2, iron, "CAFE"},
                             Plot{52, 1, 14, Shop::signal, 5, deepBlue, "COMMS"},
                             Plot{101, 1, 40, Shop::hotel, 4, oak, "ORBIT"}};

void concourse_entry(Block &b, float s) {
    // A round information island in front of the west hotel, and the
    // abandoned baggage drop opposite. Lanes fold around the structures.
    const float x = s < 0 ? -94.F : 97.F;
    if (s < 0) {
        b.drum({x, 0, 0}, 6.2F, .44F, travertine, true, 24);
        b.drum({x, .44F, 0}, 4.9F, .88F, copper, true, 24);
        b.drum({x, 1.32F, 0}, 5.23F, .21F, ivory, true, 24);
        b.drum({x, 1.53F, 0}, 2, 6.1F, deepBlue, true, 16);
        for (int i = 0; i < 12; ++i) {
            const float a = i * .523599F;
            place(b, {x, 0, 0}, a, 0, [&] {
                b.box(0, 1.53F, 3.9F, 1.16F, .67F, .28F, soot, true);
                b.box(0, 1.66F, 4.06F, 1, .4F, .08F, ice);
                b.bar({0, 4.7F, 1.6F}, {0, 7.2F, 6}, .16F, copper);
            });
        }
        b.drum({x, 7.1F, 0}, 6.36F, .42F, ivory, true, 32);
        b.drum({x, 7.53F, 0}, 6.2F, .21F, tram, true, 32);
        b.drum({x, 7.74F, 0}, 2.21F, .52F, stone, true, 16);
        garden_tree(b, {x, 8.26F, 0}, 10, 45, true);
    } else {
        place(b, {x, 0, 0}, -.22F, 0, [&] {
            b.box(0, 0, 0, 19, 1.03F, 6.7F, iron, true);
            b.box(0, 1.02F, 0, 19.2F, .15F, 6.8F, soot);
            b.box(1, 1.13F, 0, 8, 3.73F, 3.2F, deepBlue, true);
            b.box(1, 4.85F, 0, 8.3F, .25F, 3.45F, brass, true);
            for (int j = 0; j < 17; ++j) {
                auto n = hash(j + 31);
                const float at = j - 8.F;
                b.box(at, 1.17F, j % 2 ? 2.48F : -2.48F, .73F, .45F + .06F * (n % 7), 1.F,
                      j % 3 ? plum : jade, true);
                for (float f : sides)
                    b.box(at, .22F, 3.37F * f, .92F, .56F, .12F, stone);
            }
        });
    }
    for (float f : sides) {
        const float cx = s * (f > 0 ? 79.F : 87.F);
        planter(b, cx, 0, 19.7F * f, 9.2F, 3.35F);
        garden_tree(b, {cx, 1.25F, 19.7F * f}, 7.4F, 42 + int(f * 2 + s), s < 0);
        for (int k = 0; k < 5; ++k) {
            b.box(cx + 2 - k, .04F, f * 17.51F, .92F, .51F, .94F, oak, true);
            b.box(cx + 2 - k, .53F, f * 17.94F, .96F, .61F, .16F, oak);
        }
    }
}
void pendant(Block &b, Vec3 top, float drop, Color shade) {
    auto p = top - up * drop;
    b.bar(top, p, .052F, soot);
    b.drum(p, .52F, .34F, shade, false, 16);
    b.drum(p - up * .1F, .58F, .12F, honey, false, 16);
    b.drum(p - up * .19F, .29F, .09F, ivory);
    b.bulb(p - up * .23F, tungsten, .26F, 7);
}
void breakfast(Block &b, float x, float z) {
    b.box(x, 0, z - 1.32F, 3.06F, .58F, 1.1F, lacquer, true);
    b.box(x, .58F, z - 1.68F, 3.06F, .76F, .35F, lacquer, true);
    for (int i = 0; i < 8; ++i)
        b.box(x - 1.35F + i * .38F, .64F, z - 1.5F, .31F, .67F, .09F, mulberry);
    b.drum({x, 0, z}, .48F, .08F, basalt, true);
    b.drum({x, .08F, z}, .105F, .85F, bronze, true);
    b.drum({x, .93F, z}, .97F, .13F, ivory, true, 22);
    b.drum({x + .32F, 1.06F, z}, .29F, .033F, porcelain);
    b.drum({x + .32F, 1.1F, z}, .12F, .19F, travertine);
    b.drum({x + .32F, 1.29F, z}, .103F, .013F, soot);
    b.drum({x - .36F, 1.06F, z}, .13F, .34F, glass);
    for (float f : sides) {
        b.bar({x - .36F, 1.4F, z}, {x - .36F + f * .13F, 1.62F, z}, .027F, pine);
        b.box(x - .36F + f * .13F, 1.61F, z, .14F, .13F, .16F, petal);
    }
}
void shop_room(Block &b, const Plot &p) {
    const Color c = p.paint;
    const float w = p.width;
    const bool kitchen = p.use == Shop::coffee;
    const bool aid = p.use == Shop::clinic;
    const bool shelves = kitchen || p.use == Shop::books || p.use == Shop::florist;
    const auto glowColor = aid ? ice : tungsten;
    b.box(2, 0, -11, w - 5, 7.94F, .71F, soot, true);
    b.box(0, .01F, -6, w - 1, .04F, 10, oak);
    for (float f : sides) {
        const auto x = f * (w * .5F - .52F);
        b.box(x, 0, -8, 1, 8, 6, ivory, true);
        b.box(x, 0, -1, 1, 8, 1.3F, ivory, true);
        b.box(x, 0, -1, 1.04F, .86F, 1.42F, copper);
        b.box(x, 1, -.31F, .17F, 4.81F, .09F, brass);
        b.box(x * .61F, 0, -1, w * .29F, 1, .49F, c, true);
        b.box(x * .61F, 1, -1, w * .29F, .1F, .64F, ivory);
        pendant(b, {x * .62F, 8, -3}, 3.44F, c);
    }
    b.box(0, 5.28F, -.88F, w, 1.65F, .72F, c, true);
    b.box(0, 5.22F, -.44F, w, .095F, .15F, honey);
    b.box(0, 6.92F, -.4F, w, .11F, .16F, copper);
    lettering(b, {0, 5.55F, -.39F}, north, p.sign, .218F, ivory);
    if (shelves) {
        for (int row = 0; row < 4; ++row) {
            const float y = 1.47F + row * .81F;
            b.box(2, y, -10, w - 6, .113F, 1.29F, oak, true);
            b.box(2, y - .04F, -9.33F, w - 6, .059F, .083F, tungsten);
            for (int k = 0; k < int(w * 1.7F) - 5; ++k) {
                const auto n = hash(k + row * 29 + 137);
                const float x = 1.8F - w * .5F + k * .56F;
                if (x < -w * .5F + 4.6F || n % 6 == 0)
                    continue;
                const auto tone = n % 2 ? (kitchen ? alabaster : azure) : n % 3 ? c : honey;
                b.box(x, y + .113F, -9.77F, .36F, .18F + .061F * (n % 8), .48F, tone);
                if (kitchen)
                    b.box(x, y + .27F, -9.52F, .28F, .051F, .041F, bronze);
            }
        }
        b.box(-1, 0, -7, w * .64F, 1.26F, 1.09F, c, true);
        b.box(-1, 1.26F, -7, w * .65F, .137F, 1.23F, ivory, true);
        if (kitchen) {
            b.box(0, 1.4F, -7, 2.4F, 1.23F, .93F, iron, true);
            b.box(0, 1.64F, -6.53F, 2.1F, .63F, .08F, soot);
            for (float f : sides) {
                b.drum({f * .64F, 2.63F, -7}, .29F, .49F, deepBlue);
                b.box(f * .64F, 2.11F, -6.29F, .14F, .11F, .56F, basalt);
                breakfast(b, f * (w * .5F - 3.12F), -3.2F);
            }
            for (int i = 0; i < 13; ++i) {
                const float x = -3.4F + i * .23F, z = -6.78F + .26F * std::sin(i * 2.46F);
                b.drum({x, 1.397F, z}, .11F, .19F, tram, false, 7);
            }
        }
        if (p.use == Shop::florist)
            for (float f : sides) {
                planter(b, f * 4.7F, 0, -3.75F, 4, 2.3F);
                garden_tree(b, {f * 4.7F, 1.2F, -3.75F}, 4, 33, true);
            }
    } else if (aid) {
        for (float f : sides) {
            b.box(0, 2.3F, -10.52F, f < 0 ? 3 : .87F, f < 0 ? .85F : 3, .18F, vermilion);
            for (int i = 0; i < 2; ++i) {
                const float x = f * (w / 2 - 3.17F);
                b.box(x, 0, -8 + i * 4.F, 3.46F, .7F, 1.71F, iron, true);
                b.box(x, .7F, -8 + i * 4.F, 3.54F, .32F, 1.75F, porcelain, true);
                b.box(x + f * 1.1F, 1.02F, -8 + i * 4.F, .89F, .25F, 1.37F, foam);
                b.box(x, 1.03F, -8 + i * 4.F, 1.13F, .12F, 1.81F, azure);
            }
        }
        b.box(0, 3.38F, -10.41F, 3, .85F, .13F, ivory);
        b.box(0, 2.3F, -10.4F, .85F, 3, .16F, ivory);
    } else {
        for (float f : sides) {
            const float x = f * (w * .5F - 4.F);
            if (p.use == Shop::baggage || p.use == Shop::port) {
                cargo(b, x, .03F, -7, c, 5, 2.65F, 3.5F);
                cargo(b, x - f * 2, 2.68F, -7, stone, 3, 1.8F, 2);
            } else {
                b.box(x, .04F, -6.3F, 6.2F, 1.3F, 1.94F, oak, true);
                b.box(x, 1.34F, -6.3F, 6.37F, .19F, 2.04F, ivory, true);
                b.box(x, 1.53F, -6, 1.65F, 1, .23F, iron, true);
                b.box(x, 1.62F, -5.87F, 1.41F, .79F, .04F, ice);
                for (int j = 0; j < 8; ++j) {
                    b.box(x - 3 + j * .78F, 1, -10.6F, .59F, 3.28F, .25F, j % 3 ? bronze : stone);
                    b.box(x - 3 + j * .78F, 1.91F, -10.43F, .31F, .14F, .07F, honey);
                }
            }
        }
    }
    b.bulb({0, 4.02F, -6}, glowColor, .25F, 10);
}

// The canal backs are public too. The bookshop runs a return counter,
// the inn serves breakfast here and the florist raises cuttings under glass.
void waterside(Block &b, const Plot &p, unsigned seed) {
    const float edge = p.width * .5F;
    const bool inn = p.use == Shop::hotel || p.use == Shop::coffee;
    const bool florist = p.use == Shop::florist;
    const bool clinic = p.use == Shop::clinic;
    const auto cloth = inn ? lacquer : florist ? jade : p.paint;
    for (float s : sides) {
        const float x = s * (edge - 2.46F);
        if (s > 0 || inn) {
            b.box(x, 10, -22.12F, 3.75F, 6.7F, .66F, oak, true);
            b.panel({x, 10.84F, -22.5F}, north * -1.F, 3.32F, 5.18F, deepBlue, azure);
            for (int i = 0; i < 5; ++i)
                b.box(x, 11.1F + i * 1.13F, -22.55F, 3.38F, .074F, .12F, brass);
            b.box(x, 10.6F, -22.59F, .18F, 5.59F, .24F, copper);
        }
        b.box(x, 10, -23.16F, 3.71F, 1.09F, 1.93F, travertine, true);
        b.box(x, 10.94F, -23.16F, 3.86F, .21F, 2.06F, bronze);
        if (!clinic) {
            for (int j = 0; j < 7; ++j) {
                const float h = .51F + .14F * (hash(seed + j) % 5);
                b.box(x - 1.5F + j * .5F, 11.12F, -23.16F, .56F, h, 1.55F, j % 2 ? pine : fern);
                if (florist || j % 3)
                    b.box(x - 1.5F + j * .5F, 11.07F + h, -23.56F, .33F, .24F, .43F,
                          j % 2 ? petal : tungsten);
            }
        } else {
            b.box(x, 11.17F, -23.08F, 2.98F, 1.73F, 1.68F, ivory, true);
            b.box(x, 11.89F, -23.96F, 1.21F, .27F, .084F, vermilion);
            b.box(x, 11.41F, -23.96F, .27F, 1.21F, .084F, vermilion);
        }
        if (inn) {
            place(b, {s * (edge - 5.23F), 10, -19.4F}, s * .78F, 0, [&] { breakfast(b, 0, 0); });
        }
        if (florist) {
            for (int i = 0; i < 3; ++i) {
                const float x1 = s * (3.7F + i * .96F);
                const float z = -19.52F;
                b.drum({x1, 10, z}, .43F, 1.11F, lacquer, true, 8);
                b.drum({x1, 11.01F, z}, .48F, .22F, oak);
                for (int j = -2; j < 3; ++j) {
                    const Vec3 p0{x1 + j * .18F, 11.79F + .28F * (i % 2),
                                  z + .19F * std::sin(j * 4.5F)};
                    b.bar({x1, 11.21F, z}, p0, .057F, pine);
                    b.box(p0.x, p0.y, p0.z, .18F, .27F, .29F, i % 2 ? plum : tram);
                }
            }
        }
    }
    if (p.use == Shop::books) {
        platform_seats(b, {-4.8F, 10, -22.62F}, 3, fern, 3.14159F);
        b.box(4.02F, 10, -21, 3.1F, 2.36F, 1.38F, oak, true);
        b.box(4.02F, 11.77F, -21.75F, 1.9F, .31F, .16F, soot);
        b.box(4.02F, 11.61F, -21.81F, 2.27F, .11F, .28F, copper);
        b.box(4.31F, 11.72F, -21.98F, .58F, .099F, .71F, ivory);
        b.box(4.31F, 11.81F, -21.98F, .61F, .045F, .74F, plum);
    }
    if (p.use == Shop::signal)
        return;
    const float canopyRadius = std::min(9.F, edge - 1.13F);
    // Scalloped cloth shade supported by a pair of cantilevered brackets.
    for (float s : sides) {
        const float x = s * (canopyRadius - .36F);
        b.bar({x, 14.58F, -21.83F}, {x, 15.84F, -25.52F}, .144F, copper, true);
        b.bar({x, 15.84F, -25.52F}, {x, 19.21F, -21.76F}, .097F, bronze);
        b.box(x, 14.51F, -21.53F, .23F, 4.85F, .39F, bronze, true);
        b.bulb({x, 15.21F, -24.96F}, tungsten, .24F, 8);
    }
    const int count = int(canopyRadius * 1.71F) | 1;
    const float inc = 2 * canopyRadius / count;
    for (int j = 0; j < count; ++j) {
        const float x = -canopyRadius + (j + .5F) * inc;
        const auto color = j % 2 && !clinic ? ivory : cloth;
        Vec3 last{x, 17.85F, -21.55F};
        for (int k = 1; k <= 3; ++k) {
            const auto next = Vec3{x, 17.85F - .23F * k * k, -21.55F - 1.39F * k};
            ribbon(b, last, next, inc + .005F, color);
            last = next;
        }
        b.box(x, 15.37F, -25.72F, inc, .44F, .09F, color);
        b.box(x, 15.21F, -25.72F, inc * .78F, .21F, .09F, color);
    }
    b.box(0, 17.47F, -22.82F, 9.76F, 1.36F, .65F, p.paint, true);
    b.box(0, 17.44F, -23.19F, 9.95F, .12F, .2F, brass);
    lettering(b, {0, 18.14F, -23.19F}, north * -1.F, p.sign, .203F, ivory);
}

// Local +Z opens onto the station. Every entrance joins the side alley or
// a stairs landing. Rooftops vary with the use of the building.
void premises(Block &b, const Plot &p) {
    const float w = p.width, halfW = w * .5F;
    const bool damaged = p.use == Shop::signal || p.use == Shop::port;
    const bool inner = std::abs(p.x) < 60;
    const auto seed = unsigned(165 + p.x + p.s * 23);
    place(b, {p.x, 0, p.s * 22}, p.s < 0 ? 0.F : 3.14159265F, 0, [&] {
        const auto c = p.paint;
        // The lower row is deliberately porous. A loading tunnel, an alley,
        // then an open double-height shop room above the street.
        for (float f : sides) {
            const float x = f * (halfW * .5F + 1.55F), wing = halfW - 3.1F;
            if (wing < 3)
                continue;
            b.box(x, -10, -10, wing, 19.7F, 4, deepBlue, true);
            b.box(x, -10, -19.5F, wing - .45F, 19.79F, 1.88F, iron, true);
            b.box(x, -10, -23.95F, wing, 19.74F, 1.31F, p.paint, true);
            for (int k = 0; k < 3; ++k)
                b.box(x, 1.76F * k, -7.96F, wing - .6F, 1.41F, .13F, k % 2 ? glass : p.paint);
            b.box(x, p.s < 0 ? 1.4F : 0.F, -2.8F, wing - .5F, .72F, 3.3F, oak, true);
            b.box(x, p.s < 0 ? 2.12F : .72F, -2.8F, wing - .38F, .19F, 3.48F, travertine, true);
            for (float u : sides) {
                b.box(x + u * (wing * .5F - .51F), -9, -.67F, .87F, 19, 1, ivory, true);
                b.box(x + u * (wing * .5F - .51F), .95F, -.12F, .33F, 4.6F, .1F, copper);
            }
            for (int k = 0; k < 3; ++k) {
                b.box(x, 1.1F + k * 1.4F, -7.79F, wing - .77F, .082F, .17F, tungsten);
                b.box(x, 8.1F - k * .23F, -.5F, wing - .51F, .14F, .65F, p.paint);
            }
            if (p.s > 0) {
                b.box(x, -6.86F, -24.78F, wing - .33F, 7.91F, .37F, basalt, true);
                for (int i = 0; i < 12; ++i)
                    b.box(x, -6.7F + i * .61F, -24.98F, wing - .7F, .47F, .15F,
                          i % 6 == 5 ? p.paint : stone);
                b.bulb({x, 1.27F, -25.02F}, ice, .32F, 8);
            }
        }
        b.box(0, 9.32F, -12, w, .68F, 25, travertine, true);
        b.box(0, 9.48F, .62F, w, .16F, .32F, p.paint);
        b.box(0, 9.77F, .58F, w, .081F, .18F, honey);
        place(b, {0, 10, 0}, 0, 0, [&] { shop_room(b, p); });
        // Public stair in the service court. Connects the Crown walk and
        // the shop level without forcing the player to use an ability.
        if (inner) {
            gallery_stair(b, {-halfW + 2, 10, -15}, {-halfW + 2, 19, -.55F}, 3.4F);
            // The upper door is reached on the open side of the staircase.
            b.box(-halfW + 2, 18.38F, 1, 3.64F, .62F, 3.1F, ivory, true);
        } else {
            gallery_stair(b, {halfW + 2, 0, 0}, {halfW + 2, 10, -19}, 3.8F);
            b.box(halfW + 2, 9.44F, -21, 4.15F, .56F, 4, ivory, true);
        }
        b.box(2, 18.13F, -5.1F, w - 4, .87F, 12, ivory, true);
        if (p.s < 0) {
            waterside(b, p, seed);
            // The lip joins the waterworks promenade one metre below.
            span_deck(b, {0, 10, -23}, {0, 9, -25.04F}, w * .51F, .44F, stone);
        }
        for (float f : sides) {
            if (inner && f < 0)
                continue;
            b.box(f * (halfW - 1.84F), 10, -16.7F, 3.28F, 8.8F, 9.4F, deepBlue, true);
            b.box(f * (halfW - 1.84F), 12, -21.48F, 3.26F, .32F, .27F, p.paint);
        }
        for (int i = 0; i < p.floors; ++i) {
            const float y = 19.F + i * 5.44F;
            const float back = i == 0 ? -9.F : i == p.floors - 1 ? -13.F : -10.F;
            const float breadth = w - (i == p.floors - 1 ? 5.F : 2.F);
            const float mid = (back - 22) * .5F;
            if (damaged && i == p.floors - 1) {
                place(b, {.5F, y, mid}, .24F, -.17F, [&] {
                    b.box(0, .1F, 0, breadth, .82F, 10, ivory, true);
                    for (int j = -2; j <= 2; ++j)
                        b.box(j * breadth * .19F, .68F, 1, .38F, 2.3F + float(j + 2), .46F, iron,
                              true);
                    b.box(-1, 1.2F, -2, breadth * .51F, 5, 4.23F, soot, true);
                    b.box(-1, 5.21F, -2, breadth * .53F, .61F, 4.8F, copper, true);
                });
                continue;
            }
            b.box(0, y, mid, breadth, 5.44F, back + 22, deepBlue, true);
            b.box(0, y, mid, breadth + .9F, .84F, back + 23.75F, ivory, true);
            for (int j = 0; j < int(breadth / 2.78F); ++j) {
                float x = 1.68F - breadth * .5F + j * 2.78F;
                const auto n = hash(seed + j + i * 44);
                for (float f : sides) {
                    const auto at = Vec3{x, y + 1.13F, f > 0 ? back + .04F : -22.04F};
                    b.panel(at, north * f, 2.55F, 3.67F, glass, n % 4 ? solar : tungsten);
                    if (x < -w * .5F + 4.6F || n % 6 == 0)
                        b.glow(at + up * 1.85F + north * (f * .02F), north * f, 2.22F, 3.46F,
                               tungsten, Block::Kind::window);
                    b.box(x + 1.26F, y + 1, at.z, .15F, 4.26F, .25F, copper);
                    b.box(x, y + 4.78F, at.z, 2.74F, .32F, .31F, iron);
                }
            }
            for (float f : sides)
                b.box(f * breadth * .5F, y + .72F, mid, .87F, 4.8F, back + 22.6F, ivory);
            if (p.s < 0 && (i + seed) % 2 == 0) {
                const float x = (seed % 3 == 1 ? 1.F : -1.F) * breadth * .19F;
                const float span = breadth * .51F;
                b.box(x, y + .13F, -23.04F, span, .55F, 2.42F, ivory, true);
                b.box(x, y + .68F, -24.04F, span, 1.06F, .31F, p.paint, true);
                b.box(x, y + 1.74F, -24.04F, span, .13F, .39F, brass);
                place(b, {x, y + 1.86F, -24.26F}, 3.14159F, 0,
                      [&] { spill_ivy(b, {0, 0, 0}, span * .86F, seed + i); });
            }
            if (i == 0 || (i + seed) % 3 == 0) {
                b.box(0, y, back + 1.15F, breadth, .43F, 2.82F, alabaster, true);
                b.box(0, y + .43F, back + 2.37F, breadth, .66F, .69F, p.paint, true);
                b.box(0, y + 1.05F, back + 2.37F, breadth, .4F, .69F, pine);
                spill_ivy(b, {0, y + 1.22F, back + 2.73F}, breadth * .82F, seed + i);
            }
        }
        if (!damaged) {
            const float roof = 19 + p.floors * 5.44F;
            b.box(0, roof, -17.5F, w - 3.5F, .51F, 11.5F, ivory, true);
            b.box(-1, roof + .51F, -18, w * .49F, 1.68F, 5, iron, true);
            for (int i = 0; i < 6; ++i)
                b.box(-1, roof + .6F + .24F * i, -18, w * .51F, .12F, 5.27F, stone);
        }
        if (inner) {
            const float dx = p.x > 0 ? 1.F : -1.F;
            garden_tree(b, {dx * (halfW - 4), 19, -3.85F}, 6.6F, seed, p.s < 0);
            planter(b, dx * (halfW - 4), 19, -3.85F, 4.4F, 3.5F, seed);
            if (p.use == Shop::florist || p.use == Shop::coffee)
                for (int k = -5; k < 6; ++k)
                    place(b, {k * 1.11F, 15.24F, .4F}, 1.57F, -.24F,
                          [&] { b.box(1, 0, 0, 2.12F, .18F, 1.13F, k % 2 ? c : ivory, true); });
        }
    });
}
