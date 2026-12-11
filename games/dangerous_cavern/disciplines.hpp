#pragma once

#include "../shared/dangerous/dangerous_items.hpp"
#include "birch/choice_form.hpp"
#include "birch/save_slot.hpp"
#include "birch/ui_components.hpp"

#include <algorithm>
#include <array>
#include <map>
#include <memory>
#include <optional>

namespace dangerous_cavern {

enum class Discipline : std::uint32_t { ranged = 1, magic, melee };
struct DisciplineSpec {
    Discipline id;
    std::string_view key, name, summary, ability;
    std::uint32_t cooldown;
    birch::AbilityResourceId resource;
    std::string_view resourceName, detail;
    std::uint32_t cost;
    birch::Color resourceInk;
};
inline constexpr auto second = static_cast<std::uint32_t>(birch::kWorldTicksPerSecond);
inline constexpr std::array disciplineSpecs{
    DisciplineSpec{Discipline::ranged,"ranged","Ranged","Bow  /  Flaming Arrow burns on impact.","Flaming Arrow",9U*second,
        {1},"Focus","30 Focus. Your next arrow within 7 seconds burns an enemy it damages.",30,{.35F,.72F,.44F,1.F}},
    DisciplineSpec{Discipline::magic,"magic","Magic","Wand  /  Flux Ward blocks an incoming hit.","Flux Ward",12U*second,
        {2},"Mana","35 Mana. Absorb the next hit within 4 seconds.",35,{.32F,.58F,.90F,1.F}},
    DisciplineSpec{Discipline::melee,"melee","Melee","Sword  /  Your next hit is a critical hit.","Keen Strike",8U*second,
        {3},"Stamina","30 Stamina. Your next damaging sword hit within 7 seconds is a critical hit.",30,{.90F,.73F,.30F,1.F}}
};
inline constexpr const DisciplineSpec &discipline_spec(Discipline d) {
    return disciplineSpecs.at(static_cast<std::size_t>(d)-1U);
}
[[nodiscard]] inline constexpr birch::AttributeRange discipline_health(
    birch::AttributeRange baseline, Discipline discipline) noexcept {
    // Apply each 10% step to the previous class's health, not to the Mage baseline.
    const auto percent = discipline == Discipline::melee ? 121.F :
                         discipline == Discipline::ranged ? 110.F : 100.F;
    baseline.maximum = baseline.minimum + (baseline.maximum - baseline.minimum) * percent / 100.F;
    baseline.initial = baseline.minimum + (baseline.initial - baseline.minimum) * percent / 100.F;
    return baseline;
}

inline constexpr std::array disciplineChoices{
    birch::ui::ChoiceOption{birch::ui::ChoiceId{1},"Ranger",disciplineSpecs[0].summary},
    birch::ui::ChoiceOption{birch::ui::ChoiceId{2},"Mage",disciplineSpecs[1].summary},
    birch::ui::ChoiceOption{birch::ui::ChoiceId{3},"Warrior",disciplineSpecs[2].summary}
};

[[nodiscard]] inline std::optional<Discipline> discipline_from_key(std::string_view key) noexcept {
    for (const auto &spec : disciplineSpecs)
        if (spec.key == key)
            return spec.id;
    return {};
}

// Keep the class choice separate from XP-only snapshots. A canceled or
// invalid form never writes a selection or alters an existing character save.
struct DisciplineSlot {
    birch::SaveSlot slot;
    birch::SaveSlotRead read;
    explicit DisciplineSlot(std::filesystem::path path) : slot(std::move(path)), read(slot.read(1)) {}
    [[nodiscard]] std::optional<Discipline> choice() const noexcept {
        return read.snapshot ? discipline_from_key(read.snapshot->payload) : std::nullopt;
    }
    [[nodiscard]] bool select(Discipline d) const {
        return read.status == birch::SaveSlotStatus::missing &&
            slot.replace(read, {1,std::string(discipline_spec(d).key)}) == birch::SaveSlotStatus::ok;
    }
    [[nodiscard]] bool confirm(Discipline d) const {
        if (const auto saved = choice())
            return *saved == d || slot.replace(read, {1,std::string(discipline_spec(d).key)}) == birch::SaveSlotStatus::ok;
        return select(d);
    }
};

inline constexpr std::uint32_t resourceCap = 100;
inline constexpr std::uint32_t avoidanceGain = 8, damageLoss = 12, wandManaPerBolt = 4;
inline constexpr std::uint32_t manaPerSecond = 5U;
static_assert(second % manaPerSecond == 0);
inline constexpr auto manaRegenInterval = second / manaPerSecond;
[[nodiscard]] inline constexpr birch::HitProcs bow_focus_procs(std::uint32_t focus) noexcept {
    constexpr auto normal = birch_demo::dangerous_item_detail::attackProcs.critical.basisPoints;
    const auto scaled = static_cast<std::uint32_t>(normal) * 2U * std::min(focus, resourceCap) / resourceCap;
    return {.critical = {static_cast<std::uint16_t>(std::min<std::uint32_t>(scaled, birch::HitProcChance::certain))}};
}
inline constexpr std::uint32_t wardDuration = 4U*second, primeDuration = 7U*second;

struct WardPulse { float phase, gain; };

// Everything a display needs about one actor's class ability, as plain data.
// Solo reads it from the live world; the co-op host sends it to the client.
// Both then derive every number they show through the functions below, so the
// two modes cannot disagree about what the badge, timers or ward look like.
// Times are fixed ticks at the moment the view was taken.
struct AbilityView {
    Discipline discipline{Discipline::magic};
    std::array<std::uint32_t, 3> active{}; // Remaining ticks, indexed by Discipline - 1.
    std::uint32_t cooldownRemaining{};
    std::optional<std::uint32_t> wardAge; // Ticks since the Flux Ward pulse began.
    bool wardOnBlock{};

    friend bool operator==(const AbilityView &, const AbilityView &) = default;
};

// 'elapsed' is ticks since the view was taken: zero for live solo state, the
// time since the newest snapshot for a client that renders between updates.
[[nodiscard]] inline std::uint64_t ability_remaining(std::uint64_t ticks, double elapsed) noexcept {
    return static_cast<std::uint64_t>(std::max(0.0, static_cast<double>(ticks) - elapsed));
}
[[nodiscard]] inline bool ability_armed(const AbilityView &view, double elapsed = 0.0) noexcept {
    return ability_remaining(view.active[static_cast<std::size_t>(view.discipline) - 1U], elapsed) > 0;
}
[[nodiscard]] inline std::optional<float> ability_cooldown_fraction(const AbilityView &view,
                                                                    double elapsed = 0.0) noexcept {
    const auto remaining = ability_remaining(view.cooldownRemaining, elapsed);
    if (!remaining)
        return {};
    return static_cast<float>(remaining) /
           static_cast<float>(discipline_spec(view.discipline).cooldown);
}
[[nodiscard]] inline std::array<birch::ui::TimedStatusView, 3> ability_timers(const AbilityView &view,
                                                                              double elapsed = 0.0) noexcept {
    std::array<birch::ui::TimedStatusView, 3> result{};
    const auto status = [&](const DisciplineSpec &ability) -> birch::ui::TimedStatusView {
        return {ability.ability,
                ability_remaining(view.active[static_cast<std::size_t>(ability.id) - 1U], elapsed),
                ability.id == Discipline::magic ? wardDuration : primeDuration, ability.resourceInk};
    };
    result[0] = status(discipline_spec(view.discipline));
    std::size_t i = 1;
    for (const auto &ability : disciplineSpecs)
        if (ability.id != view.discipline)
            result[i++] = status(ability);
    return result;
}
// extraTicks is the part of a tick (solo) or the ticks since the view (client).
[[nodiscard]] inline WardPulse ability_ward_pulse(const AbilityView &view, float extraTicks) noexcept {
    if (!view.wardAge)
        return {};
    const float elapsed = static_cast<float>(*view.wardAge) + std::max(0.F, extraTicks);
    const float duration = view.wardOnBlock ? 40.F : 72.F;
    const float phase = std::clamp(elapsed / duration, 0.F, 1.F);
    const birch::AnimationTrack<float> fade{0.F, 1.F, birch::AnimationCurve::smooth};
    return {phase, fade.sample(phase / .21F) * fade.sample((1.F - phase) / .79F) *
                       (view.wardOnBlock ? .78F : 1.F)};
}

class DisciplineActions {
    struct State {
        birch::GrowthTick rangedUntil{}, meleeUntil{}, wardUntil{};
        std::optional<birch::GrowthTick> wardPulse;
        bool wardPulseOnBlock{};
    };

  public:
    // Each mounted campaign world owns one dispatcher. Recreated actor shells
    // change the actor record, not the number of handlers registered on that world.
    class ActorRules {
        struct Actor {
            Discipline discipline;
            std::weak_ptr<State> state;
        };
        using Actors = std::map<birch::EntityHandle, Actor>;

      public:
        explicit ActorRules(birch::WorldPlay &play) : play_(play), actors_(std::make_shared<Actors>()) {
            using namespace birch;
            const std::weak_ptr<Actors> weak = actors_;
            play.on_hit_confirmed([weak, &play](const EntityRegistry &, const EntityHitConfirmed &event,
                                                GameplayRules::Commands &out) {
                if (event.actor == event.target || event.attribute != Attribute::health || event.appliedDelta >= 0.F)
                    return;
                const auto actors = weak.lock();
                if (!actors)
                    return;
                const auto actor = actors->find(event.target);
                if (actor == actors->end() || actor->second.discipline == Discipline::magic ||
                    actor->second.state.expired())
                    return;
                const auto resource = discipline_spec(actor->second.discipline).resource;
                out.emplace_back([&play, target = event.target, resource](EntityRegistry &) {
                    const auto pool = play.ability_resource(target, resource);
                    if (pool && pool->current)
                        (void)play.spend_ability_resource(target, resource, std::min(pool->current, damageLoss));
                });
            });
            play.on_hit_absorbed([weak, &play](const EntityRegistry &, const HitAbsorbed &event,
                                               GameplayRules::Commands &out) {
                const auto actors = weak.lock();
                if (!actors)
                    return;
                const auto actor = actors->find(event.target);
                if (actor == actors->end())
                    return;
                if (const auto state = actor->second.state.lock()) {
                    const bool avoided = actor->second.discipline == Discipline::melee && event.actor != event.target;
                    out.emplace_back([state, &play, target = event.target, tick = play.time(), avoided](EntityRegistry &) {
                        if (avoided)
                            (void)play.restore_ability_resource(target, discipline_spec(Discipline::melee).resource,
                                                                avoidanceGain);
                        if (!state->wardUntil || tick > state->wardUntil)
                            return;
                        state->wardUntil = 0;
                        state->wardPulse = tick;
                        state->wardPulseOnBlock = true;
                    });
                }
            });
            play.on_ability_committed([weak](const EntityRegistry &, const AbilityCommitted &event,
                                             GameplayRules::Commands &out) {
                const auto actors = weak.lock();
                if (!actors)
                    return;
                const auto actor = actors->find(event.actor);
                if (actor == actors->end() || event.id.value != static_cast<std::uint32_t>(actor->second.discipline))
                    return;
                if (const auto state = actor->second.state.lock())
                    out.emplace_back([state, event, discipline = actor->second.discipline](EntityRegistry &entities) {
                        apply(*state, discipline, event.actor, event.tick, entities);
                    });
            });
        }
        ActorRules(const ActorRules &) = delete;
        ActorRules &operator=(const ActorRules &) = delete;

      private:
        friend class DisciplineActions;

        void bind(birch::EntityHandle actor, Discipline discipline, const std::shared_ptr<State> &state) {
            std::erase_if(*actors_, [this](const auto &entry) {
                return entry.second.state.expired() || !play_.entity_alive(entry.first);
            });
            actors_->insert_or_assign(actor, Actor{discipline, state});
        }

        birch::WorldPlay &play_;
        std::shared_ptr<Actors> actors_;
    };

    DisciplineActions(birch::WorldPlay &play, Discipline discipline)
        : DisciplineActions(play, play.player_handle(), discipline, nullptr) {}
    DisciplineActions(birch::WorldPlay &play, birch::EntityHandle actor, Discipline discipline)
        : DisciplineActions(play, actor, discipline, nullptr) {}
    DisciplineActions(birch::WorldPlay &play, birch::EntityHandle actor, Discipline discipline, ActorRules &rules)
        : DisciplineActions(play, actor, discipline, &rules) {}

    void enable_dev_items(std::array<std::string_view, 3> ids) {
        const auto actor = actor_;
        const std::weak_ptr<State> weak = state_;
        play_.on_item_used([weak, actor, ids, &play = play_](const birch::EntityRegistry &,
                const birch::ItemUsed &event, birch::GameplayRules::Commands &out) {
            if (event.actor != actor || event.action != birch::WorldItemAction::primary)
                return;
            const auto it = std::ranges::find(ids, event.definition);
            if (it == ids.end())
                return;
            if (const auto state = weak.lock())
                out.emplace_back([state, actor, index = static_cast<std::size_t>(it - ids.begin()),
                        tick = play.time()](birch::EntityRegistry &entities) {
                    apply(*state, disciplineSpecs[index].id, actor, tick, entities);
                });
        });
    }

    [[nodiscard]] birch::AbilityId id() const noexcept {
        return {static_cast<std::uint32_t>(spec_.id)};
    }
    [[nodiscard]] birch::AbilityRequest request() const noexcept {
        return {actor_, id()};
    }
    [[nodiscard]] std::string_view ability_name() const noexcept { return spec_.ability; }
    [[nodiscard]] bool is_magic() const noexcept { return spec_.id == Discipline::magic; }
    [[nodiscard]] Discipline discipline() const noexcept { return spec_.id; }
    [[nodiscard]] std::string_view ability_detail() const noexcept { return spec_.detail; }
    [[nodiscard]] const DisciplineSpec &spec() const noexcept { return spec_; }
    [[nodiscard]] std::optional<birch::AbilityResource> resource() const noexcept {
        return play_.ability_resource(actor_, spec_.resource);
    }
    // Real committed misses are reported once by the authored attack, not by
    // proximity, animation, or the continuous Shade contact field.
    void on_attack_avoided() {
        if (!is_magic())
            (void)play_.restore_ability_resource(actor_, spec_.resource, avoidanceGain);
    }
    [[nodiscard]] birch_demo::DangerousItems::WandCastPolicy wand_cast_policy() const {
        return is_magic() ? wand_cast_policy(false) : birch_demo::DangerousItems::WandCastPolicy{};
    }

    [[nodiscard]] static birch_demo::DangerousItems::WandCastPolicy wand_cast_policy_for_actors() {
        return wand_cast_policy(true);
    }

  private:
    [[nodiscard]] static birch_demo::DangerousItems::WandCastPolicy wand_cast_policy(bool allowUnmetered) {
        const auto resourceId = discipline_spec(Discipline::magic).resource;
        return {
            .deferReleaseSound = true,
            .canLaunch = [resourceId, allowUnmetered](const birch::WorldPlay &play, birch::EntityHandle actor) {
                const auto pool = play.ability_resource(actor, resourceId);
                return pool ? pool->current >= wandManaPerBolt : allowUnmetered;
            },
            .onLaunched = [resourceId](birch::WorldPlay &play, birch::EntityHandle actor, birch::Vec3 origin,
                                       const std::optional<birch_demo::DangerousWeaponVariant> &variant) {
                (void)play.spend_ability_resource(actor, resourceId, wandManaPerBolt);
                if (auto *sound = play.sound_facts())
                    sound->item_action(
                        play.time(), origin,
                        variant ? variant->primarySound.value_or(birch::SoundCue::gameAction1)
                                : birch::SoundCue::gameAction1);
            },
        };
    }
  public:
    [[nodiscard]] bool allows_primary(birch_demo::DangerousItem item) const noexcept {
        if (!is_magic() || item != birch_demo::DangerousItem::wand)
            return true;
        return resource().value_or(birch::AbilityResource{}).current >= wandManaPerBolt;
    }
    // Focus and Stamina are combat meters; only Mana recovers over time.
    void recover_points() {
        if (!is_magic()) return;
        const auto now = play_.time();
        if (now > lastRecovery_ && now % manaRegenInterval == 0) {
            play_.restore_ability_resource(actor_, spec_.resource, 1U);
            lastRecovery_ = now;
        }
    }
    [[nodiscard]] std::optional<float> cooldown_fraction() const noexcept {
        return ability_cooldown_fraction(view());
    }
    [[nodiscard]] birch::GrowthTick active_remaining() const noexcept {
        if (play_.entity_dead(actor_))
            return 0;
        return active_remaining(spec_.id);
    }
    [[nodiscard]] bool armed() const noexcept { return active_remaining() > 0; }
    [[nodiscard]] std::array<birch::ui::TimedStatusView,3> timers() const noexcept {
        return ability_timers(view());
    }
    using WardPulse = dangerous_cavern::WardPulse;
    [[nodiscard]] WardPulse ward_pulse(float alpha) const noexcept {
        return ability_ward_pulse(view(), std::clamp(alpha, 0.F, 1.F));
    }
    // The live state a display (or the co-op host) reads.
    [[nodiscard]] AbilityView view() const noexcept {
        AbilityView result;
        result.discipline = spec_.id;
        for (const auto &ability : disciplineSpecs)
            result.active[static_cast<std::size_t>(ability.id) - 1U] =
                static_cast<std::uint32_t>(std::min<birch::GrowthTick>(active_remaining(ability.id), 0xFFFFFFFFU));
        if (const auto status = play_.ability_status(actor_, id()))
            result.cooldownRemaining = static_cast<std::uint32_t>(std::min<std::uint64_t>(status->remainingTicks, 0xFFFFFFFFU));
        if (!play_.entity_dead(actor_) && state_->wardPulse && play_.time() >= *state_->wardPulse) {
            result.wardAge = static_cast<std::uint32_t>(play_.time() - *state_->wardPulse);
            result.wardOnBlock = state_->wardPulseOnBlock;
        }
        return result;
    }
    [[nodiscard]] float sword_damage_scale() const noexcept {
        return active_remaining(Discipline::melee) ? birch::HitProcs::criticalMultiplier : 1.F;
    }
    void reset_on_death() noexcept {
        if (play_.entity_dead(actor_))
            *state_ = {};
    }
    [[nodiscard]] birch_demo::DangerousItems::AttackModifier next_attack(birch_demo::DangerousItem kind) {
        using namespace birch;
        using birch_demo::DangerousItem;
        if (kind == DangerousItem::sword && active_remaining(Discipline::melee)) {
            return {.swordProcs=HitProcs{.critical={HitProcChance::certain}},
                    .afterSwordDamage=[state=state_] { state->meleeUntil = 0; }};
        }
        if (kind == DangerousItem::bow) {
            birch_demo::DangerousItems::AttackModifier shot;
            if (spec_.id == Discipline::ranged)
                shot.bowProcs = bow_focus_procs(resource().value_or(AbilityResource{}).current);
            if (active_remaining(Discipline::ranged)) {
                state_->rangedUntil = 0;
                shot.onHit = EffectDefinition{"cavern:flaming-arrow","Burning",Attribute::health,
                    1.F,3U*second,-3.F,second};
                shot.projectileLight = PointLight{{},3.6F,{2.1F,.47F,.12F}};
                shot.projectileColor = Color{1.F,.45F,.12F,1.F};
            }
            return shot;
        }
        return {};
    }
    // The engine has already moved resource values, ability cooldowns and hit absorption.
    // Rebase the remaining Cavern weapon primes to the destination's fixed clock.
    void transfer_armed_to(DisciplineActions &target) const noexcept {
        const auto remaining = [this](birch::GrowthTick until) {
            return until > play_.time() ? until - play_.time() : 0U;
        };
        const auto targetTime = target.play_.time();
        target.state_->rangedUntil = targetTime + remaining(state_->rangedUntil);
        target.state_->meleeUntil = targetTime + remaining(state_->meleeUntil);
        target.state_->wardUntil = targetTime + remaining(state_->wardUntil);
    }

  private:
    DisciplineActions(birch::WorldPlay &play, birch::EntityHandle actor, Discipline discipline, ActorRules *rules)
        : play_(play), actor_(actor), spec_(discipline_spec(discipline)), state_(std::make_shared<State>()) {
        if (rules && &rules->play_ != &play)
            throw std::invalid_argument("Cavern ability dispatcher belongs to a different world");
        birch::AbilityDefinition definition{id(), spec_.cooldown, birch::AbilityCost{spec_.resource, spec_.cost}};
        if (is_magic())
            definition.eligible = [](const birch::EntityRegistry &entities, birch::EntityHandle player) {
                return !entities.hit_absorb_remaining(player);
            };
        const auto start = discipline == Discipline::ranged ? resourceCap / 2U : resourceCap;
        if ((!play_.has_ability_definition(id()) && !play_.register_ability(definition)) ||
            !play_.attach_ability_resource(actor_, spec_.resource, {start, resourceCap}) ||
            !play_.grant_ability(actor_, id()))
            throw std::logic_error("Could not grant Cavern starting ability and resource");
        if (!rules) {
            ownedRules_ = std::make_unique<ActorRules>(play_);
            rules = ownedRules_.get();
        }
        rules->bind(actor_, discipline, state_);
    }

    static void apply(State &state, Discipline discipline, birch::EntityHandle actor,
                      birch::GrowthTick tick, birch::EntityRegistry &entities) {
        if (discipline == Discipline::magic) {
            if (entities.grant_hit_absorb(actor, wardDuration)) {
                state.wardUntil = tick + wardDuration;
                state.wardPulse = tick;
                state.wardPulseOnBlock = false;
            }
        } else if (discipline == Discipline::ranged) {
            state.rangedUntil = tick + primeDuration;
        } else {
            state.meleeUntil = tick + primeDuration;
        }
    }

    [[nodiscard]] birch::GrowthTick active_remaining(Discipline discipline) const noexcept {
        if (play_.entity_dead(actor_))
            return 0;
        const auto tick = play_.time();
        if (discipline == Discipline::magic)
            return tick < state_->wardUntil ? play_.entities().hit_absorb_remaining(actor_) : 0;
        const auto until = discipline == Discipline::melee ? state_->meleeUntil : state_->rangedUntil;
        return tick < until ? until - tick : 0;
    }

    birch::WorldPlay &play_;
    birch::EntityHandle actor_;
    const DisciplineSpec &spec_;
    std::unique_ptr<ActorRules> ownedRules_;
    std::shared_ptr<State> state_;
    birch::GrowthTick lastRecovery_{};
};

} // namespace dangerous_cavern
