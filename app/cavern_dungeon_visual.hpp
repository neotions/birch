#pragma once

#include "../games/dangerous_cavern/dungeon_interactions.hpp"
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

// Each hand control has its own silhouette; the rest of each prop
// sits off the walking line, visually anchored to the boarding deck.
inline bool draw_zipline_control(DrawList &scene, const WorldFigure &figure,
                                 const dangerous_cavern::DungeonInteractions &state) {
    using namespace dangerous_cavern;
    const bool pulley=figure.name=="Jammed pulley";
    if (!pulley && figure.name!="Winch") return false;
    const Vec3 base=pulley?dungeon::jammedPulley:dungeon::winch;
    const Vec3 wheel=pulley?dungeon::pulleyHandle:dungeon::winchHandle;
    constexpr Color iron{.24F,.31F,.36F,1.F}, edge{.66F,.72F,.74F,1.F};
    constexpr Color brass{.77F,.48F,.19F,1.F}, red{1.F,.29F,.14F,1.F},
        gold{1.F,.68F,.24F,1.F}, green{.31F,.82F,.56F,1.F};
    scene.box(base+Vec3{-.28F,0,-.30F},{.56F,.12F,.60F},iron);
    for (float z:{-.22F,.22F})
        dungeon_beam(scene,base+Vec3{.10F,.08F,z},wheel+Vec3{.10F,-.20F,z*.70F},.11F,iron);
    const float radius=pulley?.34F:.27F;
    const std::array<Vec3,8> ring{{{0,1,0},{0,.707F,.707F},{0,0,1},{0,-.707F,.707F},
                                  {0,-1,0},{0,-.707F,-.707F},{0,0,-1},{0,.707F,-.707F}}};
    if (pulley) {
        for (std::size_t i=0;i<ring.size();++i)
            dungeon_beam(scene,wheel+ring[i]*radius,wheel+ring[(i+1)%ring.size()]*radius,.092F,brass);
        for (const auto spoke:{ring[0],ring[2],ring[4],ring[6]})
            dungeon_beam(scene,wheel,wheel+spoke*(radius-.036F),.07F,edge);
    } else {
        for (float z:{-.19F,0.F,.19F})
            dungeon_beam(scene,wheel+Vec3{0,-.16F,z},wheel+Vec3{0,.16F,z},.28F,z==0.F?edge:iron);
        const auto hub=wheel+Vec3{-.20F,0,0};
        const Vec3 tip=hub+(state.tensioned()?Vec3{0,-.26F,.12F}:Vec3{0,.28F,.19F});
        dungeon_beam(scene,hub,tip,.09F,brass);
        dungeon_beam(scene,tip,tip+Vec3{-.22F,0,0},.115F,brass);
    }
    const auto lamp=scene.vertices.size();
    // Readable in darkness. Orange wedge is physically removed; the lower
    // crank gets an amber beacon next, then both show green.
    const auto lampColor=pulley?(state.jammed()?red:green):
        (state.tensioned()?green:(state.jammed()?Color{.27F,.25F,.21F,1.F}:gold));
    scene.box(wheel+Vec3{-.17F,.39F,-.105F},{.14F,.14F,.21F},lampColor);
    if (pulley && state.jammed())
        scene.box(wheel+Vec3{-.12F,.14F,.22F},{.22F,.26F,.105F},red);
    for (auto &v:std::span{scene.vertices}.subspan(lamp))
        v.normal=kEmissiveWorldNormal;
    return true;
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
    const auto a=dungeon::ziplineStart+Vec3{0,1.98F,0};
    const auto b=dungeon::ziplineEnd+Vec3{0,1.98F,0};
    if (lengthSquared(eye-(a+b)*.5F)<34.F*34.F) {
        const auto sag=(a+b)*.5F-Vec3{0,dungeon.tensioned() ? .035F : .68F,0};
        dungeon_beam(scene,a,sag,.044F,iron);
        dungeon_beam(scene,sag,b,.044F,iron);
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

inline bool draw_dungeon_chest(DrawList &scene, const WorldFigure &figure,
                               const dangerous_cavern::DungeonInteractions &dungeon) {
    using namespace dangerous_cavern;
    if (figure.name!="Key chest") return false;
    const Vec3 p=figure.bounds.min;
    std::size_t room=0;
    for (; room<dungeon::rooms.size();++room)
        if (lengthSquared(p-dungeon::rooms[room].chest)<.4F) break;
    if (room==dungeon::rooms.size()) return false;
    const auto wood=Color{.44F,.29F,.17F,1.F}, edge=Color{.19F,.17F,.15F,1.F};
    const auto bronze=Color{.65F,.49F,.245F,1.F};
    scene.box(p+Vec3{.035F,.012F,.035F},{.73F,.275F,.51F},wood);
    scene.box(p+Vec3{.015F,.02F,.015F},{.77F,.06F,.55F},edge);
    scene.box(p+Vec3{.015F,.267F,.015F},{.77F,.046F,.55F},edge);
    for (const float offset:{.125F,.635F})
        scene.box(p+Vec3{offset,.05F,0},{.048F,.26F,.59F},edge);
    const float angle=dungeon.chest_phase(room)*1.29F;
    const auto first=scene.vertices.size();
    scene.box({0,0,0},{.778F,.11F,.565F},wood);
    scene.box({.124F,0,-.009F},{.058F,.12F,.583F},edge);
    scene.box({.633F,0,-.009F},{.058F,.12F,.583F},edge);
    const bool unlocked=dungeon.chest_ready(room);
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
    return true;
}

} // namespace birch::app
