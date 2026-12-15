#pragma once

#include "birch/world_scene.hpp"

namespace birch_demo {
using namespace birch;

inline constexpr int kWorldSceneExtent = 8192;
inline constexpr int kWorldSceneHeight = 256;
inline constexpr int kWorldSceneCenter = kWorldSceneExtent / 2;
inline constexpr WorldBounds kWorldSceneBounds{
    {0, 0, 0}, {kWorldSceneExtent, kWorldSceneHeight, kWorldSceneExtent}};
inline constexpr WorldBounds kXtremeBounds{{0, 0, 0}, {65536, 512, 65536}};
inline constexpr WorldBounds kMountainVistaBounds{{0, 0, 0}, {4096, 1024, 4096}};
inline constexpr WorldBounds kLaboratoryBounds{{0, 0, 0}, {4 * kColumnWidth, 64, 4 * kColumnWidth}};
enum class DemoSelection { legacy, hazardous, dangerous, rainwatch, gullrock };
enum class WorldMode { peaceful, mini, xtreme, mountainVista, laboratory };
inline constexpr ColumnCoord kMiniColumn{kWorldSceneCenter / kColumnWidth,
                                         kWorldSceneCenter / kColumnWidth};
inline constexpr int kPondSurface = 32;
inline constexpr int kPondMaxDepth = 30;

constexpr WorldBounds scene_bounds(bool mini) noexcept {
    return mini ? WorldBounds{{kWorldSceneCenter, 0, kWorldSceneCenter},
                              {kWorldSceneCenter + 2 * kColumnWidth, kWorldSceneHeight,
                               kWorldSceneCenter + 2 * kColumnWidth}}
                : kWorldSceneBounds;
}

// Bridge for an authored interior in the legacy indoor scene. Native providers
// author their own geometry and do not need it. The caller supplies exact cells,
// floor level and a map landmark; sampling never calls gameplay or rendering.
struct SceneInterior {
    WorldBounds bounds;
    SceneLandmark landmark;
    int floor;
    std::function<MaterialId(CellCoord)> material;
};

// A small game-side convenience for its existing procedural recipes.
class DemoWorldDefinition : public WorldDefinition {
  public:
    explicit DemoWorldDefinition(WorldMode mode = WorldMode::peaceful);
    using WorldDefinition::WorldDefinition;
};

inline bool is_vista(const WorldDefinition &world) noexcept {
    return world.biome() && world.biome()->id == "birch-demo:mountain-vista";
}
inline bool is_xtreme(const WorldDefinition &world) noexcept {
    return world.biome() && world.biome()->id == "birch-demo:xtreme";
}

// Add rooms during authoring, before handing the definition to a runtime.
void add_demo_interior(WorldDefinition &world, SceneInterior interior);
} // namespace birch_demo
