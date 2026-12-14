#pragma once

#include "class_equipment.hpp"
#include "../../app/projectile_visual.hpp"
#include "birch/render.hpp"
#include "birch/ui_components.hpp"

#include <limits>
#include <numbers>

namespace dangerous_cavern {

inline void glowing_equipment_box(birch::DrawList &draw, birch::Vec3 center, birch::Vec3 size,
                                  birch::Color color) {
    const auto first = draw.vertices.size();
    draw.box(center - size * .5F, size, color);
    for (auto &vertex : std::span{draw.vertices}.subspan(first))
        vertex.normal = birch::kEmissiveWorldNormal;
}

inline bool draw_equipment_projectile(birch::DrawList &scene, const birch::GameProjectileView &shot,
                                     double tick) {
    using namespace birch;
    const auto kind = equipment_projectile_kind(shot.visualTag);
    // Flux uses the same core, corona and near-camera fade as a wand bolt.
    if (!kind || *kind == Discipline::magic)
        return false;
    const auto p = shot.position;
    const auto centered = [&](Vec3 offset, Vec3 size, Color color) {
        scene.box(p + offset - size * .5F, size, color);
    };
    const auto pulse = static_cast<float>(tick * .3);
    if (*kind == Discipline::ranged) {
        constexpr Color midnight{.067F, .105F, .225F, 1.F};
        constexpr Color blue{.13F, .24F, .43F, 1.F};
        // Crossed steps of solid blocks give the Ranger's bomb a rounded profile.
        centered({}, {.35F, .24F, .35F}, midnight);
        centered({0.F, .15F, 0.F}, {.23F, .095F, .23F}, blue);
        centered({0.F, -.15F, 0.F}, {.23F, .095F, .23F}, midnight);
        centered({0.F, .213F, 0.F}, {.116F, .072F, .116F}, {.62F, .44F, .22F, 1.F});
        glowing_equipment_box(scene, p + Vec3{.017F, .274F, .011F}, {.054F, .070F, .054F},
                               {1.F, .83F, .34F, 1.F});
        for (int i = 0; i < 3; ++i) {
            const float t = pulse + static_cast<float>(i) * 2.1F;
            const auto at = p + Vec3{.057F * std::cos(t), .27F + .04F * i, .057F * std::sin(t)};
            glowing_equipment_box(scene, at, {.025F, .025F, .025F}, {1.F, .62F, .15F, 1.F});
        }
    } else {
        centered({}, {.28F, .32F, .28F}, {.29F, .34F, .40F, 1.F});
        centered({}, {.35F, .12F, .35F}, {.46F, .46F, .47F, 1.F});
        glowing_equipment_box(scene, p + Vec3{0.F, .16F, 0.F}, {.14F, .06F, .14F}, {.99F, .85F, .46F, 1.F});
    }
    return true;
}

inline void draw_equipment_ring(birch::DrawList &air, birch::Vec3 center, float radius,
                                birch::Color color, const birch::WorldPlay *floor = nullptr) {
    using namespace birch;
    constexpr int dots = 32;
    for (int i = 0; i < dots; ++i) {
        const float angle = static_cast<float>(i) * 2.F * std::numbers::pi_v<float> / dots;
        const auto offset = Vec3{std::cos(angle) * radius, 0.F, std::sin(angle) * radius};
        auto p = center + offset + Vec3{0.F, .06F, 0.F};
        if (floor) {
            // Follow steps in the local floor. Leave gaps at walls, drops
            // and unstreamed cells rather than painting through the scenery.
            const auto start = center + Vec3{0.F, .55F, 0.F};
            const auto across = floor->terrain().solid_ray(start, offset, radius);
            if (across.status != QueryStatus::complete || across.hit)
                continue;
            const auto down = floor->terrain().solid_ray(start + offset, {0.F,-1.F,0.F}, 1.2F);
            if (down.status != QueryStatus::complete || !down.hit || down.hit->normal.y <= .5F)
                continue;
            p = down.hit->point + Vec3{0.F, .05F, 0.F};
        }
        const float side = i % 4 == 0 ? .14F : .085F;
        glowing_equipment_box(air, p, {side, .045F, side}, color);
    }
}

inline std::optional<birch::Color> draw_equipment_preview(
    birch::DrawList &air, const birch::WorldPlay &world, Discipline kind, birch::Vec3 eye,
    birch::Vec3 direction, std::span<const birch::HitBox> enemies, birch::EntityHandle caster) {
    using namespace birch;
    const auto velocity = normalized(direction) * equipmentSpeed;
    const auto hit = trace_class_equipment(world, eye, velocity, equipment_flight_time(velocity), enemies, caster);
    if (const auto center = equipment_landing(world, kind, hit)) {
        auto ink = class_equipment(kind).color;
        ink.a = .74F;
        draw_equipment_ring(air, *center, class_equipment(kind).radius, ink,
                            kind == Discipline::magic ? &world : nullptr);
        glowing_equipment_box(air, *center + Vec3{0.F, .09F, 0.F}, {.12F, .09F, .12F}, ink);
        return ink;
    }
    return Color{.59F, .59F, .64F, .76F};
}

// The replicated age is the sole clock. Replaying a snapshot is visual only.
inline float draw_flux_bomb(birch::DrawList &scene, birch::DrawList &air, const birch::WorldPlay &world,
                            birch::Vec3 eye, birch::Vec3 p, float age) {
    using namespace birch;
    constexpr auto spec = class_equipment(Discipline::magic);
    const auto orb = p + Vec3{0.F, .24F, 0.F};
    auto ink = spec.color;
    if (age < fluxChargeTicks) {
        const float t = age / fluxChargeTicks;
        const float gather = t * t * t;
        app::draw_world_projectile(scene, air, orb, ink, eye, .88F + .12F * t);
        // A stepped glass shell catches the violet light around the hot core.
        const float size = .19F + .09F * gather;
        ink.a = .32F;
        for (const auto axis : {Vec3{1.F,.62F,.62F}, Vec3{.62F,1.F,.62F}, Vec3{.62F,.62F,1.F}})
            glowing_equipment_box(air, orb, axis * size, ink);
        ink.a = .85F;
        draw_equipment_ring(air, p, spec.radius * (1.F - .92F * gather), ink, &world);
        return .83F + 1.3F * gather;
    }
    const float t = (age - fluxChargeTicks) / equipmentBurstTicks;
    const float fade = 1.F - t, spread = 1.F - fade * fade;
    if (t < .28F)
        app::draw_world_projectile(scene, air, orb, ink, eye, 1.F - t / .28F);
    ink.a = fade * fade;
    draw_equipment_ring(air, p, spec.radius * (.08F + .92F * spread), ink, &world);
    for (int i = 0; i < 24; ++i) {
        const float angle = 2.4F * static_cast<float>(i);
        const float reach = spec.radius * (.04F + spread * (.48F + .12F * static_cast<float>(i % 5)));
        const float lift = t * (1.9F + .4F * static_cast<float>(i % 4) - 2.2F * t);
        const auto delta = Vec3{std::cos(angle) * reach, lift, std::sin(angle) * reach};
        const auto ray = world.terrain().solid_ray(orb, delta, length(delta));
        if (ray.status != QueryStatus::complete || ray.hit)
            continue;
        const auto color = i % 3 ? Color{.95F, .83F, 1.F, fade} : ink;
        const float side = (.075F + .017F * static_cast<float>(i % 4)) * fade;
        glowing_equipment_box(air, orb + delta, {side, side, side}, color);
    }
    return 3.8F * fade * fade;
}

inline void draw_equipment_effects(birch::DrawList &scene, birch::DrawList &air, birch::Vec3 eye,
                                   std::span<const EquipmentEffectView> effects, double elapsedTicks,
                                   std::optional<birch::PointLight> &light, const birch::WorldPlay &world) {
    using namespace birch;
    float nearest = std::numeric_limits<float>::infinity();
    std::optional<PointLight> candidate;
    for (const auto &effect : effects) {
        const float age = static_cast<float>(effect.age + std::max(0.0, elapsedTicks));
        const auto duration = static_cast<float>(equipment_effect_duration(effect.discipline));
        if (age >= duration)
            continue;
        const auto p = effect.point;
        auto ink = class_equipment(effect.discipline).color;
        const auto radius = class_equipment(effect.discipline).radius;
        float brightness = 0.F;
        if (effect.discipline == Discipline::magic) {
            brightness = draw_flux_bomb(scene, air, world, eye, p, age);
        } else {
            const float t = age / duration;
            brightness = (1.F - t) * (1.F - t);
            ink.a = brightness;
            draw_equipment_ring(air, p, radius * std::sqrt(std::min(1.F, .025F + 2.F * t)), ink);
            for (int i = 0; i < 14; ++i) {
                const float angle = static_cast<float>(i) * .449F;
                const float d = radius * (t + .05F) * (.61F + .11F * static_cast<float>(i % 4));
                const float h = (.64F + .09F * static_cast<float>(i % 5)) * (t - .72F * t * t);
                const float side = .15F * (1.F - t);
                glowing_equipment_box(air, p + Vec3{std::cos(angle) * d, .1F + h, std::sin(angle) * d},
                                      {side, side, side}, ink);
            }
        }
        const float distance = lengthSquared(eye - p);
        if (distance < nearest) {
            candidate = PointLight{p + Vec3{0.F, .48F, 0.F}, radius * 1.3F,
                                    Vec3{ink.r, ink.g, ink.b} * brightness};
            nearest = distance;
        }
    }
    if (!light)
        light = candidate;
}

inline void draw_equipment_badge(birch::DrawList &draw, birch::ui::Viewport viewport,
                                 const birch::ui::ActionBar &bar, float bottom,
                                 ClassEquipmentBagView item, float remainingTicks, bool aiming,
                                 const std::optional<birch::Vec3> &pointer) {
    using namespace birch::ui;
    auto origin = AbilityBadge::beside_action_bar(viewport, bar, bottom);
    if (!origin)
        return;
    constexpr float gap = 5.F;
    if (origin->x + 2.F * AbilityBadge::width + gap <= viewport.width)
        origin->x += AbilityBadge::width + gap;
    else
        origin->y -= AbilityBadge::height + gap;
    const auto &spec = class_equipment(item.discipline);
    const auto keyLabel = item.unlocked ? "(" + std::string(item.key) + ")" : "Lv 5";
    AbilityBadge{.activeInk = spec.color}.draw(draw, viewport, origin,
        {class_equipment_icon(item.discipline), keyLabel, spec.name,
         item.unlocked ? spec.detail : "Unlocks at combat level 5.",
         aiming, remainingTicks / static_cast<float>(spec.cooldown), !item.unlocked}, pointer);
}

} // namespace dangerous_cavern
