#pragma once

#include "birch/math.hpp"
#include "birch/objectives.hpp"
#include "birch/player_content.hpp"
#include <algorithm>
#include <array>
#include <map>
#include <cstdint>
#include <iterator>
#include <limits>
#include <optional>
#include <set>
#include <stdexcept>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

namespace birch {

struct EntityHandle {
    std::uint32_t index{std::numeric_limits<std::uint32_t>::max()};
    std::uint32_t generation{};
    friend constexpr bool operator==(EntityHandle, EntityHandle) = default;
    friend constexpr auto operator<=>(EntityHandle, EntityHandle) = default;
};
struct Entity {
    Vec3 position{};
    std::uint64_t tags{};
};
struct AttributeChanged {
    EntityHandle entity;
    Attribute attribute;
    float before, after;
};

enum class EffectChange { applied, refreshed, expired, cleared, suppressed, resumed };
struct EffectChanged {
    EntityHandle entity;
    std::uint64_t tick;
    std::string id;
    Attribute attribute;
    EffectChange change;
    bool active;
};

// Chances are in basis points (100 = 1%); 0 is off and 10,000 is guaranteed.
struct HitProcChance {
    std::uint16_t basisPoints{};
    static constexpr std::uint16_t certain = 10'000;
    [[nodiscard]] constexpr bool valid() const noexcept { return basisPoints <= certain; }
    [[nodiscard]] constexpr bool succeeds(std::uint32_t roll) const noexcept {
        return valid() && static_cast<std::uint64_t>(roll) * certain <
                          (static_cast<std::uint64_t>(basisPoints) << 32U);
    }
};

enum class HitProc : std::uint8_t { none, critical };
struct HitProcs {
    HitProcChance critical{};
    static constexpr float criticalMultiplier = 1.5F;
};

// Gameplay has resolved the contact and applied a real change to this target.
struct EntityHitConfirmed {
    EntityHandle actor, target;
    Attribute attribute;
    float appliedDelta{}; // Actual base-attribute change, after clamping.
    HitProc proc{};
};

// Authored IDs are independent of item instances and action-bar positions.
struct AbilityId {
    std::uint32_t value{}; // Zero is reserved for an unbound action.
    friend constexpr auto operator<=>(AbilityId, AbilityId) = default;
};
struct AbilityResourceId {
    std::uint32_t value{};
    friend constexpr auto operator<=>(AbilityResourceId, AbilityResourceId) = default;
};
struct AbilityResource {
    std::uint32_t current{}, maximum{};
};
struct AbilityCost {
    AbilityResourceId resource;
    std::uint32_t amount{};
};
class EntityRegistry;
struct AbilityDefinition {
    AbilityId id;
    std::uint32_t cooldownTicks{};
    std::optional<AbilityCost> cost{};
    // Optional pure game gate; it neither spends resources nor produces facts.
    bool (*eligible)(const EntityRegistry &, EntityHandle){};
};
struct AbilityStatus {
    std::uint64_t remainingTicks{};
};
struct AbilityRequest {
    EntityHandle actor;
    AbilityId id;
};
struct AbilityCommitted {
    EntityHandle actor;
    AbilityId id;
    std::uint64_t tick;
};
struct HitAbsorbed {
    EntityHandle actor, target;
};

struct EntityInteracted {
    EntityHandle actor, target;
};

enum class WorldItemAction : std::uint8_t { primary, secondary };

struct ItemAim {
    Vec3 origin, direction;
};
struct ItemUsed {
    EntityHandle actor, item;
    std::string definition;
    WorldItemAction action = WorldItemAction::primary;
    // The accepted action's simulation pose, before the motor moves this tick.
    std::optional<ItemAim> aim{};
};

struct WorldItemPickedUp {
    EntityHandle actor, item;
};

struct ItemResourceDepleted {
    EntityHandle actor, item;
    ItemAttributeId resource;
};

struct SolidMoved {
    EntityHandle entity, actor;
    Aabb before, after;
};

using GameplayFact = std::variant<AttributeChanged, EffectChanged, EntityInteracted, ItemUsed,
    WorldItemPickedUp, ItemResourceDepleted, SolidMoved, ObjectiveChanged, EntityHitConfirmed,
    AbilityCommitted, HitAbsorbed>;

struct NearbyResult {
    std::vector<EntityHandle> entities;
    bool complete{true};
    bool valid{true};
    std::size_t examined{};
};

// Stable slot/generation handles. Entities occupy one spatial bucket regardless of
// chunk location. Queries filter entity centers, with closed sphere boundaries.
// Single simulation-owner thread; pointers from get() expire on spawn/destroy.
class EntityRegistry {
  public:
    static constexpr std::size_t maxCapacity = 65536;
    explicit EntityRegistry(std::size_t capacity = 4096, std::uint64_t hitSeed = 0)
        : capacity_(capacity), hitRandomState_(hitSeed) {
        if (!capacity || capacity > maxCapacity)
            throw std::invalid_argument("entity capacity must be in [1,65536]");
        slots_.reserve(capacity);
        free_.reserve(capacity);
    }
    EntityHandle spawn(Entity entity) {
        if (!validPosition(entity.position))
            throw std::invalid_argument("invalid entity position");
        if (free_.empty() && slots_.size() >= capacity_)
            throw std::length_error("entity registry full");
        const bool reuse = !free_.empty();
        const auto index = reuse ? free_.back() : static_cast<std::uint32_t>(slots_.size());
        const auto generation = reuse ? slots_[index].generation : 1U;
        const EntityHandle handle{index, generation};
        buckets_[bucket(entity.position)].push_back(handle);
        if (reuse) {
            free_.pop_back();
            slots_[index].entity = entity;
        } else
            slots_.push_back({entity, generation});
        ++size_;
        return handle;
    }
    bool destroy(EntityHandle handle) {
        auto *entity = getMutable(handle);
        if (!entity)
            return false;
        removeFromBucket(bucket(entity->position), handle);
        auto &slot = slots_[handle.index];
        slot.entity.reset();
        if (const auto it = attributes_.find(handle); it != attributes_.end()) {
            unscheduleEffects(handle, it->second);
            attributes_.erase(it);
        }
        abilityGrants_.erase(handle);
        abilityResources_.erase(handle);
        --size_;
        // Retire exhausted slots permanently rather than resurrect an old handle.
        if (slot.generation != std::numeric_limits<std::uint32_t>::max()) {
            ++slot.generation;
            free_.push_back(handle.index);
        }
        return true;
    }
    const Entity *get(EntityHandle h) const noexcept {
        if (h.index >= slots_.size())
            return nullptr;
        const auto &s = slots_[h.index];
        return s.generation == h.generation && s.entity ? &*s.entity : nullptr;
    }
    bool alive(EntityHandle handle) const noexcept {
        return get(handle) != nullptr;
    }
    bool attachAttribute(EntityHandle h, Attribute attribute, AttributeRange range) {
        if (!alive(h) || attribute >= Attribute::count || !std::isfinite(range.minimum) ||
            !std::isfinite(range.maximum) || !std::isfinite(range.initial) ||
            range.minimum > range.initial || range.initial > range.maximum)
            return false;
        auto &value = attributes_[h].values[static_cast<std::size_t>(attribute)];
        if (value)
            return false;
        value = AttributeValue{range, range.initial};
        return true;
    }
    std::optional<float> attribute(EntityHandle h, Attribute key, std::uint64_t now = 0) const {
        const auto it = attributes_.find(h);
        if (it == attributes_.end() || key >= Attribute::count)
            return {};
        const auto &value = it->second.values[static_cast<std::size_t>(key)];
        if (!value)
            return {};
        const auto *effect = winner(it->second, key, now);
        return value->base * (effect ? effect->definition.multiplier : 1.F);
    }
    // The authored bounds stay fixed when effects alter the effective value.
    std::optional<AttributeRange> attributeRange(EntityHandle h, Attribute key) const {
        const auto it = attributes_.find(h);
        if (it == attributes_.end() || key >= Attribute::count)
            return {};
        if (const auto &value = it->second.values[static_cast<std::size_t>(key)])
            return value->range;
        return {};
    }
    bool changeAttribute(EntityHandle h, Attribute key, float delta) {
        const auto it = attributes_.find(h);
        if (it == attributes_.end() || key >= Attribute::count || !std::isfinite(delta))
            return false;
        if (auto &value = it->second.values[static_cast<std::size_t>(key)]) {
            const float next = std::clamp(value->base + delta, value->range.minimum, value->range.maximum);
            if (next != value->base) {
                facts_.emplace_back(AttributeChanged{h, key, value->base, next});
                value->base = next;
                return true;
            }
        }
        return false;
    }

    // Call only after the game has resolved a hit. Returns true for an attribute
    // change or an absorbed contact. Absorption emits HitAbsorbed, never a damage
    // confirmation. Misses, stale targets and clamped changes produce neither.
    bool applyHit(EntityHandle actor, EntityHandle target, Attribute stat, float delta,
                  HitProcs procs = {}) {
        if (!alive(actor) || actor == target || !std::isfinite(delta) || !procs.critical.valid())
            return false;

        if (stat == Attribute::health && delta < 0.F) {
            const auto it = attributes_.find(target);
            if (it != attributes_.end() && it->second.hitAbsorbUntil > effectTick_) {
                const auto &health = it->second.values[static_cast<std::size_t>(Attribute::health)];
                if (health && health->base > health->range.minimum) {
                    // Check before proc sampling; blocked hits do not consume RNG or award damage credit.
                    facts_.emplace_back(HitAbsorbed{actor, target});
                    it->second.hitAbsorbUntil = 0;
                    return true;
                }
            }
        }
        HitProc proc = HitProc::none;
        const auto odds = procs.critical.basisPoints;
        const bool eligible = stat == Attribute::health && delta < 0.F && odds > 0;
        const bool random = eligible && odds < HitProcChance::certain;
        // SplitMix64, dedicated to hit procs. Commit the next state only when
        // the hit actually changes the target, not for stale or clamped hits.
        const auto nextState = hitRandomState_ + 0x9e3779b97f4a7c15ULL;
        if (eligible) {
            auto mixed = nextState;
            mixed = (mixed ^ (mixed >> 30U)) * 0xbf58476d1ce4e5b9ULL;
            mixed = (mixed ^ (mixed >> 27U)) * 0x94d049bb133111ebULL;
            mixed ^= mixed >> 31U;
            if (!random || procs.critical.succeeds(static_cast<std::uint32_t>(mixed >> 32U))) {
                proc = HitProc::critical;
                delta = static_cast<float>(std::max(static_cast<double>(delta) * HitProcs::criticalMultiplier,
                    -static_cast<double>(std::numeric_limits<float>::max())));
            }
        }
        if (!changeAttribute(target, stat, delta))
            return false;
        if (random)
            hitRandomState_ = nextState;
        const auto &change = std::get<AttributeChanged>(facts_.back());
        const float applied = change.after - change.before;
        facts_.emplace_back(EntityHitConfirmed{actor, target, stat, applied, proc});
        return true;
    }
    bool attachHealth(EntityHandle h, AttributeRange range) { return attachAttribute(h, Attribute::health, range); }
    std::optional<float> health(EntityHandle h) const { return attribute(h, Attribute::health); }
    void changeHealth(EntityHandle h, float delta) { changeAttribute(h, Attribute::health, delta); }

    // Rebase capacity without erasing damage already taken. A decrease too
    // large for a live actor is rejected rather than killing through a resize.
    bool setHealthMaximum(EntityHandle h, float maximum) {
        const auto it = attributes_.find(h);
        if (!std::isfinite(maximum) || it == attributes_.end())
            return false;
        auto &health = it->second.values[static_cast<std::size_t>(Attribute::health)];
        if (!health || maximum <= health->range.minimum)
            return false;
        if (maximum == health->range.maximum)
            return true;
        const auto old = health->base;
        const auto minimum = health->range.minimum;
        const auto adjusted = static_cast<double>(maximum) -
            (static_cast<double>(health->range.maximum) - old);
        if (old > minimum && adjusted <= minimum)
            return false;
        const auto next = old <= minimum ? minimum : static_cast<float>(std::min(adjusted, static_cast<double>(maximum)));
        if (old > minimum && next <= minimum)
            return false;
        if (next != old)
            facts_.emplace_back(AttributeChanged{h, Attribute::health, old, next});
        health->base = next;
        health->range.maximum = maximum;
        health->range.initial = std::min(health->range.initial, maximum);
        return true;
    }


    // A single non-stacking charge. Time is the same owner clock as effects;
    // direct attribute changes (e.g. drowning and periodic pulses) aren't hits.
    bool grant_hit_absorb(EntityHandle h, std::uint32_t durationTicks) {
        if (!durationTicks || effectTick_ > std::numeric_limits<std::uint64_t>::max() - durationTicks)
            return false;
        const auto it = attributes_.find(h);
        if (it == attributes_.end())
            return false;
        const auto &health = it->second.values[static_cast<std::size_t>(Attribute::health)];
        if (!health || health->base <= health->range.minimum || it->second.hitAbsorbUntil > effectTick_)
            return false;
        it->second.hitAbsorbUntil = effectTick_ + durationTicks;
        return true;
    }

    [[nodiscard]] std::uint64_t hit_absorb_remaining(EntityHandle h) const noexcept {
        const auto it = attributes_.find(h);
        if (it == attributes_.end() || it->second.hitAbsorbUntil <= effectTick_)
            return 0;
        const auto &health = it->second.values[static_cast<std::size_t>(Attribute::health)];
        return health && health->base > health->range.minimum ? it->second.hitAbsorbUntil - effectTick_ : 0;
    }

    bool applyEffect(EntityHandle h, const EffectDefinition &definition, std::uint64_t now) {
        const bool periodic = definition.periodTicks != 0;
        if (now < effectTick_ || !attribute(h, definition.attribute, now) ||
            definition.id.empty() || definition.name.empty() || !std::isfinite(definition.multiplier) ||
            definition.durationTicks == 0 || now > std::numeric_limits<std::uint64_t>::max() - definition.durationTicks)
            return false;
        if (periodic ? (definition.multiplier != 1.F || !std::isfinite(definition.periodicDelta) ||
                        definition.periodicDelta == 0.F || definition.periodTicks > definition.durationTicks)
                     : (definition.periodicDelta != 0.F || definition.attribute == Attribute::health ||
                        definition.multiplier < .25F || definition.multiplier > 4.F))
            return false;

        advanceEffects(now);
        auto &state = attributes_.at(h);
        auto &entries = state.effects;
        const auto same = std::ranges::find_if(entries, [&](const auto &effect) {
            return effect.definition.id == definition.id;
        });
        const bool refresh = same != entries.end();
        if ((!refresh && entries.size() == 8) ||
            (refresh && (same->definition.attribute != definition.attribute ||
                         same->definition.periodTicks != definition.periodTicks ||
                         same->definition.periodicDelta != definition.periodicDelta)))
            return false;

        if (periodic) {
            const auto end = now + definition.durationTicks;
            if (refresh && end <= same->end)
                return true;
            unscheduleEffects(h, state);
            if (refresh) {
                // Preserve the existing pulse phase; frequent exposure cannot defer damage.
                same->end = end;
                same->definition = definition;
            } else {
                entries.push_back({definition, end, now + definition.periodTicks});
            }
            scheduleEffects(h, state);
            effectFact(h, now, refresh ? *same : entries.back(),
                       refresh ? EffectChange::refreshed : EffectChange::applied, true);
            return true;
        }

        const auto *previous = winner(state, definition.attribute, now);
        const std::string oldId = previous ? previous->definition.id : std::string{};
        const auto index = static_cast<std::size_t>(same - entries.begin());
        unscheduleEffects(h, state);
        if (refresh)
            entries[index] = {definition, now + definition.durationTicks};
        else
            entries.push_back({definition, now + definition.durationTicks});
        scheduleEffects(h, state);

        const auto *active = winner(state, definition.attribute, now);
        effectFact(h, now, entries[index], refresh ? EffectChange::refreshed : EffectChange::applied,
                   active == &entries[index]);
        if (active->definition.id != oldId) {
            if (!oldId.empty()) {
                const auto old = std::ranges::find_if(entries, [&](const auto &effect) {
                    return effect.definition.id == oldId && effect.definition.attribute == definition.attribute;
                });
                effectFact(h, now, *old, EffectChange::suppressed, false);
            }
            if (refresh)
                effectFact(h, now, *active, EffectChange::resumed, true);
        }
        return true;
    }

    void advanceEffects(std::uint64_t now) {
        if (now < effectTick_)
            throw std::invalid_argument("Effect clock cannot go backwards");
        // Only owners with a due deadline are visited. The pair orders simultaneous
        // deadlines by the full handle, with equal effects in insertion order.
        while (!effectDeadlines_.empty() && effectDeadlines_.begin()->first <= now) {
            const auto [deadline, h] = *effectDeadlines_.begin();
            effectDeadlines_.erase(effectDeadlines_.begin());
            auto &state = attributes_.at(h);
            // A pulse on the expiration tick takes effect before lifecycle facts.
            for (auto &effect : state.effects) {
                if (effect.nextPulse != deadline)
                    continue;
                changeAttribute(h, effect.definition.attribute, effect.definition.periodicDelta);
                const auto period = effect.definition.periodTicks;
                effect.nextPulse = deadline <= std::numeric_limits<std::uint64_t>::max() - period
                    ? deadline + period : 0;
            }
            for (const auto &effect : state.effects)
                if (effect.end == deadline)
                    effectFact(h, deadline, effect, EffectChange::expired,
                               effect.definition.periodTicks != 0 ||
                               &effect == winner(state, effect.definition.attribute, deadline - 1));
            for (const auto &effect : state.effects)
                if (effect.end > deadline && &effect == winner(state, effect.definition.attribute, deadline)) {
                    const auto *previous = winner(state, effect.definition.attribute, deadline - 1);
                    if (previous->end == deadline)
                        effectFact(h, deadline, effect, EffectChange::resumed, true);
                }
            std::erase_if(state.effects, [deadline](const auto &effect) { return effect.end == deadline; });
            scheduleEffects(h, state);
        }
        effectTick_ = now;
    }

    // Applies at the current effect clock. Unprocessed pulses are removed with the effect.
    bool removeEffect(EntityHandle h, std::string_view id) {
        const auto it = attributes_.find(h);
        if (it == attributes_.end())
            return false;
        auto &state = it->second;
        const auto effect = std::ranges::find_if(state.effects, [id](const auto &entry) {
            return entry.definition.id == id;
        });
        if (effect == state.effects.end())
            return false;

        const Attribute key = effect->definition.attribute;
        const bool periodic = effect->definition.periodTicks != 0;
        const bool active = periodic || &*effect == winner(state, key, effectTick_);
        effectFact(h, effectTick_, *effect, EffectChange::cleared, active);
        unscheduleEffects(h, state);
        state.effects.erase(effect);
        scheduleEffects(h, state);
        if (active && !periodic)
            if (const auto *next = winner(state, key, effectTick_))
                effectFact(h, effectTick_, *next, EffectChange::resumed, true);
        return true;
    }

    void clearEffects(EntityHandle h) {
        if (const auto it = attributes_.find(h); it != attributes_.end()) {
            auto &state = it->second;
            for (const auto &effect : state.effects)
                effectFact(h, effectTick_, effect, EffectChange::cleared,
                           effect.definition.periodTicks != 0 ||
                           &effect == winner(state, effect.definition.attribute, effectTick_));
            unscheduleEffects(h, state);
            state.effects.clear();
            state.hitAbsorbUntil = 0;
        }
    }

    bool recordInteraction(EntityHandle actor, EntityHandle target) {
        if (!alive(actor) || !alive(target))
            return false;
        facts_.emplace_back(EntityInteracted{actor, target});
        return true;
    }

    void recordItemUsed(EntityHandle actor, EntityHandle item, std::string_view definition,
                        WorldItemAction action = WorldItemAction::primary,
                        std::optional<ItemAim> aim = {}) {
        if (alive(actor))
            facts_.emplace_back(ItemUsed{actor, item, std::string(definition), action, aim});
    }

    void recordObjectiveChanged(const ObjectiveChanged &fact) {
        facts_.emplace_back(fact);
    }

    void recordWorldItemPickedUp(EntityHandle actor, EntityHandle item) {
        if (alive(actor) && alive(item))
            facts_.emplace_back(WorldItemPickedUp{actor, item});
    }

    void recordItemResourceDepleted(EntityHandle actor, EntityHandle item, ItemAttributeId resource) {
        if (alive(actor) && alive(item))
            facts_.emplace_back(ItemResourceDepleted{actor, item, resource});
    }

    void recordSolidMoved(EntityHandle entity, EntityHandle actor, Aabb before, Aabb after) {
        if (alive(entity))
            facts_.emplace_back(SolidMoved{entity, actor, before, after});
    }

    // Swap into a separate buffer before dispatch. Mutations made by deferred
    // responses can only appear in the next batch.
    void drainFacts(std::vector<GameplayFact> &output) {
        output.clear();
        facts_.swap(output);
    }
    // Names are borrowed until this entity's effects change or the entity is destroyed.
    std::vector<EffectStatus> effects(EntityHandle h, std::uint64_t now) const {
        std::vector<EffectStatus> statuses;
        const auto it = attributes_.find(h);
        if (it == attributes_.end())
            return statuses;
        for (const auto &effect : it->second.effects)
            if (effect.end > now) {
                const auto &definition = effect.definition;
                statuses.push_back({definition.name, definition.attribute, effect.end - now,
                                    definition.durationTicks,
                                    definition.periodTicks != 0 ||
                                        &effect == winner(it->second, definition.attribute, now)});
            }
        return statuses;
    }
    bool setPosition(EntityHandle h, Vec3 position) {
        if (!validPosition(position))
            return false;
        auto *entity = getMutable(h);
        if (!entity)
            return false;
        const auto old = bucket(entity->position), next = bucket(position);
        if (old != next) {
            buckets_[next].push_back(h); // Allocate first, preserving old state on failure.
            removeFromBucket(old, h);
        }
        entity->position = position;
        return true;
    }
    bool setTags(EntityHandle h, std::uint64_t tags) noexcept {
        auto *entity = getMutable(h);
        if (!entity)
            return false;
        entity->tags = tags;
        return true;
    }
    std::size_t size() const noexcept {
        return size_;
    }
    // maxResults/maxExamined/maxBuckets are explicit hard work/result budgets.
    NearbyResult nearby(Vec3 center, float radius, std::uint64_t requiredTags = 0,
                        std::size_t maxResults = 128, std::size_t maxExamined = 4096,
                        std::size_t maxBuckets = 4096) const {
        NearbyResult result;
        if (!validPosition(center) || !std::isfinite(radius) || radius < 0 || radius > 256 ||
            maxResults > 65536 || maxExamined > 65536 || maxBuckets > 65536) {
            result.valid = false;
            result.complete = false;
            return result;
        }
        const auto lo = bucket(center - Vec3{radius, radius, radius});
        const auto hi = bucket(center + Vec3{radius, radius, radius});
        const auto bucketCount =
            static_cast<std::uint64_t>((hi.x - lo.x + 1) * (hi.y - lo.y + 1) * (hi.z - lo.z + 1));
        if (bucketCount > maxBuckets) {
            result.complete = false;
            return result;
        }
        const double squared = static_cast<double>(radius) * radius;
        for (auto z = lo.z; z <= hi.z; ++z)
            for (auto y = lo.y; y <= hi.y; ++y)
                for (auto x = lo.x; x <= hi.x; ++x) {
                    const auto it = buckets_.find({x, y, z});
                    if (it == buckets_.end())
                        continue;
                    for (const auto h : it->second) {
                        if (result.examined >= maxExamined) {
                            result.complete = false;
                            return result;
                        }
                        ++result.examined;
                        const auto *entity = get(h);
                        if (!entity || (entity->tags & requiredTags) != requiredTags)
                            continue;
                        const auto delta = entity->position - center;
                        const double distance = static_cast<double>(delta.x) * delta.x +
                                                static_cast<double>(delta.y) * delta.y +
                                                static_cast<double>(delta.z) * delta.z;
                        if (distance > squared)
                            continue;
                        if (result.entities.size() >= maxResults) {
                            result.complete = false;
                            return result;
                        }
                        result.entities.push_back(h);
                    }
                }
        std::sort(result.entities.begin(), result.entities.end());
        return result; // One center bucket per entity means no duplicate results.
    }

  private:
    // Grants are keyed by complete generational identity. Only the trusted
    // world owner commits a request, on its fixed simulation clock.
    friend class WorldPlay;
    struct AbilityGrant {
        AbilityId id;
        std::uint64_t readyAt{};
    };
    static constexpr std::size_t maxAbilities = 256, maxGrantsPerEntity = 16, maxResourcesPerEntity = 8;
    using AbilityPools = std::map<AbilityResourceId, AbilityResource>;
    bool attachAbilityResource(EntityHandle h, AbilityResourceId id, AbilityResource resource) {
        if (!alive(h) || !id.value || !resource.maximum || resource.current > resource.maximum)
            return false;
        auto &pools = abilityResources_[h];
        return pools.size() < maxResourcesPerEntity && pools.emplace(id, resource).second;
    }
    const AbilityResource *findAbilityResource(EntityHandle h, AbilityResourceId id) const noexcept {
        const auto it = abilityResources_.find(h);
        if (it == abilityResources_.end())
            return nullptr;
        const auto pool = it->second.find(id);
        return pool == it->second.end() ? nullptr : &pool->second;
    }
    AbilityResource *findAbilityResource(EntityHandle h, AbilityResourceId id) noexcept {
        return const_cast<AbilityResource *>(std::as_const(*this).findAbilityResource(h, id));
    }
    bool restoreAbilityResource(EntityHandle h, AbilityResourceId id, std::uint32_t amount) noexcept {
        auto *pool = findAbilityResource(h, id);
        if (!pool)
            return false;
        pool->current += std::min(amount, pool->maximum - pool->current);
        return true;
    }
    bool registerAbility(AbilityDefinition definition) {
        if (definition.cost && (!definition.cost->resource.value || !definition.cost->amount))
            return false;
        return definition.id.value && abilityDefinitions_.size() < maxAbilities &&
               abilityDefinitions_.emplace(definition.id, definition).second;
    }
    bool grantAbility(EntityHandle h, AbilityId id) {
        if (!alive(h) || !abilityDefinitions_.contains(id))
            return false;
        auto &grants = abilityGrants_[h];
        if (grants.size() >= maxGrantsPerEntity ||
            std::ranges::find(grants, id, &AbilityGrant::id) != grants.end())
            return false;
        grants.push_back({id});
        return true;
    }
    bool revokeAbility(EntityHandle h, AbilityId id) {
        const auto it = abilityGrants_.find(h);
        if (it == abilityGrants_.end())
            return false;
        const bool removed = std::erase_if(it->second, [id](const auto &grant) { return grant.id == id; }) != 0;
        if (it->second.empty())
            abilityGrants_.erase(it);
        return removed;
    }
    [[nodiscard]] std::optional<AbilityStatus> abilityStatus(EntityHandle h, AbilityId id,
                                                             std::uint64_t tick) const noexcept {
        const auto it = abilityGrants_.find(h);
        if (it == abilityGrants_.end())
            return {};
        const auto grant = std::ranges::find(it->second, id, &AbilityGrant::id);
        return grant == it->second.end() ? std::nullopt
            : std::optional{AbilityStatus{grant->readyAt > tick ? grant->readyAt - tick : 0}};
    }
    bool commitAbility(EntityHandle h, AbilityId id, std::uint64_t tick) {
        const auto playerGrants = abilityGrants_.find(h);
        if (playerGrants == abilityGrants_.end())
            return false;
        const auto grant = std::ranges::find(playerGrants->second, id, &AbilityGrant::id);
        if (grant == playerGrants->second.end() || tick < grant->readyAt)
            return false;
        const auto &definition = abilityDefinitions_.at(id);
        if (tick > std::numeric_limits<std::uint64_t>::max() - definition.cooldownTicks ||
            (definition.eligible && !definition.eligible(*this, h)))
            return false;
        auto *pool = definition.cost
            ? findAbilityResource(h, definition.cost->resource)
            : nullptr;
        if (definition.cost && (!pool || pool->current < definition.cost->amount))
            return false;
        // Publish only accepted activations. Listeners observe spent points
        // and the new cooldown in the frozen dispatch batch, not pending work.
        facts_.emplace_back(AbilityCommitted{h, id, tick});
        if (pool)
            pool->current -= definition.cost->amount;
        grant->readyAt = tick + definition.cooldownTicks;
        return true;
    }

    struct Slot {
        std::optional<Entity> entity;
        std::uint32_t generation{1};
    };
    static bool validPosition(Vec3 p) noexcept {
        return finite(p) && std::abs(p.x) <= 1048576 && std::abs(p.y) <= 1048576 &&
               std::abs(p.z) <= 1048576;
    }
    static CellCoord bucket(Vec3 p) noexcept {
        return {static_cast<std::int64_t>(std::floor(static_cast<double>(p.x) / 16)),
                static_cast<std::int64_t>(std::floor(static_cast<double>(p.y) / 16)),
                static_cast<std::int64_t>(std::floor(static_cast<double>(p.z) / 16))};
    }
    Entity *getMutable(EntityHandle h) noexcept {
        return const_cast<Entity *>(std::as_const(*this).get(h));
    }
    void removeFromBucket(CellCoord key, EntityHandle h) {
        const auto it = buckets_.find(key);
        if (it == buckets_.end())
            return;
        std::erase(it->second, h);
        if (it->second.empty())
            buckets_.erase(it);
    }
    std::size_t capacity_, size_{};
    std::uint64_t hitRandomState_{};
    std::vector<Slot> slots_;
    struct AttributeValue { AttributeRange range; float base; };
    struct TimedEffect {
        EffectDefinition definition;
        std::uint64_t end;
        std::uint64_t nextPulse{}; // Zero means none; a pulse beyond end can matter after a refresh.
        std::uint64_t deadline() const {
            return nextPulse != 0 ? std::min(end, nextPulse) : end;
        }
    };
    struct AttributeState {
        std::array<std::optional<AttributeValue>, static_cast<std::size_t>(Attribute::count)> values{};
        std::vector<TimedEffect> effects;
        std::uint64_t hitAbsorbUntil{};
    };
    // An attribute's multipliers form a replacement group. Periodic deltas run independently.
    static const TimedEffect *winner(const AttributeState &state, Attribute key, std::uint64_t now) {
        const TimedEffect *active = nullptr;
        for (const auto &effect : state.effects)
            if (effect.end > now && effect.definition.periodTicks == 0 && effect.definition.attribute == key &&
                (!active || effect.definition.multiplier > active->definition.multiplier))
                active = &effect;
        return active;
    }
    void effectFact(EntityHandle h, std::uint64_t tick, const TimedEffect &effect,
                    EffectChange change, bool active) {
        facts_.emplace_back(EffectChanged{h, tick, effect.definition.id, effect.definition.attribute,
                                         change, active});
    }
    void unscheduleEffects(EntityHandle h, const AttributeState &state) {
        if (!state.effects.empty())
            effectDeadlines_.erase({
                std::ranges::min_element(state.effects, {}, &TimedEffect::deadline)->deadline(), h});
    }
    void scheduleEffects(EntityHandle h, const AttributeState &state) {
        if (!state.effects.empty())
            effectDeadlines_.emplace(
                std::ranges::min_element(state.effects, {}, &TimedEffect::deadline)->deadline(), h);
    }

    std::map<EntityHandle, AttributeState> attributes_;
    std::map<AbilityId, AbilityDefinition> abilityDefinitions_;
    std::map<EntityHandle, AbilityPools> abilityResources_;
    std::map<EntityHandle, std::vector<AbilityGrant>> abilityGrants_;
    std::set<std::pair<std::uint64_t, EntityHandle>> effectDeadlines_;
    std::uint64_t effectTick_{};
    std::vector<GameplayFact> facts_;
    std::vector<std::uint32_t> free_;
    std::unordered_map<CellCoord, std::vector<EntityHandle>, CellHash> buckets_;
};

struct TriggerEvents {
    std::vector<EntityHandle> entered, exited;
    bool complete{true};
};
// Discrete center membership. Spawn/teleport/despawn are observed on next update;
// fast pass-through requires a swept helper and is deliberately not implied here.
class SphereTrigger {
  public:
    SphereTrigger(Vec3 center, float radius, std::uint64_t filter = 0, float hysteresis = 0)
        : center_(center), radius_(radius), filter_(filter), hysteresis_(hysteresis) {
        if (!finite(center) || std::abs(center.x) > 1048576 || std::abs(center.y) > 1048576 ||
            std::abs(center.z) > 1048576 || !std::isfinite(radius) || radius < 0 ||
            !std::isfinite(hysteresis) || hysteresis < 0 || radius + hysteresis > 256)
            throw std::invalid_argument("invalid sphere trigger");
    }
    TriggerEvents update(const EntityRegistry &registry, std::size_t maxResults = 128) {
        auto query = registry.nearby(center_, radius_ + hysteresis_, filter_, maxResults);
        if (!query.valid || !query.complete)
            return {{}, {}, false}; // Incomplete queries cannot invent exits.
        std::vector<EntityHandle> next;
        for (const auto h : query.entities) {
            const bool wasInside = std::binary_search(members_.begin(), members_.end(), h);
            if (wasInside ||
                lengthSquared(registry.get(h)->position - center_) <= radius_ * radius_)
                next.push_back(h);
        }
        TriggerEvents events;
        std::set_difference(next.begin(), next.end(), members_.begin(), members_.end(),
                            std::back_inserter(events.entered));
        std::set_difference(members_.begin(), members_.end(), next.begin(), next.end(),
                            std::back_inserter(events.exited));
        members_ = std::move(next);
        return events;
    }
    bool setCenter(Vec3 center) noexcept {
        if (!finite(center) || std::abs(center.x) > 1048576 || std::abs(center.y) > 1048576 ||
            std::abs(center.z) > 1048576)
            return false;
        center_ = center;
        return true;
    }
    const std::vector<EntityHandle> &members() const noexcept {
        return members_;
    }

  private:
    Vec3 center_;
    float radius_;
    std::uint64_t filter_;
    float hysteresis_;
    std::vector<EntityHandle> members_;
};

} // namespace birch
