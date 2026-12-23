#include "birch/terrain_views.hpp"

#include "birch/world_scene.hpp"

#include <array>
#include <limits>
#include <stdexcept>

namespace birch {
namespace {

// Pixel centers on a half-open rectangle; equivalent to
// floor((2*i+1)*extent/(2*count)), without multiplying a world-sized extent.
std::int64_t axis_sample(std::int64_t origin, std::int64_t extent, int count, int i) {
    if (extent <= 0 || count <= 0 || count > TerrainViews::maxTileSide || i < 0 || i >= count)
        throw std::invalid_argument("invalid cartographic sample axis");
    const auto numerator = 2 * i + 1, denominator = 2 * count;
    const auto offset = (extent / denominator) * numerator +
                        (extent % denominator) * numerator / denominator;
    if (origin > std::numeric_limits<std::int64_t>::max() - offset)
        throw std::out_of_range("cartographic sample outside signed cell coordinates");
    return origin + offset;
}

bool contains_axis(std::int64_t first, std::int64_t extent, std::int64_t lo, std::int64_t hi) {
    if (extent <= 0 || first < lo || first >= hi)
        return false;
    // Unsigned difference here is the positive mathematical distance. In
    // particular, first + extent cannot wrap when asked to validate a request.
    return static_cast<std::uint64_t>(extent) <=
           static_cast<std::uint64_t>(hi) - static_cast<std::uint64_t>(first);
}

void sample_navigation(const void *context, CartographicLayer, const MapTileRequest &tile,
                       std::span<CartographicSample> out) {
    const auto &source = *static_cast<const WorldDefinition *>(context);
    std::array<std::int64_t, TerrainViews::maxTileSide> xs;
    for (int x = 0; x < tile.columns; ++x)
        xs[static_cast<std::size_t>(x)] = tile.cell_x(x);
    std::size_t next = 0;
    for (int row = 0; row < tile.rows; ++row) {
        const auto z = tile.cell_z(row);
        for (int column = 0; column < tile.columns; ++column) {
            const auto sample = source.navigation_surface(xs[static_cast<std::size_t>(column)], z);
            out[next++] = {sample.height, sample.color};
        }
    }
}

} // namespace

std::int64_t MapTileRequest::cell_x(int column) const {
    return axis_sample(x, widthCells, columns, column);
}
std::int64_t MapTileRequest::cell_z(int row) const {
    return axis_sample(z, depthCells, rows, row);
}

TerrainViews::TerrainViews(const WorldDefinition &definition)
    : TerrainViews(definition.bounds(),
                   definition.includes_exterior_shell() ? ExteriorCoverage::baseTerrainWaterAndShell
                                           : ExteriorCoverage::baseTerrainAndWater,
                   &definition,
                   [](const void *p, CellCoord cell) {
                       return CellRead{CellStatus::resident,
                                       static_cast<const WorldDefinition *>(p)->material(cell)};
                   },
                   sample_navigation,
                   [](const void *p, std::int64_t x, std::int64_t z) {
                       const auto sample = static_cast<const WorldDefinition *>(p)->exterior_surface(x, z);
                       return ExteriorSample{sample.height, sample.color};
                   }) {}

TerrainViews::TerrainViews(WorldBounds bounds, ExteriorCoverage coverage, const void *source,
                           CellFn cell, TileFn tile, ExteriorFn sampleExterior)
    : bounds_(bounds), coverage_(coverage), source_(source), cell_(cell), tile_(tile),
      exterior_(sampleExterior) {
    if (bounds.min.x >= bounds.max.x || bounds.min.y >= bounds.max.y || bounds.min.z >= bounds.max.z)
        throw std::invalid_argument("empty terrain source domain");
}

CellRead TerrainViews::base_cell(CellCoord cell) const {
    if (!bounds_.contains(cell))
        return {CellStatus::outsideWorld, {}};
    return cell_(source_, cell);
}

void TerrainViews::map_tile(CartographicLayer layer, const MapTileRequest &tile,
                            std::span<CartographicSample> destination) const {
    if (layer != CartographicLayer::navigation || tile.columns <= 0 || tile.rows <= 0 ||
        tile.columns > maxTileSide || tile.rows > maxTileSide ||
        destination.size() != static_cast<std::size_t>(tile.columns * tile.rows))
        throw std::invalid_argument("invalid cartographic layer, tile size or buffer");
    if (!contains_axis(tile.x, tile.widthCells, bounds_.min.x, bounds_.max.x) ||
        !contains_axis(tile.z, tile.depthCells, bounds_.min.z, bounds_.max.z))
        throw std::out_of_range("cartographic tile outside terrain domain");
    tile_(source_, layer, tile, destination);
}

ExteriorSample TerrainViews::exterior(std::int64_t x, std::int64_t z) const {
    if (!bounds_.contains({x, bounds_.min.y, z}))
        throw std::out_of_range("exterior sample outside terrain domain");
    return exterior_(source_, x, z);
}

} // namespace birch
