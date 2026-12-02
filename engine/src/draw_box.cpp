#include "birch/render.hpp"

namespace birch {
void DrawList::box(Vec3 p, Vec3 s, Color c) {
    const Vec3 v[] = {p,
                      p + Vec3{s.x, 0, 0},
                      p + Vec3{s.x, s.y, 0},
                      p + Vec3{0, s.y, 0},
                      p + Vec3{0, 0, s.z},
                      p + Vec3{s.x, 0, s.z},
                      p + s,
                      p + Vec3{0, s.y, s.z}};
    constexpr int faces[6][4] = {{0, 3, 2, 1}, {5, 6, 7, 4}, {4, 7, 3, 0},
                                 {1, 2, 6, 5}, {3, 7, 6, 2}, {4, 0, 1, 5}};
    const Vec3 norms[] = {{0, 0, -1}, {0, 0, 1}, {-1, 0, 0}, {1, 0, 0}, {0, 1, 0}, {0, -1, 0}};
    for (int f = 0; f < 6; ++f)
        for (int i : {0, 1, 2, 0, 2, 3})
            vertices.push_back({v[faces[f][i]], norms[f], c});
}
} // namespace birch
