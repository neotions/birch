#pragma once

#include "dungeon_encounters.hpp"
#include "birch/render.hpp"

namespace dangerous_cavern {

inline void DungeonEncounters::draw_attack_fx(birch::DrawList &draw,const World &play,float alpha) const {
    for (const auto &actor : actors_)
        if (const auto visual = visual_pose(play,actor,alpha))
            draw_attack_fx(draw,play,*visual,scoped_);
}

inline void DungeonEncounters::draw_attack_fx(birch::DrawList &draw,const World &play,
                                              const birch_demo::EnemyPose &visual,bool scoped) {
    using namespace birch;
    using birch_demo::EnemyModel;
    if (!visual.windingUp && !visual.attacking) return;
    if (visual.model == EnemyModel::cavernPrismShade) {
        const auto first=draw.vertices.size();
        const bool strike=visual.attacking;
        const float intensity=strike?visual.phase:visual.charge;
        const auto ground=visual.committed+Vec{0,.050F,0};
        // The rim uses the same radius as the damage test. Nothing
        // retargets it once the cast has committed to this surface.
        draw.ring(ground,lightningRadius,strike?.13F:.087F,
            {.27F+.57F*intensity,.66F+.28F*intensity,1.F,strike?.66F:.72F+.20F*intensity},false);
        if (strike) {
            constexpr Color core{.89F,.98F,1.F,1.F};
            const Color halo{.27F,.62F,1.F,.46F*intensity};
            constexpr std::array points{
                Vec{0,.04F,0},Vec{.37F,.61F,-.13F},Vec{-.12F,1.24F,.16F},
                Vec{.22F,1.92F,.31F},Vec{-.42F,2.58F,.09F},Vec{-.29F,3.38F,-.04F}};
            for (std::size_t i=1;i<points.size();++i) {
                const auto end=ground+points[i],start=ground+points[i-1];
                beam(draw,start,end,.23F,halo);
                beam(draw,start,end,.085F,{core.r,core.g,core.b,intensity});
            }
            beam(draw,ground+points[3],ground+Vec{.71F,2.53F,-.23F},.057F,halo);
            beam(draw,ground+points[2],ground+Vec{-.96F,.24F,.41F},.060F,halo);
        } else {
            const auto t=visual.seconds;
            for (int i=0;i<6;++i) {
                const float angle=static_cast<float>(i)*std::numbers::pi_v<float>/3.F+t*2.8F;
                const float radius=lightningRadius*(.85F-.59F*intensity);
                const auto spark=ground+Vec{radius*std::cos(angle),.17F+.19F*intensity,radius*std::sin(angle)};
                draw.box(spark-Vec{.035F,.035F,.035F},{.07F,.13F,.07F},{.62F,.86F,1.F,.8F});
            }
        }
        for (auto &vertex:std::span{draw.vertices}.subspan(first))
            vertex.normal=kEmissiveWorldNormal;
        return;
    }
    const bool rushing = scoped && visual.model == EnemyModel::cavernGiant;
    if (!rushing && visual.model != EnemyModel::seamCrab) return;
    const Vec heading{std::cos(visual.yaw),0.F,std::sin(visual.yaw)};
    const auto first=draw.vertices.size();
    if (rushing) {
        // Paint the locked lane, clipped against the same room terrain
        // the giant must traverse. No ambient light leaks into the cave.
        const auto side=seam_crab::side(heading)*giantRushWidth;
        const auto span=giantRushSpeed*kWorldFixedStep*static_cast<float>(giantRushTicks)+giantRushReach;
        const Color tint{1.F,.40F,.13F,visual.attacking?.85F:.54F+.25F*visual.charge};
        for (float forward=.48F;forward<=span;forward+=.28F) {
            const auto center=visual.committed+heading*forward+Vec{0,.065F,0};
            if (!visible(play,visual.committed+Vec{0,.24F,0},center)) break;
            for(const auto sign:{-1.F,1.F}) {
                const auto at=center+side*sign;
                if (visible(play,visual.committed+Vec{0,.24F,0},at))
                    draw.box(at-Vec{.055F,.02F,.055F},{.11F,.04F,.11F},tint);
            }
        }
        for(auto &v:std::span{draw.vertices}.subspan(first)) v.normal=kEmissiveWorldNormal;
        return;
    }
    const auto chord=seam_crab::chord(visual.committed,heading);
    const auto forward=heading*(seam_crab::sweepThickness-.045F);
    const auto glow=visual.charge;
    const Color tint{.98F,.65F,.30F,visual.attacking?.86F:.50F+.4F*glow};
    for (unsigned i=0;i<11;++i) {
        const auto q=lerp(chord[0],chord[1],(static_cast<float>(i)+.5F)/11.F);
        for (const auto sign:{-1.F,1.F}) {
            const auto at=q+forward*sign+Vec{0,.045F,0};
            if (visible(play,visual.origin+Vec{0,.25F,0},at+Vec{0,.08F,0}))
                draw.box(at-Vec{.06F,.022F,.06F},{.12F,.044F,.12F},tint);
        }
    }
    // An enemy tell remains usable in near-black conditions without
    // contributing an ambient light source or brightening vegetation.
    for (auto &vertex:std::span{draw.vertices}.subspan(first))
        vertex.normal=kEmissiveWorldNormal;
}

inline void DungeonEncounters::beam(birch::DrawList &draw,Vec start,Vec end,float width,birch::Color color) {
    const auto direction=end-start, forward=normalized(direction);
    const auto right=normalized(cross(Vec{0,0,1},forward));
    const auto up=cross(forward,right);
    const auto first=draw.vertices.size();
    draw.box({-width*.5F,-width*.5F,0},{width,width,length(direction)},color);
    for (auto &v:std::span{draw.vertices}.subspan(first))
        v.position=start+right*v.position.x+up*v.position.y+forward*v.position.z;
}

} // namespace dangerous_cavern
