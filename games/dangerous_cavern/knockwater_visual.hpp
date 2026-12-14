#pragma once

#include "knockwater_enemy_visual.hpp"
#include "knockwater_lights.hpp"
#include "knockwater_props.hpp"

namespace dangerous_cavern::knockwater::art {
using bestiary::cube;
using birch::Color;
using birch::DrawList;
constexpr Color oak{.33F, .17F, .09F, 1}, brass{.87F, .55F, .25F, 1}, iron{.18F, .23F, .28F, 1};
constexpr Color warm{1, .66F, .24F, 1}, ice{.46F, .89F, 1, 1}, silver{.74F, .8F, .78F, 1};
constexpr Color violet{.61F, .36F, .97F, 1}, green{.38F, .58F, .18F, 1};

inline void lamp(DrawList &out, Vec3 p, Color color) {
    cube(out, p, {.19F, .26F, .19F}, color, 0, true);
    for (float h : {-.17F, .17F})
        cube(out, p + Vec3{0, h, 0}, {.27F, .08F, .27F}, iron, 0);
    for (float dx : {-.1F, .1F})
        for (float dz : {-.1F, .1F})
            cube(out, p + Vec3{dx, 0, dz}, {.027F, .29F, .027F}, brass, 0);
}

inline void wand(DrawList &out, Vec3 p, Color head) {
    cube(out, p, {.074F, .71F, .074F}, oak, .37F);
    cube(out, p + Vec3{0, .31F, 0}, {.16F, .11F, .16F}, brass, .37F);
    cube(out, p + Vec3{0, .48F, 0}, {.16F, .23F, .16F}, head, .75F, true);
    for (float s : {-1.F, 1.F})
        cube(out, p + Vec3{.11F * s, .42F, 0}, {.052F, .18F, .08F}, silver, 0);
}
inline void brook(DrawList &out, Vec3 eye, bool claim) {
    const auto gateLight = threshold();
    if (lengthSquared(eye - gateLight) < 32.F * 32.F) {
        cube(out, gateLight - Vec3{0, .64F, 0}, {.24F, 1.28F, .24F}, oak, 0);
        lamp(out, gateLight, warm);
    }
    const auto hearth = hearth_wand();
    if (lengthSquared(eye - hearth) < 20.F * 20.F) {
        if (claim)
            wand(out, hearth, ice);
        else
            cube(out, hearth - Vec3{0, .15F, 0}, {.35F, .17F, .29F}, {.24F, .4F, .45F, 1}, .3F);
    }
}

// Each viewer can approach the hut through either door. Ned turns to
// listen without moving the brazier, the interaction volume or the camera.
struct FisherPose {
    float yaw{}, time{-1.F};
    float face(Vec3 toPlayer, float now) {
        constexpr float tau = 6.2831853F;
        const float distance = lengthSquared(toPlayer);
        const float goal = distance < 16.F && distance > .01F ? std::atan2(-toPlayer.x, toPlayer.z) : 0.F;
        const float step = 8.F * std::max(0.F, now - time);
        if (time < 0 || now < time) yaw = goal;
        else yaw = std::remainder(yaw + std::clamp(std::remainder(goal - yaw, tau), -step, step), tau);
        time = now;
        return yaw;
    }
};

inline void station(DrawList &out, Station station, const ExpeditionView &v, const Personal &p,
                    float t, Vec3 eye, FisherPose &fisher) {
    const auto at = station.feet;
    const auto block = [&](Vec3 offset, Vec3 size, Color color, bool glow = false) {
        cube(out, at + offset, size, color, 0, glow);
    };
    switch (station.use) {
    case Use::track:
        // Cloven and sunk into the shore. Only the wet tracks touch water.
        for (float side : {-1.F, 1.F})
            cube(out, at + Vec3{side * .075F,.035F,0}, {.1F,.029F,.31F}, ice, side * .22F, true);
        return;
    case Use::echo:
        for (int i = 0; i < 5; ++i) {
            const float angle = t * .82F + static_cast<float>(i) * 1.25664F;
            block({.19F * std::sin(angle), .53F + .19F * std::cos(angle), 0},
                  {.071F,.071F,.071F}, violet, true);
        }
        return;
    case Use::releaseTrunk: {
        // The mooring and the trunk are separate. The latter is replaced
        // by the collision-bearing terrain when the edit is acknowledged.
        for (float s : {-1.F, 1.F}) {
            block({s * .52F, .52F, .41F}, {.21F, 1.12F, .22F}, oak);
            block({s * .52F, 1.11F, .41F}, {.29F, .095F, .29F}, brass);
        }
        if (v.openings & 2)
            return;
        block({0, .67F, 6.5F}, {.87F, .76F, 13.F}, oak);
        block({0, .68F, -.045F}, {.7F, .62F, .13F}, {.72F, .51F, .28F, 1});
        block({0, .72F, -.12F}, {.39F, .37F, .056F}, brass);
        for (int i = 0; i < 13; ++i) {
            const auto z = static_cast<float>(i);
            block({i % 2 ? .27F : -.27F, 1.04F, .45F + z},
                  {.22F, .11F, .95F}, i % 3 ? iron : oak);
        }
        for (float z : {.27F, .39F, .51F})
            block({0, 1.08F, z}, {1.2F, .07F, .08F}, brass);
        block({0, 1.17F, .39F}, {.19F, .19F, .41F}, warm, true);
        return;
    }
    case Use::log:
    case Use::plate:
    case Use::load:
    case Use::hammer:
    case Use::feed:
    case Use::board:
    case Use::recall: {
        const bool active = station.use == Use::hammer                           ? v.fishery != 0
                            : station.use == Use::feed                           ? v.fishery >= 2
                            : station.use == Use::log                              ? v.openings & 1
                            : station.use == Use::plate                            ? v.openings & 4
                            : station.use == Use::board                         ? (v.rig & 1) && v.cage == cageTop
                            : station.use == Use::recall                        ? (v.rig & 1) && v.cage == cageBottom
                                                                                   : v.rig & 1;
        block({0, .41F, 0}, {.54F, .82F, .48F}, oak);
        block({0, .87F, 0}, {.67F, .12F, .59F}, brass);
        block({0, 1.02F, 0}, {.16F, .34F, .16F}, iron);
        const float tilt = active ? .24F : -.24F;
        block({tilt * .5F, 1.2F, 0}, {.34F, .09F, .08F}, iron);
        block({tilt, 1.28F, 0}, {.17F, .19F, .22F}, active ? ice : warm, true);
        if (station.use == Use::hammer) {
            const float swing = active ? std::max(0.F, std::sin(t * 3.6F)) : 0.F;
            block({-.36F, 1.52F + swing * .26F, 0}, {.58F, .27F, .27F}, oak);
            block({-.58F, 1.47F + swing * .26F, 0}, {.22F, .49F, .34F}, iron);
        }
        return;
    }
    case Use::west:
    case Use::east: {
        const unsigned bank = station.use == Use::east ? 1U : 0U;
        const bool caught = gill_exposed(v, bank);
        for (unsigned i = 0; i < 4; ++i) {
            const float k = static_cast<float>(i);
            block({0, .15F + .3F * k, 0}, {.92F - k * .13F, .3F, .85F - k * .12F},
                  i == 2 ? brass : iron);
        }
        const bool calling = v.fishery == 2 && !(v.snags & (1U << bank));
        block({0, 1.22F, 0}, {.25F, .06F, .25F}, caught ? ice : calling ? warm : iron, calling);
        if (caught) {
            const float tug = .08F * std::sin(t * 12.F);
            block({0, 1.35F + tug, 0}, {.055F,.24F,.055F}, silver, true);
            block({0, 1.48F + tug, 0}, {.44F,.08F,.08F}, ice, true);
        }
        return;
    }
    case Use::torch:
        for (float x : {-.39F,.39F}) {
            block({x, .79F, -.18F}, {.13F, 1.58F, .15F}, oak);
            block({x, 1.56F, -.18F}, {.16F, .09F, .18F}, brass);
        }
        block({0, 1.62F, -.18F}, {.93F,.08F,.15F}, oak);
        for (float x:{-.35F,.35F}) block({x,.5F,0},{.11F,1.F,.19F},oak);
        for (float y:{.28F,.83F}) block({0,y,0},{.82F,.12F,.22F},brass);
        for (float x:{-.22F,0.F,.22F}) {
            block({x,.86F,.1F},{.065F,.86F,.065F},oak);
            block({x,1.27F,.1F},{.13F,.18F,.13F},x==0 ? warm:iron,x==0);
        }
        for (int i=0; i<4; ++i) {
            const float f = std::fmod(t * 1.4F + i * .25F, 1.F);
            const float side = .055F * (1.F-f);
            block({.057F * std::sin(9.F*f),1.35F+.4F*f,.11F}, {side,side,side},warm,true);
        }
        return;
    case Use::supper: {
        const float yaw = fisher.face(eye - (at + Vec3{0,1.5F,0}), t);
        const float c = std::cos(yaw), s = std::sin(yaw);
        const auto body = [&](Vec3 offset, Vec3 size, Color color) {
            const Vec3 pos{offset.x*c - offset.z*s, offset.y, offset.x*s + offset.z*c};
            cube(out, at + pos, size, color, yaw);
        };
        body({0,.4F,0},{.46F,.8F,.36F},iron);
        body({0,1.01F,0},{.57F,.65F,.41F},brass);
        body({0,1.48F,0},{.4F,.4F,.4F},{.81F,.53F,.36F,1});
        body({0,1.36F,.19F},{.34F,.24F,.14F},silver);
        body({0,1.7F,0},{.47F,.18F,.46F},iron);
        for (float x:{-.1F,.1F}) body({x,1.51F,.21F},{.05F,.06F,.02F},iron);
        block({0,.48F,.44F},{.54F,.16F,.42F},oak);
        block({0,.65F,.44F},{.38F,.24F,.33F},iron);
        block({0,.78F,.44F},{.33F,.026F,.29F},warm,v.fishery>=3 && !p.supperTaken);
        // Ned taps the rim twice, waits, then listens for the answer.
        for (float x : {-.33F,.33F})
            body({x,1.02F,.15F},{.13F,.31F,.26F},brass);
        {
            const float beat = std::fmod(t, 4.F);
            const float tap = c < .95F ? 0.F :
                std::max(0.F, 1.F - 8.F * std::min(std::abs(beat-.4F), std::abs(beat-.81F)));
            body({.27F,.98F-.09F*tap,.33F},{.19F,.14F,.15F},bestiary::cream);
            body({.16F,.945F-.09F*tap,.39F},{.31F,.033F,.055F},silver);
            body({.047F,.93F-.09F*tap,.415F},{.10F,.057F,.098F},iron);
        }
        return;
    }
    case Use::supply:
    case Use::ice: {
        const bool chest = station.use == Use::ice;
        block({0,.34F,0},{.78F,.63F,.65F},chest ? iron : oak);
        for (float x : {-.28F,.28F}) block({x,.33F,0},{.05F,.67F,.68F},brass);
        if (chest) {
            block({0,.72F,0},{.84F,.14F,.7F},p.wand ? iron : silver);
            if (p.eligible && !p.wand) wand(out,at+Vec3{0,1.19F,0},ice);
        } else if (!p.potion) {
            block({0,.83F,0},{.23F,.34F,.23F},{.27F,.82F,.36F,1},true);
            block({0,1.05F,0},{.1F,.12F,.1F},brass);
        }
        return;
    }
    case Use::replay:
        for (int i = 0; i < 4; ++i) {
            const auto k = static_cast<float>(i);
            block({0, 1.04F - .09F * k, 0}, {.26F + k * .1F, .09F, .26F + k * .1F}, brass);
        }
        block({0, .65F, 0}, {.1F, .16F, .1F}, v.complete ? warm : iron, v.complete);
        block({0, 1.16F, 0}, {.93F, .12F, .14F}, oak);
        for (float x : {-.39F, .39F})
            block({x, .57F, 0}, {.11F, 1.14F, .11F}, oak);
        return;
    default:
        block({0, .42F, 0}, {.36F, .84F, .35F}, iron);
        block({0, .81F, 0}, {.5F, .09F, .5F}, brass);
        lamp(out, at + Vec3{0, 1.08F, 0}, station.use == Use::descend && !v.cleared ? iron : ice);
    }
}

inline void light_sources(DrawList &scene, DrawList &air, Vec3 eye, float t) {
    for (const auto &light : caveLights) {
        const auto p = light.origin;
        if (light.kind == Beacon::landmark || lengthSquared(eye - p) > 47.F * 47.F)
            continue;
        if (light.kind == Beacon::post) {
            // Recovered fishery lanterns hang from a bent iron hook.
            cube(scene, p + Vec3{-.34F, -.74F, 0}, {.15F, 2.27F, .14F}, oak, 0);
            cube(scene, p + Vec3{-.12F, .31F, 0}, {.64F, .067F, .085F}, iron, 0);
            cube(scene, p + Vec3{0, .23F, 0}, {.043F, .18F, .043F}, brass, 0);
            lamp(scene, p, warm);
        } else if (light.kind == Beacon::caps) {
            const float phase = p.x * 8.63F + p.z;
            const auto rootCell = [](float x) { return (std::floor(x * 3.F) + .5F) / 3.F; };
            const Vec3 centre{rootCell(p.x), p.y, rootCell(p.z)};
            // Silt caps catch insects in the dark. Their jointed stems are
            // rooted residents, here we draw the luminous gills and gnats.
            for (int i = -1; i <= 1; ++i) {
                const auto root = centre + Vec3{.23F * i, -.11F * std::abs(i), .11F * i};
                const float beat = .63F + .16F * std::sin(phase + t * .88F + i);
                cube(scene, root, {.19F, .045F, .18F}, {.17F, beat, .54F, 1}, phase, true);
                cube(scene, root + Vec3{0, .04F, 0}, {.14F, .038F, .12F}, iron, phase);
            }
            for (int i = 0; i < 4; ++i) {
                const auto a = t * .87F + i * 1.62F + phase;
                cube(air, p + Vec3{.49F * std::sin(a), .54F + .41F * std::cos(a * 1.56F),
                                   .56F * std::cos(a * .67F)},
                     {.03F, .036F, .045F}, {.47F, .82F, .51F, .78F}, a, true);
            }
        } else {
            const auto tint = light.power == amethyst ? violet : ice;
            for (int i = -2; i <= 2; ++i) {
                const auto k = static_cast<float>(i);
                const float h = .93F - .24F * std::abs(k) + .12F * std::sin(p.z + k);
                const auto base = p + Vec3{k * .24F, -.95F, .12F * std::sin(i * 2.F)};
                cube(scene, base + Vec3{0, h * .5F, 0}, {.21F, h, .23F}, iron, k);
                cube(scene, base + Vec3{0, h, 0}, {.16F, .073F, .14F},
                     {tint.r * .68F, tint.g * .74F, tint.b * .83F, 1}, k, true);
            }
        }
    }
}

inline void eddy(DrawList &air, Vec3 p, float phase, Color c) {
    const float radius = .14F + .89F * phase;
    c.a = .66F * (1.F - phase);
    for (int j = 0; j < 15; ++j) {
        const auto a = j * .41888F;
        cube(air, p + Vec3{radius * std::cos(a), .017F, radius * std::sin(a)},
             {.051F, .015F, .32F * radius}, c, a, true);
    }
}

inline void shoal(DrawList &scene, DrawList &air, unsigned fisheryStage, float t) {
    // Travel along the water beside the plank walk, just clear of the wheel.
    if (fisheryStage >= 3)
        return;
    const Vec3 wheel{424.7F, 140.F, 95.2F}, pool{432.5F, 140.F, 82.8F};
    for (int i=0; i<9; ++i) {
        const float k = static_cast<float>(i);
        const float u = std::fmod(t * .18F + k * .38197F, 1.F);
        const float reach = fisheryStage == 2 ? u : fisheryStage == 1 ? .42F*(1.F-u) : .26F;
        const float yaw = fisheryStage ? (fisheryStage == 1 ? 2.13F : -1.01F) : t + k;
        auto p = lerp(wheel, pool, reach);
        p.x += .58F * std::sin(k * 2.1F + u * 7.F);
        p.z += .44F * std::cos(k * 4.1F + u * 4.F);
        if (!fisheryStage) {
            p.x += std::sin(yaw);
            p.z -= std::cos(yaw);
        }
        const float jump = fisheryStage ? std::max(0.F, std::sin(13.F*u)) : 0.F;
        p.y += .24F * jump - .071F;
        cube(scene, p, {.36F,.11F,.105F}, silver, yaw);
        cube(scene, p+Vec3{0,.043F,0}, {.27F,.045F,.09F}, ice, yaw, fisheryStage != 0);
        cube(scene, p-Vec3{.21F*std::cos(yaw),0,.21F*std::sin(yaw)}, {.09F,.17F,.056F}, brass, yaw);
        if (jump>.82F)
            eddy(air, {p.x,140.01F,p.z}, (jump-.82F)*1.8F, ice);
    }
}

inline void cathedral_foam(DrawList &air, bool open, float t) {
    // A narrow line of irregular flecks crosses the plunge pool. Once
    // released, scraps of bark flow back towards the new crossing.
    for (int i = 0; i < 39; ++i) {
        const float k = static_cast<float>(i);
        const float z = std::fmod(k * 2.31F + t * (1.F + .12F * std::sin(k)), 7.3F);
        const float lateral = .33F * std::sin(k * .83F) + .46F * std::cos(z * .78F);
        const Vec3 pos{407.46F + lateral, 94.02F, open ? 176.61F + z : 183.92F - z};
        cube(air, pos, {.078F, .039F, i % 3 ? .21F : .13F},
             open && i % 3 == 0 ? brass : Color{.62F, .87F, .92F, .78F}, .16F * lateral, true);
    }
    if (!open) {
        // A second current bends toward the dry ledge around the curtain.
        for (int i=0; i<23; ++i) {
            const float f=std::fmod(t*.13F + i*.38197F, 1.F);
            const auto p=Vec3{406.F-3.12F*std::sin(f*3.14F),94.024F,184.F-8.F*f};
            cube(air, p+Vec3{.17F*std::sin(4.2F*i),0,0}, {.067F,.026F,.23F},
                 {.69F,.95F,1.F,.72F}, -.88F*std::cos(f*3.14F), true);
        }
    }
}

inline void upfall(DrawList &scene, DrawList &air, float seconds) {
    // Seen through a narrowing cleft: staggered ridges, the opposite
    // shore and a lake overhead. The immutable stone behind is the boundary.
    const auto centre = portal + Vec3{2.49F, 0, 0};
    const auto strip = [&](float x, float z, float base, float end, float thickness, Color tint) {
        if (end <= base)
            return;
        cube(scene, centre + Vec3{x, .5F * (end + base), z},
             {thickness, end - base, .209F}, tint, 0, true);
    };
    for (int i = -14; i <= 14; ++i) {
        const float k = static_cast<float>(i);
        const float z = k * .207F;
        const auto terrace = [](float h) { return std::round(h * 5.F) * .2F; };
        const float base = std::max(-.1F, terrace(1.06F * std::abs(z) + .3F * std::sin(k) - .58F));
        const float roof = terrace(8.42F - .12F * z * z + .23F * std::sin(.78F * k));
        const float lake = terrace(7.28F + .23F * std::sin(.8F * k + seconds * .91F));
        const float sheen = .54F + .08F * std::cos(k * .45F + seconds * .73F);
        strip(.03F, z, base, roof, .12F, {sheen, .55F, .95F, 1});
        strip(-.08F, z, lake, roof, .16F, {.24F, .45F, .86F, 1});
        strip(-.14F, z, lake, lake + .1F, .15F, {.47F, .87F, 1, 1});
        const float pendant = terrace(1.54F + .63F * std::sin(1.71F * k) +
                                       .46F * std::cos(k * .55F) + .21F * z);
        strip(-.11F, z, lake - pendant, lake, .1F, {.8F, .78F, .97F, 1});
        strip(-.17F, z, lake - .63F * pendant, lake - .11F, .1F, {.94F, .87F, .92F, 1});
        const float ridge = terrace(2.98F + .48F * std::cos(.65F * k) + .16F * z * z);
        strip(-.13F, z, base, ridge, .11F, {.39F, .41F, .81F, 1});
        const float cliff = terrace(base + .48F + .25F * std::cos(.93F * k));
        strip(-.23F, z, base, cliff, .18F, {.23F, .26F, .56F, 1});
        if (std::abs(i) >= 3) {
            const float path = i < 0 ? 3.34F : 3.4F + k * .18F;
            strip(-.25F, z, path - .28F, path, .245F, {.36F, .32F, .61F, 1});
            strip(-.29F, z, path, path + .075F, .26F, {.83F, .83F, 1, 1});
        }
        // The moving water is under the upper shore. A cut lip shifts
        // one voxel at a time rather than stretching the stone silhouette.
        if (std::abs(i) <= 10 && i % 3 == 0)
            strip(-.23F, z, lake + .16F, lake + .3F, .34F, {.39F, .64F, .95F, 1});
    }
    for (float z : {-1.17F,.61F,1.13F}) {
        const float root=7.24F;
        strip(-.36F,z,root-1.55F,root,.12F,{.22F,.17F,.34F,1});
        for(int n=0;n<3;++n)
            cube(scene,centre+Vec3{-.41F,root-1.08F-.28F*n,z},
                 {.13F,.34F,.87F-.26F*n},{.37F,.32F,.62F,1},0,true);
    }
    for (float s : {-1.F, 1.F}) {
        cube(scene, centre + Vec3{-.46F, 3.69F, -1.56F + .31F * s},
             {.13F, .76F, .14F}, {.19F, .2F, .49F, 1}, 0, true);
        cube(scene, centre + Vec3{-.46F, 4.08F, -1.56F + .23F * s},
             {.15F, .15F, .19F}, {.18F, .2F, .42F, 1}, 0, true);
    }
    cube(scene, centre + Vec3{-.46F, 4.2F, -1.56F}, {.14F, .13F, .42F},
         {.17F, .17F, .38F, 1}, 0, true);

    // A line of fish bursts from the near pool into the inverted one.
    // The ring starts on the same clock as the corresponding fish.
    for (int i = 0; i < 4; ++i) {
        const float k = static_cast<float>(i);
        const float age = std::fmod(seconds + 1.31F * k, 5.24F);
        const float z = .18F * std::sin(k * 2.7F);
        const Vec3 origin = centre + Vec3{-1.27F, 0, z};
        if (age < 1.22F)
            eddy(air, origin, age / 1.22F, ice);
        const Vec3 point = origin + Vec3{.14F * age, 1.38F * age, .21F * std::sin(age * 2.6F)};
        cube(scene, point, {.12F, .34F, .16F}, silver, .35F, true);
        cube(scene, point + Vec3{-.06F, .012F, .043F}, {.05F, .19F, .09F}, ice, 0, true);
        cube(scene, point + Vec3{-.071F, .093F, -.011F}, {.04F, .048F, .045F}, iron, 0, true);
        cube(scene, point + Vec3{0, -.22F, -.05F * std::sin(seconds * 8 + k)},
             {.08F, .12F, .24F}, warm, 0, true);
    }
    for (int i = 0; i < 47; ++i) {
        const float k = static_cast<float>(i);
        const float y = std::fmod(k * 1.27F + seconds * (.9F + .08F * std::sin(k)), 7.23F);
        const auto p = centre + Vec3{-1.1F + .25F * std::cos(k), y,
                                     (.17F + y * .085F) * std::sin(k * 4.77F)};
        cube(air, p, {.047F, .12F, .069F}, i % 3 ? ice : violet, 0, true);
    }
}

inline void footfalls(DrawList &air, const Enemy &e, float seconds) {
    if (e.frozen || (e.action != rush && e.action != pursue))
        return;
    const Vec3 forward{std::cos(e.yaw), 0, std::sin(e.yaw)};
    const Vec3 right{-forward.z, 0, forward.x};
    if (e.species == Species::hart) {
        // A cloven hoof kicks up a short spray only where it actually
        // enters the shallow ford. Echoes leave the water undisturbed.
        if (std::abs(e.feet.y - hart.y) > .4F)
            return;
        const float stride = seconds * (e.action == rush ? 16.F : 11.F);
        for (float side : {-1.F, 1.F}) {
            const float age = std::fmod(stride + (side < 0 ? 4.71239F : 1.57080F), 6.28319F);
            if (age > 3.F)
                continue;
            const auto heel = e.feet + forward * (1.34F - age * .49F) + right * (side * .33F);
            if (std::abs(heel.x - hart.x) >= 3.F || std::abs(heel.z - hart.z) >= 9.5F)
                continue;
            for (int j = 0; j < 6; ++j) {
                const float f = age / (2.F + .2F * j);
                if (f >= 1.F)
                    continue;
                auto p = heel + right * (side * f * (.35F + .08F * j)) - forward * (f * .15F * j);
                p.y = hart.y + .35F + f * (1.F - f) * (1.1F + .22F * j);
                cube(air, p, {.047F, .069F, .047F}, {.36F, .7F, .89F, .78F - .5F * f}, age, true);
            }
        }
    } else if (e.feet.y > 79 && e.feet.y < 96 && e.feet.x > 140 && e.feet.x < 380 &&
               e.feet.z > 174 && e.feet.z < 250 && (e.species != Species::skipper || e.action != rush)) {
        // A wake of pale sediment in the rib beds breaks up the shadows
        // behind moving scavengers and settles before the next charge.
        for (int j = 0; j < 8; ++j) {
            const float k = static_cast<float>(j);
            const float f = std::fmod(seconds * 1.8F + k * .381F, 1.F);
            const auto p = e.feet - forward * (.15F + f * 2.35F) +
                           right * ((.31F + f * .42F) * std::sin(k * 2.7F)) +
                           Vec3{0, .046F + f * (1.F - f) * (.42F + k * .073F), 0};
            cube(air, p, {.064F, .043F, .087F}, {.67F, .61F, .46F, .47F * (1.F - f)}, k + f);
        }
    }
}

// Local, short-lived animation only. The authoritative opening bits are
// written by terrain completion. An initial snapshot never replays an edit.
struct CaveCues {
    std::uint32_t generation{};
    std::uint8_t openings{};
    float last{}, rolled{-5.F}, released{-5.F}, lifted{-5.F}, splintered{-5.F};
    bool charging{};
    Vec3 hoofStart{}, hoofEnd{};

    void observe(const ExpeditionView &v, float t) {
        if (v.generation != generation || t < last || t-last > 1.F) {
            *this = CaveCues{};
            generation = v.generation;
            openings = v.openings;
        }
        const unsigned changed = v.openings & ~openings;
        if (changed & 1U) rolled = t;
        if (changed & 2U) released = t;
        if (changed & 4U) lifted = t;
        const auto hartPass = std::ranges::find_if(v.enemies, [](const Enemy &e) {
            return e.species == Species::hart && e.maximum == 0 && (e.action == loadRush || e.action == rush);
        });
        if (v.charge && hartPass != v.enemies.end()) {
            if (!charging) hoofStart = hartPass->feet;
            hoofEnd = hartPass->feet;
            charging = true;
        } else if (charging) {
            if (lengthSquared(hoofEnd-hoofStart) > .25F) splintered = t;
            charging = false;
        }
        openings = v.openings;
        last = t;
    }

    void draw(DrawList &scene, DrawList &air, Vec3 eye, const ExpeditionView &v, float t) {
        observe(v,t);
        if (lengthSquared(eye-timber) < 32.F*32.F && (!(openings&1U) || t-rolled < .84F)) {
            const float f = openings&1U ? (t-rolled)/.84F : 0.F;
            const auto p = timber+Vec3{1.55F+1.6F*f, .66F-.55F*f*f,1.F+2.6F*f*f};
            cube(scene, p, {.64F,.66F,3.26F}, oak,0);
            for (unsigned j=0; j<8; ++j) {
                const float angle = j*.785398F - 4.F*f;
                cube(scene, p+Vec3{.38F*std::cos(angle),.38F*std::sin(angle),0},
                     {.17F,.17F,3.19F}, j%2 ? oak : Color{.45F,.27F,.15F,1}, 0);
            }
            for (float sign : {-1.F,1.F})
                cube(scene,p+Vec3{0,0,1.645F*sign},{.48F,.49F,.055F},bestiary::cream,0);
        }
        if (lengthSquared(eye-logJam)<40.F*40.F && t-released < 2.5F) {
            // Follow the fallen trunk over the length of the bridge shot.
            // Its last few centimetres settle into the committed voxel span.
            const float f = (t-released)/2.5F, tail = 1.F-f;
            const float distance = static_cast<float>(spanLength)/3.F;
            const auto end = Vec3{(static_cast<float>(spanStart.x)+spanWidth*.5F)/3.F,
                                  (static_cast<float>(spanStart.y)+.5F)/3.F,
                                  static_cast<float>(spanStart.z)/3.F+distance*.5F};
            const auto start = logJam + Vec3{0,.51F,6.5F};
            const auto p = lerp(start,end,1.F-tail*tail) +
                           Vec3{.29F*std::sin(f*8.F)*tail, .19F*std::sin(f*3.14F), 0};
            cube(scene,p,{.91F,.32F,distance},oak,0);
            for (int i=0; i<10; ++i)
                cube(scene,p+Vec3{i%2 ? .22F : -.22F,.121F,-5.91F+1.31F*i},
                     {.22F,.083F,1.11F},brass,0);
            for (int i=0; i<38; ++i) {
                const float u=(t-released)*.56F-i*.009F;
                if (u<0 || u>1) continue;
                const auto at=logJam+Vec3{.66F*std::sin(i*2.3F),.21F+1.05F*u*(1.F-u),.4F+37.F*u};
                cube(air,at,{.096F,.058F,.21F},i%4 ? ice : brass, u*2.F, true);
            }
        }
        if (lengthSquared(eye-plate)<34.F*34.F) {
            const float f = openings&4U ? std::min(1.F,(t-lifted)/.56F) : 0.F;
            const float shift = .06F*std::sin(t*3.6F)*(1.F-f);
            const auto hinge = plate + Vec3{-1.51F,2.91F+.58F*f,1.F};
            cube(scene,hinge,{.32F,.35F,3.21F},bestiary::cream,0);
            for (int i=-2; i<=2; ++i) {
                const float drop = (i==0 ? .76F+shift : .43F+.05F*i)*(1.F-f);
                if (drop<.015F) continue;
                cube(scene,hinge+Vec3{0,-.17F-drop*.5F,.59F*i},
                     {.25F,drop,.31F},i==0 ? bestiary::pale : bestiary::cream,0);
            }
            for (int i=0; i<26 && t-lifted<1.16F; ++i) {
                const float u = (t-lifted)*.85F;
                const auto at=plate+Vec3{-1.45F-u*(1.82F+.13F*i), .1F+u*(1.3F-u), 1.F+1.45F*std::sin(5.1F*i)};
                cube(air,at,{.09F,.055F,.07F},{.86F,.8F,.63F,.71F*(1.F-u)},u+i,true);
            }
        }
        if (lengthSquared(eye-roots)<30.F*30.F) {
            if (!(openings&8U))
                for (int i=-2; i<=2; ++i) {
                    const float y = 1.17F + std::abs(i)*.14F;
                    cube(scene, roots+Vec3{1.96F,y,.29F*i}, {.11F,.084F,.30F}, brass,0,true);
                    cube(scene, roots+Vec3{1.95F,y+.13F,.29F*i}, {.12F,.035F,.18F},bestiary::cream,0);
                }
            for (int i=0; i<18 && t-splintered<.69F; ++i) {
                const float u=(t-splintered)*1.4F;
                const auto at=lerp(hoofStart,hoofEnd,.23F+.044F*i)+
                    Vec3{.18F*std::cos(i*3.1F), 1.2F-u*u, u*.94F*std::sin(i*4.8F)};
                cube(air,at,{.14F,.038F,.061F},brass,7.F*u+i,true);
            }
        }
    }
};

inline void expedition(DrawList &scene, DrawList &air, Vec3 eye, const ExpeditionView &v,
                       const Personal &personal, float seconds, FisherPose &fisher, bool ownsMatter = false) {
    light_sources(scene, air, eye, seconds);
    if (lengthSquared(eye-fishery) < 41.F*41.F)
        shoal(scene, air, v.fishery, seconds);
    // A change in the direction of falling is the only clue.
    for (int stage=0;stage<4;++stage) {
        const Vec3 at=stage==0?route[10]:stage==1?logJam:stage==2?route[33]:route[40];
        if (lengthSquared(eye-at)>38.F*38.F) continue;
        for(int i=0;i<5+stage*3;++i) {
            const float t=std::fmod(seconds*.13F+i*.38197F,1.F);
            Vec3 q{2.2F*std::sin(i*4.1F),.3F+5.F*t,2.6F*std::cos(i*2.3F)};
            if(!stage) {q.y=3.F+4.F*std::max(0.F,.5F-t);q.z+=7.F*std::max(0.F,t-.5F);}
            if(stage==1) q.y=2.F+.55F*std::sin(i+.5F*seconds);
            const float edge=stage==3?.117F:.041F;
            cube(air,at+q,{edge,edge*.58F,edge},stage==3?brass:stage==1?ice:silver,t*4.F,true);
        }
    }
    for (const auto &enemy:v.enemies) {
        if(enemy.species!=Species::shade || lengthSquared(enemy.feet-route[40])>25.F*25.F) continue;
        const float t=std::fmod(seconds,7.F);
        const float rise=std::clamp(t,0.F,2.F)+std::max(0.F,t-5.F)*2.F;
        cube(air,enemy.feet+Vec3{.47F,.44F+rise,.1F},{.18F,.065F,.14F},brass,.5F*rise,true);
        break;
    }
    if (lengthSquared(eye - logJam) < 38.F * 38.F)
        cathedral_foam(air, v.openings & 2, seconds);
    for (const auto &e : v.enemies)
        if (lengthSquared(eye - e.feet) < 90.F * 90.F) {
            draw_enemy(scene, air, e, seconds);
            if (lengthSquared(eye - e.feet) < 28.F * 28.F)
                footfalls(air, e, seconds);
        }
    for (const auto &s : stations)
        if (lengthSquared(eye - s.feet) < 55.F * 55.F)
            station(scene, s, v, personal, seconds, eye, fisher);
    for (unsigned i = 0; i < berrySites.size(); ++i) {
        const auto p = plant_at(i);
        if (lengthSquared(eye - p) > 32.F * 32.F)
            continue;
        for (int n = 0; n < 6; ++n) {
            const float a = static_cast<float>(n) * 1.047F;
            cube(scene, p + Vec3{.14F * std::cos(a), .16F, .14F * std::sin(a)}, {.29F, .22F, .13F},
                 green, a);
            if (!(v.berries & (1U << i)))
                cube(scene, p + Vec3{.16F * std::cos(a), .36F, .13F * std::sin(a)},
                     {.091F, .118F, .091F}, {.83F, .16F, .24F, 1}, a);
        }
    }
    if (lengthSquared(eye - v.cage) < 75.F * 75.F) {
        cube(scene, v.cage - Vec3{0, .14F, 0}, {1.8F, .26F, 1.85F}, oak, 0);
        for (float x : {-.81F, .81F})
            for (float z : {-.83F, .83F}) {
                cube(scene, v.cage + Vec3{x, 1.22F, z}, {.09F, 2.5F, .09F}, iron, 0);
                cube(scene, v.cage + Vec3{x, 2.48F, 0}, {.125F, .13F, 1.78F}, brass, 0);
            }
        lamp(scene, v.cage + Vec3{.86F, 1.34F, .83F}, warm);
        for (unsigned i = 0; i <= 128; ++i) {
            const auto p = lerp(cageTop, cageBottom, static_cast<float>(i) / 128.F);
            cube(scene, p + Vec3{0, 2.74F, 0}, {.43F, .14F, .13F}, iron, -.76F);
        }
    }
    draw_tracks(scene, eye, seconds);
    if ((v.cleared || ownsMatter) && lengthSquared(eye - portal) < 40.F * 40.F)
        upfall(scene, air, seconds);
    if (v.complete && lengthSquared(eye - gate) < 50.F * 50.F) {
        const float f = std::fmod(seconds * .1F, 1.F);
        cube(scene, lerp(hart, gate, f) + Vec3{0, 2.6F - 1.1F * f, std::sin(f * 16.F)},
             {.26F, .045F, .17F}, warm, seconds, true);
    }
    if (eye.y < 80 && eye.x < 263 && eye.z > 220) {
        for (int i = 0; i < 110; ++i) {
            const float k = static_cast<float>(i);
            const auto p =
                route[41] + Vec3{std::fmod(3.61F * k, 47.F),
                                 std::fmod(k * 2.47F + seconds * .65F, 12.F), 4.F * std::sin(k)};
            if (lengthSquared(eye - p) < 40.F * 40.F)
                cube(scene, p, {.19F, .04F, .12F}, i % 3 ? brass : ice, k + seconds);
        }
    }
}
} // namespace dangerous_cavern::knockwater::art
