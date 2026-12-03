#pragma once

#include "birch/column_runtime.hpp"
#include "birch/entities.hpp"
#include "birch/garden.hpp"
#include "birch/world_camera_motion.hpp"
#include "birch/world_scene.hpp"

#include <map>
#include <optional>
#include <string>

namespace birch {

inline constexpr float kWorldFixedStep = 1.0F / 120.0F;
inline constexpr Vec3 kWorldEyeOffset{0, 1.65F, 0};
inline constexpr GrowthCoefficients kWorldCrop{1, 3, 1200, 8};
inline constexpr std::uint64_t kWorldPlantTag = 1U;

struct WorldPlant {
    ScenePlant definition;
    EntityHandle handle;
};

struct WorldAim {
    std::string_view name;
    std::string detail;
    std::optional<std::size_t> gardenHalf;
    std::optional<EntityHandle> entity;
    bool showPrompt = true;
};

struct WorldFigure {
    Aabb bounds;
    Color color;
    std::string_view name;
    std::uint32_t stage{};
    std::optional<std::size_t> gardenHalf;
    std::optional<EntityHandle> entity;
    Vec3 facing{};
    Animal animal = Animal::human;
};

// Owns the fixed clock, actors, and motor on the game thread. The renderer may
// sample the current figures, but never advances or stores their simulation.
class WorldPlay {
  public:
    explicit WorldPlay(bool mini = false, ColumnVisuals *visuals = nullptr,
                       ColumnRuntimeConfig config = {});
    explicit WorldPlay(WorldMode mode, ColumnVisuals *visuals = nullptr);
    static ColumnRuntimeConfig default_config(WorldMode mode);
    WorldPlay(WorldMode mode, ColumnVisuals *visuals, ColumnRuntimeConfig config);
    void pump();
    void tick(MotorInput input, std::optional<Vec3> use = std::nullopt);
    void teleport(Vec3 feet);
    [[nodiscard]] bool ready() const noexcept;
    [[nodiscard]] Vec3 position() const;
    [[nodiscard]] bool grounded() const;
    [[nodiscard]] Vec3 eye() const {
        return position() + kWorldEyeOffset + Vec3{0, camera_.offset(), 0};
    }
    [[nodiscard]] GrowthTick time() const noexcept;
    [[nodiscard]] bool plot_visible() const;
    [[nodiscard]] ColumnCoord plot_column() const;
    [[nodiscard]] const GardenPlot &garden() const noexcept;
    [[nodiscard]] const WorldDefinition &definition() const noexcept;
    [[nodiscard]] const ColumnRuntime &terrain() const noexcept;
    [[nodiscard]] std::span<const EntityHandle> npc_handles() const noexcept;
    [[nodiscard]] std::span<const WorldFigure> figures() const noexcept;
    [[nodiscard]] const EntityRegistry &entities() const noexcept { return entities_; }
    [[nodiscard]] std::span<const WorldPlant> wild_plants(ColumnCoord column) const;
    [[nodiscard]] const WorldPlant *plant_at_root(CellCoord root) const;
    [[nodiscard]] std::optional<WorldAim> hover(Vec3 eye, Vec3 direction) const;

  private:
    void refresh_garden();
    void refresh_figures();
    void sync_plant_entities();

    WorldDefinition definition_;
    PhysicsWorld physics_;
    ColumnRuntime terrain_;
    std::unique_ptr<CharacterMotor> motor_;
    std::optional<Vec3> pendingSpawn_;
    EntityRegistry entities_;
    std::array<std::array<EntityHandle, 6>, 2> crops_{};
    std::map<ColumnCoord, std::vector<WorldPlant>> wild_;
    std::size_t plantLoads_{}, plantRetires_{};
    EntityHandle player_;
    std::vector<EntityHandle> npcs_, signs_;
    std::vector<std::optional<EntityHandle>> objects_;
    GardenPlot garden_{kWorldCrop, 6, 0};
    std::array<bool, 2> watered_{};
    std::vector<WorldFigure> figures_;
    GrowthTick tick_{};
    bool plotVisible_{};
    WorldCameraMotion camera_;
};

} // namespace birch
