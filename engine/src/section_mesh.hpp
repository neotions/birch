#pragma once

#include "birch/world.hpp"

#include <limits>

namespace birch::detail {

inline constexpr std::array<CellCoord, 6> kFaceDirections{
    {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}}};
// Viewed from outside: counter-clockwise corners and independent face normals.
inline constexpr Vec3 kFaceCorners[6][4] = {
    {{1, 0, 0}, {1, 1, 0}, {1, 1, 1}, {1, 0, 1}}, {{0, 0, 1}, {0, 1, 1}, {0, 1, 0}, {0, 0, 0}},
    {{0, 1, 1}, {1, 1, 1}, {1, 1, 0}, {0, 1, 0}}, {{0, 0, 0}, {1, 0, 0}, {1, 0, 1}, {0, 0, 1}},
    {{1, 0, 1}, {1, 1, 1}, {0, 1, 1}, {0, 0, 1}}, {{0, 0, 0}, {0, 1, 0}, {1, 1, 0}, {1, 0, 0}}};
inline constexpr Vec3 kFaceNormals[6] = {{1, 0, 0},  {-1, 0, 0}, {0, 1, 0},
                                         {0, -1, 0}, {0, 0, 1},  {0, 0, -1}};
inline constexpr std::array<std::uint32_t, 6> kTriangleCorners{0, 1, 2, 0, 2, 3};
inline constexpr std::array<std::uint32_t, 6> kAlternateCorners{0, 1, 3, 1, 2, 3};

enum class ContactShadows { disabled, baked };

struct OcclusionStencil {
    std::array<CellCoord, 4> side, diagonal;
};

constexpr CellCoord offset(CellCoord a, CellCoord b) {
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}

// Each adjacent corner shares an edge sample. Compute the offsets once and
// sample each edge once per face; the entire stencil fits the one-cell halo.
inline constexpr auto kOcclusionStencils = [] {
    std::array<OcclusionStencil, kFaceDirections.size()> stencils{};
    for (unsigned face = 0; face < kFaceDirections.size(); ++face) {
        const auto n = kFaceDirections[face];
        auto &stencil = stencils[face];
        for (unsigned edge = 0; edge < 4; ++edge) {
            const auto a = kFaceCorners[face][edge];
            const auto b = kFaceCorners[face][(edge + 1) % 4];
            const auto tangent = [](std::int64_t normal, float p, float q) -> std::int64_t {
                return normal == 0 && p == q ? (p > 0 ? 1 : -1) : 0;
            };
            stencil.side[edge] = {tangent(n.x, a.x, b.x), tangent(n.y, a.y, b.y),
                                  tangent(n.z, a.z, b.z)};
        }
        for (unsigned corner = 0; corner < 4; ++corner)
            stencil.diagonal[corner] =
                offset(n, offset(stencil.side[corner], stencil.side[(corner + 3) % 4]));
        for (auto &side : stencil.side)
            side = offset(n, side);
    }
    return stencils;
}();

template <class Opaque>
std::array<int, 4> faceOcclusion(CellCoord cell, unsigned face, Opaque opaque) {
    const auto &stencil = kOcclusionStencils[face];
    std::array<bool, 4> side{};
    std::array<int, 4> corners{};
    for (unsigned i = 0; i < 4; ++i)
        side[i] = opaque(offset(cell, stencil.side[i]));
    for (unsigned i = 0; i < 4; ++i) {
        const bool a = side[i], b = side[(i + 3) % 4];
        corners[i] = a && b ? 3 : int(a) + int(b) + int(opaque(offset(cell, stencil.diagonal[i])));
    }
    return corners;
}

struct MeshBudget {
    std::size_t visualVertices, collisionVertices;
    std::size_t bytes{std::numeric_limits<std::size_t>::max()};
};
enum class MeshFailure { none, visualBudget, collisionBudget, byteBudget };

// The sampler provides a one-cell halo without mutating or loading
// storage. Count and reserve first so a hard result budget also bounds allocation.
template <class Sample, class Tint>
MeshFailure mesh_section(SectionMesh &mesh, SectionCoord section, std::uint64_t revision,
                         float voxelSize, const MaterialRegistry &materials, Sample sample,
                         Tint tint, MeshBudget limit,
                         ContactShadows shadows = ContactShadows::baked) {
    const CellCoord base{section.x * kSectionSize, section.y * kSectionSize,
                         section.z * kSectionSize};
    mesh.section = section;
    mesh.origin = {static_cast<float>(base.x) * voxelSize, static_cast<float>(base.y) * voxelSize,
                   static_cast<float>(base.z) * voxelSize};
    mesh.revision = revision;
    std::array<std::uint16_t, kSectionSize * kSectionSize * kSectionSize> masks{};
    constexpr unsigned collisionShift = 6;
    std::size_t visualFaces = 0, collisionFaces = 0, index = 0;
    for (int z = 0; z < kSectionSize; ++z)
        for (int y = 0; y < kSectionSize; ++y)
            for (int x = 0; x < kSectionSize; ++x, ++index) {
                const CellCoord cell{base.x + x, base.y + y, base.z + z};
                const auto &material = materials[sample(cell)];
                if (!material.visible && !material.solid)
                    continue;
                for (unsigned face = 0; face < kFaceDirections.size(); ++face) {
                    const auto d = kFaceDirections[face];
                    const auto &neighbor =
                        materials[sample({cell.x + d.x, cell.y + d.y, cell.z + d.z})];
                    // The less transparent side owns a shared visual boundary. The
                    // collision surface is decided independently below.
                    if (material.visible &&
                        (!neighbor.visible || (!material.translucent() && neighbor.translucent()) ||
                         (material.translucent() && !material.liquid && neighbor.liquid))) {
                        masks[index] |= static_cast<std::uint16_t>(1U << face);
                        ++visualFaces;
                    }
                    if (material.solid && !neighbor.solid) {
                        masks[index] |= static_cast<std::uint16_t>(1U << (face + collisionShift));
                        ++collisionFaces;
                    }
                    if (visualFaces * 4 > limit.visualVertices)
                        return MeshFailure::visualBudget;
                    if (collisionFaces * 4 > limit.collisionVertices)
                        return MeshFailure::collisionBudget;
                }
            }
    constexpr auto indexBytes = 6 * sizeof(std::uint32_t);
    const auto bytes = visualFaces * (4 * sizeof(Vertex) + indexBytes) +
                       collisionFaces * (4 * sizeof(Vec3) + indexBytes);
    if (bytes > limit.bytes)
        return MeshFailure::byteBudget;
    mesh.vertices.reserve(visualFaces * 4);
    mesh.indices.reserve(visualFaces * 6);
    mesh.collisionVertices.reserve(collisionFaces * 4);
    mesh.collisionIndices.reserve(collisionFaces * 6);
    const auto opaque = [&](CellCoord cell) {
        const auto &neighbor = materials[sample(cell)];
        return neighbor.visible && neighbor.solid && !neighbor.translucent();
    };
    index = 0;
    for (int z = 0; z < kSectionSize; ++z)
        for (int y = 0; y < kSectionSize; ++y)
            for (int x = 0; x < kSectionSize; ++x, ++index) {
                const auto mask = masks[index];
                if (mask == 0)
                    continue;
                const CellCoord cell{base.x + x, base.y + y, base.z + z};
                const auto id = sample(cell);
                const auto color = tint(cell, id);
                const auto &material = materials[id];
                const bool shade = shadows == ContactShadows::baked && material.solid &&
                                   !material.translucent();
                for (unsigned face = 0; face < kFaceDirections.size(); ++face) {
                    const bool draw = (mask & (1U << face)) != 0;
                    const bool collide = (mask & (1U << (face + collisionShift))) != 0;
                    if (!draw && !collide)
                        continue;
                    const auto first = static_cast<std::uint32_t>(mesh.vertices.size());
                    const auto collisionFirst =
                        static_cast<std::uint32_t>(mesh.collisionVertices.size());
                    const auto occlusion =
                        (draw && shade) ? faceOcclusion(cell, face, opaque) : std::array<int, 4>{};
                    for (unsigned i = 0; i < 4; ++i) {
                        const auto corner = kFaceCorners[face][i];
                        if (draw) {
                            const float light = 1.0F - .062F * static_cast<float>(occlusion[i]);
                            // Quantize absolute visual corners the same way in every
                            // section. Separately rounded origin + local positions
                            // otherwise crack at one-third-metre voxel seams.
                            const auto world = Vec3{static_cast<float>(cell.x) + corner.x,
                                                    static_cast<float>(cell.y) + corner.y,
                                                    static_cast<float>(cell.z) + corner.z} *
                                               voxelSize;
                            const Color shaded{color.r * light, color.g * light, color.b * light,
                                               color.a};
                            // Lighting renormalizes these vectors. A shortened normal
                            // lets non-liquid alpha surfaces bypass the shared water highlight.
                            const auto normal = !material.liquid && material.translucent()
                                                    ? kFaceNormals[face] * .5F : kFaceNormals[face];
                            mesh.vertices.push_back({world - mesh.origin, normal, shaded, id,
                                                     static_cast<std::uint8_t>(light * 255.F + .5F)});
                        }
                        if (collide) {
                            const auto local = Vec3{static_cast<float>(x) + corner.x,
                                                    static_cast<float>(y) + corner.y,
                                                    static_cast<float>(z) + corner.z} *
                                               voxelSize;
                            // Visual seam and lighting fixes do not alter Jolt triangles.
                            mesh.collisionVertices.push_back(local);
                        }
                    }
                    if (draw) {
                        const auto &triangles =
                            occlusion[0] + occlusion[2] > occlusion[1] + occlusion[3]
                                ? kAlternateCorners
                                : kTriangleCorners;
                        for (const auto offset : triangles)
                            mesh.indices.push_back(first + offset);
                    }
                    if (collide)
                        for (const auto offset : kTriangleCorners)
                            mesh.collisionIndices.push_back(collisionFirst + offset);
                }
            }
    return MeshFailure::none;
}

inline std::size_t mesh_storage_bytes(const SectionMesh &mesh) noexcept {
    return mesh.vertices.capacity() * sizeof(Vertex) +
           mesh.collisionVertices.capacity() * sizeof(Vec3) +
           (mesh.indices.capacity() + mesh.collisionIndices.capacity()) * sizeof(std::uint32_t);
}

} // namespace birch::detail
