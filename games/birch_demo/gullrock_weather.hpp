#pragma once

#include "birch/weather.hpp"

#include <array>
#include <cstdint>

namespace birch_demo {

// The front clears the east edge before the next cycle. Wind and clouds
// keep their positions while the rain and lighting repeat.
inline constexpr birch::WeatherProfile gullrockWeather{.periodSeconds = 120,
                                                       .cloudPhases = {13, 47, 82, 103},
                                                       .bankCoverage = {.67F, .87F, .34F},
                                                       .direction = {1, 0, 0},
                                                       .cloudSpeed = 11.F,
                                                       .frontSpeed = 5.5F,
                                                       .frontOrigin = -48.F,
                                                       .rise = 7,
                                                       .hold = 30,
                                                       .fade = 12,
                                                       .horizon = {.15F, .21F, .30F},
                                                       .zenith = {.044F, .073F, .135F},
                                                       .keyGain = .12F,
                                                       .ambientGain = .64F,
                                                       .diskGain = .035F,
                                                       .cloudDirection =
                                                           birch::Vec3{.28F, 0, -.96F},
                                                       .cloudDistance = 3200.F,
                                                       .wind = {0, 0, -3.F},
                                                       .gustSpeed = 15.F};

namespace gullrock {
inline constexpr std::array lightningSeconds{47.F, 61.F, 77.F, 86.F};

// Rebase on each change so the preview never skips a storm or moves a cloud
// backwards. Input and movement retain the session's normal fixed tick.
class WeatherClock {
  public:
    [[nodiscard]] float speed() const noexcept {
        return halfTicksPerTick_ * .5F;
    }
    [[nodiscard]] std::uint64_t at(std::uint64_t playTick) const noexcept {
        return half_ticks(playTick) / 2;
    }
    [[nodiscard]] std::uint64_t solar_tick(std::uint64_t playTick) const noexcept {
        constexpr auto cycle = gullrockWeather.periodSeconds * birch::kWorldTicksPerSecond;
        static_assert(birch::kWorldTicksPerDay % cycle == 0);
        return at(playTick) * (birch::kWorldTicksPerDay / cycle);
    }
    void toggle(std::uint64_t playTick) noexcept {
        halfTickStart_ = half_ticks(playTick);
        playStart_ = playTick;
        halfTicksPerTick_ = halfTicksPerTick_ == normalRate ? previewRate : normalRate;
    }

  private:
    // Count half ticks so toggling on an odd tick preserves the 1.5x remainder.
    static constexpr unsigned normalRate = 3, previewRate = 12;
    [[nodiscard]] std::uint64_t half_ticks(std::uint64_t playTick) const noexcept {
        return halfTickStart_ + (playTick - playStart_) * halfTicksPerTick_;
    }
    std::uint64_t playStart_{}, halfTickStart_{};
    unsigned halfTicksPerTick_ = normalRate;
};
} // namespace gullrock
} // namespace birch_demo
