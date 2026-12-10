#pragma once

#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>

namespace birch {

// Resolve a weighted draw from a caller-owned uniform random bit stream.
// Rejection removes modulo bias; zero weight entries are never chosen.
template<class Next>
[[nodiscard]] std::optional<std::size_t> weighted_choice(
    std::span<const std::uint64_t> weights, Next &&next) {
    std::uint64_t total = 0;
    for (const auto weight : weights) {
        if (weight > std::numeric_limits<std::uint64_t>::max() - total)
            return {};
        total += weight;
    }
    if (!total)
        return {};
    const auto rejectBelow = (std::uint64_t{0} - total) % total;
    std::uint64_t word;
    do { word = next(); } while (word < rejectBelow);
    auto ticket = word % total;
    for (std::size_t i = 0; i < weights.size(); ++i) {
        if (ticket < weights[i])
            return i;
        ticket -= weights[i];
    }
    return {}; // Unreachable after a valid sum.
}

} // namespace birch
