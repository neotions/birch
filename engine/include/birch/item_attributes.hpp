#pragma once

#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>

namespace birch {

// IDs are assigned by game content. The engine gives no special meaning to any value.
struct ItemAttributeId {
    std::uint16_t value{};
    constexpr bool operator==(const ItemAttributeId &) const noexcept = default;
};

struct ItemAttributeRange {
    std::int32_t minimum{}, maximum{}, current{};
};

struct ItemAttributeEntry {
    ItemAttributeId id;
    ItemAttributeRange range;
};

// Optional per-item-instance state. Copying an item component copies its values;
// game systems can also prepare a copy and publish it only once a world edit commits.
class ItemAttributes {
  public:
    static constexpr std::size_t capacity = 8;

    [[nodiscard]] constexpr std::size_t size() const noexcept { return size_; }
    [[nodiscard]] constexpr std::span<const ItemAttributeEntry> entries() const noexcept {
        return {entries_.data(), size()};
    }
    [[nodiscard]] constexpr const ItemAttributeRange *get(ItemAttributeId id) const noexcept {
        const auto i = index_of(id);
        return i != capacity ? &entries_[i].range : nullptr;
    }

    // Invalid/duplicate definitions fail without replacing any existing state.
    [[nodiscard]] constexpr bool define(ItemAttributeId id, ItemAttributeRange value) noexcept {
        if (size() == capacity || value.current < value.minimum || value.current > value.maximum ||
            index_of(id) != capacity)
            return false;
        entries_[size_++] = {id, value};
        return true;
    }

    [[nodiscard]] constexpr bool set(ItemAttributeId id, std::int64_t value) noexcept {
        const auto i = index_of(id);
        if (i == capacity || value < entries_[i].range.minimum || value > entries_[i].range.maximum)
            return false;
        entries_[i].range.current = static_cast<std::int32_t>(value);
        return true;
    }
    template <std::unsigned_integral UInt>
    [[nodiscard]] constexpr bool set(ItemAttributeId id, UInt value) noexcept {
        // Reject oversized unsigned input before any conversion to a signed type.
        if (value > static_cast<std::uint64_t>(std::numeric_limits<std::int32_t>::max()))
            return false;
        return set(id, static_cast<std::int64_t>(value));
    }

    [[nodiscard]] constexpr bool can_spend(ItemAttributeId id, std::uint64_t amount) const noexcept {
        const auto *range = get(id);
        return range && amount <= remaining(*range);
    }
    [[nodiscard]] constexpr bool spend(ItemAttributeId id, std::uint64_t amount) noexcept {
        const auto i = index_of(id);
        if (i == capacity)
            return false;
        auto &range = entries_[i].range;
        if (amount > remaining(range))
            return false;
        // Accepted amounts are at most UINT32_MAX; subtract wide before narrowing.
        range.current = static_cast<std::int32_t>(
            static_cast<std::int64_t>(range.current) - static_cast<std::int64_t>(amount));
        return true;
    }

  private:
    [[nodiscard]] static constexpr std::uint64_t remaining(const ItemAttributeRange &range) noexcept {
        return static_cast<std::uint64_t>(static_cast<std::int64_t>(range.current) - range.minimum);
    }
    [[nodiscard]] constexpr std::size_t index_of(ItemAttributeId id) const noexcept {
        for (std::size_t i = 0; i < size(); ++i)
            if (entries_[i].id == id)
                return i;
        return capacity;
    }

    std::array<ItemAttributeEntry, capacity> entries_{};
    std::uint8_t size_{};
};

} // namespace birch
