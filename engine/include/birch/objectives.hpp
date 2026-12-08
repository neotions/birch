#pragma once

#include "birch/math.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>

namespace birch {

// Handles are local to one live objective store. A removed handle does not
// resolve after its slot is reused, and is not portable to another world.
struct ObjectiveHandle {
    std::uint32_t index{std::numeric_limits<std::uint32_t>::max()};
    std::uint32_t generation{};
    friend constexpr bool operator==(ObjectiveHandle, ObjectiveHandle) = default;
    friend constexpr auto operator<=>(ObjectiveHandle, ObjectiveHandle) = default;
};

enum class ObjectiveState { inactive, active, completed, failed };

struct ObjectiveMarker {
    Vec3 position;
    std::string caption;
    friend bool operator==(const ObjectiveMarker &, const ObjectiveMarker &) = default;
};

struct ObjectiveSnapshot {
    ObjectiveHandle handle;
    std::string title;
    ObjectiveState state{ObjectiveState::inactive};
    std::optional<ObjectiveMarker> marker;
};

enum class ObjectiveChange { added, state_changed, marker_changed, removed };

// A committed fact, not a command. Missing before/after means the objective
// did not exist on that side. A marker edit leaves the state unchanged.
struct ObjectiveChanged {
    ObjectiveHandle objective;
    ObjectiveChange change;
    std::optional<ObjectiveState> before;
    std::optional<ObjectiveState> after;
};

// Owner-thread storage. The caller decides all transitions (including reset,
// completion and removal) and may dispatch each returned fact through its
// event pipeline. Identical/invalid requests return no fact and mutate nothing.
class ObjectiveStore {
  public:
    static constexpr std::size_t capacity = 64;
    static constexpr std::size_t max_text_bytes = 96;

    ObjectiveStore() = default;
    ObjectiveStore(const ObjectiveStore &) = delete;
    ObjectiveStore &operator=(const ObjectiveStore &) = delete;

    // Both map widgets can borrow this same read-only, insertion-order view.
    // A borrowed pointer/span must not be kept across a store mutation.
    [[nodiscard]] std::span<const ObjectiveSnapshot> snapshot() const noexcept {
        return {entries_.data(), size_};
    }

    [[nodiscard]] const ObjectiveSnapshot *get(ObjectiveHandle handle) const noexcept {
        const auto index = dense_index(handle);
        return index == capacity ? nullptr : &entries_[index];
    }

    [[nodiscard]] std::optional<ObjectiveChanged>
    create(std::string_view title, ObjectiveState initial = ObjectiveState::active,
           const std::optional<ObjectiveMarker> &marker = {}) {
        if (title.empty() || title.size() > max_text_bytes || !valid_state(initial) ||
            !valid_marker(marker) || size_ == capacity)
            return std::nullopt;
        for (std::size_t i = 0; i < capacity; ++i) {
            auto &slot = slots_[i];
            if (slot.dense_index != capacity || slot.generation == 0)
                continue;
            const ObjectiveHandle handle{static_cast<std::uint32_t>(i), slot.generation};
            // Copy only validated text, never retain an input string's spare capacity.
            ObjectiveSnapshot entry{handle, std::string{title}, initial, marker};
            entries_[size_] = std::move(entry);
            slot.dense_index = size_++;
            return ObjectiveChanged{handle, ObjectiveChange::added, std::nullopt, initial};
        }
        return std::nullopt;
    }

    [[nodiscard]] std::optional<ObjectiveChanged> set_state(ObjectiveHandle handle,
                                                            ObjectiveState state) noexcept {
        const auto index = dense_index(handle);
        if (index == capacity || !valid_state(state) || entries_[index].state == state)
            return std::nullopt;
        auto &entry = entries_[index];
        const auto previous = std::exchange(entry.state, state);
        return ObjectiveChanged{handle, ObjectiveChange::state_changed, previous, state};
    }

    [[nodiscard]] std::optional<ObjectiveChanged>
    set_marker(ObjectiveHandle handle, const std::optional<ObjectiveMarker> &marker) {
        const auto index = dense_index(handle);
        if (index == capacity || !valid_marker(marker) || entries_[index].marker == marker)
            return std::nullopt;
        auto &entry = entries_[index];
        auto replacement = marker;
        entry.marker = std::move(replacement);
        return ObjectiveChanged{handle, ObjectiveChange::marker_changed, entry.state, entry.state};
    }

    [[nodiscard]] std::optional<ObjectiveChanged> remove(ObjectiveHandle handle) noexcept {
        const auto index = dense_index(handle);
        if (index == capacity)
            return std::nullopt;
        const auto previous = entries_[index].state;
        --size_;
        // Compact in insertion order so removing a marker does not reorder
        // others. The stable slot, not the dense offset, identifies the entry.
        for (std::size_t i = index; i < size_; ++i) {
            entries_[i] = std::move(entries_[i + 1]);
            slots_[entries_[i].handle.index].dense_index = i;
        }
        entries_[size_] = ObjectiveSnapshot{};
        auto &slot = slots_[handle.index];
        slot.dense_index = capacity;
        // Never wrap to a generation that could make an old handle live again.
        if (slot.generation == std::numeric_limits<std::uint32_t>::max())
            slot.generation = 0;
        else
            ++slot.generation;
        return ObjectiveChanged{handle, ObjectiveChange::removed, previous, std::nullopt};
    }

  private:
    struct Slot {
        std::size_t dense_index{capacity};
        std::uint32_t generation{1};
    };

    [[nodiscard]] static constexpr bool valid_state(ObjectiveState state) noexcept {
        switch (state) {
        case ObjectiveState::inactive:
        case ObjectiveState::active:
        case ObjectiveState::completed:
        case ObjectiveState::failed:
            return true;
        }
        return false;
    }

    [[nodiscard]] static bool valid_marker(const std::optional<ObjectiveMarker> &marker) noexcept {
        return !marker || (finite(marker->position) && marker->caption.size() <= max_text_bytes);
    }

    [[nodiscard]] std::size_t dense_index(ObjectiveHandle handle) const noexcept {
        if (handle.index >= capacity || handle.generation == 0)
            return capacity;
        const auto &slot = slots_[handle.index];
        return slot.generation == handle.generation ? slot.dense_index : capacity;
    }

    std::array<Slot, capacity> slots_{};
    std::array<ObjectiveSnapshot, capacity> entries_{};
    std::size_t size_{};
};

} // namespace birch
