// The old waterworks carry the upper boulevard. Its open arches let pilots
// cut underneath to the houses, with a second fight on the tenements above.
constexpr Color mulberry{.57F, .075F, .16F}, granite{.27F, .25F, .28F},
    alabaster{.89F, .815F, .68F}, bronze{.68F, .38F, .17F}, bark{.27F, .16F, .125F},
    fern{.32F, .51F, .095F}, lime{.66F, .79F, .19F}, petal{1.F, .68F, .70F};

float foliage_noise(unsigned seed) {
    return (hash(seed) & 1023u) / 1023.F;
}

// Drooping tendrils break up the long horizontal edges of planters. The
// positive-Z lip is their origin, so the same clumps rotate with the building.
void spill_ivy(Block &b, Vec3 lip, float width, unsigned seed) {
    if (!b.draw)
        return;
    for (int strand = 0; strand < int(width * 2.5F); ++strand) {
        const auto n = hash(seed + strand * 11);
        const float dx = (foliage_noise(n) - .5F) * width;
        const float h = .51F + 2.35F * foliage_noise(n + 1);
        const auto p = lip + Vec3{dx, .18F, .09F + .18F * foliage_noise(n + 2)};
        const auto c = mix(fern, pine, foliage_noise(n + 3));
        b.box(p.x, p.y - .12F, p.z - .18F, .49F, .28F, .53F, tint(c, 1.22F));
        Vec3 prev = p;
        for (int k = 1; k <= int(3 * h); ++k) {
            const auto next =
                p + Vec3{.13F * std::sin(strand + k * 1.6F), -.31F * k, .05F * std::sin(k * .84F)};
            const float reach = (k % 2 ? 1 : -1) * (.31F - .018F * k);
            const auto leaf = prev + Vec3{reach, -.14F, .07F};
            const auto color =
                n % 11 == 0 && k == 2 ? petal : tint(c, .9F + .36F * foliage_noise(n + k));
            b.quad(next, leaf, prev, leaf - east * (reach * 1.58F), tint(color, .68F), color);
            b.quad(prev, leaf, next, leaf - east * (reach * 1.58F), color, tint(color, .68F));
            prev = next;
        }
    }
}

void garden_tree(Block &b, Vec3 base, float h, unsigned seed, bool blossom) {
    // Branches have independent silhouettes. The darker lower crown and
    // smaller sunlit tips read as foliage both from below and from the roofs.
    const auto fork = base + Vec3{.025F * h, h * .32F, -.035F * h};
    b.bar(base, fork, h * .068F, bark, true);
    b.bar(fork, base + up * (.69F * h), h * .045F, oak, true);
    if (!b.draw)
        return;
    const Color dark = blossom ? mulberry : Color{.085F, .266F, .106F};
    const Color mid =
        blossom ? Color{.98F, .265F, .40F} : mix(fern, jade, .34F * foliage_noise(seed));
    const Color light = blossom ? petal : mix(lime, fern, foliage_noise(seed + 2) * .52F);
    const int count = h >= 8 ? 11 : 7;
    for (int i = 0; i < count; ++i) {
        const auto n = hash(seed + i * 117);
        const float a = i * 2.39996F + seed * .62F;
        const float t = i / float(count - 1);
        const Vec3 radial{std::cos(a), 0, std::sin(a)};
        const auto elbow =
            fork + radial * (h * (.084F + .065F * foliage_noise(n))) + up * (h * (.06F + .23F * t));
        const auto center =
            base + up * (h * (.53F + .33F * t + .09F * foliage_noise(n + 1))) +
            radial * (h * (.29F - .24F * t * t) * (.70F + .56F * foliage_noise(n + 2)));
        b.bar(fork, elbow, h * .034F, bark);
        b.bar(elbow, center, h * .021F, oak);
        const float r = h * (.095F + .064F * foliage_noise(n + 3));
        b.box(center.x, center.y - r * .7F, center.z, r * 1.82F, r, r * 1.8F,
              mix(dark, mid, .35F + .34F * t));
        for (int k = 0; k < 9; ++k) {
            const auto m = n + k * 13;
            const float ring = k * 2.39F + a;
            const Vec3 offset{std::cos(ring), 0, std::sin(ring)};
            const auto p = center + (offset * (.42F + .59F * foliage_noise(m)) +
                                     up * (foliage_noise(m + 1) - .52F)) *
                                        r;
            const float size = (.5F + .62F * foliage_noise(m + 2)) * r;
            const auto color = mix(mid, light, .2F + .68F * foliage_noise(m + 3));
            b.box(p.x, p.y - size * .32F, p.z, size, size * .85F, size * .95F,
                  tint(color, .73F + .25F * t + .13F * (k % 2)));
            const auto tip = p + offset * (size * .55F);
            b.box(tip.x, tip.y + size * .2F, tip.z, .32F * size, .32F * size, .31F * size, color);
        }
    }
}

// An oval masonry bed, one sloping seam of brass and a fringe of dwarf shrubs.
void orchard_island(Block &b, Vec3 p, float rx, float rz, float height, unsigned seed) {
    const auto edge = [=](int i) {
        const float a = i * std::numbers::pi_v<float> / 16;
        return p + Vec3{rx * std::cos(a), 0, rz * std::sin(a)};
    };
    const auto top = up * height;
    for (int i = 0; i < 32; ++i) {
        const auto a = edge(i), c = edge(i + 1);
        b.quad(c, a, a + top, c + top, granite, alabaster, true);
        if (b.draw) {
            for (auto point : {p, c, a})
                b.draw->vertices.push_back({point + top, up, bark});
            b.bar(c + top, a + top, .25F, enamel);
            b.bar(c + top * .75F, a + top * .75F, .12F, bronze);
            const auto bud = (c + a) * .44F + p * .12F;
            auto n = hash(seed + i * 17);
            const float h = .24F + (n % 11) * .06F;
            b.box(bud.x, p.y + height, bud.z, 1.12F, h, .93F, mix(pine, fern, foliage_noise(n)));
            if (n % 3)
                b.box(bud.x, p.y + height + h, bud.z, .27F, .2F, .28F, n % 5 ? petal : honey);
        }
        auto &shape = b.shape;
        const auto v = static_cast<unsigned>(shape.collisionVertices.size());
        shape.collisionVertices.insert(shape.collisionVertices.end(), {p + top, c + top, a + top});
        shape.collisionIndices.insert(shape.collisionIndices.end(), {v, v + 1, v + 2});
    }
}

// A stepped stone race with suspended sheets of water, whitewater at the
// lips and broken highlights on the plunge pools. The upper reservoir is
// fed from under the crossing. The cataract is on the outer wall, leaving
// a path around its rear at ground level.
void falls(Block &b) {
    constexpr Color lagoon{.014F, .565F, .64F}, deep{.014F, .26F, .34F};
    const auto trough = [&](float x, float z, float width, float d, float level) {
        b.box(x, 9, z, width, level - 9, d, solar, true);
        if (!b.draw)
            return;
        const float left = x - width * .5F, far = z + d * .5F;
        b.plane(x, level + .024F, z, width, d, lagoon);
        for (float s : sides) {
            b.box(x + s * width * .5F, level - .4F, z, .44F, .51F, d, porcelain);
            b.box(x + s * width * .5F, level + .11F, z, .24F, .055F, d, honey);
        }
        b.box(x, level - .7F, far, width, .58F, .11F, granite);
        b.box(x, level - .81F, far, width, .12F, .13F, brass);
        for (int k = 0; k < int(width * d * 1.3F); ++k) {
            const auto n = hash(k + unsigned(width * 23));
            b.plane(left + .7F + foliage_noise(n) * (width - 1.4F), level + .042F,
                    far - .11F - foliage_noise(n + 10) * (d - .22F), .18F + (n % 9) * .11F,
                    .035F + (n % 5) * .018F,
                    n % 7 ? mix(lagoon, mint, foliage_noise(n + 5)) : foam);
        }
    };
    const auto sheet = [&](float x, float z, float w, float upper, float lower, float span) {
        if (!b.draw)
            return;
        // Ballistic parabolas, varied in speed to divide the fall into ribbons.
        for (int i = 0; i < int(w * 6); ++i) {
            const auto n = hash(i + unsigned(11 * upper));
            const float reach = span * (.75F + .30F * foliage_noise(n));
            const auto ribbon = [=](int j) {
                const float t = j * .2F;
                return Vec3{x - w * .5F + i / 6.F, std::lerp(upper + .06F, lower, t * t),
                            z + t * reach};
            };
            const auto color = mix(lagoon, foam, std::pow(foliage_noise(n + 1), 2.F));
            const auto dx = east * .19F;
            for (int j = 0; j < 5; ++j) {
                const auto a = ribbon(j), c = ribbon(j + 1);
                b.quad(c, c + dx, a + dx, a, mix(color, foam, j * .17F),
                       !j ? foam : mix(deep, color, .83F));
            }
            const auto end = ribbon(5);
            b.box(end.x, lower, end.z, .36F, .035F + (n % 9) * .05F, .35F + (n % 5) * .21F,
                  n % 2 ? foam : ice);
            for (int k = 0; k < 2; ++k) {
                const float size = .04F + .09F * foliage_noise(n + k);
                b.box(end.x, lower + .14F + .82F * foliage_noise(n + k + 1),
                      end.z + .91F * foliage_noise(n + k + 2), size, size, size, foam);
            }
        }
    };
    // Main pool, marble terracing and ducts under the spillway.
    trough(-1, -66, 15, 8, 9.58F);
    trough(-1, -70.8F, 11, 4, 11.5F);
    trough(-1, -73.95F, 8.5F, 3.5F, 14.2F);
    b.box(-1, 14, -75.45F, 6.8F, 4.55F, 1.31F, deep, true);
    b.box(-1, 18.12F, -75.35F, 8, .44F, 1.92F, bronze, true);
    b.box(-1, 18.47F, -75.35F, 8, .17F, 2.18F, porcelain);
    sheet(-1, -74.35F, 6, 18.64F, 14.2F, 1.38F);
    sheet(-1, -72.22F, 7.5F, 14.2F, 11.5F, 1.48F);
    for (float s : sides) {
        sheet(-1 + s * 2.37F, -68.81F, 4, 11.5F, 9.58F, 1.48F);
        b.box(-1 + 7.42F * s, 9.2F, -62.2F, .71F, 1.1F, .71F, granite, true);
        b.bulb({-1 + 7.42F * s, 10.34F, -62.2F}, mint, .32F, 8);
    }
    b.box(-1, 9, -61.91F, 15, .57F, .38F, alabaster, true);
    // Pilot stepping stones lead between the terraces.
    for (int i = 0; i < 3; ++i) {
        const auto at = Vec3{(i % 2 ? -1.92F : -.52F), 9.58F, -63.6F - i * 1.98F};
        b.drum(at, .98F, .19F + i * .27F, enamel, true, 8);
    }
    for (float s : sides) {
        const float x = s < 0 ? -23.F : 19.F;
        const float z = s < 0 ? -66.F : -68.F;
        const float w = s < 0 ? 7.4F : 6.5F;
        orchard_island(b, {x, 9, z}, w, 5.7F, 1.42F, unsigned(x + 30));
        garden_tree(b, {x, 10.42F, z}, s < 0 ? 15.3F : 17.4F, s < 0 ? 217 : 310, s < 0);
        for (int k = 0; k < 3; ++k) {
            const auto base = Vec3{x + (k - 1) * 2.36F, 10.42F, z + 3.1F};
            b.drum(base, .61F, .8F, granite, true, 7);
            b.drum(base + up * .77F, .66F, .24F, brass, false, 7);
            for (int n = 0; n < 11; ++n) {
                const auto leaf = Vec3{std::cos(n * 2.F), .46F + (n % 5) * .25F, std::sin(n * 2.F)};
                b.bar(base + up * .93F, base + up * .93F + leaf, .24F, n % 2 ? fern : jade);
            }
        }
    }
}

// A copper safety band, terrazzo inlay and low honey-coloured balustrades
// describe the actual grade instead of fighting the ramp with step collision.
void aqueduct(Block &b) {
    constexpr float left = -28, right = 19;
    constexpr float nearZ = -75.5F, farZ = -86.5F;
    b.box(-4.5F, 18.8F, -81, 47, 1.2F, 11, alabaster, true);
    ramp_x(b, -60, left, farZ, nearZ, 9, 20, 8.5F, chalk);
    ramp_x(b, right, 51, farZ, nearZ, 20, 9, 8.5F, chalk);
    for (float x : {left, right})
        b.box(x, 9, -81, 1, 10, 11, granite, true);
    for (float x : {-20.F, -1.F, 15.F}) {
        b.box(x, 9, -81, 2.3F, 10, 10.8F, granite, true);
        for (float sign : sides) {
            b.bar({x, 15, -80}, {x + sign * 3.6F, 18.75F, -80}, 1.31F, alabaster, true);
            b.box(x, 9.4F, -81 + sign * 5.36F, 1.62F, 6.12F, .13F, bronze);
            b.box(x, 10.85F, -81 + sign * 5.47F, .25F, 4.24F, .06F, honey);
        }
    }
    const auto grade_at = [](float x) {
        return 9.F + 11.F * std::clamp(std::min(x + 60, 51 - x) / 32, 0.F, 1.F);
    };
    for (float sign : sides) {
        const auto edge = -81 + sign * 5.37F;
        for (const auto &pair :
             std::array{std::pair{-60.F, left}, std::pair{left, right}, std::pair{right, 51.F}}) {
            const float x0 = pair.first, x1 = pair.second;
            const auto a = Vec3{x0, grade_at(x0), edge};
            const auto c = Vec3{x1, grade_at(x1), edge};
            b.bar(a + up * .075F, c + up * .075F, .22F, bronze);
            b.bar(a - up * .33F, c - up * .33F, .48F, porcelain);
            b.bar(a - up * .78F, c - up * .78F, .37F, bronze);
            for (float offset : {.57F, 1.15F}) {
                const auto d = north * (-sign * offset) + up * .028F;
                b.bar(a + d, c + d, .055F, granite);
            }
            // A second way onto the bridge from the upper apartments.
            if (x0 == left && sign < 0)
                continue;
            for (int i = 0; i < 7; ++i) {
                if (x0 == left && (i == 1 || i == 5))
                    continue;
                const auto p = a + (c - a) * (i / 7.F), q = a + (c - a) * ((i + 1) / 7.F);
                b.bar(p, p + up, .17F, iron, true);
                b.bar(p + up, q + up, .16F, honey, true);
                b.bar(p + up * .38F, q + up * .38F, .18F, iron);
                if (i == 3 || i == 4) {
                    b.bar(p + up * .45F, q + up * .45F, .88F, porcelain, true);
                    b.bar(p + up * .94F, q + up * .94F, .11F, bronze);
                }
            }
        }
        const float x0 = sign < 0 ? -60.F : 19.F;
        for (int i = 0; i < 11; ++i) {
            const float x = x0 + i * 3.F;
            b.bar({x, grade_at(x) + .038F, -85.9F}, {x, grade_at(x) + .038F, -76.1F}, .058F,
                  bronze);
            if (!i || i == 10)
                continue;
            for (float z : {nearZ, farZ}) {
                b.box(x, 9, z, .24F, grade_at(x) - 9, .24F, granite);
                b.box(x, grade_at(x) - .67F, z, .46F, .48F, .37F, honey);
            }
        }
    }
    // An ivy fringe suspended over the culverts, lit from below.
    for (float x : {-23.F, -12.F, 9.F, 16.F}) {
        spill_ivy(b, {x, 18.93F, nearZ}, 4.8F, unsigned(x + 30));
        b.bulb({x, 18.42F, -78}, honey, .38F, 11);
        b.box(x, 18.64F, -81, .31F, .17F, 8, honey);
    }
}

// Broken-down into bays rather than mapped windows. Individual louvres,
// curtained panes and soffits have a silhouette from the street below.
void garden_residences(Block &b) {
    struct Housing {
        float x, width, depth;
        int floors;
        Color trim;
    };
    constexpr std::array streets{Housing{-114, 21, 7, 4, oak},    Housing{-93, 20, 11, 6, mulberry},
                                 Housing{-74, 17, 6, 3, amber},   Housing{-55, 20, 14, 4, jade},
                                 Housing{-32, 24, 18, 7, bronze}, Housing{-10, 18, 9, 5, granite},
                                 Housing{10, 21, 5, 6, brass},    Housing{29, 16, 10, 4, jade},
                                 Housing{54, 32, 9, 3, plum},     Housing{83, 24, 15, 6, amber},
                                 Housing{105, 19, 8, 5, oak},     Housing{123, 15, 13, 3, bronze}};
    b.box(0, 8.8F, -95, 244, 10.9F, 2.05F, granite, true);
    if (!b.draw)
        return;
    for (auto [x, w, d, floors, trim] : streets) {
        const float roof = 9 + 5.5F * floors;
        const int rooms = int(w / 4);
        auto seed = unsigned(x + 125);
        const float width = w / rooms;
        b.box(x, 9, -94.3F - d * .5F, w, roof - 9, d, solar);
        b.box(x, roof, -94 - d * .5F, w + .4F, .64F, d + .8F, enamel);
        b.box(x + 1.1F, roof + .64F, -94 - d * .5F, w * .44F, 1.36F, d * .75F, iron);
        const float flank = x + (w * .5F - 1.21F) * (seed % 3 ? -1 : 1);
        b.box(flank, 9, -94.08F, 2.5F, roof - 8.55F, 1.14F, alabaster);
        b.box(flank, 11, -93.48F, .8F, roof - 11, .15F, trim);
        for (int k = 0; k < floors; ++k) {
            const float y = 9 + 5.5F * k;
            const bool porch = k > 1 && (k >= 4 || std::abs(x) > 60) && (seed + k) % 3 != 2;
            b.box(x, y, -94.44F, w, .5F, 2, alabaster);
            b.box(x, y + .51F, -94.4F, w, .22F, 1.5F, trim);
            for (int i = 0; i < rooms; ++i) {
                const float at = x + (i + .5F) * width - .5F * w;
                const auto n = hash(seed + k * 53 + i * 97);
                const bool lit = n % 7 < 3;
                b.panel({at, y + .77F, -93.82F}, north, width - .19F, 4.18F, lit ? oak : solar,
                        lit ? honey : Color{.27F, .47F, .57F});
                b.box(at - width * .48F, y, -93.84F, .22F, 5.44F, .31F, iron);
                b.box(at, y + 1.61F, -93.72F, width - .2F, .13F, .13F, basalt);
                if (n % 5 == 0) {
                    b.box(at - .24F * width, y + .76F, -93.71F, .41F * width, 4.12F, .24F, trim);
                    for (int strip = 0; strip < 5; ++strip)
                        b.box(at - .24F * width, y + 1.06F + strip * .82F, -93.58F, .41F * width,
                              .12F, .14F, bronze);
                }
                if (lit) {
                    b.box(at + .57F, y + 2.63F, -93.69F, .08F, 2.73F, .13F, brass);
                    b.box(at + .57F, y + 2.56F, -93.63F, 1.11F, .37F, .29F, enamel);
                }
            }
            if (porch) {
                const float shift = (seed + k) % 2 ? .11F : -.11F;
                const float length = w * .73F;
                b.box(x + w * shift, y, -92.25F, length, .57F, 4.38F, porcelain);
                b.box(x + w * shift, y + .51F, -90.42F, length, .96F, .73F, trim);
                b.box(x + w * shift, y + 1.47F, -90.42F, length, .16F, .81F, bronze);
                b.box(x + w * shift, y + 1.65F, -90.42F, length * .94F, .45F, .77F, fern);
                spill_ivy(b, {x + w * shift, y + 1.61F, -90.01F}, 3.2F, seed + k);
            }
        }
    }
}

// Visual risers share a continuous sloping collider. The contrasting nose
// is a guide on the return climb through the dark apartments.
void terrace_stair(Block &b, float from, float to, float z, float width, float y, float h) {
    const float x0 = std::min(from, to), x1 = std::max(from, to);
    const float y0 = from < to ? y : y + h, y1 = from < to ? y + h : y;
    const float front = z + width * .5F;
    b.quad({x0, y0, front}, {x1, y1, front}, {x1, y1, front - width}, {x0, y0, front - width},
           granite, granite, true, false);
    const int count = int(h * 4);
    const float dx = (to - from) / count;
    for (int i = 0; i < count; ++i) {
        const float step = y + h * (i + 1.F) / count;
        const float mid = from + (i + .5F) * dx;
        b.box(mid, step - .52F, z, std::abs(dx), .52F, width, granite);
        b.box(mid, step - .055F, z, std::abs(dx), .055F, width, alabaster);
        b.box(mid - dx * .46F, step - .16F, z, .067F, .08F, width - .33F, honey);
    }
    for (float s : sides) {
        const float edge = z + s * width * .5F;
        b.bar({from, y - .14F, edge}, {to, y + h - .14F, edge}, .47F, bronze, true);
        b.bar({from, y + .85F, edge}, {to, y + h + .85F, edge}, .12F, honey, true);
        for (int i = 0; i <= 6; ++i) {
            const auto p = Vec3{std::lerp(from, to, i / 6.F), y + h * i / 6, edge};
            b.bar(p, p + up * .85F, .11F, iron);
        }
    }
}

void terrace_apartment(Block &b, float x, float y, float length, Color trim, bool gallery) {
    const float left = x - length * .5F;
    for (float s : sides) {
        const float jamb = x + s * (length * .5F - .28F);
        b.box(jamb, y, -91.26F, .56F, 5, 4.78F, alabaster, true);
        b.box(jamb, y + 1, -88.86F, .24F, 3, .17F, honey);
        const float front = x + s * (length * .5F - 1.65F);
        b.box(front, y, -89.27F, 2.48F, 1, .57F, trim, true);
        b.box(front, y + 1, -89.27F, 2.6F, .19F, .66F, bronze);
        b.box(front, y + 1, -89.27F, .21F, 4, .23F, iron, true);
    }
    b.box(x, y + 4.89F, -90.34F, length, .61F, 7.38F, enamel, true);
    b.box(x, y + 4.67F, -87.24F, length, .24F, 1.1F, bronze);
    b.box(x, y + 4.07F, -89.65F, length, .82F, .64F, trim, true);
    b.box(x, y + 4.36F, -89.27F, length - .43F, .14F, .13F, honey);
    b.plane(x, y + .037F, -91.44F, length - .62F, 4.84F, oak);
    // Stools, half-drawn foldaway desk and a pendant lamp.
    const float desk = left + 2.45F;
    b.box(desk, y, -92.8F, 3.8F, 1.04F, 1.5F, bark, true);
    b.box(desk, y + 1.03F, -92.8F, 4, .16F, 1.6F, enamel);
    b.drum({desk, y, -91.14F}, .11F, .68F, bronze, true, 8);
    b.drum({desk, y + .68F, -91.14F}, .45F, .21F, trim, true, 8);
    b.box(desk, y + 3.12F, -91.7F, .06F, 1.88F, .06F, basalt);
    b.drum({desk, y + 3.12F, -91.7F}, .65F, .29F, bronze, false, 10);
    b.bulb({desk, y + 3, -91.7F}, honey, .23F, 8);
    const float caseX = x + length * .5F - 2.16F;
    if (gallery) {
        // Records and art books abandoned when evacuation was ordered.
        b.box(caseX, y, -92.97F, 2.8F, 3.25F, 1, bark, true);
        for (int row = 0; row < 4; ++row) {
            b.box(caseX, y + .14F + row * .71F, -92.37F, 2.8F, .074F, .54F, bronze);
            for (int i = 0; i < 10; ++i) {
                const auto n = hash(13 * row + i);
                if (n % 9)
                    b.box(caseX - 1.21F + i * .26F, y + .19F + row * .71F, -92.32F, .21F,
                          .31F + (n % 6) * .05F, .33F, n % 4 ? n % 2 ? azure : trim : enamel);
            }
        }
    } else {
        b.box(caseX, y, -92.37F, 2.88F, .54F, 1.63F, trim, true);
        b.box(caseX, y + .54F, -93, 2.88F, .83F, .42F, trim, true);
        b.box(caseX + 1.06F, y + .54F, -92.46F, .6F, .45F, .7F, petal);
        b.panel({caseX, y + 1.77F, -93.09F}, north, 2.56F, 1.66F, plum, honey);
    }
}

void terraces(Block &b) {
    garden_residences(b);
    // East and west staircases emerge on opposite sides of the aqueduct.
    b.box(-91, 13.88F, -90, 38, .62F, 7.6F, alabaster, true);
    terrace_stair(b, -56, -72, -90.75F, 4, 9, 5.5F);
    terrace_apartment(b, -98, 14.5F, 15, plum, true);
    terrace_apartment(b, -81, 14.5F, 14, bronze, false);
    b.box(-103.5F, 13.88F, -85.11F, 3, .62F, 3.19F, alabaster, true);
    terrace_stair(b, -102, -86, -84.95F, 2.46F, 14.5F, 5.5F);
    b.box(-80, 19.42F, -85.47F, 12, .58F, 3.45F, alabaster, true);
    for (float x : {-109.F, -91.F, -74.F}) {
        b.box(x, 9, -89.21F, .67F, 5.24F, 1.84F, granite, true);
        b.box(x, 9, -88.26F, .33F, 4.7F, .16F, bronze);
    }
    b.box(-4.5F, 19.43F, -90.26F, 47, .57F, 7.52F, alabaster, true);
    terrace_apartment(b, -1, 20, 13, jade, false);
    terrace_apartment(b, 12, 20, 12, plum, true);
    terrace_stair(b, -23.5F, -7.5F, -91, 3.52F, 20, 5.5F);
    for (float x : {-23.F, -5.F, 16.F}) {
        b.box(x, 9, -92, 1.2F, 10.47F, 2.62F, granite, true);
        for (float y : {12.5F, 16.2F}) {
            b.box(x, y, -90.7F, 1.17F, .44F, .31F, bronze);
            b.bulb({x, y, -90.3F}, honey, .2F, 8);
        }
    }
    // Continuous arcade along the rear of the boulevard connects back to
    // ground level without requiring a grapple or a blind drop onto a Titan.
    terrace_stair(b, 51, 19, -91.12F, 3.98F, 9, 11);
    terrace_apartment(b, 62, 9, 14, amber, true);
    terrace_apartment(b, 78, 9, 16, oak, false);
    terrace_apartment(b, 96, 9, 15, plum, false);
    b.box(78, 14.12F, -86.57F, 10, .38F, 2.72F, alabaster, true);
    b.box(85.05F, 13.89F, -85.61F, 6.9F, .61F, 3.81F, alabaster, true);
    terrace_stair(b, 104, 88.5F, -85.F, 2.35F, 9, 5.5F);
    spill_ivy(b, {-76, 19.96F, -85.64F}, 6, 57);
    spill_ivy(b, {-97, 14.5F, -86.19F}, 6, 58);
    spill_ivy(b, {78, 14.5F, -85.13F}, 7, 59);
    spill_ivy(b, {5, 25.44F, -86.58F}, 4, 61);
}

// The western teahouse survives under folded metal parasols. Its service
// counter is hard cover and a second pass runs behind the till.
void tea_house(Block &b) {
    place(b, {-90, 9, -67}, -.21F, 0, [&] {
        b.drum({0, 0, 0}, 7, .21F, alabaster, true, 28);
        b.drum({0, .21F, 0}, 6.71F, .03F, oak, false, 28);
        b.box(0, .21F, -1, 7, 1.24F, 1, bark, true);
        b.box(0, 1.45F, -1, 7.2F, .14F, 1.12F, bronze);
        b.box(-1.6F, 1.59F, -1, 1.36F, .86F, .83F, basalt, true);
        for (int k = 0; k < 6; ++k) {
            b.drum({.16F + k * .5F, 1.59F, -1}, .15F, .25F, enamel, false, 7);
            b.drum({.16F + k * .5F, 1.84F, -1}, .12F, .03F, bark, false, 7);
        }
        for (int pole = 0; pole < 3; ++pole) {
            const Vec3 p{-4.15F + pole * 4.15F, .24F, pole == 1 ? -4.F : 1.62F};
            const float h = pole == 1 ? 7.F : 5.52F;
            b.drum(p, .25F, h, bronze, true);
            b.drum(p, .68F, .62F, granite, true);
            b.bulb(p + up * (h - 1.1F), honey, .37F, 9);
            auto corner = [&](int k, float r, float lift) {
                float a = k * std::numbers::pi_v<float> / 10;
                return p + Vec3{r * std::cos(a), h + lift, r * std::sin(a)};
            };
            for (int k = 0; k < 20; ++k) {
                const auto l = corner(k, .61F, 0), r = corner(k + 1, .61F, 0);
                const auto a = corner(k, 4.23F, 1.62F + .5F * (k % 2)),
                           c = corner(k + 1, 4.23F, 1.62F + .5F * ((k + 1) % 2));
                const auto color = k % 2 ? enamel : pole == 1 ? mulberry : brass;
                b.quad(l, r, c, a, bronze, color, true);
                b.quad(l, a, c, r, color, alabaster);
                b.bar(a, c, .11F, bronze);
                b.bar(l, a, .11F, bark);
            }
        }
        for (float s : sides) {
            const auto table = Vec3{s * 2.5F, .23F, 3.6F};
            b.drum(table, .15F, 1.1F, bronze, true);
            b.drum(table + up * 1.1F, .89F, .11F, porcelain, true);
            b.drum(table + up * 1.21F, .19F, .31F, plum);
            for (float dx : sides)
                b.drum(table + east * (dx * 1.48F), .44F, .58F, oak, true, 8);
        }
    });
    orchard_island(b, {-106.F, 9, -66.F}, 5.5F, 4.5F, 1.1F, 45);
    garden_tree(b, {-106.F, 10.1F, -66.F}, 10.2F, 42, false);
}

// The eastern end was hit. Its surviving stair reaches an exposed flat,
// where the outer wall and the rear stair have fallen through the floor.
void broken_flat(Block &b) {
    const Color smoke{.19F, .14F, .13F};
    b.box(91, 14, -67, 20, .71F, 12, alabaster, true);
    b.box(91, 13.63F, -67, 19.5F, .37F, 11.5F, bronze, true);
    terrace_stair(b, 116, 101, -68, 4, 9, 5.71F);
    for (float s : sides) {
        const float x = 91 + s * 9;
        b.box(x, 9, -71, 1, 5.1F, 3.5F, granite, true);
        b.box(x, 9, -62, 1, 5.1F, 1, alabaster, true);
        b.box(x, 10, -61.5F, .32F, 3, .16F, bronze);
        b.box(x, 14.71F, -71, .86F, 5, 3.5F, porcelain, true);
    }
    b.box(91, 9, -69, 11, 4.63F, .71F, glass, true);
    for (int i = 0; i < 6; ++i) {
        b.box(86.4F + i * 1.81F, 9, -68.5F, .16F, 4.64F, .36F, bronze);
        b.box(87.25F + i * 1.81F, 11, -68.47F, 1.37F, .11F, .19F, sea);
    }
    b.box(89, 14.7F, -72.4F, 14, 4.9F, .74F, oak, true);
    b.box(86, 14.7F, -62, 9, 1.11F, 1.21F, alabaster, true);
    b.box(86, 15.81F, -62, 9, .17F, 1.26F, honey);
    b.box(84, 19.6F, -67, 6, .73F, 11.5F, alabaster, true);
    b.box(85, 14.7F, -62, 1, 5, 1, granite, true);
    b.box(87, 14.7F, -67, 2.17F, .7F, 4.63F, plum, true);
    b.box(86.34F, 15.4F, -67, .74F, .99F, 4.63F, smoke, true);
    b.box(90, 14.7F, -67, 2, .54F, 3, oak, true);
    b.drum({90.3F, 15.24F, -67.4F}, .36F, .62F, amber);
    b.box(92, 19.3F, -72, 13, .4F, 1.4F, smoke, true);
    b.bulb({86, 19.24F, -66}, honey, .25F, 12);
    spill_ivy(b, {85, 15.83F, -61.35F}, 5.32F, 67);
    // One precarious slab leads from the dining room to the exposed roof.
    place(b, {91.8F, 17.18F, -64}, 0, -.49F, [&] {
        b.box(0, 0, 0, 10.7F, .58F, 3.4F, stone, true);
        for (float s : sides)
            b.box(0, .06F, s * 1.72F, 11.82F, .31F, .23F, smoke, true);
        b.box(1, .59F, 0, 7, .13F, 3, granite);
    });
    for (int i = 0; i < 8; ++i) {
        const auto n = hash(i);
        const float x = 91.41F + i * 1.02F;
        const float h = .38F + (n % 7) * .35F;
        b.box(x, 14.7F, -61.61F, .99F, h, 1.2F, i % 3 ? smoke : stone, true);
        b.bar({x, 14.7F + h, -61.64F}, {x + .3F, 15.24F + h, -61.17F}, .11F, iron);
    }
    orchard_island(b, {109, 9, -62.4F}, 3.62F, 3.26F, 1.73F, 16);
    garden_tree(b, {109, 10.73F, -62.4F}, 9.4F, 15, true);
}

void gardens(Block &b) {
    terraces(b);
    aqueduct(b);
    falls(b);
    tea_house(b);
    broken_flat(b);
    // One bend goes around a flowering knoll. Across the pool, a former
    // reading nook pushes the approach in the opposite direction.
    orchard_island(b, {-38, 9, -60}, 6, 5.13F, 2.67F, 124);
    garden_tree(b, {-38, 11.67F, -60}, 12.4F, 87, false);
    orchard_island(b, {34, 9, -50.92F}, 6, 3.88F, 2.51F, 5);
    garden_tree(b, {34, 11.51F, -50.92F}, 11.62F, 62, true);
    for (float s : sides) {
        const auto x = s < 0 ? -53.F : 49.F;
        orchard_island(b, {x, 9, -68.2F}, 6.7F, 4.1F, 1.33F, 75);
        garden_tree(b, {x, 10.33F, -68.2F}, 8.4F, s < 0 ? 113 : 87, s < 0);
        const auto tall = Vec3{x + 4 * s, 10.33F, -68.2F};
        garden_tree(b, tall, 5.4F, 74, s > 0);
        b.box(x, 9, -63.6F, 6.5F, .53F, 1, oak, true);
        b.box(x, 9.53F, -64, 6.5F, .54F, .24F, bronze);
    }
    if (!b.draw)
        return;
    // Follow the two bends with contrasting inlaid borders. Tile seams
    // and fallen petals remain below ankle height.
    constexpr std::array path{Vec3{-116, 9.06F, -55}, Vec3{-70, 9.06F, -55}, Vec3{-45, 9.06F, -52},
                              Vec3{-32, 9.06F, -52},  Vec3{-10, 9.06F, -55}, Vec3{10, 9.06F, -55},
                              Vec3{28, 9.06F, -58},   Vec3{42, 9.06F, -58},  Vec3{65, 9.06F, -55},
                              Vec3{116, 9.06F, -55}};
    for (size_t i = 1; i < path.size(); ++i) {
        const auto a = path[i - 1], c = path[i];
        for (float s : sides) {
            const auto offset = north * (s * 3.6F);
            b.bar(a + offset, c + offset, .094F, bronze);
            b.bar(a + offset + north * (s * .21F), c + offset + north * (s * .21F), .075F, granite);
        }
    }
    for (Vec3 p : {Vec3{-23, 9.08F, -66}, Vec3{34, 9.08F, -50.92F}, Vec3{-53, 9.08F, -68.2F}}) {
        for (int k = 1; k <= 160; ++k) {
            const float a = k * 2.4F;
            const float r = 2 + 11 * foliage_noise(k);
            auto q = p + Vec3{std::cos(a) * r, 0, std::sin(a) * r};
            if (q.z < -47)
                b.plane(q.x, q.y, q.z, .076F + .13F * foliage_noise(k + 1), .119F,
                        k % 3 ? petal : mulberry);
        }
    }
}
