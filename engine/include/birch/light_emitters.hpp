#pragma once

#include "birch/entities.hpp"
#include "birch/lighting.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace birch {

// Entity-local spotlight description. Units are metres and linear RGB. The
// cone must satisfy -1 <= outerCos < innerCos <= 1. The squared radius must
// be positive and normal for GPU falloff. Use enabled to switch off.
struct SpotEmitter {
    Vec3 offset{};
    Vec3 direction{0.F, 0.F, 1.F};
    float radius{};
    Vec3 color{};
    float outerCos{.947F}, innerCos{.982F};
    bool enabled{};
    std::int32_t priority{};
};

// Optional render pose of an emitter owner, e.g. an interpolated hand mount.
// Without a pose, use the live entity position and identity orientation.
struct LightAttachmentPose {
    EntityHandle owner;
    Vec3 origin{};
    Vec3 forward{0.F, 0.F, 1.F};
    Vec3 up{0.F, 1.F, 0.F};
    // Optional presentation gain replaces enabled only for this sample. The
    // game must revoke it on stow, depletion or loss of the owning entity.
    std::optional<float> visualGain{};
};

// World-scoped sidecar. Check live entity generations before updates and extraction;
// the bound registry must outlive this store. No renderer or gameplay rules
// are involved in attaching a light, and inert entities allocate nothing.
class LightEmitters {
  public:
    static constexpr std::size_t capacity = 64;

    explicit LightEmitters(const EntityRegistry &entities) noexcept : entities_(entities) {}
    LightEmitters(const LightEmitters &) = delete;
    LightEmitters &operator=(const LightEmitters &) = delete;
    LightEmitters(LightEmitters &&) = delete;
    LightEmitters &operator=(LightEmitters &&) = delete;

    // One spotlight per entity for now. Existing attachments are not replaced
    // by attach; invalid/capacity failures leave live entries unchanged.
    [[nodiscard]] bool attach(EntityHandle owner, SpotEmitter emitter) noexcept {
        if (!entities_.alive(owner) || !validate(emitter) || find(owner))
            return false;
        reclaim_destroyed();
        for (auto &entry : entries_) {
            if (!entry) {
                entry.emplace(Entry{owner, emitter});
                return true;
            }
        }
        return false;
    }

    [[nodiscard]] bool update(EntityHandle owner, SpotEmitter emitter) noexcept {
        if (!entities_.alive(owner) || !validate(emitter))
            return false;
        auto *entry = find(owner);
        if (!entry)
            return false;
        entry->emitter = emitter;
        return true;
    }

    [[nodiscard]] bool set_enabled(EntityHandle owner, bool enabled) noexcept {
        if (!entities_.alive(owner))
            return false;
        auto *entry = find(owner);
        if (!entry)
            return false;
        entry->emitter.enabled = enabled;
        return true;
    }

    // Also allows explicit removal of a dead owner before the next attach reclaims it.
    [[nodiscard]] bool remove(EntityHandle owner) noexcept {
        for (auto &entry : entries_) {
            if (entry && entry->owner == owner) {
                entry.reset();
                return true;
            }
        }
        return false;
    }

    [[nodiscard]] std::optional<SpotEmitter> get(EntityHandle owner) const noexcept {
        if (!entities_.alive(owner))
            return {};
        for (const auto &entry : entries_) {
            if (entry && entry->owner == owner)
                return entry->emitter;
        }
        return {};
    }

    // Single-spot renderer budget: highest priority wins; ties go to the
    // lowest full handle. Submit at most one pose per owner: duplicates or an
    // invalid explicit pose suppress that candidate, not its healthier peers.
    [[nodiscard]] std::optional<SpotLight>
    select(std::span<const LightAttachmentPose> poses = {}) const noexcept {
        const Entry *winner = nullptr;
        std::optional<SpotLight> result;
        for (const auto &slot : entries_) {
            if (!slot || (!slot->emitter.enabled && poses.empty()) || slot->emitter.color == Vec3{})
                continue;
            const auto &entry = *slot;
            if (winner && (entry.emitter.priority < winner->emitter.priority ||
                           (entry.emitter.priority == winner->emitter.priority &&
                            entry.owner > winner->owner)))
                continue;
            const auto *entity = entities_.get(entry.owner);
            if (!entity)
                continue;
            if (auto candidate = world_light(entry, *entity, poses)) {
                winner = &entry;
                result = candidate;
            }
        }
        return result;
    }

  private:
    struct Entry {
        EntityHandle owner;
        SpotEmitter emitter;
    };

    static bool validate(SpotEmitter &emitter) noexcept {
        if (!finite(emitter.offset) || !finite(emitter.color) || emitter.color.x < 0.F ||
            emitter.color.y < 0.F || emitter.color.z < 0.F || emitter.radius <= 0.F ||
            !std::isnormal(emitter.radius * emitter.radius) ||
            !(emitter.outerCos >= -1.F && emitter.outerCos < emitter.innerCos &&
              emitter.innerCos <= 1.F))
            return false;
        emitter.direction = normalized(emitter.direction);
        return emitter.direction != Vec3{};
    }

    static std::optional<SpotLight>
    world_light(const Entry &entry, const Entity &entity,
                std::span<const LightAttachmentPose> poses) noexcept {
        const auto &e = entry.emitter;
        Vec3 position = entity.position + e.offset;
        Vec3 direction = e.direction;
        const auto first = std::ranges::find(poses, entry.owner, &LightAttachmentPose::owner);
        float gain = e.enabled ? 1.F : 0.F;
        if (first != poses.end()) {
            if (std::find_if(first + 1, poses.end(), [&](const auto &pose) {
                    return pose.owner == entry.owner;
                }) != poses.end())
                return {};
            const auto forward = normalized(first->forward);
            const auto right = normalized(cross(normalized(first->up), forward));
            if (!finite(first->origin) || forward == Vec3{} || right == Vec3{})
                return {};
            if (first->visualGain)
                gain = *first->visualGain;
            const auto up = cross(forward, right);
            const auto rotate = [&](Vec3 local) {
                return right * local.x + up * local.y + forward * local.z;
            };
            position = first->origin + rotate(e.offset);
            direction = normalized(rotate(direction));
        }
        if (!(gain > 0.F && gain <= 1.F) || !finite(position) || direction == Vec3{})
            return {};
        return SpotLight{{position, e.radius, e.color * gain}, direction, e.outerCos, e.innerCos};
    }

    Entry *find(EntityHandle owner) noexcept {
        for (auto &entry : entries_) {
            if (entry && entry->owner == owner)
                return &*entry;
        }
        return nullptr;
    }

    void reclaim_destroyed() noexcept {
        for (auto &entry : entries_) {
            if (entry && !entities_.alive(entry->owner))
                entry.reset();
        }
    }

    const EntityRegistry &entities_;
    std::array<std::optional<Entry>, capacity> entries_{};
};

} // namespace birch
