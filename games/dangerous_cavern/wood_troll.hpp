#pragma once
#include "combat_target.hpp"
#include "encounter_audio.hpp"
#include "disciplines.hpp"
#include "encounter_participants.hpp"

#include "world.hpp"
#include "../shared/dangerous/dangerous_encounters.hpp"
#include "birch/animation.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <optional>
#include <vector>

namespace dangerous_cavern {

class WoodTroll {
    using World = birch::WorldPlay;
    using Entity = birch::EntityHandle;
    using Vec = birch::Vec3;
    using Tick = birch::GrowthTick;
    enum class Phase { patrol, pursuit, windup, strike, recover, retreat };
    static constexpr float bodyRadius = .65F, bodyHeight = 2.42F, reach = 2.63F;
    static constexpr float territory = 9.35F, attackTerritory = 9.F;
    static constexpr Tick windupTicks = 91U, strikeTicks = 18U, recoveryTicks = 115U;
    static constexpr Tick respawnTicks = 80U * birch::kWorldTicksPerSecond;

  public:
    static constexpr std::string_view name = "Wood Troll";
    static constexpr float health = 100.F;
    static constexpr float strikeDamage = 18.F;

    void set_attack_avoided(birch_demo::AttackAvoided callback) { attackAvoided_ = std::move(callback); }
    void set_player_targets(EncounterParticipants::Roster roster, EncounterParticipants::Avoided avoided) {
        participants_ = {std::move(roster), std::move(avoided)};
    }

    void synchronize(World &play, const birch::WorldCalendar &calendar, bool dayNight) {
        using namespace birch;
        const auto now = play.time();
        if (body_ && (!play.entities().alive(*body_) || play.entity_dead(*body_))) {
            retire(play);
            nextSpawn_ = now + respawnTicks;
        }
        const bool daytime = !dayNight || (calendar.hour >= 6U && calendar.hour < 19U);
        const auto center = wood_troll_clearing();
        const auto *nearby = participants_.active(play, participants_.nearest(play, center));
        const auto distance = nearby ? length(nearby->position - center) : std::numeric_limits<float>::infinity();
        if (!daytime || distance > 36.F) {
            retire(play);
            return;
        }
        if (body_ || now < nextSpawn_ || distance > 25.F || !play.ready()) return;
        const auto patrol = wood_troll_patrol();
        if (patrol.empty()) return;
        const auto home = patrol.front();
        if (length(nearby->position - home) < 1.9F || !spawn_support(play, home)) return;
        body_ = play.spawn_mortal_entity(home, {0.F, health, health});
        previous_ = home;
        patrolIndex_ = 1U;
        phase_ = Phase::patrol;
        phaseStarted_ = until_ = now;
        facing_ = AnimatedAngle(0.F);
        locked_ = {1.F, 0.F, 0.F};
        stride_ = previousStride_ = blend_ = previousBlend_ = previousYaw_ = 0.F;
        alerted_ = false;
    }

    void step(World &play) {
        using namespace birch;
        if (!body_ || !play.ready() || play.entity_dead(*body_)) return;
        const auto *actor = play.entities().get(*body_);
        if (!actor) return;
        const auto pos = actor->position;
        previous_ = pos;
        previousStride_ = stride_;
        previousBlend_ = blend_;
        previousYaw_ = facing_.value();
        blend_ = std::max(0.F, blend_ - .09F);
        const auto now = play.time();
        if (ward_stunned(play, *body_)) {
            phase_ = Phase::recover;
            phaseStarted_ = now;
            until_ = now + 1U;
            return;
        }
        const auto target = phase_ == Phase::windup || phase_ == Phase::strike
            ? committedTarget_ : participants_.nearest(play, pos);
        const auto *body = participants_.active(play, target);
        const auto player = body ? body->position : pos;
        const auto delta = player - pos;
        const auto flat = planar(delta);
        const auto horizontal = length(flat);
        const auto center = wood_troll_clearing();
        const bool permitted = body && !play.entity_dead(*target) && length(planar(player - center)) < attackTerritory &&
            std::abs(player.y - center.y) <= .96F;
        const auto sight = ray_to_player(play,pos,player);
        const bool visible = sight.status == QueryStatus::complete && !sight.hit && !sight.outsideWorld;

        if (phase_ == Phase::windup) {
            turn(locked_);
            if (now < until_) return;
            phase_ = Phase::strike;
            phaseStarted_ = now;
            until_ = now + strikeTicks;
            contactResolved_ = false;
            return;
        }
        if (phase_ == Phase::strike) {
            // The same normalized half-swing that places the club out front
            // owns exactly one contact. Presentation cannot apply damage.
            if (!contactResolved_ && now - phaseStarted_ >= strikeTicks / 2U) {
                contactResolved_ = true;
                const bool contact = permitted && horizontal > .04F && horizontal < reach &&
                    std::abs(delta.y) < .78F && dot(flat / horizontal, locked_) > .67F && visible;
                if (contact)
                    (void)play.apply_entity_hit(*body_, *target, Attribute::health, -strikeDamage);
                else if (sight.status == QueryStatus::complete && !sight.outsideWorld &&
                         body && !play.entity_dead(*target)) {
                    if (participants_.avoided) participants_.avoided(*target);
                    else if (attackAvoided_) attackAvoided_();
                }
            }
            if (now < until_) return;
            phase_ = Phase::recover;
            phaseStarted_ = now;
            until_ = now + recoveryTicks;
            return;
        }
        if (phase_ == Phase::recover && now < until_) return;

        if (!permitted) {
            if (phase_ != Phase::patrol && phase_ != Phase::retreat)
                patrolIndex_ = nearest_waypoint(pos);
            if (phase_ != Phase::patrol) phase_ = Phase::retreat;
            alerted_ = false;
        } else if (visible && (horizontal < 11.5F || alerted_)) {
            alerted_ = true;
            phase_ = Phase::pursuit;
            lastSeen_ = player;
            memoryUntil_ = now + 144U;
            if (horizontal > .06F && horizontal <= reach-.19F && std::abs(delta.y) < .78F) {
                locked_ = flat / horizontal;
                committedTarget_ = target;
                phase_ = Phase::windup;
                phaseStarted_ = now;
                until_ = now + windupTicks;
                play_encounter_sound(play,pos+Vec{0,1.25F,0},EncounterSound::heavy);
                turn(locked_);
                return;
            }
        } else if (phase_ == Phase::pursuit && now >= memoryUntil_) {
            phase_ = Phase::retreat;
            patrolIndex_ = nearest_waypoint(pos);
            alerted_ = false;
        } else if (phase_ == Phase::recover) {
            phase_ = Phase::retreat;
            patrolIndex_ = nearest_waypoint(pos);
        }

        if (phase_ == Phase::pursuit) {
            const auto goal = visible ? player : lastSeen_;
            if (move(play, pos, goal, 2.60F)) return;
            // Follow the authored ring when body clearance (not just a thin
            // vision ray) rules out the direct route around a rock.
            move_flank(play, pos, goal);
        } else {
            const auto patrol = wood_troll_patrol();
            if (patrol.empty()) return;
            if (lengthSquared(planar(pos-patrol[patrolIndex_])) < .0324F) {
                patrolIndex_ = (patrolIndex_ + 1U) % patrol.size();
                phase_ = Phase::patrol;
            }
            (void)move(play,pos,patrol[patrolIndex_],phase_ == Phase::retreat ? 2.16F : 1.42F);
        }
    }

    [[nodiscard]] bool owns(Entity id) const noexcept { return body_ && *body_ == id; }
    void alert(Entity id) noexcept { if (owns(id)) alerted_ = true; }
    static birch::HitBox hit_region(Entity actor, Vec p) {
        return combat_target({actor,0,{p+Vec{-.64F,.05F,-.64F},p+Vec{.64F,bodyHeight,.64F}}});
    }
    [[nodiscard]] std::optional<birch::HitBox> hit_box(const World &play) const {
        if (!body_ || play.entity_dead(*body_)) return {};
        const auto *actor = play.entities().get(*body_);
        if (!actor) return {};
        return hit_region(*body_,actor->position);
    }

    [[nodiscard]] std::optional<birch_demo::EnemyPose> visual_pose(const World &play, float alpha) const {
        using namespace birch;
        if (!body_ || play.entity_dead(*body_)) return {};
        const auto *actor = play.entities().get(*body_);
        if (!actor) return {};
        const auto u = std::clamp(alpha,0.F,1.F);
        const auto yaw = previousYaw_ + std::remainder(facing_.value() - previousYaw_,
            2.F * std::numbers::pi_v<float>) * u;
        const auto time = static_cast<float>(play.time()-phaseStarted_) + u;
        const auto smooth = [](float a,float b,float t) { return AnimationTrack<float>{a,b,AnimationCurve::smooth}.sample(t); };
        const float charge = phase_==Phase::windup ? smooth(0.F,1.F,time/static_cast<float>(windupTicks)) : 0.F;
        const float strike = phase_==Phase::strike ? smooth(0.F,1.F,time/static_cast<float>(strikeTicks)) : 0.F;
        const float recovery = phase_==Phase::recover ? smooth(1.F,0.F,time/static_cast<float>(recoveryTicks)) : 0.F;
        return birch_demo::EnemyPose{
            .model = birch_demo::EnemyModel::woodTroll,
            .origin = lerp(previous_,actor->position,u),
            .yaw = yaw,
            .walkPhase = std::sin(std::lerp(previousStride_,stride_,u))*std::lerp(previousBlend_,blend_,u),
            .charge = charge,
            .strike = strike,
            .recovery = recovery,
            .windingUp = phase_ == Phase::windup,
            .attacking = phase_ == Phase::strike,
        };
    }

    void sample(const World &play, float alpha, std::vector<birch_demo::DangerousPart> &out) const {
        if (const auto pose = visual_pose(play, alpha)) append_model(out, *pose);
    }

    static void append_model(std::vector<birch_demo::DangerousPart> &out, const birch_demo::EnemyPose &visual) {
        using namespace birch;
        const auto pos = visual.origin;
        const auto yaw = visual.yaw;
        const Vec face{std::cos(yaw),0.F,std::sin(yaw)}, flank{-face.z,0.F,face.x};
        const auto charge = visual.charge;
        const auto strike = visual.strike;
        const auto recovery = visual.recovery;
        const auto walk = visual.walkPhase;
        const float raised = visual.windingUp ? charge : visual.attacking ? 1.F - strike : 0.F;
        const float glow = raised;
        const float lean=.10F*strike + .10F*recovery - .11F*raised;
        const float settle=.055F*std::abs(walk) + .11F*recovery;
        const auto part = [&](Vec local, Vec size, Color color,float angle=0.F) {
            out.push_back({pos+face*local.x+Vec{0.F,local.y,0.F}+flank*local.z,size,color,yaw+angle});
        };
        const Color hide{.22F,.31F,.25F,1.F}, brow{.29F,.38F,.29F,1.F}, shade{.14F,.21F,.18F,1.F},
                    bark{.255F,.18F,.12F,1.F}, moss{.34F,.42F,.25F,1.F}, ivory{.74F,.67F,.49F,1.F};
        part({lean,1.33F-settle,0.F},{.75F,1.03F,1.03F},hide);
        part({lean+.025F,1.75F-settle,0.F},{.83F,.34F,1.19F},brow);
        part({lean-.05F,1.02F-settle,0.F},{.81F,.22F,1.01F},bark);
        part({lean+.31F,1.97F-settle-.09F*raised,0.F},{.66F,.59F,.65F},hide);
        part({lean+.59F,1.78F-settle-.07F*raised,0.F},{.32F,.27F,.52F},brow);
        part({lean+.54F,2.15F-settle-.09F*raised,0.F},{.31F,.12F,.72F},shade);
        part({lean-.25F,1.82F-settle,.20F},{.42F,.32F,.48F},moss);
        part({lean-.28F,1.72F-settle,-.28F},{.49F,.22F,.36F},moss);
        for (const float side : {-1.F,1.F}) {
            const auto leg=walk*side;
            part({.015F+.18F*leg,.54F,side*.28F},{.36F,.72F,.36F},shade);
            part({.135F+.25F*leg,.16F+.12F*std::max(0.F,leg),side*.28F},{.56F,.31F,.39F},hide);
            part({lean+.66F,1.97F-settle-.09F*raised,side*.18F},{.055F,.071F,.080F},
                 {.48F+.48F*glow,.24F+.35F*glow,.14F+.11F*glow,1.F});
            part({lean+.718F,1.80F-settle-.06F*raised,side*.21F},{.075F,.185F,.076F},ivory);
            part({lean+.28F,2.00F-settle,side*.365F},{.37F,.14F,.20F},shade,side*.15F);
        }
        part({lean,1.57F-settle,-.65F},{.46F,.49F,.38F},hide);
        part({lean+.06F+.19F*walk,1.30F-settle,-.72F},{.45F,.35F,.34F},brow);
        part({lean+.19F+.19F*walk,1.04F-settle,-.70F},{.38F,.36F,.31F},hide);

        // Rotating hand and club around the shoulder sells a visible wind-up
        // and strike while the fixed-tick contact remains owned by step().
        const auto theta = visual.windingUp ? std::lerp(.80F,-1.79F,charge) :
            visual.attacking ? std::lerp(-1.79F,1.52F,strike) : .80F+.72F*recovery;
        const Vec shoulder{lean,1.64F-settle,.62F};
        const Vec elbow = shoulder + Vec{.36F*std::cos(theta),.32F*raised-.11F,.36F*std::sin(theta)};
        const Vec hand = elbow + Vec{.43F*std::cos(theta),.26F*raised-.30F,.43F*std::sin(theta)};
        part(shoulder,{.48F,.44F,.45F},hide);
        part(lerp(shoulder,elbow,.80F),{.43F,.33F,.30F},brow,theta);
        part(lerp(elbow,hand,.66F),{.45F,.31F,.30F},hide,theta);
        part(hand,{.34F,.27F,.29F},shade,theta);
        part(hand+Vec{.33F*std::cos(theta),.16F*raised,.33F*std::sin(theta)},
             {.74F,.23F,.25F},bark,theta);
        part(hand+Vec{.68F*std::cos(theta),.16F*raised,.68F*std::sin(theta)},
             {.42F,.36F,.35F},moss,theta);
    }

  private:
    [[nodiscard]] static Vec planar(Vec v) noexcept { return {v.x,0.F,v.z}; }
    [[nodiscard]] static birch::RayQuery ray_to_player(const World &play, Vec p, Vec player) {
        const auto start=p+Vec{0.F,1.50F,0.F}, end=player+Vec{0.F,1.02F,0.F};
        const auto delta=end-start;
        return play.terrain().solid_ray(start,birch::normalized(delta),birch::length(delta));
    }
    [[nodiscard]] static bool spawn_support(const World &play, Vec pos) {
        using namespace birch;
        const auto x=static_cast<std::int64_t>(std::floor(pos.x/kWorldVoxelSize));
        const auto y=static_cast<std::int64_t>(std::lround(pos.y/kWorldVoxelSize));
        const auto z=static_cast<std::int64_t>(std::floor(pos.z/kWorldVoxelSize));
        const auto &materials=play.definition().materials();
        for (int dz=-2;dz<=2;++dz) for (int dx=-2;dx<=2;++dx) {
            const auto ground=play.terrain().resident_material({x+dx,y-1,z+dz});
            if (!ground || !materials[*ground].solid) return false;
            for (int up=0;up<8;++up) {
                const auto id=play.terrain().resident_material({x+dx,y+up,z+dz});
                if (!id || materials[*id].solid || materials[*id].liquid) return false;
            }
        }
        return true;
    }

    [[nodiscard]] static std::size_t nearest_waypoint(Vec pos) {
        auto best=std::numeric_limits<float>::infinity();
        std::size_t index=0;
        const auto patrol=wood_troll_patrol();
        for (std::size_t i=0;i<patrol.size();++i) {
            const auto distance=birch::lengthSquared(planar(pos-patrol[i]));
            if (distance<best) {
                index=i;
                best=distance;
            }
        }
        return index;
    }

    void turn(Vec face) {
        facing_.advance_towards(std::atan2(face.z,face.x),birch::kWorldFixedStep);
    }
    [[nodiscard]] bool move(World &play, Vec pos, Vec goal, float speed) {
        using namespace birch;
        const auto delta=planar(goal-pos);
        const auto distance=length(delta);
        if (distance<.055F) return false;
        const auto heading=delta/distance;
        const auto step=heading*std::min(distance,speed*kWorldFixedStep);
        if (lengthSquared(planar(pos+step-wood_troll_clearing())) > territory*territory ||
            !play.try_grounded_actor_step(*body_,step,bodyRadius,bodyHeight))
            return false;
        stride_+=length(step)*7.1F;
        blend_=std::min(1.F,blend_+.21F);
        turn(heading);
        return true;
    }

    void move_flank(World &play, Vec pos, Vec goal) {
        using namespace birch;
        const auto patrol=wood_troll_patrol();
        if (patrol.size()<2U) return;
        // Rank the nearby ring's direction toward the player rather than
        // only trying three almost-identical nudges into the same face.
        const auto near=nearest_waypoint(pos);
        const auto cw=(near+1U)%patrol.size(), ccw=(near+patrol.size()-1U)%patrol.size();
        const bool clockwise=lengthSquared(planar(patrol[cw]-goal))<lengthSquared(planar(patrol[ccw]-goal));
        const auto distance=lengthSquared(planar(patrol[near]-pos));
        if (distance>.25F && move(play,pos,patrol[near],2.42F)) return;
        if (move(play,pos,patrol[clockwise?cw:ccw],2.42F)) return;
        (void)move(play,pos,patrol[clockwise?ccw:cw],2.42F);
    }

    void retire(World &play) {
        if (body_) (void)play.despawn_game_actor(*body_);
        body_.reset();
    }

    birch_demo::AttackAvoided attackAvoided_;
    std::optional<Entity> body_;
    Tick nextSpawn_{}, phaseStarted_{}, until_{}, memoryUntil_{};
    Phase phase_{Phase::patrol};
    Vec previous_{}, locked_{1.F,0.F,0.F}, lastSeen_{};
    birch::AnimatedAngle facing_{};
    std::size_t patrolIndex_{};
    float stride_{}, previousStride_{}, blend_{}, previousBlend_{}, previousYaw_{};
    std::optional<Entity> committedTarget_;
    EncounterParticipants participants_;
    bool alerted_{}, contactResolved_{};
};
} // namespace dangerous_cavern
