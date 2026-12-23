#include "birch/world_play.hpp"
#include "birch/content.hpp"

#include <utility>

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
constexpr float reach = kWorldInteractionReach;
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
std::size_t scene_entity_capacity(const WorldDefinition &definition, WorldBounds bounds, int retain,
                                  std::size_t additionalPlantObservers) {
    if (additionalPlantObservers > ChunkStreamer::maxAdditionalObservers)
        throw std::invalid_argument("too many plant observers");
    const auto lower = columnOf(bounds.min);
    const auto upper = columnOf({bounds.max.x - 1, 0, bounds.max.z - 1});
    const auto span = static_cast<std::int64_t>(retain) * 2 + 1;
    const auto width = upper.x - lower.x + 1;
    const auto depth = upper.z - lower.z + 1;
    // Retained areas can be disjoint, but their union cannot exceed the mount.
    const auto area = static_cast<std::size_t>(std::min(span, width) * std::min(span, depth));
    const auto columns = std::min(area * (1 + additionalPlantObservers),
                                  static_cast<std::size_t>(width * depth));
    const auto grass = definition.has_garden()
        ? (2 * kGrassColumnRadius + 1) * (2 * kGrassColumnRadius + 1) * kMaxGrassTuftsPerColumn
        : 0U;
    auto plants = columns * definition.plant_capacity() + grass;
    if (const auto total = definition.total_plant_capacity())
        plants = std::min(plants, *total);
    return 64U + plants + definition.residents().size();
}
} // namespace

StreamRadii WorldPlay::fit_stream_radii(const WorldDefinition &definition, WorldBounds bounds,
                                        StreamRadii r, std::size_t observers) {
    const auto fits = [&] {
        return scene_entity_capacity(definition, bounds, r.retain + r.padding(), observers) <=
               EntityRegistry::maxCapacity;
    };
    // Keep the requested retention margin where possible. Dense scenes can
    // hit the entity limit well before either terrain byte limit.
    while (!fits() && r.prefetch > r.ready) {
        --r.prefetch;
        --r.retain;
    }
    while (!fits() && r.retain > r.prefetch) --r.retain;
    while (!fits() && r.regionCells > kColumnWidth) r.regionCells /= 2;
    return r;
}

WorldPlay::WorldPlay(WorldDefinition definition, ColumnVisuals *visuals, ColumnRuntimeConfig config,
                     PlayerContent content, std::optional<WorldBounds> window, std::optional<SlideConfig> slide,
                     std::size_t additionalPlantObservers)
    : definition_(std::move(definition)),
      terrain_(definition_, window.value_or(definition_.bounds()),
               physics_, visuals, config),
      slideConfig_(slide), pendingSpawn_(definition_.spawn()),
      // terrain_ already validated the radius and mounted bounds.
      entities_(scene_entity_capacity(definition_, window.value_or(definition_.bounds()),
                                      config.radii.retain + config.radii.padding(), additionalPlantObservers)),
      content_(std::move(content)), residentFigures_(definition_.residents().size()) {
    const auto residents = definition_.residents();
    for (std::size_t i = 0; i < residents.size(); ++i)
        residentsByHome_[columnOf(residents[i].home)].push_back(i);
    figures_.reserve(definition_.npcs().size() + (definition_.has_test_fixtures() ? 32U : 12U));
    register_world_death_rule(gameplayRules_);
    const auto playerTags = kWorldMortalTag | (definition_.has_test_fixtures() ? labParticipant : 0U);
    player_ = entities_.spawn({*pendingSpawn_, playerTags});
    if (!entities_.attachHealth(player_, content_.health))
        throw std::invalid_argument("Invalid player health attributes");
    entities_.attachAttribute(player_, Attribute::move, multiplierAttribute);
    entities_.attachAttribute(player_, Attribute::jump, multiplierAttribute);
    if (content_.experience && !entities_.attachAttribute(player_, Attribute::experience, *content_.experience))
        throw std::invalid_argument("Invalid player experience attribute");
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
    if (definition_.has_test_fixtures()) {
        install_lab_hits();
        install_lab_combat();
        install_laboratory_lighting();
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

void WorldPlay::stream_actor_positions(std::span<const Vec3> feet) {
    std::array<ColumnCoord,ChunkStreamer::maxAdditionalObservers> columns;
    if (feet.size() > columns.size()) throw std::invalid_argument("too many streaming actors");
    std::size_t count = 0;
    for (auto pos : feet) {
        if (!finite(pos) || !definition_.bounds().contains(cell_at(pos))) continue;
        columns[count++] = columnOf(cell_at(pos));
    }
    terrain_.set_additional_observers(std::span{columns}.first(count));
}

void WorldPlay::pump_view(Vec3 observer, unsigned liquidSteps) {
    if (finite(observer) && definition_.bounds().contains(cell_at(observer))) {
        viewObserver_ = observer;
        terrain_.update_observer(cell_at(observer));
    }
    pump();
    if (viewObserver_)
        viewReady_ = viewReady_ || terrain_.ready_around(cell_at(*viewObserver_));
    if (ready()) {
        advance_submitted_terrain_edit();
        for (unsigned step = 0; step < liquidSteps; ++step)
            terrain_.advance_liquid();
    }
}

void WorldPlay::pump() {
    terrain_.pump();
    sync_plant_entities();
    if (!viewObserver_ && pendingSpawn_ && terrain_.ready_around(cell_at(*pendingSpawn_))) {
        const auto config = world_motor_config();
        if (!terrain_.allows_motion(*pendingSpawn_, *pendingSpawn_, config.radius + .02F))
            throw std::runtime_error("World destination has no collision-ready footprint");
        if (!motor_)
            motor_ = std::make_unique<CharacterMotor>(physics_, config, *pendingSpawn_, slideConfig_);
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
    return viewObserver_ ? viewReady_ : motor_ && !pendingSpawn_;
}

Vec3 WorldPlay::position() const {
    if (viewObserver_)
        return *viewObserver_;
    return pendingSpawn_ ? *pendingSpawn_ : motor_->position();
}

bool WorldPlay::grounded() const {
    return motor_ && ready() && motor_->grounded();
}

void WorldPlay::teleport(Vec3 feet) {
    clear_mount();
    if (sound_)
        sound_->reset_contact();
    terrain_.update_observer(cell_at(feet));
    pendingSpawn_ = feet;
    entities_.setPosition(player_, feet);
    camera_ = {};
    slideEyeDrop_ = 0.F;
    waterMovement_ = WaterMovement::dry;
    underwater_ = false;
}

void WorldPlay::return_to_spawn() {
    if (player_dead()) {
        if (!definition_.has_test_fixtures())
            return;
        arrivalRecovery_ = ArrivalRecovery::laboratory;
    }
    teleport(definition_.spawn());
}

bool WorldPlay::request_player_respawn(Vec3 feet) {
    if (!ready() || playerTransferredOut_ || !player_dead() || !valid_mount_position(feet))
        return false;
    teleport(feet);
    arrivalRecovery_ = ArrivalRecovery::player;
    return true;
}

bool WorldPlay::respawn_actor(EntityHandle actor, Vec3 feet) {
    if (!ready() || !gameActors_.contains(actor) || !entity_dead(actor) ||
        !valid_mount_position(feet) || !terrain_.ready_around(cell_at(feet)))
        return false;
    const auto config = world_motor_config();
    if (!terrain_.allows_motion(feet, feet, config.radius + .02F))
        return false;
    auto motor = actorMotors_.find(actor);
    if (motor != actorMotors_.end()) {
        if (!motor->second->teleport(feet))
            return false;
    } else {
        try {
            actorMotors_.emplace(actor, std::make_unique<CharacterMotor>(physics_, config, feet, slideConfig_));
        } catch (const std::invalid_argument &) {
            return false;
        }
    }
    clear_mount(actor);
    cancel_item_cast(actor);
    actorWaterMovement_.erase(actor);
    (void)entities_.setPosition(actor, feet);
    if (auto air = actorAir_.find(actor); air != actorAir_.end()) air->second = {};
    restore_actor_vitals(actor);
    return true;
}

namespace {
constexpr float mountTransferReach = 3.25F;
constexpr float mountMaxStep = .50F;
}

bool WorldPlay::valid_mount_position(Vec3 position) const noexcept {
    constexpr float limit = 100000.F; // PhysicsWorld's local-space limit.
    return finite(position) && std::abs(position.x) <= limit && std::abs(position.y) <= limit &&
           std::abs(position.z) <= limit && definition_.bounds().contains(cell_at(position));
}

std::optional<EntityHandle> WorldPlay::mounted_on() const noexcept {
    return mounted_on(player_);
}

const WorldPlay::MountedState *WorldPlay::mount(EntityHandle rider) const noexcept {
    if (rider == player_)
        return mounted_ ? &*mounted_ : nullptr;
    const auto found = actorMounts_.find(rider);
    return found != actorMounts_.end() ? &found->second : nullptr;
}

WorldPlay::MountedState *WorldPlay::mount(EntityHandle rider) noexcept {
    return const_cast<MountedState *>(std::as_const(*this).mount(rider));
}

std::optional<EntityHandle> WorldPlay::mounted_on(EntityHandle rider) const noexcept {
    const auto *seat = mount(rider);
    if (!seat || !entities_.alive(rider) || entity_dead(rider) ||
        !entities_.alive(seat->carrier) || entity_dead(seat->carrier))
        return {};
    return seat->carrier;
}

bool WorldPlay::carrier_occupied(EntityHandle carrier) const noexcept {
    return mounted_on() == carrier ||
        std::ranges::any_of(actorMounts_, [&](const auto &entry) {
            return entry.second.carrier == carrier && mounted_on(entry.first) == carrier;
        });
}

void WorldPlay::clear_mount(EntityHandle rider) noexcept {
    if (rider == player_)
        clear_mount();
    else
        actorMounts_.erase(rider);
}

void WorldPlay::clear_mount() noexcept {
    if (!mounted_)
        return;
    mounted_.reset();
    camera_ = {};
    if (sound_)
        sound_->reset_contact();
}

bool WorldPlay::move_mounted_rider(EntityHandle rider, Vec3 feet) {
    const auto *body = entities_.get(rider);
    if (!body)
        return false;
    const auto cfg = world_motor_config();
    if (!valid_mount_position(feet) ||
        !valid_mount_position(feet+Vec3{0.F,cfg.standing_height,0.F}) ||
        !terrain_.allows_motion(body->position,feet,cfg.radius+.02F))
        return false;
    auto *motor = rider == player_ ? motor_.get() : actor_motor(rider);
    if (!motor || !motor->carry_to(feet))
        return false;
    if (!entities_.setPosition(rider,feet))
        throw std::logic_error("World rider lost its simulation handle");
    if (rider != player_)
        return true;
    if (terrainTool_)
        entities_.setPosition(terrainTool_->handle,feet);
    terrain_.update_observer(cell_at(feet));
    update_water_movement(feet);
    update_camera_immersion();
    return true;
}

bool WorldPlay::try_mount(EntityHandle carrier, Vec3 riderFeet) {
    return try_mount(player_, carrier, riderFeet);
}

bool WorldPlay::try_mount(EntityHandle rider, EntityHandle carrier, Vec3 riderFeet) {
    const auto *entity = entities_.get(carrier);
    const auto *body = entities_.get(rider);
    if (!ready() || !body || (rider != player_ && !gameActors_.contains(rider)) ||
        mounted_on(rider) || entity_dead(rider) || !entity || carrier == rider || carrier_occupied(carrier) ||
        entity_dead(carrier) || !valid_mount_position(entity->position) ||
        !valid_mount_position(riderFeet) ||
        lengthSquared(riderFeet-body->position) > mountTransferReach*mountTransferReach ||
        lengthSquared(riderFeet-entity->position) > mountTransferReach*mountTransferReach)
        return false;
    const auto offset = riderFeet-entity->position;
    if (!move_mounted_rider(rider, riderFeet))
        return false;
    const MountedState state{carrier,offset,{}};
    if (rider == player_)
        mounted_ = state;
    else
        actorMounts_.insert_or_assign(rider, state);
    knownMounts_.insert(carrier);
    cancel_item_cast(rider);
    if (rider != player_)
        return true;
    camera_ = {};
    update_camera_immersion();
    if (sound_)
        sound_->reset_contact();
    return true;
}

bool WorldPlay::try_step_mount(EntityHandle carrier, Vec3 carrierPosition) {
    return try_step_mount(player_, carrier, carrierPosition);
}

bool WorldPlay::try_step_mount(EntityHandle rider, EntityHandle carrier, Vec3 carrierPosition) {
    if (mounted_on(rider) != carrier)
        return false;
    return try_step_mount_pose(rider, carrier, carrierPosition, carrierPosition + mount(rider)->feetOffset);
}

bool WorldPlay::try_step_mount_pose(EntityHandle carrier, Vec3 carrierPosition, Vec3 riderFeet) {
    return try_step_mount_pose(player_, carrier, carrierPosition, riderFeet);
}

bool WorldPlay::try_step_mount_pose(EntityHandle rider, EntityHandle carrier, Vec3 carrierPosition,
                                   Vec3 riderFeet) {
    auto *seat = mount(rider);
    if (!ready() || mounted_on(rider) != carrier || seat->lastStep == tick_ ||
        !valid_mount_position(carrierPosition) || !valid_mount_position(riderFeet))
        return false;
    const auto *entity = entities_.get(carrier);
    const auto *body = entities_.get(rider);
    if (lengthSquared(carrierPosition - entity->position) > mountMaxStep * mountMaxStep ||
        lengthSquared(riderFeet - body->position) > mountMaxStep * mountMaxStep ||
        lengthSquared(riderFeet - carrierPosition) > mountTransferReach * mountTransferReach ||
        !move_mounted_rider(rider, riderFeet))
        return false;
    if (!entities_.setPosition(carrier, carrierPosition))
        throw std::logic_error("World mount lost its simulation handle");
    seat->feetOffset = riderFeet - carrierPosition;
    seat->lastStep = tick_;
    return true;
}

std::optional<PhysicsRayHit> WorldPlay::swept_mount_sphere(Vec3 from, Vec3 to, float radius) const {
    return physics_.sweep_sphere(from, to, radius);
}

std::optional<PhysicsRayHit> WorldPlay::mount_ground_ray(Vec3 start, Vec3 delta) const {
    return physics_.raycast(start, delta);
}

Vec3 WorldPlay::mount_camera_sweep(Vec3 pivot, Vec3 desired, float radius) const {
    return physics_.camera_sweep(pivot, desired, radius);
}

bool WorldPlay::try_dismount(EntityHandle carrier, Vec3 exitFeet) {
    return try_dismount(player_, carrier, exitFeet);
}

bool WorldPlay::try_dismount(EntityHandle rider, EntityHandle carrier, Vec3 exitFeet) {
    if (!ready() || mounted_on(rider) != carrier || !valid_mount_position(exitFeet) ||
        lengthSquared(exitFeet-entities_.get(rider)->position) > mountTransferReach*mountTransferReach ||
        !terrain_.allows_motion(exitFeet,exitFeet,world_motor_config().radius+.02F))
        return false;
    const auto support = physics_.raycast(exitFeet+Vec3{0.F,.10F,0.F},{0.F,-.25F,0.F});
    if (!support || support->normal.y < .65F || support->position.y > exitFeet.y+.025F ||
        !move_mounted_rider(rider, exitFeet))
        return false;
    clear_mount(rider);
    return true;
}

bool WorldPlay::try_reset_unoccupied_mount(EntityHandle carrier, Vec3 carrierPosition) {
    return ready() && !carrier_occupied(carrier) && knownMounts_.contains(carrier) &&
           !entities_.health(carrier) && valid_mount_position(carrierPosition) &&
           entities_.setPosition(carrier,carrierPosition);
}

bool WorldPlay::entity_dead(EntityHandle entity) const noexcept {
    const auto *state = entities_.get(entity);
    return state && (state->tags & kWorldDeadTag);
}

namespace {
WaterMovement classify_water_movement(float depth, WaterMovement previous) {
    return depth >= (previous == WaterMovement::swimming ? .68F : .92F) ? WaterMovement::swimming
         : depth >= (previous != WaterMovement::dry ? .06F : .13F) ? WaterMovement::wading
         : WaterMovement::dry;
}

void set_motor_water(MotorMedium &medium, MotorInput input, float depth, WaterMovement movement) {
    if (movement == WaterMovement::swimming) {
        medium.speed_scale = .56F;
        const bool explicitStroke = std::abs(input.swim_axis) > .01F;
        const float axis = std::clamp(explicitStroke ? input.swim_axis : input.swim_look, -1.F, 1.F);
        // At rest the eye settles above the surface. Releasing dive input
        // returns the player to that level at a bounded rate.
        const float restDepth = 1.02F - .20F * std::max(0.F, axis);
        medium.vertical_target =
            axis < 0.F ? axis * 1.3F : std::clamp((depth - restDepth) * 4.F, -1.3F, 1.8F);
    } else if (movement == WaterMovement::wading) {
        medium.speed_scale = .66F;
    }
    // Feet float below the waterline even when holding ascend. Measure a
    // reachable bank from the surface, including the sole sample offset.
    // Deep dives and falling sheets cannot start a climb.
    const bool ascend = input.swim_axis > .01F || input.jump_pressed;
    if (movement != WaterMovement::dry && depth <= 1.10F && input.swim_axis >= 0.F &&
        (ascend || input.swim_look >= -.15F))
        medium.bank_reach = depth + .02F + (ascend ? .76F : .39F);
    medium.slide_allowed = movement == WaterMovement::dry;
}
} // namespace

float WorldPlay::update_water_movement(Vec3 feet) {
    // Sample just above the sole so resting contact doesn't query the bed.
    const float depth = terrain_.liquid_sample(feet + Vec3{0, .02F, 0}).pooled_depth;
    waterMovement_ = classify_water_movement(depth, waterMovement_);
    return depth;
}

void WorldPlay::update_camera_immersion() {
    // Camera bob and small waves of vertical player motion must cross
    // separate entry and exit heights to change the displayed medium.
    underwater_ = terrain_.liquid_sample(eye() + Vec3{0, underwater_ ? -.05F : .07F, 0}).pooled_depth > 0.F;
}

GrowthTick WorldPlay::breath_capacity_ticks() const {
    return static_cast<GrowthTick>(std::lround(entities_.attribute(player_, Attribute::breath, tick_)
                                                  .value_or(static_cast<float>(kWorldBreathTicks))));
}

GrowthTick WorldPlay::breath_ticks() const {
    return std::min(playerAir_.remaining, breath_capacity_ticks());
}

MotorMedium WorldPlay::actor_medium(EntityHandle actor) const {
    MotorMedium medium;
    medium.walk_scale = .80F;
    medium.move_multiplier = entities_.attribute(actor, Attribute::move, tick_).value_or(1.F);
    medium.jump_height_multiplier = entities_.attribute(actor, Attribute::jump, tick_).value_or(1.F);
    return medium;
}

bool WorldPlay::apply_player_effect(std::string_view effectId) {
    if (!ready() || player_dead())
        return false;
    const auto effect = std::ranges::find(content_.effects, effectId, &EffectDefinition::id);
    return effect != content_.effects.end() && entities_.applyEffect(player_, *effect, tick_);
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
    reset_lab_combat();
    if (labHits_) {
        if (labHits_->active)
            entities_.destroy(labHits_->active->entity);
        labHits_->active.reset();
        labHits_->last.reset();
        labHits_->litUntil.fill(0);
        labHits_->feedbackUntil = 0;
    }
    restore_player_vitals();
}

void WorldPlay::restore_player_vitals() {
    restore_actor_vitals(player_);
    playerAir_ = {};
}

void WorldPlay::restore_actor_vitals(EntityHandle actor) {
    entities_.clearEffects(actor);
    entities_.changeHealth(actor, entities_.attributeRange(actor, Attribute::health)->maximum);
    entities_.setTags(actor, entities_.get(actor)->tags & ~kWorldDeadTag);
}

void WorldPlay::resolve_gameplay_facts() {
    entities_.advanceEffects(tick_);
    entities_.drainFacts(tickFacts_);
    if (!tickFacts_.empty())
        latestEvent_ = WorldEventSnapshot{tick_, tickFacts_.back()};
    // Several targets may be affected in one simulation tick. Keep their
    // individual gameplay facts, but use one local marker and sound pulse.
    bool confirmed = false;
    HitProc proc = HitProc::none;
    for (const auto &fact : tickFacts_) {
        const auto *hit = std::get_if<EntityHitConfirmed>(&fact);
        if (!hit || hit->actor != player_)
            continue;
        confirmed = true;
        if (hit->proc == HitProc::critical) {
            proc = hit->proc;
            break;
        }
    }
    if (confirmed) {
        lastPlayerHitTick_ = tick_;
        lastPlayerHitProc_ = proc;
        if (sound_ && autoHitConfirmSound_)
            sound_->hit_confirm(tick_, eye(), proc == HitProc::critical);
    }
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

bool WorldPlay::enable_actor_breath(EntityHandle actor) {
    if (!gameActors_.contains(actor) || !entities_.alive(actor))
        return false;
    actorAir_.try_emplace(actor);
    return true;
}

bool WorldPlay::breath_submerged(EntityHandle actor) const {
    if (actor == player_) return breath_submerged();
    const auto it = actorAir_.find(actor);
    return it != actorAir_.end() && it->second.submerged;
}

GrowthTick WorldPlay::breath_ticks(EntityHandle actor) const {
    if (actor == player_) return breath_ticks();
    const auto it = actorAir_.find(actor);
    return it != actorAir_.end() ? it->second.remaining : 0;
}

bool WorldPlay::relocate_actor(EntityHandle actor, Vec3 feet) {
    if (!ready() || !valid_mount_position(feet) || mounted_on(actor) || entity_dead(actor) ||
        !terrain_.ready_around(cell_at(feet)) ||
        !terrain_.allows_motion(feet, feet, world_motor_config().radius + .02F))
        return false;
    auto *body = actor == player_ ? motor_.get() : actor_motor(actor);
    if (!body || !body->teleport(feet)) return false;
    cancel_item_cast(actor);
    if (actor == player_) {
        terrain_.update_observer(cell_at(feet));
        camera_ = {};
        slideEyeDrop_ = 0.F;
        update_water_movement(feet);
        update_camera_immersion();
    } else {
        actorWaterMovement_.erase(actor);
    }
    return entities_.setPosition(actor, feet);
}

void WorldPlay::update_breath(EntityHandle actor, Vec3 feet, AirReserve &air) {
    // Fixed anatomical point sampled after Jolt moves. The visual camera may bob independently.
    constexpr float breathingHeight = 1.60F;
    air.submerged =
        terrain_.liquid_sample(feet + Vec3{0, breathingHeight + (air.submerged ? -.02F : .02F), 0})
            .pooled_depth > 0.F;
    // Increasing capacity never fills reserve underwater. Surfacing restores it,
    // and expiration can only clamp the existing reserve down.
    const auto capacity = actor == player_ ? breath_capacity_ticks() : kWorldBreathTicks;
    air.remaining = std::min(air.remaining, capacity);
    if (!air.submerged) {
        air.remaining = capacity;
        air.exhausted = 0;
    } else if (air.remaining > 0) {
        --air.remaining;
    } else {
        ++air.exhausted;
        if (breathExhaustedHandler_) {
            breathExhaustedHandler_(actor, air.exhausted, entities_);
        } else if (breathExhaustionPolicy_.intervalTicks > 0 &&
                   air.exhausted == breathExhaustionPolicy_.intervalTicks) {
            entities_.changeHealth(actor, breathExhaustionPolicy_.healthDelta);
            air.exhausted = 0;
        }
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

std::string_view WorldPlay::effect_display_name(std::string_view id) const noexcept {
    const auto found = std::ranges::find(content_.effects, id, &EffectDefinition::id);
    return found == content_.effects.end() ? std::string_view{} : std::string_view{found->name};
}

const PlayerItem *WorldPlay::held_item_definition() const noexcept {
    return heldItem_ ? &content_.items[heldItem_->definition] : nullptr;
}

std::string_view WorldPlay::held_item() const {
    const auto *item = held_item_definition();
    return item ? std::string_view{item->name} : std::string_view{};
}

std::optional<ItemUseRequest> WorldPlay::held_item_use() const noexcept {
    if (!heldItem_ || player_dead() || !entities_.alive(heldItem_->handle))
        return {};
    return ItemUseRequest{heldItem_->handle};
}

void WorldPlay::use_held_item(ItemUseRequest request) {
    if (use_world_item(request) || request.slot != EquipmentSlot::main_hand ||
        request.phase == ItemInputPhase::release || use_lab_combat(request))
        return;
    const auto current = held_item_use();
    if (!current || current->item != request.item)
        return;
    const auto &item = *held_item_definition();
    if (!apply_world_item(entities_, player_, item, tick_))
        return;
    heldItem_.reset();
    entities_.recordItemUsed(player_, request.item, item.id, request.action);
    // Successful consumption retires the entity. The fact is historical.
    entities_.destroy(request.item);
}

bool WorldPlay::apply_entity_hit(EntityHandle actor, EntityHandle target, Attribute attribute,
                                 float delta, HitProcs procs) {
    return !entity_dead(actor) && !entity_dead(target) &&
           entities_.applyHit(actor, target, attribute, delta, procs);
}

void WorldPlay::tick(MotorInput input, std::optional<Vec3> use, std::optional<ItemUseRequest> item,
                     std::optional<TerrainToolRequest> tool, WorldInteractionFallback fallback,
                     std::optional<AbilityRequest> ability) {
    if (viewObserver_ || !ready() || playerTransferredOut_)
        return;
    switch (std::exchange(arrivalRecovery_, ArrivalRecovery::none)) {
    case ArrivalRecovery::laboratory: reset_laboratory_player(); break;
    case ArrivalRecovery::player: restore_player_vitals(); break;
    case ArrivalRecovery::none: break;
    }
    const bool dead = player_dead();
    if (mounted_ && !mounted_on())
        clear_mount();
    const bool riding = mounted_.has_value();
    if (dead || riding) {
        input = {};
        use.reset();
        item.reset();
        tool.reset();
    }
    // Instant ability commits precede weapon input for deterministic ordering.
    // Both effects still wait for the same frozen gameplay batch.
    if (ability && ability->actor == player_ && !dead && !riding && health() > 0.F)
        (void)use_ability(*ability);
    if (item && !dead)
        use_held_item(*item);
    bool interacted = false;
    std::optional<EntityHandle> hitButton;
    if (use) {
        const auto target = hover(eye(), *use);
        if (target && target->entity) {
            const auto handle = *target->entity;
            if (is_lab_reset(handle) ||
                (labHits_ && std::ranges::find(labHits_->buttons, handle) != labHits_->buttons.end()))
                hitButton = handle;
            const bool device = is_lighting_switch(handle) || (labLever_ && handle == labLever_->lever) ||
                (partition_ && std::ranges::find(partition_->switches, handle) != partition_->switches.end()) ||
                (terrainControl_ && handle == terrainControl_->handle);
            const bool gameInteraction = queue_game_interaction(player_, handle);
            if (device && !gameInteraction)
                entities_.recordInteraction(player_, handle);
            interacted = gameInteraction || device || hitButton.has_value();
        }
        if (target && target->entity) {
            const auto pickup = std::ranges::find(pickups_, *target->entity, &ItemPickup::handle);
            if (pickup != pickups_.end()) {
                interacted = true;
                const auto handle = pickup->handle;
                bool acquired = false;
                if (content_.items[pickup->definition].terrainTool) {
                    acquired = equip_terrain_tool(*pickup);
                } else if (!heldItem_ && entities_.alive(handle)) {
                    heldItem_ = *pickup;
                    entities_.setPosition(handle, position());
                    acquired = true;
                }
                if (acquired) {
                    pickups_.erase(pickup);
                    std::erase_if(figures_, [&](const auto &figure) { return figure.entity == handle; });
                }
            }
        }
        if (target && target->gardenHalf && !watered_[*target->gardenHalf]) {
            interacted = true;
            const auto half = *target->gardenHalf;
            garden_.setWatered(half, true, tick_);
            watered_[half] = true;
            refresh_garden();
        }
    }
    if (use && !item && !interacted && fallback == WorldInteractionFallback::equipped_secondary)
        if (const auto equipped = equipped_world_item())
            (void)use_world_item({*equipped, use, WorldItemAction::secondary});
    advance_equipped_world_items();
    commit_terrain_control();
    advance_submitted_terrain_edit();
    advance_terrain_tool();
    if (tool && !dead) request_terrain_tool(*tool);
    if (hitButton && (is_lab_reset(*hitButton) || start_lab_hit(*hitButton)))
        entities_.recordInteraction(player_, *hitButton);
    if ((tick_ + 1) % 12 == 0)
        terrain_.advance_liquid();
    const auto previous = position();
    const bool wasGrounded = grounded();
    const bool wasWet = waterMovement_ != WaterMovement::dry;
    const float preVelocity = sound_ ? motor_->velocity().y : 0.F;
    const float depth = update_water_movement(previous);
    auto medium = actor_medium(player_);
    set_motor_water(medium, input, depth, waterMovement_);
    medium.slide_allowed = medium.slide_allowed && !dead;
    if (!riding)
        motor_->fixed_step(input, kWorldFixedStep, terrain_.movement_guard(), medium);
    if (slideConfig_) {
        // Lower as soon as collision fits under a roof; ease only the rise.
        const float drop = motor_->lowered() ? world_motor_config().standing_height - motor_->height() : 0.F;
        slideEyeDrop_ = std::max(drop, slideEyeDrop_ - 5.7F * kWorldFixedStep);
    }
    const auto current = position();
    const auto travel = current - previous;
    if (!entities_.setPosition(player_, current))
        throw std::logic_error("World player lost its simulation handle");
    if (terrainTool_)
        entities_.setPosition(terrainTool_->handle, current);
    if (!riding)
        camera_.advance(travel, wasGrounded, grounded(), input, motor_->velocity().y, kWorldFixedStep);
    update_water_movement(current);
    update_camera_immersion();
    update_laboratory();
    step_lab_hits();
    step_lab_combat();
    step_game_projectiles();
    if (!dead)
        update_breath(player_, current, playerAir_);
    for (auto &[actor, air] : actorAir_) {
        const auto *body = entities_.get(actor);
        if (body && !entity_dead(actor))
            update_breath(actor, body->position, air);
    }
    terrain_.update_observer(cell_at(current));
    ++tick_;
    expire_world_item_overrides();
    advance_item_cast();
    resolve_gameplay_facts();
    behaviors_.advance(tick_, [this](EntityHandle handle) { return !entity_dead(handle); });
    if (mounted_ && !mounted_on())
        clear_mount();
    if (sound_ && !dead && !riding)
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
    if (definition_.plant_capacity() == 0)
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
    const bool night=sceneHour_<6.F || sceneHour_>=19.F;
    if ((night && item.activity==SceneResident::Activity::daylight) ||
        (!night && item.activity==SceneResident::Activity::nocturnal)) {
        point.y+=item.restHeight;
        return {point,facing,stride};
    }
    if (item.travelTicks > 0) {
        // These short paths stay in the home column. Clock-driven progress
        // lets an evicted actor resume its route with a fresh resident handle.
        const auto leg = item.travelTicks + item.pauseTicks;
        const auto residentTick = residentTick_.value_or(tick_);
        const bool returning = (residentTick / leg) % 2 != 0;
        const auto elapsed = static_cast<float>(residentTick % leg);
        const auto delta = plant_feet(item.destination) - point;
        const auto movingTicks = elapsed - static_cast<float>(item.pauseTicks);
        auto progress = std::clamp(movingTicks / static_cast<float>(item.travelTicks), 0.F, 1.F);
        float along=returning ? 1.F-progress:progress;
        if (item.alertRadius>0.F) {
            const auto centre=point+delta*.5F;
            Vec3 nearest=observerCount_?observers_[0]:position();
            for(std::size_t n=1;n<observerCount_;++n)
                if(lengthSquared(observers_[n]-centre)<lengthSquared(nearest-centre)) nearest=observers_[n];
            const auto towards=nearest-centre;
            const float alarm=std::clamp(2.F-2.F*std::sqrt(lengthSquared(towards))/item.alertRadius,0.F,1.F);
            const float escape=std::clamp(.5F-dot(towards,delta)/std::max(.1F,lengthSquared(delta)),0.F,1.F);
            along=std::lerp(along,escape,alarm);
            progress=returning?1.F-along:along;
        }
        point += delta * along;
        point.y += item.hopHeight * 4.F * progress * (1.F - progress);
        facing = normalized(delta) * (returning ? -1.F : 1.F);
        if (item.strideTicks && progress > 0.F && progress < 1.F)
            stride = std::sin(6.2831853F * movingTicks / static_cast<float>(item.strideTicks));
        const auto diveStart = static_cast<float>(item.diveStart);
        if (item.diveTicks && elapsed >= diveStart &&
            elapsed < static_cast<float>(item.diveStart + item.diveTicks)) {
            const auto cell = cell_at(point);
            if (definition_.pond_depth(cell.x, cell.z) > 0) {
                const float phase = (elapsed - diveStart) / static_cast<float>(item.diveTicks);
                const float stroke = std::sin(3.14159265F * phase);
                float clearance = item.diveDepth;
                // Keep the full model above the highest bed under its footprint.
                for (float x : {-item.radius, item.radius})
                    for (float z : {-item.radius, item.radius}) {
                        const auto sample = cell_at(point + Vec3{x, 0, z});
                        const auto height = definition_.ground_height(sample.x, sample.z);
                        const float bed = static_cast<float>(height) * kWorldVoxelSize;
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
    if (definitions.empty())
        return;
    nextResidents_.clear();
    for (const auto column : terrain_.resident_columns()) {
        const auto group = residentsByHome_.find(column);
        if (group != residentsByHome_.end())
            nextResidents_.insert(nextResidents_.end(), group->second.begin(), group->second.end());
    }
    std::ranges::sort(nextResidents_); // Preserve deterministic authored draw order.
    for (const auto i : activeResidents_) {
        if (!std::ranges::binary_search(nextResidents_, i)) {
            auto &handle = residentFigures_[i];
            if (handle) {
                entities_.destroy(*handle);
                handle.reset();
            }
        }
    }
    for (const auto i : nextResidents_) {
        const auto &item = definitions[i];
        auto &handle = residentFigures_[i];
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
    activeResidents_.swap(nextResidents_);
}

void WorldPlay::refresh_figures() {
    figures_.clear();
    refresh_resident_figures();
    append_lab_hit_figures();
    append_lab_combat_figures();
    append_lighting_fixtures();
    append_world_item_figures();
    for (const auto &[handle, prop] : interactionProps_) {
        const auto *entity = entities_.get(handle);
        if (entity && terrain_.resident(columnOf(cell_at(entity->position))))
            figures_.push_back({prop.bounds, prop.color, prop.name, 0, {}, handle,
                                {}, Animal::human, {}, 0.F, false, true});
    }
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
        if (!npc.eveningRoute.empty()) {
            const float u=std::clamp(sceneHour_<12.F?7.F-sceneHour_:sceneHour_-18.F,0.F,1.F);
            const auto legs=npc.eveningRoute.size();
            const float at=u*static_cast<float>(legs);
            const auto legIndex=std::min(legs-1,static_cast<std::size_t>(at));
            const auto from=legIndex?npc.eveningRoute[legIndex-1]:npc.position;
            const auto diff=npc.eveningRoute[legIndex]-from;
            point=from+diff*(at-static_cast<float>(legIndex));
            const auto c=cell_at(point);
            point.y = static_cast<float>(definition_.ground_height(c.x, c.z)) * kWorldVoxelSize;
            facing=normalized(diff)*(sceneHour_<12.F?-1.F:1.F);
            if (u==0.F || u==1.F) {
                auto toward=position()-point;
                toward.y=0;
                if (lengthSquared(toward)<25.F && lengthSquared(toward)>.01F) facing=normalized(toward);
            }
        } else if (npc.role == SceneRole::patrol) {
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
        if (figure.name.empty())
            continue;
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
        std::string detail = figure.entity ? lab_combat_detail(*figure.entity) : std::string{};
        if (labHits_ && figure.entity && std::ranges::find(labHits_->buttons, *figure.entity) != labHits_->buttons.end())
            detail = labHits_->active ? "Marker in flight" : "F / X to send";
        auto pickup = PickupAvailability::none;
        if (figure.entity && world_item_pickup(*figure.entity) && !player_dead())
            pickup = PickupAvailability::ready;
        if (figure.entity && is_lighting_switch(*figure.entity))
            detail = lighting_switch_detail(*figure.entity);
        if (figure.pickup && !player_dead())
            pickup = (figure.terrainToolPickup ? terrainTool_.has_value() : heldItem_.has_value())
                         ? PickupAvailability::hands_full : PickupAvailability::ready;
        if (pickup != PickupAvailability::none)
            detail = pickup == PickupAvailability::ready ? "F / X to pick up" : "Hands full";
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
        bool interactable = false;
        if (figure.entity) {
            const auto citizen=std::ranges::find(npcs_,*figure.entity);
            if (citizen!=npcs_.end()) {
                const auto &npc=definition_.npcs()[static_cast<std::size_t>(citizen-npcs_.begin())];
                if (!npc.greeting.empty()) detail=(sceneHour_>=19.F || sceneHour_<6.F) &&
                    !npc.eveningGreeting.empty() ? npc.eveningGreeting : npc.greeting;
            }
            const auto prop = interactionProps_.find(*figure.entity);
            if (prop != interactionProps_.end()) {
                detail = prop->second.hint ? prop->second.hint() : "Interact";
                interactable = true;
            }
        }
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
        result = WorldAim{figure.name, std::move(detail), figure.gardenHalf, figure.entity, true,
                          pickup, interactable};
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

std::optional<EntityHandle> WorldPlay::spawn_passive_entity(Vec3 position) {
    const auto bounds = definition_.bounds();
    const auto metres = [](CellCoord cell) {
        return Vec3{static_cast<float>(cell.x), static_cast<float>(cell.y), static_cast<float>(cell.z)} *
               kWorldVoxelSize;
    };
    const auto low = metres(bounds.min);
    const auto high = metres(bounds.max);
    if (!finite(position) || position.x < low.x || position.x >= high.x ||
        position.y < low.y || position.y >= high.y || position.z < low.z || position.z >= high.z)
        return {};
    const auto actor = entities_.spawn({position});
    gameActors_.insert(actor);
    return actor;
}

std::optional<EntityHandle> WorldPlay::spawn_mount(Vec3 position) {
    const auto carrier = spawn_passive_entity(position);
    if (carrier)
        knownMounts_.insert(*carrier);
    return carrier;
}

std::optional<EntityHandle> WorldPlay::spawn_mortal_entity(Vec3 position, AttributeRange health) {
    if (health.minimum != 0.F || !std::isfinite(health.maximum) || !std::isfinite(health.initial) ||
        health.initial <= 0.F || health.initial > health.maximum)
        return {};
    const auto actor = spawn_passive_entity(position);
    if (!actor)
        return {};
    if (!entities_.attachHealth(*actor, health)) {
        (void)despawn_game_actor(*actor);
        return {};
    }
    entities_.setTags(*actor, kWorldMortalTag);
    return actor;
}

std::optional<Vec3> WorldPlay::step_actor_motor(EntityHandle actor, MotorInput input) {
    const auto *entity = entities_.get(actor);
    if (!ready() || !entity || !gameActors_.contains(actor) || entity_dead(actor) ||
        !finite(input.direction) || !terrain_.allows_motion(entity->position,entity->position,world_motor_config().radius+.02F))
        return {};
    if (mounted_on(actor))
        return entity->position;
    auto *motor = actor_motor(actor);
    if (!motor)
        return {};
    auto &movement = actorWaterMovement_[actor];
    const auto depth = terrain_.liquid_sample(entity->position + Vec3{0,.02F,0}).pooled_depth;
    movement = classify_water_movement(depth, movement);
    auto medium = actor_medium(actor);
    set_motor_water(medium, input, depth, movement);
    motor->fixed_step(input, kWorldFixedStep, terrain_.movement_guard(), medium);
    const Vec3 feet = motor->position();
    entities_.setPosition(actor, feet);
    return feet;
}

// Movement sample and restore for a game actor. Water movement is included
// because its hysteresis picks the motor medium on the next step, so replay is
// only exact if it is restored with the motor. Both are no-ops for an actor this
// world doesn't own, and restore refuses a dead or mounted actor.
std::optional<ActorMotion> WorldPlay::actor_motion(EntityHandle actor) const {
    const auto motor = actorMotors_.find(actor);
    if (motor == actorMotors_.end() || !gameActors_.contains(actor))
        return {};
    const auto water = actorWaterMovement_.find(actor);
    return ActorMotion{motor->second->state(),
                       water == actorWaterMovement_.end() ? WaterMovement::dry : water->second};
}

bool WorldPlay::restore_actor_motion(EntityHandle actor, const ActorMotion &motion) {
    if (!ready() || entity_dead(actor) || mounted_on(actor) ||
        (motion.water != WaterMovement::dry && motion.water != WaterMovement::wading &&
         motion.water != WaterMovement::swimming))
        return false;
    auto *motor = actor_motor(actor);
    if (!motor || !motor->restore(motion.motor))
        return false;
    actorWaterMovement_[actor] = motion.water;
    entities_.setPosition(actor, motion.motor.feet);
    return true;
}

CharacterMotor *WorldPlay::actor_motor(EntityHandle actor) {
    auto motor = actorMotors_.find(actor);
    if (motor == actorMotors_.end()) {
        const auto *entity = entities_.get(actor);
        if (!entity || !gameActors_.contains(actor))
            return nullptr;
        try {
            motor = actorMotors_.emplace(actor, std::make_unique<CharacterMotor>(
                physics_, world_motor_config(), entity->position, slideConfig_)).first;
        } catch (const std::invalid_argument &) {
            return nullptr; // Occupied spawn; never advance a pose through solid terrain.
        }
    }
    return motor->second.get();
}

bool WorldPlay::despawn_game_actor(EntityHandle actor) {
    if (knownMounts_.contains(actor) || gameActors_.erase(actor) == 0)
        return false;
    clear_mount(actor);
    clear_actor_world_items(actor);
    actorAir_.erase(actor);
    actorMotors_.erase(actor);
    actorWaterMovement_.erase(actor);
    // Behavior lookup rejects stale generations immediately; the scheduler
    // retires the entry on its next pass.
    return entities_.destroy(actor);
}

bool WorldPlay::set_player_maximum_health(float maximum) {
    const auto range = entities_.attributeRange(player_, Attribute::health);
    if (!range || (player_dead() && health() > range->minimum))
        return false;
    return entities_.setHealthMaximum(player_, maximum);
}


bool WorldPlay::grant_player_experience(float amount) {
    return std::isfinite(amount) && amount > 0.F &&
           entities_.changeAttribute(player_, Attribute::experience, amount);
}

bool WorldPlay::change_entity_health(EntityHandle actor, float delta) {
    if (!ready() || entity_dead(actor) || !std::isfinite(delta) || delta == 0.F)
        return false;
    const auto before = entities_.health(actor);
    if (!before || *before <= 0.F)
        return false;
    entities_.changeHealth(actor, delta);
    return entities_.health(actor) != before;
}
bool WorldPlay::try_grounded_actor_step(EntityHandle actor, Vec3 delta, float radius, float height) {
    constexpr float epsilon = 1e-4F;
    constexpr float maxStep = kWorldVoxelSize*.25F;
    const auto *entity = entities_.get(actor);
    if (!ready() || !entity || actor == player_ || labActor_ == actor ||
        entities_.health(actor).value_or(0.F) <= 0.F || !finite(delta) || delta.y != 0.F ||
        lengthSquared(delta) > maxStep*maxStep || !std::isfinite(radius) || !std::isfinite(height) ||
        radius < .05F || radius > 2.5F || height < .10F || height > 6.F)
        return false;
    const auto from = entity->position;
    const auto to = from+delta;
    const auto supportPlane = std::round(from.y/kWorldVoxelSize)*kWorldVoxelSize;
    if (std::abs(from.y-supportPlane) > epsilon)
        return false;
    const Aabb sweep{{std::min(from.x,to.x)-radius,supportPlane,std::min(from.z,to.z)-radius},
                     {std::max(from.x,to.x)+radius,supportPlane+height,std::max(from.z,to.z)+radius}};
    const auto intersects = [](Aabb a, Aabb b) {
        return a.min.x < b.max.x && a.max.x > b.min.x && a.min.y < b.max.y &&
               a.max.y > b.min.y && a.min.z < b.max.z && a.max.z > b.min.z;
    };
    const auto cfg = world_motor_config();
    // A player may already overlap a visual-only actor (e.g. after a reset).
    // Let such an actor move away, not deeper into the overlap.
    const auto before = at_feet(from,radius,height);
    const auto player_blocks = [&](EntityHandle other, Vec3 feet, float bodyHeight) {
        const auto bounds = at_feet(feet, cfg.radius, bodyHeight);
        return other != actor && !entity_dead(other) && intersects(sweep, bounds) &&
            (!intersects(before, bounds) || lengthSquared(to-feet) <= lengthSquared(from-feet));
    };
    if (player_blocks(player_, position(), cfg.standing_height) ||
        std::ranges::any_of(actorMotors_, [&](const auto &entry) {
            return player_blocks(entry.first, entry.second->position(), entry.second->height());
        }) ||
        (labMotor_ && intersects(sweep,at_feet(labMotor_->position(),cfg.radius,cfg.standing_height))) ||
        (partition_ && intersects(sweep,partition_->solid->bounds())))
        return false;
    // Half-open voxel occupancy: resting on an exactly touching voxel face
    // is valid, but unknown/outside cells never count as air or support.
    const Vec3 inset{epsilon,epsilon,epsilon};
    const auto lo = cell_at(sweep.min+inset);
    const auto hi = cell_at(sweep.max-inset);
    const auto colLo = columnOf(lo), colHi = columnOf(hi);
    for (auto z = colLo.z; z <= colHi.z; ++z)
        for (auto x = colLo.x; x <= colHi.x; ++x)
            if (!terrain_.collision_ready({x,z}))
                return false;

    const auto isSolid = [&](CellCoord cell) -> std::optional<bool> {
        const auto read = terrain_.read_terrain(cell);
        if (read.status != CellStatus::resident)
            return {};
        return definition_.materials()[read.material].solid;
    };
    for (auto z = lo.z; z <= hi.z; ++z) {
        for (auto x = lo.x; x <= hi.x; ++x) {
            if (!isSolid({x,lo.y-1,z}).value_or(false))
                return false;
            for (auto y = lo.y; y <= hi.y; ++y)
                if (isSolid({x,y,z}).value_or(true))
                    return false;
        }
    }
    return entities_.setPosition(actor,to);
}

std::optional<EntityHandle> WorldPlay::add_interaction_prop(
    WorldInteractionProp prop, std::function<void(EntityHandle)> use) {
    if (prop.name.empty() || !prop.bounds.valid() || !use)
        return {};
    const auto center = prop.bounds.min + (prop.bounds.max - prop.bounds.min) * .5F;
    if (!finite(center) || !definition_.bounds().contains(cell_at(center)))
        return {};
    const auto handle = entities_.spawn({center});
    interactionProps_.emplace(handle, std::move(prop));
    gameplayRules_.onInteraction([this, handle, use = std::move(use)]
        (const EntityRegistry &, const EntityInteracted &fact, GameplayRules::Commands &commands) {
            if (fact.target == handle)
                commands.emplace_back([this, use, actor = fact.actor](EntityRegistry &) {
                    if (entities_.alive(actor) && !entity_dead(actor)) use(actor);
                });
        });
    return handle;
}

bool WorldPlay::interact(EntityHandle actor, Vec3 direction) {
    const auto *body = entities_.get(actor);
    if (!body || entity_dead(actor) || entities_.health(actor).value_or(0.F) <= 0.F || mounted_on(actor) ||
        (actor == player_ ? playerTransferredOut_ : !gameActors_.contains(actor)))
        return false;
    const auto origin = actor_eye(actor);
    const auto target = origin ? hover(*origin, direction) : std::nullopt;
    return target && target->entity && queue_game_interaction(actor, *target->entity);
}

std::optional<Vec3> WorldPlay::actor_eye(EntityHandle actor) const noexcept {
    const auto *body = entities_.get(actor);
    if (!body)
        return {};
    if (actor == player_)
        return eye();
    const auto motor = actorMotors_.find(actor);
    const auto drop = motor != actorMotors_.end() && motor->second->lowered()
        ? world_motor_config().standing_height - motor->second->height()
        : 0.F;
    return body->position + kWorldEyeOffset - Vec3{0.F,drop,0.F};
}

bool WorldPlay::queue_game_interaction(EntityHandle actor, EntityHandle target) {
    const bool interacted = interactionProps_.contains(target) ||
        take_world_item(actor, target) == WorldItemPickupStatus::committed;
    if (interacted)
        entities_.recordInteraction(actor, target);
    return interacted;
}

#include "world_terrain_controls.inl"
#include "terrain_tool_rules.inl"

} // namespace birch
