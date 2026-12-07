#include "birch/world_play.hpp"
#include "birch/content.hpp"

namespace birch {
namespace {
struct CropAppearance {
    std::string_view name;
    Color color;
    float height, width;
};
constexpr std::array crops{
    CropAppearance{"Garden plant", {.38F, .68F, .24F, 1}, 1, 1},
    CropAppearance{"Chives", {.33F, .58F, .26F, 1}, 1.5F, .55F},
    CropAppearance{"Radish", {.72F, .27F, .34F, 1}, .70F, 1.2F},
    CropAppearance{"Flax", {.39F, .54F, .81F, 1}, 1.4F, .72F},
    CropAppearance{"Marigold", {.92F, .64F, .18F, 1}, 1.1F, 1.2F},
    CropAppearance{"Sorrel", {.29F, .50F, .20F, 1}, .88F, 1.5F},
};
struct AnimalAppearance {
    float radius, height;
    Color coat;
};
constexpr std::array animals{
    AnimalAppearance{.24F, 1.63F, {}},
    AnimalAppearance{.15F, .36F, {.58F, .49F, .38F, 1}},
    AnimalAppearance{.28F, .53F, {.76F, .36F, .16F, 1}},
    AnimalAppearance{.42F, 1.18F, {.57F, .39F, .22F, 1}},
    AnimalAppearance{.29F, .38F, {.34F, .34F, .32F, 1}},
    AnimalAppearance{.25F, .61F, {.82F, .81F, .72F, 1}},
    AnimalAppearance{.13F, .30F, {.66F, .29F, .17F, 1}},
    AnimalAppearance{.25F, .42F, {.60F, .44F, .29F, 1}},
    AnimalAppearance{.20F, .39F, {.20F, .23F, .29F, 1}},
};
constexpr float reach = 6.0F;
constexpr std::uint64_t labParticipant = 1U << 1U;
constexpr AttributeRange multiplierAttribute{1.F, 1.F, 1.F};
constexpr Color fixtureCase{.21F, .26F, .30F, 1.F};
constexpr Color fixtureTrim{.48F, .50F, .50F, 1.F};
constexpr Color handleColor{.96F, .43F, .18F, 1.F};

constexpr auto lever_model(bool on) {
    const float direction = on ? 1.F : -1.F;
    return std::array{
        SceneBox{{0, .30F, .015F}, {.45F, .60F, .09F}, fixtureCase},
        SceneBox{{0, .30F, .078F}, {.23F, .22F, .13F}, fixtureTrim},
        SceneBox{{0, .30F + direction * .06F, .17F}, {.10F, .25F, .10F}, fixtureCase},
        SceneBox{{0, .30F + direction * .17F, .22F}, {.21F, .13F, .16F}, handleColor},
    };
}

constexpr auto lamp_model(bool on) {
    const Color core = on ? Color{1.F, .90F, .47F, 1.F} : Color{.27F, .25F, .20F, 1.F};
    const Color rim = on ? Color{.97F, .62F, .16F, 1.F} : Color{.41F, .34F, .24F, 1.F};
    return std::array{
        SceneBox{{0, .30F, .015F}, {.56F, .60F, .09F}, fixtureCase},
        SceneBox{{0, .30F, .085F}, {.45F, .44F, .12F}, rim},
        SceneBox{{0, .30F, .16F}, {.35F, .34F, .06F}, core},
    };
}
constexpr auto leverOff = lever_model(false), leverOn = lever_model(true);
constexpr auto lampOff = lamp_model(false), lampOn = lamp_model(true);

MotorConfig world_motor_config() {
    MotorConfig config;
    // Steps clear one terrain voxel, while two-voxel ledges still need a jump.
    config.step_height = .42F;
    config.flat_foot = true;
    return config;
}
constexpr float contactTolerance = .004F;

CellCoord cell_at(Vec3 position) {
    return {static_cast<std::int64_t>(std::floor(position.x / kWorldVoxelSize)),
            static_cast<std::int64_t>(std::floor(position.y / kWorldVoxelSize)),
            static_cast<std::int64_t>(std::floor(position.z / kWorldVoxelSize))};
}

Vec3 plant_feet(CellCoord root) {
    return {(static_cast<float>(root.x) + .5F) * kWorldVoxelSize,
            static_cast<float>(root.y) * kWorldVoxelSize,
            (static_cast<float>(root.z) + .5F) * kWorldVoxelSize};
}

Aabb at_feet(Vec3 feet, float radius, float height) {
    return {feet - Vec3{radius, 0, radius}, feet + Vec3{radius, height, radius}};
}

bool contains_hit(const Aabb &box, Vec3 point) {
    constexpr Vec3 offset{contactTolerance, contactTolerance, contactTolerance};
    return Aabb{box.min - offset, box.max + offset}.contains(point);
}

std::optional<float> intersect(Aabb box, Vec3 start, Vec3 direction, float far) {
    float near = 0;
    const float origins[] = {start.x, start.y, start.z};
    const float directions[] = {direction.x, direction.y, direction.z};
    const float minima[] = {box.min.x, box.min.y, box.min.z};
    const float maxima[] = {box.max.x, box.max.y, box.max.z};
    for (std::size_t axis = 0; axis < 3; ++axis) {
        if (std::abs(directions[axis]) < 1.0e-6F) {
            if (origins[axis] < minima[axis] || origins[axis] > maxima[axis])
                return std::nullopt;
            continue;
        }
        const float a = (minima[axis] - origins[axis]) / directions[axis];
        const float b = (maxima[axis] - origins[axis]) / directions[axis];
        near = std::max(near, std::min(a, b));
        far = std::min(far, std::max(a, b));
        if (near > far)
            return std::nullopt;
    }
    return near;
}
} // namespace

ColumnRuntimeConfig WorldPlay::default_config(WorldMode mode) {
    ColumnRuntimeConfig config;
    if (mode == WorldMode::laboratory) {
        // The roof, floor and walls put several full surfaces in the same column.
        // The worker must hold both the indexed mesh and its packed draw vertices.
        config.column_bytes = 24U * 1024U * 1024U;
        config.resident_bytes = 192U * 1024U * 1024U;
        config.gpu_bytes = 160U * 1024U * 1024U;
    }
    if (mode == WorldMode::xtreme || mode == WorldMode::mountainVista) {
        // A taller column can expose more faces in the same footprint.
        // Keep the same workers, residency radii and per-frame upload/collider caps.
        config.column_bytes = 24U * 1024U * 1024U;
        config.resident_bytes = 384U * 1024U * 1024U;
        config.gpu_bytes = 256U * 1024U * 1024U;
    }
    return config;
}

WorldPlay::WorldPlay(bool mini, ColumnVisuals *visuals, ColumnRuntimeConfig config)
    : WorldPlay(mini ? WorldMode::mini : WorldMode::peaceful, visuals, config) {}

WorldPlay::WorldPlay(WorldMode mode, ColumnVisuals *visuals)
    : WorldPlay(mode, visuals, default_config(mode)) {}

WorldPlay::WorldPlay(WorldMode mode, ColumnVisuals *visuals, ColumnRuntimeConfig config,
                     PlayerContent content)
    : definition_(mode),
      terrain_(definition_, mode == WorldMode::mini ? scene_bounds(true) : definition_.bounds(),
               physics_, visuals, config),
      pendingSpawn_(definition_.spawn()),
      // The terrain policy already validated the radius. Bound slots by the same
      // retention window rather than the total number of plants in the world.
      entities_((definition_.amplified() || definition_.laboratory())
                    ? 64U
                    : 64U +
                          static_cast<std::size_t>((2 * config.radii.retain + 1) *
                                                   (2 * config.radii.retain + 1)) *
                              kMaxPlantsPerColumn +
                          (definition_.has_garden()
                               ? (2 * kGrassColumnRadius + 1) * (2 * kGrassColumnRadius + 1) *
                                     kMaxGrassTuftsPerColumn
                               : 0U) +
                          definition_.residents().size()),
      content_(std::move(content)), residentFigures_(definition_.residents().size()) {
    figures_.reserve(definition_.npcs().size() + residentFigures_.size() + 12);
    register_world_death_rule(gameplayRules_);
    const auto playerTags = kWorldMortalTag | (definition_.laboratory() ? labParticipant : 0U);
    player_ = entities_.spawn({*pendingSpawn_, playerTags});
    if (!entities_.attachHealth(player_, content_.health))
        throw std::invalid_argument("Invalid player health attributes");
    entities_.attachAttribute(player_, Attribute::move, multiplierAttribute);
    entities_.attachAttribute(player_, Attribute::jump, multiplierAttribute);
    constexpr auto baseBreath = static_cast<float>(kWorldBreathTicks);
    entities_.attachAttribute(player_, Attribute::breath, {baseBreath, baseBreath, baseBreath});
    if (const auto actor = definition_.laboratory_demonstrator()) {
        labActor_ = entities_.spawn({actor->start, labParticipant | kWorldMortalTag});
        entities_.attachHealth(*labActor_, {});
        entities_.attachAttribute(*labActor_, Attribute::move, multiplierAttribute);
        entities_.attachAttribute(*labActor_, Attribute::jump, multiplierAttribute);
        for (const auto &station : definition_.laboratory_stations()) {
            const auto effect = std::ranges::find(content_.effects, station.effect, &EffectDefinition::id);
            if (!station.effect.empty() && effect == content_.effects.end()) {
                if (!content_.effects.empty())
                    throw std::invalid_argument("Missing Laboratory buff: " + std::string(station.effect));
                continue;
            }
            labStations_.push_back({SphereTrigger(station.position, .62F, labParticipant, .13F),
                                    effect == content_.effects.end() ? nullptr : &*effect, station.effect.empty()});
        }
    }
    for (const auto &placement : definition_.item_placements())
        (void)place_item(placement.itemId, placement.position);
    if (const auto placement = definition_.laboratory_lever()) {
        labLever_ = WorldLeverLink{entities_.spawn({placement->lever}), entities_.spawn({placement->lamp})};
        register_world_lever_rule(gameplayRules_, *labLever_);
    }
    if (const auto placement = definition_.laboratory_partition()) {
        const auto panel = entities_.spawn({(placement->closed.min + placement->closed.max) * .5F});
        const std::array switches{entities_.spawn({placement->switches[0]}),
                                  entities_.spawn({placement->switches[1]})};
        partition_.emplace(LabPartition{panel, switches, *placement,
                                       std::make_unique<SolidBox>(physics_, placement->closed)});
        gameplayRules_.onInteraction([this, switches](const EntityRegistry &, const EntityInteracted &fact,
                                                       GameplayRules::Commands &commands) {
            if (std::ranges::find(switches, fact.target) != switches.end())
                commands.emplace_back([this, actor = fact.actor](EntityRegistry &) {
                    toggle_laboratory_partition(actor);
                });
        });
    }
    if (const auto station = definition_.laboratory_terrain_control())
        install_terrain_control(*station);
    for (const auto &sign : definition_.signs())
        signs_.push_back(entities_.spawn({(sign.object.bounds.min + sign.object.bounds.max) * .5F, 0}));
    for (const auto &object : definition_.objects())
        objects_.push_back(object.plantRoot
            ? std::optional<EntityHandle>{}
            : entities_.spawn({(object.bounds.min + object.bounds.max) * .5F, 0}));
    for (const auto &npc : definition_.npcs())
        npcs_.push_back(entities_.spawn({npc.position, 0}));
    if (definition_.has_garden())
        for (std::size_t half = 0; half < crops_.size(); ++half)
            for (std::size_t i = 0; i < crops_[half].size(); ++i)
                crops_[half][i] =
                    entities_.spawn({definition_.plant_positions()[half][i], kWorldPlantTag});
    terrain_.update_observer(cell_at(*pendingSpawn_));
}

void WorldPlay::pump() {
    terrain_.pump();
    sync_plant_entities();
    if (pendingSpawn_ && terrain_.ready_around(cell_at(*pendingSpawn_))) {
        const auto config = world_motor_config();
        if (!terrain_.allows_motion(*pendingSpawn_, *pendingSpawn_, config.radius + .02F))
            throw std::runtime_error("World destination has no collision-ready footprint");
        if (!motor_)
            motor_ = std::make_unique<CharacterMotor>(physics_, config, *pendingSpawn_);
        else if (!motor_->teleport(*pendingSpawn_))
            throw std::runtime_error("World destination is blocked");
        pendingSpawn_.reset();
        update_water_movement(position());
        update_camera_immersion();
    }
    if (plotVisible_ != plot_visible())
        refresh_garden();
    refresh_figures();
}

bool WorldPlay::ready() const noexcept {
    return motor_ && !pendingSpawn_;
}

Vec3 WorldPlay::position() const {
    return pendingSpawn_ ? *pendingSpawn_ : motor_->position();
}

bool WorldPlay::grounded() const {
    return ready() && motor_->grounded();
}

void WorldPlay::teleport(Vec3 feet) {
    if (sound_)
        sound_->reset_contact();
    terrain_.update_observer(cell_at(feet));
    pendingSpawn_ = feet;
    entities_.setPosition(player_, feet);
    camera_ = {};
    waterMovement_ = WaterMovement::dry;
    underwater_ = false;
}

void WorldPlay::return_to_spawn() {
    if (player_dead()) {
        if (!definition_.laboratory())
            return;
        resetLaboratoryOnArrival_ = true;
    }
    teleport(definition_.spawn());
}

bool WorldPlay::entity_dead(EntityHandle entity) const noexcept {
    const auto *state = entities_.get(entity);
    return state && (state->tags & kWorldDeadTag);
}

float WorldPlay::update_water_movement(Vec3 feet) {
    // Sample just above the sole so resting contact doesn't query the bed.
    const float depth = terrain_.liquid_depth(feet + Vec3{0, .02F, 0});
    const bool swimming = waterMovement_ == WaterMovement::swimming;
    const bool wet = waterMovement_ != WaterMovement::dry;
    waterMovement_ = depth >= (swimming ? .68F : .92F) ? WaterMovement::swimming
                     : depth >= (wet ? .06F : .13F)    ? WaterMovement::wading
                                                       : WaterMovement::dry;
    return depth;
}

void WorldPlay::update_camera_immersion() {
    // Camera bob and small waves of vertical player motion must cross
    // separate entry and exit heights to change the displayed medium.
    underwater_ = terrain_.liquid_depth(eye() + Vec3{0, underwater_ ? -.05F : .07F, 0}) > 0.F;
}

GrowthTick WorldPlay::breath_capacity_ticks() const {
    return static_cast<GrowthTick>(std::lround(entities_.attribute(player_, Attribute::breath, tick_)
                                                  .value_or(static_cast<float>(kWorldBreathTicks))));
}

GrowthTick WorldPlay::breath_ticks() const {
    return std::min(breath_, breath_capacity_ticks());
}

MotorMedium WorldPlay::actor_medium(EntityHandle actor) const {
    MotorMedium medium;
    medium.walk_scale = .80F;
    medium.move_multiplier = entities_.attribute(actor, Attribute::move, tick_).value_or(1.F);
    medium.jump_height_multiplier = entities_.attribute(actor, Attribute::jump, tick_).value_or(1.F);
    return medium;
}

void WorldPlay::update_laboratory() {
    if (!labActor_)
        return;
    const auto pilot = *definition_.laboratory_demonstrator();
    const auto before = labMotor_ ? labMotor_->position() : pilot.start;
    const bool nearby = lengthSquared(position() - pilot.start) < 29.F * 29.F;
    if (!entity_dead(*labActor_) && nearby && terrain_.ready_around(cell_at(before))) {
        if (!labMotor_) {
            labMotor_ = std::make_unique<CharacterMotor>(physics_, world_motor_config(), pilot.start);
            labCycleStart_ = tick_;
        }
        const auto elapsed = tick_ - labCycleStart_;
        if ((elapsed >= 7 * kWorldTicksPerSecond || before.z >= pilot.finishZ) &&
            terrain_.ready_around(cell_at(pilot.start)) && labMotor_->teleport(pilot.start)) {
            labCycleStart_ = tick_;
            labJumped_ = false;
        }
        const bool moving = tick_ - labCycleStart_ >= kWorldTicksPerSecond;
        const bool takeoff = moving && before.z >= pilot.takeoffZ && !labJumped_ && labMotor_->grounded();
        labJumped_ |= takeoff;
        labMotor_->fixed_step({{0, 0, moving ? 1.F : 0.F}, takeoff}, kWorldFixedStep,
                              terrain_.movement_guard(), actor_medium(*labActor_));
        entities_.setPosition(*labActor_, labMotor_->position());
    }
    for (auto &station : labStations_)
        for (const auto actor : station.trigger.update(entities_, 4).entered) {
            if (station.effect && !entity_dead(actor))
                entities_.applyEffect(actor, *station.effect, tick_);
            else if (station.reset && actor == player_)
                reset_laboratory_player();
        }
}

void WorldPlay::toggle_laboratory_partition(EntityHandle actor) {
    if (!partition_ || !entities_.alive(actor) || entity_dead(actor))
        return;
    const auto before = partition_->solid->bounds();
    const auto &placement = partition_->placement;
    const auto next = before.min == placement.closed.min ? placement.raisedMinimum : placement.closed.min;
    const auto config = world_motor_config();
    const auto occupied = [&](Vec3 feet) {
        // The motor's horizontal contact padding keeps touching actors outside
        // this volume. Include the vertical padding under an open partition.
        return at_feet(feet, config.radius, config.standing_height + .02F);
    };
    std::array protectedAreas{occupied(position()), occupied(position())};
    if (labMotor_)
        protectedAreas[1] = occupied(labMotor_->position());
    if (!partition_->solid->translate_to(next, protectedAreas))
        return;
    const auto after = partition_->solid->bounds();
    entities_.setPosition(partition_->panel, (after.min + after.max) * .5F);
    refresh_figures();
    entities_.recordSolidMoved(partition_->panel, actor, before, after);
}

void WorldPlay::reset_laboratory_player() {
    entities_.clearEffects(player_);
    entities_.changeHealth(player_, content_.health.maximum);
    entities_.setTags(player_, entities_.get(player_)->tags & ~kWorldDeadTag);
    breath_ = kWorldBreathTicks;
    drowningTicks_ = 0;
    breathSubmerged_ = false;
}

void WorldPlay::resolve_gameplay_facts() {
    entities_.advanceEffects(tick_);
    entities_.drainFacts(tickFacts_);
    if (!tickFacts_.empty())
        latestEvent_ = WorldEventSnapshot{tick_, tickFacts_.back()};
    gameplayRules_.dispatch(entities_, tickFacts_, gameplayCommands_);
    for (const auto &command : gameplayCommands_)
        command(entities_);
    gameplayCommands_.clear();
}

std::optional<WorldLeverSnapshot> WorldPlay::lever_snapshot() const noexcept {
    if (!labLever_)
        return std::nullopt;
    const auto *lever = entities_.get(labLever_->lever);
    const auto *lamp = entities_.get(labLever_->lamp);
    if (!lever || !lamp)
        return std::nullopt;
    return WorldLeverSnapshot{world_device_on(*lever), world_device_on(*lamp)};
}

void WorldPlay::update_breath(Vec3 feet) {
    // Fixed anatomical point sampled after Jolt moves. The visual camera may bob independently.
    constexpr float breathingHeight = 1.60F;
    breathSubmerged_ =
        terrain_.liquid_depth(feet + Vec3{0, breathingHeight + (breathSubmerged_ ? -.02F : .02F), 0}) > 0.F;
    // Increasing capacity never fills reserve underwater. Surfacing restores it,
    // and expiration can only clamp the existing reserve down.
    const auto capacity = breath_capacity_ticks();
    breath_ = std::min(breath_, capacity);
    if (!breathSubmerged_) {
        breath_ = capacity;
        drowningTicks_ = 0;
    } else if (breath_ > 0) {
        --breath_;
    } else if (++drowningTicks_ == kWorldTicksPerSecond) {
        entities_.changeHealth(player_, -10.F);
        drowningTicks_ = 0;
    }
}

std::optional<EntityHandle> WorldPlay::place_item(std::string_view id, Vec3 position) {
    const auto definition = std::ranges::find(content_.items, id, &PlayerItem::id);
    if (definition == content_.items.end() || !finite(position) || std::abs(position.x) > 100000.F ||
        std::abs(position.y) > 100000.F || std::abs(position.z) > 100000.F)
        return {};
    const auto handle = entities_.spawn({position});
    try {
        pickups_.push_back({handle, static_cast<std::size_t>(definition - content_.items.begin())});
    } catch (...) {
        entities_.destroy(handle);
        throw;
    }
    return handle;
}

const PlayerItem *WorldPlay::held_item_definition() const noexcept {
    return heldItem_ ? &content_.items[heldItem_->definition] : nullptr;
}

std::string_view WorldPlay::held_item() const {
    const auto *item = held_item_definition();
    return item ? std::string_view{item->name} : std::string_view{};
}

std::optional<ItemUseRequest> WorldPlay::held_item_use() const noexcept {
    if (!heldItem_ || player_dead())
        return {};
    return ItemUseRequest{heldItem_->handle};
}

void WorldPlay::use_held_item(ItemUseRequest request) {
    const auto current = held_item_use();
    if (!current || current->item != request.item)
        return;
    const auto &item = *held_item_definition();
    if (!apply_world_item(entities_, player_, item, tick_))
        return;
    heldItem_.reset();
    entities_.recordItemUsed(player_, request.item, item.id);
}

void WorldPlay::tick(MotorInput input, std::optional<Vec3> use, std::optional<ItemUseRequest> item,
                     std::optional<TerrainToolRequest> tool) {
    if (!ready())
        return;
    if (std::exchange(resetLaboratoryOnArrival_, false))
        reset_laboratory_player();
    const bool dead = player_dead();
    if (dead) {
        input = {};
        use.reset();
    }
    if (item && !dead)
        use_held_item(*item);
    if (use) {
        const auto target = hover(eye(), *use);
        if (target && target->entity) {
            const auto handle = *target->entity;
            if ((labLever_ && handle == labLever_->lever) ||
                (partition_ && std::ranges::find(partition_->switches, handle) != partition_->switches.end()) ||
                (terrainControl_ && handle == terrainControl_->handle))
                entities_.recordInteraction(player_, handle);
        }
        if (target && target->entity) {
            const auto pickup = std::ranges::find(pickups_, *target->entity, &ItemPickup::handle);
            if (pickup != pickups_.end()) {
                const auto handle = pickup->handle;
                bool acquired = false;
                if (content_.items[pickup->definition].terrainTool) {
                    acquired = equip_terrain_tool(*pickup);
                } else if (!heldItem_ && entities_.destroy(handle)) {
                    heldItem_ = *pickup;
                    acquired = true;
                }
                if (acquired) {
                    pickups_.erase(pickup);
                    std::erase_if(figures_, [&](const auto &figure) { return figure.entity == handle; });
                }
            }
        }
        if (target && target->gardenHalf && !watered_[*target->gardenHalf]) {
            const auto half = *target->gardenHalf;
            garden_.setWatered(half, true, tick_);
            watered_[half] = true;
            refresh_garden();
        }
    }
    commit_terrain_control();
    advance_terrain_tool();
    if (tool && !dead) request_terrain_tool(*tool);
    if ((tick_ + 1) % 12 == 0)
        terrain_.advance_liquid();
    const auto previous = position();
    const bool wasGrounded = grounded();
    const bool wasWet = waterMovement_ != WaterMovement::dry;
    const float preVelocity = sound_ ? motor_->velocity().y : 0.F;
    const float depth = update_water_movement(previous);
    auto medium = actor_medium(player_);
    if (waterMovement_ == WaterMovement::swimming) {
        medium.speed_scale = .56F;
        const bool explicitStroke = std::abs(input.swim_axis) > .01F;
        const float axis = std::clamp(explicitStroke ? input.swim_axis : input.swim_look, -1.F, 1.F);
        // At rest the eye settles above the surface. Releasing dive input
        // returns the player to that level at a bounded rate.
        const float restDepth = 1.02F - .20F * std::max(0.F, axis);
        medium.vertical_target =
            axis < 0.F ? axis * 1.3F : std::clamp((depth - restDepth) * 4.F, -1.3F, 1.8F);
    } else if (waterMovement_ == WaterMovement::wading) {
        medium.speed_scale = .66F;
    }
    motor_->fixed_step(input, kWorldFixedStep, terrain_.movement_guard(), medium);
    const auto current = position();
    const auto travel = current - previous;
    if (!entities_.setPosition(player_, current))
        throw std::logic_error("World player lost its simulation handle");
    if (terrainTool_)
        entities_.setPosition(terrainTool_->handle, current);
    camera_.advance(travel, wasGrounded, grounded(), input, motor_->velocity().y, kWorldFixedStep);
    update_water_movement(current);
    update_camera_immersion();
    update_laboratory();
    if (!dead)
        update_breath(current);
    terrain_.update_observer(cell_at(current));
    ++tick_;
    resolve_gameplay_facts();
    if (sound_ && !dead)
        record_sound_contact(current, travel, wasGrounded, wasWet, preVelocity);
    if (plotVisible_ && tick_ % 12 == 0)
        refresh_garden();
}

GrowthTick WorldPlay::time() const noexcept {
    return tick_;
}

ColumnCoord WorldPlay::plot_column() const {
    return columnOf(cell_at(definition_.plant_positions()[0][0]));
}

bool WorldPlay::plot_visible() const {
    return definition_.has_garden() && terrain_.resident(plot_column());
}

const GardenPlot &WorldPlay::garden() const noexcept {
    return garden_;
}

const WorldDefinition &WorldPlay::definition() const noexcept {
    return definition_;
}

const ColumnRuntime &WorldPlay::terrain() const noexcept {
    return terrain_;
}

std::span<const EntityHandle> WorldPlay::npc_handles() const noexcept {
    return npcs_;
}

std::span<const WorldFigure> WorldPlay::figures() const noexcept {
    return figures_;
}

std::span<const WorldPlant> WorldPlay::wild_plants(ColumnCoord column) const {
    if (terrain_.column_plants(column).empty())
        return {};
    const auto found = wild_.find(column);
    return found == wild_.end() ? std::span<const WorldPlant>{} :
                                 std::span<const WorldPlant>{found->second};
}

const WorldPlant *WorldPlay::plant_at_root(CellCoord root) const {
    const auto plants = wild_plants(columnOf(root));
    for (const auto &plant : plants)
        if (plant.definition.root == root)
            return &plant;
    return nullptr;
}

void WorldPlay::sync_plant_entities() {
    if (definition_.amplified())
        return;
    const auto revision = terrain_.plant_revision();
    if (revision == plantRevision_)
        return;

    // Retire first so pool capacity is bounded, including on teleports. Handles
    // are transient; the absolute root identifies the same plant on return.
    for (auto it = wild_.begin(); it != wild_.end();) {
        if (!terrain_.column_plants(it->first).empty()) {
            ++it;
            continue;
        }
        for (const auto &plant : it->second)
            entities_.destroy(plant.handle);
        it = wild_.erase(it);
    }
    for (const auto column : terrain_.resident_columns()) {
        if (wild_.contains(column))
            continue;
        const auto definitions = terrain_.column_plants(column);
        if (definitions.empty())
            continue;
        auto &live = wild_[column];
        live.reserve(definitions.size());
        for (const auto &plant : definitions)
            live.push_back({plant, entities_.spawn({plant_feet(plant.root), kWorldPlantTag})});
    }
    plantRevision_ = revision;
}

void WorldPlay::refresh_garden() {
    plotVisible_ = plot_visible();
    if (plotVisible_)
        garden_.advanceTo(tick_);
}

WorldPlay::ResidentPose WorldPlay::resident_pose(const SceneResident &item) const {
    auto point = plant_feet(item.home);
    Vec3 facing{0, 0, 1};
    float stride = 0.F;
    if (item.travelTicks > 0) {
        // These short paths stay in the home column. Clock-driven progress
        // lets an evicted actor resume its route with a fresh resident handle.
        const auto leg = item.travelTicks + item.pauseTicks;
        const bool returning = (tick_ / leg) % 2 != 0;
        const auto elapsed = static_cast<float>(tick_ % leg);
        const auto progress =
            std::clamp((elapsed - item.pauseTicks) / item.travelTicks, 0.F, 1.F);
        const auto delta = plant_feet(item.destination) - point;
        point += delta * (returning ? 1.F - progress : progress);
        point.y += item.hopHeight * 4.F * progress * (1.F - progress);
        facing = normalized(delta) * (returning ? -1.F : 1.F);
        if (item.strideTicks && progress > 0.F && progress < 1.F)
            stride = std::sin(6.2831853F * (elapsed - item.pauseTicks) / item.strideTicks);
        if (item.diveTicks && elapsed >= item.diveStart &&
            elapsed < item.diveStart + item.diveTicks) {
            const auto cell = cell_at(point);
            if (definition_.pond_depth(cell.x, cell.z) > 0) {
                const float phase = (elapsed - item.diveStart) / item.diveTicks;
                const float stroke = std::sin(3.14159265F * phase);
                float clearance = item.diveDepth;
                // Keep the full model above the highest bed under its footprint.
                for (float x : {-item.radius, item.radius})
                    for (float z : {-item.radius, item.radius}) {
                        const auto sample = cell_at(point + Vec3{x, 0, z});
                        const float bed = definition_.ground_height(sample.x, sample.z) *
                                          kWorldVoxelSize;
                        clearance = std::min(clearance, point.y - bed - .10F);
                    }
                point.y -= std::max(0.F, clearance) * stroke * stroke;
            }
        }
    }
    return {point, facing, stride};
}

void WorldPlay::refresh_resident_figures() {
    const auto definitions = definition_.residents();
    for (std::size_t i = 0; i < definitions.size(); ++i) {
        const auto &item = definitions[i];
        auto &handle = residentFigures_[i];
        if (!terrain_.resident(columnOf(item.home))) {
            if (handle) {
                entities_.destroy(*handle);
                handle.reset();
            }
            continue;
        }
        const auto [point, facing, stride] = resident_pose(item);
        if (!handle)
            handle = entities_.spawn({point, item.plant ? kWorldPlantTag : 0});
        else if (item.travelTicks > 0 && !entities_.setPosition(*handle, point))
            throw std::logic_error("World resident lost its simulation handle");
        // Model extents use a square footprint so cardinal turns stay in bounds.
        figures_.push_back({at_feet(point, item.radius, item.height),
                            {},
                            item.name,
                            0,
                            {},
                            *handle,
                            facing,
                            Animal::human,
                            item.model,
                            stride});
    }
}

void WorldPlay::refresh_figures() {
    figures_.clear();
    refresh_resident_figures();
    if (labLever_) {
        const auto fixture = [&](EntityHandle id, std::string_view name, float radius,
                                 std::span<const SceneBox> off, std::span<const SceneBox> on) {
            const auto *entity = entities_.get(id);
            if (terrain_.resident(columnOf(cell_at(entity->position))))
                figures_.push_back({at_feet(entity->position, radius, .60F), {}, name, 0, {}, id,
                                    {-1, 0, 0}, Animal::human, world_device_on(*entity) ? on : off});
        };
        fixture(labLever_->lever, "Lever", .31F, leverOff, leverOn);
        fixture(labLever_->lamp, "Indicator lamp", .29F, lampOff, lampOn);
    }
    if (partition_) {
        const auto bounds = partition_->solid->bounds();
        const bool raised = bounds.min != partition_->placement.closed.min;
        if (terrain_.resident(columnOf(cell_at(bounds.min)))) {
            figures_.push_back({bounds, {.27F, .52F, .58F, 1.F}, "Partition", 0, {}, partition_->panel,
                                {}, Animal::human, {}, 0.F, false, true});
            for (std::size_t i = 0; i < partition_->switches.size(); ++i) {
                const auto location = partition_->placement.switches[i];
                figures_.push_back({at_feet(location, .31F, .60F), {}, "Partition control", 0, {},
                    partition_->switches[i], {i == 0 ? 1.F : -1.F, 0, 0}, Animal::human,
                    raised ? std::span<const SceneBox>{leverOn} : std::span<const SceneBox>{leverOff}});
            }
        }
    }
    if (terrainControl_ && terrain_.resident(columnOf(cell_at(terrainControl_->source.controlFeet)))) {
        const auto &control = *terrainControl_;
        figures_.push_back({at_feet(control.source.controlFeet, .31F, .60F), {}, control.source.name,
                            0, {}, control.handle, {-1, 0, 0}, Animal::human,
                            control.raised ? std::span<const SceneBox>{leverOn}
                                           : std::span<const SceneBox>{leverOff}});
    }
    if (labActor_) {
        const auto point = entities_.get(*labActor_)->position;
        if (terrain_.resident(columnOf(cell_at(point)))) {
            const bool boosted = entities_.attribute(*labActor_, Attribute::jump, tick_).value_or(1.F) > 1.F;
            const Color coat = boosted ? Color{.86F, .60F, .24F, 1.F} : Color{.31F, .55F, .63F, 1.F};
            figures_.push_back({at_feet(point, .31F, 1.61F), coat, "Leap demonstrator", 0,
                                {}, *labActor_, {0, 0, 1}});
        }
    }
    for (const auto &entry : pickups_)
        if (const auto *pickup = entities_.get(entry.handle);
            pickup && terrain_.resident(columnOf(cell_at(pickup->position)))) {
            const auto &item = content_.items[entry.definition];
            const bool tool = item.terrainTool.has_value();
            figures_.push_back({at_feet(pickup->position, tool ? .31F : .21F, tool ? .64F : .30F),
                                {.69F, .24F, .47F, 1.F}, item.name, 0, {}, entry.handle,
                                {}, Animal::human, {}, 0, true, false, tool});
        }
    for (std::size_t i = 0; i < npcs_.size(); ++i) {
        const auto &npc = definition_.npcs()[i];
        Vec3 point = npc.position;
        Vec3 facing{0, 0, 1};
        Color coat{.64F, .46F, .31F, 1};
        if (npc.role == SceneRole::patrol) {
            // Evaluate against the global clock so unload/reload cannot reset the patrol.
            const auto phase = static_cast<float>((tick_ + 65U * i) % 480U) / 240.0F;
            point.x += .9F * (1.0F - std::abs(phase - 1.0F)) - .45F;
            const auto cell = cell_at(point);
            point.y =
                static_cast<float>(definition_.ground_height(cell.x, cell.z)) * kWorldVoxelSize;
            facing = {phase < 1 ? 1.0F : -1.0F, 0, 0};
            coat = {.31F, .48F, .60F, 1};
        } else if (npc.role == SceneRole::notice) {
            auto toward = position() - point;
            toward.y = 0;
            if (lengthSquared(toward) < 36 && lengthSquared(toward) > .01F)
                facing = std::abs(toward.x) > std::abs(toward.z)
                             ? Vec3{toward.x > 0 ? 1.0F : -1.0F, 0, 0}
                             : Vec3{0, 0, toward.z > 0 ? 1.0F : -1.0F};
            coat = {.51F, .33F, .49F, 1};
        }
        const auto appearance = animals[static_cast<size_t>(npc.animal)];
        if (npc.animal != Animal::human) {
            const auto cell = cell_at(point);
            point.y =
                static_cast<float>(definition_.ground_height(cell.x, cell.z)) * kWorldVoxelSize;
            coat = appearance.coat;
        }
        if (!entities_.setPosition(npcs_[i], point))
            throw std::logic_error("World NPC lost its simulation handle");
        if (terrain_.resident(columnOf(cell_at(point))))
            figures_.push_back({at_feet(point, appearance.radius, appearance.height), coat,
                                npc.name, 0, std::nullopt, npcs_[i], facing, npc.animal});
    }
    if (plotVisible_)
        for (std::size_t half = 0; half < 2; ++half)
            for (std::size_t plant = 0; plant < definition_.plant_positions()[half].size();
                 ++plant) {
                const auto stage = garden_.stage(half, plant);
                const auto height = .12F + .048F * static_cast<float>(stage);
                const auto width = .07F + .005F * static_cast<float>(stage);
                const auto &crop = crops[plant];
                figures_.push_back({at_feet(definition_.plant_positions()[half][plant],
                                            width * crop.width, height * crop.height),
                                    crop.color,
                                    crop.name,
                                    stage,
                                    half,
                                    crops_[half][plant],
                                    {}});
            }
}

std::optional<WorldAim> WorldPlay::hover(Vec3 eye, Vec3 direction) const {
    if (!ready() || !finite(eye))
        return std::nullopt;
    const Vec3 aim = normalized(direction);
    if (lengthSquared(aim) < .5F)
        return std::nullopt;
    auto ray = terrain_.visible_ray(eye, aim, reach);
    if (ray.status == QueryStatus::invalid)
        return std::nullopt;
    const auto obstruction = ray.hit ? ray.hit->distance : reach;
    std::optional<WorldAim> result;
    float nearest = obstruction;
    if (partition_)
        if (const auto hit = intersect(partition_->solid->bounds(), eye, aim, obstruction))
            nearest = *hit;
    for (const auto &figure : figures_) {
        const auto distance = intersect(figure.bounds, eye, aim, nearest);
        if (!distance)
            continue;
        // A second short ray distinguishes a clear near target from a clear
        // ray that ended early at an unloaded column.
        if (ray.status == QueryStatus::missingWorld &&
            terrain_.visible_ray(eye, aim, *distance).status != QueryStatus::complete)
            continue;
        if (result && *distance >= nearest)
            continue;
        nearest = *distance;
        std::string detail;
        if (figure.pickup && !player_dead())
            detail = (figure.terrainToolPickup ? terrainTool_.has_value() : heldItem_.has_value())
                         ? "Hands full" : "F / X to pick up";
        if (labLever_ && (figure.entity == labLever_->lever || figure.entity == labLever_->lamp)) {
            detail = world_device_on(*entities_.get(*figure.entity)) ? "On" : "Off";
            if (figure.entity == labLever_->lever && !player_dead())
                detail += "  |  F / X to flip";
        }
        if (partition_ && figure.entity) {
            const bool control = std::ranges::find(partition_->switches, *figure.entity) != partition_->switches.end();
            if (control || figure.entity == partition_->panel) {
                detail = partition_->solid->bounds().min == partition_->placement.closed.min ? "Lowered" : "Raised";
                if (control && !player_dead())
                    detail += "  |  F / X to move";
            }
        }
        if (terrainControl_ && figure.entity == terrainControl_->handle)
            detail = terrain_control_hint();
        if (labActor_ && figure.entity == labActor_)
            detail = entity_dead(*labActor_) ? "Dead" :
                         entities_.attribute(*labActor_, Attribute::jump, tick_).value_or(1.F) > 1.F
                             ? "Leap active" : "Waiting for the gold pad";
        if (figure.gardenHalf) {
            detail = "Stage " + std::to_string(figure.stage);
            if (watered_[*figure.gardenHalf])
                detail += "  Watered";
            else if (!player_dead())
                detail += kWorldWaterHint;
        }
        result = WorldAim{figure.name, std::move(detail), figure.gardenHalf, figure.entity};
    }
    if (result || !ray.hit)
        return result;
    if (const auto root = definition_.plant_owner(ray.hit->cell, ray.hit->material))
        if (const auto *plant = plant_at_root(*root))
            return WorldAim{plant->definition.name, {}, {}, plant->handle, false};
    const auto signs = definition_.signs();
    for (std::size_t i = 0; i < signs.size(); ++i)
        if (contains_hit(signs[i].object.bounds, ray.hit->point))
            return WorldAim{signs[i].object.name, std::string(signs[i].destination), {}, signs_[i]};
    const auto objects = definition_.objects();
    for (std::size_t i = 0; i < objects.size(); ++i)
        if (objects_[i] && contains_hit(objects[i].bounds, ray.hit->point))
            return WorldAim{objects[i].name, {}, {}, objects_[i]};
    return std::nullopt;
}

#include "world_terrain_controls.inl"
#include "shovel_game_rules.inl"

} // namespace birch
