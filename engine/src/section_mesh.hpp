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

// Sample two sides and their diagonal just outside this exposed face. This
// fits the existing one-cell halo, even at a section or column corner.
template <class Opaque>
int cornerOcclusion(CellCoord cell, CellCoord normal, Vec3 corner, Opaque opaque) {
    const CellCoord outside{cell.x + normal.x, cell.y + normal.y, cell.z + normal.z};
    const std::array<std::int64_t, 3> n{normal.x, normal.y, normal.z};
    const std::array<float, 3> c{corner.x, corner.y, corner.z};
    std::array<std::int64_t, 3> side[2]{};
    unsigned next = 0;
    for (unsigned axis = 0; axis < 3; ++axis)
        if (n[axis] == 0)
            side[next++][axis] = c[axis] > 0 ? 1 : -1;
    const bool a = opaque({outside.x + side[0][0], outside.y + side[0][1], outside.z + side[0][2]});
    const bool b = opaque({outside.x + side[1][0], outside.y + side[1][1], outside.z + side[1][2]});
    if (a && b)
        return 3;
    return int(a) + int(b) +
           int(opaque({outside.x + side[0][0] + side[1][0], outside.y + side[0][1] + side[1][1],
                       outside.z + side[0][2] + side[1][2]}));
}

struct MeshBudget {
    std::size_t visualVertices, collisionVertices;
    std::size_t bytes{std::numeric_limits<std::size_t>::max()};
};
enum class MeshFailure { none, visualBudget, collisionBudget, byteBudget };

// The sampler provides the surrounding six cells without mutating or loading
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
                    // Visible and solid boundaries are independent.
                    if (material.visible && !neighbor.visible) {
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
        return neighbor.visible && neighbor.solid;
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
                for (unsigned face = 0; face < kFaceDirections.size(); ++face) {
                    const bool draw = (mask & (1U << face)) != 0;
                    const bool collide = (mask & (1U << (face + collisionShift))) != 0;
                    if (!draw && !collide)
                        continue;
                    const auto first = static_cast<std::uint32_t>(mesh.vertices.size());
                    const auto collisionFirst =
                        static_cast<std::uint32_t>(mesh.collisionVertices.size());
                    std::array<int, 4> occlusion{};
                    for (unsigned i = 0; i < 4; ++i) {
                        const auto corner = kFaceCorners[face][i];
                        if (draw) {
                            if (shadows == ContactShadows::baked && materials[id].solid)
                                occlusion[i] =
                                    cornerOcclusion(cell, kFaceDirections[face], corner, opaque);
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
                            mesh.vertices.push_back(
                                {world - mesh.origin, kFaceNormals[face], shaded, id});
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
