#pragma once

#include "../shared/dangerous/dangerous_encounters.hpp"
#include "birch/math.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace dangerous_cavern::seam_crab {

using birch::Vec3;
inline constexpr float halfWidth=1.29F, reach=1.29F, sweepThickness=.41F;
inline constexpr float hitRadius=.53F, bodyHeight=.90F;
inline constexpr unsigned tellTicks=91, impactTicks=17, recoveryTicks=113;
inline constexpr float health=59.F, damage=14.F;

// Same chord drives the warning and the resolved attack. It is locked when
// the crab raises its oversized claw; stepping across or away beats it.
constexpr Vec3 side(Vec3 direction) noexcept {return {-direction.z,0,direction.x};}
constexpr std::array<Vec3,2> chord(Vec3 feet,Vec3 direction) noexcept {
    const auto center=feet+direction*reach;
    const auto width=side(direction)*halfWidth;
    return {center-width,center+width};
}
constexpr bool contains(Vec3 feet,Vec3 direction,Vec3 player) noexcept {
    const auto delta=player-feet;
    const auto across=birch::dot(delta,side(direction));
    const auto forward=birch::dot(delta,direction);
    return delta.y>-.66F&&delta.y<.66F&&across>=-halfWidth&&across<=halfWidth&&
           forward>=reach-sweepThickness&&forward<=reach+sweepThickness;
}

inline void render(std::vector<birch_demo::DangerousPart>& out, Vec3 feet, float yaw,
                   float load, float strike, float gait, float walkWeight, bool superior) {
    using birch::Color;
    const Color shell=superior?Color{.61F,.35F,.18F,1.F}:Color{.38F,.255F,.196F,1.F};
    const Color plates{.22F,.21F,.19F,1.F}, joint{.28F,.30F,.28F,1.F};
    const Color ivory{.57F+.30F*load,.53F+.22F*load,.40F+.15F*load,1.F};
    const auto c=std::cos(yaw),s=std::sin(yaw);
    const auto piece=[&](Vec3 p,Vec3 size,Color tint,float turn=0.F) {
        out.push_back({feet+Vec3{p.x*c-p.z*s,p.y,p.x*s+p.z*c},size,tint,yaw+turn});
    };
    const float bodyY=.45F-.08F*load+.09F*strike;
    piece({-.05F,bodyY,0},{.79F,.28F,.95F},plates);
    piece({-.13F,bodyY+.17F,0},{.67F,.23F,1.02F},shell);
    piece({-.22F,bodyY+.31F,0},{.41F,.10F,.61F},shell);
    piece({-.31F,bodyY+.30F,0},{.085F,.13F,.47F},ivory);
    for (const auto flank:{-1.F,1.F}) {
        piece({.31F,bodyY+.075F,flank*.18F},{.13F,.114F,.14F},joint);
        piece({.375F,bodyY+.09F,flank*.18F},{.026F,.044F,.085F},ivory);
        for (int leg=0;leg<3;++leg) {
            const auto x=-.27F+static_cast<float>(leg)*.28F;
            const auto swing=std::sin(gait+static_cast<float>(leg)*2.09F+flank*1.57F)*walkWeight;
            piece({x,.285F,flank*(.47F+.045F*swing)},{.14F,.135F,.24F},shell,flank*.15F);
            piece({x+.07F*swing,.165F+.055F*swing,flank*.62F},{.11F,.24F,.14F},joint);
            piece({x+.095F*swing,.061F+.045F*swing,flank*.71F},{.17F,.095F,.145F},plates);
        }
    }
    // One oversized claw visibly opens, cocks back, then cuts across the
    // thin warned band. The small feeding claw stays close to the body.
    const float clawX=.48F-.24F*load+.74F*strike;
    const float clawZ=.56F+.30F*load-.87F*strike;
    const float clawY=.36F+.78F*load-.10F*strike;
    piece({.32F,.43F,-.44F},{.34F,.19F,.21F},shell,-.22F);
    piece({.52F,.32F,-.53F},{.22F,.16F,.28F},joint,-.12F);
    piece({(clawX+.28F)*.5F,(clawY+.46F)*.5F,(clawZ+.38F)*.5F},
          {.32F,.19F+.24F*load,.24F},shell,.31F);
    piece({clawX,clawY,clawZ},{.37F,.32F,.49F},shell,.32F-.53F*strike);
    for (const auto jaw:{-1.F,1.F}) {
        const float jawZ=clawZ+jaw*(.145F+.076F*load);
        piece({clawX+.19F,clawY,jawZ},{.23F,.18F,.17F},ivory,jaw*.20F);
        piece({clawX+.30F,clawY-.025F,jawZ-jaw*.048F},{.13F,.11F,.083F},ivory,jaw*.25F);
    }
}
} // namespace dangerous_cavern::seam_crab
