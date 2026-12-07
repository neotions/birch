#pragma once
#include "birch/sound_events.hpp"
#include "birch/scene_terrain_control.hpp"

#include "birch/chunk_streamer.hpp"

#include <optional>

namespace birch {

inline constexpr float kWorldVoxelSize = 1.0F / 3.0F;
inline constexpr int kWorldSceneExtent = 8192;
inline constexpr int kWorldSceneHeight = 256;
inline constexpr int kWorldSceneCenter = kWorldSceneExtent / 2;
inline constexpr WorldBounds kWorldSceneBounds{
    {0, 0, 0}, {kWorldSceneExtent, kWorldSceneHeight, kWorldSceneExtent}};
inline constexpr WorldBounds kXtremeBounds{{0, 0, 0}, {65536, 512, 65536}};
inline constexpr WorldBounds kMountainVistaBounds{{0, 0, 0}, {4096, 1024, 4096}};
inline constexpr WorldBounds kLaboratoryBounds{{0, 0, 0}, {4 * kColumnWidth, 64, 4 * kColumnWidth}};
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

struct SceneObject {
    std::string_view name;
    Aabb bounds;
    // A plant landmark is an alias for its rooted entity, not a second entity.
    std::optional<CellCoord> plantRoot{};
};
struct SceneSign {
    SceneObject object;
    std::string_view destination;
};
enum class SceneRole { patrol, wait, notice };
enum class Animal { human, hare, fox, deer, badger, goose, squirrel, marmot, raven };
struct SceneNpc {
    std::string_view name;
    Vec3 position;
    SceneRole role;
    Animal animal = Animal::human;
};
struct SceneBox {
    Vec3 center, size;
    Color color;
    int stridePhase{}; // Opposite signs swing alternate pairs of feet.
};

struct SceneResident {
    std::string_view name;
    CellCoord home, destination{};
    float radius, height;
    std::span<const SceneBox> model;
    bool plant{};
    unsigned travelTicks{}, pauseTicks{};
    float hopHeight{};
    float diveDepth{};
    unsigned diveStart{}, diveTicks{};
    unsigned strideTicks{};
    bool loonCall{};
};

struct LabStation {
    Vec3 position;
    std::string_view effect;
};

struct SceneItemPlacement {
    std::string_view itemId;
    Vec3 position;
};

struct LabLeverPlacement {
    Vec3 lever, lamp;
};

struct LabPartitionPlacement {
    Aabb closed;
    Vec3 raisedMinimum;
    std::array<Vec3, 2> switches;
};

struct LabDemonstrator {
    Vec3 start;
    float takeoffZ, finishZ;
};

struct SceneLandmark {
    std::string_view biome, name;
    Vec3 position;
    std::span<const CellCoord> waypoints;
};

// Immutable identity of a plant in the world. A tree's crown may span columns,
// but its entity belongs only to the column containing its root.
struct ScenePlant {
    CellCoord root;
    std::string_view name;
    friend constexpr bool operator==(const ScenePlant &, const ScenePlant &) = default;
};
inline constexpr int kGrassPatchWidth = 4;
inline constexpr int kGrassColumnRadius = 3;
inline constexpr float kGrassBladeHeightLimit = .18F;
inline constexpr std::size_t kMaxGrassTuftsPerColumn =
    (kColumnWidth / kGrassPatchWidth) * (kColumnWidth / kGrassPatchWidth);
inline constexpr std::size_t kMaxPlantsPerColumn = 42;

enum class LiquidSpace { blocked, flowable, receivingWater };

struct LiquidSource {
    CellCoord cell;
    MaterialId material;
    Color color;
};

struct TerrainPresentation {
    std::int64_t mapCells;
    bool useExteriorLod;
};

struct DistantSurface {
    int height;
    Color color;
};

// Owns only immutable authoring data. Generation is a pure function of absolute
// coordinates, including when Mini displays a clipped window of the same scene.
class WorldDefinition {
  public:
    explicit WorldDefinition(WorldMode mode = WorldMode::peaceful);
    [[nodiscard]] bool amplified() const noexcept {
        return !heights_.empty();
    }
    [[nodiscard]] bool mountain_vista() const noexcept {
        return mode_ == WorldMode::mountainVista;
    }
    [[nodiscard]] bool laboratory() const noexcept { return mode_ == WorldMode::laboratory; }
    [[nodiscard]] bool has_garden() const noexcept {
        return mode_ == WorldMode::peaceful || mode_ == WorldMode::mini;
    }
    [[nodiscard]] WorldBounds bounds() const noexcept {
        if (laboratory()) return kLaboratoryBounds;
        return amplified() ? kXtremeBounds
                           : mountain_vista() ? kMountainVistaBounds : kWorldSceneBounds;
    }
    [[nodiscard]] TerrainPresentation terrain_presentation() const noexcept;
    [[nodiscard]] int ground_height(std::int64_t x, std::int64_t z) const;
    [[nodiscard]] DistantSurface navigation_surface(std::int64_t x, std::int64_t z) const;
    [[nodiscard]] DistantSurface exterior_surface(std::int64_t x, std::int64_t z) const;
    [[nodiscard]] bool has_inlet() const noexcept { return mode_ == WorldMode::peaceful; }
    [[nodiscard]] std::optional<LiquidSource> liquid_source() const noexcept;
    [[nodiscard]] SoundCue step_sound(MaterialId material) const noexcept;
    [[nodiscard]] std::span<const SoundSource> shore_sounds() const noexcept;
    [[nodiscard]] LiquidSpace liquid_space(CellCoord cell) const noexcept;
    [[nodiscard]] int pond_depth(std::int64_t x, std::int64_t z) const noexcept;
    [[nodiscard]] MaterialId material(CellCoord cell) const;
    [[nodiscard]] std::optional<CellCoord> plant_owner(CellCoord cell, MaterialId material) const;
    [[nodiscard]] const MaterialRegistry &materials() const noexcept {
        return materials_;
    }
    [[nodiscard]] Vec3 spawn() const noexcept;
    [[nodiscard]] const std::array<std::array<Vec3, 6>, 2> &plant_positions() const noexcept;
    [[nodiscard]] std::span<const SceneObject> objects() const noexcept;
    [[nodiscard]] std::span<const SceneSign> signs() const noexcept;
    [[nodiscard]] std::span<const SceneNpc> npcs() const noexcept;
    [[nodiscard]] std::span<const SceneResident> residents() const noexcept;
    [[nodiscard]] std::span<const SceneResident> pond_life() const noexcept;
    [[nodiscard]] std::span<const CellCoord> saddle_route() const noexcept;
    [[nodiscard]] std::span<const SceneLandmark> landmarks() const noexcept;
    [[nodiscard]] std::span<const SceneItemPlacement> item_placements() const noexcept;
    [[nodiscard]] std::span<const LabStation> laboratory_stations() const noexcept;
    [[nodiscard]] std::optional<LabLeverPlacement> laboratory_lever() const noexcept;
    [[nodiscard]] std::optional<LabPartitionPlacement> laboratory_partition() const noexcept;
    [[nodiscard]] std::optional<LabDemonstrator> laboratory_demonstrator() const noexcept;
    [[nodiscard]] std::optional<SceneTerrainControl> laboratory_terrain_control() const noexcept;
    [[nodiscard]] std::string_view laboratory_room(Vec3 feet) const noexcept;
    [[nodiscard]] std::span<const CellCoord> mountain_return() const noexcept;

  private:
    // The immutable control heights define the entire amplified surface before workers start.
    WorldMode mode_;
    std::vector<std::uint16_t> heights_;
    MaterialRegistry materials_;
};

struct BuiltColumn {
    ColumnCoord column;
    std::vector<Chunk> chunks;
    std::vector<SectionMesh> sections;
    std::vector<ScenePlant> plants;
    double sample_ms{}, mesh_ms{};
    [[nodiscard]] std::size_t storage_bytes() const noexcept;
    [[nodiscard]] MaterialId material_at(CellCoord cell) const noexcept;
};

// Build storage and exposed faces with one cell of absolute-coordinate halo.
// The caller reserves one result slot of byteLimit bytes before dispatch.
[[nodiscard]] BuiltColumn build_column(const WorldDefinition &world, ColumnCoord column,
                                       std::size_t byteLimit = 8 * 1024 * 1024);

class TerrainDeltaSnapshot;
[[nodiscard]] BuiltColumn build_column(const WorldDefinition &world, ColumnCoord column,
                                       std::size_t byteLimit, const TerrainDeltaSnapshot &snapshot);

} // namespace birch
