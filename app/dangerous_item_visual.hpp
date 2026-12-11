#pragma once

#include "../games/shared/dangerous/dangerous_items.hpp"
#include "birch/render.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <span>

namespace birch::app {
namespace dangerous_item_visual {
using birch_demo::DangerousItem;

struct Part { Vec3 center, size; Color cold, hot = cold; };
inline constexpr Color iron{.42F,.51F,.62F,1.F}, edge{.76F,.84F,.92F,1.F},
                       brass{.70F,.54F,.30F,1.F}, linen{.32F,.26F,.22F,1.F},
                       wood{.27F,.17F,.13F,1.F}, charred{.22F,.19F,.19F,1.F};
inline constexpr std::array wand{
    Part{{0,.105F,0},{.049F,.27F,.046F},wood},
    Part{{0,.21F,0},{.057F,.04F,.054F},brass},
    Part{{0,.315F,0},{.032F,.21F,.036F},{.34F,.22F,.38F,1.F},{.57F,.36F,.80F,1.F}},
    Part{{0,.413F,0},{.077F,.038F,.061F},{.26F,.13F,.39F,1.F},{.83F,.53F,.98F,1.F}},
    Part{{0,.451F,0},{.045F,.054F,.044F},{.48F,.27F,.71F,1.F},{1.F,.96F,1.F,1.F}},
    Part{{0,.488F,0},{.024F,.023F,.022F},{.42F,.24F,.64F,1.F},{.98F,.88F,1.F,1.F}},
};
inline constexpr std::array sword{
    Part{{0,-.026F,0},{.080F,.040F,.062F},brass},
    Part{{0,.045F,0},{.050F,.125F,.050F},linen},
    Part{{0,.116F,0},{.21F,.042F,.065F},brass},
    Part{{0,.335F,0},{.096F,.42F,.035F},iron,{.80F,.52F,.26F,1.F}},
    Part{{-.052F,.32F,0},{.014F,.38F,.027F},edge,{1.F,.89F,.63F,1.F}},
    Part{{.052F,.32F,0},{.014F,.38F,.027F},edge,{1.F,.89F,.63F,1.F}},
    Part{{0,.566F,0},{.065F,.047F,.032F},edge,{1.F,.89F,.63F,1.F}},
    Part{{0,.598F,0},{.039F,.027F,.021F},edge,{1.F,.89F,.63F,1.F}},
};
inline constexpr Color coolGlass{.41F,.62F,.59F,1.F}, lightGlass{.72F,.89F,.81F,1.F},
                       green{.25F,.86F,.43F,1.F}, cork{.70F,.52F,.35F,1.F},
                       plumGlass{.49F,.30F,.38F,1.F}, red{.88F,.24F,.29F,1.F};
inline constexpr std::array healing{
    Part{{0,.054F,0},{.178F,.16F,.128F},coolGlass},
    Part{{0,.042F,-.006F},{.172F,.087F,.130F},green},
    Part{{0,.146F,0},{.112F,.048F,.096F},lightGlass},
    Part{{0,.18F,0},{.065F,.057F,.064F},coolGlass},
    Part{{0,.218F,0},{.070F,.033F,.069F},cork},
    Part{{-.07F,.086F,-.066F},{.013F,.075F,.012F},lightGlass},
};
inline constexpr std::array damage{
    Part{{0,.040F,0},{.155F,.102F,.125F},plumGlass},
    Part{{0,.107F,0},{.107F,.064F,.103F},plumGlass},
    Part{{0,.154F,0},{.067F,.044F,.073F},plumGlass},
    Part{{0,.194F,0},{.091F,.035F,.079F},cork},
    Part{{0,.031F,-.007F},{.151F,.044F,.127F},red},
    Part{{-.063F,.058F,-.067F},{.015F,.059F,.011F},{1.F,.59F,.64F,1.F}},
};
inline constexpr std::array torch{
    Part{{0,.117F,0},{.066F,.29F,.065F},wood},
    Part{{0,.237F,0},{.071F,.069F,.071F},brass},
    Part{{0,.306F,0},{.095F,.115F,.094F},linen},
    Part{{0,.350F,0},{.106F,.039F,.101F},charred},
    Part{{0,.395F,0},{.081F,.063F,.069F},{.28F,.13F,.07F,1.F},{.99F,.51F,.12F,1.F}},
    Part{{-.01F,.443F,.01F},{.048F,.053F,.049F},{.24F,.12F,.08F,1.F},{1.F,.80F,.28F,1.F}},
    Part{{.007F,.479F,0},{.032F,.025F,.032F},{.20F,.11F,.08F,1.F},{1.F,.94F,.63F,1.F}},
};

inline constexpr Color bowHeart{.43F,.24F,.13F,1.F}, bowLimb{.64F,.36F,.19F,1.F};
inline constexpr std::array bow{
    Part{{0.F,0.F,0.F},{.058F,.17F,.074F},linen},
    Part{{0.F,.12F,.027F},{.068F,.12F,.077F},brass},
    Part{{0.F,-.12F,.027F},{.068F,.12F,.077F},brass},
    Part{{0.F,.245F,-.024F},{.045F,.21F,.082F},bowHeart},
    Part{{0.F,-.245F,-.024F},{.045F,.21F,.082F},bowHeart},
    Part{{0.F,.361F,-.061F},{.035F,.115F,.105F},bowLimb},
    Part{{0.F,-.361F,-.061F},{.035F,.115F,.105F},bowLimb},
    Part{{0.F,.433F,-.107F},{.036F,.077F,.063F},brass},
    Part{{0.F,-.433F,-.107F},{.036F,.077F,.063F},brass},
};
inline std::span<const Part> parts(DangerousItem kind) noexcept {
    switch (kind) {
    case DangerousItem::wand: return wand;
    case DangerousItem::healingPotion: return healing;
    case DangerousItem::sword: return sword;
    case DangerousItem::torch: return torch;
    case DangerousItem::damagePotion: return damage;
    case DangerousItem::bow: return bow;
    }
    return {};
}
inline Color color(const Part &part, float glow) noexcept {
    return {std::lerp(part.cold.r, part.hot.r, glow),
            std::lerp(part.cold.g, part.hot.g, glow),
            std::lerp(part.cold.b, part.hot.b, glow), 1.F};
}
} // namespace dangerous_item_visual

inline void draw_held_dangerous_item(DrawList &foreground, DrawList &scratch,
                                    float width, float height, float fov,
                                    const birch_demo::DangerousHeldPose &pose,
                                    float powerStrikeGlow = 0.F, bool wandCorona = false) {
    using namespace dangerous_item_visual;
    if (!(width > 0.F && height > 0.F && fov > 0.F && fov < 180.F))
        return;
    const float focal = height * .5F / std::tan(fov * std::numbers::pi_v<float> / 360.F);
    const auto projected = [=](Vec3 p) {
        return Vec3{width * .5F + focal * p.x / p.z, height * .5F - focal * p.y / p.z, 0.F};
    };
    // Draw the small, feathered halo before the solid model: the crystal
    // stays sharp, and the glow can neither cross the world nor wash the HUD.
    if (wandCorona && pose.kind == DangerousItem::wand && pose.glow > .01F) {
        const auto tip = pose.transform({0.F,.471F,0.F});
        if (tip.z > .25F) {
            const float level = std::clamp(pose.glow,0.F,1.F);
            const auto p = projected(tip);
            const float radius = std::clamp(focal * (.055F + .10F*level) / tip.z,
                                           height*.012F,height*.061F);
            const auto tint = pose.accent.value_or(Color{.70F,.37F,1.F,1.F});
            const Color center{std::lerp(tint.r,1.F,.56F),std::lerp(tint.g,1.F,.56F),
                               std::lerp(tint.b,1.F,.56F),.66F*level};
            const Color middle{tint.r,tint.g,tint.b,.21F*level};
            const Color haloEdge{tint.r,tint.g,tint.b,0.F};
            const auto vertex = [&](float angle,float scale,Color color) {
                return DrawVertex{p+Vec3{std::cos(angle),std::sin(angle),0.F}*(radius*scale),
                                  {0.F,0.F,1.F},color};
            };
            constexpr unsigned sides=16;
            for (unsigned i=0;i<sides;++i) {
                const float a=2.F*std::numbers::pi_v<float>*static_cast<float>(i)/sides;
                const float b=2.F*std::numbers::pi_v<float>*static_cast<float>(i+1U)/sides;
                const auto l=vertex(a,.42F,middle),r=vertex(b,.42F,middle);
                const auto outerL=vertex(a,1.F,haloEdge),outerR=vertex(b,1.F,haloEdge);
                for (const auto &v : {DrawVertex{p,{0.F,0.F,1.F},center},l,r,l,outerL,r,r,outerL,outerR})
                    foreground.vertices.push_back(v);
            }
        }
    }
    scratch.vertices.clear();
    const auto model = parts(pose.kind);
    // Held geometry already uses the unlit foreground pass. Animate blade color
    // without adding scene light, changing the blade silhouette, or washing the HUD.
    const float glow = pose.kind == DangerousItem::sword
        ? std::clamp(powerStrikeGlow, 0.F, 1.F) : pose.glow;
    for (std::size_t n = 0; n < model.size(); ++n) {
        auto part = model[n];
        if (pose.accent && ((pose.kind == DangerousItem::wand && n >= 2U) ||
                            (pose.kind == DangerousItem::sword && n >= 3U) ||
                            (pose.kind == DangerousItem::bow && n >= 3U))) {
            const auto accent = *pose.accent;
            const auto tone = .50F + .07F * static_cast<float>(n % 5U);
            part.cold = {accent.r * tone, accent.g * tone, accent.b * tone, 1.F};
            part.hot = {std::lerp(accent.r,1.F,.5F), std::lerp(accent.g,1.F,.5F),
                        std::lerp(accent.b,1.F,.5F),1.F};
        }
        if (pose.kind == DangerousItem::torch && n >= 4 && pose.glow < .03F)
            continue;
        auto size = part.size;
        if (pose.accent && pose.kind == DangerousItem::sword && n >= 3U) {
            // A broad cleaver profile maintains the base sword's contact height.
            size.x *= 1.28F;
            part.center.x *= 1.28F;
        }
        if (pose.kind == DangerousItem::torch && n >= 4)
            size = size * (.78F + .24F * pose.glow);
        scratch.box(part.center - size * .5F, size, color(part, glow));
    }
    if (pose.kind == DangerousItem::bow) {
        constexpr Color string{.83F,.74F,.57F,1.F};
        const Vec3 nock{0.F,.035F,-.107F-.26F*pose.bowDraw};
        for (const auto end : {Vec3{0.F,.454F,-.107F},Vec3{0.F,-.454F,-.107F}}) {
            const auto d = end-nock;
            const auto span = length(d);
            const auto center = (end+nock)*.5F;
            const Vec3 angles{std::atan2(d.z,d.y),0.F,0.F};
            const auto first = scratch.vertices.size();
            scratch.box({-.005F,-span*.5F,-.005F},{.01F,span,.01F},string);
            for (auto i = first; i < scratch.vertices.size(); ++i) {
                auto &v = scratch.vertices[i];
                v.position = center+birch_demo::dangerous_item_detail::rotate(v.position,angles);
                v.normal = birch_demo::dangerous_item_detail::rotate(v.normal,angles);
            }
        }
        // Shown during the draw only: after release the world arrow replaces it.
        if (pose.bowDraw > .03F && pose.bowNocked) {
            scratch.box(nock+Vec3{-.008F,-.008F,0.F},{.016F,.016F,.52F},bowLimb);
            scratch.box(nock+Vec3{-.018F,-.018F,.51F},{.036F,.036F,.065F},edge);
            scratch.box(nock+Vec3{-.027F,-.010F,.03F},{.054F,.020F,.087F},string);
        }
    }
    struct Face { std::size_t start; float depth, shade; };
    std::array<Face,(bow.size()+5U)*6U> visible; // limbs, two string halves, three arrow pieces
    std::size_t faces = 0;
    for (std::size_t n = 0; n < scratch.vertices.size(); n += 6) {
        const auto &first = scratch.vertices[n];
        const auto normal = birch_demo::dangerous_item_detail::rotate(first.normal, pose.hand.angles);
        const auto center = pose.transform((first.position + scratch.vertices[n+2].position) * .5F);
        if (dot(center, normal) >= 0.F)
            continue;
        const auto hasNearVertex = std::any_of(scratch.vertices.begin() + static_cast<std::ptrdiff_t>(n),
            scratch.vertices.begin() + static_cast<std::ptrdiff_t>(n + 6),
            [&](const DrawVertex &v) { return pose.transform(v.position).z <= .04F; });
        if (hasNearVertex)
            continue;
        const auto shade = .70F + .30F * std::max(0.F, dot(normal, Vec3{-.25F,.78F,-.57F}));
        visible[faces++] = {n,center.z,shade};
    }
    std::sort(visible.begin(), visible.begin() + static_cast<std::ptrdiff_t>(faces),
              [](auto a, auto b) { return a.depth > b.depth; });
    for (std::size_t n = 0; n < faces; ++n) {
        const auto face = visible[n];
        const auto tint = scratch.vertices[face.start].color;
        const Color shaded{tint.r * face.shade, tint.g * face.shade, tint.b * face.shade, 1.F};
        for (std::size_t i = face.start; i < face.start + 6; i += 3) {
            const auto a = projected(pose.transform(scratch.vertices[i].position));
            auto b = projected(pose.transform(scratch.vertices[i+1].position));
            auto c = projected(pose.transform(scratch.vertices[i+2].position));
            if (cross(b-a,c-a).z < 0.F)
                std::swap(b,c);
            for (const auto point : {a,b,c})
                foreground.vertices.push_back({point,{0.F,0.F,1.F},shaded});
        }
    }
}

inline bool draw_dangerous_item_pickup(DrawList &scene, const WorldFigure &figure) {
    const auto kind = figure.solidBox ? birch_demo::dangerous_item_named(figure.name) : std::nullopt;
    if (!kind)
        return false;
    using namespace dangerous_item_visual;
    const auto model = parts(*kind);
    const auto first = model.front();
    auto low = first.center - first.size * .5F, high = first.center + first.size * .5F;
    for (const auto &part : model) {
        const auto a = part.center - part.size * .5F, b = part.center + part.size * .5F;
        low = {std::min(low.x,a.x),std::min(low.y,a.y),std::min(low.z,a.z)};
        high = {std::max(high.x,b.x),std::max(high.y,b.y),std::max(high.z,b.z)};
    }
    const auto actual = high - low, desired = figure.bounds.max - figure.bounds.min;
    const float scale = .91F * std::min({desired.x/actual.x,desired.y/actual.y,desired.z/actual.z});
    const auto origin = (figure.bounds.min + figure.bounds.max - (low + high) * scale) * .5F;
    for (std::size_t n = 0; n < model.size(); ++n) {
        if (*kind == DangerousItem::torch && n >= 4)
            break;
        auto part = model[n];
        scene.box(origin + (part.center - part.size * .5F) * scale, part.size * scale, part.cold);
    }
    return true;
}

} // namespace birch::app

