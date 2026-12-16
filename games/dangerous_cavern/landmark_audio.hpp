#pragma once

#include "world.hpp"
#include "../birch_demo/audio/hazardous_audio.hpp"
#include "../birch_demo/rainwatch_visual.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace dangerous_cavern::brook {

// The valley bank leaves the demo's frog slot free. Keep the mill in slot
// six, including on the far bank of the Upfall.
inline constexpr birch::SoundLoopId winterBellLoop = 2;

inline birch::AudioLoopAsset winter_bell() {
    using namespace birch;
    AudioLoopAsset bell{winterBellLoop, 165.F, std::vector<float>(2U * kAudioRate)};
    // Half-integer partials meet cleanly at the two-second loop boundary.
    // A close pair makes the bronze beat slowly as the note fades.
    for (std::size_t i = 0; i < bell.pcm.size(); ++i) {
        const float phase = 2.F * std::numbers::pi_v<float> * static_cast<float>(i) / kAudioRate;
        bell.pcm[i] = .23F * std::sin(146.F * phase) + .34F * std::sin(292.F * phase)
                    + .12F * std::sin(293.5F * phase) + .14F * std::sin(351.F * phase)
                    + .08F * std::sin(437.5F * phase) + .05F * std::sin(586.F * phase);
    }
    return bell;
}

// The weather clock is shared with late joiners. Entering the pass during
// the decay hears the tail instead of striking the bell a second time.
inline float winter_toll(const birch::WeatherSample &weather) noexcept {
    const float age = weather.seconds - 302.F;
    if (age < 0.F || age >= 9.F || weather.overcast > .05F)
        return 0.F;
    return (1.F - std::exp(-65.F * age)) * std::exp(-.66F * age);
}

inline void landmark_audio(birch::SoundSnapshot &sound, const birch::WeatherSample &weather,
                           const birch::ColumnRuntime &terrain) {
    using namespace birch;
    const auto roof = birch_demo::rainwatch::stop(terrain, sound.listener);
    if (!roof)
        return;
    const bool inside = roof->height > sound.listener.y;
    const auto add = [&](SoundLoopId loop, float gain, Vec3 at) {
        if (gain > .001F && sound.count < sound.sources.size())
            sound.sources[sound.count++] = {7500U + loop, at, SoundCue::none, gain, loop};
    };
    const float shore = std::clamp((95.F - length(sound.listener - Vec3{237,37,348})) / 58.F,
                                   0.F, 1.F) * (inside ? .42F : 1.F);
    add(birch_demo::kValleySurfLoop, shore * (.34F + .47F * weather.overcast), sound.listener);
    add(birch_demo::kGullrockGullsLoop, shore * (.32F - .21F * weather.rain_at(sound.listener)),
        sound.listener + Vec3{-3,3,-1});
    const Vec3 bell = bell_waypoints().back() + Vec3{0, 3.F, 0};
    if (lengthSquared(sound.listener - bell) < 145.F * 145.F)
        add(winterBellLoop, winter_toll(weather) * (inside ? .52F : .92F), bell);
}

} // namespace dangerous_cavern::brook
