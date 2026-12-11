#pragma once

#include "birch/entities.hpp"
#include <functional>
#include <numbers>

namespace birch {

struct BehaviorObservation {
    std::uint64_t tick;
    EntityHandle actor;
    Vec3 position;
    std::optional<Vec3> targetPosition;
};

struct FaceIntent { Vec3 direction; };

// Opt in with an explicit target and a profile per entity. Distance is 3D,
// measured in metres, and cooldown uses authoritative simulation ticks.
struct AggroProfile {
    float acquireRange{}, releaseRange{}, homeLeash{};
    std::uint32_t reacquireTicks{};
    static constexpr std::uint32_t maxReacquireTicks = 7200;

    [[nodiscard]] bool valid() const noexcept {
        return std::isfinite(acquireRange) && std::isfinite(releaseRange) &&
               std::isfinite(homeLeash) && acquireRange > 0.F && releaseRange >= acquireRange &&
               releaseRange <= 128.F && homeLeash > 0.F && homeLeash <= 256.F &&
               reacquireTicks <= maxReacquireTicks;
    }
};

// Runtime owns accepted intent state. Policies see values, not a mutable world.
// v1 only implements Face; movement and interaction need their own acceptance
// paths through the engine motor and gameplay events before they belong here.
class BehaviorRuntime {
  public:
    using Policy = std::function<std::optional<FaceIntent>(const BehaviorObservation &)>;
    using TargetFilter = std::function<bool(const BehaviorObservation &)>;
    static constexpr std::size_t capacity = 1024;
    static constexpr std::uint32_t maxInterval = 120;

    explicit BehaviorRuntime(const EntityRegistry &entities) noexcept : entities_(entities) {}

    bool attach(EntityHandle actor, std::optional<EntityHandle> observed, std::uint32_t interval,
                Policy policy, Vec3 initialFacing) {
        if (!entities_.alive(actor) || (observed && (!entities_.alive(*observed) || *observed == actor)) ||
            interval == 0 || interval > maxInterval || !policy)
            return false;
        const auto facing = planar(initialFacing);
        if (facing == Vec3{})
            return false;
        // Retire dead generations before considering the capacity check.
        std::erase_if(entries_, [&](const auto &entry) { return !entities_.alive(entry.first); });
        if (entries_.size() >= capacity)
            return false;
        return entries_.try_emplace(actor, Entry{observed, interval, std::move(policy), facing, {}}).second;
    }

    bool configure_aggro(EntityHandle actor, AggroProfile profile, TargetFilter filter = {}) {
        const auto found = entries_.find(actor);
        const auto *self = entities_.get(actor);
        if (!self || found == entries_.end() || !found->second.observed ||
            !entities_.alive(*found->second.observed) || !profile.valid() || found->second.aggro)
            return false;
        found->second.aggro.emplace(AggroState{profile, self->position, std::move(filter), {}, false});
        return true;
    }

    // A game can choose the candidate. The same observation and aggro rules
    // apply on the next scheduled step, including range, leash and line of sight.
    bool set_observed(EntityHandle actor, std::optional<EntityHandle> observed) {
        const auto found = entries_.find(actor);
        if (found == entries_.end() || !entities_.alive(actor) ||
            (observed && (*observed == actor || !entities_.alive(*observed))))
            return false;
        auto &entry = found->second;
        if (observed == entry.observed)
            return true;
        entry.observed = observed;
        if (entry.aggro) {
            entry.aggro->engaged = false;
            entry.aggro->lostAt.reset();
        }
        return true;
    }

    [[nodiscard]] std::optional<AggroProfile> aggro_profile(EntityHandle actor) const noexcept {
        const auto found = entries_.find(actor);
        if (found == entries_.end() || !entities_.alive(actor) || !found->second.aggro)
            return {};
        return found->second.aggro->profile;
    }

    [[nodiscard]] std::optional<EntityHandle> aggro_target(EntityHandle actor) const noexcept {
        const auto found = entries_.find(actor);
        if (found == entries_.end() || !entities_.alive(actor) || !found->second.aggro ||
            !found->second.aggro->engaged || !found->second.observed ||
            !entities_.alive(*found->second.observed))
            return {};
        return found->second.observed;
    }

    template<class Active>
    void advance(std::uint64_t tick, Active active) {
        for (auto it = entries_.begin(); it != entries_.end();) {
            const auto actor = it->first;
            const auto *self = entities_.get(actor);
            if (!self) {
                it = entries_.erase(it);
                continue;
            }
            auto &entry = it->second;
            ++it;
            // Spread decision work; no wall clock, unregistered entities, or catch-up jobs.
            if (!active(actor)) {
                if (entry.aggro && entry.aggro->engaged) {
                    entry.aggro->engaged = false;
                    entry.aggro->lostAt = tick;
                }
                continue;
            }
            if (tick % entry.interval != actor.index % entry.interval)
                continue;
            const auto *target = entry.observed && active(*entry.observed)
                ? entities_.get(*entry.observed) : nullptr;
            BehaviorObservation view{tick, actor, self->position,
                                     target ? std::optional{target->position} : std::nullopt};
            if (entry.aggro && !update_aggro(*entry.aggro, view))
                view.targetPosition.reset();
            if (const auto intent = entry.policy(view)) {
                const auto facing = planar(intent->direction);
                if (facing != Vec3{})
                    entry.facing = facing;
            }
        }
    }

    [[nodiscard]] std::optional<Vec3> facing(EntityHandle actor) const noexcept {
        const auto found = entries_.find(actor);
        if (found == entries_.end() || !entities_.alive(actor))
            return {};
        return found->second.facing;
    }

  private:
    static Vec3 planar(Vec3 v) noexcept {
        return finite(v) ? normalized({v.x, 0.F, v.z}) : Vec3{};
    }
    struct AggroState {
        AggroProfile profile;
        Vec3 home;
        TargetFilter filter;
        std::optional<std::uint64_t> lostAt;
        bool engaged;
    };

    static bool update_aggro(AggroState &state, const BehaviorObservation &view) {
        const float reach = state.engaged ? state.profile.releaseRange : state.profile.acquireRange;
        const float leash2 = state.profile.homeLeash * state.profile.homeLeash;
        const bool eligible = view.targetPosition &&
            lengthSquared(*view.targetPosition - view.position) <= reach * reach &&
            lengthSquared(view.position - state.home) <= leash2 &&
            lengthSquared(*view.targetPosition - state.home) <= leash2 &&
            (!state.filter || state.filter(view));
        if (state.engaged && !eligible) {
            state.engaged = false;
            state.lostAt = view.tick;
        } else if (!state.engaged && eligible &&
                   (!state.lostAt || view.tick - *state.lostAt >= state.profile.reacquireTicks)) {
            state.engaged = true;
        }
        return state.engaged;
    }

    struct Entry {
        std::optional<EntityHandle> observed;
        std::uint32_t interval;
        Policy policy;
        Vec3 facing;
        std::optional<AggroState> aggro;
    };
    const EntityRegistry &entities_;
    std::map<EntityHandle, Entry> entries_;
};

// Native state machine for a common authored pattern: rest, track near an
// observed entity, return to rest outside a slightly wider boundary.
struct GazeBehaviorDefinition {
    float enterRange = 6.25F, exitRange = 7.25F, idleYaw = 0.F;
    std::uint32_t interval = 6;
    float homeLeash = 8.F;
    std::uint32_t reacquireTicks = 60;

    [[nodiscard]] AggroProfile aggro_profile() const noexcept {
        return {enterRange, exitRange, homeLeash, reacquireTicks};
    }

    [[nodiscard]] bool valid() const noexcept {
        return aggro_profile().valid() && std::isfinite(idleYaw) &&
            std::abs(idleYaw) <= std::numbers::pi_v<float> && interval > 0 &&
            interval <= BehaviorRuntime::maxInterval;
    }

    [[nodiscard]] Vec3 idle_facing() const noexcept {
        return {std::cos(idleYaw), 0.F, std::sin(idleYaw)};
    }
};

class GazeBehavior {
  public:
    explicit GazeBehavior(GazeBehaviorDefinition definition) : definition_(definition) {
        if (!definition_.valid())
            throw std::invalid_argument("Invalid gaze behavior definition");
    }

    [[nodiscard]] FaceIntent operator()(const BehaviorObservation &view) noexcept {
        const auto delta = view.targetPosition ? *view.targetPosition - view.position : Vec3{};
        const auto horizontal = Vec3{delta.x, 0.F, delta.z};
        const float range = noticing_ ? definition_.exitRange : definition_.enterRange;
        noticing_ = horizontal != Vec3{} && lengthSquared(delta) <= range * range;
        return {noticing_ ? horizontal : definition_.idle_facing()};
    }

  private:
    GazeBehaviorDefinition definition_;
    bool noticing_{};
};
} // namespace birch
