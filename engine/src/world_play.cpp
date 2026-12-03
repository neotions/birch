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

WorldPlay::WorldPlay(WorldMode mode, ColumnVisuals *visuals, ColumnRuntimeConfig config)
    : definition_(mode),
      terrain_(definition_, mode == WorldMode::mini ? scene_bounds(true) : definition_.bounds(),
               physics_, visuals, config),
      pendingSpawn_(definition_.spawn()),
      // The terrain policy already validated the radius. Bound slots by the same
      // retention window rather than the total number of plants in the world.
      entities_(definition_.amplified() ? 64U :
          64U + static_cast<std::size_t>((2 * config.radii.retain + 1) *
                                        (2 * config.radii.retain + 1)) * kMaxPlantsPerColumn) {
    figures_.reserve(definition_.npcs().size() + 12);
    player_ = entities_.spawn({*pendingSpawn_, 0});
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
        MotorConfig config;
        // Allow clearance above a 1/3 m stair, while two-voxel ledges still need a jump.
        config.step_height = .42F;
        config.flat_foot = true;
        if (!terrain_.allows_motion(*pendingSpawn_, *pendingSpawn_, config.radius + .02F))
            throw std::runtime_error("World destination has no dry, collision-ready footprint");
        if (!motor_)
            motor_ = std::make_unique<CharacterMotor>(physics_, config, *pendingSpawn_);
        else if (!motor_->teleport(*pendingSpawn_))
            throw std::runtime_error("World destination is blocked");
        pendingSpawn_.reset();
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
    terrain_.update_observer(cell_at(feet));
    pendingSpawn_ = feet;
    entities_.setPosition(player_, feet);
    camera_ = {};
}

void WorldPlay::tick(MotorInput input, std::optional<Vec3> use) {
    if (!ready())
        return;
    if (use) {
        const auto target = hover(eye(), *use);
        if (target && target->gardenHalf && !watered_[*target->gardenHalf]) {
            const auto half = *target->gardenHalf;
            garden_.setWatered(half, true, tick_);
            watered_[half] = true;
            refresh_garden();
        }
    }
    const auto previous = position();
    const bool wasGrounded = grounded();
    motor_->fixed_step(input, kWorldFixedStep, terrain_.movement_guard());
    const auto current = position();
    const auto travel = current - previous;
    if (!entities_.setPosition(player_, current))
        throw std::logic_error("World player lost its simulation handle");
    camera_.advance(travel, wasGrounded, grounded(), input, motor_->velocity().y, kWorldFixedStep);
    terrain_.update_observer(cell_at(motor_->position()));
    ++tick_;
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
    if (!terrain_.resident(column))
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
    const auto stats = terrain_.stats();
    if (stats.loaded_columns == plantLoads_ && stats.retired_columns == plantRetires_)
        return;

    // Retire first so pool capacity is bounded, including on teleports. Handles
    // are transient; the absolute root identifies the same plant on return.
    for (auto it = wild_.begin(); it != wild_.end();) {
        if (terrain_.resident(it->first)) {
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
        auto &live = wild_[column];
        live.reserve(definitions.size());
        for (const auto &plant : definitions)
            live.push_back({plant, entities_.spawn({plant_feet(plant.root), kWorldPlantTag})});
    }
    plantLoads_ = stats.loaded_columns;
    plantRetires_ = stats.retired_columns;
}

void WorldPlay::refresh_garden() {
    plotVisible_ = plot_visible();
    if (plotVisible_)
        garden_.advanceTo(tick_);
}

void WorldPlay::refresh_figures() {
    figures_.clear();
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
        if (figure.gardenHalf)
            detail = "Stage " + std::to_string(figure.stage) +
                     (watered_[*figure.gardenHalf] ? "  Watered" : "  E to water");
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

} // namespace birch
