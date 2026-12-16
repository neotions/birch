#pragma once
#include "birch/audio.hpp"
#include "game.hpp"
#include <algorithm>
#include <cmath>

namespace casino {
// One seamless four-bar electric piano vamp. Prepare it once, outside
// the mixer callback. Delayed notes wrap into the next loop.
inline std::vector<birch::AudioLoopAsset> lounge_music() {
    constexpr int beat = 28800, frames = 16 * beat;
    birch::AudioLoopAsset track{1, 16, std::vector<float>(frames)};
    auto note = [&](float start, int midi, float volume, float decay) {
        const auto at = static_cast<int>(start * beat);
        const float hz = 440.F * std::exp2((midi - 69) / 12.F);
        for (int i = 0; i < 2 * beat; ++i) {
            const float t = i / 48000.F, phase = t * hz * 6.2831853F;
            const float env =
                std::min({1.F, t * 125, (2 * beat - i) / 2400.F}) * std::exp(-t * decay);
            track.pcm[(at + i) % frames] +=
                volume * env * std::sin(phase + .49F * std::exp(-7 * t) * std::sin(2 * phase));
        }
    };
    constexpr int chords[][5] = {
        {38, 53, 57, 60, 64}, {43, 53, 59, 62, 69}, {36, 52, 55, 59, 62}, {45, 55, 60, 64, 71}};
    for (int bar = 0; bar < 4; ++bar) {
        const auto &chord = chords[bar];
        const float start = bar * 4.F;
        note(start, chord[0], .26F, 2.9F);
        note(start + 1.54F, chord[0] + 7, .18F, 3.7F);
        note(start + 2.55F, chord[0], .22F, 3.5F);
        note(start + 3.54F, chord[4] + (bar % 2) * 12, .083F, 5);
        for (int i = 1; i <= 4; ++i) {
            note(start + .025F * i, chord[i], .068F, 2.6F);
            note(start + 1.56F + .012F * i, chord[i], .048F, 4.1F);
        }
    }
    return {std::move(track)};
}
inline auto sounds(const std::filesystem::path &assets) {
    constexpr std::array names{"click", "reel",  "wheel", "card", "win",   "loss",
                               "push",  "stamp", "dice",  "bell", "swish", "thump"};
    static_assert(names.size() == static_cast<unsigned>(Cue::thump));
    std::array<birch::GameSoundAsset, names.size()> clips;
    for (birch::GameSoundId i = 1; i <= names.size(); ++i)
        clips[i - 1] = {i, assets / (std::string(names[i - 1]) + ".wav")};
    return clips;
}
} // namespace casino
