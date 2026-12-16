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
    scoreChime,
    ar2,
    ar3,
    smg2,
    smg3,
    lmg2,
    lmg3,
    boot2,
    boot3,
    tread,
    tread2,
    tread3,
    lurch,
    boom
};
constexpr std::array names{"ar",    "smg",     "sniper",  "lmg",      "dmr",     "rocket", "wisp",
                           "rivet", "bastion", "kestrel", "incoming", "rupture", "armor",  "stomp",
                           "boot",  "pulse",   "reload",  "advance",  "winch",   "score",  "ar2",
                           "ar3",   "smg2",    "smg3",    "lmg2",     "lmg3",    "boot2",  "boot3",
                           "tread", "tread2",  "tread3",  "lurch",    "boom"};
static_assert(names.size() == boom && names.size() <= birch::kMaxGameSoundCues);
struct Footsteps {
    std::array<Cue, 3> variants;
    float gain;

    Cue at(unsigned step) const {
        // Vary paired strides without playing the same contact twice in a row.
        constexpr std::array order{0, 1, 2, 0, 2, 1, 0, 2};
        return variants[order[step % order.size()]];
    }
};
constexpr Footsteps boots{{boot, boot2, boot3}, .17F}, treads{{tread, tread2, tread3}, .21F};
struct PilotShotSound {
    std::array<Cue, 3> variants;
    float gain;
};
constexpr std::array<PilotShotSound, pilotSlots> pilotShots{{
    {{ar, ar2, ar3}, 1.11F},
    {{smg, smg2, smg3}, 1.06F},
    {{sniper, sniper, sniper}, 1.25F},
    {{lmg, lmg2, lmg3}, 1.15F},
    {{dmr, dmr, dmr}, 1.15F},
    {{rocket, rocket, rocket}, 1.22F},
}};
constexpr float hitGain = .71F;
auto clips(const std::filesystem::path &assets) {
    std::array<birch::GameSoundAsset, names.size()> bank;
    for (GameSoundId id = 1; id <= bank.size(); ++id)
        bank[id - 1] = {id, assets / (std::string(names[id - 1]) + ".wav"),
                        id == incoming ? 105.F : 0.F};
    return bank;
}

// Wind, leaves, industrial hum, turbine and a gritty skid. Generate once
// at load, leaving only loop levels for the fixed step and the mixer.
std::vector<birch::AudioLoopAsset> ambience() {
    constexpr int frames = birch::kAudioRate * 6;
    std::vector<birch::AudioLoopAsset> loops;
    for (birch::SoundLoopId id = 1; id <= 5; ++id) {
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
            if (id == 5) {
                const float grit = .68F + .18F * std::sin(228 * t) + .14F * std::sin(510 * t);
                pcm = ((rustle - wind) * .78F + wind * 1.7F) * grit * fade;
            }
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
        loop(1, .43F + .34F * wet);
        loop(3, .28F + .32F * wet);
        if (p.feet.x > 400.F)
            loop(2, .33F);
    } else
        loop(3, .43F);
    if (p.chassis == Chassis::aircraft)
        loop(4, p.flight.grounded ? .26F : .91F);
    if (p.jetTicks && p.armor > 0)
        loop(4, 1.F);
    if (p.traversal.sliding && p.armor > 0) {
        const float speed = std::hypot(p.velocity.x, p.velocity.z);
        loop(5, std::clamp(speed / 19.F, .35F, 1.F));
    }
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
        const bool jet = p.chassis == Chassis::aircraft;
        const auto duration = jet ? Lurch::boomTicks : Lurch::dashTicks;
        if (p.lurch.active && static_cast<unsigned>(duration - p.lurch.active) < elapsed)
            emit(jet ? boom : lurch, jet ? .89F : .73F);
        if (p.flareTicks && static_cast<unsigned>(Player::flareDuration - p.flareTicks) < elapsed)
            emit(pulse, .76F);
        if (game.sounds().footfall) {
            const auto &steps = p.chassis == Chassis::pilot ? boots : treads;
            // A walker can plant a foot just to turn in place.
            const float pace =
                std::min(1.F, std::hypot(p.velocity.x, p.velocity.z) / frame(p.chassis).speed);
            emit(steps.at(footstepIndex_++), steps.gain * std::lerp(.55F, 1.F, pace));
        }
        if (p.hook.latchTick > 0 && tick - p.hook.latchTick < elapsed)
            emit(winch, .76F);
        if (p.chassis == Chassis::pilot && p.armor > 0) {
            if (p.traversal.sliding && !sliding_)
                emit(tread2, .26F);
            if (p.jetTicks && !jetting_)
                emit(lurch, .30F);
        }
        sliding_ = p.traversal.sliding;
        jetting_ = p.jetTicks != 0;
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
        constexpr std::array cannons{wisp, rivet, bastion, kestrel};
        if (pilot) {
            const auto &shot = pilotShots[p.selected];
            emit(shot.variants[shotIndex_++ % shot.variants.size()], shot.gain);
        } else
            emit(cannons[static_cast<size_t>(p.chassis)], .79F);
    }
    if (events.ability)
        emit(p.chassis == Chassis::aircraft ? rocket : pulse, .85F);
    if (events.blast)
        emit(rupture, .73F);
    if (events.hurt)
        emit(armor, .63F);
    if (events.incoming)
        emit(incoming, .73F, events.hostilePort);
    // The published count selects the fresh prefix of the newest-first owner
    // history. Queue in contact order and retain each authoritative tick.
    for (unsigned hit = events.hit; hit > 0; --hit)
        emit(0, hitGain, {}, static_cast<std::uint64_t>(p.hits.ticks[hit - 1]));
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
    // Check the contact on its own at normal game levels. Ringing or a long
    // tail is particularly conspicuous when the next sprint step arrives.
    for (const auto &steps : {boots, treads}) {
        mixer_.publish({.session = ++session_}, levels);
        for (int i = 0; i < 8; ++i)
            mixer_.render(pcm);
        for (unsigned i = 0; i < 3; ++i) {
            mixer_.enqueue({.session = session_, .strength = steps.gain, .gameCue = steps.at(i)});
            float peak = 0, energy = 0, tail = 0;
            for (int block = 0; block < 12; ++block) {
                mixer_.render(pcm);
                for (float sample : pcm) {
                    peak = std::max(peak, std::abs(sample));
                    energy += sample * sample;
                    if (block >= 4)
                        tail += sample * sample;
                }
            }
            if (peak < .01F || peak > .055F || tail > .04F * energy)
                return false;
        }
    }
    std::cout << "PASS quiet pilot and Titan footsteps, three short variants each\n";
    // Stress the overlapping tails at full effects and master volume. Use each
    // slot's real cadence and include a simultaneous confirmation on every shot.
    std::array<float, birch::kAudioRate * birch::kAudioChannels / 60> tickPcm{};
    float peak = 0;
    for (int slot = 0; slot < pilotSlots; ++slot) {
        const auto &gun = pilot_gun(slot);
        const auto &shot = pilotShots[slot];
        mixer_.publish({.session = ++session_}, {.master = 1, .effects = 1});
        for (int t = 0; t < 20; ++t)
            mixer_.render(tickPcm);
        for (int i = 0; i < gun.magazine; ++i) {
            mixer_.enqueue({.session = session_,
                            .strength = shot.gain,
                            .gameCue = shot.variants[i % shot.variants.size()]});
            mixer_.enqueue({.session = session_, .cue = SoundCue::hitConfirm, .strength = hitGain});
            for (int t = 0; t < gun.shot.cooldownTicks; ++t) {
                mixer_.render(tickPcm);
                for (float sample : tickPcm)
                    peak = std::max(peak, std::abs(sample));
            }
        }
    }
    const auto stats = mixer_.diagnostics();
    if (stats.clipping || stats.voiceDrops || stats.queueDrops || peak < .7F)
        return false;
    std::cout << "PASS full-volume pilot magazines with hit confirmations, peak " << peak << "\n";
    for (birch::SoundLoopId id = 1; id <= 5; ++id) {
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
              << " one-shots and five loops mixed offline\n";
    return mixer_.diagnostics().clipping == 0;
}
} // namespace bittitan
