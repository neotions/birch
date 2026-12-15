#pragma once

#include "birch/terrain_views.hpp"
#include "knockwater_scene.hpp"

namespace dangerous_cavern::knockwater {
// This immutable source is used only for cartography. Exact queries continue
// through the mounted pack and the instance's committed terrain edits.
struct FloorMap {
    unsigned layer;
    birch::WorldBounds bounds() const {
        return knockwater::bounds;
    }
    birch::ExteriorCoverage exterior_coverage() const {
        return birch::ExteriorCoverage::baseTerrainAndWater;
    }
    birch::CellRead base_cell(birch::CellCoord) const {
        return {birch::CellStatus::unloaded, {}};
    }
    birch::ExteriorSample exterior(std::int64_t x, std::int64_t z) const {
        const auto top = scene()->exterior_surface(x, z);
        return {top.height, top.color};
    }
    void map_tile(birch::CartographicLayer, const birch::MapTileRequest &tile,
                  std::span<birch::CartographicSample> pixels) const {
        std::size_t next{};
        for (int row = 0; row < tile.rows; ++row)
            for (int col = 0; col < tile.columns; ++col) {
                const auto sample = map_surface(layer, tile.cell_x(col), tile.cell_z(row));
                // No floor on this tier means solid rock. The default color is white.
                constexpr birch::Color rock{.075F, .065F, .11F, 1.F};
                pixels[next++] = {sample.height, sample.height ? sample.color : rock};
            }
    }
};

inline auto navigation() {
    return [](Vec3 feet) {
        static constexpr std::array floors{FloorMap{0}, FloorMap{1}, FloorMap{2}};
        const auto index = tier(feet);
        return std::pair{birch::TerrainViews::from_source(floors.at(index)),
                         std::uint64_t{index + 1U}};
    };
}
} // namespace dangerous_cavern::knockwater
