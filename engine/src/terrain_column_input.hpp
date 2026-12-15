#pragma once

#include "birch/terrain_delta.hpp"
#include "birch/world_scene.hpp"
#include "section_mesh.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <limits>
#include <stdexcept>

namespace birch::detail {

// Private bulk contract between a mounted base producer and the common near
// terrain compiler. One signed-cell border is part of the input, even on the
// diagonals (the contact-shadow stencil needs it). Neither mesh nor collision
// asks which game authored a cell. Air outside the asset is a boundary policy
// of this producer, never a substitute for an unavailable required input.
struct ColumnField {
    static constexpr int side = kColumnWidth + 2;
    static constexpr std::size_t plane = static_cast<std::size_t>(side) * side;
    CellCoord origin;
    int height;
    int highest{};           // Exclusive nonempty bound across interior AND halo.
    int uniformBelow{};      // [0, uniformBelow) shares one material, including halo.
    MaterialId deepMaterial{};
    std::vector<MaterialId> cells;
    std::array<Color, plane> tints{};

    ColumnField(CellCoord base, int sampledHeight, int uniformDepth, MaterialId deep)
        : origin(base), height(sampledHeight), uniformBelow(uniformDepth), deepMaterial(deep),
          cells(plane * static_cast<std::size_t>(sampledHeight + 2), MaterialId{}) {}

    static constexpr std::size_t xz(int localX, int localZ) noexcept {
        return static_cast<std::size_t>(localX + localZ * side);
    }
    static constexpr std::size_t index(int localX, int y, int localZ) noexcept {
        return xz(localX, localZ) + static_cast<std::size_t>(y + 1) * plane;
    }
    MaterialId get(CellCoord c) const noexcept {
        return cells[index(static_cast<int>(c.x - origin.x) + 1, static_cast<int>(c.y),
                           static_cast<int>(c.z - origin.z) + 1)];
    }
    Color tint_at(CellCoord c) const noexcept {
        return tints[xz(static_cast<int>(c.x - origin.x) + 1, static_cast<int>(c.z - origin.z) + 1)];
    }
    void apply(std::span<const TerrainOverride> changes) {
        for (const auto &change : changes) {
            const auto c = change.cell;
            const auto x = c.x - origin.x + 1, z = c.z - origin.z + 1;
            if (x < 0 || x >= side || z < 0 || z >= side || c.y < 0 || c.y >= height)
                throw std::logic_error("Terrain override outside pinned column footprint");
            cells[index(static_cast<int>(x), static_cast<int>(c.y), static_cast<int>(z))] = change.material;
            if (change.material != MaterialId{})
                highest = std::max(highest, static_cast<int>(c.y) + 1);
            if (change.material != deepMaterial)
                uniformBelow = std::min(uniformBelow, static_cast<int>(c.y));
        }
    }
};

// A static curtain can feed an exposed pool across a column seam. Use the
// same one-cell halo and terrain edits as the visible mesh, without casting
// rays, querying the streaming cache or growing the simulated liquid domain.
inline void record_liquid_contact(BuiltColumn &out, CellCoord cell, const ColumnField &field,
                                  const WorldSceneProvider &source) {
    const auto &materials = source.materials();
    if (out.liquidContactCount == out.liquidContacts.size() || cell.y + 2 >= field.height ||
        materials[field.get(offset(cell, {0,1,0}))].visible)
        return;
    for (unsigned face : {0U,1U,4U,5U}) {
        const auto side = offset(cell, kFaceDirections[face]);
        if (!materials[field.get(offset(side, {0,1,0}))].liquid ||
            !materials[field.get(offset(side, {0,2,0}))].liquid)
            continue;
        const Vec3 p = Vec3{static_cast<float>(cell.x) + .5F, static_cast<float>(cell.y) + 1.F,
                            static_cast<float>(cell.z) + .5F} * kWorldVoxelSize;
        const Vec3 flow = source.liquid_current(p + kFaceNormals[face] * kWorldVoxelSize +
                                               Vec3{0, .5F * kWorldVoxelSize, 0});
        if (!finite(flow) || (flow.y <= .15F && flow.x * flow.x + flow.z * flow.z <= .01F))
            continue;
        for (std::size_t i = 0; i < out.liquidContactCount; ++i)
            if (lengthSquared(out.liquidContacts[i]-p) < .55F*.55F)
                return;
        out.liquidContacts[out.liquidContactCount++] = p;
        return;
    }
}

// Call once per column, not once per voxel. The game's base sampler is allowed
// a fast bulk path (e.g. prefilled deep rock); neither the source nor individual
// cells need virtual dispatch. Palette/tint and optional decorations are inputs
// to the same resolver that supplies the exact material and collider samples.
template <class FillBase, class Tint, class Decorate>
BuiltColumn compile_column(ColumnCoord key, int worldHeight, int baseSampleHeight,
                           MaterialId deepMaterial, std::size_t plantCapacity,
                           const MaterialRegistry &materials, const TerrainDeltaSnapshot &snapshot,
                           std::size_t byteLimit, FillBase &&fill, Tint &&tint, Decorate &&decorate,
                           const WorldSceneProvider *movingWater = nullptr,
                           bool buildRainStops = false) {
    const auto changes = snapshot.halo_overrides(key);
    int sampled = baseSampleHeight;
    for (const auto &c : changes) {
        if (c.cell.y < 0 || c.cell.y >= worldHeight)
            throw std::logic_error("Terrain override outside asset height");
        // Storage copies entire nonuniform 32^3 chunks, including their empty
        // upper half. A 16-cell rounding here reads past a last partial chunk.
        sampled = std::max(sampled, static_cast<int>((c.cell.y / kChunkSize + 1) * kChunkSize));
    }
    if (sampled <= 0 || worldHeight < sampled || sampled % kChunkSize || worldHeight % kChunkSize)
        throw std::invalid_argument("Terrain producer height is not chunk aligned");
    const auto chunkLayers = static_cast<std::size_t>(worldHeight / kChunkSize);
    const auto sectionCount = static_cast<std::size_t>(sampled / kSectionSize) * 16;
    const std::size_t stops = buildRainStops ? kColumnWidth * kColumnWidth : 0;
    const auto storageCeiling =
        sizeof(BuiltColumn) + stops * sizeof(std::int32_t) + sectionCount * sizeof(SectionMesh) +
        plantCapacity * sizeof(ScenePlant) +
        4 * chunkLayers * (sizeof(Chunk) + kChunkVolume * sizeof(MaterialId));
    if (byteLimit < storageCeiling)
        throw std::length_error("column slot cannot cover bounded voxel storage");
    const auto start = std::chrono::steady_clock::now();
    BuiltColumn out;
    out.column = key;
    out.chunks.resize(chunkLayers * 4);
    out.sections.reserve(sectionCount);
    out.plants.reserve(plantCapacity);
    const CellCoord base{key.x * kColumnWidth, 0, key.z * kColumnWidth};
    ColumnField field(base, sampled, worldHeight, deepMaterial);
    fill(field, out.plants);
    field.apply(changes);
    if (buildRainStops) {
        out.rainStops.resize(stops);
        for (int z = 0; z < kColumnWidth; ++z)
            for (int x = 0; x < kColumnWidth; ++x)
                for (int y = field.highest - 1; y >= 0; --y) {
                    const auto &material =
                        materials[field.cells[ColumnField::index(x + 1, y, z + 1)]];
                    if (material.solid || material.liquid) {
                        out.rainStops[static_cast<std::size_t>(z * kColumnWidth + x)] =
                            material.liquid ? -(y + 1) : y + 1;
                        break;
                    }
                }
    }
    // An untouched procedural neighbor remains procedural even when its storage
    // chunk contains an explicit air tombstone. The patch never fabricates a
    // dense 'empty' chunk or bypasses the builder's original safety ceilings.
    for (std::size_t cy = 0; cy < chunkLayers; ++cy) {
        const int y0 = static_cast<int>(cy) * kChunkSize;
        if (y0 >= field.highest)
            continue;
        for (int cz = 0; cz < 2; ++cz)
            for (int cx = 0; cx < 2; ++cx) {
                auto &dst = out.chunks[cy * 4 + static_cast<std::size_t>(cz * 2 + cx)];
                if (y0 + kChunkSize <= field.uniformBelow) {
                    dst = Chunk(field.deepMaterial);
                    continue;
                }
                const int ox = cx * kChunkSize + 1, oz = cz * kChunkSize + 1;
                Chunk chunk(field.cells[ColumnField::index(ox, y0, oz)]);
                for (int z = 0; z < kChunkSize; ++z)
                    for (int y = 0; y < kChunkSize; ++y)
                        for (int x = 0; x < kChunkSize; ++x)
                            chunk.set(x, y, z, field.cells[ColumnField::index(x + ox, y + y0, z + oz)]);
                chunk.compact();
                dst = std::move(chunk);
            }
    }
    const auto meshing = std::chrono::steady_clock::now();
    std::size_t bytes = out.storage_bytes();
    if (bytes > byteLimit) throw std::length_error("column data exceeds slot byte limit");
    const auto exact = [&](CellCoord c) { return field.get(c); };
    const auto color = [&](CellCoord c, MaterialId m) {
        if (movingWater && materials[m].liquid)
            record_liquid_contact(out, c, field, *movingWater);
        return tint(field, c, m);
    };
    for (int sy = 0; sy < sampled / kSectionSize; ++sy) {
        if (sy * kSectionSize >= field.highest || (sy + 1) * kSectionSize < field.uniformBelow)
            continue;
        for (int sz = 0; sz < kColumnWidth / kSectionSize; ++sz)
            for (int sx = 0; sx < kColumnWidth / kSectionSize; ++sx) {
                const SectionCoord section{base.x / kSectionSize + sx, sy, base.z / kSectionSize + sz};
                SectionMesh mesh;
                constexpr auto unlimited = std::numeric_limits<std::size_t>::max();
                if (mesh_section(mesh, section, 1, kWorldVoxelSize, materials, exact, color,
                                 {unlimited, unlimited, byteLimit - bytes}) != MeshFailure::none)
                    throw std::length_error("column mesh exceeds reserved result bytes");
                decorate(field, mesh, byteLimit - bytes);
                const auto used = mesh_storage_bytes(mesh);
                if (used > byteLimit - bytes)
                    throw std::length_error("column allocations exceed reserved result bytes");
                bytes += used;
                if (!mesh.vertices.empty() || !mesh.collisionVertices.empty())
                    out.sections.push_back(std::move(mesh));
            }
    }
    using Ms = std::chrono::duration<double, std::milli>;
    out.sample_ms = Ms(meshing - start).count();
    out.mesh_ms = Ms(std::chrono::steady_clock::now() - meshing).count();
    return out;
}

} // namespace birch::detail

