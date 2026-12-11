#pragma once

#include "../shared/dangerous/dangerous_dungeon.hpp"
#include "dungeon_world.hpp"
#include "descent_layout.hpp"
#include "encounter_audio.hpp"
#include "seam_crab.hpp"
#include "birch/animation.hpp"
#include "birch/render.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <numbers>
#include <span>
#include <stdexcept>
#include <vector>

namespace dangerous_cavern {

enum class CavernMob { shade, giant, lanternShade, glassback, sporeBell, prismShade, seamCrab };

struct CavernEnemySpec {
    CavernMob kind;
    birch::Vec3 feet;
    float yaw;
    bool superior;
    float intensity = 1.F;
};

struct DungeonEncounterRoom {
    std::span<const CavernEnemySpec> enemies;
    birch::Aabb approach;
    std::span<const birch::Vec3> lanes;
};

namespace dungeon_rosters {
using EnemySpec=CavernEnemySpec;
using Mob=CavernMob;
using dungeon::at;
inline constexpr std::array aqueduct{
    EnemySpec{Mob::shade,at(54,91,101),-1.4F,false,1.F},
    EnemySpec{Mob::glassback,at(65,91,119),-1.4F,false,1.F},
    EnemySpec{Mob::shade,at(68,91,137),-2.6F,true,1.F},
};
inline constexpr std::array cistern{
    EnemySpec{Mob::sporeBell,at(135,29,173),0.F,false,.94F},
    EnemySpec{Mob::lanternShade,at(160,29,161),2.9F,false,1.F},
    EnemySpec{Mob::sporeBell,at(154,29,177),2.F,true,1.F},
    EnemySpec{Mob::lanternShade,at(160,29,190),-2.9F,true,1.F},
};
inline constexpr std::array quarry{
    EnemySpec{Mob::giant,at(181,53,136),0.F,false,1.F},
    EnemySpec{Mob::giant,at(202,53,154),-2.F,true,1.F},
};
inline constexpr std::array upper{
    EnemySpec{Mob::giant,at(179,82,54),.7F,false,1.07F},
    EnemySpec{Mob::prismShade,at(187,82,69),.4F,false,1.08F},
    EnemySpec{Mob::glassback,at(204,82,50),1.F,true,1.08F},
    EnemySpec{Mob::glassback,at(212,82,62),2.7F,false,1.05F},
};
inline constexpr std::array<std::span<const EnemySpec>,4> all{aqueduct,cistern,quarry,upper};
inline constexpr std::array legacy{
    DungeonEncounterRoom{aqueduct,dungeon::rooms[0].approach,dungeon::aqueductRoute},
    DungeonEncounterRoom{cistern,dungeon::rooms[1].approach,dungeon::cisternRoute},
    DungeonEncounterRoom{quarry,dungeon::rooms[2].approach,dungeon::quarryRoute},
    DungeonEncounterRoom{upper,dungeon::rooms[3].approach,dungeon::upperRoute},
};
} // namespace dungeon_rosters

namespace revised_rosters {
using dungeon::at;
using Mob=CavernMob;

inline constexpr std::array wrenShelf{
    CavernEnemySpec{Mob::shade,at(56,73,105),1.38F,false},
    CavernEnemySpec{Mob::glassback,at(66,73,107),-2.6F,true},
};
inline constexpr std::array rainGallery{
    CavernEnemySpec{Mob::seamCrab,at(102,51,149),-1.8F,false},
    CavernEnemySpec{Mob::lanternShade,at(109,51,151),-2.78F,true},
    CavernEnemySpec{Mob::seamCrab,at(111,51,145),2.71F,true},
};
inline constexpr std::array sluiceBasin{
    CavernEnemySpec{Mob::giant,at(146,30,105),2.31F,true},
    CavernEnemySpec{Mob::prismShade,at(149,30,101),2.1F,false},
    CavernEnemySpec{Mob::sporeBell,at(141,30,100),1.87F,false},
    CavernEnemySpec{Mob::seamCrab,at(142,30,108),2.75F,false},
};
inline constexpr std::array wrenLanes{at(56,73,101),at(63,73,101),at(66,73,105),
                                     at(64,73,111),at(57,73,111)};
inline constexpr std::array rainLanes{at(99,51,146),at(104,51,145),at(110,51,147),
                                     at(111,51,151),at(103,51,152)};
inline constexpr std::array basinLanes{at(140,30,102),at(145,30,102),at(150,30,104),
                                      at(149,30,108),at(142,30,108)};
inline constexpr std::array layout{
    DungeonEncounterRoom{wrenShelf,descent::rooms[0].approach,wrenLanes},
    DungeonEncounterRoom{rainGallery,descent::rooms[1].approach,rainLanes},
    DungeonEncounterRoom{sluiceBasin,descent::rooms[2].approach,basinLanes},
};
} // namespace revised_rosters

namespace descent {
inline constexpr auto& encounterLayout=revised_rosters::layout;
}

// Cavern owns these rules. The existing Night Shade retains the original
// model, moving damage ring and cast. No other demo runs this controller.
class DungeonEncounters {
    using Mob=dungeon_rosters::Mob;
    using Entity=birch::EntityHandle;
    using Vec=birch::Vec3;
    using Tick=birch::GrowthTick;
    using Part=birch_demo::DangerousPart;
    using World=birch::WorldPlay;
    enum class Phase { idle, pursue, search, windup, active, recover, retreat };
    static constexpr Tick giantRushTicks=53;
    static constexpr float giantRushSpeed=6.8F, giantRushWidth=.83F, giantRushReach=1.42F;
    struct Actor {
        Entity id;
        Mob kind;
        Vec home, previous, heading{1,0,0}, remembered{}, committed{}, guide{};
        std::size_t room;
        bool superior{}, hit{}, sawPlayer{}, blocked{};
        Phase phase{Phase::idle};
        Tick until{}, memoryUntil{}, nextPlan{}, nextSense{};
        float walkPhase{}, walkWeight{}, lastHealth{};
    };

  public:
    DungeonEncounters(World& play, birch_demo::DangerousEncounters& shades,
                      birch_demo::AttackAvoided onMiss = {})
        : DungeonEncounters(play,shades,dungeon_rosters::legacy,std::move(onMiss),false) {}

    DungeonEncounters(World& play, birch_demo::DangerousEncounters& shades,
                      std::span<const DungeonEncounterRoom> layout,
                      birch_demo::AttackAvoided onMiss = {})
        : DungeonEncounters(play,shades,layout,std::move(onMiss),true) {}

  private:
    DungeonEncounters(World& play,birch_demo::DangerousEncounters& shades,
                      std::span<const DungeonEncounterRoom> layout,birch_demo::AttackAvoided onMiss,
                      bool scoped)
        : scoped_(scoped),attackAvoided_(std::move(onMiss)),shades_(shades) {
        if (layout.empty()||layout.size()>guards_.size()) throw std::invalid_argument("Cavern room count");
        for (std::size_t room=0; room<layout.size(); ++room) {
            approaches_[room]=layout[room].approach;
            if (layout[room].lanes.size()>maxLanes) throw std::invalid_argument("Cavern approach lane count");
            lanes_[room].assign(layout[room].lanes.begin(),layout[room].lanes.end());
            for (const auto &e:layout[room].enemies) {
                if (e.kind==Mob::shade) {
                    const birch_demo::dangerous_dungeon::EnemySpec shade{
                        legacy_mob(e.kind),e.feet,e.yaw,e.superior,e.intensity};
                    guards_[room].push_back(shades_.add_room(play,std::span{&shade,1}).front());
                    continue;
                }
                const auto hp=(e.kind==Mob::seamCrab?seam_crab::health:
                    birch_demo::dangerous_dungeon::profile(legacy_mob(e.kind)).health)*
                    (e.superior?1.30F:1.F);
                const auto id=play.spawn_mortal_entity(e.feet,{0.F,hp,hp});
                if (!id) throw std::logic_error("Could not spawn a Cavern guardian");
                guards_[room].push_back(*id);
                actors_.push_back({.id=*id,.kind=e.kind,.home=e.feet,.previous=e.feet,
                    .heading={std::cos(e.yaw),0,std::sin(e.yaw)},.room=room,.superior=e.superior,.lastHealth=hp});
            }
        }
    }
  public:
    // Allows the standalone scene to compose the original Night Shade's
    // freeze check with the exact same room fence every other actor uses.
    [[nodiscard]] bool outside_guard_room(const World& play,Entity id) const {
        if (!scoped_) return false;
        for (std::size_t room=0;room<guards_.size();++room)
            if (std::ranges::find(guards_[room],id)!=guards_[room].end())
                return !inside(approaches_[room],play.position());
        return false;
    }

    template <class Inhibited>
    void step(World& play,const Inhibited& inhibited) {
        if (!play.ready()) return;
        const Tick now=play.time();
        for (auto &actor:actors_) {
            const auto *body=play.entities().get(actor.id);
            if (!body||play.entity_dead(actor.id)||!(play.entities().health(actor.id).value_or(0)>0)) {
                release(actor);
                continue;
            }
            if (inhibited(play,actor.id)) {
                release(actor);
                actor.phase=Phase::recover;
                actor.until=now+24;
                actor.walkWeight=0;
                actor.previous=body->position;
                continue;
            }
            update(play,actor,body->position,now);
        }
        shades_.step(play);
    }
    [[nodiscard]] std::span<const Entity> guards(std::size_t room) const noexcept {
        return room<guards_.size()?std::span<const Entity>{guards_[room]}:std::span<const Entity>{};
    }
    [[nodiscard]] std::size_t remaining(const World& play,std::size_t room) const noexcept {
        return static_cast<std::size_t>(std::ranges::count_if(guards(room),[&](Entity id){return !play.entity_dead(id);}));
    }
    [[nodiscard]] bool cleared(const World& play,std::size_t room) const noexcept {
        return !guards(room).empty()&&remaining(play,room)==0;
    }
    [[nodiscard]] bool winding_up(Entity id) const noexcept {
        return std::ranges::any_of(actors_,[&](const Actor& a) {return a.id==id&&a.phase==Phase::windup;});
    }
    [[nodiscard]] std::string_view name(Entity id) const noexcept {
        for (const auto &a:actors_) if (a.id==id) {
            switch(a.kind) {
            case Mob::giant: return a.superior?"Superior Cave Giant":"Cave Giant";
            case Mob::glassback: return a.superior?"Superior Gravel Burrower":"Gravel Burrower";
            case Mob::sporeBell: return a.superior?"Superior Spore Bell":"Spore Bell";
            case Mob::lanternShade: return a.superior?"Superior Lantern Shade":"Lantern Shade";
            case Mob::prismShade: return "Lightning Shade";
            case Mob::seamCrab: return a.superior?"Superior Seam Crab":"Seam Crab";
            default: break;
            }
        }
        return shades_.name(id);
    }
    [[nodiscard]] std::span<const birch::HitBox> hit_boxes(const World& play) const {
        using namespace birch;
        const auto shadeBoxes=shades_.hit_boxes(play);
        boxes_.assign(shadeBoxes.begin(),shadeBoxes.end());
        for (const auto &a:actors_) {
            const auto *body=play.entities().get(a.id);
            if (!body||play.entity_dead(a.id)||play.entities().health(a.id).value_or(0)<=0) continue;
            const auto p=body->position;
            const auto w=radius(a);
            boxes_.push_back({a.id,0,{p+Vec3{-w,.06F,-w},p+Vec3{w,height(a),w}}});
        }
        return boxes_;
    }
    [[nodiscard]] std::optional<birch::PointLight> cast_light(const World& play,Vec eye,float alpha) const {
        auto light=shades_.cast_light(play,eye,alpha);
        // A live strike takes the existing local cast-light slot briefly.
        float nearestStrike=24.F*24.F;
        bool striking=false;
        for (const auto &a:actors_) {
            if (a.kind!=Mob::prismShade||a.phase!=Phase::active||play.entity_dead(a.id)) continue;
            const Vec center=a.committed+Vec{0,.65F,0};
            if (const float distance=lengthSquared(eye-center);distance<nearestStrike) {
                nearestStrike=distance;
                striking=true;
                const float intensity=strike_intensity(a,play.time(),alpha);
                light=birch::PointLight{center,5.7F,Vec{2.5F,4.4F,7.4F}*intensity};
            }
        }
        if (striking) return light;
        auto best=light?lengthSquared(light->position-eye):1e6F;
        for (const auto &a:actors_) {
            if ((a.kind!=Mob::lanternShade&&a.kind!=Mob::prismShade)||
                a.phase!=Phase::windup||play.entity_dead(a.id)) continue;
            if (const auto *body=play.entities().get(a.id)) {
                const auto p=body->position+Vec{0,1.46F,0};
                if (const auto d=lengthSquared(p-eye);d<best) {
                    best=d;
                    const Vec tint=a.kind==Mob::prismShade?Vec{.48F,1.52F,2.80F}:Vec{1.8F,.72F,.19F};
                    light=birch::PointLight{p,2.7F,tint*charge(a,play.time(),alpha)};
                }
            }
        }
        return light;
    }
    void draw_lightning_fx(birch::DrawList &draw,const World &play,float alpha) const {
        using namespace birch;
        for (const auto &a:actors_) {
            if (a.kind!=Mob::prismShade||play.entity_dead(a.id)||
                (a.phase!=Phase::windup&&a.phase!=Phase::active)) continue;
            const auto first=draw.vertices.size();
            const bool strike=a.phase==Phase::active;
            const float intensity=strike?strike_intensity(a,play.time(),alpha):charge(a,play.time(),alpha);
            const auto ground=a.committed+Vec{0,.050F,0};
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
                const auto t=static_cast<float>(play.time())/static_cast<float>(kWorldTicksPerSecond);
                for (int i=0;i<6;++i) {
                    const float angle=static_cast<float>(i)*std::numbers::pi_v<float>/3.F+t*2.8F;
                    const float radius=lightningRadius*(.85F-.59F*intensity);
                    const auto spark=ground+Vec{radius*std::cos(angle),.17F+.19F*intensity,radius*std::sin(angle)};
                    draw.box(spark-Vec{.035F,.035F,.035F},{.07F,.13F,.07F},{.62F,.86F,1.F,.8F});
                }
            }
            for (auto &vertex:std::span{draw.vertices}.subspan(first))
                vertex.normal=kEmissiveWorldNormal;
        }
    }
    void draw_attack_fx(birch::DrawList &draw,const World &play,float alpha) const {
        using namespace birch;
        draw_lightning_fx(draw,play,alpha);
        for (const auto &a:actors_) {
            const bool rushing=scoped_&&a.kind==Mob::giant;
            if ((!rushing&&a.kind!=Mob::seamCrab)||play.entity_dead(a.id)||
                (a.phase!=Phase::windup&&a.phase!=Phase::active)) continue;
            const auto *body=play.entities().get(a.id);
            if (!body) continue;
            const auto first=draw.vertices.size();
            if (rushing) {
                // Paint the locked lane, clipped against the same room terrain
                // the giant must traverse. No ambient light leaks into the cave.
                const auto side=seam_crab::side(a.heading)*giantRushWidth;
                const auto span=giantRushSpeed*kWorldFixedStep*static_cast<float>(giantRushTicks)+giantRushReach;
                const Color tint{1.F,.40F,.13F,a.phase==Phase::active?.85F:.54F+.25F*charge(a,play.time(),alpha)};
                for (float forward=.48F;forward<=span;forward+=.28F) {
                    const auto center=a.committed+a.heading*forward+Vec{0,.065F,0};
                    if (!visible(play,a.committed+Vec{0,.24F,0},center)) break;
                    for(const auto sign:{-1.F,1.F}) {
                        const auto at=center+side*sign;
                        if (visible(play,a.committed+Vec{0,.24F,0},at))
                            draw.box(at-Vec{.055F,.02F,.055F},{.11F,.04F,.11F},tint);
                    }
                }
                for(auto &v:std::span{draw.vertices}.subspan(first)) v.normal=kEmissiveWorldNormal;
                continue;
            }
            const auto chord=seam_crab::chord(a.committed,a.heading);
            const auto forward=a.heading*(seam_crab::sweepThickness-.045F);
            const auto glow=charge(a,play.time(),alpha);
            const Color tint{.98F,.65F,.30F,a.phase==Phase::active?.86F:.50F+.4F*glow};
            for (unsigned i=0;i<11;++i) {
                const auto q=lerp(chord[0],chord[1],(static_cast<float>(i)+.5F)/11.F);
                for (const auto sign:{-1.F,1.F}) {
                    const auto at=q+forward*sign+Vec{0,.045F,0};
                    if (visible(play,body->position+Vec{0,.25F,0},at+Vec{0,.08F,0}))
                        draw.box(at-Vec{.06F,.022F,.06F},{.12F,.044F,.12F},tint);
                }
            }
            // An enemy tell remains usable in near-black conditions without
            // contributing an ambient light source or brightening vegetation.
            for (auto &vertex:std::span{draw.vertices}.subspan(first))
                vertex.normal=kEmissiveWorldNormal;
        }
    }

    [[nodiscard]] std::vector<Part> sample(const World& play,float alpha) const {
        using namespace birch;
        auto out=shades_.sample(play,alpha);
        for (const auto &a:actors_) {
            const auto *body=play.entities().get(a.id);
            if (!body||play.entity_dead(a.id)) continue;
            const auto p=lerp(a.previous,body->position,std::clamp(alpha,0.F,1.F));
            const auto yaw=std::atan2(a.heading.z,a.heading.x);
            const auto glow=charge(a,play.time(),alpha);
            const auto motion=pose(a,play.time(),alpha);
            const auto sec=static_cast<float>(play.time())/static_cast<float>(kWorldTicksPerSecond);
            if (a.kind==Mob::giant) render_giant(out,p,yaw,glow,motion,std::sin(a.walkPhase)*a.walkWeight,a.superior);
            else if (a.kind==Mob::glassback) render_burrower(out,p+y_down(motion),yaw,motion,std::sin(a.walkPhase),a.superior);
            else if (a.kind==Mob::seamCrab)
                seam_crab::render(out,p,yaw,motion.load,motion.strike,a.walkPhase,a.walkWeight,a.superior);
            else {
                const auto first=out.size();
                const auto lean=(a.kind==Mob::lanternShade||a.kind==Mob::prismShade)
                    ? a.heading*(-.27F*motion.load+.42F*motion.strike):Vec{};
                birch_demo::dangerous_dungeon::draw_enemy(out,part,legacy_mob(a.kind),p+lean,yaw,sec,glow);
                if (a.kind==Mob::sporeBell)
                    for (auto &piece:std::span{out}.subspan(first)) {
                        const auto offset=piece.center-p;
                        const auto flare=1.F+.46F*motion.load+.68F*motion.strike;
                        piece.center=p+Vec{offset.x*flare,offset.y*(1.F-.20F*motion.load+.22F*motion.strike),offset.z*flare};
                        piece.size.x*=flare;
                        piece.size.z*=flare;
                    }
            }
            if (a.superior&&a.kind!=Mob::giant&&a.kind!=Mob::glassback&&a.kind!=Mob::seamCrab)
                part(out,p,yaw,{0,1.75F,0},{.26F,.13F,.45F},{.73F,.56F,.31F,1});
            if (a.kind==Mob::sporeBell&&(a.phase==Phase::windup||a.phase==Phase::active)) {
                for (unsigned i=0;i<16;++i) {
                    const float t=static_cast<float>(i)*std::numbers::pi_v<float>/8.F;
                    const float r=spore_radius(a);
                    const auto c=a.committed+Vec{r*std::cos(t),.12F,r*std::sin(t)};
                    const auto tint=a.phase==Phase::active?Color{.67F,.39F,.91F,.78F}:
                                         Color{.53F,.32F,.77F,.40F+.40F*glow};
                    out.push_back({c,{.15F,.06F+.17F*glow,.15F},tint,t});
                }
            }
            if (a.kind==Mob::glassback&&a.phase==Phase::windup) {
                for (unsigned i=1;i<=7;++i) {
                    const float d=static_cast<float>(i)*.46F;
                    if (d>glow*3.45F) break;
                    const auto q=p+a.heading*d;
                    if (!visible(play,p+Vec{0,.24F,0},q+Vec{0,.24F,0})) break;
                    out.push_back({q+Vec{0,.05F,0},{.17F,.075F,.17F},{.85F,.63F,.28F,.88F},d});
                }
            }
        }
        return out;
    }

  private:
    static constexpr birch_demo::dangerous_dungeon::Mob legacy_mob(Mob mob) {
        using Legacy=birch_demo::dangerous_dungeon::Mob;
        switch (mob) {
        case Mob::shade: return Legacy::shade;
        case Mob::giant: return Legacy::giant;
        case Mob::lanternShade: return Legacy::lanternShade;
        case Mob::glassback: return Legacy::glassback;
        case Mob::sporeBell: return Legacy::sporeBell;
        case Mob::prismShade: return Legacy::prismShade;
        case Mob::seamCrab: break; // Cavern's own combat profile and renderer.
        }
        throw std::logic_error("No Realm combat profile for Seam Crab");
    }
    static constexpr float radius(const Actor &a) {
        return a.kind==Mob::giant?.79F:a.kind==Mob::glassback?.43F:a.kind==Mob::seamCrab?seam_crab::hitRadius:.32F;
    }
    static constexpr float height(const Actor &a) {
        return a.kind==Mob::giant?2.90F:a.kind==Mob::glassback?.84F:a.kind==Mob::seamCrab?seam_crab::bodyHeight:1.82F;
    }
    static constexpr Tick windup(const Actor &a) {
        return a.kind==Mob::giant?87:a.kind==Mob::glassback?65:a.kind==Mob::sporeBell?102:a.kind==Mob::prismShade?108:a.kind==Mob::seamCrab?seam_crab::tellTicks:75;
    }
    static constexpr float spore_radius(const Actor &a) {return a.superior?1.35F:1.16F;}
    static constexpr float lightningRadius=1.55F;
    static constexpr Tick lightningFlashTicks=19U;
    static constexpr Vec planar(Vec v) {return {v.x,0,v.z};}
    static std::optional<Vec> lightning_ground(const World &play,Vec feet) {
        const auto floor=play.terrain().solid_ray(feet+Vec{0,.18F,0},{0,-1,0},2.8F);
        if (floor.status!=birch::QueryStatus::complete||floor.outsideWorld||!floor.hit||
            floor.hit->normal.y<.6F) return {};
        return floor.hit->point;
    }
    static float strike_intensity(const Actor &a,Tick now,float alpha) {
        const float left=static_cast<float>(a.until>now?a.until-now:0)-alpha;
        return std::clamp(left/static_cast<float>(lightningFlashTicks),0.F,1.F);
    }
    static void beam(birch::DrawList &draw,Vec start,Vec end,float width,birch::Color color) {
        const auto direction=end-start, forward=normalized(direction);
        const auto right=normalized(cross(Vec{0,0,1},forward));
        const auto up=cross(forward,right);
        const auto first=draw.vertices.size();
        draw.box({-width*.5F,-width*.5F,0},{width,width,length(direction)},color);
        for (auto &v:std::span{draw.vertices}.subspan(first))
            v.position=start+right*v.position.x+up*v.position.y+forward*v.position.z;
    }
    static bool visible(const World &play,Vec a,Vec b) {
        const auto d=b-a;
        const auto n=length(d);
        if (n<.001F) return true;
        const auto ray=play.terrain().solid_ray(a,d/n,n);
        return ray.status==birch::QueryStatus::complete&&!ray.hit&&!ray.outsideWorld;
    }
    static bool inside(birch::Aabb b,Vec p) {
        return p.x>=b.min.x&&p.y>=b.min.y&&p.z>=b.min.z&&p.x<=b.max.x&&p.y<=b.max.y&&p.z<=b.max.z;
    }
    static bool dry_sweep(const World &play,const Actor &a,Vec start,Vec end) {
        using namespace birch;
        if (std::abs(start.y-end.y)>.05F) return false;
        const auto n=static_cast<int>(std::ceil(length(end-start)/(.75F*kWorldVoxelSize)));
        const auto &materials=play.definition().materials();
        const auto axis=[](float v){ return static_cast<std::int64_t>(std::floor(v/kWorldVoxelSize)); };
        const auto read=[&](Vec p) { return play.terrain().resident_material({axis(p.x),axis(p.y),axis(p.z)}); };
        // Probe the volume before ranking a route; the motor still validates
        // each exact step. A missing resident sample is not a clear corridor.
        for (int i=0;i<=n;++i) {
            const auto p=lerp(start,end,static_cast<float>(i)/static_cast<float>(std::max(1,n)));
            const auto r=radius(a);
            for (const auto dx:{-r,0.F,r}) for (const auto dz:{-r,0.F,r}) {
                const auto ground=read(p+Vec{dx,-.10F,dz});
                if (!ground||!materials[*ground].solid) return false;
                for (float y=.08F;y<height(a);y+=kWorldVoxelSize) {
                    const auto m=read(p+Vec{dx,y,dz});
                    if (!m||materials[*m].solid||materials[*m].liquid) return false;
                }
            }
        }
        return true;
    }
    Vec way_to(const World &play,const Actor &a,Vec from,Vec goal) const {
        using dungeon::at;
        goal.y=from.y;
        if (dry_sweep(play,a,from,goal)) return goal;
        constexpr std::array quarry{at(180,53,131),at(201,53,136),at(203,53,154),at(179,53,155)};
        constexpr std::array upper{at(179,82,49),at(210,82,48),at(211,82,60),at(198,82,61),
                                    at(195,82,65),at(179,82,66)};
        constexpr std::array aqueduct{at(48,91,97),at(63,91,97),at(66,91,109),at(50,91,113),
                                      at(68,91,127),at(69,91,139)};
        constexpr std::array cistern{at(129,29,178),at(138,29,182),at(152,29,180),
                                     at(156,29,170),at(154,29,157),at(138,29,159)};
        const std::span<const Vec> legacyLanes=a.room==0?std::span<const Vec>{aqueduct}:
            a.room==1?std::span<const Vec>{cistern}:a.room==2?std::span<const Vec>{quarry}:
                       std::span<const Vec>{upper};
        const auto lanes=scoped_?std::span<const Vec>{lanes_[a.room]}:legacyLanes;
        // Reverse shortest paths from the goal on this small authored
        // visibility graph; choose a reachable next point, not a corner
        // that is geometrically close but on the other side of a wall.
        std::array<float,maxLanes> cost;
        cost.fill(1e6F);
        for (std::size_t i=0;i<lanes.size();++i)
            if (dry_sweep(play,a,lanes[i],goal)) cost[i]=length(lanes[i]-goal);
        std::array<bool,maxLanes> used{};
        for (std::size_t j=0;j<lanes.size();++j) {
            auto best=lanes.size();
            for (std::size_t i=0;i<lanes.size();++i)
                if (!used[i]&&cost[i]<1e6F&&(best==lanes.size()||cost[i]<cost[best])) best=i;
            if (best==lanes.size()) break;
            used[best]=true;
            for (std::size_t i=0;i<lanes.size();++i) {
                const auto newCost=cost[best]+length(lanes[best]-lanes[i]);
                if (!used[i]&&newCost<cost[i]&&dry_sweep(play,a,lanes[best],lanes[i])) cost[i]=newCost;
            }
        }
        Vec next=from;
        float best=1e6F;
        for (std::size_t i=0;i<lanes.size();++i) {
            const auto d=length(lanes[i]-from);
            if (d>.24F&&d+cost[i]<best&&dry_sweep(play,a,from,lanes[i])) {
                best=d+cost[i];
                next=lanes[i];
            }
        }
        return next;
    }
    static bool step_toward(World& play,Actor& a,Vec from,Vec goal,float speed) {
        const auto d=planar(goal-from);
        const auto n=length(d);
        if (n<.035F) return false;
        const auto stride=std::min(n,speed*birch::kWorldFixedStep);
        if (!play.try_grounded_actor_step(a.id,d*(stride/n),radius(a),height(a))) return false;
        a.heading=d/n;
        a.walkPhase+=stride*7.F;
        a.walkWeight=std::min(a.walkWeight+.13F,1.F);
        return true;
    }
    void release(Actor &a) {
        if (melee_&&*melee_==a.id) melee_.reset();
    }
    void hurt(World &play,Actor& a,float amount) {
        if (!a.hit&&play.apply_entity_hit(a.id,play.player_handle(),birch::Attribute::health,
                                         -amount*(a.superior?1.17F:1.F))) a.hit=true;
    }
    void bolt(World &play,const Actor &a,Vec from) {
        using namespace birch;
        const auto direction=normalized(a.committed-from);
        const auto player=play.player_handle();
        (void)play.launch_projectile({.actor=a.id,.position=from,.velocity=direction*8.4F,
             .lifetime=1.5F,.color={1.F,.61F,.27F,1.F},.light=PointLight{{},3.8F,{1.9F,.81F,.26F}}},
            [&play,player,box=std::array<HitBox,1>{}]() mutable ->std::span<const HitBox> {
                if (play.player_dead()) return {};
                const auto p=play.position();
                box[0]={player,0,{p+Vec3{-.27F,.08F,-.27F},p+Vec3{.27F,1.61F,.27F}}};
                return box;
            },[id=a.id,player,damage=a.superior?-14.F:-11.F,onMiss=attackAvoided_](const PointHit &h,EntityRegistry &e) {
                if (h.status==HitStatus::target&&h.entity==player) e.applyHit(id,player,Attribute::health,damage);
                else if (onMiss&&birch_demo::resolved_projectile_miss(h)) onMiss();
            });
    }
    void update(World& play,Actor& a,Vec p,Tick now) {
        using namespace birch;
        a.previous=p;
        const auto currentHealth=play.entities().health(a.id).value_or(0.F);
        const bool damaged=currentHealth<a.lastHealth;
        a.lastHealth=currentHealth;
        a.walkWeight=std::max(a.walkWeight-.07F,0.F);
        const auto player=play.position();
        const auto target=player-p;
        const auto d=length(planar(target));
        const bool giant=a.kind==Mob::giant,burrower=a.kind==Mob::glassback,
                   spore=a.kind==Mob::sporeBell,lantern=a.kind==Mob::lanternShade,
                   lightning=a.kind==Mob::prismShade,crab=a.kind==Mob::seamCrab;
        const bool sameFloor=std::abs(target.y)<.72F;
        const auto torso=player+Vec{0,1.04F,0};
        const auto origin=p+Vec{0,giant?1.55F:burrower?.34F:crab?.54F:1.32F,0};
        const bool inRoom=inside(approaches_[a.room],player);
        if (play.player_dead()||(scoped_&&!inRoom)) {
            release(a);
            a.phase=Phase::retreat;
            a.memoryUntil=0;
            a.sawPlayer=false;
        }
        if (a.phase==Phase::windup) {
            if (now<a.until) return;
            a.phase=Phase::active;
            a.until=now+(giant&&scoped_?giantRushTicks:burrower?34U:spore?72U:lightning?lightningFlashTicks:crab?seam_crab::impactTicks:1U);
            if (crab) {
                play_encounter_sound(play,origin,EncounterSound::heavy);
                const auto ray=play.terrain().solid_ray(origin,normalized(torso-origin),length(torso-origin));
                if (ray.status==QueryStatus::complete&&!ray.outsideWorld) {
                    if (!ray.hit&&seam_crab::contains(a.committed,a.heading,player)) hurt(play,a,seam_crab::damage);
                    else if (attackAvoided_) attackAvoided_();
                }
            }
            if (lightning) {
                const auto strike=a.committed+Vec{0,.31F,0};
                const auto ray=play.terrain().solid_ray(strike,normalized(torso-strike),length(torso-strike));
                if (ray.status==QueryStatus::complete&&!ray.outsideWorld) {
                    if (std::abs(player.y-a.committed.y)<.72F&&
                        lengthSquared(planar(player-a.committed))<=lightningRadius*lightningRadius&&!ray.hit)
                        hurt(play,a,16.F);
                    else if (attackAvoided_) attackAvoided_();
                }
            }
            if (lantern&&visible(play,origin,a.committed)) bolt(play,a,origin);
            if (giant&&!scoped_) {
                const auto sight=play.terrain().solid_ray(origin,normalized(torso-origin),length(torso-origin));
                if (sight.status==QueryStatus::complete&&!sight.outsideWorld) {
                    if (sameFloor&&d<=2.85F&&dot(a.heading,normalized(planar(target)))>.55F&&!sight.hit)
                        hurt(play,a,19.F);
                    else if (attackAvoided_) attackAvoided_();
                }
            }
        }
        if (a.phase==Phase::active) {
            if (now<a.until) {
                if (giant&&scoped_&&!a.blocked) {
                    const auto front=dot(planar(target),a.heading);
                    const auto across=std::abs(dot(planar(target),seam_crab::side(a.heading)));
                    if (sameFloor&&front>=0.F&&front<=giantRushReach&&across<=giantRushWidth&&
                        visible(play,origin,torso)) {
                        hurt(play,a,19.F);
                        a.blocked=true;
                    } else if (!inside(approaches_[a.room],p+a.heading*(giantRushSpeed*kWorldFixedStep))||
                               !step_toward(play,a,p,p+a.heading,giantRushSpeed)) {
                        a.blocked=true;
                    }
                }
                if (burrower) {
                    if (!a.blocked&&!step_toward(play,a,p,p+a.heading,9.8F)) a.blocked=true;
                    if (!a.blocked&&sameFloor&&d<.90F&&visible(play,origin,torso)) hurt(play,a,14.F);
                }
                if (spore&&std::abs(player.y-a.committed.y)<.6F&&length(planar(player-a.committed))<=spore_radius(a)&&
                    visible(play,a.committed+Vec{0,.43F,0},torso)) hurt(play,a,12.F);
                return;
            }
            if (attackAvoided_&&(burrower||spore)&&!a.hit&&!a.blocked) {
                const auto at=spore?a.committed+Vec{0,.43F,0}:origin;
                const auto sight=play.terrain().solid_ray(at,normalized(torso-at),length(torso-at));
                if (sight.status==QueryStatus::complete&&!sight.outsideWorld)
                    attackAvoided_(); // Exactly once per active attack, not per tick in the hazard.
            }
            if (giant&&scoped_&&!a.hit&&attackAvoided_) attackAvoided_();
            release(a);
            a.phase=Phase::recover;
            a.until=now+recovery(a);
        }
        if (a.phase==Phase::recover&&now<a.until) return;

        const bool engaged=!play.player_dead()&&inRoom&&
                           length(target)<(giant?17.F:12.F);
        if (!engaged) {
            a.memoryUntil=0;
            a.sawPlayer=false;
        } else if (damaged&&scoped_) {
            // Take fire seriously even if a ledge occludes the normal sight ray.
            // Investigation does not grant a through-wall attack.
            a.remembered=player;
            a.memoryUntil=now+240;
            a.nextPlan=now;
            a.sawPlayer=visible(play,origin,torso);
        } else if (now>=a.nextSense) {
            a.nextSense=now+8;
            a.sawPlayer=visible(play,origin,torso);
            if (a.sawPlayer) {
                a.remembered=player;
                a.memoryUntil=now+240;
            }
        }
        const bool sees=engaged&&a.sawPlayer;
        const bool searching=engaged&&!sees&&now<a.memoryUntil;
        const auto wanted=sees?player:searching?a.remembered:a.home;
        a.phase=sees?Phase::pursue:searching?Phase::search:Phase::retreat;
        const bool attack=sees&&((lantern||lightning)?length(target)<8.8F:
                           spore?sameFloor&&d<5.7F:burrower?sameFloor&&d<3.4F:
                           crab?sameFloor&&d>=.74F&&d<1.66F:
                           sameFloor&&d<(giant&&scoped_?3.45F:2.53F));
        const auto ground=attack&&lightning?lightning_ground(play,player):std::nullopt;
        if (attack&&(!lightning||ground)&&visible(play,origin,torso)&&(!(giant||burrower||crab)||!melee_)) {
            if (giant||burrower||crab) melee_=a.id;
            if (d>.01F) a.heading=planar(target)/d;
            a.committed=lightning?*ground:(crab||(giant&&scoped_))?p:spore?player:torso;
            a.hit=false;
            a.blocked=false;
            a.phase=Phase::windup;
            a.until=now+windup(a);
            play_encounter_sound(play,origin,lightning?EncounterSound::lightning:giant?EncounterSound::heavy:
                (burrower||crab)?EncounterSound::burrower:spore?EncounterSound::spore:EncounterSound::shade);
            return;
        }
        if (spore || (!engaged&&lengthSquared(a.home-p)<.015F)) return;
        // Keep the high Lantern on its real perch. A future step-aware motor
        // can extend those options without allowing legs to cross solid voxels.
        if ((lantern||lightning)&&(!sameFloor||d<3.F)&&sees) return;
        const bool meleePressure=scoped_&&sees&&(giant||crab);
        if ((giant||crab)&&attack&&!meleePressure) return;
        if (now>=a.nextPlan) {
            a.nextPlan=now+24;
            // Point-blank players can force a step back before the crab
            // commits. It never needs to phase through its opponent.
            const auto goal=crab&&sees&&d>.01F&&d<.74F?p-planar(target)/d*.85F:wanted;
            a.guide=way_to(play,a,p,goal);
            if (meleePressure) {
                const bool yielding=melee_&&*melee_!=a.id;
                const float reach=giant?2.21F:1.37F;
                const float spacing=yielding ? reach+.60F : reach;
                const auto away=d>.01F ? -1.F*planar(target)/d : -1.F*a.heading;
                const Vec side{-away.z,0.F,away.x};
                const auto center=Vec{player.x,p.y,player.z};
                const auto floor=approaches_[a.room];
                // Aim to stand within striking range, not on the player's
                // voxel. The latter may have room for a player but not a giant.
                // A queued attacker takes a flank rather than staring beside
                // the attacker winding up, without adding simultaneous hits.
                const float bias=(a.id.index%2==0)?1.F:-1.F;
                constexpr std::array offsets{0.F,.75F,-.75F,1.8F,-1.8F,3.1F};
                for (const auto angle:offsets) {
                    if (yielding&&angle==0.F) continue;
                    const auto stance=center+(away*std::cos(angle)+side*(bias*std::sin(angle)))*spacing;
                    if (lengthSquared(stance-p)<.04F||!inside(floor,stance)) continue;
                    if (dry_sweep(play,a,p,stance)&&visible(play,stance+(origin-p),torso)) {
                        a.guide=stance;
                        break;
                    }
                }
            }
        }
        if (!step_toward(play,a,p,a.guide,giant?2.70F:burrower?2.22F:crab?2.05F:1.73F))
            a.walkWeight=0;
    }
    struct AttackPose { float load{},strike{}; };
    static constexpr Tick recovery(const Actor &a) {
        return a.kind==Mob::giant?128U:a.kind==Mob::glassback?97U:a.kind==Mob::sporeBell?135U:a.kind==Mob::prismShade?152U:a.kind==Mob::seamCrab?seam_crab::recoveryTicks:112U;
    }
    static AttackPose pose(const Actor &a,Tick now,float alpha) {
        const float left=static_cast<float>(a.until>now?a.until-now:0)-alpha;
        const auto ease=[](float t) {
            return birch::AnimationTrack<float>{0.F,1.F,birch::AnimationCurve::smooth}.sample(t);
        };
        if (a.phase==Phase::windup) {
            const auto t=1.F-left/static_cast<float>(windup(a));
            // The last part of the tell is a committed swing, not a snap
            // from the loaded pose into recovery on the damage tick.
            const auto snap=ease((t-.80F)/.20F);
            return {ease(t/.69F)*(1.F-snap),snap};
        }
        if (a.phase==Phase::active) return {0.F,1.F};
        if (a.phase==Phase::recover) {
            const auto elapsed=static_cast<float>(recovery(a))-left;
            return {0.F,1.F-ease(elapsed/(a.kind==Mob::giant?37.F:21.F))};
        }
        return {};
    }
    static Vec y_down(AttackPose p) { return {0,-.12F*p.load+.07F*p.strike,0}; }
    static float charge(const Actor &a,Tick now,float alpha) {
        if (a.phase==Phase::active) return 1.F;
        if (a.phase!=Phase::windup) return 0.F;
        const auto t=1.F-(static_cast<float>(a.until>now?a.until-now:0)-alpha)/static_cast<float>(windup(a));
        return birch::AnimationTrack<float>{0.F,1.F,birch::AnimationCurve::smooth}.sample(t);
    }
    static void part(std::vector<Part>& out,Vec p,float yaw,Vec center,Vec size,birch::Color color) {
        const auto c=std::cos(yaw),s=std::sin(yaw);
        out.push_back({p+Vec{center.x*c-center.z*s,center.y,center.x*s+center.z*c},size,color,yaw});
    }
    static void render_giant(std::vector<Part>& out,Vec p,float yaw,float charge,AttackPose motion,float gait,bool superior) {
        using birch::Color;
        const Color stone{.31F,.28F,.34F,1},dense{.20F,.18F,.23F,1},
            crust=superior?Color{.54F,.42F,.29F,1}:Color{.42F,.39F,.43F,1},
            slit{.72F+.25F*charge,.35F+.30F*charge,.18F,1};
        part(out,p,yaw,{-.10F,1.67F,0},{.91F,1.10F,1.12F},stone);
        part(out,p,yaw,{-.23F,2.22F,0},{1.06F,.53F,1.56F},crust);
        part(out,p,yaw,{.19F,2.56F,0},{.68F,.41F,.71F},dense);
        part(out,p,yaw,{.539F,2.59F,0},{.025F,.07F,.39F},slit);
        for (const float side:{-1.F,1.F}) {
            const float stride=side*gait, lift=motion.load*(side>0?1.F:.62F);
            part(out,p,yaw,{.21F*stride,.68F,side*.45F},{.50F,.86F,.48F},stone);
            part(out,p,yaw,{.29F*stride,.19F+.10F*std::max(0.F,stride),side*.45F},{.72F,.38F,.53F},dense);
            part(out,p,yaw,{.02F,2.03F,side*.87F},{.67F,.65F,.48F},crust);
            part(out,p,yaw,{.28F-.81F*lift+.59F*motion.strike,1.56F+.71F*lift-.20F*motion.strike,side*(.93F-.34F*motion.strike)},{.60F,.76F,.46F},stone);
            part(out,p,yaw,{.47F-1.03F*lift+1.03F*motion.strike,1.12F+1.12F*lift-.26F*motion.strike,side*(.91F-.42F*motion.strike)},{.62F,.51F,.52F},dense);
        }
    }
    static void render_burrower(std::vector<Part>& out,Vec p,float yaw,AttackPose motion,float gait,bool superior) {
        using birch::Color;
        const Color hide{.20F,.15F,.12F,1},ridge=superior?Color{.70F,.43F,.26F,1}:Color{.48F,.35F,.25F,1};
        part(out,p,yaw,{0,.26F,0},{1.30F,.36F,.46F},hide);
        for (int i=0;i<4;++i) {
            const float x=-.46F+static_cast<float>(i)*.24F;
            part(out,p,yaw,{x,.43F+.04F*std::sin(x*5+gait),0},{.27F,.30F,.43F},ridge);
        }
        part(out,p,yaw,{.62F-.22F*motion.load+.25F*motion.strike,.23F,0},{.39F,.28F,.48F},hide);
        for (const float side:{-1.F,1.F}) {
            part(out,p,yaw,{.66F-.22F*motion.load+.25F*motion.strike,.25F,side*.23F},{.20F,.11F,.027F},{.87F,.65F,.27F,1});
            part(out,p,yaw,{-.22F+.13F*gait*side,.12F,side*.35F},{.65F,.17F,.20F},ridge);
        }
    }
    static constexpr std::size_t maxLanes=8;
    std::array<std::vector<Entity>,4> guards_{};
    std::array<birch::Aabb,4> approaches_{};
    std::array<std::vector<Vec>,4> lanes_{};
    bool scoped_{};
    std::vector<Actor> actors_;
    mutable std::vector<birch::HitBox> boxes_;
    std::optional<Entity> melee_;
    birch_demo::AttackAvoided attackAvoided_;
    birch_demo::DangerousEncounters& shades_;
};
} // namespace dangerous_cavern
