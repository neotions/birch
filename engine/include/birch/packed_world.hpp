#pragma once

#include "birch/world_scene.hpp"

#include <filesystem>

namespace birch {

// Only a sparse or recipe pack may ask its versioned authoring provider for
// absent columns. Missing/corrupt bytes in an indexed column always fail.
enum class PackedCoverage : std::uint8_t { complete, sparse, recipe };

struct WorldPackInfo {
    PackedCoverage coverage;
    std::uint64_t revision;
    std::size_t columns;
    std::uint64_t fileBytes;
};

// Empty selection means every column for complete, or a zero-column recipe
// reference for recipe. Sparse requires an explicit, nonempty selection.
// Baking reads immutable base terrain, never a live session's edit delta.
void write_world_pack(const std::filesystem::path &path, const WorldDefinition &authored,
                      std::span<const ColumnCoord> columns = {},
                      PackedCoverage coverage = PackedCoverage::complete,
                      std::uint64_t revision = 0);

[[nodiscard]] WorldPackInfo inspect_world_pack(const std::filesystem::path &path);

// Keep the author's game rules, models and materials. In a baked column, the
// file, not the authoring provider, supplies exact occupancy and typed views.
[[nodiscard]] WorldDefinition mount_world_pack(const std::filesystem::path &path,
                                                WorldDefinition authored,
                                                PackedCoverage coverage = PackedCoverage::complete,
                                                std::uint64_t revision = 0);
} // namespace birch

