#pragma once

#include "birch/audio.hpp"

namespace birch_demo {

inline constexpr birch::SoundLoopId kHazardousInsectsLoop = 1;
inline constexpr birch::SoundLoopId kHazardousFrogsLoop = 2;
inline constexpr birch::SoundLoopId kDangerousCaveLoop = 3;
void append_dangerous_ambience(birch::SoundSnapshot &) noexcept;

// Original game content, generated once when the native audio bank is built.
[[nodiscard]] std::vector<birch::AudioLoopAsset> hazardous_audio_loops();

} // namespace birch_demo
