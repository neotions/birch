#pragma once

#include "../games/shared/dangerous/dangerous_items.hpp"
#include "birch/render.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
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
    Part{{0,.080F,0},{.049F,.22F,.046F},wood},
    Part{{0,.21F,0},{.057F,.04F,.054F},brass},
    Part{{0,.312F,0},{.032F,.164F,.036F},{.34F,.22F,.38F,1.F},{.57F,.36F,.80F,1.F}},
    Part{{0,.413F,0},{.077F,.038F,.061F},{.26F,.13F,.39F,1.F},{.83F,.53F,.98F,1.F}},
    Part{{0,.454F,0},{.045F,.044F,.044F},{.48F,.27F,.71F,1.F},{1.F,.96F,1.F,1.F}},
    Part{{0,.488F,0},{.024F,.024F,.022F},{.42F,.24F,.64F,1.F},{.98F,.88F,1.F,1.F}},
};
inline constexpr auto prism = [] {
    std::array<Part, 3 + birch_demo::prismColors.size()> parts{};
    parts[0] = wand[0];
    parts[1] = wand[1];
    parts[2] = {{0,.303F,0},{.033F,.146F,.034F},iron};
    for (std::size_t i = 0; i < birch_demo::prismColors.size(); ++i) {
        const float width = std::array{.055F,.084F,.074F,.061F,.042F,.022F}[i];
        const auto tint = birch_demo::prismColors[i];
        parts[i+3] = {{0,.386F+.020F*static_cast<float>(i),0},{width,.020F,width},tint,tint};
    }
    return parts;
}();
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
inline constexpr Color gilt{.91F,.66F,.27F,1}, leather{.26F,.13F,.10F,1},
    spineSteel{.32F,.32F,.31F,1}, satinSteel{.68F,.68F,.66F,1}, honed{.98F,.98F,.94F,1},
    sunlit{1.F,.89F,.53F,1}, gold{1.F,.78F,.18F,1}, bronze{.73F,.43F,.08F,1};
// Millimetres from the grip. Flare out to a broad heel, then step the
// spine inward below the tip. The contact anchor (0,460,0) stays in steel.
struct BladeStep { int top, edgeX, spineX; };
inline constexpr std::array scimitarProfile{
    BladeStep{218,-62, 62}, BladeStep{276,-65, 73}, BladeStep{326,-67, 86},
    BladeStep{372,-68,101}, BladeStep{414,-68,118}, BladeStep{452,-66,139},
    BladeStep{487,-61,162}, BladeStep{518,-53,188}, BladeStep{546,-42,214},
    BladeStep{571,-29,238}, BladeStep{594,-14,261}, BladeStep{611,  2,279},
    BladeStep{622, 18,254}, BladeStep{633, 33,227}, BladeStep{645, 49,201},
    BladeStep{679, 67,198}, BladeStep{711, 88,195}, BladeStep{741,110,192},
    BladeStep{769,132,189}, BladeStep{794,152,186}, BladeStep{816,167,183}
};
inline constexpr std::array scimitarHilt{
    Part{{0,-.046F,0},{.076F,.044F,.064F},gold},
    Part{{0,-.011F,0},{.064F,.026F,.056F},gilt},
    Part{{0,.049F,0},{.052F,.094F,.048F},leather},
    Part{{0,.118F,0},{.18F,.048F,.076F},gold},
    Part{{-.091F,.13F,0},{.032F,.048F,.068F},gilt},
    Part{{.091F,.106F,0},{.032F,.048F,.068F},gilt},
    Part{{0,.148F,0},{.141F,.013F,.056F},bronze},
};
inline constexpr auto scimitar = [] {
    std::array<Part,scimitarHilt.size()+3*scimitarProfile.size()> parts{};
    std::copy(scimitarHilt.begin(), scimitarHilt.end(), parts.begin());
    std::size_t index = scimitarHilt.size();
    int base = 154;
    for (const auto [top, left, right] : scimitarProfile) {
        const auto strip = [&](int from, int to, float depth, Color cold, Color hot) {
            parts[index++] = {{(from+to)*.0005F,(base+top)*.0005F,0},
                              {(to-from)*.001F,(top-base)*.001F,depth},cold,hot};
        };
        const int bevel = left + (right-left)/6;
        const int back = right - (right-left)/5;
        strip(left,bevel,.026F,honed,{1.F,.98F,.77F,1.F});
        strip(bevel,back,.046F,satinSteel,sunlit);
        strip(back,right,.038F,spineSteel,{1.F,.58F,.16F,1.F});
        base = top;
    }
    return parts;
}();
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
    Part{{0,.192F,0},{.091F,.035F,.079F},cork},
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
inline constexpr Color forest{.17F,.33F,.21F,1}, horn{.90F,.83F,.61F,1}, yew{.58F,.28F,.10F,1};
inline constexpr std::array longbowGrip{
    Part{{0,0,0},{.048F,.19F,.065F},leather},
    Part{{0,.098F,0},{.059F,.035F,.076F},gilt},
    Part{{0,-.098F,0},{.059F,.035F,.076F},gilt},
    Part{{0,.142F,.01F},{.057F,.066F,.074F},forest},
    Part{{0,-.142F,.01F},{.057F,.066F,.074F},forest},
    Part{{0,.143F,-.031F},{.028F,.027F,.012F},horn},
    Part{{0,-.143F,-.031F},{.028F,.027F,.012F},horn},
};
// Local YZ profile of one stave, mirrored at the handle. Move the limb
// tips back under tension, shortening the span until the arrow releases.
struct StaveJoint { float height, depth, flex, width; Color tint; };
inline constexpr std::array stave{
    StaveJoint{.23F,.030F,.012F,.055F,bowHeart},
    StaveJoint{.30F,.026F,.025F,.050F,yew},
    StaveJoint{.368F,.005F,.043F,.045F,bowHeart},
    StaveJoint{.424F,-.023F,.058F,.040F,yew},
    StaveJoint{.486F,-.072F,.075F,.032F,forest},
    StaveJoint{.505F,-.092F,.081F,.037F,gilt},
    StaveJoint{.543F,-.124F,.088F,.025F,horn},
};
inline void strut(DrawList &out, Vec3 a, Vec3 b, float width, float thickness, Color tint) {
    const auto d = b - a;
    const float span = length(d);
    const auto center = (a + b) * .5F;
    // The nock pulls slightly to the side so the arrow can clear the grip.
    const auto along = normalized(d);
    const auto back = normalized(cross(Vec3{1.F,0.F,0.F}, along));
    const auto side = cross(along, back);
    const auto orient = [&](Vec3 p) { return side*p.x + along*p.y + back*p.z; };
    const auto first = out.vertices.size();
    out.box({-width * .5F, -span * .5F, -thickness * .5F}, {width, span, thickness}, tint);
    for (auto i = first; i < out.vertices.size(); ++i) {
        auto &v = out.vertices[i];
        v.position = center + orient(v.position);
        v.normal = orient(v.normal);
    }
}
namespace split_stone {
inline constexpr Color stone{.17F,.14F,.32F,1}, facet{.32F,.28F,.54F,1},
    seam{.78F,.49F,1.F,1}, core{.95F,.82F,1.F,1}, plum{.39F,.19F,.38F,1}, band{.22F,.91F,.84F,1};
inline constexpr std::array grip{
    Part{{0,0,0},{.051F,.24F,.054F},plum},
    Part{{0,-.105F,0},{.062F,.029F,.064F},band},
    Part{{0,.101F,0},{.062F,.024F,.064F},band}};
inline constexpr std::array fork{
    Part{{0,.19F,0},{.049F,.15F,.05F},stone},
    Part{{0,.26F,0},{.085F,.045F,.064F},facet},
    Part{{0,.288F,0},{.136F,.022F,.057F},seam},
    Part{{0,.309F,0},{.19F,.03F,.062F},stone},
    Part{{-.076F,.35F,0},{.038F,.06F,.05F},facet},
    Part{{.076F,.35F,0},{.038F,.06F,.05F},facet},
    Part{{0,.469F,0},{.041F,.155F,.041F},seam,core},
    Part{{0,.469F,0},{.079F,.103F,.079F},facet,seam},
    Part{{0,.469F,0},{.115F,.046F,.095F},seam,core},
    Part{{0,.469F,0},{.046F,.061F,.11F},core}};
// Seven strips cross both seams at staggered heights to form diagonal cuts.
inline constexpr auto blade = [] {
    std::array<Part, 4 + 7 * 5> p{};
    p[0] = {{0,-.137F,0},{.076F,.042F,.075F},stone};
    p[1] = {{0,.143F,0},{.273F,.047F,.073F},facet};
    p[2] = {{0,.171F,0},{.213F,.016F,.064F},seam,core};
    p[3] = {{0,.138F,0},{.069F,.07F,.086F},band};
    std::size_t n = 4;
    for (int i=-3; i<=3; ++i) {
        const int k = i < 0 ? -i : i;
        const float a=.34F+.018F*i, b=.54F+.018F*i;
        const float top=.77F-.043F*k, depth=.054F-.009F*k;
        const auto ink = k==3 || i==0 ? facet : stone;
        auto strip = [&](float lo, float hi, Color tint, Color hot) {
            p[n++] = {{.023F*i,(lo+hi)*.5F,0},{.023F,hi-lo,depth},tint,hot};
        };
        strip(.179F,a,ink,ink);
        strip(a,a+.018F,seam,core);
        strip(a+.018F,b,ink,ink);
        strip(b,b+.018F,seam,core);
        strip(b+.018F,top,ink,ink);
    }
    return p;
}();
inline constexpr std::array limb{
    StaveJoint{.164F,.045F,.008F,.058F,stone},
    StaveJoint{.186F,.066F,.013F,.052F,seam},
    StaveJoint{.276F,.083F,.025F,.056F,facet},
    StaveJoint{.362F,.021F,.042F,.048F,stone},
    StaveJoint{.378F,.003F,.045F,.045F,seam},
    StaveJoint{.458F,-.103F,.066F,.04F,facet},
    StaveJoint{.51F,-.087F,.077F,.029F,stone},
    StaveJoint{.528F,-.082F,.081F,.027F,seam}};
} // namespace split_stone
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
                                    float powerStrikeGlow = 0.F, bool wandCorona = false,
                                    std::optional<Color> arrowGlow = {}) {
    using namespace dangerous_item_visual;
    if (!(width > 0.F && height > 0.F && fov > 0.F && fov < 180.F))
        return;
    const float focal = height * .5F / std::tan(fov * std::numbers::pi_v<float> / 360.F);
    constexpr float nearPlane = .04F;
    // XY is already in pixels. Reciprocal camera distance interpolates
    // linearly across the projected triangle, unlike camera Z itself.
    const auto projected = [=](Vec3 p) {
        return Vec3{width * .5F + focal * p.x / p.z, height * .5F - focal * p.y / p.z,
                    1.F - nearPlane / p.z};
    };
    // Coronas sit behind the solid model. Their screen intensity is independent
    // of the light cast on nearby terrain.
    const auto halo = [&](Vec3 local, Color tint, float intensity, bool crystal = false) {
        const auto tip = pose.transform(local);
        if (tip.z > .25F) {
            const float level = std::clamp(intensity,0.F,1.F);
            auto p = projected(tip);
            p.z = 1.F;
            const float radius = std::clamp(focal * (.055F + .10F*level) / tip.z,
                                           height*.012F, height*(crystal ? .086F : .061F));
            const Color center{std::lerp(tint.r,1.F,.56F),std::lerp(tint.g,1.F,.56F),
                               std::lerp(tint.b,1.F,.56F),(crystal ? 1.F : .66F)*level};
            const Color middle{tint.r,tint.g,tint.b,(crystal ? .59F : .21F)*level};
            const Color haloEdge{tint.r,tint.g,tint.b,0.F};
            const auto vertex = [&](float angle,float scale,Color color) {
                return DrawVertex{p+Vec3{std::cos(angle),std::sin(angle),0.F}*(radius*scale),
                                  {0.F,0.F,1.F},color};
            };
            constexpr unsigned sides=16;
            for (unsigned i=0;i<sides;++i) {
                const float a=2.F*std::numbers::pi_v<float>*static_cast<float>(i)/sides;
                const float b=2.F*std::numbers::pi_v<float>*static_cast<float>(i+1U)/sides;
                const float stop = crystal ? .35F : .42F;
                const auto l=vertex(a,stop,middle),r=vertex(b,stop,middle);
                const auto outerL=vertex(a,1.F,haloEdge),outerR=vertex(b,1.F,haloEdge);
                for (const auto &v : {DrawVertex{p,{0.F,0.F,1.F},center},l,r,l,outerL,r,r,outerL,outerR})
                    foreground.vertices.push_back(v);
            }
        }
    };
    const bool split = pose.silhouette == birch_demo::HeldSilhouette::splitStone;
    const bool magic = pose.silhouette == birch_demo::HeldSilhouette::prismatic;
    const bool crystal = wandCorona && pose.kind == DangerousItem::wand;
    const auto tint = magic ? Color{.52F,.42F,1.F,1.F} : pose.accent.value_or(Color{.68F,.32F,1.F,1.F});
    const float charge = std::clamp(std::max(pose.glow, pose.lampGain), 0.F, 1.F);
    const float brilliance = magic ? .83F + .17F * charge : .62F + .38F * charge;
    if (crystal)
        halo({0.F,.469F,0.F}, tint, brilliance, true);
    scratch.vertices.clear();
    std::size_t luminousStart = std::numeric_limits<std::size_t>::max();
    const bool tallBow = pose.silhouette == birch_demo::HeldSilhouette::longbow;
    const bool curvedBlade = pose.silhouette == birch_demo::HeldSilhouette::scimitar;
    if (pose.kind == DangerousItem::sword && powerStrikeGlow > 0.F) {
        const float strength = .63F * std::clamp(powerStrikeGlow, 0.F, 1.F);
        if (curvedBlade) {
            for (std::size_t i = 0; i < scimitarProfile.size(); i += 2) {
                const auto [top, left, right] = scimitarProfile[i];
                halo({(left+right)*.0005F,top*.001F,0.F}, {1.F,.62F,.14F,1.F}, strength);
            }
        } else {
            for (int i = 0; i <= 6; ++i)
                halo({0.F,.18F + i*.068F,0.F}, {1.F,.62F,.14F,1.F}, strength);
        }
    }
    if (split) {
        for (const auto &part : split_stone::grip)
            scratch.box(part.center - part.size * .5F, part.size, part.cold);
    }
    const std::span<const Part> model = split
        ? (pose.kind == DangerousItem::sword ? std::span<const Part>(split_stone::blade)
           : pose.kind == DangerousItem::wand ? std::span<const Part>(split_stone::fork)
                                              : std::span<const Part>{})
        : magic ? std::span<const Part>(prism)
        : tallBow ? std::span<const Part>(longbowGrip)
        : curvedBlade ? std::span<const Part>(scimitar) : parts(pose.kind);
    // Held geometry already uses the unlit foreground pass. Animate blade color
    // without adding scene light, changing the blade silhouette, or washing the HUD.
    const float glow = pose.kind == DangerousItem::sword
        ? std::clamp(powerStrikeGlow, 0.F, 1.F) : pose.glow;
    for (std::size_t n = 0; n < model.size(); ++n) {
        auto part = model[n];
        if (crystal && n == (split ? 6U : magic ? 3U : 4U)) luminousStart = scratch.vertices.size();
        if (magic && n >= 2U) {
            const float wave = .5F + .5F * std::cos(2.F * std::numbers::pi_v<float> *
                (pose.prismPhase - .11F * static_cast<float>(n)));
            const auto hue = n == 2U ? Color{.32F,.2F,.51F,1.F} : part.hot;
            const float white = n < 6 ? .16F * wave : .65F + .25F * wave;
            part.cold = part.hot = {std::lerp(hue.r,1.F,white),std::lerp(hue.g,1.F,white),
                                    std::lerp(hue.b,1.F,white),1.F};
        }
        if (pose.accent && !curvedBlade && !tallBow && !magic && ((pose.kind == DangerousItem::wand && n >= 2U) ||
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
        if (pose.kind == DangerousItem::torch && n >= 4) {
            // Flicker without pulling the individual flame voxels apart.
            const float spread = .78F + .24F * pose.glow;
            size.x *= spread;
            size.z *= spread;
        }
        auto ink = color(part, glow);
        if (crystal && !magic && !split && n >= 2U) {
            // The missile has a near-white core inside a saturated rim.
            // Keep the shaft darker so even a lit wand reads as separate pieces.
            const float core = n == 4U ? .86F : .97F;
            const float white = n >= 4U ? core * brilliance : 0.F;
            const float value = n == 2U ? .52F + .20F * charge : n == 3U ? .82F + .18F * charge : 1.F;
            ink = {std::lerp(tint.r*value,1.F,white), std::lerp(tint.g*value,1.F,white),
                   std::lerp(tint.b*value,1.F,white), 1.F};
        }
        scratch.box(part.center - size * .5F, size, ink);
    }
    if (pose.kind == DangerousItem::bow) {
        const auto string = arrowGlow.value_or(split ? split_stone::core : Color{.83F,.74F,.57F,1.F});
        const bool nocked = pose.bowDraw > .03F && pose.bowNocked;
        const Vec3 nock{nocked ? -.039F : 0.F,.035F,(tallBow ? -.124F : -.107F)-.26F*pose.bowDraw};
        if (arrowGlow) halo(nock,*arrowGlow,.53F);
        for (float sign : {-1.F,1.F}) {
            Vec3 end{0, sign * .454F, -.107F};
            if (tallBow || split) {
                end = split ? Vec3{0, sign * .115F, 0} : Vec3{0, sign * .17F, .01F};
                const auto joints = split ? std::span<const StaveJoint>(split_stone::limb)
                                          : std::span<const StaveJoint>(stave);
                for (const auto &joint : joints) {
                    const float flex = joint.flex * pose.bowDraw;
                    const Vec3 next{0, sign * (joint.height - flex * .44F), joint.depth - flex};
                    strut(scratch, end, next, joint.width, joint.width * 1.3F, joint.tint);
                    end = next;
                }
            }
            strut(scratch, nock, end, .01F, .01F, string);
        }
        // Shown during the draw only: after release the world arrow replaces it.
        if (nocked) {
            if (arrowGlow) {
                luminousStart = scratch.vertices.size();
                halo(nock+Vec3{0,.0F,.54F},*arrowGlow,.68F+.32F*pose.bowDraw);
                halo(nock+Vec3{0,.0F,.24F},*arrowGlow,.46F);
            }
            scratch.box(nock+Vec3{-.008F,-.008F,0.F},{.016F,.016F,.52F},arrowGlow.value_or(bowLimb));
            scratch.box(nock+Vec3{-.018F,-.018F,.51F},{.036F,.036F,.065F},
                        arrowGlow ? Color{.85F,1.F,1.F,1.F} : edge);
            scratch.box(nock+Vec3{-.027F,-.010F,.03F},{.054F,.020F,.087F},string);
        }
    }
    // Keep each face intact. The foreground depth test handles intersections
    // between parts, including articulated limbs and the nocked arrow.
    for (std::size_t n = 0; n < scratch.vertices.size(); n += 6) {
        const auto &first = scratch.vertices[n];
        const auto normal = birch_demo::dangerous_item_detail::rotate(first.normal, pose.hand.angles);
        if (dot(pose.transform(first.position), normal) >= 0.F)
            continue;
        const float shade = n >= luminousStart ? 1.F :
            .70F + .30F * std::max(0.F, dot(normal, Vec3{-.25F,.78F,-.57F}));
        const auto ink = first.color;
        const Color shaded{ink.r * shade, ink.g * shade, ink.b * shade, 1.F};
        for (std::size_t i = n; i < n + 6; i += 3) {
            const auto p = pose.transform(scratch.vertices[i].position);
            const auto q = pose.transform(scratch.vertices[i+1].position);
            const auto r = pose.transform(scratch.vertices[i+2].position);
            if (std::min({p.z,q.z,r.z}) <= nearPlane)
                continue;
            for (const auto point : {p,q,r})
                foreground.vertices.push_back({projected(point), {0.F,0.F,1.F}, shaded});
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
    if (*kind == DangerousItem::bow)
        scene.box(origin + Vec3{-.005F,-.454F,-.112F} * scale, Vec3{.01F,.908F,.01F} * scale,
                  {.83F,.74F,.57F,1.F});
    return true;
}

} // namespace birch::app

