#pragma once
#include "combat_target.hpp"
#include "disciplines.hpp"
#include "encounter_audio.hpp"
#include "encounter_participants.hpp"

#include "world.hpp"
#include "../shared/dangerous/dangerous_encounters.hpp"
#include "birch/animation.hpp"

#include <array>
#include <cmath>
#include <limits>
#include <optional>
#include <span>

namespace dangerous_cavern {

// The coordinate is the clearing near the requested HUD position
// (364.6 m, 39.0 m, 272.6 m). Find a nearby authored dry footprint, not
// a spawn above the terrain or a global day/night enemy scatter.
[[nodiscard]] inline std::optional<birch::Vec3> training_home() {
    using namespace birch;
    static const auto home=[]()->std::optional<Vec3> {
        const auto scene=world();
        const auto &m=scene->materials();
        constexpr int x0=1094,z0=818;
        for(int ring=0;ring<=39;ring+=3) {
            for(int dz=-ring;dz<=ring;dz+=3) for(int dx=-ring;dx<=ring;dx+=3) {
                if (std::max(std::abs(dx),std::abs(dz))!=ring) continue;
                const int x=x0+dx,z=z0+dz,y=scene->ground_height(x,z);
                bool fit=y>0&&std::abs(y-117)<=12;
                for(int iz=-3;fit&&iz<=3;++iz) for(int ix=-3;fit&&ix<=3;++ix) {
                    const auto floor=scene->material({x+ix,y-1,z+iz});
                    fit=m[floor].solid;
                    for(int h=0;fit&&h<6;++h) {
                        const auto id=scene->material({x+ix,y+h,z+iz});
                        fit=!m[id].solid&&!m[id].liquid;
                    }
                }
                if (fit) return Vec3{static_cast<float>(x)+.5F,static_cast<float>(y),
                                     static_cast<float>(z)+.5F}*kWorldVoxelSize;
            }
        }
        return {};
    }();
    return home;
}

class TrainingGround {
    using World=birch::WorldPlay;
    using Vec=birch::Vec3;
    using Tick=birch::GrowthTick;
    using Entity=birch::EntityHandle;
    enum class Phase { idle, pursue, windup, recover, returnHome };
    birch_demo::AttackAvoided attackAvoided_;
  public:
    static constexpr float health=27.F;
    static constexpr Tick respawnDelay=8U*birch::kWorldTicksPerSecond;
    static constexpr std::string_view name="Brambleback";
    void set_attack_avoided(birch_demo::AttackAvoided onMiss) { attackAvoided_ = std::move(onMiss); }
    void set_player_targets(EncounterParticipants::Roster roster, EncounterParticipants::Avoided avoided) {
        participants_ = {std::move(roster), std::move(avoided)};
    }

    void synchronize(World &play,const birch::WorldCalendar &time,bool cycle) {
        using namespace birch;
        const bool daylight=!cycle||(time.hour>=6U&&time.hour<19U);
        const auto now=play.time();
        if (body_&&(!play.entities().alive(*body_)||play.entity_dead(*body_))) {
            retire(play);
            readyAt_=now+respawnDelay;
        }
        if (!daylight) {
            retire(play);
            return;
        }
        if (!home_||!play.ready()) return;
        const auto *nearby=participants_.active(play,participants_.nearest(play,*home_));
        const auto d=nearby?length(nearby->position-*home_):std::numeric_limits<float>::infinity();
        if (d>32.F) {
            retire(play);
            return;
        }
        if (body_||now<readyAt_||d>24.F||d<1.4F) return;
        const auto c=cell(*home_);
        if (!play.terrain().collision_ready(columnOf(c))) return;
        // Revalidate the live terrain: edits or unavailable cells don't
        // make a valid new spawn even when the authored patch was clear.
        for (int z=-1;z<=1;++z) for(int x=-1;x<=1;++x) {
            const auto ground=play.terrain().resident_material({c.x+x,c.y-1,c.z+z});
            if (!ground||!play.definition().materials()[*ground].solid) return;
            for (int y=0;y<4;++y) {
                const auto m=play.terrain().resident_material({c.x+x,c.y+y,c.z+z});
                if (!m||play.definition().materials()[*m].solid||play.definition().materials()[*m].liquid) return;
            }
        }
        body_=play.spawn_mortal_entity(*home_,{0.F,health,health});
        phase_=Phase::idle;
        previous_=*home_;
        heading_={1,0,0};
        until_=0;
        alerted_=false;
        stride_=0;
    }

    void step(World &play) {
        using namespace birch;
        if (!body_||!home_||!play.ready()) return;
        const auto *entity=play.entities().get(*body_);
        if (!entity||play.entity_dead(*body_)||play.entities().health(*body_).value_or(0)<=0.F) return;
        const auto p=entity->position;
        previous_=p;
        const auto now=play.time();
        if (ward_stunned(play, *body_)) {
            phase_ = Phase::recover;
            until_ = now + 1U;
            return;
        }
        const auto target=phase_==Phase::windup?committedTarget_:participants_.nearest(play,p);
        const auto *body=participants_.active(play,target);
        const auto player=body?body->position:p;
        const auto delta=player-p;
        const auto flat=Vec{delta.x,0,delta.z};
        const auto d=length(flat);
        const bool atHeight=std::abs(delta.y)<.72F;
        const auto inReach=atHeight&&d<1.43F;
        const bool permitted=body&&!play.entity_dead(*target)&&length(player-*home_)<11.F;
        const auto visible=[&] {
            const auto a=p+Vec{0,.44F,0};
            const auto b=player+Vec{0,.72F,0};
            const auto ray=play.terrain().solid_ray(a,normalized(b-a),length(b-a));
            return ray.status==QueryStatus::complete&&!ray.hit&&!ray.outsideWorld;
        };
        if (!permitted) {
            alerted_=false;
            phase_=Phase::returnHome;
        }
        if (phase_==Phase::windup) {
            if (now<until_) return;
            const auto a=p+Vec{0,.44F,0};
            const auto b=player+Vec{0,.72F,0};
            const auto sight=play.terrain().solid_ray(a,normalized(b-a),length(b-a));
            if (sight.status==QueryStatus::complete&&!sight.outsideWorld) {
                if (inReach&&d>0.F&&dot(flat/d,heading_)>.52F&&!sight.hit)
                    (void)play.apply_entity_hit(*body_,*target,Attribute::health,-4.F);
                else if (participants_.avoided) participants_.avoided(*target);
                else if (attackAvoided_) attackAvoided_();
            }
            phase_=Phase::recover;
            until_=now+120U;
            return;
        }
        if (phase_==Phase::recover&&now<until_) return;
        if (phase_==Phase::returnHome&&lengthSquared(p-*home_)<.025F) phase_=Phase::idle;
        if (permitted&&atHeight&&(alerted_||d<2.8F)&&visible()) {
            phase_=Phase::pursue;
            if (inReach) {
                if (d>.01F) heading_=flat/d;
                committedTarget_=target;
                phase_=Phase::windup;
                until_=now+69U;
                play_encounter_sound(play,p+Vec{0,.55F,0},EncounterSound::burrower);
                return;
            }
        } else if (phase_==Phase::pursue||phase_==Phase::recover) phase_=Phase::returnHome;
        if (phase_==Phase::idle) return;
        const auto goal=phase_==Phase::returnHome?*home_:player;
        const Vec plan{goal.x-p.x,0,goal.z-p.z};
        const float distance=length(plan);
        if (distance<.10F) return;
        const Vec front=plan/distance;
        for (const float side:{0.F,-.63F,.63F}) {
            const auto dir=normalized(front+Vec{-front.z,0,front.x}*side);
            const auto ds=std::min(distance,1.55F*kWorldFixedStep);
            if (lengthSquared(p+dir*ds-*home_)>64.F) continue;
            if (play.try_grounded_actor_step(*body_,dir*ds,.36F,.81F)) {
                heading_=dir;
                stride_+=ds*11.F;
                break;
            }
        }
    }

    [[nodiscard]] bool owns(Entity id) const noexcept {return body_&&*body_==id;}
    void alert(Entity id) noexcept {if (owns(id)) alerted_=true;}
    static birch::HitBox hit_region(Entity actor, Vec p) {
        return combat_target({actor,0,{p+Vec{-.52F,.04F,-.40F},p+Vec{.52F,.83F,.40F}}});
    }
    [[nodiscard]] std::optional<birch::HitBox> hit_box(const World &play) const {
        if (!body_||play.entity_dead(*body_)||play.entities().health(*body_).value_or(0)<=0.F) return {};
        const auto *a=play.entities().get(*body_);
        if (!a) return {};
        return hit_region(*body_,a->position);
    }
    [[nodiscard]] std::optional<birch_demo::EnemyPose> visual_pose(const World &play, float alpha) const {
        using namespace birch;
        if (!body_ || play.entity_dead(*body_)) return {};
        const auto *body = play.entities().get(*body_);
        if (!body) return {};
        const float wound = phase_ == Phase::windup
            ? 1.F - static_cast<float>(until_ > play.time() ? until_ - play.time() : 0) / 69.F : 0.F;
        return birch_demo::EnemyPose{
            .model = birch_demo::EnemyModel::brambleback,
            .origin = lerp(previous_, body->position, std::clamp(alpha, 0.F, 1.F)),
            .yaw = std::atan2(heading_.z, heading_.x),
            .walkPhase = stride_,
            .walkWeight = phase_ == Phase::pursue || phase_ == Phase::returnHome ? 1.F : 0.F,
            .charge = AnimationTrack<float>{0.F,1.F,AnimationCurve::smooth}.sample(wound),
            .windingUp = phase_ == Phase::windup,
        };
    }

    void sample(const World &play, float alpha, std::vector<birch_demo::DangerousPart> &out) const {
        if (const auto pose = visual_pose(play, alpha)) append_model(out, *pose);
    }

    static void append_model(std::vector<birch_demo::DangerousPart> &out, const birch_demo::EnemyPose &visual) {
        using namespace birch;
        const auto p = visual.origin;
        const auto yaw = visual.yaw;
        const Vec heading{std::cos(yaw), 0.F, std::sin(yaw)};
        const Vec side{-heading.z, 0.F, heading.x};
        const auto tell = visual.charge;
        const auto part=[&](Vec at,Vec size,Color color) {
            const auto c=p+heading*at.x+Vec{0,at.y,0}+side*at.z;
            out.push_back({c,size,color,yaw});
        };
        const Color haunch{.30F,.20F,.135F,1},hoof{.18F,.12F,.095F,1},moss{.34F,.44F,.21F,1};
        part({-.12F,.40F,0},{.76F,.43F,.54F},haunch);
        part({.34F,.37F-.12F*tell,0},{.37F,.32F,.43F},{.40F,.27F,.15F,1});
        part({.58F,.29F-.12F*tell,0},{.21F,.18F,.29F},{.53F,.34F,.22F,1});
        for (const auto i:{-.29F,-.07F,.15F}) {
            const float h=.65F+.11F*tell+(.16F-std::abs(i))*.15F;
            part({i,h,0},{.13F,.30F,.34F},moss);
        }
        for (const auto z:{-.22F,.22F}) {
            part({.36F,.57F-.10F*tell,z*.73F},{.12F,.23F,.09F},haunch);
            part({.45F,.43F-.12F*tell,z*.85F},{.074F,.06F,.07F},{.70F+.26F*tell,.47F,.18F,1});
            part({.55F,.26F-.1F*tell,z*.69F},{.20F,.06F,.056F},{.78F,.71F,.49F,1});
            for (const auto x:{-.37F,.15F}) {
                const float gait=std::sin(visual.walkPhase)*visual.walkWeight*std::copysign(.10F,x*z);
                part({x+gait,.13F+std::max(0.F,gait*.35F),z},{.17F,.27F,.15F},hoof);
            }
        }
    }

  private:
    [[nodiscard]] static birch::CellCoord cell(Vec p) noexcept {
        const auto f=[](float x){return static_cast<std::int64_t>(std::floor(x/birch::kWorldVoxelSize));};
        return {f(p.x),f(p.y+.06F),f(p.z)};
    }
    void retire(World &play) {
        if (body_) (void)play.despawn_game_actor(*body_);
        body_.reset();
    }
    const std::optional<Vec> home_{training_home()};
    std::optional<Entity> body_;
    std::optional<Entity> committedTarget_;
    EncounterParticipants participants_;
    Tick readyAt_{},until_{};
    Phase phase_{Phase::idle};
    Vec previous_{},heading_{1,0,0};
    float stride_{};
    bool alerted_{};
};
} // namespace dangerous_cavern
