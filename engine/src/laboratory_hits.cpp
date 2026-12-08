#include "birch/world_play.hpp"

#include <algorithm>
#include <cmath>

namespace birch {
namespace {

constexpr float range = 5.15F;
constexpr float speed = 4.4F;
constexpr Vec3 plateHalf{.075F, .32F, .38F};
constexpr Vec3 buttonHalf{.22F, .20F, .23F};
constexpr Vec3 markerHalf{.065F, .065F, .065F}; // visual; the collision profile is a point
constexpr Vec3 direction{-1.F, 0.F, 0.F};

constexpr Aabb box_at(Vec3 p, Vec3 half) { return {p - half, p + half}; }

Vec3 plate_position(std::size_t index, GrowthTick tick) {
    Vec3 plate = kLaboratoryHitLane.plates[index];
    // Motion is continuous across the repeat boundary, and sampled on simulation ticks.
    if (index == 1)
        plate.z += .55F * std::sin(static_cast<float>(tick % 240U) * .02617994F);
    return plate;
}

} // namespace

void WorldPlay::install_lab_hits() {
    labHits_.emplace();
    auto &lane = *labHits_;
    for (std::size_t i = 0; i < lane.buttons.size(); ++i) {
        lane.buttons[i] = entities_.spawn({kLaboratoryHitLane.buttons[i]});
        lane.plates[i] = entities_.spawn({plate_position(i, tick_)});
    }
}

std::optional<LabHitSnapshot> WorldPlay::lab_hit_snapshot() const noexcept {
    return labHits_ ? labHits_->last : std::nullopt;
}

bool WorldPlay::start_lab_hit(EntityHandle button) {
    if (!labHits_ || !entities_.alive(button))
        return false;
    auto &lane = *labHits_;
    const auto it = std::ranges::find(lane.buttons, button);
    if (it == lane.buttons.end())
        return false;
    const auto mode = static_cast<std::size_t>(it - lane.buttons.begin());
    // Local edge-triggered controls admit one action at a time. An occupied
    // slot does not consume an ID or generate a second contact.
    if (lane.active)
        return true;
    const Vec3 p = kLaboratoryHitLane.origins[mode];
    if (mode == 1) {
        try {
            lane.active.emplace(LabTravel{entities_.spawn({p}), p, range, lane.sequence + 1});
        } catch (const std::length_error &) {
            return true;
        }
        ++lane.sequence;
    } else {
        ++lane.sequence;
        finish_lab_hit(cast_lab_hit(p, p + direction * range, HitTime::snapshot, {}),
                       lane.sequence, false);
    }
    return true;
}

PointHit WorldPlay::cast_lab_hit(Vec3 start, Vec3 end, HitTime time, EntityHandle marker,
                                 float intervalFraction) const {
    const auto &lane = *labHits_;
    std::array<HitBox, 3> boxes{};
    std::size_t n = 0;
    for (std::size_t i = 0; i < lane.plates.size(); ++i) {
        if (!entities_.alive(lane.plates[i]))
            continue;
        const auto before = plate_position(i, tick_);
        const auto after = plate_position(i, tick_ + 1);
        boxes[n++] = {lane.plates[i], 0, box_at(before, plateHalf), (after - before) * intervalFraction, false};
    }
    if (partition_ && entities_.alive(partition_->panel))
        boxes[n++] = {partition_->panel, 0, partition_->solid->bounds(), {}, true};
    const auto travel = end - start;
    const std::array exclude{player_, marker};
    return cast_point(start, end, time, terrain_.solid_ray(start, travel, std::sqrt(lengthSquared(travel))),
                      std::span{boxes}.first(n), exclude);
}

void WorldPlay::finish_lab_hit(PointHit result, std::uint64_t action, bool traveling) {
    auto &lane = *labHits_;
    lane.last = LabHitSnapshot{action, tick_, traveling, result};
    lane.feedbackUntil = tick_ + 108;
    // The target light is Lab policy, based on confirmed contact with a live
    // scoring region. Neither the query nor draw code applies consequences.
    if (result.status == HitStatus::target && result.entity && entities_.alive(*result.entity)) {
        const auto plate = std::ranges::find(lane.plates, *result.entity);
        if (plate != lane.plates.end())
            lane.litUntil[static_cast<std::size_t>(plate - lane.plates.begin())] = lane.feedbackUntil;
    }
}

void WorldPlay::step_lab_hits() {
    if (!labHits_)
        return;
    auto &lane = *labHits_;
    if (lane.active) {
        const auto previous = lane.active->position;
        const auto distance = std::min(lane.active->remaining, speed * kWorldFixedStep);
        const auto next = previous + direction * distance;
        const auto result = cast_lab_hit(previous, next, HitTime::interval, lane.active->entity,
                                         distance / (speed * kWorldFixedStep));
        lane.active->remaining -= distance;
        if (result.status != HitStatus::clear || lane.active->remaining <= 0.F) {
            finish_lab_hit(result, lane.active->action, true);
            entities_.destroy(lane.active->entity);
            lane.active.reset();
        } else {
            lane.active->position = next;
            entities_.setPosition(lane.active->entity, next);
        }
    }
    for (std::size_t i = 0; i < lane.plates.size(); ++i)
        entities_.setPosition(lane.plates[i], plate_position(i, tick_ + 1));
}

void WorldPlay::append_lab_hit_figures() {
    if (!labHits_)
        return;
    const auto &lane = *labHits_;
    const auto append = [&](Aabb bounds, Color color, std::string_view name, std::optional<EntityHandle> entity) {
        const auto mid = (bounds.min + bounds.max) * .5F;
        const CellCoord cell{static_cast<std::int64_t>(std::floor(mid.x / kWorldVoxelSize)),
                             static_cast<std::int64_t>(std::floor(mid.y / kWorldVoxelSize)),
                             static_cast<std::int64_t>(std::floor(mid.z / kWorldVoxelSize))};
        if (terrain_.resident(columnOf(cell)))
            figures_.push_back({bounds, color, name, 0, {}, entity, {}, Animal::human, {}, 0.F, false, true});
    };
    for (std::size_t i = 0; i < lane.buttons.size(); ++i) {
        append(box_at(kLaboratoryHitLane.buttons[i], buttonHalf),
               i == 0 ? Color{.30F, .79F, .99F, 1.F} : Color{1.F, .63F, .22F, 1.F},
               i == 0 ? "Instant pulse" : "Traveling marker", lane.buttons[i]);
        const auto *entity = entities_.get(lane.plates[i]);
        if (entity)
            append(box_at(entity->position, plateHalf),
                   tick_ < lane.litUntil[i] ? Color{.42F, 1.F, .35F, 1.F} : Color{.55F, .66F, .68F, 1.F},
                   i == 0 ? "Fixed scoring plate" : "Moving scoring plate", lane.plates[i]);
    }
    if (lane.active)
        append(box_at(lane.active->position, markerHalf), {1.F, .72F, .23F, 1.F}, {}, {});
    if (lane.last && !lane.last->item && tick_ < lane.feedbackUntil &&
        (lane.last->result.status == HitStatus::target || lane.last->result.status == HitStatus::blocked)) {
        const auto &last = *lane.last;
        const auto impact = last.result.point - direction * .025F;
        append(box_at(impact, {.045F, .11F, .11F}),
               last.result.status == HitStatus::target ? Color{.5F, 1.F, .42F, 1.F} :
                                                         Color{1.F, .31F, .22F, 1.F}, {}, {});
        if (!last.traveling && tick_ + 94 < lane.feedbackUntil) {
            const auto origin = kLaboratoryHitLane.origins[0];
            append({{impact.x, origin.y - .017F, origin.z - .017F},
                    {origin.x, origin.y + .017F, origin.z + .017F}}, {.31F, .88F, 1.F, 1.F}, {}, {});
        }
    }
}

} // namespace birch
