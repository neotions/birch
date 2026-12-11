#pragma once

#include "dungeon_world.hpp"
#include "birch/render.hpp"

#include <algorithm>
#include <cmath>

namespace dangerous_cavern {

// Pure presentation: the main fall is independent of the sluice state.
// Fixed counts keep screen clutter and per-frame work bounded.
inline void draw_dungeon_air(birch::DrawList &draw,birch::Vec3 eye,float seconds,float drainPhase) {
    using namespace birch;
    unsigned remaining=64;
    const auto particle=[&](Vec3 p,Vec3 size,Color tint) {
        if (!remaining || !(tint.a>0.F))
            return;
        const auto d2=lengthSquared(p-eye);
        if (d2<.50F || d2>196.F)
            return;
        tint.a*=std::clamp((196.F-d2)/112.F,0.F,1.F);
        const auto first=draw.vertices.size();
        draw.box(p-size*.5F,size,tint);
        for (auto n=first;n<draw.vertices.size();++n)
            draw.vertices[n].normal=kEmissiveWorldNormal;
        --remaining;
    };
    const auto unit=[](unsigned seed) {
        seed=(seed^(seed>>16U))*0x7feb352dU;
        seed=(seed^(seed>>15U))*0x846ca68bU;
        return static_cast<float>((seed^(seed>>16U))&0xffffU)/65535.F;
    };
    const auto foot=dungeon::waterfallFoot;
    const auto top=dungeon::waterfallTop;
    const auto mark=[&](Vec3 p,Vec3 size,Color tint) {
        const auto first=draw.vertices.size();
        draw.box(p-size*.5F,size,tint);
        for (auto n=first;n<draw.vertices.size();++n)
            draw.vertices[n].normal=kEmissiveWorldNormal;
    };
    if (lengthSquared(eye-(foot+top)*.5F)<42.F*42.F) {
        const auto span=top.y-foot.y;
        // An irregular curtain gives the fall a silhouette from across the
        // shaft; separately timed white streaks make the direction readable.
        for (unsigned ribbon=0;ribbon<7;++ribbon) {
            const auto u=static_cast<float>(ribbon)-3.F;
            const auto p=foot+Vec3{u*.43F,span*.5F,.11F*std::sin(seconds+u)+u*.12F};
            mark(p,{.49F,span,.20F+.065F*std::abs(u)}, {.20F,.56F,.68F,.20F});
        }
        for (unsigned i=0;i<68;++i) {
            const auto seed=113U+i*179U;
            const auto t=seconds*(.22F+.13F*unit(seed))+unit(seed+1U);
            const auto phase=t-std::floor(t);
            const auto x=(unit(seed+2U)-.5F)*2.7F;
            const auto z=(unit(seed+4U)-.5F)*.49F+x*.27F;
            const auto p=foot+Vec3{x,span*(1.F-phase)+.42F,z};
            mark(p,{.034F+.046F*unit(seed+9U),.45F+1.55F*phase,.042F},
                   {.67F,.88F,.96F,.36F*std::sin(3.141593F*phase)});
        }
        for (unsigned i=0;i<35;++i) {
            const auto seed=307U+i*71U;
            const auto t=seconds*(.40F+.20F*unit(seed))+unit(seed+1U);
            const auto phase=t-std::floor(t), angle=6.283185F*unit(seed+2U);
            const auto p=foot+Vec3{std::cos(angle)*(1.F+3.1F*phase),
                .067F+.48F*std::sin(3.141593F*phase),std::sin(angle)*(1.F+3.1F*phase)};
            mark(p,{.11F+.40F*phase,.038F,.10F+.20F*phase},
                   {.59F,.84F,.92F,.48F*(1.F-phase)});
        }
    }
    const auto channel=dungeon::terrain::box(dungeon::terrain::sideChannel);
    const auto center=(channel.min+channel.max)*.5F;
    if (drainPhase<1.F&&lengthSquared(eye-center)<15.F*15.F) {
        const auto surface=std::lerp(channel.max.y,channel.min.y+.026F,drainPhase);
        const auto size=channel.max-channel.min;
        mark({center.x,surface,center.z},{size.x,.024F,size.z},{.25F,.60F,.70F,.39F*(1.F-drainPhase)});
        for (unsigned i=0;i<12;++i) {
            const auto t=seconds*.46F+unit(i*61U);
            mark({channel.min.x+size.x*(t-std::floor(t)),surface+.022F,
                  channel.min.z+size.z*unit(33U+i*761U)},
                 {.32F,.028F,.075F},{.54F,.86F,.89F,.42F*(1.F-drainPhase)});
        }
    }
    for (unsigned i=0;i<dungeon::fixtures.size() && remaining;++i) {
        const auto &lamp=dungeon::fixtures[i];
        if (lengthSquared(lamp.position-eye)>255.F)
            continue;
        const auto t=lamp.tint/std::max(1.F,std::max({lamp.tint.x,lamp.tint.y,lamp.tint.z}));
        for (unsigned n=0;n<12U && remaining;++n) {
            const unsigned seed=71U+i*137U+n*37U;
            const auto phase=unit(seed);
            const auto clock=seconds*(.35F+.18F*phase)+phase*6.283185F;
            const auto p=lamp.position+Vec3{
                (unit(seed+1U)-.5F)*5.3F+.27F*std::sin(clock),
                -.4F-1.55F*unit(seed+8U)+.24F*std::sin(clock*.64F),
                (unit(seed+4U)-.5F)*5.3F+.30F*std::cos(clock*.85F)};
            const auto size=.017F+.026F*unit(seed+12U);
            const auto opacity=(.20F+.20F*phase)*(.72F+.28F*std::sin(clock));
            particle(p,{size,size,size},{.46F+.36F*t.x,.39F+.38F*t.y,.35F+.39F*t.z,opacity});
        }
    }
}
} // namespace dangerous_cavern
