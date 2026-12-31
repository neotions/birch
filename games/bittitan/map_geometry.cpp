#include "map_geometry.hpp"

namespace bittitan::map_geometry {
// Five-stroke station lettering built into the street signs and rooftop beacons.
void lettering(Block &b, Vec3 center, Vec3 normal, std::string_view word, float unit, Color color) {
    if (!b.draw)
        return;
    // Raise large lettering off the backing so distant strokes survive depth rounding.
    center += normal * (unit * .34F);
    const auto along = cross(normal, up);
    auto row = [&](char c) -> std::array<int, 5> {
        switch (c) {
        case 'A':
            return {2, 5, 7, 5, 5};
        case 'B':
            return {6, 5, 6, 5, 6};
        case 'C':
            return {7, 4, 4, 4, 7};
        case 'D':
            return {6, 5, 5, 5, 6};
        case 'E':
            return {7, 4, 6, 4, 7};
        case 'F':
            return {7, 4, 6, 4, 4};
        case 'G':
            return {7, 4, 5, 5, 7};
        case 'H':
            return {5, 5, 7, 5, 5};
        case 'I':
            return {7, 2, 2, 2, 7};
        case 'K':
            return {5, 5, 6, 5, 5};
        case 'L':
            return {4, 4, 4, 4, 7};
        case 'M':
            return {5, 7, 7, 5, 5};
        case 'N':
            return {5, 7, 7, 5, 5};
        case 'O':
            return {7, 5, 5, 5, 7};
        case 'P':
            return {7, 5, 7, 4, 4};
        case 'R':
            return {6, 5, 6, 5, 5};
        case 'S':
            return {7, 4, 7, 1, 7};
        case 'T':
            return {7, 2, 2, 2, 2};
        case 'U':
            return {5, 5, 5, 5, 7};
        case 'V':
            return {5, 5, 5, 5, 2};
        case 'Y':
            return {5, 5, 2, 2, 2};
        case '0':
            return {7, 5, 5, 5, 7};
        case '1':
            return {2, 6, 2, 2, 7};
        case '2':
            return {7, 1, 7, 4, 7};
        default:
            return {};
        }
    };
    float x = 1.F - 2.F * float(word.size());
    for (char c : word) {
        auto bits = row(c);
        for (int y = 0; y < 5; ++y)
            for (int i = 0; i < 3; ++i)
                if (bits[y] & (4 >> i)) {
                    auto p = center + along * ((x + float(i)) * unit) + up * (float(4 - y) * unit);
                    b.panel(p, normal, unit * .95F, unit * .95F, color, color);
                    if (unit > .2F)
                        b.glow(p + up * (unit * .475F) + normal * .06F, normal, unit * .95F,
                               unit * .95F, color);
                }
        x += 4;
    }
}

// Include overhanging towers, bridges and cranes in each section's culling bounds.
void finish(Block &b, Arena &arena, std::vector<Arena::Section> &sections, size_t begin, int ix,
            int iz) {
    if (!b.shape.collisionVertices.empty()) {
        b.shape.section = {ix, 0, iz};
        b.shape.revision = 1;
        if (!arena.physics().set_section_mesh(b.shape))
            throw std::runtime_error("Arena collision mesh failed");
    }
    if (!b.draw || b.draw->vertices.size() == begin)
        return;
    auto &v = b.draw->vertices;
    Vec3 lo = v[begin].position, hi = lo;
    for (size_t i = begin; i < v.size(); ++i) {
        auto p = v[i].position;
        lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)};
        hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)};
    }
    const auto size = (hi - lo) * .5F;
    sections.push_back(
        {begin, v.size() - begin, (lo + hi) * .5F, std::max({size.x, size.y, size.z}) + .1F});
}

void ramp_z(Block &b, float x0, float x1, float z0, float z1, float yNorth, float ySouth,
            float floorY, Color c, bool stairs) {
    // SW -> SE -> NE -> NW always yields an upward normal when x0 < x1 and z0 < z1.
    const Vec3 sw{x0, ySouth, z1}, se{x1, ySouth, z1}, ne{x1, yNorth, z0}, nw{x0, yNorth, z0};
    b.quad(sw, se, ne, nw, tint(c, .94F), c, true, !stairs);
    const Vec3 swf{x0, floorY, z1}, sef{x1, floorY, z1}, nef{x1, floorY, z0}, nwf{x0, floorY, z0};
    b.quad(nwf, swf, sw, nw, tint(stone, .82F), stone, true);
    b.quad(sef, nef, ne, se, tint(stone, .82F), stone, true);
}

void ramp_x(Block &b, float x0, float x1, float z0, float z1, float yWest, float yEast,
            float floorY, Color c) {
    const Vec3 sw{x0, yWest, z1}, se{x1, yEast, z1}, ne{x1, yEast, z0}, nw{x0, yWest, z0};
    b.quad(sw, se, ne, nw, tint(c, .94F), c, true);
    const Vec3 swf{x0, floorY, z1}, sef{x1, floorY, z1}, nef{x1, floorY, z0}, nwf{x0, floorY, z0};
    b.quad(swf, sef, se, sw, tint(stone, .82F), stone, true);
    b.quad(nef, nwf, nw, ne, tint(stone, .82F), stone, true);
}

void wallrun_strip(Block &b, Vec3 center, Vec3 normal, float span, Color accent) {
    if (!b.draw)
        return;
    b.panel(center + normal * .045F, normal, span, .26F, coal, iron);
    b.panel(center + up * .05F + normal * .065F, normal, span - .4F, .14F, accent, foam);
    b.glow(center + up * .12F + normal * .09F, normal, span - .6F, .16F, accent);
}

} // namespace bittitan::map_geometry
