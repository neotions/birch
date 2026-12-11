#pragma once

#include "dungeon_interactions.hpp"
#include "birch/render.hpp"

namespace birch::app {

inline void dungeon_beam(DrawList &scene, Vec3 a, Vec3 b, float width, Color tint) {
    const auto axis=normalized(b-a);
    if (axis==Vec3{}) return;
    auto right=normalized(cross({0,1,0},axis));
    if (right==Vec3{}) right={1,0,0};
    const auto up=cross(axis,right);
    const auto basis=[&](Vec3 p){return right*p.x+up*p.y+axis*p.z;};
    const auto first=scene.vertices.size();
    scene.box({-width*.5F,-width*.5F,0},{width,width,length(b-a)},tint);
    for (auto &v:std::span{scene.vertices}.subspan(first)) {
        v.position=a+basis(v.position);
        v.normal=basis(v.normal);
    }
}

inline void draw_dungeon_fixtures(DrawList &scene, const dangerous_cavern::DungeonInteractions &dungeon,
                                  Vec3 eye) {
    using namespace dangerous_cavern;
    constexpr Color iron{.26F,.28F,.30F,1.F}, brass{.57F,.38F,.20F,1.F};
    for (const auto &fixture:dungeon::fixtures) {
        const auto p=fixture.position;
        if (lengthSquared(eye-p)>30.F*30.F) continue;
        if (fixture.lantern) {
            scene.box(p+Vec3{-.105F,-.17F,-.105F},{.21F,.056F,.21F},iron);
            const auto glass=scene.vertices.size();
            scene.box(p+Vec3{-.077F,-.115F,-.077F},{.154F,.207F,.154F},{.92F,.57F,.21F,1.F});
            for (auto &vertex:std::span{scene.vertices}.subspan(glass))
                vertex.normal=kEmissiveWorldNormal;
            scene.box(p+Vec3{-.105F,.088F,-.105F},{.21F,.051F,.21F},brass);
            scene.box(p+Vec3{-.03F,.14F,-.03F},{.06F,.11F,.06F},iron);
            for (const auto x:{-.105F,.079F}) for (const auto z:{-.105F,.079F})
                scene.box(p+Vec3{x,-.115F,z},{.027F,.21F,.027F},iron);
        } else {
            scene.box(p-Vec3{.1F,.05F,.07F},{.2F,.16F,.14F},{.37F,.65F,.61F,1.F});
        }
    }
    const auto a=DungeonInteractions::board_position()+Vec3{0,1.92F,0};
    const auto b=dungeon::ziplineEnd+Vec3{0,2.07F,0};
    const auto wheel=dungeon::spillwayControl+Vec3{0,1.09F,0};
    if (lengthSquared(eye-wheel)<20.F*20.F) {
        const auto foot=wheel-Vec3{0,1.09F,0};
        scene.box(foot-Vec3{.25F,0,.24F},{.5F,.23F,.48F},iron);
        dungeon_beam(scene,foot,wheel,.17F,iron);
        const float rotation=dungeon.drain_phase()*6.2831853F;
        for (int i=0;i<10;++i) {
            const float theta=static_cast<float>(i)*.6283185F+rotation;
            const auto rim=[&](float p){return wheel+Vec3{.46F*std::cos(p),.46F*std::sin(p),0};};
            dungeon_beam(scene,rim(theta),rim(theta+.6283185F),.074F,brass);
            if (i%2==0) dungeon_beam(scene,wheel,rim(theta),.066F,iron);
        }
        scene.box(wheel-Vec3{.094F,.094F,.079F},{.188F,.188F,.158F},brass);
    }
    const auto lift=dungeon.lift_position();
    if (lengthSquared(eye-lift)<22.F*22.F) {
        scene.box(lift+Vec3{-.57F,-.16F,-.58F},{1.14F,.16F,1.16F},{.48F,.32F,.20F,1.F});
        for (const auto x:{-.54F,.54F}) {
            const auto rail=lift+Vec3{x,0,.45F};
            dungeon_beam(scene,rail,rail+Vec3{0,1.07F,0},.085F,iron);
            const auto top=dungeon::liftEnd+Vec3{x,2.42F,.45F};
            dungeon_beam(scene,rail+Vec3{0,1.07F,0},top,.036F,iron);
        }
        const auto handle=lift+Vec3{0,.95F,.34F};
        scene.box(handle-Vec3{.30F,.09F,.075F},{.60F,.18F,.15F},brass);
    }
    if (!dungeon.portal_open()) {
        const auto center=(dungeon::portalDoor.min+dungeon::portalDoor.max)*.5F;
        const auto first=scene.vertices.size();
        for (const auto side:{-.85F,.85F}) {
            const auto foot=center+Vec3{-.175F,-1.39F,side};
            dungeon_beam(scene,foot,foot+Vec3{0,2.62F,0},.067F,{.63F,.38F,.95F,1.F});
        }
        for(auto &v:std::span{scene.vertices}.subspan(first)) v.normal=kEmissiveWorldNormal;
    }
    if (lengthSquared(eye-(a+b)*.5F)<34.F*34.F) {
        const auto edge=dungeon::ziplineDrop+Vec3{0,2.50F,0};
        dungeon_beam(scene,a,edge,.044F,iron);
        dungeon_beam(scene,edge,b,.044F,iron);
        const auto trolley=dungeon.trolley_position()+Vec3{0,1.92F,0};
        scene.box(trolley-Vec3{.20F,.08F,.126F},{.4F,.17F,.252F},brass);
        dungeon_beam(scene,trolley,trolley-Vec3{0,.40F,0},.058F,iron);
        scene.box(trolley+Vec3{-.105F,-.43F,-.20F},{.21F,.07F,.40F},brass);
    }
}

// A stone-and-timber frame marks the seam between the two physical
// scenes. Hitboxes stay small and use the ordinary interaction path.
inline bool draw_cavern_threshold(DrawList &scene, const WorldFigure &figure) {
    if (figure.name!="Enter the cavern" && figure.name!="Return to Birch Brook") return false;
    const auto p=(figure.bounds.min+figure.bounds.max)*.5F;
    constexpr Color wood{.36F,.27F,.20F,1.F}, dark{.08F,.079F,.082F,1.F};
    constexpr Color iron{.32F,.35F,.35F,1.F};
    const auto base=p-Vec3{.03F,1.23F,0};
    scene.box(base+Vec3{-.04F,.1F,-.69F},{.12F,2.22F,1.38F},dark);
    for (const auto z:{-.79F,.65F}) {
        scene.box(base+Vec3{-.13F,0,z},{.25F,2.42F,.16F},wood);
        scene.box(base+Vec3{-.16F,0,z-.025F},{.30F,.25F,.21F},iron);
    }
    scene.box(base+Vec3{-.15F,2.25F,-.80F},{.29F,.22F,1.62F},wood);
    scene.box(base+Vec3{-.16F,1.13F,-.15F},{.29F,.18F,.30F},iron);
    return true;
}

inline void draw_chest_model(DrawList &scene, Vec3 p, float lidPhase, bool unlocked) {
    const auto wood=Color{.44F,.29F,.17F,1.F}, edge=Color{.19F,.17F,.15F,1.F};
    const auto bronze=Color{.65F,.49F,.245F,1.F};
    scene.box(p+Vec3{.035F,.012F,.035F},{.73F,.275F,.51F},wood);
    scene.box(p+Vec3{.015F,.02F,.015F},{.77F,.06F,.55F},edge);
    scene.box(p+Vec3{.015F,.267F,.015F},{.77F,.046F,.55F},edge);
    for (const float offset:{.125F,.635F})
        scene.box(p+Vec3{offset,.05F,0},{.048F,.26F,.59F},edge);
    const float angle=lidPhase*1.29F;
    const auto first=scene.vertices.size();
    scene.box({0,0,0},{.778F,.11F,.565F},wood);
    scene.box({.124F,0,-.009F},{.058F,.12F,.583F},edge);
    scene.box({.633F,0,-.009F},{.058F,.12F,.583F},edge);
    const auto metalBegin=scene.vertices.size();
    scene.box({.318F,.026F,-.024F},{.14F,.105F,.035F},
              unlocked ? Color{1.F,.69F,.24F,1.F} : bronze);
    if (unlocked) {
        // Show the reward on the chest itself, even in a dark room.
        for (const float x:{.13F,.59F})
            scene.box({x,.075F,-.015F},{.065F,.034F,.026F},{.94F,.54F,.16F,1.F});
    }
    const auto frame=[a=std::sin(angle), b=std::cos(angle)](Vec3 v) {
        return Vec3{v.x,b*v.y-a*(v.z-.565F),a*v.y+b*(v.z-.565F)};
    };
    for (auto &v:std::span{scene.vertices}.subspan(first)) {
        v.position=p+Vec3{.011F,.29F,.565F}+frame(v.position);
        const auto n=v.normal;
        v.normal={n.x,std::cos(angle)*n.y-std::sin(angle)*n.z,
                     std::sin(angle)*n.y+std::cos(angle)*n.z};
    }
    if (unlocked)
        for (auto &v:std::span{scene.vertices}.subspan(metalBegin))
            v.normal=kEmissiveWorldNormal;
}

inline bool draw_dungeon_chest(DrawList &scene, const WorldFigure &figure,
                               const dangerous_cavern::DungeonInteractions &dungeon) {
    using namespace dangerous_cavern;
    if (figure.name!="Key chest") return false;
    const Vec3 p=figure.bounds.min;
    std::size_t room=0;
    for (; room<dungeon::rooms.size();++room)
        if (lengthSquared(p-dungeon::rooms[room].chest)<.4F) break;
    if (room==dungeon::rooms.size()) return false;
    draw_chest_model(scene,p,dungeon.chest_phase(room),dungeon.chest_ready(room));
    return true;
}

} // namespace birch::app
