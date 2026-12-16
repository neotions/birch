#pragma once

#include "birch/behavior.hpp"

#include "birch/column_runtime.hpp"
#include "birch/garden.hpp"
#include "birch/laboratory_hits.hpp"
#include "birch/terrain_tool.hpp"
#include "birch/world_camera_motion.hpp"
#include "birch/world_gameplay_rules.hpp"
#include "birch/world_scene.hpp"
#include "birch/world_items.hpp"
#include "birch/weather.hpp"

#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>

namespace birch {

inline constexpr float kWorldFixedStep = 1.0F / kWorldTicksPerSecond;
inline constexpr Vec3 kWorldEyeOffset{0, 1.65F, 0};
inline constexpr float kWorldInteractionReach = 6.0F;
inline constexpr GrowthCoefficients kWorldCrop{1, 3, 1200, 8};
inline constexpr std::uint64_t kWorldPlantTag = 1U;
inline constexpr GrowthTick kWorldBreathTicks = kWorldTicksPerSecond * 10;

struct ItemCastSnapshot {
    EntityHandle item;
    GrowthTick started{}, completes{};
    std::string_view label{}; // Borrowed until the equipped item changes.
    bool awaiting_release{}; // completes is the earliest valid release tick for this action.
    WorldItemAction action = WorldItemAction::primary;
    EquipmentSlot slot = EquipmentSlot::main_hand;
};

struct GameProjectile {
    EntityHandle actor;
    Vec3 position, velocity, acceleration{};
    float lifetime{};
    Color color{1.F, 1.F, 1.F, 1.F};
    std::optional<PointLight> light; // Position is ignored; the projectile owns it.
    std::uint32_t visualTag{}; // Opaque game-authored presentation identifier.
};
struct GameProjectileView {
    EntityHandle entity;
    Vec3 position;
    Color color;
    Vec3 velocity{};
    std::uint32_t visualTag{};
    std::optional<PointLight> light{}; // Already located at this snapshot position.
    Vec3 acceleration{}; // Constant: position(t) = position + velocity*t + acceleration*t*t/2.
    EntityHandle actor{}; // The launching actor.
};
using ProjectileTargets = std::function<std::span<const HitBox>()>;
using ProjectileImpact = std::function<void(const PointHit &, EntityRegistry &)>;

enum class WaterMovement { dry, wading, swimming };

// A game actor's complete movement state: its motor plus the water-movement
// hysteresis that selects the motor medium on the next fixed step.
struct ActorMotion {
    MotorState motor;
    WaterMovement water{WaterMovement::dry};
};

struct WorldPlant {
    ScenePlant definition;
    EntityHandle handle;
};

inline constexpr std::string_view kWorldWaterHint = "  F to water";

enum class PickupAvailability { none, ready, hands_full };

struct WorldAim {
    std::string_view name;
    std::string detail;
    std::optional<std::size_t> gardenHalf;
    std::optional<EntityHandle> entity;
    bool showPrompt = true;
    PickupAvailability pickup = PickupAvailability::none;
    bool interactable{}; // The selected target has a registered interaction.
};

// A mount-owned target for ordinary F / controller interaction. It does not
// become a collider; an authored terrain or physics prop can provide support.
struct WorldInteractionProp {
    std::string_view name;  // Author-owned, valid for the mount lifetime.
    Aabb bounds;
    Color color;
    std::function<std::string()> hint; // Read-only presentation.
};

enum class WorldInteractionFallback { none, equipped_secondary };

enum class ItemInputPhase { activate, press, release };

struct ItemUseRequest {
    EntityHandle item; // Session-local item instance.
    std::optional<Vec3> aim{};
    WorldItemAction action = WorldItemAction::primary;
    ItemInputPhase phase = ItemInputPhase::activate;
    EquipmentSlot slot = EquipmentSlot::main_hand;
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

enum class PlayerTransferResult {
    success, not_ready, incompatible, unsupported_state, capacity
};

struct OwnedWorldItem {
    EntityHandle handle;
    std::string_view id; // Borrowed from this world's immutable item catalog.
    std::uint8_t quantity{1};
};

struct ItemStackChange {
    std::string_view id;
    int delta{};
};

enum class WorldItemPickupStatus : std::uint8_t {
    committed,
    world_not_ready,
    actor_invalid,
    actor_dead,
    target_missing,
    already_owned,
    out_of_range,
    unloaded_target,
};

struct WorldItemPickupView {
    EntityHandle handle;
    std::string_view id;
    Vec3 position;
};

// Owns the fixed clock, actors, and motor on the game thread. The renderer may
// sample the current figures, but never advances or stores their simulation.
class WorldPlay {
  public:
    // Limit optional streaming to the retained plant capacity of this mount.
    static StreamRadii fit_stream_radii(const WorldDefinition &, WorldBounds, StreamRadii,
                                         std::size_t additionalPlantObservers);
    // Reserve plant handles for independent retained areas at startup. Overlapping
    // actor views may share the primary area, as in a single-camera world.
    explicit WorldPlay(WorldDefinition definition, ColumnVisuals *visuals = nullptr,
                       ColumnRuntimeConfig config = {}, PlayerContent content = {},
                       std::optional<WorldBounds> window = {}, std::optional<SlideConfig> slide = {},
                       std::size_t additionalPlantObservers = 0);
    // Demo/game rules submit an authored effect to the normal fixed-tick registry.
    bool apply_player_effect(std::string_view effectId);
    // Mutation by game rules on the owner thread. Accepted mutations queue a
    // fact for the next frozen dispatch batch; reads see the committed state.
    [[nodiscard]] std::optional<ObjectiveHandle> create_objective(std::string_view title,
        ObjectiveState state = ObjectiveState::active, const std::optional<ObjectiveMarker> &marker = {});
    bool set_objective_state(ObjectiveHandle, ObjectiveState);
    bool set_objective_marker(ObjectiveHandle, const std::optional<ObjectiveMarker> &);
    bool remove_objective(ObjectiveHandle);
    [[nodiscard]] const ObjectiveStore &objectives() const noexcept { return objectives_; }
    void on_objective_changed(GameplayRules::Handler<ObjectiveChanged> handler) {
        gameplayRules_.onObjectiveChanged(std::move(handler));
    }
    void on_solid_moved(GameplayRules::Handler<SolidMoved> handler) {
        gameplayRules_.onSolidMoved(std::move(handler));
    }
    void on_world_item_picked_up(GameplayRules::Handler<WorldItemPickedUp> handler) {
        gameplayRules_.onWorldItemPickedUp(std::move(handler));
    }
    void on_hit_confirmed(GameplayRules::Handler<EntityHitConfirmed> handler) {
        gameplayRules_.onHitConfirmed(std::move(handler));
    }
    // Optional stock hit-confirm audio playback policy (enabled by default for
    // Demo/Cavern compatibility). Games that own their own hit feedback audio can
    // disable automatic playback while still observing on_hit_confirmed facts.
    void set_hit_confirm_audio_enabled(bool enabled) noexcept { autoHitConfirmSound_ = enabled; }
    [[nodiscard]] bool hit_confirm_audio_enabled() const noexcept { return autoHitConfirmSound_; }

    // Optional stock breath-exhaustion consequence policy. Birch owns wetness,
    // breath sampling, reserve, and surface recovery; games may override or disable
    // the default drowning cadence or supply a custom exhaustion handler.
    struct BreathExhaustionPolicy {
        GrowthTick intervalTicks{kWorldTicksPerSecond}; // 0 disables stock drowning damage.
        float healthDelta{-10.F};
    };
    using BreathExhaustedHandler =
        std::function<void(EntityHandle player, GrowthTick exhaustedTicks, EntityRegistry &entities)>;
    void set_breath_exhaustion_policy(BreathExhaustionPolicy policy) noexcept {
        breathExhaustionPolicy_ = policy;
    }
    [[nodiscard]] BreathExhaustionPolicy breath_exhaustion_policy() const noexcept {
        return breathExhaustionPolicy_;
    }
    void on_breath_exhausted(BreathExhaustedHandler handler) {
        breathExhaustedHandler_ = std::move(handler);
    }
    // A game installs definitions and grants on this world. The player input
    // requests an instant ability on tick(); the resulting fact runs through
    // the ordinary frozen gameplay batch. Cooldowns and grants are not saved here.
    bool attach_ability_resource(EntityHandle actor, AbilityResourceId id, AbilityResource initial) {
        return entities_.attachAbilityResource(actor, id, initial);
    }
    [[nodiscard]] std::optional<AbilityResource>
    ability_resource(EntityHandle actor, AbilityResourceId id) const noexcept {
        const auto *pool = entities_.findAbilityResource(actor, id);
        return pool ? std::optional{*pool} : std::nullopt;
    }
    // Spend exactly or leave the pool untouched. A confirmed lethal hit may
    // still submit its cost for a retained entity before death cleanup.
    bool spend_ability_resource(EntityHandle actor, AbilityResourceId id, std::uint32_t points) {
        if (!points || !entities_.alive(actor))
            return false;
        auto *pool = entities_.findAbilityResource(actor, id);
        if (!pool || pool->current < points)
            return false;
        pool->current -= points;
        return true;
    }
    bool restore_ability_resource(EntityHandle actor, AbilityResourceId id, std::uint32_t points) {
        return !entity_dead(actor) && entities_.restoreAbilityResource(actor, id, points);
    }
    bool register_ability(AbilityDefinition definition) { return entities_.registerAbility(definition); }
    bool grant_ability(EntityHandle actor, AbilityId id) {
        return !entity_dead(actor) && entities_.grantAbility(actor, id);
    }
    bool revoke_ability(EntityHandle actor, AbilityId id) { return entities_.revokeAbility(actor, id); }
    [[nodiscard]] std::optional<AbilityStatus>
    ability_status(EntityHandle actor, AbilityId id) const noexcept {
        return entity_dead(actor) ? std::nullopt : entities_.abilityStatus(actor, id, tick_);
    }
    void on_ability_committed(GameplayRules::Handler<AbilityCommitted> handler) {
        gameplayRules_.onAbilityCommitted(std::move(handler));
    }
    void on_hit_absorbed(GameplayRules::Handler<HitAbsorbed> handler) {
        gameplayRules_.onHitAbsorbed(std::move(handler));
    }
    // Use for resolved game attacks, not arbitrary attribute changes.
    [[nodiscard]] bool apply_entity_hit(EntityHandle actor, EntityHandle target, Attribute attribute,
                                        float delta, HitProcs procs = {});
    [[nodiscard]] bool grant_player_experience(float amount);
    [[nodiscard]] bool attach_actor_experience(EntityHandle actor, AttributeRange range) {
        return gameActors_.contains(actor) && entities_.attachAttribute(actor, Attribute::experience, range);
    }
    [[nodiscard]] bool use_ability(AbilityRequest request);
    [[nodiscard]] bool has_ability_definition(AbilityId id) const noexcept {
        return entities_.abilityDefinitions_.contains(id);
    }
    void on_item_used(GameplayRules::Handler<ItemUsed> handler) {
        gameplayRules_.onItemUsed(std::move(handler));
    }
    // An identity for game-authored entities with no engine-owned behavior, collider, or visual.
    [[nodiscard]] std::optional<EntityHandle> spawn_passive_entity(Vec3 position);
    // A permanent carrier can travel empty before it receives its first rider.
    [[nodiscard]] std::optional<EntityHandle> spawn_mount(Vec3 position);
    // Gameplay chooses which actors are mortal and their initial health. Health
    // changes use the normal deferred threshold events and cannot revive an actor.
    [[nodiscard]] std::optional<EntityHandle> spawn_mortal_entity(Vec3 position, AttributeRange health);
    // Advances one game-owned actor on this world's terrain at the world fixed rate.
    // Returns no pose if the actor or its collision footprint is unavailable.
    [[nodiscard]] std::optional<Vec3> step_actor_motor(EntityHandle actor, MotorInput input);
    // Sample and collision-checked restore of a game actor's movement. A
    // client view uses them to replay its own unacknowledged input on top of
    // an authoritative sample; the authority never takes them from a client.
    [[nodiscard]] std::optional<ActorMotion> actor_motion(EntityHandle actor) const;
    [[nodiscard]] bool restore_actor_motion(EntityHandle actor, const ActorMotion &motion);
    // Retires a game-spawned actor without reporting a kill. Core actors, items,
    // projectiles and registered mounts keep their own lifetime contracts.
    [[nodiscard]] bool despawn_game_actor(EntityHandle actor);
    [[nodiscard]] bool change_entity_health(EntityHandle actor, float delta);
    // A short planar step for a game-authored actor without a physics motor.
    // Requires a level voxel surface, ready terrain and clearance over the
    // whole sweep. Not a character motor: no stairs, gravity or impulses.
    bool try_grounded_actor_step(EntityHandle actor, Vec3 planarDelta, float radius, float height);
    bool attach_behavior(EntityHandle actor, std::optional<EntityHandle> observed, std::uint32_t interval,
                         BehaviorRuntime::Policy policy, Vec3 initialFacing) {
        return behaviors_.attach(actor, observed, interval, std::move(policy), initialFacing);
    }
    bool configure_aggro(EntityHandle actor, AggroProfile profile, BehaviorRuntime::TargetFilter filter = {}) {
        return behaviors_.configure_aggro(actor, profile, std::move(filter));
    }
    bool set_behavior_observed(EntityHandle actor, std::optional<EntityHandle> observed) {
        return behaviors_.set_observed(actor, observed);
    }
    [[nodiscard]] std::optional<AggroProfile> aggro_profile(EntityHandle actor) const noexcept {
        return behaviors_.aggro_profile(actor);
    }
    [[nodiscard]] std::optional<EntityHandle> aggro_target(EntityHandle actor) const noexcept {
        const auto target = behaviors_.aggro_target(actor);
        return target && !entity_dead(actor) && !entity_dead(*target) ? target : std::nullopt;
    }
    [[nodiscard]] std::optional<Vec3> behavior_facing(EntityHandle actor) const noexcept {
        return behaviors_.facing(actor);
    }
    [[nodiscard]] std::optional<EntityHandle> add_interaction_prop(WorldInteractionProp,
        std::function<void(EntityHandle actor)>);
    // Resolve the game prop or item from this actor's live eye and ordinary
    // interaction reach. A true result means an interaction fact was queued.
    [[nodiscard]] bool interact(EntityHandle actor, Vec3 direction);
    // Start an ordinary atomic edit. Immediate status has no terminal callback.
    // If accepted asynchronously, report once after collision/terrain adoption
    // (or on a rejected commit) before the next fixed motor step.
    [[nodiscard]] TerrainEditStatus submit_terrain_edit(std::span<const VoxelEdit>,
        std::function<void(TerrainEditStatus)> terminal);
    [[nodiscard]] bool entity_alive(EntityHandle entity) const noexcept { return entities_.alive(entity); }
    [[nodiscard]] std::optional<float> entity_health(EntityHandle entity) const noexcept {
        return entities_.health(entity);
    }
    [[nodiscard]] bool entity_dead(EntityHandle entity) const noexcept;
    [[nodiscard]] bool player_dead() const noexcept { return entity_dead(player_); }
    [[nodiscard]] std::optional<GrowthTick> last_player_hit_tick() const noexcept { return lastPlayerHitTick_; }
    [[nodiscard]] HitProc last_player_hit_proc() const noexcept { return lastPlayerHitProc_; }
    [[nodiscard]] std::span<const GameplayFact> last_tick_facts() const noexcept { return tickFacts_; }
    [[nodiscard]] const std::optional<WorldEventSnapshot> &latest_event() const noexcept { return latestEvent_; }
    [[nodiscard]] std::optional<WorldLeverSnapshot> lever_snapshot() const noexcept;
    [[nodiscard]] std::optional<WorldLeverLink> lever_link() const noexcept { return labLever_; }
    [[nodiscard]] std::optional<LabHitSnapshot> lab_hit_snapshot() const noexcept;
    [[nodiscard]] std::optional<ItemUseRequest> lab_combat_use(LabCombatItem, Vec3 aim) const noexcept;
    [[nodiscard]] std::optional<LabDummySnapshot> lab_dummy(std::size_t index) const;
    [[nodiscard]] bool lab_blue_cell(CellCoord cell) const;
    [[nodiscard]] bool has_lab_combat() const noexcept { return labCombat_.has_value(); }
    [[nodiscard]] std::optional<LightingVolume> lighting_volume() const;
    // Register immutable game definitions, then spawn/inspect live item entities.
    bool register_world_item(WorldItemDefinition);
    [[nodiscard]] std::optional<EntityHandle> spawn_world_item(std::string_view id, Vec3);
    bool destroy_world_item(EntityHandle);
    // Grants are silent; no world pickup or interaction occurred.
    [[nodiscard]] std::optional<EntityHandle> grant_world_item(std::string_view id);
    [[nodiscard]] std::optional<EntityHandle> grant_world_item(EntityHandle actor, std::string_view id);
    [[nodiscard]] std::string_view world_item_id(EntityHandle) const noexcept;
    [[nodiscard]] std::vector<OwnedWorldItem> owned_world_items() const;
    [[nodiscard]] std::vector<OwnedWorldItem> owned_world_items(EntityHandle actor) const;
    [[nodiscard]] unsigned world_item_stack(EntityHandle actor, std::string_view id) const noexcept;
    // Apply up to eight changes to distinct inventory stack definitions on
    // the simulation owner. Failed requests leave quantities unchanged.
    [[nodiscard]] bool change_world_item_stacks(EntityHandle actor, std::span<const ItemStackChange>);
    // At the caller's direction, move units between two live actors in this world.
    [[nodiscard]] bool transfer_world_item_stack(EntityHandle from, EntityHandle to,
                                                 std::string_view id, unsigned quantity);
    [[nodiscard]] std::vector<WorldItemPickupView> world_item_pickups() const;
    [[nodiscard]] std::optional<EntityHandle> world_item_owner(EntityHandle item) const noexcept;
    // Authoritative actor-scoped pickup rule shared by single-player (player_)
    // and multi-actor sessions. Validates world readiness, actor life, target
    // existence, availability, column residency, and eye-to-bounds reach before
    // committing ownership and WorldItemPickedUp once.
    [[nodiscard]] WorldItemPickupStatus take_world_item(EntityHandle actor, EntityHandle item,
                                                        float maxReach = kWorldInteractionReach);
    // Move portable state between two ready local sessions. Target has its own
    // player handle and matching authored catalogs, and must not own items yet.
    // No facts are emitted. The host resumes only the destination on success
    // and keeps the source session suspended until the inverse handoff.
    [[nodiscard]] PlayerTransferResult transfer_player_to(WorldPlay &destination);
    // The destination actor is an empty, compatible shell prepared by the game.
    // On success the source game actor retires and the target owns its portable state.
    [[nodiscard]] PlayerTransferResult transfer_actor_to(EntityHandle actor, WorldPlay &destination,
                                                         EntityHandle destinationActor);
    [[nodiscard]] bool owns_world_item(EntityHandle) const noexcept;
    [[nodiscard]] bool owns_world_item(EntityHandle actor, EntityHandle item) const noexcept;
    [[nodiscard]] std::optional<ItemUseRequest> world_item_request(std::string_view id) const noexcept;
    [[nodiscard]] std::optional<ItemUseRequest> world_item_request(EntityHandle actor,
                                                                  std::string_view id) const noexcept;
    [[nodiscard]] bool world_item_releases_primary(EntityHandle) const noexcept;
    void cancel_item_release() noexcept; // Lost capture, paused, or changed input context.
    void cancel_item_release(EntityHandle actor) noexcept;
    void cancel_item_cast(EntityHandle actor) noexcept;
    // Submit only on the fixed tick owner. The item must be equipped by this
    // actor. A successful request can start a cast, release one, or commit now.
    [[nodiscard]] bool use_world_item(EntityHandle actor, ItemUseRequest);
    [[nodiscard]] bool world_item_repeats_primary(EntityHandle) const noexcept;
    // Borrowed view: inspect on the owner thread; do not retain across mutation.
    [[nodiscard]] const ItemInstanceAttributes *world_item_attributes(EntityHandle) const noexcept;
    [[nodiscard]] std::optional<std::uint64_t> override_world_item(EntityHandle, ItemAttributeId,
        ItemAttributeValue, GrowthTick duration, int priority = 0);
    // For the local world player. A slot accepts only an owned, live item
    // whose definition permits it. An instance cannot occupy two slots.
    // This is placement, not transfer; clearing a slot retains the item.
    bool set_equipped_world_item(EquipmentSlot, std::optional<EntityHandle>);
    [[nodiscard]] std::optional<EntityHandle> equipped_world_item(EquipmentSlot) const noexcept;
    bool set_equipped_world_item(EntityHandle actor, EquipmentSlot, std::optional<EntityHandle>);
    [[nodiscard]] std::optional<EntityHandle> equipped_world_item(EntityHandle actor,
                                                                 EquipmentSlot) const noexcept;
    bool set_equipped_world_item(std::optional<EntityHandle> item) {
        return set_equipped_world_item(EquipmentSlot::main_hand, item);
    }
    [[nodiscard]] std::optional<EntityHandle> equipped_world_item() const noexcept {
        return equipped_world_item(EquipmentSlot::main_hand);
    }
    [[nodiscard]] std::optional<SpotLight> world_spotlight(Vec3 eye, Vec3 forward,
        std::optional<LightAttachmentPose> presentation = {}) const noexcept;
    [[nodiscard]] std::optional<ItemCastSnapshot> item_cast() const noexcept;
    [[nodiscard]] std::optional<ItemCastSnapshot> item_cast(EntityHandle actor) const noexcept;
    // Runs in fixed-step world time. Game callbacks supply eligible hit regions
    // and effects; projectiles and their lights expire together in the engine.
    [[nodiscard]] std::optional<EntityHandle> launch_projectile(GameProjectile spec,
        ProjectileTargets targets = {}, ProjectileImpact impact = {});
    // Retire a live shot at a simulation boundary without dispatching an impact.
    bool cancel_projectile(EntityHandle projectile);
    [[nodiscard]] std::vector<GameProjectileView> game_projectiles() const;
    [[nodiscard]] std::optional<PointLight> projectile_light(Vec3 observer) const noexcept;
    [[nodiscard]] LightEmitters &light_emitters() noexcept { return lightEmitters_; }
    [[nodiscard]] float health() const { return entities_.health(player_).value(); }
    [[nodiscard]] float maximum_health() const {
        return entities_.attributeRange(player_, Attribute::health).value().maximum;
    }
    // Changes live player health capacity, retaining missing health. A resize
    // never revives the player, and an unchanged maximum is a successful no-op.
    [[nodiscard]] bool set_player_maximum_health(float maximum);
    [[nodiscard]] bool set_actor_maximum_health(EntityHandle actor, float maximum);
    // Actor breathing is opt-in and ticks on the world clock, independent of motor input replay.
    bool enable_actor_breath(EntityHandle actor);
    [[nodiscard]] bool breath_submerged() const noexcept { return playerAir_.submerged; }
    [[nodiscard]] bool breath_submerged(EntityHandle actor) const;
    [[nodiscard]] GrowthTick breath_ticks(EntityHandle actor) const;
    [[nodiscard]] GrowthTick breath_ticks() const;
    [[nodiscard]] GrowthTick breath_capacity_ticks() const;
    [[nodiscard]] const PlayerItem *held_item_definition() const noexcept;
    [[nodiscard]] std::string_view effect_display_name(std::string_view id) const noexcept;
    [[nodiscard]] std::string_view held_item() const;
    [[nodiscard]] std::optional<ItemUseRequest> held_item_use() const noexcept;
    [[nodiscard]] std::optional<EntityHandle> place_item(std::string_view id, Vec3 position);
    [[nodiscard]] EntityHandle player_handle() const noexcept { return player_; }
    [[nodiscard]] std::optional<EntityHandle> lab_actor_handle() const noexcept { return labActor_; }
    [[nodiscard]] std::vector<EffectStatus> player_effects() const { return entities_.effects(player_, tick_); }
    void pump();
    // Stream immutable scenery for a replicated camera without advancing gameplay.
    void pump_view(Vec3 observer, unsigned liquidSteps = 0);
    void stream_actor_positions(std::span<const Vec3> feet);
    [[nodiscard]] std::optional<TerrainToolView> equipped_terrain_tool() const noexcept;
    void tick(MotorInput input, std::optional<Vec3> use = {}, std::optional<ItemUseRequest> item = {},
              std::optional<TerrainToolRequest> tool = {},
              WorldInteractionFallback fallback = WorldInteractionFallback::none,
              std::optional<AbilityRequest> ability = {});
    void teleport(Vec3 feet);
    // Move a live body to an already streamed, unoccupied destination, preserving vitals.
    bool relocate_actor(EntityHandle actor, Vec3 feet);
    bool set_liquid_gates(std::span<const CellCoord> closed) { return terrain_.set_liquid_gates(closed); }
    void return_to_spawn();
    // An authored opt-in for a defeated local player. Keep inventory,
    // progression and the resident world; restore vitals only after loading.
    [[nodiscard]] bool request_player_respawn(Vec3 feet);
    // A game-owned actor can respawn at an authored position once its streamed
    // collision footprint is ready. A blocked position leaves the actor dead.
    [[nodiscard]] bool respawn_actor(EntityHandle actor, Vec3 feet);

    // A session-local seat on a separate game-owned entity. The game owns
    // steering, carrier shape, and seat placement.
    [[nodiscard]] bool try_mount(EntityHandle carrier, Vec3 riderFeet);
    [[nodiscard]] bool try_mount(EntityHandle rider, EntityHandle carrier, Vec3 riderFeet);
    // Preserve the current world-space offset for translation-only carriers.
    [[nodiscard]] bool try_step_mount(EntityHandle carrier, Vec3 carrierPosition);
    [[nodiscard]] bool try_step_mount(EntityHandle rider, EntityHandle carrier, Vec3 carrierPosition);
    // Advance both poses once per fixed tick, at most 0.50 m each. Callers
    // validate carrier clearance; Birch checks the rider's streamed capsule
    // path and commits both entity positions only if that path is clear.
    [[nodiscard]] bool try_step_mount_pose(EntityHandle carrier, Vec3 carrierPosition,
                                           Vec3 riderFeet);
    [[nodiscard]] bool try_dismount(EntityHandle carrier, Vec3 exitFeet);
    [[nodiscard]] bool try_dismount(EntityHandle rider, EntityHandle carrier, Vec3 exitFeet);
    // Loaded solid geometry only. A miss cannot distinguish air from a
    // missing collider; the controller owns carrier/probe streaming checks.
    [[nodiscard]] std::optional<PhysicsRayHit> swept_mount_sphere(Vec3 from, Vec3 to,
                                                                 float radius) const;
    [[nodiscard]] std::optional<PhysicsRayHit> mount_ground_ray(Vec3 start, Vec3 delta) const;
    [[nodiscard]] Vec3 mount_camera_sweep(Vec3 pivot, Vec3 desired, float radius = .22F) const;
    // Reset an empty, non-mortal carrier previously ridden in this session.
    [[nodiscard]] bool try_reset_unoccupied_mount(EntityHandle carrier, Vec3 carrierPosition);
    [[nodiscard]] std::optional<EntityHandle> mounted_on() const noexcept;
    [[nodiscard]] std::optional<EntityHandle> mounted_on(EntityHandle rider) const noexcept;
    void enable_sound(std::uint64_t session) {
        sound_.emplace(session);
        terrain_.enable_flow_sounds();
    }
    [[nodiscard]] WorldSoundFacts *sound_facts() { return sound_ ? &*sound_ : nullptr; }
    // Classifies the resident solid support under a grounded motor sample.
    [[nodiscard]] SoundCue ground_step_sound(Vec3 feet) const;
    [[nodiscard]] SoundSnapshot sound_snapshot(Vec3 forward, bool paused) const;
    [[nodiscard]] bool ready() const noexcept;
    [[nodiscard]] Vec3 position() const;
    [[nodiscard]] bool grounded() const;
    [[nodiscard]] float walking_stride() const noexcept {
        return waterMovement_ == WaterMovement::dry && !sliding() ? camera_.walking_stride() : 0.F;
    }
    [[nodiscard]] bool sliding() const noexcept { return motor_ && ready() && motor_->sliding(); }
    [[nodiscard]] Vec3 eye() const {
        return position() + kWorldEyeOffset + Vec3{0, camera_.offset() - slideEyeDrop_, 0};
    }
    [[nodiscard]] std::optional<Vec3> actor_eye(EntityHandle actor) const noexcept;
    [[nodiscard]] GrowthTick time() const noexcept;
    [[nodiscard]] std::optional<WeatherSample> weather() const noexcept {
        if (const auto profile = definition().weather_profile()) return sample_weather(*profile, time());
        return {};
    }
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

    // The owner supplies the same solar time as the visible sky. An empty
    // observer span uses the local player, suitable for a single-player world.
    // A remote view can drive resident poses with its authority's clock.
    void set_scene_clock(float hour, std::span<const Vec3> observers={},
                         std::optional<GrowthTick> residentTick = {}) noexcept {
        if (hour>=0 && hour<=24) sceneHour_=hour;
        residentTick_ = residentTick;
        observerCount_=std::min(observers.size(),observers_.size());
        std::copy_n(observers.begin(),observerCount_,observers_.begin());
    }

  private:
    void refresh_garden();
    void refresh_figures();

    [[nodiscard]] bool valid_mount_position(Vec3 position) const noexcept;
    [[nodiscard]] bool move_mounted_rider(EntityHandle rider, Vec3 feet);
    [[nodiscard]] bool try_step_mount_pose(EntityHandle rider, EntityHandle carrier, Vec3 carrierPosition,
                                           Vec3 riderFeet);
    [[nodiscard]] bool queue_game_interaction(EntityHandle actor, EntityHandle target);
    [[nodiscard]] CharacterMotor *actor_motor(EntityHandle actor);
    void clear_mount(EntityHandle rider) noexcept;
    void clear_mount() noexcept;
    struct ResidentPose { Vec3 point, facing; float stride; };
    [[nodiscard]] ResidentPose resident_pose(const SceneResident &item) const;
    void refresh_resident_figures();
    void record_sound_contact(Vec3 current, Vec3 travel, bool wasGrounded, bool wasWet,
                              float preVelocity);
    void sync_plant_entities();
    float update_water_movement(Vec3 feet);
    void update_camera_immersion();
    struct AirReserve {
        GrowthTick remaining{kWorldBreathTicks}, exhausted{};
        bool submerged{};
    };
    void update_breath(EntityHandle actor, Vec3 feet, AirReserve &air);
    void use_held_item(ItemUseRequest request);
    void update_laboratory();
    void reset_laboratory_player();
    void restore_player_vitals();
    void restore_actor_vitals(EntityHandle actor);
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
    std::optional<Vec3> viewObserver_;
    bool viewReady_{};
    std::optional<SlideConfig> slideConfig_;
    std::optional<Vec3> pendingSpawn_;
    EntityRegistry entities_;
    std::set<EntityHandle> gameActors_;
    std::map<EntityHandle, std::unique_ptr<CharacterMotor>> actorMotors_;
    std::map<EntityHandle, WaterMovement> actorWaterMovement_;
    BehaviorRuntime behaviors_{entities_};
    ObjectiveStore objectives_;
    LightEmitters lightEmitters_{entities_};
    GameplayRules gameplayRules_;
    std::vector<GameplayFact> tickFacts_;
    std::optional<GrowthTick> lastPlayerHitTick_;
    HitProc lastPlayerHitProc_{};
    std::optional<WorldEventSnapshot> latestEvent_;
    GameplayRules::Commands gameplayCommands_;
    std::array<std::array<EntityHandle, 6>, 2> crops_{};
    std::map<ColumnCoord, std::vector<WorldPlant>> wild_;
    std::size_t plantRevision_{};
    EntityHandle player_;
    struct MountedState {
        EntityHandle carrier;
        Vec3 feetOffset;
        std::optional<GrowthTick> lastStep;
    };
    std::optional<MountedState> mounted_;
    std::map<EntityHandle, MountedState> actorMounts_;
    [[nodiscard]] const MountedState *mount(EntityHandle rider) const noexcept;
    [[nodiscard]] MountedState *mount(EntityHandle rider) noexcept;
    [[nodiscard]] bool carrier_occupied(EntityHandle carrier) const noexcept;
    std::set<EntityHandle> knownMounts_;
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
        EquippedTerrainTool(EntityHandle h, std::size_t d, ItemInstanceAttributes attrs) noexcept
            : handle(h), definition(d), tool(std::move(attrs), {birchItemDurability, 1}) {}
    };
    std::optional<EquippedTerrainTool> terrainTool_;
    struct StationTrigger {
        SphereTrigger trigger;
        const EffectDefinition *effect;
        bool reset;
    };
    std::vector<StationTrigger> labStations_;
    std::optional<WorldLeverLink> labLever_;
    std::optional<std::array<WorldLeverLink, 2>> lightingSwitches_;
    struct LiveWorldItem {
        explicit LiveWorldItem(const WorldItemDefinition &authored)
            : definition(authored), values(authored.schema) {}
        const WorldItemDefinition &definition;
        ItemInstanceAttributes values;
        ItemDrainAccumulator drain{kWorldTicksPerSecond};
        std::optional<EntityHandle> owner;
        std::uint8_t quantity{1};
    };
    std::map<std::string, WorldItemDefinition, std::less<>> worldItemDefinitions_;
    [[nodiscard]] std::optional<EntityHandle> create_world_item(const WorldItemDefinition &, Vec3);
    struct PendingItemCast {
        ItemCastSnapshot timing;
        ItemUseRequest request;
    };
    static constexpr auto equipmentSlotCount = static_cast<std::size_t>(EquipmentSlot::count);
    using WorldEquipment = std::array<std::optional<EntityHandle>, equipmentSlotCount>;
    struct ItemControl {
        WorldEquipment equipment{};
        std::optional<PendingItemCast> cast;
    };
    ItemControl playerItemControl_;
    std::map<EntityHandle, ItemControl> actorItemControls_;
    [[nodiscard]] ItemControl *item_control(EntityHandle) noexcept;
    [[nodiscard]] const ItemControl *item_control(EntityHandle) const noexcept;
    bool commit_world_item(EntityHandle actor, ItemUseRequest);
    void clear_actor_world_items(EntityHandle actor);
    void advance_item_cast();
    void advance_item_cast(EntityHandle, ItemControl &);
    struct LiveProjectile {
        EntityHandle handle;
        GameProjectile spec;
        ProjectileTargets targets;
        ProjectileImpact impact;
    };
    static constexpr std::size_t projectileCapacity = 64;
    std::map<EntityHandle, LiveProjectile> projectiles_;
    void step_game_projectiles();
    std::map<EntityHandle, LiveWorldItem> worldItems_;
    bool playerTransferredOut_{}; // Retained player shell cannot advance while another instance owns the player.
    std::set<EntityHandle> worldItemOverrides_;
    [[nodiscard]] bool world_item_pickup(EntityHandle) const noexcept;
    bool take_world_item(EntityHandle);
    bool use_world_item(ItemUseRequest request) { return use_world_item(player_, request); }
    void expire_world_item_overrides();
    void advance_equipped_world_items();
    void advance_equipped_world_items(EntityHandle, ItemControl &);
    [[nodiscard]] SpotEmitter projected_item_light(const LiveWorldItem &) const noexcept;
    void sync_world_item_light(EntityHandle, const LiveWorldItem &);
    void append_world_item_figures();
    void install_laboratory_lighting();
    [[nodiscard]] std::string lighting_switch_detail(EntityHandle) const;
    void append_lighting_fixtures();
    bool is_lighting_switch(EntityHandle) const;
    struct LabPartition {
        EntityHandle panel;
        std::array<EntityHandle, 2> switches;
        LabPartitionPlacement placement;
        std::unique_ptr<SolidBox> solid;
    };
    std::optional<LabPartition> partition_;
    struct LabTravel {
        EntityHandle entity;
        Vec3 position;
        float remaining;
        std::uint64_t action;
    };
    struct LabHitLane {
        std::array<EntityHandle, 2> buttons, plates;
        std::array<GrowthTick, 2> litUntil{};
        std::optional<LabTravel> active;
        std::optional<LabHitSnapshot> last;
        std::uint64_t sequence{};
        GrowthTick feedbackUntil{};
    };
    std::optional<LabHitLane> labHits_;
    void install_lab_hits();
    bool start_lab_hit(EntityHandle button);
    PointHit cast_lab_hit(Vec3 start, Vec3 end, HitTime time, EntityHandle marker, float intervalFraction = 1.F) const;
    void finish_lab_hit(PointHit, std::uint64_t action, bool traveling);
    void step_lab_hits();
    void append_lab_hit_figures();
    struct LabProjectile {
        EntityHandle entity;
        LabCombatItem item;
        Vec3 position, velocity;
        float timeLeft;
        std::uint64_t action;
    };
    struct LabCombatRoom {
        std::array<EntityHandle, 3> items, dummies, buttons;
        std::optional<LabProjectile> active;
        std::vector<RayHit> blueCells;
    };
    std::optional<LabCombatRoom> labCombat_;
    void install_lab_combat();
    void reset_lab_combat();
    bool reset_lab_dummy(EntityHandle button);
    bool is_lab_reset(EntityHandle entity) const;
    std::string lab_combat_detail(EntityHandle entity) const;
    bool use_lab_combat(ItemUseRequest request);
    void step_lab_combat();
    PointHit cast_lab_combat(Vec3 start, Vec3 end, HitTime, EntityHandle marker = {}) const;
    void finish_lab_combat(PointHit, LabCombatItem, std::uint64_t action);
    void append_lab_combat_figures();
    struct TerrainControlState {
        SceneTerrainControl source;
        EntityHandle handle;
        MaterialId material;
        TerrainEditStatus last{TerrainEditStatus::idle};
        bool raised{}, pending{};
        std::uint64_t ticket{};
    };
    std::optional<TerrainControlState> terrainControl_;
    std::map<EntityHandle, WorldInteractionProp> interactionProps_;
    struct SubmittedTerrainEdit {
        std::uint64_t ticket;
        std::function<void(TerrainEditStatus)> terminal;
    };
    std::optional<SubmittedTerrainEdit> submittedTerrainEdit_;
    void advance_submitted_terrain_edit();
    enum class ArrivalRecovery : std::uint8_t { none, laboratory, player };
    ArrivalRecovery arrivalRecovery_{};
    std::optional<EntityHandle> labActor_;
    std::unique_ptr<CharacterMotor> labMotor_;
    GrowthTick labCycleStart_{};
    bool labJumped_{};
    AirReserve playerAir_;
    std::map<EntityHandle, AirReserve> actorAir_;
    bool autoHitConfirmSound_{true};
    BreathExhaustionPolicy breathExhaustionPolicy_{};
    BreathExhaustedHandler breathExhaustedHandler_{};
    std::vector<EntityHandle> npcs_, signs_;
    std::vector<std::optional<EntityHandle>> objects_;
    GardenPlot garden_{kWorldCrop, 6, 0};
    std::array<bool, 2> watered_{};
    std::vector<WorldFigure> figures_;
    float sceneHour_=12;
    std::optional<GrowthTick> residentTick_;
    std::array<Vec3,16> observers_{};
    std::size_t observerCount_{};
    std::vector<std::optional<EntityHandle>> residentFigures_;
    std::map<ColumnCoord, std::vector<std::size_t>> residentsByHome_;
    std::vector<std::size_t> activeResidents_, nextResidents_;
    GrowthTick tick_{};
    bool plotVisible_{};
    WorldCameraMotion camera_;
    float slideEyeDrop_{};
    WaterMovement waterMovement_{};
    bool underwater_{};
    std::optional<WorldSoundFacts> sound_;
};

} // namespace birch
