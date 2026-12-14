#pragma once

#include "class_equipment.hpp"
#include "birch/render.hpp"

namespace dangerous_cavern {

// Dungeon Test only. Keep the coal in world space, independent of the target
// and the currently equipped item. Simulation owns the fuse and damage.
class EmberBursts {
    struct Coal {
        birch::EntityHandle caster;
        birch::Vec3 center;
        birch::GrowthTick due;
        bool spent{};
    };
    std::vector<Coal> coals_;

  public:
    static constexpr auto fuse = birch::kWorldTicksPerSecond;
    static constexpr float radius = 2.5F;
    static constexpr float damage = 10.F;

    void land(birch::EntityHandle caster, const birch::PointHit &hit, birch::Vec3 incoming,
              birch::GrowthTick now) {
        using namespace birch;
        if ((hit.status != HitStatus::target && hit.status != HitStatus::blocked) || !finite(hit.point))
            return;
        const auto outward = hit.voxel ? hit.voxel->normal : normalized(incoming) * -1.F;
        coals_.push_back({caster,hit.point + outward * .035F,now + fuse});
    }

    template<class Detonate>
    void tick(birch::GrowthTick now, Detonate detonate) {
        for (auto &coal : coals_)
            if (!coal.spent && now >= coal.due) {
                coal.spent = true;
                detonate(coal.caster, coal.center);
            }
        std::erase_if(coals_, [now](const auto &coal) { return now >= coal.due + fuse/2; });
    }

    template<class Targets, class Eligible>
    void advance(birch::WorldPlay &world, Targets &targets, Eligible eligible) {
        tick(world.time(), [&](auto caster, auto center) {
            if (world.entity_dead(caster)) return;
            each_equipment_target(world, center, radius, targets(),
                [&](auto target) { return target != caster && eligible(caster,target); },
                [&](auto target) {
                    (void)world.apply_entity_hit(caster,target,birch::Attribute::health,-damage);
                });
        });
    }

    void draw(birch::DrawList &opaque, birch::Vec3 eye, birch::GrowthTick now, float alpha,
              std::optional<birch::PointLight> &light) const {
        using namespace birch;
        float best = 0.F;
        for (const auto &coal : coals_) {
            const auto distance = length(eye-coal.center);
            if (distance < .35F || distance > 46.F) continue;
            const auto first = opaque.vertices.size();
            const auto cube = [&](Vec3 offset, Vec3 size, Color color) {
                opaque.box(coal.center + offset - size*.5F,size,color);
            };
            const float t = (static_cast<float>(now - (coal.due - fuse))+alpha)/fuse;
            const float heat = std::min(t*t*t,1.F);
            const float pulse = .5F+.5F*std::sin(10.F*t + 23.F*t*t);
            const float age = std::clamp((t-1.F)*2.F,0.F,1.F);
            const float fade = 1.F-age;
            const Color core{1.F,.38F+.59F*heat,.08F+.74F*heat*fade,1.F};
            if (!coal.spent) {
                cube({}, Vec3{1.F,1.12F,1.F}*(.108F+.06F*pulse+.04F*heat), core);
                for (unsigned i=0; i<5; ++i) {
                    const float phase = t*2.F + .2F*i;
                    const float a = i*2.4F + t*3.F;
                    cube(Vec3{std::cos(a),.52F,std::sin(a)}*((1.F-phase+std::floor(phase))*.32F),
                         {.025F,.025F,.025F}, {1.F,.58F,.16F,1.F});
                }
            } else {
                const auto scale = (.18F + 1.15F*std::min(1.F, age*6.F))*fade*fade;
                cube({0,.18F,0},Vec3{1.18F,.76F,1.F}*scale,core);
                cube({.09F,.34F,-.08F},Vec3{.82F,.93F,1.04F}*scale,{1.F,.54F,.12F,1.F});
                for (unsigned i=0; i<22; ++i) {
                    const float a = i*2.4F;
                    const auto r = radius * (1.F-fade*fade) * (.51F+.07F*(i%8));
                    cube({std::cos(a)*r,age*(1.82F+.38F*(i%6)-3.6F*age),std::sin(a)*r},
                         Vec3{1.F,1.26F,1.F}*(fade*(.066F+.035F*(i%4))),
                         {.65F+.35F*fade,.13F+.53F*fade,.04F,1.F});
                }
            }
            for (auto i=first; i<opaque.vertices.size(); ++i)
                opaque.vertices[i].normal = kEmissiveWorldNormal;
            const float intensity = coal.spent ? 5.F*fade*fade : .6F+.5F*pulse+heat;
            if (const float score = intensity/(1.F+distance*distance); score > best) {
                best = score;
                light = PointLight{coal.center+Vec3{0,.18F,0},coal.spent ? 4.F : 1.6F,
                                   Vec3{1.F,.34F,.08F}*intensity};
            }
        }
    }
};
} // namespace dangerous_cavern
