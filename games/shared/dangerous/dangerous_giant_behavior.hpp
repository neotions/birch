#pragma once

#include "birch/world_play.hpp"

#include <array>
#include <cmath>
#include <numbers>
#include <vector>

namespace birch_demo::dangerous_dungeon {

// A local room guardian, not a navmesh agent. The engine accepts each small
// move; the game chooses when to pursue, plant its feet, or retreat.
class GiantBehavior {
  public:
    struct Intent {
        std::optional<birch::Vec3> facing;
        bool canWindup{};
    };

    [[nodiscard]] Intent step(birch::WorldPlay &play, birch::EntityHandle actor,
                              birch::Vec3 home, bool engaged, bool committed, bool human = false,
                              std::optional<birch::EntityHandle> observed = {}) {
        const float bodyRadius = human ? .29F : radius;
        const float bodyHeight = human ? 1.85F : height;
        const float stopDistance = human ? 1.60F : setDistance;
        using namespace birch;
        const auto *body = play.entities().get(actor);
        if (!body)
            return {};
        const auto current = body->position;
        previous_ = current;
        previousPhase_ = phase_;
        previousWeight_ = weight_;
        const auto settle = [&] { weight_ = std::max(0.F,weight_-.12F); };
        const auto move = [&](Vec3 delta) {
            if (!play.try_grounded_actor_step(actor,delta,bodyRadius,bodyHeight))
                return false;
            // Position and stride are advanced only after the live step
            // commits. A blocked foot never produces a treadmill walk.
            phase_ += std::sqrt(lengthSquared(delta))*6.6F;
            constexpr float tau = 2.F*std::numbers::pi_v<float>;
            if (phase_ >= tau) {
                phase_ -= tau;
                previousPhase_ -= tau;
            }
            weight_ = std::min(1.F,weight_+.15F);
            return true;
        };

        if (committed) {
            settle();
            return {};
        }

        const auto targetActor = observed.value_or(play.player_handle());
        const auto *targetBody = play.entities().get(targetActor);
        if (!engaged || !targetBody || play.entity_dead(targetActor)) {
            // Reverse the last accepted steps instead of snapping home or
            // cutting corners through geometry. Edits or a player in the
            // way can safely suspend the retreat.
            if (!breadcrumb_.empty()) {
                const auto back = breadcrumb_.back()-current;
                if (move(back)) {
                    breadcrumb_.pop_back();
                    return {back,false};
                }
            }
            settle();
            return {};
        }

        const auto target = targetBody->position - current;
        const Vec3 toward{target.x,0.F,target.z};
        const auto distance2 = lengthSquared(toward);
        if (std::abs(target.y) > 1.2F || distance2 <= stopDistance*stopDistance ||
            breadcrumb_.size() >= chaseStepBudget) {
            settle();
            return {toward,distance2 <= stopDistance*stopDistance && std::abs(target.y) <= 1.2F};
        }

        const auto forward = normalized(toward);
        const float bias = actor.index%2U ? 1.F : -1.F;
        // Short local steering only; a straight line blocked repeatedly is
        // not permission to walk around the entire dungeon.
        for (const float side : {0.F,bias,-bias}) {
            const auto direction = side == 0.F ? forward :
                (forward*.70710678F + Vec3{-forward.z,0.F,forward.x}*(side*.70710678F));
            const auto speed = human ? std::lerp(1.45F,2.65F,weight_) : std::lerp(1.25F,2.40F,weight_);
            const auto delta = direction*(speed*kWorldFixedStep);
            if (lengthSquared(current+delta-home) > roamRadius*roamRadius)
                continue;
            if (move(delta)) {
                breadcrumb_.push_back(current);
                return {direction,false};
            }
        }
        settle();
        return {toward,false};
    }

    [[nodiscard]] birch::Vec3 render_feet(birch::Vec3 current, float alpha) const noexcept {
        return previous_ ? birch::lerp(*previous_,current,std::clamp(alpha,0.F,1.F)) : current;
    }

    [[nodiscard]] float stride(float alpha) const noexcept {
        const auto t = std::clamp(alpha,0.F,1.F);
        return std::sin(std::lerp(previousPhase_,phase_,t))*std::lerp(previousWeight_,weight_,t);
    }

    static constexpr float radius = .79F, height = 2.90F, setDistance = 2.55F, roamRadius = 5.25F;

  private:
    // Limited to six seconds of accepted chase steps (two guards per world).
    static constexpr std::size_t chaseStepBudget = 720U;
    std::vector<birch::Vec3> breadcrumb_;
    std::optional<birch::Vec3> previous_;
    float previousPhase_{}, phase_{}, previousWeight_{}, weight_{};
};

} // namespace birch_demo::dangerous_dungeon
