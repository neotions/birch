#pragma once

#include "birch/world.hpp"

#include <cstdint>
#include <span>

namespace birch {

class WorldDefinition;

// A named cartographic product. This is the game's navigation layer; an indoor
// plan can deliberately omit a roof. It is never evidence of traversability.
enum class CartographicLayer { navigation };
struct CartographicSample {
    int height{}; // Elevation in cells, NOT a Y coordinate to read for collision.
    Color color{};
};

// An exterior height field is not a map slice or an occupancy query. Both
// fidelity classes describe immutable BASE terrain only. Neither promises
// vegetation, runtime terrain edits, moving entities or interior surfaces.
enum class ExteriorCoverage { baseTerrainAndWater, baseTerrainWaterAndShell };
struct ExteriorSample {
    int height{}; // Top elevation in cells, not metres.
    Color color{};
};

struct MapTileRequest {
    std::int64_t x{}, z{}, widthCells{}, depthCells{}; // Half-open XZ region.
    int columns{}, rows{};                            // Row-major, +X then +Z.
    [[nodiscard]] std::int64_t cell_x(int column) const;
    [[nodiscard]] std::int64_t cell_z(int row) const;
};

// One borrowed, immutable source per mount. This object does not own live
// entities, edits, residency or simulation. It can be copied into a bounded
// job only while the source outlives it. No virtual calls in the mesher's
// voxel loop; the map callback is dispatched **once per tile**, not per pixel.
class TerrainViews {
  public:
    explicit TerrainViews(const WorldDefinition &definition);
    TerrainViews(const WorldDefinition &&) = delete;

    // A game (or later a cooked provider) can bind its own products without
    // renderer switches. The source must be immutable/thread-safe for all
    // its readers; map_tile receives a validated geometry and destination.
    template <class Source> static TerrainViews from_source(Source &source) {
        return TerrainViews{
            source.bounds(), source.exterior_coverage(), &source,
            [](const void *p, CellCoord c) { return static_cast<const Source *>(p)->base_cell(c); },
            [](const void *p, CartographicLayer layer, const MapTileRequest &tile,
               std::span<CartographicSample> out) {
                static_cast<const Source *>(p)->map_tile(layer, tile, out);
            },
            [](const void *p, std::int64_t x, std::int64_t z) {
                return static_cast<const Source *>(p)->exterior(x, z);
            }};
    }

    [[nodiscard]] WorldBounds bounds() const noexcept { return bounds_; }
    [[nodiscard]] ExteriorCoverage exterior_coverage() const noexcept { return coverage_; }

    // "Resident" on this base read means a known generated/supplied value,
    // not that physics, the streamer or a GPU buffer is ready at this cell.
    // Missing data remains unloaded; outside is never a known-air result.
    [[nodiscard]] CellRead base_cell(CellCoord cell) const;
    void map_tile(CartographicLayer layer, const MapTileRequest &tile,
                  std::span<CartographicSample> destination) const;
    // Callers decide their boundary policy (e.g. clamp an outer mesh vertex
    // to its last in-bounds sample). Outside coordinates are rejected here.
    [[nodiscard]] ExteriorSample exterior(std::int64_t x, std::int64_t z) const;

    static constexpr int maxTileSide = 256;

  private:
    using CellFn = CellRead (*)(const void *, CellCoord);
    using TileFn = void (*)(const void *, CartographicLayer, const MapTileRequest &,
                            std::span<CartographicSample>);
    using ExteriorFn = ExteriorSample (*)(const void *, std::int64_t, std::int64_t);

    TerrainViews(WorldBounds bounds, ExteriorCoverage coverage, const void *source,
                 CellFn cell, TileFn tile, ExteriorFn exterior);
    WorldBounds bounds_;
    ExteriorCoverage coverage_;
    const void *source_;
    CellFn cell_;
    TileFn tile_;
    ExteriorFn exterior_;
};

} // namespace birch
