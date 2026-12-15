#include "sound.hpp"
#include "arena.hpp"
#include "game.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <numbers>

namespace bittitan {
using birch::SoundCue;
namespace {
using birch::GameSoundId;
enum Cue : GameSoundId {
    ar = 1,
    smg,
    sniper,
    lmg,
    dmr,
    rocket,
    wisp,
    rivet,
    bastion,
    kestrel,
    incoming,
    rupture,
    armor,
    stomp,
    boot,
    pulse,
    reload,
    advance,
    winch,
    scoreChime
};
constexpr std::array names{"ar",    "smg",     "sniper",  "lmg",      "dmr",     "rocket", "wisp",
                           "rivet", "bastion", "kestrel", "incoming", "rupture", "armor",  "stomp",
                           "boot",  "pulse",   "reload",  "advance",  "winch",   "score"};
static_assert(names.size() == scoreChime);
auto clips(const std::filesystem::path &assets) {
    std::array<birch::GameSoundAsset, names.size()> bank;
    for (GameSoundId id = 1; id <= bank.size(); ++id)
        bank[id - 1] = {id, assets / (std::string(names[id - 1]) + ".wav"),
                        id == incoming ? 105.F : 0.F};
    return bank;
}

// Filtered wind, leaf rustle, industrial hum and a flight turbine. Generate once
// at load, leaving only loop levels for the fixed step and the mixer.
std::vector<birch::AudioLoopAsset> ambience() {
    constexpr int frames = birch::kAudioRate * 6;
    std::vector<birch::AudioLoopAsset> loops;
    for (birch::SoundLoopId id = 1; id <= 4; ++id) {
        auto &track = loops.emplace_back();
        track.id = id;
        track.range = 12;
        track.pcm.resize(frames);
        unsigned rng = 781U * id;
        float wind = 0, rustle = 0;
        for (int i = 0; i < frames; ++i) {
            rng = rng * 1664525U + 1013904223U;
            const float sample = (rng >> 8) / 8388608.F - 1;
            wind += .019F * (sample - wind);
            rustle += .27F * (sample - rustle);
            const float t = 2 * std::numbers::pi_v<float> * i / frames;
            const float swell = .68F + .18F * std::sin(2 * t) + .13F * std::sin(5 * t);
            const float fade = std::min({1.F, i / 2400.F, (frames - i) / 2400.F});
            float pcm = wind * fade;
            if (id == 1)
                pcm += .028F * std::sin(t * 972 + 13 * std::sin(t * 4));
            if (id == 2)
                pcm += rustle * .32F * fade;
            if (id == 3)
                pcm += .103F * std::sin(t * 360) + .027F * std::sin(t * 726);
            if (id == 4)
                pcm += .21F * std::sin(t * 488) + .067F * std::sin(t * 2630 + 7 * std::sin(t * 5));
            track.pcm[i] = std::clamp(swell * pcm, -1.F, 1.F);
        }
    }
    return loops;
}
} // namespace
Sound::Sound(const std::filesystem::path &assets, bool playback)
    : mixer_(assets, ambience(), assets / "confirm.wav", {}, {}, clips(assets)) {
    if (playback) {
        device_ = birch::open_audio_device(mixer_);
        if (!device_)
            std::cerr << "Audio output unavailable. Continuing silently.\n";
    }
}

void Sound::step(const Game &game, bool paused) {
    const auto tick = static_cast<std::uint64_t>(game.tick());
    const auto &p = game.player();
    birch::SoundSnapshot snapshot{.session = session_,
                                  .tick = tick,
                                  .listener = p.feet,
                                  .forward = {std::sin(p.yaw), 0, -std::cos(p.yaw)},
                                  .paused = paused};
    auto loop = [&](birch::SoundLoopId id, float strength) {
        snapshot.sources[snapshot.count++] = {id, p.feet, SoundCue::none, strength, id};
    };
    if (game.basin()) {
        const auto wet = Arena::wetness(p.feet.x, p.feet.z);
        loop(1, .86F - .68F * wet);
        loop(2, .81F * wet);
    } else
        loop(3, .43F);
    if (p.chassis == Chassis::aircraft)
        loop(4, p.flight.grounded ? .26F : .91F);
    if (p.jetTicks && p.armor > 0)
        loop(4, 1.F);
    mixer_.publish(snapshot, levels);
    if (paused)
        return;
    const auto emit = [&](GameSoundId cue, float strength, std::optional<Vec3> source = {},
                          std::optional<std::uint64_t> contact = {}) {
        mixer_.enqueue({.session = session_,
                        .tick = contact.value_or(tick),
                        .position = source.value_or(p.feet),
                        .cue = cue ? SoundCue::none : SoundCue::hitConfirm,
                        .strength = strength,
                        .gameCue = cue});
    };
    // A render frame can drain several network snapshots. Cross each
    // destruction cue once even if the initial snapshot was skipped.
    const auto elapsed =
        tick > previousTick_ ? std::min<std::uint64_t>(tick - previousTick_, 8) : 1;
    if (tick != previousTick_) {
        if (p.hook.cooldown > 0 &&
            static_cast<unsigned>(Hook::recharge - p.hook.cooldown) < elapsed)
            emit(winch, .76F);
        const auto award = p.awards.front();
        if (award.points && tick - award.tick < elapsed)
            emit(scoreChime, award.points == 1 ? .48F : .79F);
    }
    previousTick_ = tick;
    for (const auto &death : game.deaths()) {
        const float gain = std::clamp(1.F - length(death.feet - p.feet) / 135.F, 0.F, 1.F);
        if (gain <= 0)
            continue;
        if (death.age < elapsed)
            emit(death.explosion ? rupture : armor, gain);
        if (!death.explosion)
            for (auto at : {18U, 31U, 42U, 48U})
                if (death.age >= at && death.age - at < elapsed)
                    emit(at == 31 ? stomp : armor, gain * (at == 31 ? .8F : .43F));
    }
    const auto &events = game.sounds();
    const bool pilot = p.chassis == Chassis::pilot;
    if (events.primary) {
        constexpr std::array guns{ar, smg, sniper, lmg, dmr, rocket};
        constexpr std::array cannons{wisp, rivet, bastion, kestrel};
        constexpr std::array punch{.74F, .57F, .95F, .74F, .88F, .97F};
        emit(pilot ? guns[p.selected] : cannons[static_cast<size_t>(p.chassis)],
             pilot ? punch[p.selected] : .79F);
    }
    if (events.ability)
        emit(pulse, .85F);
    if (events.blast)
        emit(rupture, .73F);
    if (events.footfall)
        emit(pilot ? boot : stomp, pilot ? .34F : .46F);
    if (events.hurt)
        emit(armor, .63F);
    if (events.incoming)
        emit(incoming, .73F, events.hostilePort);
    // The published count selects the fresh prefix of the newest-first owner
    // history. Queue in contact order and retain each authoritative tick.
    for (unsigned hit = events.hit; hit > 0; --hit)
        emit(0, .71F, {}, static_cast<std::uint64_t>(p.hits.ticks[hit - 1]));
    if (events.reload)
        emit(reload, .65F);
    if (events.advance)
        emit(advance, .55F);
}

bool Sound::check() {
    mixer_.publish({.session = session_}, {});
    std::array<float, 2048> pcm{};
    for (GameSoundId id = 0; id <= names.size(); ++id) {
        const auto before = mixer_.diagnostics().mixedEvents;
        if (!mixer_.enqueue({.session = session_,
                             .cue = id ? SoundCue::none : SoundCue::hitConfirm,
                             .gameCue = id}))
            return false;
        mixer_.render(pcm);
        if (mixer_.diagnostics().mixedEvents != before + 1 ||
            std::ranges::none_of(pcm, [](float sample) { return std::abs(sample) > .001F; }))
            return false;
        for (int block = 0; block < 52; ++block)
            mixer_.render(pcm);
    }
    for (birch::SoundLoopId id = 1; id <= 4; ++id) {
        birch::SoundSnapshot snapshot{.session = ++session_};
        snapshot.sources[0] = {id, {}, SoundCue::none, 1.F, id};
        snapshot.count = 1;
        mixer_.publish(snapshot, {});
        for (int block = 0; block < 12; ++block)
            mixer_.render(pcm);
        if (std::ranges::none_of(pcm, [](float sample) { return std::abs(sample) > .001F; }))
            return false;
    }
    std::cout << "PASS " << names.size() + 1
              << " one-shots and four ambience loops mixed offline\n";
    return mixer_.diagnostics().clipping == 0;
}
} // namespace bittitan
