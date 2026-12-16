#pragma once

#include <algorithm>

namespace birch {

// Store only outstanding tick debt. Spending a second charge preserves
// progress toward the first. The owner advances the clock once per game tick.
template <int Count, int Ticks> struct Recharge {
    static_assert(Count > 0 && Ticks > 0);
    static constexpr int capacity = Count * Ticks;

    static constexpr int available(int debt) noexcept {
        return (capacity - std::clamp(debt, 0, capacity)) / Ticks;
    }
    static constexpr bool spend(int &debt) noexcept {
        if (!available(debt))
            return false;
        debt += Ticks;
        return true;
    }
};
} // namespace birch
