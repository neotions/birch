#include "birch/garden.hpp"

#include <stdexcept>

namespace birch {

GardenPlot::GardenPlot(GrowthCoefficients coefficients, std::size_t plantsPerHalf,
                       GrowthTick plantedAt)
    : coefficients_(coefficients), plantsPerHalf_(plantsPerHalf), settledAt_(plantedAt) {
    if (!coefficients.unitsPerStage || !coefficients.matureStage || !plantsPerHalf ||
        plantsPerHalf > growth_.max_size() / 2)
        throw std::invalid_argument("invalid garden coefficients or plot size");
    growth_.resize(2 * plantsPerHalf_);
}

void GardenPlot::advanceTo(GrowthTick now) {
    if (now < settledAt_)
        throw std::invalid_argument("garden simulation time moved backward");
    const auto delta = now - settledAt_;
    const auto mature = std::uint64_t{coefficients_.unitsPerStage} * coefficients_.matureStage;
    for (std::size_t half = 0; half < 2; ++half) {
        const auto rate = watered_[half] ? coefficients_.wetPerTick : coefficients_.dryPerTick;
        if (rate == 0)
            continue;
        const auto start = half * plantsPerHalf_;
        for (std::size_t plant = start; plant < start + plantsPerHalf_; ++plant) {
            auto &growth = growth_[plant];
            // Cap before multiplying. Integer units make splitting an interval
            // into active ticks exactly equivalent to one catch-up evaluation.
            const auto remaining = mature - growth;
            growth += delta > remaining / rate ? remaining : delta * rate;
        }
    }
    settledAt_ = now;
}

void GardenPlot::setWatered(std::size_t half, bool watered, GrowthTick now) {
    if (half >= 2)
        throw std::out_of_range("invalid garden half");
    advanceTo(now); // Settle the old conditions before changing the plot rule.
    watered_[half] = watered;
}

std::uint32_t GardenPlot::stage(std::size_t half, std::size_t plant) const {
    return static_cast<std::uint32_t>(growthUnits(half, plant) / coefficients_.unitsPerStage);
}

std::uint64_t GardenPlot::growthUnits(std::size_t half, std::size_t plant) const {
    if (half >= 2 || plant >= plantsPerHalf_)
        throw std::out_of_range("invalid garden plant");
    return growth_[half * plantsPerHalf_ + plant];
}

} // namespace birch
