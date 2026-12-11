#pragma once

#include "../shared/dangerous/dangerous_items.hpp"
#include "birch/choice_form.hpp"
#include "birch/save_slot.hpp"
#include "birch/ui_components.hpp"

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

class DisciplineActions {
  public:
    DisciplineActions(birch::WorldPlay &play, Discipline discipline)
        : play_(play), spec_(discipline_spec(discipline)), state_(std::make_shared<State>()) {
        const auto actor = play_.player_handle();
        birch::AbilityDefinition definition{id(), spec_.cooldown, birch::AbilityCost{spec_.resource, spec_.cost}};
        if (is_magic())
            definition.eligible = [](const birch::EntityRegistry &entities, birch::EntityHandle player) {
                return !entities.hit_absorb_remaining(player);
            };
        const auto start = discipline == Discipline::ranged ? resourceCap / 2U : resourceCap;
        if (!play_.attach_ability_resource(actor, spec_.resource, {start, resourceCap}) ||
            !play_.register_ability(definition) || !play_.grant_ability(actor, id()))
            throw std::logic_error("Could not grant Cavern starting ability and resource");
        const std::weak_ptr<State> weak = state_;
        if (!is_magic())
            play_.on_hit_confirmed([actor, resource = spec_.resource, &play](const birch::EntityRegistry &,
                    const birch::EntityHitConfirmed &event, birch::GameplayRules::Commands &out) {
                if (event.target != actor || event.actor == actor ||
                    event.attribute != birch::Attribute::health || event.appliedDelta >= 0.F)
                    return;
                out.emplace_back([actor, resource, &play](birch::EntityRegistry &) {
                    const auto pool = play.ability_resource(actor, resource);
                    if (pool && pool->current)
                        (void)play.spend_ability_resource(actor, resource, std::min(pool->current, damageLoss));
                });
            });
        if (discipline == Discipline::melee)
            play_.on_hit_absorbed([actor, resource = spec_.resource, &play](const birch::EntityRegistry &,
                    const birch::HitAbsorbed &event, birch::GameplayRules::Commands &out) {
                if (event.target == actor && event.actor != actor)
                    out.emplace_back([actor, resource, &play](birch::EntityRegistry &) {
                        (void)play.restore_ability_resource(actor, resource, avoidanceGain);
                    });
            });
        play_.on_hit_absorbed([weak, actor, &play](const birch::EntityRegistry &,
                    const birch::HitAbsorbed &event, birch::GameplayRules::Commands &out) {
            if (event.target == actor)
                if (const auto state = weak.lock())
                    out.emplace_back([state, tick = play.time()](birch::EntityRegistry &) {
                        if (tick > state->wardUntil || !state->wardUntil)
                            return;
                        state->wardUntil = 0;
                        state->wardPulse = tick;
                        state->wardPulseOnBlock = true;
                    });
        });
        play_.on_ability_committed([weak, actor, discipline, ability = id()](const birch::EntityRegistry &,
                const birch::AbilityCommitted &event, birch::GameplayRules::Commands &out) {
            if (event.actor != actor || event.id != ability)
                return;
            if (const auto state = weak.lock())
                out.emplace_back([state, event, discipline](birch::EntityRegistry &entities) {
                    apply(*state, discipline, event.actor, event.tick, entities);
                });
        });
    }

    void enable_dev_items(std::array<std::string_view, 3> ids) {
        const auto actor = play_.player_handle();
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
        return {play_.player_handle(), id()};
    }
    [[nodiscard]] std::string_view ability_name() const noexcept { return spec_.ability; }
    [[nodiscard]] bool is_magic() const noexcept { return spec_.id == Discipline::magic; }
    [[nodiscard]] Discipline discipline() const noexcept { return spec_.id; }
    [[nodiscard]] std::string_view ability_detail() const noexcept { return spec_.detail; }
    [[nodiscard]] const DisciplineSpec &spec() const noexcept { return spec_; }
    [[nodiscard]] std::optional<birch::AbilityResource> resource() const noexcept {
        return play_.ability_resource(play_.player_handle(), spec_.resource);
    }
    // Real committed misses are reported once by the authored attack, not by
    // proximity, animation, or the continuous Shade contact field.
    void on_attack_avoided() {
        if (!is_magic())
            (void)play_.restore_ability_resource(play_.player_handle(), spec_.resource, avoidanceGain);
    }
    [[nodiscard]] birch_demo::DangerousItems::WandCastPolicy wand_cast_policy() const {
        if (!is_magic())
            return {};
        const auto resourceId = spec_.resource;
        return birch_demo::DangerousItems::WandCastPolicy{
            .deferReleaseSound = true,
            .canLaunch = [resourceId](const birch::WorldPlay &play, birch::EntityHandle actor) {
                const auto pool = play.ability_resource(actor, resourceId);
                return pool && pool->current >= wandManaPerBolt;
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
            play_.restore_ability_resource(play_.player_handle(), spec_.resource, 1U);
            lastRecovery_ = now;
        }
    }
    [[nodiscard]] std::optional<float> cooldown_fraction() const noexcept {
        const auto current = play_.ability_status(play_.player_handle(), id());
        if (!current || !current->remainingTicks)
            return {};
        return static_cast<float>(current->remainingTicks) / static_cast<float>(spec_.cooldown);
    }
    [[nodiscard]] birch::GrowthTick active_remaining() const noexcept {
        if (play_.player_dead())
            return 0;
        return active_remaining(spec_.id);
    }
    [[nodiscard]] bool armed() const noexcept { return active_remaining() > 0; }
    [[nodiscard]] std::array<birch::ui::TimedStatusView,3> timers() const noexcept {
        std::array<birch::ui::TimedStatusView,3> result{};
        const auto view = [this](const DisciplineSpec &ability) -> birch::ui::TimedStatusView {
            return {ability.ability, active_remaining(ability.id),
                ability.id == Discipline::magic ? wardDuration : primeDuration, ability.resourceInk};
        };
        result[0] = view(spec_);
        std::size_t i = 1;
        for (const auto &ability : disciplineSpecs)
            if (ability.id != spec_.id)
                result[i++] = view(ability);
        return result;
    }
    struct WardPulse { float phase, gain; };
    [[nodiscard]] WardPulse ward_pulse(float alpha) const noexcept {
        if (play_.player_dead() || !state_->wardPulse || play_.time() < *state_->wardPulse)
            return {};
        const auto elapsed = static_cast<float>(play_.time() - *state_->wardPulse) + std::clamp(alpha,0.F,1.F);
        const float duration = state_->wardPulseOnBlock ? 40.F : 72.F;
        const float phase = std::clamp(elapsed/duration,0.F,1.F);
        const birch::AnimationTrack<float> fade{0.F,1.F,birch::AnimationCurve::smooth};
        return {phase, fade.sample(phase/.21F) * fade.sample((1.F-phase)/.79F) *
            (state_->wardPulseOnBlock ? .78F : 1.F)};
    }
    [[nodiscard]] float sword_damage_scale() const noexcept {
        return active_remaining(Discipline::melee) ? birch::HitProcs::criticalMultiplier : 1.F;
    }
    void reset_on_death() noexcept {
        if (play_.player_dead())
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
  private:
    struct State {
        birch::GrowthTick rangedUntil{}, meleeUntil{}, wardUntil{};
        std::optional<birch::GrowthTick> wardPulse;
        bool wardPulseOnBlock{};
    };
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
        if (play_.player_dead())
            return 0;
        const auto tick = play_.time();
        if (discipline == Discipline::magic)
            return tick < state_->wardUntil ? play_.entities().hit_absorb_remaining(play_.player_handle()) : 0;
        const auto until = discipline == Discipline::melee ? state_->meleeUntil : state_->rangedUntil;
        return tick < until ? until - tick : 0;
    }

    birch::WorldPlay &play_;
    const DisciplineSpec &spec_;
    std::shared_ptr<State> state_;
    birch::GrowthTick lastRecovery_{};
};

} // namespace dangerous_cavern
