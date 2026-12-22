namespace kilnworks {
using course::origin;
using course::point;
constexpr Color gunmetal{.115F, .145F, .165F}, enamel{.14F, .34F, .39F}, oxide{.61F, .275F, .125F},
    bronze{.76F, .46F, .18F}, glass{.085F, .17F, .22F}, sodium{1.F, .72F, .37F},
    ceramic{.75F, .71F, .60F}, steel{.265F, .285F, .28F};
// The ribbon is one welded collision mesh. Paint and fascia interpolate
// between the same cross sections so there are no step lips on the grades.
void roofs(Yard &y) {
    birch::SectionMesh road{};
    road.section = {37, 0, 0};
    road.revision = 1;
    for (const auto &s : course::deck)
        for (float sign : {-1.F, 1.F})
            road.collisionVertices.push_back(point(s.x + sign * s.halfWidth, s.y, s.z));

    for (unsigned i = 0; i + 1 < course::deck.size(); ++i) {
        const auto a = course::deck[i], b = course::deck[i + 1];
        const unsigned k = i * 2;
        road.collisionIndices.insert(road.collisionIndices.end(),
                                     {k, k + 1, k + 3, k, k + 3, k + 2});
        const auto at = [&](float t, float side, float inset = 0.F, float lift = 0.F) {
            return point(std::lerp(a.x, b.x, t) + side * std::lerp(a.halfWidth, b.halfWidth, t) +
                             inset,
                         std::lerp(a.y, b.y, t) + lift, std::lerp(a.z, b.z, t));
        };
        const auto panel = [&](Vec3 p, Vec3 q, Vec3 r, Vec3 s, Color c, unsigned layer = 0) {
            auto n = normalized(cross(q - p, r - p));
            if (n.y < 0)
                n = -n;
            for (auto v : {p, q, r, p, r, s})
                y.mesh.vertices.push_back({v, birch::encode_voxel_face(n, layer, 1.F), c});
        };
        // Let a pilot ride the diagonals between the straight transfers.
        // The sides follow the actual bearing of the deck. Axis-aligned
        // blocks here would present a row of corners to the wall probe.
        if (i == 14 || i == 15 || i == 21 || i == 22 || i == 28 || i == 29) {
            const float side = (i == 14 || i == 22 || i == 28) ? 1.F : -1.F;
            const auto edge = [&](float t, float lift) { return at(t, 0, side * 8.F, lift); };
            const auto face = [&](Vec3 p, Vec3 q, Vec3 r, Vec3 s, Color c) {
                const auto n = static_cast<unsigned>(road.collisionVertices.size());
                road.collisionVertices.insert(road.collisionVertices.end(), {p, q, r, s});
                road.collisionIndices.insert(road.collisionIndices.end(),
                                             {n, n + 1, n + 2, n, n + 2, n + 3});
                panel(p, q, r, s, c);
            };
            const Vec3 out{side * .65F, 0, 0};
            auto p = edge(0, -.5F), q = edge(1, -.5F), r = edge(1, 4.F), s = edge(0, 4.F);
            if (side < 0) {
                std::swap(p, q);
                std::swap(r, s);
            }
            face(p, s, r, q, side > 0 ? enamel : oxide);
            face(q + out, r + out, s + out, p + out, gunmetal);
            face(s, s + out, r + out, r, steel);
            face(p, p + out, s + out, s, bronze);
            face(q, r, r + out, q + out, bronze);
            for (int rib = 1; rib < 7; ++rib) {
                const float t = rib / 7.F;
                girder(y, edge(t, 0), edge(t, 4), .035F, .075F, gunmetal);
            }
            for (float h : {.48F, 3.55F})
                girder(y, edge(0, h), edge(1, h), .08F, .19F, steel);
        }
        const int bays = std::max(1, int(std::round((a.z - b.z) / 4.F)));
        for (int j = 0; j < bays; ++j) {
            const float t = float(j) / bays, end = float(j + 1) / bays;
            const float seam = t + .055F / (a.z - b.z);
            // Steel infill between precast slabs. Narrow drainage channels
            // sit flush at the edges and leave the full width walkable.
            panel(at(t, -1), at(t, 1), at(seam, 1), at(seam, -1), gunmetal);
            const bool hall = std::ranges::any_of(
                course::halls, [&](auto h) { return a.z < h.nearZ && a.z > h.farZ; });
            const auto strip = [&](float l, float r, Color c, unsigned layer) {
                panel(at(seam, 0, l), at(seam, 0, r), at(end, 0, r), at(end, 0, l), c, layer);
            };
            strip(-1.55F, 1.55F, hall ? Color{.35F, .31F, .27F} : Color{.48F, .44F, .39F}, 4);
            for (float s : {-1.F, 1.F}) {
                strip(s * 1.55F, s * 1.61F, gunmetal, 0);
                strip(s * 1.61F, s * 1.75F, steel, 3);
                panel(at(seam, 0, 1.75F * s), at(seam, s, -.84F * s), at(end, s, -.84F * s),
                      at(end, 0, 1.75F * s), hall ? steel : concrete, hall ? 3 : 1);
                const auto lip = [&](float l, float r, Color c) {
                    panel(at(seam, s, -l * s), at(seam, s, -r * s), at(end, s, -r * s),
                          at(end, s, -l * s), c);
                };
                lip(0, .25F, steel);
                lip(.25F, .61F, gunmetal);
                lip(.61F, .73F, j % 4 ? bronze : steel);
                lip(.73F, .84F, marine);
                for (int slot = 0; slot < 9; ++slot) {
                    const float m = std::lerp(seam, end, (slot + .5F) / 9), v = .065F / (a.z - b.z);
                    panel(at(m, s, -.27F * s, .012F), at(m, s, -.59F * s, .012F),
                          at(m + v, s, -.59F * s, .012F), at(m + v, s, -.27F * s, .012F), steel);
                }
                // Small service hatches on the roof with recessed handles.
                if ((i + j + (s > 0)) % 3 == 0) {
                    const auto hatch = [&](float u, float v, float left, float right, float lift,
                                           Color c) {
                        const float m = std::lerp(t, end, u), n = std::lerp(t, end, v);
                        panel(at(m, 0, s * left, lift), at(m, 0, s * right, lift),
                              at(n, 0, s * right, lift), at(n, 0, s * left, lift), c);
                    };
                    hatch(.1F, .74F, 2.4F, 3.78F, .012F, gunmetal);
                    hatch(.13F, .71F, 2.46F, 3.72F, .021F, steel);
                    for (float l : {2.56F, 3.34F})
                        hatch(.18F, .21F, l, l + .28F, .032F, ink);
                }
            }
        }
        for (float s : {-1.F, 1.F}) {
            panel(at(0, s), at(1, s), at(1, s, 0, -.9F), at(0, s, 0, -.9F), gunmetal);
            girder(y, at(0, s, 0, -.73F), at(1, s, 0, -.73F), .12F, .16F, bronze);
        }
        if (i % 2 == 0) {
            const auto pier = at(0, 0, 0, -1);
            y.art(pier.x, course::fallLimit, pier.z, 2, pier.y - course::fallLimit, 2, gunmetal);
            for (float s : {-1.F, 1.F})
                girder(y, pier - Vec3{0, 3, 0}, at(0, s, -s, -.5F), .7F, .65F, oxide);
        }
    }
    if (!y.physics.set_section_mesh(road))
        throw std::runtime_error("Kilnworks road collision failed");
}

// Scenery uses local X, base Y and centre Z. Keep the distant skyline and
// small fittings out of the pairwise clipping pass for contact surfaces.
void block(Yard &y, float x, float base, float z, float w, float h, float d, Color c) {
    y.mesh.box(point(x - w * .5F, base, z - d * .5F), {w, h, d}, c);
}

// Octagonal mains with flange rings. The change of diameter at each joint
// breaks up highlights even when the line is seen end-on.
void pipe(Yard &y, Vec3 a, Vec3 b, float radius, Color paint) {
    const auto axis = normalized(b - a);
    const auto right =
        normalized(cross(axis, std::abs(axis.y) > .9F ? Vec3{1, 0, 0} : Vec3{0, 1, 0}));
    const auto up = cross(axis, right);
    const auto tube = [&](Vec3 start, Vec3 end, float r, Color color) {
        const auto radial = [&](int j) {
            const float angle = j * std::numbers::pi_v<float> * .25F;
            return (right * std::cos(angle) + up * std::sin(angle)) * r;
        };
        for (int j = 0; j < 8; ++j) {
            const auto u = radial(j), v = radial(j + 1);
            const auto n = normalized(u + v);
            for (auto p : {start + u, start + v, end + v, start + u, end + v, end + u})
                y.mesh.vertices.push_back({p, n, color});
            facet(y, start, start + v, start + u, steel);
            facet(y, end, end + u, end + v, steel);
        }
    };
    tube(a, b, radius, paint);
    const int joints = std::max(1, int(length(b - a) / 8));
    for (int i = 0; i < joints; ++i) {
        const auto p = a + (b - a) * ((i + .5F) / joints);
        tube(p - axis * .14F, p + axis * .14F, radius * 1.19F, gunmetal);
    }
}

void truss(Yard &y, float x, float h, float z, float width, float height, Color c) {
    for (float lift : {0.F, height})
        block(y, x, h + lift, z, width, .34F, .56F, c);
    const int n = int(width / 3.F);
    for (int i = 0; i < n; ++i) {
        const float u = x - width * .5F + width * i / n;
        girder(y, point(u, h + (i % 2 ? height : 0), z),
               point(u + width / n, h + (i % 2 ? 0 : height), z), .28F, .18F, c);
    }
}

void run_wall(Yard &y, float center, float side, float offset, float nearZ, float farZ, float top,
              Color c) {
    const float x = center + side * offset, z = (nearZ + farZ) * .5F, d = nearZ - farZ;
    // Flush ceramic wear plates between exposed steel channels. Nothing
    // protrudes from the face at pilot height.
    y.solid(origin + x, -7, z, .75F, top + 7, d, c);
    y.art(origin + x, top - .29F, z, .75F, .29F, d, gunmetal);
    y.art(origin + x, top - .57F, z, .75F, .23F, d, bronze);
    y.art(origin + x, top - 4.7F, z, .75F, .62F, d, steel);
    y.art(origin + x, top - 4.37F, z, .75F, .1F, d, ceramic);
    for (float pos = nearZ - 1.7F; pos > farZ + .6F; pos -= 3.6F) {
        const float face = x - side * .38F;
        block(y, x + side * .52F, -7, pos, .29F, top + 7, .35F, gunmetal);
        for (float h : {top - 1.1F, top - 5.6F, top - 9.4F}) {
            block(y, face, h, pos, .018F, .14F, .79F, ink);
            block(y, face - side * .01F, h + .04F, pos, .022F, .056F, .52F, steel);
        }
    }
    for (float end : {nearZ, farZ})
        y.art(origin + x, -7, end + (end == nearZ ? -.16F : .16F), .75F, top + 7, .32F, gunmetal);
    for (int j = 0; j < 4; ++j) {
        const float h = top - 3.8F + .48F * j;
        girder(y, point(x - .34F, h, nearZ + .018F), point(x + .34F, h + .26F, nearZ + .018F),
               .024F, .2F, bronze);
    }
}

void cranes(Yard &y) {
    for (auto p : course::anchors) {
        const float x = p.x - origin;
        const float high = p.y + 4.5F;
        for (float s : {-1.F, 1.F}) {
            const float post = x + s * 13;
            y.solid(origin + post, -15, p.z, .92F, high + 15, .94F, marine);
            block(y, post, -9, p.z + .51F, .52F, high + 9, .1F, oxide);
            girder(y, point(post, high - 4, p.z), point(post - s * 4, high, p.z), .51F, .42F,
                   steel);
            girder(y, p + Vec3{s * .97F, 1, 0}, p + Vec3{s * .97F, 4.6F, 0}, .095F, .095F, ink);
            block(y, x + s * .97F, p.y + 1.16F, p.z, .24F, 1.18F, .28F, steel);
        }
        truss(y, x, high, p.z, 27, 1.65F, oxide);
        block(y, x, high - .41F, p.z, 4.7F, 1.26F, 2.1F, gunmetal);
        block(y, x, high - .13F, p.z + 1.14F, 3.78F, .74F, .24F, bronze);
        y.solid(p.x, p.y - 1.25F, p.z, 3, 2.5F, .75F, gunmetal);
        block(y, x, p.y - .54F, p.z + .385F, 2.83F, 1.52F, .04F, oxide);
        for (int i = -2; i <= 2; ++i)
            girder(y, p + Vec3{i * .53F - .21F, -.5F, .42F}, p + Vec3{i * .53F + .21F, .92F, .42F},
                   .026F, .24F, ink);
    }
    for (auto g : {course::start, course::finish}) {
        const float x = origin + g.x;
        for (float s : {-1.F, 1.F}) {
            const float post = x + s * (g.halfWidth + .5F);
            y.solid(post, -10, g.z, .88F, 20 + g.y, 1.15F, marine);
            y.art(post, g.y, g.z + .59F, .54F, 3.4F, .08F, gunmetal);
            for (int j = 0; j < 3; ++j)
                y.art(post, g.y + .42F + j * .96F, g.z + .66F, .27F, .72F, .09F, mint);
        }
        truss(y, g.x, g.y + 9.8F, g.z, g.halfWidth * 2 + 2, 2, steel);
        y.art(x, g.y + .008F, g.z, g.halfWidth * 2, .018F, .29F, ink);
        y.art(x, g.y + .019F, g.z, g.halfWidth * 2, .012F, .099F, mint);
    }
}

// The mill, casting house and freight terminus share a structural bay.
// Vary the cladding, high windows, hot machinery and pipework by building.
void factory(Yard &y, course::Hall h) {
    const auto [x, nearZ, farZ, roof] = h;
    const float z = (nearZ + farZ) * .5F, depth = nearZ - farZ;
    const bool cold = x == 20;
    const Color body = cold ? enamel : oxide;
    y.solid(origin + x, roof, z, 32, 1.4F, depth, gunmetal);
    for (float sign : {-1.F, 1.F}) {
        const float wall = x + sign * 15;
        y.solid(origin + wall, -16, z, 2, roof + 16, depth, marine);
        block(y, x + sign * 14, roof - 6, nearZ + .56F, 4, 6, 1.1F, body);
        block(y, x + sign * 12.2F, -15, nearZ + .42F, 1.2F, roof + 15, .86F, steel);
        block(y, x + sign * 11.49F, 8.6F, z, 4, .4F, depth, ink);
        for (float height : {9.25F, 9.98F})
            block(y, x + sign * 9.54F, height, z, .09F, .105F, depth, bronze);
        pipe(y, point(x + sign * 12.45F, 3, nearZ), point(x + sign * 12.45F, 3, farZ), 1.03F, body);
        pipe(y, point(x + sign * 12.2F, .85F, nearZ), point(x + sign * 12.2F, .85F, farZ), .73F,
             steel);
        for (float at = nearZ - 4; at > farZ; at -= 10) {
            block(y, x + sign * 13.2F, -15, at, 1.72F, roof + 15, .73F, gunmetal);
            block(y, x + sign * 11.12F, 6.24F, at, 5, .32F, 2.6F, steel);
            block(y, x + sign * 9, 6.12F, at, .62F, .22F, 2.46F, ink);
            block(y, x + sign * 9.54F, 9, at, .11F, 1.14F, .14F, bronze);
            block(y, x + sign * 13.9F, 11.4F, at - 4.5F, .28F, 4.28F, 8.5F, ink);
            for (int k = 0; k < 5; ++k)
                block(y, x + sign * 13.7F, 11.63F, at - 1.F - k * 1.64F, .24F, 3.55F, 1.42F,
                      cold    ? Color{.48F, .68F, .74F}
                      : k % 3 ? sodium
                              : ceramic);
            block(y, x + sign * 13.52F, 13.47F, at - 4.5F, .15F, .2F, 8.64F, marine);
            girder(y, point(x + sign * 12.6F, 10.4F, at), point(x + sign * 7, roof - 1, at), .56F,
                   .53F, body);
            if (sign > 0) {
                truss(y, x, roof - 2.37F, at, 29, 2, steel);
                for (float s : {-1.F, 1.F})
                    block(y, x + s * 6, roof - 2.67F, at, 3.76F, .25F, .59F, cold ? mint : sodium);
            }
        }
    }
    // The terminus closes with a recessed roller door and an overhead cab.
    if (h.farZ < course::finish.z) {
        y.solid(origin + x, -16, farZ, 31, roof + 16, 1, steel);
        block(y, x, 0, farZ + .65F, 17, 12, .4F, gunmetal);
        for (int i = 0; i < 22; ++i)
            block(y, x, .52F * i, farZ + .96F, 15.5F, .46F, .34F, marine);
        for (float sign : {-1.F, 1.F}) {
            block(y, x + sign * 8, 0, farZ + 1.2F, .5F, 12, .6F, oxide);
            block(y, x + sign * 10.8F, 0, farZ + 1, 3.8F, 16, 1.2F, concrete);
        }
        block(y, x, 11.9F, farZ + 1.8F, 19, 1.4F, 3.5F, oxide);
        block(y, x, 13.3F, farZ + 1.5F, 17, 3.2F, 3, glass);
        for (int i = -4; i <= 4; ++i)
            block(y, x + i * 2, 13.3F, farZ + 3, .19F, 3.4F, .22F, steel);
    }
    block(y, x, roof - 5.2F, nearZ, 30, 6.5F, 1.28F, body);
    block(y, x, roof - 5.46F, nearZ, 30, .37F, 1.72F, gunmetal);
    for (int j = -6; j <= 6; ++j) {
        block(y, x + j * 2.04F, roof - 3.92F, nearZ + .67F, 1.91F, 2.73F, .2F, glass);
        block(y, x + j * 2.04F, roof - 2.57F, nearZ + .81F, 1.96F, .16F, .19F, steel);
    }
    for (int k = 0; k < 3; ++k) {
        const float vent = x - 8 + k * 8;
        block(y, vent, roof + 1.4F, nearZ - 6, 6, 3.1F, 8, steel);
        for (int j = 0; j < 5; ++j)
            block(y, vent, roof + 1.65F + j * .54F, nearZ - 1.9F, 5.15F, .27F, .13F, ink);
    }
}

// Long runs of riveted sash windows, a machinery penthouse, fire escapes
// and a separated exhaust stack give the factory roofs distinct silhouettes.
void works(Yard &y, float x, float z, float width, float depth, float roof, int id) {
    const float front = z + depth * .5F, side = x < 0 ? 1.F : -1.F;
    const float inner = x + side * width * .5F;
    const auto siding = std::array{oxide, steel, enamel, concrete, marine}[id % 5];
    block(y, x, -21, z, width, roof + 21, depth, siding);
    block(y, x, roof - .75F, z, width + 1.2F, 1.05F, depth + 1, gunmetal);
    block(y, x, roof + .3F, z, width + .45F, .4F, depth + .65F, steel);
    const int bays = std::max(2, int(width / 4));
    for (int j = 0; j <= bays; ++j) {
        const float post = x + width * (float(j) / bays - .5F);
        block(y, post, -16, front, .39F, roof + 16, .84F, marine);
    }
    for (float h = roof - 5.3F; h > -8; h -= 7.8F) {
        block(y, x, h - .42F, front, width, .45F, 1.13F, gunmetal);
        block(y, inner, h - .42F, z, 1.16F, .45F, depth, gunmetal);
        for (int j = 0; j < bays; ++j) {
            const float win = x + width * ((j + .5F) / bays - .5F);
            const auto pane = (j + id + int(roof - h)) % 7 == 0 ? sodium
                              : (j + id) % 3                    ? glass
                                                                : Color{.24F, .38F, .41F};
            block(y, win, h, front + .06F, width / bays - .43F, 2.92F, .19F, pane);
            block(y, win, h, front + .23F, .12F, 3, .16F, steel);
        }
        block(y, x, h + 1.61F, front + .29F, width, .13F, .2F, steel);
        block(y, inner, h, z, .24F, 3.17F, depth - .74F, glass);
        for (float pos = front - 2; pos > z - depth * .5F; pos -= 3.8F)
            block(y, inner, h, pos, .48F, 3.35F, .32F, steel);
        block(y, inner + side * .18F, h + 1.7F, z, .26F, .15F, depth, steel);
    }
    block(y, x - 2, roof + .7F, z, width * .57F, 4.75F, depth * .6F, marine);
    block(y, x - 2, roof + 5.4F, z, width * .59F, .34F, depth * .62F, ink);
    for (int j = 0; j < 5; ++j)
        block(y, x - 2, roof + 1.2F + .76F * j, z + depth * .31F, width * .46F, .4F, .48F, ink);
    if (id % 2 == 0) {
        const float stack = inner - side * 3.8F, rise = 16.F + id % 4 * 8;
        course(y, point(stack, roof + .6F, z - 5), 3.15F, 1.82F, rise, steel);
        for (int i = 0; i < 3; ++i)
            course(y, point(stack, roof + rise + i * 2, z - 5), 1.96F, 1.96F, 2,
                   i % 2 ? cream : rust);
        course(y, point(stack, roof + rise + 6, z - 5), 2.19F, 2.19F, .64F, ink);
        course(y, point(stack, roof + rise - 2, z - 5), 3.4F, 3.4F, .4F, gunmetal);
        for (float s : {-1.F, 1.F})
            block(y, stack + s * 2.44F, roof, z - 3, .19F, rise, .17F, bronze);
    } else {
        const Vec3 foot = point(inner - side * 3.1F, roof + .67F, z);
        for (float s : {-1.F, 1.F})
            girder(y, foot + Vec3{s * 2, 0, 0}, foot + Vec3{0, 16, 0}, .21F, .23F, ink);
        for (int i = 0; i < 4; ++i)
            block(y, foot.x - origin, roof + 3 + i * 3, z, 4.F - i * .73F, .14F, .13F, steel);
        block(y, foot.x - origin, roof + 16, z, .18F, 5, .18F, ink);
    }
}

void boiler(Yard &y, float x, float z, float height, Color c) {
    course(y, point(x, -19, z), 5.7F, 5.7F, height + 19, c);
    course(y, point(x, height, z), 5.7F, 3.9F, 2.4F, c);
    for (float h : {height - 14, height - 7, height, height + 2.4F}) {
        const float r = h > height ? 4.2F : 5.98F;
        course(y, point(x, h, z), r, r, .42F, gunmetal);
    }
    for (float s : {-1.F, 1.F})
        pipe(y, point(x + s * 2.4F, -14, z + 5.52F), point(x + s * 2.4F, height + 3, z + 5.52F),
             .47F, oxide);
    pipe(y, point(x, height + 2.6F, z), point(x, height + 8, z), 1.36F, marine);
    pipe(y, point(x, height + 7, z), point(x, height + 7, z - 13), 1.25F, steel);
    pipe(y, point(x, height + 7, z - 13), point(x, -15, z - 13), 1.25F, steel);
}

void district(Yard &y) {
    block(y, 0, -23, -340, 310, 2, 910, gunmetal);
    for (auto p : course::vents) {
        const float x = p.x - origin;
        pipe(y, point(x, -17, p.z), p, .62F, rust);
        course(y, p - Vec3{0, .4F, 0}, .87F, .87F, .45F, gunmetal);
        course(y, p + Vec3{0, .05F, 0}, .68F, .68F, .16F, steel);
    }
    // A second, more distant row behind the working district keeps skyline
    // depth through the exterior transitions without drawing individual panes.
    for (float s : {-1.F, 1.F}) {
        for (int i = 0; i < 24; ++i) {
            const float h = 24.F + (i * 23 + (s < 0 ? 7 : 0)) % 51, x = s * (88 + (i * 7) % 31),
                        z = 19.F - 33 * i;
            block(y, x, -21, z, 28, h + 21, 29, i % 2 ? marine : steel);
            block(y, x - 3, h, z, 16, 6.F + i % 5, 17, ink);
            for (int j = 0; j < 5; ++j)
                block(y, x, h - 3 - j * 5, z + 14.6F, 26, 1.6F, .32F, glass);
        }
        for (int i = 0; i < 16; ++i)
            works(y, s * (54 + (i * 7) % 13), -12.F - 46 * i, 24.F + i % 3 * 4, 32.F + i % 4 * 2,
                  17.F + (i * 17 + (s > 0 ? 8 : 0)) % 29, i + (s > 0 ? 2 : 0));
    }
    works(y, -24, -16, 18, 34, 13, 2);
    works(y, 26, -8, 21, 40, 20, 3);
    works(y, -16, -94, 22, 32, 23, 5);
    works(y, -10, -151, 26, 41, 15, 2);
    works(y, -22, -197, 25, 37, 42, 4);
    works(y, 30, -264, 22, 41, 28, 6);
    works(y, 14, -325, 30, 63, 21, 7);
    works(y, -33, -404, 21, 34, 29, 11);
    works(y, -19, -455, 32, 36, 18, 2);
    works(y, 21, -543, 22, 48, 30, 5);
    works(y, 33, -594, 18, 32, 15, 3);
    works(y, -31, -640, 26, 44, 31, 2);
    works(y, 6, -728, 58, 44, 38, 8);
    for (float z : {-48.F, -63.F, -78.F})
        boiler(y, -21, z, 17.F + (int(-z) % 7), rust);
    for (float z : {-118.F, -141.F, -165.F})
        boiler(y, 2, z, 26, steel);
    for (float z : {-276.F, -302.F, -329.F})
        boiler(y, -42, z, 19, oxide);
    for (float z : {-371.F, -387.F, -403.F})
        boiler(y, 35, z, 25, enamel);
    for (float z : {-527.F, -548.F, -568.F})
        boiler(y, -39, z, 21, marine);

    // Insulated supply and return pipes parallel the roofs, then turn
    // across the alley on a pair of overhead trusses.
    for (auto [x, z, run] : std::array<Vec3, 3>{{{0, 15, 48}, {-24, -266, 66}, {-20, -536, 25}}}) {
        for (float side : {-1.F, 1.F}) {
            for (int i = 0; i < 3; ++i) {
                const float h = 2.4F + i * 1.47F;
                pipe(y, point(x + side * 10.8F, h, z), point(x + side * 10.8F, h, z - run),
                     i == 0 ? .81F : .55F, i == 1 ? oxide : steel);
            }
            for (int j = 0; j <= 4; ++j) {
                block(y, x + side * 11.58F, -16, z - run * j * .25F, 1.04F, 23, .87F, gunmetal);
                block(y, x + side * 10.72F, 1.21F, z - run * j * .25F, 2.78F, .37F, .96F, marine);
            }
        }
    }
    for (float z : {-34.F, -208.F, -344.F, -512.F, -589.F}) {
        truss(y, 0, 17, z, 100, 3.3F, marine);
        for (int k = 0; k < 3; ++k)
            pipe(y, point(-55, 21.5F, z + k * 2), point(55, 21.5F, z + k * 2), .9F,
                 k == 0 ? oxide : steel);
        for (float s : {-1.F, 1.F})
            block(y, 39 * s, -20, z, 2, 40, 3, steel);
    }
}

// Two electrified freight lines pass under the roofs. The overhead branch
// spans the open transfer with a stationary consist of ribbed boxcars.
void freight(Yard &y) {
    for (float x : {-7.F, 9.F}) {
        block(y, x, -18, -338, 7, 2, 769, steel);
        for (float z = 33; z > -712; z -= 2)
            block(y, x, -16, z, 4.7F, .21F, .36F, rust);
        for (float s : {-1.F, 1.F})
            block(y, x + s * 1.4F, -15.79F, -338, .18F, .23F, 752, cream);
        for (int i = 0; i < 30; ++i) {
            const float z = -9.F - i * 24;
            block(y, x + 3, -18, z, .33F, 9, .43F, ink);
            block(y, x + 1.34F, -9, z, 3.6F, .22F, .28F, steel);
        }
        block(y, x, -9.2F, -338, .08F, .09F, 752, ink);
    }
    for (float z : {-70.F, -366.F, -572.F}) {
        const float h = z == -70.F ? 14.F : 19.F;
        // The bridge deck can take a grapple even on a high release.
        y.collide({point(-62, h - 1.75F, z - 3.1F), point(62, h - .25F, z + 3.1F)});
        block(y, 0, h - 1.75F, z, 124, 1.5F, 6.2F, steel);
        for (float s : {-1.F, 1.F}) {
            block(y, 0, h - .25F, z + s * 1.5F, 124, .25F, .19F, cream);
            truss(y, 0, h - 2.73F, z + s * 3.26F, 118, 2.64F, gunmetal);
            block(y, 35 * s, -21, z, 2.4F, h + 19.4F, 5, concrete);
        }
        for (int i = -3; i <= 3; ++i) {
            const float x = i * 15.2F + (z == -70.F ? 7.F : 0.F);
            const Color c = std::array{rust, marine, oxide, enamel, steel, oxide, rust}[i + 3];
            block(y, x, h + .75F, z, 14.7F, 4.13F, 4.35F, c);
            block(y, x, h + .48F, z, 15.2F, .46F, 4.5F, ink);
            block(y, x, h + 4.88F, z, 14.82F, .19F, 4.45F, steel);
            for (int j = -6; j <= 6; ++j)
                block(y, x + j * 1.1F, h + 1, z + 2.22F, .13F, 3.88F, .19F, gunmetal);
            for (float s : {-1.F, 1.F}) {
                block(y, x + s * 4.9F, h, z, 3, .89F, 4.48F, gunmetal);
                block(y, x + s * 5.73F, h + 3.15F, z + 2.35F, 1.37F, .68F, .11F, cream);
            }
        }
    }
}
} // namespace kilnworks

void training_floor(Yard &y) {
    using namespace kilnworks;
    roofs(y);
    for (auto h : course::halls)
        factory(y, h);
    cranes(y);
    run_wall(y, 0, 1, 2.45F, -6, -25, 6, oxide);
    run_wall(y, 0, -1, 2.45F, -16.5F, -35.5F, 6, enamel);
    run_wall(y, 26, -1, 3.2F, -128, -153, 8, concrete);
    run_wall(y, 26, 1, 3.2F, -144, -170, 9, oxide);
    run_wall(y, 26, -1, 3.2F, -162, -185, 8, enamel);
    run_wall(y, -24, 1, 4, -269, -298, 11, enamel);
    run_wall(y, -24, -1, 4, -284, -315, 12, concrete);
    run_wall(y, -24, 1, 4, -308, -337, 12, oxide);
    run_wall(y, 20, -1, 3, -417, -444, 7, oxide);
    run_wall(y, 20, 1, 3, -436, -465, 8, enamel);
    run_wall(y, 6, 1, 3.6F, -605, -632, 8, concrete);
    run_wall(y, 6, -1, 3.6F, -620, -648, 9, oxide);
    run_wall(y, 6, 1, 3.6F, -637, -659, 8, enamel);
}
