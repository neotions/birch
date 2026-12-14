#pragma once

#include <cstdint>

namespace dangerous_cavern {
// Stable action IDs. Removing a row must never retarget an in-flight click.
enum class LootItem : std::uint8_t { coins = 1, healing, damage, scimitar, longbow, ice, clue, manifest };
constexpr std::uint8_t loot_bit(LootItem item) {
    return static_cast<std::uint8_t>(1U << (static_cast<unsigned>(item) - 1U));
}

struct LootView {
    static constexpr std::uint8_t hart = 8, closed = 255;
    std::uint32_t serial{};
    std::uint8_t source{closed}, coins{}, remaining{};
    friend bool operator==(const LootView &, const LootView &) = default;
};
} // namespace dangerous_cavern
