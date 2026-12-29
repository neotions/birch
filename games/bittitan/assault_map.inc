namespace assault {
#include "assault_layout.inc"
std::span<const Feature> features() {
    return layout;
}
const Feature &feature(std::string_view key) {
    for (const auto &f : layout)
        if (f.name == key)
            return f;
    throw std::runtime_error("Missing Assault feature: " + std::string(key));
}
birch::Aabb Feature::bounds() const {
    Vec3 a{p[0].x, y, p[0].z}, b = a;
    for (int i = 1; i < count; i++) {
        a.x = std::min(a.x, p[i].x);
        a.z = std::min(a.z, p[i].z);
        b.x = std::max(b.x, p[i].x);
        b.z = std::max(b.z, p[i].z);
    }
    return {a, b};
}
Vec3 Feature::center() const {
    auto b = bounds();
    return (b.min + b.max) * .5F;
}
// The graded travel corridor follows the rail approach. Outside it the imported
// relief keeps its sharp ridges, the two gorge cuts and the west cliff.
float surface(float x, float z) {
    if (z < 145) {
        // Use the same diagonal as the physical triangles below, including
        // on the broken crest where a bilinear sample misses the surface.
        float u = std::clamp((x + 85) / 5, 0.F, 77.999F);
        float v = std::clamp((z + 1255) / 5, 0.F, 279.999F);
        int i = int(u), j = int(v);
        float dx = u - i, dz = v - j;
        auto lo = approach[j][i], hi = approach[j + 1][i + 1];
        float mid = dx > dz ? approach[j][i + 1] : approach[j + 1][i];
        return (lo * (1 - std::max(dx, dz)) + mid * std::abs(dx - dz) + hi * std::min(dx, dz)) *
               .1F;
    }
    if (z < 155)
        return 940;
    if (z < 283)
        return 1100;
    if (z < 341)
        return 1100 + 20 * std::clamp((z - 283) / 30, 0.F, 1.F);
    if (z < 551)
        return 1120 + (z - 341) / 7;
    if (z < 590)
        return 1150 + 5 * std::clamp((z - 560) / 30, 0.F, 1.F);
    return 1155 + 20 * std::clamp((z - 688) / 125, 0.F, 1.F);
}
Vec3 center(int floor) {
    static const auto zones = [] {
        std::array<Vec3, 6> a{};
        for (auto &f : layout)
            if (f.kind == "zone") {
                auto p = f.center();
                if (!p.y)
                    p.y = surface(p.x, p.z);
                a.at(f.floor) = p;
            }
        return a;
    }();
    if (floor == 6) {
        auto p = feature("Control core").center();
        p.y = 1179;
        return p;
    }
    return zones.at(floor);
}
Vec3 spawn(int floor, int team) {
    auto p = feature(std::string(team ? "M" : "E") + std::to_string(floor + 1)).center();
    p.y = floor == 2 && p.z > 145 ? 940 : floor == 3 ? 1100 : surface(p.x, p.z);
    return p;
}
float relief_at(float x, float z) {
    float u = std::clamp((x + 85) / 8, 0.F, 63.99F), v = std::clamp((z + 195) / 8, 0.F, 149.99F);
    int i = int(u), j = int(v);
    auto row = [&](int k) {
        return std::lerp(float(relief[k][i]), float(relief[k][i + 1]), u - i);
    };
    float raw = std::lerp(row(j), row(j + 1), v - j);
    if (z <= 145)
        return surface(x, z);
    if (z < 300)
        return std::min(raw, 910.F);
    if (z < 555)
        return std::min(raw, surface(x, z) - 35);
    if (z < 760)
        return std::min(raw, surface(x, z) - 8);
    return std::min(raw, surface(x, z) - 18);
}
} // namespace assault

void Arena::build_assault() {
    namespace a = bittitan::assault;
    std::vector<Aabb> ignored;
    Yard y{geometry_, physics_, solids_, ignored, {}};
    constexpr Color basalt{.32F, .135F, .088F}, clay{.63F, .274F, .135F}, blue{.12F, .245F, .30F},
        gold{.98F, .54F, .085F}, light{.76F, .82F, .79F}, carbon{.095F, .135F, .155F};
    birch::SectionMesh mesh{};
    mesh.revision = 1;
    auto tri = [&](Vec3 p, Vec3 q, Vec3 r, Color c) {
        if (cross(q - p, r - p).y < 0)
            std::swap(q, r);
        auto n = static_cast<unsigned>(mesh.collisionVertices.size());
        mesh.collisionVertices.insert(mesh.collisionVertices.end(), {p, q, r});
        mesh.collisionIndices.insert(mesh.collisionIndices.end(), {n, n + 1, n + 2});
        facet(y, p, q, r, c);
    };
    auto ramp = [&](Vec3 p, Vec3 q, float width, Color c) {
        auto s = birch::normalized(Vec3{p.z - q.z, 0, q.x - p.x}) * (width * .5F);
        tri(p - s, p + s, q + s, c);
        tri(q + s, q - s, p - s, c);
        for (float side : {-1.F, 1.F}) {
            girder(y, p + s * side - Vec3{0, .49F, 0}, q + s * side - Vec3{0, .49F, 0}, .55F, 1,
                   carbon);
            girder(y, p + s * side, q + s * side, .22F, .13F, gold);
        }
    };
    auto flush = [&] {
        if (!physics_.set_section_mesh(mesh))
            throw std::runtime_error("Assault collision");
        mesh.collisionVertices.clear();
        mesh.collisionIndices.clear();
        ++mesh.section.x;
    };
    for (int j = 0; j < 452; j++) {
        float z = -1255 + 5.F * j;
        for (float x = -85; x < 305 + 120 * std::clamp((z - 551) / 64, 0.F, 1.F); x += 5) {
            auto p = [](float u, float v) { return Vec3{u, a::relief_at(u, v), v}; };
            auto u = p(x, z), v = p(x, z + 5), w = p(x + 5, z + 5), t = p(x + 5, z);
            Color c = std::abs(u.y - w.y) > 5 ? basalt : clay;
            if (z <= 140) {
                float rock = std::min(1.F, std::hypot(u.y - v.y, u.y - t.y) * .27F);
                c = {.56F - .25F * rock, .252F - .118F * rock, .156F - .056F * rock};
                float r = std::clamp((z + 305) / 410, 0.F, 1.F);
                float road = std::abs(x + 2.5F - (100 + r * 12 + 25 * std::sin(6.28F * r)));
                if (z >= -305 && road < 11)
                    c = road > 8 ? Color{.39F, .23F, .17F} : Color{.29F, .195F, .15F};
                if (z >= -455 && z < -305 && std::abs(x - 95) < 132)
                    c = {.30F, .24F, .21F};
            }
            float shade = .85F + .11F * std::sin(u.y * .8F) + .045F * std::sin(x * z);
            c.r *= shade;
            c.g *= shade;
            c.b *= shade;
            tri(u, v, w, c);
            tri(u, w, t, c);
        }
        if (j % 20 == 19)
            flush();
    }
    flush();
    auto slab = [&](float x, float h, float z, float w, float d, Color c = concrete) {
        y.solid(x, h - 1, z, w, 1, d, c);
    };
    auto wall = [&](float x, float h, float z, float w, float height, float depth, Color c) {
        y.solid(x, h, z, w, height, depth, c);
        y.art(x, h + height - .48F, z, w + .09F, .33F, depth + .09F, gold);
    };
    auto hall = [&](Vec3 p, float w, float d, float h) {
        for (float s : {-1.F, 1.F}) {
            for (float t : {-1.F, 1.F}) {
                wall(p.x + s * w / 2, p.y, p.z + t * d * .36F, .65F, h, d * .28F, blue);
                wall(p.x + s * w * .36F, p.y, p.z + t * d / 2, w * .28F, h, .65F, light);
            }
            y.art(p.x, p.y + h - .95F, p.z + s * d / 2, w, .9F, 1.4F, carbon);
        }
        slab(p.x, p.y + h + 1, p.z, w + 1, d + 1, blue);
    };
#include "assault_approach.inc"
#include "assault_highlands.inc"
#include "assault_interchange.inc"
#include "assault_outworks.inc"
#include "assault_yard.inc"
    // Rock portal and cutaway. The lift shaft is open through the upper deck.
    slab(112, 940, 147, 80, 5);
    for (float s : {-1.F, 1.F}) {
        if (s < 0)
            wall(7, 705, 154, 178, 396, 18, basalt);
        else {
            // Recess the fan access gallery in the east portal jamb.
            wall(217, 705, 154, 178, 235, 18, basalt);
            wall(217, 948, 154, 178, 153, 18, basalt);
            wall(146, 940, 150, 36, 8, 10, basalt);
            wall(235, 940, 159, 142, 8, 8, basalt);
        }
        wall(112 + s * 104, 705, 232, 19, 397, 158, basalt);
        wall(112 + s * 19, 940, 145, 6, 24, 6, light);
        for (int i = 0; i < 5; i++) {
            y.art(112 + s * (32 + 32.F * i), 933, 143, 29, 24 + float(i % 3) * 7, 6, clay);
        }
    }
    wall(112, 961, 154, 33, 139, 18, basalt);
    wall(112, 957, 144, 38, 4, 5, gold);
    slab(112, 940, 224, 190, 150, slate);

    wall(112, 940, 302, 190, 150, 6, basalt);
    // The outer service shafts pierce the headworks around the main deck.
    auto deck = [&](float x, float z, float w, float d) { slab(x, 1100, z, w, d, concrete); };
    std::vector<float> xs{17, 207, 96, 128}, zs{163, 299, 225, 255};
    std::vector<Vec3> holes;
    for (auto &f : a::features())
        if (f.kind == "passage" && f.floor == 3) {
            auto tip = f.p[f.count - 1];
            holes.push_back({tip.x, 0, tip.z});
            xs.insert(xs.end(), {tip.x - 4, tip.x + 4});
            zs.insert(zs.end(), {tip.z - 4, tip.z + 4});
        }
    std::ranges::sort(xs);
    std::ranges::sort(zs);
    for (size_t i = 1; i < xs.size(); i++)
        for (size_t j = 1; j < zs.size(); j++) {
            float x = (xs[i - 1] + xs[i]) / 2, z = (zs[j - 1] + zs[j]) / 2;
            if (z < 163 || z > 299 || x < 17 || x > 207 ||
                (x > 96 && x < 128 && z > 225 && z < 255))
                continue;
            if (std::ranges::any_of(
                    holes, [&](Vec3 p) { return std::abs(x - p.x) < 4 && std::abs(z - p.z) < 4; }))
                continue;
            if (xs[i] > xs[i - 1] && zs[j] > zs[j - 1])
                deck(x, z, xs[i] - xs[i - 1], zs[j] - zs[j - 1]);
        }
    for (auto p : holes) {
        for (float s : {-1.F, 1.F}) {
            wall(p.x + s * 4.35F, 947, p.z, .6F, 152, 7, carbon);
            for (int j = 0; j < 15; j++)
                y.art(p.x + s * 3.95F, 953 + 10.F * j, p.z, .23F, .45F, 6, mint);
        }
    }
#include "assault_freight.inc"
    // Tapered exit, open sky, and the two lower maintenance walks.
    ramp({112, 1100, 283}, {112, 1120, 313}, 28, slate);
    slab(112, 1120, 327, 50, 28);
    ramp({112, 1120, 341}, {112, 1150, 551}, 40, concrete);
    for (float s : {-1.F, 1.F}) {
        auto side = [&](float z, float x, float dy) {
            return Vec3{112 + s * x, a::surface(112, z) + dy, z};
        };
        // Tall steel frames form a visible landmark at each end of the gorge.
        for (float z : {374.F, 496.F}) {
            auto foot = side(z, 19, 0);
            auto head = side(z, 17, 36);
            girder(y, foot, head, 3, 4, blue);
            y.art(head.x, head.y, head.z, 4, 2, 6, gold);
            for (float offset : {-29.F, 29.F})
                girder(y, head, side(z + offset, 19, 0), .44F, .44F, carbon);
            for (int k = 1; k < 6; k++) {
                float q = float(k) / 6;
                girder(y, side(z + 29 * q, 19, 0), head + (side(z + 29, 19, 0) - head) * q, .19F,
                       .19F, light);
            }
            if (s < 0)
                girder(y, head, head + Vec3{34, 0, 0}, 2, 3, blue);
        }
        for (int k = 0; k < 21; k++) {
            float z = 343 + 10.F * k;
            girder(y, side(z, 6, .06F), side(z + 5, 6, .06F), .26F, .07F, light);
            auto p = side(z, 19, .08F);
            if (k % 4 == 1)
                y.solid(p.x, p.y - .4F, p.z, 1, 1.6F, 4, blue);
        }
        float lo = s < 0 ? 357.F : 430.F, hi = s < 0 ? 459.F : 535.F;
        ramp(side(lo, 17, 0), side(lo + 17, 30, -9), 9, blue);
        ramp(side(lo + 17, 30, -9), side(hi - 17, 30, -9), 9, blue);
        ramp(side(hi - 17, 30, -9), side(hi, 17, 0), 9, blue);
        for (float z = 345; z < 549; z += 17) {
            auto p = side(z, 19, 0);
            girder(y, p, side(z + 17, 19, -12), 1.3F, 1.3F, carbon);
            girder(y, side(z, 19, -12), side(z + 17, 19, 0), 1, 1, blue);
            if (z > lo + 19 && z < hi - 14)
                girder(y, p, side(z, 34, -10), .55F, .55F, gold);
        }
    }
    slab(112, 1150, 555.5F, 68, 9);
    ramp({112, 1150, 560}, {112, 1155, 590}, 68, slate);
    ramp({114, 1155, 688}, {114, a::surface(114, 785), 785}, 186, concrete);
    for (float x : {77.F, 114.F})
        ramp({x, a::surface(x, 785), 785}, {x, 1175, 837}, x == 77 ? 7.F : 24.F, blue);
    slab(114, 1175, 904, 202, 134, slate);
    slab(114, 1175, 987, 72, 32);
#include "assault_berth.inc"
    const auto &command = a::feature("Command hall");
    auto commandSize = command.bounds().max - command.bounds().min;
    hall(command.center() + Vec3{0, 1175, 0}, commandSize.x, commandSize.z, 21);
#include "assault_command.inc"
    for (float s : {-1.F, 1.F}) {
        float x = 114 + 58 * s;
        for (int i = 0; i < 3; ++i) {
            float h = 38 + 12.F * i;
            wall(x + i * 9, 1175, 886, 5, h, 6, blue);
            y.art(x + i * 9, 1175 + h, 886, 6, 3, 7, light);
        }
        if (s < 0)
            for (float z : {632.F, 663.F}) {
                girder(y, {211, 1182, z}, {259, 1182, z}, 3, 2, carbon);
                for (int i = 0; i < 8; i++)
                    girder(y, {211 + i * 6.F, 1180, z}, {217 + i * 6.F, 1184, z}, .65F, .65F, gold);
            }
    }
    for (int k = 0; k < 32; ++k) {
        auto edge = [](int i) {
            float t = i * .19634954F;
            return Vec3{323 + 35 * std::cos(t), 1155.12F, 644 + 35 * std::sin(t)};
        };
        girder(y, edge(k), edge(k + 1), 1.4F, .16F, k % 4 == 0 ? gold : light);
    }
    flush();
    for (auto &f : a::features()) {
        auto p = f.center();
        auto box = f.bounds();
        auto size = box.max - box.min;
        float w = size.x, d = size.z;
        auto n = f.name;
        p.y = f.floor == 2 ? 940 : f.floor == 3 ? 1100 : a::surface(p.x, p.z);
        if (f.floor >= 1 && f.floor <= 3)
            continue; // constructed in the rail and freight halls
        if (f.kind == "plant" || f.kind == "supply") {
            if (n == "Enclosed transfer gallery" || n == "Door override")
                continue;
            if (n.ends_with("house") || n.ends_with("shed") || n == "Flight Dispatch" ||
                n == "Operations bay" || n == "Crew access") {
                hall(p, w, d, n == "Flight Dispatch" ? 13.F : 10.F);
            } else if (n == "Oxygen" || n == "Methane") {
                auto c = n == "Oxygen" ? light : rust;
                y.collide({{p.x - 14, p.y - 3, p.z - 14}, {p.x + 14, p.y + 22, p.z + 14}});
                tank_section(y, p, 16, 16, 22, c);
                tank_section(y, p + Vec3{0, 22, 0}, 16, 11, 4, c);
                for (int i = 0; i < 3; i++)
                    tank_section(y, p + Vec3{0, 5 + 6.F * i, 0}, 16.3F, 16.3F, .62F, carbon);
            } else {
                float h = f.kind == "supply"           ? 2.1F
                          : n == "Gantry leg"          ? 25.F
                          : n == "Truss footing"       ? 7.F
                          : n == "Compressors"         ? 17.F
                          : n == "Stopped tank hauler" ? 4.5F
                                                       : 6.F;
                wall(p.x, p.y - 2, p.z, w, h + 2, d, f.kind == "supply" ? rust : blue);
                if (n == "Gantry leg")
                    y.art(p.x, 1179, p.z, 8, 2, 39, gold);
            }
        }
    }
    emit_surfaces(geometry_, y.surfaces);
    finish_surfaces(geometry_, 0);
    sections_.push_back({0, geometry_.vertices.size(), {112, 930, -125}, 1430});
}
