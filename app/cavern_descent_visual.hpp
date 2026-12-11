#pragma once

#include "cavern_dungeon_visual.hpp"
#include "../games/dangerous_cavern/opening_study_visual.hpp"
#include "../games/dangerous_cavern/descent_interactions.hpp"

namespace birch::app {
inline bool draw_descent_prop(DrawList &scene,const WorldFigure &figure,
                              const dangerous_cavern::descent::DescentInteractions &run) {
    using namespace dangerous_cavern::descent;
    if (figure.name=="Sluice wheel"||figure.name=="Zipline grip") return true;
    if (figure.name=="Return stone") {
        const Vec3 p=bossReturn;
        scene.box(p+Vec3{-.47F,0,-.43F},{.94F,.27F,.86F},{.28F,.29F,.31F,1});
        scene.box(p+Vec3{-.33F,.25F,-.29F},{.66F,.37F,.58F},{.39F,.36F,.34F,1});
        scene.box(p+Vec3{-.25F,.62F,-.23F},{.50F,.13F,.46F},{.25F,.30F,.32F,1});
        for(float z:{-.14F,.08F})
            scene.box(p+Vec3{-.247F,.446F,z},{.028F,.04F,.092F},{.54F,.41F,.29F,1});
        return true;
    }
    if (figure.name!="Key chest") return false;
    const auto center=(figure.bounds.min+figure.bounds.max)*.5F;
    std::size_t room=0;
    while(room<rooms.size()&&lengthSquared(center-rooms[room].chest)>.4F) ++room;
    if(room==rooms.size()) return false;
    const auto origin=rooms[room].chest;
    const Color wood{.40F,.28F,.16F,1},band{.24F,.21F,.16F,1},brass{.62F,.46F,.22F,1};
    scene.box(origin+Vec3{-.42F,.03F,-.33F},{.84F,.34F,.66F},wood);
    for(float x:{-.33F,.25F})
        scene.box(origin+Vec3{x,.038F,-.345F},{.08F,.33F,.69F},band);
    const auto first=scene.vertices.size();
    scene.box({-.44F,0,-.68F},{.88F,.12F,.68F},wood);
    for(float x:{-.33F,.25F})
        scene.box({x,0,-.69F},{.08F,.128F,.70F},band);
    const auto lock=scene.vertices.size();
    scene.box({-.073F,.01F,-.71F},{.146F,.14F,.040F},run.chest_ready(room)?Color{.92F,.69F,.27F,1}:brass);
    const float a=-1.30F*run.chest_phase(room);
    const auto turn=[s=std::sin(a),c=std::cos(a)](Vec3 p){return Vec3{p.x,c*p.y-s*p.z,s*p.y+c*p.z};};
    for(std::size_t i=first;i<scene.vertices.size();++i) {
        auto &vertex=scene.vertices[i];
        vertex.position=origin+Vec3{0,.37F,.34F}+turn(vertex.position);
        vertex.normal=(i>=lock&&run.chest_ready(room))?kEmissiveWorldNormal:turn(vertex.normal);
    }
    return true;
}

inline void draw_descent_landmarks(DrawList &scene,DrawList &air, Vec3 eye,float time,
                                   const dangerous_cavern::descent::DescentInteractions &run) {
    using namespace dangerous_cavern;
    using namespace descent;
    constexpr Color iron{.23F,.29F,.30F,1}, brass{.63F,.39F,.18F,1};
    const auto rim=wheel+Vec3{0,1.08F,0};
    if(lengthSquared(eye-rim)<20.F*20.F) {
        scene.box(wheel+Vec3{-.32F,0,-.19F},{.64F,.18F,.38F},iron);
        dungeon_beam(scene,wheel,rim,.20F,iron);
        constexpr float segment=.5235988F;
        const auto rad=[&](float a){return rim+Vec3{.49F*std::cos(a),.49F*std::sin(a),0.F};};
        for(int i=0;i<12;++i) {
            const float a=(float(i)+run.wheel_phase()*12.F)*segment;
            dungeon_beam(scene,rad(a),rad(a+segment),.068F,brass);
            if(i%2==0) dungeon_beam(scene,rim,rad(a),.050F,iron);
        }
        scene.box(rim-Vec3{.10F,.10F,.09F},{.20F,.20F,.18F},brass);
        dungeon_beam(scene,rim+Vec3{0,0,.14F},rim+Vec3{-.15F,-.37F,.14F},.072F,brass);
    }
    const auto fitting=Vec3{0,2.05F,0};
    dungeon_beam(scene,zipBoard+fitting,zipLand+fitting,.040F,iron);
    for(auto p:{zipBoard,zipLand})
        dungeon_beam(scene,p,p+fitting,.100F,iron);
    const auto trolley=run.trolley_position()+fitting;
    scene.box(trolley-Vec3{.17F,.06F,.10F},{.34F,.12F,.20F},brass);
    dungeon_beam(scene,trolley,trolley-Vec3{0,.45F,0},.05F,iron);

    // Sparse wet air. No plant contributes emissive light.
    for (std::size_t r=0;r<rooms.size();++r) {
        auto c=rooms[r].center;
        if (lengthSquared(eye-c)>13.F*13.F) continue;
        for (int i=0;i<16;++i) {
            const float k=float(i);
            const float phase=time*(r==1?.61F:.25F)+k*.618034F;
            const float age=phase-std::floor(phase);
            const float x=std::sin(k*7.187F)*2.2F;
            const float z=std::cos(k*3.119F)*1.8F;
            const auto p=c+Vec3{x+.11F*age,2.85F*(1.F-age)+.12F,z};
            const Color tint=r==1?Color{.30F,.54F,.57F,.35F}:Color{.39F,.36F,.29F,.23F};
            const Vec3 size{.015F,r==1?.073F:.021F,.015F};
            air.box(p,size,tint);
        }
    }
    // The boss chamber contains a dormant arch but no actors. Three inset
    // seal studs come alive one at a time, without lighting the whole room.
    if(lengthSquared(eye-seal)<16.F*16.F) for(unsigned i=0;i<rooms.size();++i) {
        const auto p=seal+Vec3{.23F,1.01F+.18F*float(i),.58F};
        if(i<run.keys()) opening::glint(scene,p,{.07F,.083F,.083F},{.90F,.52F,.18F,1.F});
        else scene.box(p-Vec3{.03F,.04F,.04F},{.06F,.08F,.08F},iron);
    }
}
}
