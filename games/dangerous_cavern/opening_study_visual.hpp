#pragma once

#include "opening_study.hpp"

#include "birch/column_runtime.hpp"
#include <numbers>

namespace dangerous_cavern::opening {

struct Accent { Vec3 position; Vec3 light; float radius; };
inline constexpr std::array accents{
    Accent{at(39,77,89),{1.02F,.61F,.32F},4.8F},
    Accent{at(60,77,99),{.98F,.56F,.26F},6.F},
    Accent{at(105,56,135),{.15F,.35F,.40F},7.3F},
    Accent{at(103,95,84),{.27F,.48F,.68F},13.F},
    Accent{at(99,66,86),{.20F,.49F,.65F},13.F},
    Accent{at(97,35,101),{.19F,.43F,.54F},14.F},
    Accent{at(121,70,117),{.91F,.45F,.19F},15.F},
};

inline std::optional<birch::LightingVolume> lighting(Vec3 eye,std::optional<birch::PointLight> cast) {
    using namespace birch;
    LightingVolume volume{dungeon::terrain::box({0,0,0,192,128,192}),.047F};
    std::array<float,2> weights{};
    for (const auto &a:accents) {
        // Keeper pool and distant ruin stay visually distinct. Near lights
        // don't go dark just because the eye moved a centimetre.
        const auto distance=length(eye-a.position);
        const auto w=std::max(0.F,1.F-distance/(a.radius+11.F))*a.radius;
        if (w<=weights[1]) continue;
        const PointLight light{a.position,a.radius,a.light};
        if (w>weights[0]) {
            volume.lights[1]=volume.lights[0]; weights[1]=weights[0];
            volume.lights[0]=light; weights[0]=w;
        } else {
            volume.lights[1]=light; weights[1]=w;
        }
    }
    if (eye.x>18.F&&eye.x<24.F&&eye.y>22.F) {
        volume.lights[0]=PointLight{at(120,72,117),11.5F,{.96F,.49F,.23F}};
        volume.lights[1]=PointLight{at(99,79,87),12.F,{.26F,.47F,.65F}};
    }
    if (cast) volume.lights[1]=*cast;
    return volume;
}

inline std::optional<birch::LightingVolume> descent_lighting(Vec3 eye,std::optional<birch::PointLight> cast) {
    auto volume=lighting(eye,cast);
    const Vec3 rain=at(108,55,149), basin=at(148,34,108), boss=at(181,27,67);
    const auto light=[&](Vec3 p,float range,Vec3 tint) {
        if (lengthSquared(eye-p)<range*range) volume->lights[0]=birch::PointLight{p,range,tint};
    };
    light(rain,7.F,{.24F,.39F,.44F});
    light(basin,7.F,{.46F,.29F,.14F});
    light(boss,7.F,{.30F,.22F,.39F});
    return volume;
}

inline void glint(birch::DrawList &out, Vec3 at, Vec3 size, Color tint) {
    const auto first=out.vertices.size();
    out.box(at-size*.5F,size,tint);
    for (auto &v:std::span{out.vertices}.subspan(first))
        v.normal=birch::kEmissiveWorldNormal;
}

inline void draw_landmarks(birch::DrawList &solid,birch::DrawList &water,Vec3 eye,float seconds,const birch::ColumnRuntime &terrain,MaterialId waterId) {
    using namespace birch;
    if (lengthSquared(eye-shrine)<34.F*34.F) {
        // Two flame recesses reveal the far arch without lighting the entire wall.
        for (const auto dz:{-1.68F,1.68F}) {
            const auto p=shrine+Vec3{-1.82F,.25F,dz};
            solid.box(p-Vec3{.06F,.26F,.13F},{.12F,.27F,.26F},{.25F,.19F,.111F,1});
            glint(solid,p,{.085F,.26F,.12F},{.96F,.55F,.193F,1});
            glint(water,p,{.14F,.38F+.052F*std::sin(seconds*8.F+dz),.18F},
                  {.96F,.46F,.17F,.16F});
        }
    }
    if (lengthSquared(eye-at(103,61,93))>40.F*40.F) return;
    constexpr std::array impacts{firstLanding,secondLanding,poolMouth};
    const auto jitter=[](unsigned k) {
        k=(k^(k>>16U))*0x7feb352dU;
        k=(k^(k>>15U))*0x846ca68bU;
        return float((k^(k>>16U))&65535U)/65535.F;
    };
    for (unsigned i=0;i<impacts.size();++i) {
        const auto cell=impacts[i];
        if (terrain.resident_material(cell)!=waterId) continue;
        const auto splash=at(static_cast<int>(cell.x),static_cast<int>(cell.y),static_cast<int>(cell.z))
                        +Vec3{0,.22F,0};
        if (lengthSquared(eye-splash)>26.F*26.F) continue;
        for (unsigned n=0;n<18;++n) {
            const auto k=n*79U+i*449U;
            const auto t=seconds*(.55F+.27F*jitter(k))+jitter(k+1U);
            const auto f=t-std::floor(t), angle=jitter(k+2U)*2.F*std::numbers::pi_v<float>;
            const auto range=(i==2?.95F:.40F)*f;
            const auto p=splash+Vec3{std::cos(angle)*range,
                .025F+std::sin(f*std::numbers::pi_v<float>)*(.09F+.23F*jitter(k+3U)),
                std::sin(angle)*range};
            glint(water,p,{.031F+.075F*f,.026F,.031F+.052F*f},
                  {.61F,.79F,.81F,.42F*(1.F-f)});
        }
    }
}

} // namespace dangerous_cavern::opening
