#pragma once

#include <cstdint>
#include <vector>

namespace birch {

using GrowthTick = std::uint64_t;

struct GrowthCoefficients {
    std::uint32_t dryPerTick{}, wetPerTick{}, unitsPerStage{}, matureStage{};
};

// One species and two watering zones for the first playtest. Logical plot
// state never belongs to a terrain mesh. Ticks are simulation time, not frames.
class GardenPlot {
  public:
    GardenPlot(GrowthCoefficients coefficients, std::size_t plantsPerHalf, GrowthTick plantedAt);
    void advanceTo(GrowthTick now);
    void setWatered(std::size_t half, bool watered, GrowthTick now);
    [[nodiscard]] std::uint32_t stage(std::size_t half, std::size_t plant) const;
    [[nodiscard]] std::uint64_t growthUnits(std::size_t half, std::size_t plant) const;

  private:
    GrowthCoefficients coefficients_;
    std::vector<std::uint64_t> growth_;
    std::size_t plantsPerHalf_;
    GrowthTick settledAt_;
    bool watered_[2]{};
};

} // namespace birch
