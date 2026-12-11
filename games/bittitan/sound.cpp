#include "sound.hpp"
#include "game.hpp"

#include <algorithm>
#include <iostream>

namespace bittitan {
using birch::SoundCue;
Sound::Sound(const std::filesystem::path &assets, bool playback)
    : mixer_(assets, {}, assets / "confirm.wav",
             std::array{birch::AudioActionAsset{SoundCue::gameAction1, assets / "discharge.wav"},
                        birch::AudioActionAsset{SoundCue::gameAction2, assets / "rupture.wav"},
                        birch::AudioActionAsset{SoundCue::gameAction3, assets / "sniper.wav"}}) {
    if (playback) {
        device_ = birch::open_audio_device(mixer_);
        if (!device_)
            std::cerr << "Audio output unavailable. Continuing silently.\n";
    }
}

void Sound::step(const Game &game, bool paused) {
    const auto tick = static_cast<std::uint64_t>(game.tick());
    birch::SoundSnapshot snapshot{
        .session = session_,
        .tick = tick,
        .listener = game.player().feet,
        .forward = {std::sin(game.player().yaw), 0, -std::cos(game.player().yaw)},
        .paused = paused};
    snapshot.count = 2;
    for (int i = 0; i < 2; ++i)
        snapshot.sources[i] = {static_cast<std::uint64_t>(1 + i),
                               {i ? 23.F : -23.F, -2, snapshot.listener.z},
                               SoundCue::shore,
                               .42F};
    mixer_.publish(snapshot, levels);
    if (paused)
        return;
    const auto emit = [&](SoundCue cue, float strength, std::optional<Vec3> source = {}) {
        mixer_.enqueue({.session = session_,
                        .tick = tick,
                        .position = source.value_or(snapshot.listener),
                        .cue = cue,
                        .strength = strength});
    };
    const auto &events = game.sounds();
    if (events.primary || events.ability) {
        constexpr std::array<float, 6> punch{.74F, .57F, .88F, .84F, .88F, 1.F};
        const bool sniper = game.player().chassis == Chassis::pilot && game.player().selected == 2;
        emit(sniper ? SoundCue::gameAction3 : SoundCue::gameAction1,
             game.player().chassis == Chassis::pilot ? punch[game.player().selected]
                                                     : (events.ability ? 1.F : .78F));
    }
    if (events.blast)
        emit(SoundCue::gameAction2, .82F);
    if (events.footfall || events.hurt)
        emit(SoundCue::landing, events.hurt ? .92F : .30F);
    if (events.incoming)
        emit(SoundCue::gameAction1, .62F, events.hostilePort);
    if (events.hit)
        emit(SoundCue::hitConfirm, .75F);
    if (events.reload || events.advance)
        emit(SoundCue::ui, .55F);
}

bool Sound::check() {
    mixer_.publish({.session = session_}, {});
    std::array<float, 2048> pcm{};
    for (const auto cue : {SoundCue::gameAction1, SoundCue::gameAction2, SoundCue::gameAction3,
                           SoundCue::hitConfirm}) {
        const auto before = mixer_.diagnostics().mixedEvents;
        if (!mixer_.enqueue({.session = session_, .cue = cue}))
            return false;
        mixer_.render(pcm);
        if (mixer_.diagnostics().mixedEvents != before + 1 ||
            std::ranges::none_of(pcm, [](float sample) { return std::abs(sample) > .001F; }))
            return false;
        // Finish this clip so another cue cannot satisfy the next signal check.
        for (int block = 0; block < 32; ++block)
            mixer_.render(pcm);
    }
    std::cout << "PASS four bundled audio cues decoded and mixed offline\n";
    return true;
}
} // namespace bittitan
