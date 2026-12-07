// Immutable, session-local edits on top of an exact, immutable terrain provider.
// This is not a second resident world: cells missing from the delta still belong
// to their provider. A present air override explicitly erases a base solid.
#pragma once

#include "birch/chunk_streamer.hpp"
#include <functional>

namespace birch {

struct TerrainOverride {
    CellCoord cell;
    MaterialId material{};
    friend bool operator==(const TerrainOverride &, const TerrainOverride &) = default;
};

struct TerrainDeltaLimits {
    std::size_t max_edit_cells{128};
    std::size_t max_affected_columns{16}; // Includes build dependencies, not just edited columns.
    std::size_t max_overrides{8192};      // Retained cells per mount, across transactions.
};

enum class TerrainDeltaError {
    none, tooManyCells, tooManyColumns, capacity, outsideWorld, unavailable,
    unknownMaterial, guardFailed, duplicateCell
};

// Must read the immutable base, never an already-edited resident mesh. May
// resolve an unmounted procedural column exactly, or explicitly say unavailable.
using TerrainBaseRead = std::function<CellRead(CellCoord)>;
struct TerrainDeltaStage;

class TerrainDeltaSnapshot {
  public:
    TerrainDeltaSnapshot() noexcept = default;
    [[nodiscard]] std::size_t size() const noexcept;
    [[nodiscard]] std::optional<MaterialId> override_at(CellCoord cell) const noexcept;

    // Once per column job, not once per sample. Only explicit cells in the
    // builder's exact 66x66 XZ footprint (64x64 plus its one-cell halo).
    [[nodiscard]] std::vector<TerrainOverride> halo_overrides(ColumnCoord build) const;

    // Actor state, mount identity, and pipeline/ticket freshness are separate.
    // An unrelated edit, even in the interior of an adjacent column, does not
    // invalidate the sampled input of this build.
    [[nodiscard]] bool same_build_inputs(ColumnCoord build,
                                          const TerrainDeltaSnapshot &other) const noexcept;

  private:
    struct Directory;
    std::shared_ptr<const Directory> directory_;
    friend TerrainDeltaStage stage_terrain_edits(const TerrainDeltaSnapshot &, WorldBounds,
        const MaterialRegistry &, std::span<const VoxelEdit>, const TerrainBaseRead &, TerrainDeltaLimits);
};

struct TerrainDeltaStage {
    TerrainDeltaError error{TerrainDeltaError::none};
    TerrainDeltaSnapshot snapshot;           // Candidate on success; previous snapshot on failure.
    std::vector<ColumnCoord> affected_columns; // Sorted unique dependent builds within playable bounds.
    std::vector<VoxelEdit> changes;           // Effective changes; expected always contains actual old value.
    explicit operator bool() const noexcept { return error == TerrainDeltaError::none; }
};

// Staging is pure; success is not a published edit or a gameplay event. The
// owner must revalidate mount, sampled input, guards and live actor occupancy
// before committing at a safe tick with coherent collision. A concurrent edit
// must not be lost: restage on the new head rather than assigning an old fork.
[[nodiscard]] TerrainDeltaStage stage_terrain_edits(
    const TerrainDeltaSnapshot &prior, WorldBounds playable, const MaterialRegistry &materials,
    std::span<const VoxelEdit> edits, const TerrainBaseRead &read_base, TerrainDeltaLimits limits = {});

} // namespace birch