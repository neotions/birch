#pragma once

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
enum class WorldMode { peaceful, mini, xtreme, mountainVista };
inline constexpr ColumnCoord kMiniColumn{kWorldSceneCenter / kColumnWidth,
                                         kWorldSceneCenter / kColumnWidth};
inline constexpr int kPondSurface = 32;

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
inline constexpr std::size_t kMaxPlantsPerColumn = 42;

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
    [[nodiscard]] bool has_garden() const noexcept {
        return !amplified() && !mountain_vista();
    }
    [[nodiscard]] WorldBounds bounds() const noexcept {
        return amplified() ? kXtremeBounds
                           : mountain_vista() ? kMountainVistaBounds : kWorldSceneBounds;
    }
    [[nodiscard]] int ground_height(std::int64_t x, std::int64_t z) const;
    [[nodiscard]] DistantSurface distant_surface(std::int64_t x, std::int64_t z) const;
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
    [[nodiscard]] std::span<const CellCoord> saddle_route() const noexcept;
    [[nodiscard]] std::span<const SceneLandmark> landmarks() const noexcept;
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

} // namespace birch
