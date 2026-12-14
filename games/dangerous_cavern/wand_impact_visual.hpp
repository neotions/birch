#pragma once

#include "../../app/projectile_visual.hpp"
#include "dungeon_items.hpp"

namespace dangerous_cavern {

// One short visual per physical contact, never on a miss or terrain-streaming stall.
class WandImpacts {
  public:
    void observe(const birch::PointHit &hit, birch::Vec3 incoming, birch::Color tint,
                 birch::GrowthTick tick) noexcept {
        if ((hit.status != birch::HitStatus::target && hit.status != birch::HitStatus::blocked) ||
            !birch::finite(hit.point))
            return;
        bursts_[next_] = Burst{hit.point - birch::normalized(incoming) * .17F, tint, tick};
        next_ = (next_ + 1U) % bursts_.size();
    }

    [[nodiscard]] std::optional<birch::PointLight> draw(
        birch::DrawList &opaque, birch::DrawList &translucent, birch::Vec3 eye,
        birch::GrowthTick tick, float subTick) const {
        using namespace birch;
        constexpr std::array<Vec3, 9> scatter{{
            {.91F,.26F,.22F}, {-.81F,.43F,.33F}, {.26F,.50F,-.83F},
            {-.39F,.65F,-.61F}, {-.24F,.18F,.92F}, {.49F,.82F,.21F},
            {.13F,.96F,-.14F}, {-.66F,.67F,.27F}, {.66F,.29F,-.65F}}};
        constexpr float duration = .29F;
        std::optional<PointLight> light;
        float best = 0.F;
        for (const auto &entry : bursts_) {
            if (!entry || tick < entry->tick)
                continue;
            const auto &b = *entry;
            const auto t = (static_cast<float>(tick - b.tick) + subTick) * kWorldFixedStep / duration;
            if (t >= 1.F)
                continue;
            const auto distance = length(eye - b.center);
            const auto near = std::clamp((distance - .32F) / .50F, 0.F, 1.F);
            if (near <= 0.F)
                continue;
            const auto fade = 1.F - t;
            const auto flare = fade * (.65F + .35F * std::min(1.F,t * 5.F)) * near;
            app::draw_world_projectile(opaque, translucent, b.center, b.tint, eye, flare);
            for (std::size_t i = 0; i < scatter.size(); ++i) {
                const auto scale = .84F + .09F * static_cast<float>(i % 4U);
                const auto offset = scatter[i] * ((.07F + .57F * t) * scale) + Vec3{0.F,-.20F*t*t,0.F};
                const auto size = Vec3{1.F,1.22F,1.F} * (.075F * scale * fade * near);
                const auto first = opaque.vertices.size();
                const auto hot = .34F + .09F * static_cast<float>(i % 4U);
                const auto brightness = .58F + .42F * fade;
                // Impact tints are lossless on the wire. Only the prismatic
                // palette splits its core into violet and cyan sparks.
                const bool prism = b.tint.r == magicWand.accent.r && b.tint.g == magicWand.accent.g &&
                                   b.tint.b == magicWand.accent.b;
                const auto tint = prism ? birch_demo::prismColors[i % birch_demo::prismColors.size()] : b.tint;
                const float white = prism ? .12F : hot;
                opaque.box(b.center + offset - size * .5F, size,
                    {std::lerp(tint.r,1.F,white)*brightness,std::lerp(tint.g,1.F,white)*brightness,
                     std::lerp(tint.b,1.F,white)*brightness,1.F});
                for (auto n = first; n < opaque.vertices.size(); ++n)
                    opaque.vertices[n].normal = kEmissiveWorldNormal;
            }
            const auto strength = fade * fade * near;
            const auto score = strength / (3.F + distance * distance);
            if (score > best) {
                best = score;
                light = PointLight{b.center, 2.55F, Vec3{b.tint.r,b.tint.g,b.tint.b} * (2.7F * strength)};
            }
        }
        return light;
    }

  private:
    struct Burst { birch::Vec3 center; birch::Color tint; birch::GrowthTick tick; };
    std::array<std::optional<Burst>, 12> bursts_{};
    std::size_t next_{};
};
} // namespace dangerous_cavern
