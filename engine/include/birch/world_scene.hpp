#pragma once
#include "birch/sound_events.hpp"
#include "birch/scene_terrain_control.hpp"

#include "birch/chunk_streamer.hpp"
#include "birch/lighting.hpp"
#include "birch/weather.hpp"

#include <functional>
#include <memory>
#include <optional>

namespace birch {

inline constexpr float kWorldVoxelSize = 1.0F / 3.0F;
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
    // Optional route from the work position to the evening destination.
    std::span<const Vec3> eveningRoute{};
    std::string_view greeting{}, eveningGreeting{};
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
    float alertRadius{};
    enum class Activity { always, daylight, nocturnal } activity{};
    float restHeight{};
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

struct LabLightingPlacement {
    LightingVolume volume;
    std::array<Vec3, 2> switches;
    Vec3 viewer;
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

struct SceneBiome {
    std::string_view id, name;
};

inline constexpr std::size_t kMaxAuthoredPlantsPerColumn = 256;

// Render-only geometry for an authored plant. Reserve at most 20 faces per root.
void append_grass_tuft(SectionMesh &, CellCoord, Color, MaterialId, std::uint64_t seed);

struct SceneColumnSample {
    int top{}; // Exclusive non-air bound for a vertical ray.
    std::optional<ScenePlant> plant{}; // Only the entity rooted on this ray, not overhangs.
};

class TerrainDeltaSnapshot;
struct BuiltColumn;

// Immutable source record for one XZ ray. Cartographic views are independent
// of exact occupancy (e.g. navigation looks under an opaque roof).
struct ScenePackRay {
    int top{};
    int ground{};
    DistantSurface navigation{};
    DistantSurface exterior{};
    Color tint{};
};

using SceneTintAt = std::function<Color(CellCoord, MaterialId)>;

// Native authoring boundary. Providers are immutable, safe to call concurrently,
// and keep their referenced names, models and routes alive for the mount lifetime.
// The scene compiler calls sample_column once per (x,z), including its halo.
// Cells start cleared to air; only [0, top) is consumed. The unedited exact and
// bulk samples must agree. Navigation and exterior are separate, lossy views.
class WorldSceneProvider {
  public:
    virtual ~WorldSceneProvider() = default;
    // One optional fast path per column. Use the shared compiler for revisions,
    // halo, collision and mesh budgets; a simple source can use sample_column.
    [[nodiscard]] virtual BuiltColumn compile_column(ColumnCoord column, std::size_t byteLimit,
                                                      const TerrainDeltaSnapshot &edits) const;
    // The authoring path may sample the ray and its art metadata together.
    // Sparse boundary fallback needs only geometry and tint, not map views.
    [[nodiscard]] virtual ScenePackRay pack_ray(std::int64_t x, std::int64_t z,
        std::span<MaterialId> cells, std::vector<ScenePlant> &roots, bool includeViews) const;
    [[nodiscard]] virtual int packed_sample_height() const noexcept {
        return static_cast<int>(bounds().max.y);
    }
    [[nodiscard]] virtual std::size_t packed_root_capacity(ColumnCoord) const noexcept {
        return plant_capacity();
    }
    [[nodiscard]] virtual Color packed_material_tint(MaterialId id, Color) const {
        return materials()[id].color;
    }
    virtual void filter_packed_plants(std::vector<ScenePlant> &,
                                      const TerrainDeltaSnapshot &) const {}
    virtual void decorate_packed_section(SectionMesh &, std::span<const ScenePlant>,
                                         const SceneTintAt &, std::size_t) const {}
    [[nodiscard]] virtual bool has_test_fixtures() const noexcept { return false; }
    [[nodiscard]] virtual bool includes_exterior_shell() const noexcept { return false; }
    [[nodiscard]] virtual bool has_garden() const noexcept { return false; }
    [[nodiscard]] virtual std::optional<LiquidSource> liquid_source() const noexcept { return {}; }
    [[nodiscard]] virtual LiquidSpace liquid_space(CellCoord) const noexcept { return LiquidSpace::blocked; }
    // Visuals only. Called by column workers at static liquid face corners in
    // world metres. XZ is a directional current (unit length at full speed),
    // Y is surface turbulence [0,1]. A still pool needs no authoring.
    [[nodiscard]] virtual bool water_motion() const noexcept { return false; }
    [[nodiscard]] virtual Vec3 liquid_current(Vec3) const noexcept { return {}; }
    [[nodiscard]] virtual int pond_depth(std::int64_t, std::int64_t) const noexcept { return 0; }
    [[nodiscard]] virtual const std::array<std::array<Vec3, 6>, 2> & plant_positions() const noexcept;
    [[nodiscard]] virtual std::span<const SceneResident> pond_life() const noexcept { return {}; }
    [[nodiscard]] virtual std::span<const CellCoord> saddle_route() const noexcept { return {}; }
    [[nodiscard]] virtual std::span<const LabStation> laboratory_stations() const noexcept { return {}; }
    [[nodiscard]] virtual std::optional<LabLeverPlacement> laboratory_lever() const noexcept { return {}; }
    [[nodiscard]] virtual const LabLightingPlacement * laboratory_lighting() const noexcept { return nullptr; }
    [[nodiscard]] virtual std::optional<LabPartitionPlacement> laboratory_partition() const noexcept { return {}; }
    [[nodiscard]] virtual std::optional<LabDemonstrator> laboratory_demonstrator() const noexcept { return {}; }
    [[nodiscard]] virtual std::optional<SceneTerrainControl> laboratory_terrain_control() const noexcept { return {}; }
    [[nodiscard]] virtual std::string_view laboratory_room(Vec3) const noexcept { return {}; }
    [[nodiscard]] virtual std::span<const CellCoord> mountain_return() const noexcept { return {}; }
    [[nodiscard]] virtual std::size_t plant_capacity() const noexcept { return kMaxAuthoredPlantsPerColumn; }
    [[nodiscard]] virtual WorldBounds bounds() const noexcept = 0;
    [[nodiscard]] virtual SceneBiome biome() const noexcept = 0;
    [[nodiscard]] virtual const MaterialRegistry &materials() const noexcept = 0;
    [[nodiscard]] virtual Vec3 spawn() const noexcept = 0;
    [[nodiscard]] virtual SceneColumnSample sample_column(std::int64_t x, std::int64_t z,
                                                          std::span<MaterialId> cells) const = 0;
    [[nodiscard]] virtual MaterialId material(CellCoord cell) const = 0;
    [[nodiscard]] virtual DistantSurface navigation_surface(std::int64_t x,
                                                            std::int64_t z) const = 0;
    [[nodiscard]] virtual DistantSurface exterior_surface(std::int64_t x,
                                                          std::int64_t z) const {
        return navigation_surface(x, z);
    }
    [[nodiscard]] virtual int ground_height(std::int64_t x, std::int64_t z) const {
        return navigation_surface(x, z).height;
    }
    [[nodiscard]] virtual MaterialId deep_material() const noexcept { return 0; }
    [[nodiscard]] virtual TerrainPresentation terrain_presentation() const noexcept;
    [[nodiscard]] virtual bool show_weather_hud() const noexcept { return true; }
    [[nodiscard]] virtual std::optional<float> fixed_solar_hour() const noexcept { return {}; }
    [[nodiscard]] virtual AtmosphereLighting atmosphere_lighting() const noexcept { return {}; }
    [[nodiscard]] virtual std::optional<WeatherProfile> weather_profile() const noexcept {
        return {};
    }
    [[nodiscard]] virtual std::optional<CellCoord> plant_owner(CellCoord, MaterialId) const {
        return {};
    }
    [[nodiscard]] virtual SoundCue step_sound(MaterialId) const noexcept { return SoundCue::none; }
    [[nodiscard]] virtual std::span<const SoundSource> shore_sounds() const noexcept { return {}; }
    [[nodiscard]] virtual std::span<const SceneObject> objects() const noexcept { return {}; }
    [[nodiscard]] virtual std::span<const SceneSign> signs() const noexcept { return {}; }
    [[nodiscard]] virtual std::span<const SceneNpc> npcs() const noexcept { return {}; }
    [[nodiscard]] virtual std::span<const SceneResident> residents() const noexcept { return {}; }
    [[nodiscard]] virtual std::span<const SceneLandmark> landmarks() const noexcept { return {}; }
    [[nodiscard]] virtual std::span<const SceneItemPlacement> item_placements() const noexcept {
        return {};
    }
    // Optional upper bound across the entire scene, including edited columns.
    // A dense patch need not dictate the population of every retained column.
    [[nodiscard]] virtual std::optional<std::size_t> total_plant_capacity() const noexcept { return {}; }
};

// A mount retains its immutable source for the lifetime of every terrain job.
class WorldDefinition {
  public:
    explicit WorldDefinition(std::shared_ptr<const WorldSceneProvider> provider);
    [[nodiscard]] std::shared_ptr<const WorldSceneProvider> shared_provider() const noexcept {
        return provider_;
    }
    [[nodiscard]] const WorldSceneProvider *authored_provider() const noexcept { return provider_.get(); }
    [[nodiscard]] std::optional<SceneBiome> biome() const noexcept { return provider_->biome(); }
    [[nodiscard]] WorldBounds bounds() const noexcept { return provider_->bounds(); }
    [[nodiscard]] const MaterialRegistry &materials() const noexcept { return provider_->materials(); }
    [[nodiscard]] Vec3 spawn() const noexcept { return provider_->spawn(); }
    [[nodiscard]] int ground_height(std::int64_t x, std::int64_t z) const;
    [[nodiscard]] DistantSurface navigation_surface(std::int64_t x, std::int64_t z) const;
    [[nodiscard]] DistantSurface exterior_surface(std::int64_t x, std::int64_t z) const;
    [[nodiscard]] MaterialId material(CellCoord cell) const;
    [[nodiscard]] std::optional<CellCoord> plant_owner(CellCoord cell, MaterialId id) const;

    [[nodiscard]] bool show_weather_hud() const noexcept { return provider_->show_weather_hud(); }
    [[nodiscard]] std::optional<float> fixed_solar_hour() const noexcept { return provider_->fixed_solar_hour(); }
    [[nodiscard]] AtmosphereLighting atmosphere_lighting() const noexcept { return provider_->atmosphere_lighting(); }
    [[nodiscard]] std::optional<WeatherProfile> weather_profile() const noexcept {
        return provider_->weather_profile();
    }
    [[nodiscard]] TerrainPresentation terrain_presentation() const noexcept { return provider_->terrain_presentation(); }
    [[nodiscard]] bool has_test_fixtures() const noexcept { return provider_->has_test_fixtures(); }
    [[nodiscard]] bool includes_exterior_shell() const noexcept { return provider_->includes_exterior_shell(); }
    [[nodiscard]] bool has_garden() const noexcept { return provider_->has_garden(); }
    [[nodiscard]] std::optional<LiquidSource> liquid_source() const noexcept { return provider_->liquid_source(); }
    [[nodiscard]] SoundCue step_sound(MaterialId id) const noexcept { return provider_->step_sound(id); }
    [[nodiscard]] std::span<const SoundSource> shore_sounds() const noexcept { return provider_->shore_sounds(); }
    [[nodiscard]] LiquidSpace liquid_space(CellCoord cell) const noexcept { return provider_->liquid_space(cell); }
    [[nodiscard]] bool water_motion() const noexcept { return provider_->water_motion(); }
    [[nodiscard]] Vec3 liquid_current(Vec3 p) const noexcept { return provider_->liquid_current(p); }
    [[nodiscard]] int pond_depth(std::int64_t x, std::int64_t z) const noexcept { return provider_->pond_depth(x, z); }
    [[nodiscard]] const std::array<std::array<Vec3, 6>, 2> & plant_positions() const noexcept { return provider_->plant_positions(); }
    [[nodiscard]] std::span<const SceneObject> objects() const noexcept { return provider_->objects(); }
    [[nodiscard]] std::span<const SceneSign> signs() const noexcept { return provider_->signs(); }
    [[nodiscard]] std::span<const SceneNpc> npcs() const noexcept { return provider_->npcs(); }
    [[nodiscard]] std::span<const SceneResident> residents() const noexcept { return provider_->residents(); }
    [[nodiscard]] std::span<const SceneResident> pond_life() const noexcept { return provider_->pond_life(); }
    [[nodiscard]] std::span<const CellCoord> saddle_route() const noexcept { return provider_->saddle_route(); }
    [[nodiscard]] std::span<const SceneLandmark> landmarks() const noexcept { return provider_->landmarks(); }
    [[nodiscard]] std::span<const SceneItemPlacement> item_placements() const noexcept { return provider_->item_placements(); }
    [[nodiscard]] std::span<const LabStation> laboratory_stations() const noexcept { return provider_->laboratory_stations(); }
    [[nodiscard]] std::optional<LabLeverPlacement> laboratory_lever() const noexcept { return provider_->laboratory_lever(); }
    [[nodiscard]] const LabLightingPlacement * laboratory_lighting() const noexcept { return provider_->laboratory_lighting(); }
    [[nodiscard]] std::optional<LabPartitionPlacement> laboratory_partition() const noexcept { return provider_->laboratory_partition(); }
    [[nodiscard]] std::optional<LabDemonstrator> laboratory_demonstrator() const noexcept { return provider_->laboratory_demonstrator(); }
    [[nodiscard]] std::optional<SceneTerrainControl> laboratory_terrain_control() const noexcept { return provider_->laboratory_terrain_control(); }
    [[nodiscard]] std::string_view laboratory_room(Vec3 feet) const noexcept { return provider_->laboratory_room(feet); }
    [[nodiscard]] std::span<const CellCoord> mountain_return() const noexcept { return provider_->mountain_return(); }
    [[nodiscard]] std::size_t plant_capacity() const noexcept { return provider_->plant_capacity(); }
    [[nodiscard]] std::optional<std::size_t> total_plant_capacity() const noexcept {
        return provider_->total_plant_capacity();
    }

  private:
    std::shared_ptr<const WorldSceneProvider> provider_;
};

struct ColumnSourceTiming {
    double pin_ms{}, read_ms{}, decode_ms{};
    std::size_t encoded_bytes{}, cache_hits{}, cache_misses{};
};

struct BuiltColumn {
    ColumnCoord column;
    std::vector<Chunk> chunks;
    std::vector<SectionMesh> sections;
    std::vector<ScenePlant> plants;
    // One signed top height per footprint on weather-enabled worlds. A
    // negative value denotes exposed water. Zero denotes open sky to the base.
    std::vector<std::int32_t> rainStops;
    double sample_ms{}, mesh_ms{};
    ColumnSourceTiming source_timing{};
    // Budgeted with the column, replaced and evicted with the matching mesh.
    std::array<Vec3, 8> liquidContacts{};
    std::size_t liquidContactCount{};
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
