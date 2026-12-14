#pragma once

#include "../shared/dangerous/dangerous_encounters.hpp"
#include "birch/render.hpp"
#include "creelback_pose.hpp"
#include "knockwater_enemy_data.hpp"
#include "knockwater_layout.hpp"

#include <cmath>
#include <span>

namespace dangerous_cavern::knockwater {
namespace bestiary {
using birch::Color;
using birch::DrawList;

constexpr Color cream{.9F, .78F, .6F, 1}, dark{.11F, .087F, .14F, 1}, gold{.95F, .56F, .095F, 1};
constexpr Color violet{.72F, .38F, 1.F, 1}, ember{.97F, .35F, .09F, 1};
constexpr Color pale{.89F, .86F, .79F, 1}, bark{.67F, .60F, .63F, 1};
inline void cube(DrawList &list, Vec3 p, Vec3 size, Color c, float yaw, bool glow = false) {
    const auto first = list.vertices.size();
    list.box(size * -.5F, size, c);
    const float co = std::cos(yaw), si = std::sin(yaw);
    const auto rotate = [&](Vec3 v) { return Vec3{v.x * co - v.z * si, v.y, v.x * si + v.z * co}; };
    for (auto &vertex : std::span{list.vertices}.subspan(first)) {
        vertex.position = p + rotate(vertex.position);
        vertex.normal = glow ? birch::kEmissiveWorldNormal : rotate(vertex.normal);
    }
}
// Body-local +X faces forward. Link bases let long legs, gill fans and
// asymmetrical branches hinge at their joints while keeping square sections.
struct Rig {
    DrawList &scene, &air;
    const Enemy &e;
    float seconds;
    Vec3 ahead{std::cos(e.yaw), 0, std::sin(e.yaw)}, across{-ahead.z, 0, ahead.x};
    float time = e.frozen ? 0.F : seconds;
    float swing = e.action == sweep ? std::sin(e.progress * 3.14159F) : 0.F;
    float load =
        e.action == loadRush || e.action == loadSweep || e.action == loadBolt ? e.progress : 0.F;
    float stride = e.action == rush ? time * 16.F : e.action == pursue ? time * 11.F : time * 5.5F;
    float motion = e.action == rush || e.action == pursue ? 1.F : e.action == prowl ? .4F : 0.F;
    float step = std::sin(stride) * motion;
    Vec3 local(Vec3 p) const {
        return e.feet + ahead * p.x + Vec3{0, p.y, 0} + across * p.z;
    }
    void part(Vec3 p, Vec3 size, Color tint, bool glow = false) const {
        cube(tint.a < .999F ? air : scene, local(p), size, tint, e.yaw, glow);
    }
    void link(Vec3 p, Vec3 q, float width, Color color) const {
        const auto from = local(p), to = local(q);
        const auto x = normalized(to - from);
        const auto z = normalized(cross(x, std::abs(x.y) > .94F ? ahead : Vec3{0, 1, 0}));
        const auto y = cross(z, x);
        const auto transform = [&](Vec3 v) { return x * v.x + y * v.y + z * v.z; };
        const auto first = scene.vertices.size();
        scene.box({-.04F, -width * .5F, -width * .5F}, {length(to - from) + .08F, width, width},
                  color);
        for (auto &v : std::span{scene.vertices}.subspan(first)) {
            v.position = from + transform(v.position);
            v.normal = transform(v.normal);
        }
    }
    void shade() const {
        std::vector<birch_demo::DangerousPart> parts;
        parts.reserve(48);
        birch_demo::DangerousEncounters::append_model(
            parts, {.model = birch_demo::EnemyModel::nightShade,
                    .origin = e.feet,
                    .committed = e.feet + Vec3{0, 1.17F, 0},
                    .yaw = e.yaw,
                    .seconds = time,
                    .phase = static_cast<float>(e.id % 13) * 1.43F,
                    .charge = load,
                    .aura = .58F + .28F * std::sin(time * 8.37F),
                    .frozen = e.frozen,
                    .attacking = e.action != prowl,
                    .swarm = true});
        for (const auto &piece : parts)
            cube(piece.color.a >= .999F ? scene : air, piece.center, piece.size, piece.color,
                 piece.yaw, piece.size.x < .028F && piece.color.r > .22F);
    }
    void skipper() const {
        constexpr Color slate{.32F, .35F, .41F, 1}, belly{.52F, .51F, .45F, 1};
        const float low = .19F * load;
        const float back = .51F + .04F * std::abs(step) - low;
        part({-.03F, back, 0}, {.98F, .46F, .54F}, slate);
        part({.23F, back - .18F, 0}, {.73F, .15F, .48F}, belly);
        part({.53F, back + .14F, 0}, {.55F, .36F, .58F}, slate);
        part({.62F, back - .05F, 0}, {.38F, .15F, .53F}, ember, true);
        for (float side : {-1.F, 1.F}) {
            part({.71F, back + .19F, .29F * side}, {.125F, .088F, .055F}, gold, true);
            link({-.31F, back, side * .23F}, {-.15F + .14F * step * side, back * .5F, side * .39F},
                 .23F, slate);
            link({-.15F + .14F * step * side, back * .5F, side * .39F},
                 {-.52F + .16F * step * side, .08F, side * .41F}, .14F, dark);
            link({.38F, back, side * .19F}, {.48F - .24F * step * side, .08F, side * .29F}, .14F,
                 slate);
        }
        Vec3 p{-.47F, back, 0};
        for (unsigned i = 0; i < 7; ++i) {
            const auto k = static_cast<float>(i);
            Vec3 q = p + Vec3{-.14F + .085F * load, -.045F + .22F * load,
                              .051F * std::sin(time * 5.F - .7F * k)};
            link(p, q, .19F - .013F * k, i % 2 ? dark : ember);
            p = q;
        }
    }
    void creelback() const {
        constexpr Color shell{.61F, .27F, .13F, 1}, willow{.45F, .27F, .15F, 1},
            reed{.68F, .45F, .21F, 1};
        const CreelbackPose pose{e.action, e.progress};
        const float h = pose.height;
        part(pose.shell(), pose.shellSize, shell);
        for (float s : {-1.F, 1.F}) {
            for (float i : {-1.F, 0.F, 1.F}) {
                const float move = i == 0 ? -step : step;
                const Vec3 knee{i * .47F + move * .1F, .45F + move * .08F * s, s * .76F};
                link({i * .31F, h, s * .42F}, knee, .14F, shell);
                link(knee, {i * .52F + move * .18F, .08F, s * 1.01F}, .10F, willow);
            }
            part({.61F, .69F, s * .51F}, {.14F, .18F, .14F}, dark);
            part({.68F, .74F, s * .52F}, {.04F, .08F, .085F}, cream, true);
            const auto q = pose.claw(s);
            link(pose.socket(s), q, .24F, shell);
            part(q, pose.clawSize, gold);
            part(q + pose.tip, pose.tipSize, ember, load > .1F);
        }
        const float x = pose.basketX;
        part(pose.basket(), pose.basketSize, willow);
        for (int i = 0; i < 5; ++i)
            part({x, h + .2F + .17F * static_cast<float>(i), 0}, {.88F, .088F, 1.05F}, reed);
        for (float z : {-.39F, 0.F, .39F})
            part({x + .45F, h + .53F, z}, {.048F, .87F, .069F}, willow);
        part(pose.rim(), {1.F, .11F, 1.15F}, reed);
        part({x, h + 1.027F, 0}, {.83F, .015F, .96F}, dark);
    }
    void salamander() const {
        constexpr Color rust{.45F, .26F, .21F, 1}, cap{.22F, .22F, .28F, 1},
            red{.73F, .23F, .12F, 1};
        const float y = .88F + .05F * std::cos(time * 2.4F);
        part({-.1F, y, 0}, {2.55F, 1.13F, 1.45F}, rust);
        for (int i = 0; i < 5; ++i) {
            const float k = static_cast<float>(i);
            part({.67F - k * .52F, y + .58F - .027F * k * k, 0}, {.5F, .21F, 1.46F - .11F * k},
                 cap);
        }
        const float throat = e.action == loadBolt ? load : 0.F;
        const float jaw = y + .27F + throat * .34F;
        part({1.13F, jaw, 0}, {1.21F, .46F, 1.69F}, rust);
        part({1.24F, jaw - .265F, 0}, {.98F, .09F, 1.47F}, dark);
        part({1.26F, jaw - .54F - .15F * throat, 0},
             {.91F + .23F * throat, .47F + .34F * throat, 1.35F + .13F * throat}, cream);
        Vec3 base{-1.19F, y, 0};
        for (unsigned i = 0; i < 7; ++i) {
            const auto k = static_cast<float>(i);
            const auto p = base + Vec3{-.34F, -.08F, .16F * std::sin(time * 3.F - k * .58F)};
            link(base, p, .83F - .092F * k, rust);
            base = p;
        }
        for (float s : {-1.F, 1.F}) {
            part({1.72F, jaw + .04F, s * .58F}, {.065F, .115F, .122F}, cream, true);
            part({1.725F + .115F * throat, jaw - .54F - .15F * throat, s * .28F},
                 {.035F, .48F + .33F * throat, .12F}, cap);
            for (float x : {-.89F, .74F}) {
                const float walk = x * s < 0 ? step : -step;
                const Vec3 elbow{x - .18F, y * .61F + .08F * walk, s * 1.04F};
                const Vec3 foot{x + .23F * walk, .16F, s * 1.24F};
                link({x, y, s * .52F}, elbow, .40F, rust);
                link(elbow, foot, .28F, rust);
                for (float f : {-.15F, 0.F, .15F})
                    part(foot + Vec3{.14F, -.05F, f}, {.41F, .13F, .12F}, rust);
            }
            const float flat = e.action == loadRush ? load : e.action == rush ? 1.F : 0.F;
            for (int i = 0; i < 4; ++i) {
                const float k = static_cast<float>(i);
                const Vec3 start{.91F, jaw, s * .72F};
                const Vec3 tip{.85F - .98F * flat, jaw + (.12F + .31F * k) * (1.F - flat),
                               s * (1.53F - .14F * k - .2F * flat)};
                link(start, lerp(start, tip, .55F), .21F, red);
                link(lerp(start, tip, .55F), tip, .17F, ember);
            }
            if (!(e.phase & (s < 0.F ? 1U : 2U))) {
                link({.60F, y + .72F, s * .27F}, {.59F, y, s * .87F}, .059F, cream);
                part({.59F, y, s * .89F}, {.14F, .18F, .14F}, gold, e.action == recover);
            }
        }
    }

    void stag() const {
        constexpr Color hide{.23F, .16F, .29F, 1}, haunch{.29F, .20F, .35F, 1},
            grey{.49F, .41F, .44F, 1};
        const float lowered = e.action == loadRush  ? load
                              : e.action == rush    ? 1.F
                              : e.action == recover ? 1.F - e.progress * e.progress
                                                    : 0.F;
        const auto lift = .08F * std::abs(step) + .044F * std::sin(time * 2.7F);
        const float back = 1.7F + lift - .15F * lowered;
        const Vec3 head{1.27F + .39F * lowered, 2.79F + lift - 1.53F * lowered,
                        load * .23F - swing * .63F};
        // The first pass is seen through a wall of hanging leaves.
        const bool crownOnly = !e.phase && (e.action == loadRush || e.action == rush);
        if (!crownOnly) {
            part({0, back, 0}, {2.05F, .89F, .89F}, hide);
            part({-.78F, back, 0}, {.81F, 1.11F, .96F}, haunch);
            part({.79F, back + .07F, 0}, {.86F, 1.18F, 1.04F}, haunch);
            part({.02F, back + .47F, 0}, {1.55F, .14F, .72F}, haunch);
            link({-1.F, back + .37F, 0}, {-1.42F, back - .04F, .08F * step}, .25F, pale);
            link({-1.37F, back, 0}, {-1.46F, back - .25F, .11F * step}, .18F, cream);
            link({.84F, back + .29F, 0}, head, .59F, hide);
            part(head, {.66F, .69F, .61F}, hide);
            part(head + Vec3{.40F, -.14F, 0}, {.42F, .34F, .41F}, haunch);
            part(head + Vec3{.62F, -.13F, 0}, {.115F, .19F, .35F}, dark);
            for (float s : {-1.F, 1.F}) {
                part(head + Vec3{.21F, .061F, s * .297F}, {.16F, .102F, .042F}, violet, true);
                link(head + Vec3{-.12F, .19F, .26F * s}, head + Vec3{-.27F, .46F, .66F * s}, .17F,
                     haunch);
                for (float x : {-.78F, .78F}) {
                    const float walk = x * s < 0 ? step : -step;
                    const float rise =
                        std::max(0.F, (x * s < 0 ? 1.F : -1.F) * std::cos(stride)) * motion;
                    const Vec3 shoulder{x, back - .03F, s * .29F};
                    const Vec3 knee{x + (x < 0 ? .24F : -.14F) + walk * .24F, .97F + rise * .2F,
                                    s * .32F};
                    const Vec3 hock{x + (x < 0 ? -.19F : .01F) + walk * .4F, .47F + rise * .29F,
                                    s * .33F};
                    const Vec3 foot{x + walk * .57F, .1F + rise * .4F, s * .33F};
                    link(shoulder, knee, .32F, haunch);
                    link(knee, hock, .195F, hide);
                    link(hock, foot, .14F, dark);
                    part(foot, {.23F, .16F, .21F}, dark);
                }
            }
            for (unsigned i = 0; i < 5; ++i) {
                const auto angle = time * 1.75F + static_cast<float>(i) * 1.25664F;
                part({.26F + .69F * std::cos(angle), back - .30F + .16F * std::sin(angle * 2),
                      .65F * std::sin(angle)},
                     {.14F, .16F, .14F}, violet, true);
            }
        }
        // The taller beam is a living birch. Rotate its branches forward as
        // the head lowers, keeping the ram's silhouette closer to the water.
        const auto antler = [&](float x, float y, float z) {
            const auto angle = -lowered * 1.08F;
            return head + Vec3{x * std::cos(angle) - y * std::sin(angle),
                               x * std::sin(angle) + y * std::cos(angle), z};
        };
        for (float s : {-1.F, 1.F}) {
            const auto stem = antler(-.05F, .18F, .13F * s);
            const auto fork = antler(-.13F, .57F, .40F * s);
            const auto beam = antler(-.16F, .83F, .86F * s);
            link(stem, fork, .165F, pale);
            link(fork, beam, .15F, bark);
            link(beam, antler(-.17F, 1.17F, .91F * s), .115F, pale);
            link(fork, antler(.11F, .99F, .54F * s), .10F, bark);
            if (s < 0.F)
                continue;
            const auto crown = antler(-.14F, 1.17F, 1.32F);
            const auto trunk = antler(-.06F, 1.52F, 1.37F);
            link(beam, crown, .165F, pale);
            link(crown, trunk, .145F, pale);
            link(lerp(crown, trunk, .51F), lerp(crown, trunk, .55F), .151F, grey);
            for (int n = 0; n < 3; ++n) {
                const auto j = static_cast<float>(n) - 1.F;
                const auto base = antler(-.16F - j * .31F, 1.79F - .13F * j * j, 1.35F + j * .57F);
                const auto top = antler(-.16F - j * .31F, 2.06F - .13F * j * j, 1.35F + j * .70F);
                link(trunk, base, .103F, bark);
                link(base, top, .092F, pale);
                part(top, {.58F, .22F, .63F}, gold);
                part(top + Vec3{.18F, .14F, .035F}, {.38F, .12F, .48F}, {.99F, .68F, .15F, 1});
                part(top + Vec3{-.20F, .045F, .15F}, {.32F, .19F, .43F}, {.77F, .37F, .06F, 1});
            }
        }
        if (e.action == rush || e.action == pursue) {
            for (unsigned i = 0; i < 9; ++i) {
                const float n = static_cast<float>(i);
                const float age = std::fmod(time * 1.25F + n * .113F, 1.F);
                part({1.F - age * 5, .12F + age * (1.F + .12F * n),
                      std::sin(n * 1.75F + age) * 1.34F},
                     {.083F, .036F, .125F}, gold, true);
            }
            if (e.phase != 0 && std::abs(e.feet.x - hart.x) < 5.F)
                air.ring(e.feet + Vec3{0, .34F, 0}, .57F + std::fmod(time * 1.4F, .81F), .06F,
                         {.54F, .81F, .88F, .51F}, false);
        }
    }
    void false_herd() const {
        for (unsigned i = 0; i < 17; ++i) {
            const float n = static_cast<float>(i);
            const float angle = n * 2.4F + time * 2.2F;
            const float radius = i > 11 ? .39F : .69F;
            part({std::cos(angle) * radius + (i > 11 ? 1.15F : 0.F),
                  1.68F + .34F * std::sin(2 * angle) + (i > 11 ? .96F : 0.F),
                  std::sin(angle) * radius},
                 {.20F, .24F, .22F}, {.67F, .36F, .92F, .66F}, true);
        }
    }
    void warning() const {
        if (e.action != loadRush && e.action != loadSweep && e.action != loadBolt)
            return;
        const auto first = air.vertices.size();
        const Color c =
            e.action == loadBolt ? Color{.78F, .44F, 1, .64F} : Color{1, .62F, .21F, .76F};
        if (e.action == loadSweep && e.species == Species::creelback) {
            // Project the two closing pincers. The gap beside the crab is
            // a real escape lane and should not glow as part of a semicircle.
            for (const float side : {-1.F, 1.F}) {
                for (int i = 0; i < 8; ++i) {
                    const CreelbackPose pose{sweep, static_cast<float>(i) / 14.F};
                    const auto tip = pose.claw(side) + pose.tip;
                    part({tip.x, .10F, tip.z}, {.13F, .086F, .13F}, c);
                }
            }
        } else if (e.action == loadSweep) {
            for (int i = -8; i <= 8; ++i) {
                const float t = static_cast<float>(i) * .177F;
                if (e.species == Species::hart && t < -.32F)
                    continue;
                part({2.82F * std::cos(t), .10F, 2.82F * std::sin(t)}, {.14F, .086F, .14F}, c);
            }
        } else if (e.action == loadRush) {
            const float width = e.species == Species::hart      ? crownWidth
                                : e.species == Species::skipper ? .72F
                                                                : 1.2F;
            const float d = std::min(length(e.locked - e.feet), 21.F);
            for (float x = .81F; x <= d; x += .61F)
                for (float s : {-1.F, 1.F})
                    part({x, .12F, s * width}, {.19F, .07F, .092F}, c);
        } else {
            const Vec3 from = e.feet + Vec3{0, profile(e.species).eye, 0};
            const Vec3 to = e.locked + Vec3{0, 1, 0};
            for (int i = 1; i <= 19; ++i) {
                const auto at = lerp(from, to, static_cast<float>(i) / 20.F);
                air.box(at - Vec3{.037F, .037F, .037F}, {.074F, .074F, .074F}, c);
            }
        }
        for (auto &v : std::span{air.vertices}.subspan(first))
            v.normal = birch::kEmissiveWorldNormal;
    }
};
} // namespace bestiary

inline void draw_enemy(birch::DrawList &scene, birch::DrawList &air, const Enemy &e,
                       float seconds) {
    const bestiary::Rig rig{scene, air, e, seconds};
    const auto first = scene.vertices.size();
    switch (e.species) {
    case Species::shade:
        rig.shade();
        break;
    case Species::skipper:
        rig.skipper();
        break;
    case Species::creelback:
        rig.creelback();
        break;
    case Species::knock:
        rig.salamander();
        break;
    case Species::hart:
        rig.stag();
        break;
    case Species::echo:
        rig.false_herd();
        break;
    }
    if (e.frozen)
        for (auto &v : std::span{scene.vertices}.subspan(first))
            v.color = {std::lerp(v.color.r, .34F, .6F), std::lerp(v.color.g, .77F, .6F), .93F, 1};
    rig.warning();
}
inline void draw_tracks(birch::DrawList &scene, Vec3 eye, float seconds) {
    if (lengthSquared(eye - huntStart) > 36.F * 36.F)
        return;
    for (int i = 0; i < 10; ++i) {
        const auto k = static_cast<float>(i);
        const float sign = i % 2 ? 1.F : -1.F;
        const auto p = huntStart + Vec3{.19F * sign, .025F, 2.51F + k * .61F};
        for (float s : {-1.F, 1.F})
            bestiary::cube(scene, p + Vec3{s * .068F, 0, 0}, {.084F, .027F, .22F},
                           {.24F, .44F, .51F, 1.F}, s * .16F, true);
        if (i % 3 == 0)
            bestiary::cube(scene, p + Vec3{.08F, .033F, 0}, {.091F, .024F, .24F}, bestiary::pale,
                           .52F, false);
        const float angle = seconds * 2.4F + k;
        bestiary::cube(scene, huntStart + Vec3{.2F * sign, .5F + .21F * std::sin(angle), -k * .61F},
                       {.08F, .08F, .08F}, bestiary::violet, angle, true);
    }
}
} // namespace dangerous_cavern::knockwater
