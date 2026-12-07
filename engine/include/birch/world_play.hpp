#pragma once

#include "birch/column_runtime.hpp"
#include "birch/garden.hpp"
#include "birch/terrain_tool.hpp"
#include "birch/world_camera_motion.hpp"
#include "birch/world_gameplay_rules.hpp"
#include "birch/world_scene.hpp"
#include "birch/weather.hpp"

#include <map>
#include <optional>
#include <string>

namespace birch {

inline constexpr float kWorldFixedStep = 1.0F / kWorldTicksPerSecond;
inline constexpr Vec3 kWorldEyeOffset{0, 1.65F, 0};
inline constexpr GrowthCoefficients kWorldCrop{1, 3, 1200, 8};
inline constexpr std::uint64_t kWorldPlantTag = 1U;
inline constexpr GrowthTick kWorldBreathTicks = kWorldTicksPerSecond * 10;

enum class WaterMovement { dry, wading, swimming };

struct WorldPlant {
    ScenePlant definition;
    EntityHandle handle;
};

inline constexpr std::string_view kWorldWaterHint = "  F to water";

struct WorldAim {
    std::string_view name;
    std::string detail;
    std::optional<std::size_t> gardenHalf;
    std::optional<EntityHandle> entity;
    bool showPrompt = true;
};

struct ItemUseRequest {
    EntityHandle item; // Session-local identity of the original pickup.
};

struct WorldEventSnapshot {
    GrowthTick tick;
    GameplayFact fact;
};

struct WorldLeverSnapshot {
    bool leverOn, lampOn;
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
    std::span<const SceneBox> model{};
    float stride{};
    bool pickup{};
    bool solidBox{};
    bool terrainToolPickup{};
};

// Owns the fixed clock, actors, and motor on the game thread. The renderer may
// sample the current figures, but never advances or stores their simulation.
class WorldPlay {
  public:
    explicit WorldPlay(bool mini = false, ColumnVisuals *visuals = nullptr,
                       ColumnRuntimeConfig config = {});
    explicit WorldPlay(WorldMode mode, ColumnVisuals *visuals = nullptr);
    static ColumnRuntimeConfig default_config(WorldMode mode);
    WorldPlay(WorldMode mode, ColumnVisuals *visuals, ColumnRuntimeConfig config,
              PlayerContent content = {});
    [[nodiscard]] bool entity_dead(EntityHandle entity) const noexcept;
    [[nodiscard]] bool player_dead() const noexcept { return entity_dead(player_); }
    [[nodiscard]] std::span<const GameplayFact> last_tick_facts() const noexcept { return tickFacts_; }
    [[nodiscard]] const std::optional<WorldEventSnapshot> &latest_event() const noexcept { return latestEvent_; }
    [[nodiscard]] std::optional<WorldLeverSnapshot> lever_snapshot() const noexcept;
    [[nodiscard]] float health() const { return entities_.health(player_).value(); }
    [[nodiscard]] float maximum_health() const { return content_.health.maximum; }
    [[nodiscard]] bool breath_submerged() const noexcept { return breathSubmerged_; }
    [[nodiscard]] GrowthTick breath_ticks() const;
    [[nodiscard]] GrowthTick breath_capacity_ticks() const;
    [[nodiscard]] const PlayerItem *held_item_definition() const noexcept;
    [[nodiscard]] std::string_view held_item() const;
    [[nodiscard]] std::optional<ItemUseRequest> held_item_use() const noexcept;
    [[nodiscard]] std::optional<EntityHandle> place_item(std::string_view id, Vec3 position);
    [[nodiscard]] EntityHandle player_handle() const noexcept { return player_; }
    [[nodiscard]] std::optional<EntityHandle> lab_actor_handle() const noexcept { return labActor_; }
    [[nodiscard]] std::vector<EffectStatus> player_effects() const { return entities_.effects(player_, tick_); }
    void pump();
    [[nodiscard]] std::optional<TerrainToolView> equipped_terrain_tool() const noexcept;
    void tick(MotorInput input, std::optional<Vec3> use = {}, std::optional<ItemUseRequest> item = {},
              std::optional<TerrainToolRequest> tool = {});
    void teleport(Vec3 feet);
    void return_to_spawn();
    void enable_sound(std::uint64_t session) {
        sound_.emplace(session);
        terrain_.enable_flow_sounds();
    }
    [[nodiscard]] WorldSoundFacts *sound_facts() { return sound_ ? &*sound_ : nullptr; }
    [[nodiscard]] SoundSnapshot sound_snapshot(Vec3 forward, bool paused) const;
    [[nodiscard]] bool ready() const noexcept;
    [[nodiscard]] Vec3 position() const;
    [[nodiscard]] bool grounded() const;
    [[nodiscard]] Vec3 eye() const {
        return position() + kWorldEyeOffset + Vec3{0, camera_.offset(), 0};
    }
    [[nodiscard]] GrowthTick time() const noexcept;
    [[nodiscard]] WorldCalendar calendar() const noexcept { return world_calendar(time()); }
    [[nodiscard]] WaterMovement water_movement() const noexcept {
        return waterMovement_;
    }
    [[nodiscard]] bool camera_underwater() const noexcept {
        return underwater_;
    }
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
    struct ResidentPose { Vec3 point, facing; float stride; };
    [[nodiscard]] ResidentPose resident_pose(const SceneResident &item) const;
    void refresh_resident_figures();
    void record_sound_contact(Vec3 current, Vec3 travel, bool wasGrounded, bool wasWet,
                              float preVelocity);
    void sync_plant_entities();
    float update_water_movement(Vec3 feet);
    void update_camera_immersion();
    void update_breath(Vec3 feet);
    void use_held_item(ItemUseRequest request);
    void update_laboratory();
    void reset_laboratory_player();
    void toggle_laboratory_partition(EntityHandle actor);
    void install_terrain_control(const SceneTerrainControl &);
    void request_terrain_control(EntityHandle actor);
    void commit_terrain_control();
    void capture_terrain_occupancy(std::vector<Aabb> &occupied) const;
    void request_terrain_tool(TerrainToolRequest request);
    void advance_terrain_tool();
    [[nodiscard]] bool terrain_tool_cell_reachable(CellCoord target, Vec3 witness, float maxDistance) const;
    void reconcile_edited_roots(std::span<const ColumnCoord> affected);
    [[nodiscard]] std::string terrain_control_hint() const;
    void resolve_gameplay_facts();
    [[nodiscard]] MotorMedium actor_medium(EntityHandle actor) const;

    WorldDefinition definition_;
    PhysicsWorld physics_;
    ColumnRuntime terrain_;
    std::unique_ptr<CharacterMotor> motor_;
    std::optional<Vec3> pendingSpawn_;
    EntityRegistry entities_;
    GameplayRules gameplayRules_;
    std::vector<GameplayFact> tickFacts_;
    std::optional<WorldEventSnapshot> latestEvent_;
    GameplayRules::Commands gameplayCommands_;
    std::array<std::array<EntityHandle, 6>, 2> crops_{};
    std::map<ColumnCoord, std::vector<WorldPlant>> wild_;
    std::size_t plantRevision_{};
    EntityHandle player_;
    PlayerContent content_;
    struct ItemPickup { EntityHandle handle; std::size_t definition; };
    std::vector<ItemPickup> pickups_;
    std::optional<ItemPickup> heldItem_;
    [[nodiscard]] bool equip_terrain_tool(const ItemPickup &);
    struct EquippedTerrainTool {
        EntityHandle handle;
        std::size_t definition;
        TerrainToolInstance tool;
        TerrainToolStatus feedback{};
        Vec3 pendingWitness{};
        std::optional<CellCoord> pendingBacking;
        EquippedTerrainTool(EntityHandle h, std::size_t d, ItemAttributes attrs) noexcept
            : handle(h), definition(d), tool(attrs, {birchItemDurability, 1}) {}
    };
    std::optional<EquippedTerrainTool> terrainTool_;
    struct StationTrigger {
        SphereTrigger trigger;
        const EffectDefinition *effect;
        bool reset;
    };
    std::vector<StationTrigger> labStations_;
    std::optional<WorldLeverLink> labLever_;
    struct LabPartition {
        EntityHandle panel;
        std::array<EntityHandle, 2> switches;
        LabPartitionPlacement placement;
        std::unique_ptr<SolidBox> solid;
    };
    std::optional<LabPartition> partition_;
    struct TerrainControlState {
        SceneTerrainControl source;
        EntityHandle handle;
        MaterialId material;
        TerrainEditStatus last{TerrainEditStatus::idle};
        bool raised{}, pending{};
        std::uint64_t ticket{};
    };
    std::optional<TerrainControlState> terrainControl_;
    bool resetLaboratoryOnArrival_{};
    std::optional<EntityHandle> labActor_;
    std::unique_ptr<CharacterMotor> labMotor_;
    GrowthTick labCycleStart_{};
    bool labJumped_{};
    GrowthTick breath_{kWorldBreathTicks}, drowningTicks_{};
    bool breathSubmerged_{};
    std::vector<EntityHandle> npcs_, signs_;
    std::vector<std::optional<EntityHandle>> objects_;
    GardenPlot garden_{kWorldCrop, 6, 0};
    std::array<bool, 2> watered_{};
    std::vector<WorldFigure> figures_;
    std::vector<std::optional<EntityHandle>> residentFigures_;
    GrowthTick tick_{};
    bool plotVisible_{};
    WorldCameraMotion camera_;
    WaterMovement waterMovement_{};
    bool underwater_{};
    std::optional<WorldSoundFacts> sound_;
};

} // namespace birch
