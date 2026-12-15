// Offline comparison using the current BitTitan sound assets and Birch mixer.
#include "birch/audio.hpp"

#include <array>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {
using namespace birch;
enum Cue : GameSoundId { ar = 1, smg, incoming, boot, armor, strike };
constexpr unsigned pairs = 10, pairTicks = 150;

void trial(const std::filesystem::path &assets, const std::filesystem::path &out, char take,
           bool busy, bool layered, bool click) {
    const std::array bank{GameSoundAsset{ar, assets / "ar.wav"}, GameSoundAsset{smg, assets / "smg.wav"},
                          GameSoundAsset{incoming, assets / "incoming.wav", 105.F},
                          GameSoundAsset{boot, assets / "boot.wav"}, GameSoundAsset{armor, assets / "armor.wav"},
                          GameSoundAsset{strike, out / "strike.wav"}};
    AudioMixer mix(assets, {}, click ? out / "click.wav" : assets / "confirm.wav", {}, {}, bank);
    const auto label = std::string(1, take) + (busy ? "-busy" : "-quiet");
    std::ofstream pcm(out / (label + ".f32"), std::ios::binary);
    std::ofstream answers(out / (label + "-answers.csv"));
    answers << "pair,confirmed\n";
    unsigned events = 0;
    unsigned seed = 60163U + (take - 'A') * 1241U + (busy ? 7919U : 0U);
    unsigned hitSide = 0;
    for (unsigned t = 0; t < pairs * pairTicks + 90; ++t) {
        mix.publish({.session = 1, .tick = t, .forward = {0, 0, -1}},
                    {.master = .75F, .effects = .67F, .ambience = 0});
        auto emit = [&](GameSoundId cue, float strength, Vec3 at = {}) {
            if (!mix.enqueue({.session = 1, .tick = t, .position = at,
                              .cue = cue ? SoundCue::none : SoundCue::hitConfirm,
                              .strength = strength, .gameCue = cue}))
                throw std::runtime_error("event enqueue failed");
            ++events;
        };
        if (t < pairs * pairTicks) {
            const unsigned beat = t % pairTicks;
            if (beat == 0) {
                seed = seed * 1664525U + 1013904223U;
                hitSide = (seed >> 31) & 1U;
                answers << (1 + t / pairTicks) << ',' << (1 + hitSide) << '\n';
            }
            if (beat == 24 || beat == 78) {
                const bool fast = (t / pairTicks) % 2 != 0;
                emit(fast ? smg : ar, fast ? .57F : .74F);
                if (layered) emit(strike, .22F);
                if ((beat == 78) == (hitSide != 0)) emit(0, .71F);
            }
            if (busy) {
                if (beat == 18 || beat == 68 || beat == 93) emit(incoming, .73F, {28, 0, -6});
                if (beat == 49 || beat == 118) emit(incoming, .73F, {-32, 0, -8});
                if (beat == 7 || beat == 61 || beat == 113) emit(boot, .34F);
                if (beat == 37) emit(armor, .63F);
            }
        } else {
            const auto offset = t - pairs * pairTicks;
            // Six SMG shots separated by four ticks, with a hit on the last three.
            if (offset < 24 && offset % 4 == 0) {
                emit(smg, .57F);
                if (layered) emit(strike, .22F);
                if (offset >= 12) emit(0, .71F);
            }
        }
        std::array<float, (kAudioRate / 60) * kAudioChannels> frames{};
        mix.render(frames);
        pcm.write(reinterpret_cast<const char *>(frames.data()), sizeof(frames));
    }
    pcm.close();
    answers.close();
    const auto d = mix.diagnostics();
    std::cout << label << " events " << d.mixedEvents << " clips " << d.clipping << " drops "
              << d.voiceDrops + d.queueDrops << " stale " << d.staleEvents << '\n';
    if (!pcm || !answers || d.mixedEvents != events || d.clipping || d.voiceDrops || d.queueDrops || d.staleEvents)
        throw std::runtime_error("offline cue comparison failed");
}
} // namespace

int main(int argc, char **argv) {
    if (argc != 3) return 2;
    const auto assets = std::filesystem::absolute(argv[1]);
    const auto out = std::filesystem::absolute(argv[2]);
    try {
        for (const bool busy : {false, true}) {
            trial(assets, out, 'A', busy, false, false);
            trial(assets, out, 'B', busy, true, false);
            trial(assets, out, 'C', busy, true, true);
            trial(assets, out, 'D', busy, false, true);
        }
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
