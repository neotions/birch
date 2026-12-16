#pragma once

#include "birch/audio.hpp"

namespace birch_demo {

inline constexpr birch::SoundLoopId kHazardousInsectsLoop = 1;
inline constexpr birch::SoundLoopId kHazardousFrogsLoop = 2;
inline constexpr birch::SoundLoopId kDangerousCaveLoop = 3;
inline constexpr birch::SoundLoopId kRainwatchShowerLoop = 4;
inline constexpr birch::SoundLoopId kGullrockWindLoop = 5;
inline constexpr birch::SoundLoopId kGullrockSurfLoop = 6;
inline constexpr birch::SoundLoopId kGullrockGullsLoop = 7;
inline constexpr birch::SoundLoopId kGullrockThunderLoop = 8;
// The mill uses slot 6 in the valley. The island uses slot 8 for thunder.
inline constexpr birch::SoundLoopId kValleySurfLoop = 8;
void append_dangerous_ambience(birch::SoundSnapshot &) noexcept;

// Original game content, generated once when the native audio bank is built.
[[nodiscard]] std::vector<birch::AudioLoopAsset> hazardous_audio_loops();
[[nodiscard]] std::vector<birch::AudioLoopAsset> valley_audio_loops();
[[nodiscard]] std::vector<birch::AudioLoopAsset> demo_audio_loops();

} // namespace birch_demo
