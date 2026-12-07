#pragma once

#include "birch/terrain_views.hpp"
#include "birch/world_scene.hpp"
#include "birch/ui_components.hpp"
#include "ui_icons.hpp"

#include <vector>

namespace birch::app {

// +X is east and +Z is south. The small fixtures fit at 1:1 aspect; larger
// realms use a local area clamped to playable bounds.
struct MapRegion {
    std::int64_t x{}, z{}, cells{};

    [[nodiscard]] Vec3 fraction(Vec3 metres) const {
        return {(metres.x / kWorldVoxelSize - static_cast<float>(x)) / static_cast<float>(cells),
                (metres.z / kWorldVoxelSize - static_cast<float>(z)) / static_cast<float>(cells), 0};
    }
};

inline MapRegion map_region(WorldBounds bounds, Vec3 feet, std::int64_t localCells) {
    const auto cells = std::min({localCells, bounds.max.x - bounds.min.x, bounds.max.z - bounds.min.z});
    const auto axis = [cells](float metres, std::int64_t low, std::int64_t high) {
        const auto center = static_cast<std::int64_t>(std::floor(metres / kWorldVoxelSize));
        return std::clamp(center - cells / 2, low, high - cells);
    };
    return {axis(feet.x, bounds.min.x, bounds.max.x), axis(feet.z, bounds.min.z, bounds.max.z), cells};
}

inline std::array<Vec3, 3> map_arrow(Vec3 point, Vec3 facing, float size) {
    return ui::map_arrow(point, {facing.x, facing.z, 0}, size);
}

class WorldMap {
  public:
    static constexpr int tiles = 64;

    void sample(const TerrainViews &terrain, WorldBounds playableBounds, Vec3 feet,
                std::int64_t localCells, std::span<const SceneLandmark> landmarks) {
        const auto region = map_region(playableBounds, feet, localCells);
        std::array<CartographicSample, tiles * tiles> samples;
        terrain.map_tile(CartographicLayer::navigation,
                         {region.x, region.z, region.cells, region.cells, tiles, tiles}, samples);
        region_ = region;
        for (std::size_t i = 0; i < terrain_.size(); ++i)
            terrain_[i] = {static_cast<float>(samples[i].height), samples[i].color};
        markers_.clear();
        for (const auto &marker : landmarks)
            markers_.push_back({region_.fraction(marker.position), marker.name,
                marker.biome == "Laboratory" ? chamber_icon(marker.name) : std::nullopt});
    }

    void sample(const WorldDefinition &world, WorldBounds bounds, Vec3 feet) {
        sample(TerrainViews{world}, bounds, feet, world.terrain_presentation().mapCells,
               world.landmarks());
    }

    [[nodiscard]] MapRegion region() const { return region_; }
    [[nodiscard]] const ui::MapTile &tile(int x, int z) const { return terrain_[z * tiles + x]; }

    [[nodiscard]] ui::MapView view(Vec3 feet, Vec3 facing) const {
        return {terrain_, tiles, region_.fraction(feet), {facing.x, facing.z, 0},
                static_cast<float>(region_.cells) * kWorldVoxelSize, markers_, "M / Esc to close"};
    }

  private:
    MapRegion region_{};
    std::array<ui::MapTile, tiles * tiles> terrain_{};
    std::vector<ui::MapMarker> markers_;
};

} // namespace birch::app
