#pragma once

#include "combat_target.hpp"
#include "encounter_audio.hpp"
#include "incoming_hit.hpp"
#include "launch.hpp"
#include "knockwater_combat.hpp"
#include "training_ground.hpp"
#include "wood_troll.hpp"
#include "../shared/dangerous/dangerous_encounters.hpp"

#include <optional>
#include <span>
#include <vector>

namespace dangerous_cavern {

inline std::span<const birch::HitBox> overworld_hit_boxes(
    const birch::WorldPlay &play, const birch_demo::DangerousEncounters &encounters,
    const std::optional<TrainingGround> &training, const std::optional<WoodTroll> &troll,
    std::vector<birch::HitBox> &boxes) {
    boxes.clear();
    for (const auto &box : encounters.hit_boxes(play))
        boxes.push_back(combat_target(box));
    if (training) {
        if (const auto box = training->hit_box(play)) boxes.push_back(*box);
    }
    if (troll) {
        if (const auto box = troll->hit_box(play)) boxes.push_back(*box);
    }
    return boxes;
}

struct CombatHitTargets {
    birch_demo::DangerousEncounters *overworld{};
    TrainingGround *training{};
    WoodTroll *troll{};
    knockwater::Combat *expedition{};
};

// Cavern-owned confirmed-hit policy: routes player-hurt feedback, shared combat XP
// eligibility across overworld and dungeon zones, and deferred enemy alert commands.
// Lifetime contract: this object and any non-null targets bound to it must outlive
// confirmed-hit dispatch on the attached WorldPlay, or call clear_targets() before
// replacing/destroying target instances.
class CombatHitPolicy {
  public:
    using ActorFilter = std::function<bool(birch::EntityHandle)>;
    void bind_targets(CombatHitTargets targets) noexcept { targets_ = targets; }
    void clear_targets() noexcept { targets_ = {}; }

    [[nodiscard]] bool is_eligible_target(birch::EntityHandle target) const noexcept {
        if (targets_.training && targets_.training->owns(target))
            return true;
        if (targets_.troll && targets_.troll->owns(target))
            return true;
        if (targets_.expedition)
            return !targets_.expedition->name(target).empty();
        if (targets_.overworld)
            return !targets_.overworld->name(target).empty();
        return false;
    }

    [[nodiscard]] bool equipment_target(birch::EntityHandle caster, birch::EntityHandle target,
                                        bool stun) const {
        return targets_.expedition ? targets_.expedition->equipment_target(caster, target, stun)
                                   : is_eligible_target(target);
    }

    // Evaluates one confirmed-hit fact and queues deferred Cavern XP + enemy alert commands.
    // Knockwater tracks participation and hears hits even with XP disabled.
    void on_hit_confirmed(const birch::WorldPlay &play, const birch::EntityRegistry &,
                          const birch::EntityHitConfirmed &hit,
                          birch::GameplayRules::Commands &out) const {
        on_actor_hit_confirmed(play.player_handle(), hit, out);
    }

    void on_actor_hit_confirmed(birch::EntityHandle actor, const birch::EntityHitConfirmed &hit,
                                birch::GameplayRules::Commands &out, bool award = true) const {
        if (!actor_attack_damage(actor, hit))
            return;
        if (targets_.expedition)
            return targets_.expedition->confirmed(hit, out, award);
        if (!award)
            return;
        const bool training = targets_.training && targets_.training->owns(hit.target);
        const bool troll = targets_.troll && targets_.troll->owns(hit.target);
        const bool eligible = training || troll ||
                              (targets_.overworld && !targets_.overworld->name(hit.target).empty());
        queue_combat_experience(actor, eligible, hit, out);
        if (training) {
            auto *ground = targets_.training;
            out.emplace_back([ground, target = hit.target](birch::EntityRegistry &) {
                if (ground)
                    ground->alert(target);
            });
        }
        if (troll) {
            auto *enemy = targets_.troll;
            out.emplace_back([enemy, target = hit.target](birch::EntityRegistry &) {
                if (enemy)
                    enemy->alert(target);
            });
        }
    }

    void record_player_hurt(birch::WorldPlay &play, const birch::EntityRegistry &entities,
                            const birch::EntityHitConfirmed &hit) {
        const auto now = play.time();
        if (incomingHit_.record(entities, hit, play.player_handle(), now) &&
            (!lastHurtSound_ || now - *lastHurtSound_ >= 12U)) {
            lastHurtSound_ = now;
            play_encounter_sound(play, play.eye(), EncounterSound::hurt);
        }
    }

    // Registers once per WorldPlay instance so re-attaching cannot double-credit a single hit.
    void attach(birch::WorldPlay &play, bool awardExperience, ActorFilter active = {}) {
        if (attachedTo_ == &play)
            return;
        attachedTo_ = &play;
        play.on_hit_confirmed([this, &play, awardExperience, active = std::move(active)](const birch::EntityRegistry &entities,
                                                             const birch::EntityHitConfirmed &hit,
                                                             birch::GameplayRules::Commands &out) {
            record_player_hurt(play, entities, hit);
            if (!(active ? active(hit.actor) : hit.actor == play.player_handle()))
                return;
            on_actor_hit_confirmed(hit.actor, hit, out, awardExperience);
        });
    }

    [[nodiscard]] const IncomingHit &incoming_hit() const noexcept { return incomingHit_; }
    [[nodiscard]] IncomingHit &incoming_hit() noexcept { return incomingHit_; }

  private:
    CombatHitTargets targets_{};
    IncomingHit incomingHit_{};
    std::optional<birch::GrowthTick> lastHurtSound_{};
    const birch::WorldPlay *attachedTo_{};
};

} // namespace dangerous_cavern
