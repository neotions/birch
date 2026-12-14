#pragma once

#include "class_equipment_specs.hpp"
#include "level_combat.hpp"

#include <functional>
#include <stdexcept>
#include <vector>

namespace dangerous_cavern {

inline constexpr birch::Vec3 equipmentGravity{0.F, -14.F, 0.F};
inline constexpr float equipmentSpeed = 19.F;

inline std::uint32_t equipment_projectile_tag(Discipline discipline) {
    return equipmentProjectileTag + static_cast<unsigned>(discipline);
}

inline std::optional<Discipline> equipment_projectile_kind(std::uint32_t tag) {
    if (tag <= equipmentProjectileTag || tag > equipmentProjectileTag + classEquipmentSpecs.size())
        return {};
    return static_cast<Discipline>(tag - equipmentProjectileTag);
}

// The preview walks the same tick-sized segments as Birch's projectile. The
// final segment is clipped by distance so pointing down does not extend range.
inline float equipment_flight_time(birch::Vec3 velocity) {
    float distance = 0.F;
    for (unsigned i = 0; i < 2U * second; ++i) {
        const auto segment = velocity * birch::kWorldFixedStep +
                             equipmentGravity * (.5F * birch::kWorldFixedStep * birch::kWorldFixedStep);
        const float stepDistance = birch::length(segment);
        if (distance + stepDistance >= equipmentRange)
            return (static_cast<float>(i) + (equipmentRange - distance) / stepDistance) *
                   birch::kWorldFixedStep;
        distance += stepDistance;
        velocity = velocity + equipmentGravity * birch::kWorldFixedStep;
    }
    return 2.F;
}

inline birch::PointHit trace_class_equipment(const birch::WorldPlay &world, birch::Vec3 from,
                                            birch::Vec3 velocity, float time,
                                            std::span<const birch::HitBox> boxes,
                                            birch::EntityHandle caster) {
    using namespace birch;
    for (unsigned i = 0; time > 0.F && i <= 2U * second; ++i) {
        const float dt = std::min(time, kWorldFixedStep);
        const auto delta = velocity * dt + equipmentGravity * (.5F * dt * dt);
        const auto to = from + delta;
        const std::array exclude{caster};
        const auto hit = cast_point(from, to, HitTime::snapshot,
                                    world.terrain().solid_ray(from, delta, length(delta)), boxes, exclude);
        if (hit.status != HitStatus::clear)
            return hit;
        from = to;
        velocity = velocity + equipmentGravity * dt;
        time -= dt;
    }
    return {HitStatus::clear, 1.F, from};
}

inline bool equipment_contacts(const birch::PointHit &hit) noexcept {
    return hit.status == birch::HitStatus::target ||
           (hit.status == birch::HitStatus::blocked && (hit.voxel || hit.entity));
}

inline std::optional<birch::Vec3> equipment_landing(const birch::WorldPlay &world, Discipline kind,
                                                   const birch::PointHit &hit) {
    using namespace birch;
    if (!equipment_contacts(hit))
        return {};
    const auto point = hit.point + (hit.voxel ? hit.voxel->normal * .035F : Vec3{0.F, .03F, 0.F});
    if (kind != Discipline::magic)
        return point;
    // Start on the contact side. Never lift the probe through a ceiling
    // or push it through a wall to find support on the far side.
    auto probe = hit.voxel ? point : hit.point;
    if (hit.voxel && hit.voxel->normal.y == 0.F) {
        const auto out = hit.voxel->normal;
        const auto clearance = world.terrain().solid_ray(probe, out, .18F);
        if (clearance.status != QueryStatus::complete || clearance.hit)
            return {};
        probe = probe + out * .18F;
    }
    const auto floor = world.terrain().solid_ray(probe, {0.F, -1.F, 0.F}, 2.6F);
    if (floor.status == QueryStatus::complete && floor.hit && floor.hit->normal.y > .5F)
        return floor.hit->point + Vec3{0.F, .035F, 0.F};
    return {};
}

// Enemy hit regions can overlap or include a separate shell. Area effects
// evaluate the body once and use the actual terrain for cover.
template<class Eligible, class Visit>
void each_equipment_target(const birch::WorldPlay &world, birch::Vec3 center, float radius,
                           std::span<const birch::HitBox> boxes, Eligible eligible, Visit visit) {
    using namespace birch;
    std::vector<EntityHandle> affected;
    for (const auto &box : boxes) {
        if (box.blocker || std::ranges::find(affected, box.entity) != affected.end() ||
            !eligible(box.entity) || world.entity_dead(box.entity) ||
            world.entity_health(box.entity).value_or(0.F) <= 0.F)
            continue;
        const auto *body = world.entities().get(box.entity);
        if (!body || lengthSquared(body->position - center) > radius * radius)
            continue;
        const auto aim = (box.start.min + box.start.max) * .5F;
        const auto to = aim - center;
        if (lengthSquared(to) > 1.e-8F) {
            const auto line = world.terrain().solid_ray(center, to, length(to));
            if (line.status != QueryStatus::complete || line.hit)
                continue;
        }
        affected.push_back(box.entity);
        visit(box.entity);
    }
}

class ClassEquipment {
    using Entity = birch::EntityHandle;
    using Tick = birch::GrowthTick;

    struct Effect {
        Entity owner, object;
        Discipline discipline;
        birch::Vec3 center;
        Tick born;
        bool burst{};
    };
    struct Flight {
        Entity owner, projectile;
    };
    std::vector<Effect> effects_;
    std::vector<Flight> flights_;

    static constexpr birch::AbilityId ability_id(Discipline discipline) {
        return {16U + static_cast<unsigned>(discipline)};
    }

    void impact(birch::WorldPlay &world, birch::EntityRegistry &entities, Entity caster, Discipline kind,
                const birch::PointHit &hit, const birch::ProjectileTargets &targets,
                const std::function<bool(Entity, Entity, bool)> &eligible) {
        std::erase_if(flights_, [&](const Flight &flight) { return flight.owner == caster; });
        if (!world.entity_alive(caster) || world.entity_dead(caster))
            return;
        const auto point = equipment_landing(world, kind, hit);
        if (!point || effects_.size() >= maxEquipmentEffects)
            return;
        // Passive entities give these world objects a stable lifetime through
        // rendering and the delayed burst. Damage uses the caster's handle.
        std::optional<Entity> object;
        try {
            object = world.spawn_passive_entity(*point);
        } catch (const std::length_error &) {
            return;
        }
        if (!object)
            return;
        effects_.push_back({caster, *object, kind, *point, world.time() + 1U});
        if (kind == Discipline::magic)
            return;
        const auto &spec = class_equipment(kind);
        const bool stun = kind == Discipline::melee;
        each_equipment_target(world, *point, spec.radius, targets(),
            [&](Entity target) { return eligible(caster, target, stun); },
            [&](Entity target) {
                if (stun)
                    apply_stun(entities, target, world.time(), equipmentStunTicks);
                else
                    (void)entities.applyHit(caster, target, birch::Attribute::health, -spec.damage);
            });
    }

  public:
    using Eligible = std::function<bool(Entity, Entity, bool)>;

    static bool grant(birch::WorldPlay &world, Entity actor, Discipline discipline) {
        const auto id = ability_id(discipline);
        if (!world.has_ability_definition(id) &&
            !world.register_ability({.id = id, .cooldownTicks = class_equipment(discipline).cooldown,
                .eligible = [](const birch::EntityRegistry &entities, Entity subject) {
                    return progression(entities.attribute(subject, birch::Attribute::experience).value_or(0.F))
                               .level >= classEquipmentLevel;
                }}))
            return false;
        return world.grant_ability(actor, id);
    }

    static std::uint16_t remaining(const birch::WorldPlay &world, Entity actor, Discipline discipline) {
        const auto status = world.ability_status(actor, ability_id(discipline));
        return status ? static_cast<std::uint16_t>(std::min<Tick>(status->remainingTicks, maxEquipmentCooldown)) : 0U;
    }

    bool cast(birch::WorldPlay &world, Entity caster, Discipline kind, birch::Vec3 aim,
              birch::ProjectileTargets targets, Eligible eligible) {
        using namespace birch;
        const auto status = world.ability_status(caster, ability_id(kind));
        const auto eye = world.actor_eye(caster);
        const auto direction = normalized(aim);
        if (!world.ready() || !eye || !finite(direction) || lengthSquared(direction) < .5F ||
            !status || status->remainingTicks || combat_level(world, caster) < classEquipmentLevel ||
            world.mounted_on(caster) ||
            std::ranges::any_of(flights_, [=](const Flight &flight) { return flight.owner == caster; }))
            return false;
        const auto velocity = direction * equipmentSpeed;
        const auto lifetime = equipment_flight_time(velocity);
        if (!equipment_landing(world, kind, trace_class_equipment(world, *eye, velocity, lifetime,
                                                                  targets(), caster)))
            return false;
        const auto &spec = class_equipment(kind);
        std::optional<PointLight> light;
        if (kind == Discipline::magic)
            light = PointLight{*eye, 2.4F, {1.1F, .5F, 2.F}};
        const auto launched = world.launch_projectile(
            {.actor = caster, .position = *eye, .velocity = velocity, .acceleration = equipmentGravity,
             .lifetime = lifetime, .color = spec.color, .light = light, .visualTag = equipment_projectile_tag(kind)},
            targets, [this, &world, caster, kind, targets, eligible](const PointHit &hit, EntityRegistry &entities) {
                impact(world, entities, caster, kind, hit, targets, eligible);
            });
        if (!launched)
            return false;
        if (!world.use_ability({caster, ability_id(kind)})) {
            (void)world.cancel_projectile(*launched);
            return false;
        }
        flights_.push_back({caster, *launched});
        return true;
    }

    void step(birch::WorldPlay &world, const birch::ProjectileTargets &targets, const Eligible &eligible) {
        for (auto &effect : effects_) {
            if (effect.discipline != Discipline::magic || !world.entity_alive(effect.owner) ||
                world.entity_dead(effect.owner) || !world.entity_alive(effect.object))
                continue;
            // Resolve against live bodies exactly at the flash. The fading
            // fragments never hit late arrivals or damage the same body again.
            if (effect.burst || world.time() != effect.born + fluxChargeTicks)
                continue;
            effect.burst = true;
            const auto &spec = class_equipment(effect.discipline);
            each_equipment_target(world, effect.center, spec.radius, targets(),
                [&](Entity target) { return eligible(effect.owner, target, false); },
                [&](Entity target) { (void)world.apply_entity_hit(effect.owner, target,
                                                                birch::Attribute::health, -spec.damage); });
        }
        std::erase_if(effects_, [&](const Effect &effect) {
            if (world.entity_alive(effect.owner) && !world.entity_dead(effect.owner) &&
                world.time() - effect.born < equipment_effect_duration(effect.discipline))
                return false;
            (void)world.despawn_game_actor(effect.object);
            return true;
        });
    }

    void cancel(birch::WorldPlay &world, Entity owner) {
        std::erase_if(flights_, [&](const Flight &flight) {
            if (flight.owner != owner)
                return false;
            (void)world.cancel_projectile(flight.projectile);
            return true;
        });
        std::erase_if(effects_, [&](const Effect &effect) {
            if (effect.owner != owner)
                return false;
            (void)world.despawn_game_actor(effect.object);
            return true;
        });
    }

    [[nodiscard]] std::vector<EquipmentEffectView> view(birch::GrowthTick tick) const {
        std::vector<EquipmentEffectView> result;
        for (const auto &effect : effects_)
            if (tick >= effect.born && tick - effect.born < equipment_effect_duration(effect.discipline))
                result.push_back({effect.center, effect.discipline, static_cast<std::uint16_t>(tick - effect.born)});
        return result;
    }
};

} // namespace dangerous_cavern
