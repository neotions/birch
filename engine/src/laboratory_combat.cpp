#include "birch/world_play.hpp"

#include <algorithm>
#include <cmath>
#include <string>

namespace birch {
namespace {

constexpr float fullHealth = 100.F;
constexpr std::size_t blueCellLimit = 128;
constexpr std::array<float, 3> damage{40.F, 15.F, 0.F};
constexpr std::array<std::string_view, 3> itemIds{"lab_marksman", "lab_slingshot", "lab_water_balloon"};
constexpr std::array<std::string_view, 3> dummyNames{"Dummy A", "Dummy B", "Dummy C"};
constexpr Color blue{.13F, .52F, .98F, 1.F};
constexpr Color neutral{.66F, .70F, .73F, 1.F};
constexpr Color dark{.25F, .31F, .37F, 1.F};
constexpr Color sand{.91F, .66F, .31F, 1.F};
constexpr Vec3 bodyHalf{.15F, .42F, .29F};
constexpr Vec3 headHalf{.13F, .16F, .14F};
constexpr Vec3 headOffset{0.F, 1.73F, 0.F};
constexpr Vec3 buttonHalf{.135F, .10F, .17F};
constexpr Aabb box_at(Vec3 p, Vec3 half) { return {p - half, p + half}; }

CellCoord voxel_at(Vec3 p) {
    return {static_cast<std::int64_t>(std::floor(p.x / kWorldVoxelSize)),
            static_cast<std::int64_t>(std::floor(p.y / kWorldVoxelSize)),
            static_cast<std::int64_t>(std::floor(p.z / kWorldVoxelSize))};
}

} // namespace

void WorldPlay::install_lab_combat() {
    labCombat_.emplace();
    auto &room = *labCombat_;
    room.blueCells.reserve(blueCellLimit);
    for (std::size_t i = 0; i < room.dummies.size(); ++i) {
        const auto feet = kLaboratoryCombat.dummies[i];
        room.items[i] = entities_.spawn({kLaboratoryCombat.viewer});
        room.dummies[i] = entities_.spawn({feet});
        room.buttons[i] = entities_.spawn({feet + kLabDummyReset});
        entities_.attachHealth(room.dummies[i], {0.F, fullHealth, fullHealth});
        entities_.attachAttribute(room.dummies[i], Attribute::wet, {0.F, 1.F, 0.F});
    }
    gameplayRules_.onInteraction([this](const EntityRegistry &, const EntityInteracted &fact,
                                        GameplayRules::Commands &commands) {
        if (is_lab_reset(fact.target))
            commands.emplace_back([this, button = fact.target](EntityRegistry &) { reset_lab_dummy(button); });
    });
}

std::optional<ItemUseRequest> WorldPlay::lab_combat_use(LabCombatItem item, Vec3 aim) const noexcept {
    if (!labCombat_ || player_dead() || static_cast<std::size_t>(item) >= labCombat_->items.size())
        return {};
    return ItemUseRequest{labCombat_->items[static_cast<std::size_t>(item)], aim};
}

std::optional<LabDummySnapshot> WorldPlay::lab_dummy(std::size_t index) const {
    if (!labCombat_ || index >= labCombat_->dummies.size())
        return {};
    const auto entity = labCombat_->dummies[index];
    const auto health = entities_.health(entity);
    const auto wet = entities_.attribute(entity, Attribute::wet, tick_);
    if (!health || !wet)
        return {};
    return LabDummySnapshot{entity, *health, *wet};
}

bool WorldPlay::lab_blue_cell(CellCoord cell) const {
    if (!labCombat_)
        return false;
    const auto read = terrain_.read_terrain(cell);
    return read.status == CellStatus::resident &&
        std::ranges::any_of(labCombat_->blueCells, [&](const RayHit &hit) {
            return hit.cell == cell && hit.material == read.material;
        });
}

bool WorldPlay::is_lab_reset(EntityHandle entity) const {
    return labCombat_ && std::ranges::find(labCombat_->buttons, entity) != labCombat_->buttons.end();
}

bool WorldPlay::reset_lab_dummy(EntityHandle button) {
    if (!labCombat_)
        return false;
    const auto &room = *labCombat_;
    const auto it = std::ranges::find(room.buttons, button);
    if (it == room.buttons.end())
        return false;
    const auto entity = room.dummies[static_cast<std::size_t>(it - room.buttons.begin())];
    entities_.changeHealth(entity, fullHealth);
    entities_.changeAttribute(entity, Attribute::wet, -1.F);
    return true;
}

void WorldPlay::reset_lab_combat() {
    if (!labCombat_)
        return;
    auto &room = *labCombat_;
    if (room.active)
        entities_.destroy(room.active->entity);
    room.active.reset();
    room.blueCells.clear();
    for (auto button : room.buttons)
        reset_lab_dummy(button);
}

std::string WorldPlay::lab_combat_detail(EntityHandle entity) const {
    if (!labCombat_)
        return {};
    if (is_lab_reset(entity))
        return "F / X to restore Health and clear Wet";
    const auto it = std::ranges::find(labCombat_->dummies, entity);
    if (it == labCombat_->dummies.end())
        return {};
    const auto status = lab_dummy(static_cast<std::size_t>(it - labCombat_->dummies.begin()));
    if (!status)
        return {};
    return "Health " + std::to_string(static_cast<int>(status->health)) + "/100  |  Wet " +
           (status->wet > 0.F ? "Yes" : "No");
}

bool WorldPlay::use_lab_combat(ItemUseRequest request) {
    if (!labCombat_)
        return false;
    auto &room = *labCombat_;
    const auto found = std::ranges::find(room.items, request.item);
    if (found == room.items.end())
        return false;
    if (!request.aim || !entities_.alive(request.item))
        return true;
    const auto square = lengthSquared(*request.aim);
    if (!std::isfinite(square) || square < 1.e-8F)
        return true;
    const auto i = static_cast<std::size_t>(found - room.items.begin());
    const auto kind = static_cast<LabCombatItem>(i);
    if (kind != LabCombatItem::marksman && room.active)
        return true;
    const auto start = eye();
    const auto direction = *request.aim * (1.F / std::sqrt(square));
    if (kind == LabCombatItem::marksman) {
        entities_.recordItemUsed(player_, request.item, itemIds[i]);
        finish_lab_combat(cast_lab_combat(start, start + direction * 24.F, HitTime::snapshot),
                          kind, ++labHits_->sequence);
    } else {
        const auto speed = kind == LabCombatItem::slingshot ? 14.F : 5.F;
        const auto lift = kind == LabCombatItem::slingshot ? 0.F : 3.4F;
        try {
            const auto marker = entities_.spawn({start});
            room.active.emplace(LabProjectile{marker, kind, start, direction * speed + Vec3{0.F, lift, 0.F},
                                              2.25F, ++labHits_->sequence});
        } catch (const std::length_error &) {
            return true;
        }
        entities_.recordItemUsed(player_, request.item, itemIds[i]);
    }
    return true;
}

PointHit WorldPlay::cast_lab_combat(Vec3 start, Vec3 end, HitTime time, EntityHandle marker) const {
    std::array<HitBox, 7> boxes{};
    std::size_t count = 0;
    for (const auto handle : labCombat_->dummies) {
        if (const auto *dummy = entities_.get(handle)) {
            boxes[count++] = {handle, 0, box_at(dummy->position + kLabDummyAim, bodyHalf), {}, false};
            boxes[count++] = {handle, 1, box_at(dummy->position + headOffset, headHalf), {}, false};
        }
    }
    if (partition_ && entities_.alive(partition_->panel))
        boxes[count++] = {partition_->panel, 0, partition_->solid->bounds(), {}, true};
    const auto travel = end - start;
    const std::array exclude{player_, marker};
    return cast_point(start, end, time, terrain_.solid_ray(start, travel, std::sqrt(lengthSquared(travel))),
                      std::span{boxes}.first(count), exclude);
}

void WorldPlay::finish_lab_combat(PointHit result, LabCombatItem kind, std::uint64_t action) {
    labHits_->last = LabHitSnapshot{action, tick_, kind != LabCombatItem::marksman, result, kind};
    if (result.status == HitStatus::target && result.entity && entities_.alive(*result.entity)) {
        if (kind == LabCombatItem::balloon)
            entities_.applyHit(player_, *result.entity, Attribute::wet, 1.F);
        else
            entities_.applyHit(player_, *result.entity, Attribute::health, -damage[static_cast<std::size_t>(kind)]);
    }
    if (kind != LabCombatItem::balloon || result.status != HitStatus::blocked || !result.voxel)
        return;
    auto &cells = labCombat_->blueCells;
    const auto existing = std::ranges::find(cells, result.voxel->cell, &RayHit::cell);
    if (existing != cells.end())
        *existing = *result.voxel;
    else {
        if (cells.size() == blueCellLimit)
            cells.erase(cells.begin());
        cells.push_back(*result.voxel);
    }
}

void WorldPlay::step_lab_combat() {
    if (!labCombat_)
        return;
    auto &active = labCombat_->active;
    if (!active)
        return;
    auto &shot = *active;
    const auto step = std::min(shot.timeLeft, kWorldFixedStep);
    const Vec3 gravity{0.F, shot.item == LabCombatItem::balloon ? -7.5F : -.35F, 0.F};
    const auto next = shot.position + shot.velocity * step + gravity * (.5F * step * step);
    const auto hit = cast_lab_combat(shot.position, next, HitTime::interval, shot.entity);
    shot.timeLeft -= step;
    if (hit.status != HitStatus::clear || shot.timeLeft <= 0.F) {
        finish_lab_combat(hit, shot.item, shot.action);
        entities_.destroy(shot.entity);
        active.reset();
    } else {
        shot.position = next;
        shot.velocity = shot.velocity + gravity * step;
        entities_.setPosition(shot.entity, next);
    }
}

void WorldPlay::append_lab_combat_figures() {
    if (!labCombat_)
        return;
    const auto &room = *labCombat_;
    const auto append = [&](Aabb bounds, Color color, std::string_view name = {},
                            std::optional<EntityHandle> entity = {}) {
        const auto mid = (bounds.min + bounds.max) * .5F;
        if (terrain_.resident(columnOf(voxel_at(mid))))
            figures_.push_back({bounds, color, name, 0, {}, entity, {}, Animal::human, {}, 0.F, false, true});
    };
    for (std::size_t i = 0; i < room.dummies.size(); ++i) {
        const auto *dummy = entities_.get(room.dummies[i]);
        const auto status = lab_dummy(i);
        if (!dummy || !status)
            continue;
        const auto p = dummy->position;
        const auto color = status->wet > 0.F ? blue : status->health > 0.F ? neutral : dark;
        append(box_at(p + kLabDummyAim, bodyHalf), color, dummyNames[i], status->entity);
        append(box_at(p + headOffset, headHalf), color, dummyNames[i], status->entity);
        append(box_at(p + Vec3{.04F, .48F, 0.F}, {.09F, .31F, .08F}), dark);
        append(box_at(p + Vec3{.06F, .08F, 0.F}, {.26F, .08F, .32F}), dark);
        append(box_at(p + Vec3{.155F, 1.22F, 0.F}, {.015F, .095F, .095F}), sand);
        const auto reset = p + kLabDummyReset;
        append(box_at(reset, buttonHalf), sand, "Reset dummy", room.buttons[i]);
        constexpr float halfBar = .28F;
        append(box_at(p + Vec3{.16F, 1.96F, 0.F}, {.02F, .036F, halfBar}), dark);
        const auto halfFill = halfBar * status->health / fullHealth;
        if (halfFill > 0.F)
            append(box_at(p + Vec3{.189F, 1.96F, -halfBar + halfFill}, {.015F, .027F, halfFill}),
                   {.42F, .93F, .50F, 1.F});
    }
    for (const auto &hit : room.blueCells) {
        const auto read = terrain_.read_terrain(hit.cell);
        if (read.status != CellStatus::resident || read.material != hit.material)
            continue;
        constexpr float pad = .0008F; // overpaint the resident voxel, not its collision or material.
        const auto [x, y, z] = hit.cell;
        const Vec3 low{static_cast<float>(x) * kWorldVoxelSize, static_cast<float>(y) * kWorldVoxelSize,
                       static_cast<float>(z) * kWorldVoxelSize};
        append({low - Vec3{pad, pad, pad}, low + Vec3{1.F, 1.F, 1.F} * (kWorldVoxelSize + pad)}, blue);
    }
    if (room.active) {
        const auto &shot = *room.active;
        const float radius = shot.item == LabCombatItem::balloon ? .105F : .045F;
        append(box_at(shot.position, {radius, radius, radius}),
               shot.item == LabCombatItem::balloon ? blue : sand);
    }
}

} // namespace birch
