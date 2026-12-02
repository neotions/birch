#pragma once

#include "birch/math.hpp"
#include <cstdint>
#include <iterator>
#include <limits>
#include <optional>
#include <stdexcept>
#include <unordered_map>
#include <utility>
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
