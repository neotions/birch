#pragma once

#include "birch/math.hpp"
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

struct EntityInteracted {
    EntityHandle actor, target;
};

struct ItemUsed {
    EntityHandle actor, item;
    std::string definition;
};

struct SolidMoved {
    EntityHandle entity, actor;
    Aabb before, after;
};

using GameplayFact = std::variant<AttributeChanged, EffectChanged, EntityInteracted, ItemUsed, SolidMoved>;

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
    explicit EntityRegistry(std::size_t capacity = 4096) : capacity_(capacity) {
        if (!capacity || capacity > 65536)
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
    void changeAttribute(EntityHandle h, Attribute key, float delta) {
        const auto it = attributes_.find(h);
        if (it == attributes_.end() || key >= Attribute::count || !std::isfinite(delta))
            return;
        if (auto &value = it->second.values[static_cast<std::size_t>(key)]) {
            const float next = std::clamp(value->base + delta, value->range.minimum, value->range.maximum);
            if (next != value->base) {
                facts_.emplace_back(AttributeChanged{h, key, value->base, next});
                value->base = next;
            }
        }
    }
    bool attachHealth(EntityHandle h, AttributeRange range) { return attachAttribute(h, Attribute::health, range); }
    std::optional<float> health(EntityHandle h) const { return attribute(h, Attribute::health); }
    void changeHealth(EntityHandle h, float delta) { changeAttribute(h, Attribute::health, delta); }

    bool applyEffect(EntityHandle h, const EffectDefinition &definition, std::uint64_t now) {
        if (now < effectTick_ || definition.attribute == Attribute::health ||
            !attribute(h, definition.attribute, now) || definition.id.empty() || definition.name.empty() ||
            !std::isfinite(definition.multiplier) || definition.multiplier < .25F || definition.multiplier > 4.F ||
            definition.durationTicks == 0 || now > std::numeric_limits<std::uint64_t>::max() - definition.durationTicks)
            return false;

        advanceEffects(now);
        auto &state = attributes_.at(h);
        auto &entries = state.effects;
        const auto same = std::ranges::find_if(entries, [&](const auto &effect) {
            return effect.definition.id == definition.id && effect.definition.attribute == definition.attribute;
        });
        const bool refresh = same != entries.end();
        if (!refresh && entries.size() == 8)
            return false;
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
            for (const auto &effect : state.effects)
                if (effect.end == deadline)
                    effectFact(h, deadline, effect, EffectChange::expired,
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

    void clearEffects(EntityHandle h) {
        if (const auto it = attributes_.find(h); it != attributes_.end()) {
            auto &state = it->second;
            for (const auto &effect : state.effects)
                effectFact(h, effectTick_, effect, EffectChange::cleared,
                           &effect == winner(state, effect.definition.attribute, effectTick_));
            unscheduleEffects(h, state);
            state.effects.clear();
        }
    }

    bool recordInteraction(EntityHandle actor, EntityHandle target) {
        if (!alive(actor) || !alive(target))
            return false;
        facts_.emplace_back(EntityInteracted{actor, target});
        return true;
    }

    void recordItemUsed(EntityHandle actor, EntityHandle item, std::string_view definition) {
        if (alive(actor))
            facts_.emplace_back(ItemUsed{actor, item, std::string(definition)});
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
    // Names are borrowed until an effect is added, the entity is reset, or it is destroyed.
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
    std::vector<Slot> slots_;
    struct AttributeValue { AttributeRange range; float base; };
    struct TimedEffect { EffectDefinition definition; std::uint64_t end; };
    struct AttributeState {
        std::array<std::optional<AttributeValue>, static_cast<std::size_t>(Attribute::count)> values{};
        std::vector<TimedEffect> effects;
    };
    // An attribute is a replacement group. Suppressed durations keep counting.
    static const TimedEffect *winner(const AttributeState &state, Attribute key, std::uint64_t now) {
        const TimedEffect *active = nullptr;
        for (const auto &effect : state.effects)
            if (effect.end > now && effect.definition.attribute == key &&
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
            effectDeadlines_.erase({std::ranges::min_element(state.effects, {}, &TimedEffect::end)->end, h});
    }
    void scheduleEffects(EntityHandle h, const AttributeState &state) {
        if (!state.effects.empty())
            effectDeadlines_.emplace(std::ranges::min_element(state.effects, {}, &TimedEffect::end)->end, h);
    }

    std::map<EntityHandle, AttributeState> attributes_;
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
