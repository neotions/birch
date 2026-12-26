#pragma once
#include "birch/render.hpp"
#include <array>
#include <vector>

namespace bittitan {
// The authored boxes still define physics. Bake only the exposed parts of their
// faces, using the later material where two visible faces share a plane.
struct SurfaceBox {
    birch::Aabb box;
    birch::Color color;
};
struct FaceRect {
    float u, v, r, t;
};
inline void subtract_face(std::vector<FaceRect> &pieces, FaceRect cut) {
    const auto count = pieces.size();
    for (auto i = count; i-- > 0;) {
        const auto f = pieces[i];
        const float u = std::max(f.u, cut.u), v = std::max(f.v, cut.v), r = std::min(f.r, cut.r),
                    t = std::min(f.t, cut.t);
        if (u >= r - .00005F || v >= t - .00005F)
            continue;
        pieces[i] = pieces.back();
        pieces.pop_back();
        const auto append = [&](FaceRect q) {
            if (q.r - q.u > .00005F && q.t - q.v > .00005F)
                pieces.push_back(q);
        };
        append({f.u, f.v, u, f.t});
        append({r, f.v, f.r, f.t});
        append({u, f.v, r, v});
        append({u, t, r, f.t});
    }
}
// Index zero keeps the painted markings and indicator colors. Other IDs match the
// order of the game-owned opaque tiles installed in the stock renderer.
inline constexpr std::array<float, 9> tileLuma{1.F, .60F, .36F, .50F, .59F, .46F, .46F, .51F, .30F};
inline constexpr std::array<const char *, 8> tileNames{
    "concrete.png", "paint.png", "steel.png", "floor.png",
    "oxide.png", "petrol.png", "regolith.png", "basalt.png"};
inline constexpr unsigned regolithTile = 7, basaltTile = 8;
inline void emit_surfaces(birch::DrawList &mesh, const std::vector<SurfaceBox> &boxes,
                          bool fine = true) {
    const auto vals = [](birch::Vec3 v) { return std::array{v.x, v.y, v.z}; };
    std::vector<FaceRect> pieces;
    for (size_t i = 0; i < boxes.size(); ++i) {
        const auto lo = vals(boxes[i].box.min), hi = vals(boxes[i].box.max);
        for (int axis = 0; axis < 3; ++axis)
            for (int sign : {-1, 1}) {
                const int u = (axis + 1) % 3, v = (axis + 2) % 3;
                const float plane = sign == 1 ? hi[axis] : lo[axis];
                pieces.assign(1, FaceRect{lo[u], lo[v], hi[u], hi[v]});
                for (size_t j = 0; j < boxes.size() && !pieces.empty(); ++j) {
                    if (j == i)
                        continue;
                    auto a = vals(boxes[j].box.min), b = vals(boxes[j].box.max);
                    if (b[u] <= lo[u] || a[u] >= hi[u] || b[v] <= lo[v] || a[v] >= hi[v])
                        continue;
                    const float inside = sign == 1 ? plane - a[axis] : b[axis] - plane;
                    const float outside = sign == 1 ? b[axis] - plane : plane - a[axis];
                    if (inside >= -.0001F && (outside > .0001F || (j > i && outside >= -.0001F)))
                        subtract_face(pieces, {a[u], a[v], b[u], b[v]});
                }
                std::array<float, 3> normal{};
                normal[axis] = static_cast<float>(sign);
                const auto tint = boxes[i].color;
                const bool walk = axis == 1 && sign > 0;
                const bool accent =
                    tint.r > .74F || tint.g > .56F || (tint.r > .59F && tint.b > .43F);
                const bool panel = (hi[u] - lo[u]) * (hi[v] - lo[v]) > 1.F &&
                                   std::min(hi[u] - lo[u], hi[v] - lo[v]) > .47F;
                const unsigned material = !panel || accent                          ? 0u
                                          : tint.r > tint.g * 1.18F                 ? 5u
                                          : tint.g > tint.r * 1.57F                 ? 6u
                                          : walk                                    ? 4u
                                          : tint.r > .44F && tint.r - tint.b < .12F ? 1u
                                          : tint.b > tint.r * 1.15F                 ? 2u
                                                                                    : 3u;
                auto quad = [&](FaceRect f, birch::Color color) {
                    const std::array uv{std::pair{f.u, f.v}, std::pair{f.r, f.v},
                                        std::pair{f.r, f.t}, std::pair{f.u, f.t}};
                    for (int k : {0, 1, 2, 0, 2, 3}) {
                        auto [x, y] = uv[sign == 1 ? k : (4 - k) % 4];
                        std::array<float, 3> p{};
                        p[axis] = plane;
                        p[u] = x;
                        p[v] = y;
                        mesh.vertices.push_back(
                            {{p[0], p[1], p[2]},
                             birch::encode_voxel_face({normal[0], normal[1], normal[2]}, material,
                                                      1.F),
                             color});
                    }
                };
                for (auto face : pieces) {
                    if (!fine || face.r - face.u < 1.5F || face.t - face.v < 1.5F ||
                        std::abs(plane) > 1200.F || (walk && plane < -3.F) ||
                        (face.r - face.u) * (face.t - face.v) > 5000.F) {
                        quad(face, tint);
                        continue;
                    }
                    const float across = walk ? 3.8F : 4.5F, along = walk ? 5.9F : 3.3F;
                    auto tone = [&](float gain) {
                        return birch::Color{tint.r * gain, tint.g * gain, tint.b * gain, 1};
                    };
                    for (float y = std::floor(face.v / along) * along; y < face.t - .0001F;
                         y += along)
                        for (float x = std::floor(face.u / across) * across; x < face.r - .0001F;
                             x += across) {
                            FaceRect cell{std::max(x, face.u), std::max(y, face.v),
                                          std::min(x + across, face.r),
                                          std::min(y + along, face.t)};
                            std::vector<FaceRect> remaining{cell};
                            // Cut the base polygons at butt joints, form ties or scuffed access
                            // plates. Every point on the face has precisely one visible owner.
                            auto mark = [&](float u0, float v0, float w, float h, float gain) {
                                FaceRect r{std::max(x + u0, cell.u), std::max(y + v0, cell.v),
                                           std::min(x + u0 + w, cell.r),
                                           std::min(y + v0 + h, cell.t)};
                                if (r.r - r.u < .0001F || r.t - r.v < .0001F)
                                    return;
                                quad(r, tone(gain));
                                subtract_face(remaining, r);
                            };
                            mark(0, 0, .045F, along, .63F);
                            mark(.045F, 0, across - .045F, .055F, .70F);
                            if (material == 1) {
                                mark(.29F, .30F, .105F, .11F, .58F);
                                mark(.30F, .41F, .063F, .47F, .84F);
                            }
                            if (material == 2) {
                                mark(.20F, .13F, .085F, .19F, 1.27F);
                                mark(.32F, .13F, .74F, .072F, .77F);
                            }
                            if (material == 3) {
                                mark(.22F, .21F, .15F, .14F, 1.22F);
                                mark(.43F, .26F, .82F, .055F, 1.15F);
                            }
                            if (material == 4) {
                                for (int slot = 0; slot < 3; ++slot)
                                    mark(.24F + .21F * slot, .33F, .078F, .42F, .54F);
                            }
                            for (auto piece : remaining)
                                quad(piece, tint);
                        }
                }
            }
    }
}
} // namespace bittitan
