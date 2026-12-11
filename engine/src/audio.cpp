#include "birch/audio.hpp"

#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>
#include <fstream>
#include <numbers>
#include <utility>

namespace birch {
namespace {
constexpr auto tau = 2.F * std::numbers::pi_v<float>;
constexpr std::size_t ambienceVoices = kWorldSoundSources;
constexpr std::array names{"none", "wood", "gravel", "grass", "wet", "landing", "splash",
                           "creek", "drop", "shore", "loon", "ui", "dirt", "hit-confirm",
                           "game-action-1", "game-action-2", "game-action-3", "hit-critical"};
static_assert(names.size() == static_cast<std::size_t>(SoundCue::count));

std::size_t index(SoundCue cue) { return static_cast<std::size_t>(cue); }

struct ContactDefinition {
    SoundCue cue;
    float seconds, bodyHz, texture, gain;
};

constexpr std::array contacts{
    ContactDefinition{SoundCue::wood, .19F, 171.F, .34F, .54F},
    ContactDefinition{SoundCue::gravel, .24F, 238.F, .85F, .46F},
    ContactDefinition{SoundCue::dirt, .24F, 238.F, .85F, .46F},
    ContactDefinition{SoundCue::grass, .23F, 104.F, .72F, .39F},
    ContactDefinition{SoundCue::wet, .27F, 290.F, .59F, .41F},
    ContactDefinition{SoundCue::landing, .23F, 86.F, .5F, .48F},
    ContactDefinition{SoundCue::splash, .44F, 370.F, .77F, .43F},
    ContactDefinition{SoundCue::ui, .086F, 650.F, .04F, .24F},
};

float noise(std::uint32_t &seed) {
    seed ^= seed << 13U;
    seed ^= seed >> 17U;
    seed ^= seed << 5U;
    return static_cast<float>(seed >> 8U) / 8388608.F - 1.F;
}

std::vector<float> contact_pcm(const ContactDefinition &def, std::size_t variant) {
    const auto count = static_cast<std::size_t>(def.seconds * kAudioRate);
    std::vector<float> data(count);
    const bool dirt = def.cue == SoundCue::dirt;
    const auto textureSeed = dirt ? SoundCue::gravel : def.cue;
    auto seed = 196613U + static_cast<std::uint32_t>(variant * 7417U + index(textureSeed) * 40811U);
    const float pitch = def.bodyHz * (1.F + noise(seed) * .115F);
    const float tail = def.seconds * (.15F + noise(seed) * .020F);
    const float offset = .037F + .009F * noise(seed);
    float low = 0.F;
    for (std::size_t i = 0; i < count; ++i) {
        const auto t = static_cast<float>(i) / kAudioRate;
        const float raw = noise(seed);
        low += (raw - low) * (def.cue == SoundCue::grass ? .14F : .32F);
        const float body = std::sin(tau * (pitch * t - pitch * .75F * t * t));
        const float second = t > offset ? .34F * std::exp(-(t - offset) / (tail * .70F)) : 0.F;
        const float attack = std::min(1.F, t / (dirt ? .005F : .004F));
        const float end = std::clamp((def.seconds - t) / .03F, 0.F, 1.F);
        const float envelope = std::exp(-t / tail);
        const float texture = def.cue == SoundCue::grass ? low :
                              dirt ? raw * .33F + low * .67F : raw * .43F + low * .57F;
        data[i] = def.gain * attack * end *
                  ((envelope + second) * texture * def.texture +
                   envelope * body * (1.F - def.texture) * .72F);
    }
    return data;
}

std::vector<float> water_pcm(SoundCue cue) {
    // Two seconds of matching ends crossfaded offline. The callback only
    // advances a cursor through the already prepared seamless data.
    constexpr auto duration = 6U * kAudioRate;
    constexpr auto overlap = 2U * kAudioRate;
    std::vector<float> raw(duration + overlap);
    std::uint32_t seed = 53197U + static_cast<std::uint32_t>(index(cue) * 412U);
    float low = 0.F, deep = 0.F;
    std::uint32_t bubbleSeed = 783671U;
    const bool drop = cue == SoundCue::drop;
    float bubbleAt = 0.F, nextBubble = .06F;
    float bubbleLength = 0.F, bubblePitch = 0.F, bubbleGain = 0.F;
    for (std::size_t i = 0; i < raw.size(); ++i) {
        const auto t = static_cast<float>(i) / kAudioRate;
        const float n = noise(seed);
        deep += (n - deep) * .018F;
        low += (n - low) * .24F;
        if (cue == SoundCue::shore) {
            const float wave = .5F + .5F * std::sin(tau * (.62F * t + .06F * std::sin(tau * .19F * t)));
            raw[i] = (deep * .75F + low * .38F) * (.08F + .72F * wave * wave);
        } else {
            // Water hits are discrete. A drop produces more of them, while
            // the gaps between them keep even a drop from becoming a wash.
            if (t >= nextBubble) {
                bubbleAt = t;
                bubbleLength = .045F + .018F * noise(bubbleSeed);
                bubblePitch = 980.F + 430.F * noise(bubbleSeed);
                bubbleGain = (drop ? .105F : .082F) + .031F * noise(bubbleSeed);
                nextBubble = t + (drop ? .115F : .29F) +
                             (drop ? .041F : .145F) * noise(bubbleSeed);
            }
            const float age = t - bubbleAt;
            float burble = 0.F;
            if (age < bubbleLength) {
                const float progress = age / bubbleLength;
                const float envelope = std::min(1.F, progress * 10.F) *
                                       (1.F - progress) * (1.F - progress);
                const float phase = tau * bubblePitch * age * (1.F - .35F * progress);
                const float ripple = .77F * std::sin(phase) + .17F * std::sin(phase * 1.49F);
                burble = bubbleGain * envelope * (ripple + .22F * low * (1.F - progress));
            }
            raw[i] = burble;
        }
    }
    for (std::size_t i = 0; i < overlap; ++i)
        raw[i] = std::lerp(raw[duration + i], raw[i], static_cast<float>(i) / overlap);
    raw.resize(duration);
    return raw;
}

std::uint16_t u16(const unsigned char *p) {
    return static_cast<std::uint16_t>(p[0] | (std::uint16_t{p[1]} << 8U));
}

std::uint32_t u32(const unsigned char *p) { return u16(p) | (std::uint32_t{u16(p + 2)} << 16U); }

std::vector<float> read_mono_wav(const std::filesystem::path &path) {
    constexpr std::uint32_t riff = 0x46464952, wave = 0x45564157, format = 0x20746d66,
                            pcm = 0x61746164;
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    const auto end = in.tellg();
    if (end < 44 || end > 10 * kAudioRate * 2 + 1024)
        return {};
    const auto length = static_cast<std::size_t>(end);
    std::vector<unsigned char> bytes(length);
    in.seekg(0);
    if (!in.read(reinterpret_cast<char *>(bytes.data()), static_cast<std::streamsize>(length)) ||
        u32(bytes.data()) != riff || u32(bytes.data() + 8) != wave)
        return {};
    bool valid = false;
    for (std::size_t at = 12; at + 8 <= length;) {
        const auto kind = u32(bytes.data() + at);
        const std::size_t size = u32(bytes.data() + at + 4);
        at += 8;
        if (size > length - at)
            return {};
        const auto *sample = bytes.data() + at;
        if (kind == format && size >= 16)
            valid = u16(sample) == 1 && u16(sample + 2) == 1 && u32(sample + 4) == kAudioRate &&
                    u16(sample + 14) == 16;
        if (kind == pcm && valid && size > 1) {
            std::vector<float> result(size / 2);
            for (std::size_t i = 0; i < result.size(); ++i)
                result[i] = static_cast<float>(std::bit_cast<std::int16_t>(u16(sample + 2 * i))) /
                            32768.F;
            return result;
        }
        at += size + (size & 1U);
    }
    return {};
}
} // namespace

const char *sound_cue_name(SoundCue cue) noexcept {
    return index(cue) < names.size() ? names[index(cue)] : "unknown";
}

StereoGain audio_spatial_gains(Vec3 listener, Vec3 forward, Vec3 source, float range) {
    const auto delta = source - listener;
    const float azimuthDistance = std::hypot(delta.x, delta.z);
    const float heading = std::hypot(forward.x, forward.z);
    const float pan = azimuthDistance > .01F && heading > .001F
                          ? std::clamp((delta.x * forward.z - delta.z * forward.x) /
                                           (azimuthDistance * heading), -1.F, 1.F)
                          : 0.F;
    const float metres = length(delta);
    const float proximity = std::max(0.F, 1.F - metres / range);
    const float gain = proximity * proximity / (1.F + metres * .035F);
    // Equal-power, with a little crossfeed at the extremes for speakers.
    return {gain * std::sqrt(.5F - .42F * pan), gain * std::sqrt(.5F + .42F * pan)};
}

AudioMixer::AudioMixer(const std::filesystem::path &assetDirectory,
                       std::vector<AudioLoopAsset> loops,
                       const std::filesystem::path &hitConfirmation,
                       std::span<const AudioActionAsset> actions,
                       const std::filesystem::path &criticalConfirmation,
                       std::span<const GameSoundAsset> gameCues) {
    for (auto &loop : loops) {
        if (!loop.id || loop.id > loops_.size() || !std::isfinite(loop.range) ||
            loop.range <= 0.F || loop.pcm.size() < 2 || loop.pcm.size() > kAudioLoopMaxFrames)
            continue;
        auto &slot = loops_[loop.id - 1U];
        if (slot.id || !std::all_of(loop.pcm.begin(), loop.pcm.end(), [](float sample) {
                return std::isfinite(sample) && std::abs(sample) <= 1.F;
            }))
            continue;
        slot = std::move(loop);
    }
    for (const auto &def : contacts) {
        auto &bank = clips_[index(def.cue)];
        bank.count = def.cue == SoundCue::ui ? 1U : 8U;
        for (std::size_t i = 0; i < bank.count; ++i)
            bank.clips[i] = contact_pcm(def, i);
    }
    for (const auto cue : {SoundCue::creek, SoundCue::drop, SoundCue::shore}) {
        auto &bank = clips_[index(cue)];
        bank.clips.front() = water_pcm(cue);
        bank.count = 1;
    }
    auto &loon = clips_[index(SoundCue::loon)];
    loon.clips.front() = read_mono_wav(assetDirectory / "loon.wav");
    loon.count = loon.clips.front().empty() ? 0U : 1U;
    if (!hitConfirmation.empty()) {
        auto &hit = clips_[index(SoundCue::hitConfirm)];
        hit.clips.front() = read_mono_wav(hitConfirmation);
        hit.count = hit.clips.front().empty() ? 0U : 1U;
    }
    if (!criticalConfirmation.empty()) {
        auto &crit = clips_[index(SoundCue::hitCritical)];
        crit.clips.front() = read_mono_wav(criticalConfirmation);
        crit.count = crit.clips.front().empty() ? 0U : 1U;
    }
    for (const auto &action : actions) {
        if (!(action.slot >= SoundCue::gameAction1 && action.slot <= SoundCue::gameAction3) ||
            !std::isfinite(action.range) || action.range < 0.F)
            continue;
        auto &clip = clips_[index(action.slot)];
        if (clip.count == 0) {
            clip.clips.front() = read_mono_wav(action.wav);
            clip.count = clip.clips.front().empty() ? 0U : 1U;
            if (clip.count)
                actionRanges_[index(action.slot)] = action.range;
        }
    }
    // Bounded, immutable startup registration of typed game one-shot cues.
    for (const auto &cue : gameCues) {
        if (cue.id == 0 || cue.id > kMaxGameSoundCues ||
            !std::isfinite(cue.range) || cue.range < 0.F ||
            !std::isfinite(cue.gain) || cue.gain <= 0.F)
            continue;
        auto &slot = gameCues_[cue.id - 1U];
        if (slot.pcm.empty()) {
            slot.pcm = read_mono_wav(cue.wav);
            if (!slot.pcm.empty()) {
                slot.range = cue.range;
                slot.gain = cue.gain;
            }
        }
    }
}

bool AudioMixer::has_loon() const noexcept { return clips_[index(SoundCue::loon)].count != 0; }

std::size_t AudioMixer::decoded_bytes() const noexcept {
    std::size_t sum = 0;
    for (const auto &bank : clips_)
        for (const auto &data : bank.clips)
            sum += data.size() * sizeof(float);
    for (const auto &cue : gameCues_)
        sum += cue.pcm.size() * sizeof(float);
    for (const auto &loop : loops_)
        sum += loop.pcm.size() * sizeof(float);
    return sum;
}

void AudioMixer::publish(const SoundSnapshot &snapshot, AudioLevels levels) noexcept {
    controlSlots_[writing_] = {snapshot, levels};
    // Producer and consumer each own one slot. The third holds the latest
    // publication and changes hands atomically, so it never needs a mutex.
    writing_ = exchange_.exchange(writing_ | 4U, std::memory_order_acq_rel) & 3U;
}

bool AudioMixer::enqueue(const SoundEvent &event) noexcept {
    const auto at = write_.load(std::memory_order_relaxed);
    if (at - read_.load(std::memory_order_acquire) >= events_.size()) {
        ++queueDrops_;
        return false;
    }
    events_[at % events_.size()] = event;
    write_.store(at + 1, std::memory_order_release);
    return true;
}

void AudioMixer::set_loop(const SoundSource &source, const SoundSnapshot &world) noexcept {
    const std::vector<float> *pcm = nullptr;
    float range = 0.F;
    if (source.loop) {
        if (source.cue != SoundCue::none || source.loop > loops_.size() ||
            !std::isfinite(source.strength) || source.strength <= 0.F || source.strength > 1.F)
            return;
        const auto &loop = loops_[source.loop - 1U];
        if (!loop.id)
            return;
        pcm = &loop.pcm;
        range = loop.range;
    } else {
        if (source.cue != SoundCue::shore && source.cue != SoundCue::creek && source.cue != SoundCue::drop)
            return;
        pcm = &clips_[index(source.cue)].clips.front();
        range = source.cue == SoundCue::drop ? 5.5F
                : source.cue == SoundCue::creek ? 7.5F : 24.F;
    }
    const auto gain = audio_spatial_gains(world.listener, world.forward, source.position, range);
    const float scale = source.strength * current_.levels.ambience * (world.paused ? .27F : 1.F);
    if (gain.left + gain.right < .002F)
        return;
    const auto end = voices_.begin() + ambienceVoices;
    auto voice = std::find_if(voices_.begin(), end, [&](const auto &v) {
        return v.pcm == pcm && v.key == source.key && v.session == world.session;
    });
    if (voice == end) {
        voice = std::find_if(voices_.begin(), end, [](const auto &v) { return v.pcm == nullptr; });
        if (voice == end) {
            ++voiceDrops_;
            return;
        }
        *voice = {};
        voice->session = world.session;
        voice->key = source.key;
        voice->cue = source.cue;
        voice->pcm = pcm;
        voice->looping = true;
        voice->cursor = (frameClock_ + static_cast<std::size_t>(source.key) * 7963U) % pcm->size();
    }
    voice->targetLeft = gain.left * scale;
    voice->targetRight = gain.right * scale;
}

void AudioMixer::set_ambience(const SoundSnapshot &world) noexcept {
    for (std::size_t i = 0; i < ambienceVoices; ++i)
        voices_[i].targetLeft = voices_[i].targetRight = 0.F;
    if (world.session)
        for (std::size_t i = 0; i < std::min(world.count, world.sources.size()); ++i)
            set_loop(world.sources[i], world);
}

void AudioMixer::accept_controls() noexcept {
    if (!(exchange_.load(std::memory_order_acquire) & 4U))
        return;
    reading_ = exchange_.exchange(reading_, std::memory_order_acq_rel) & 3U;
    const auto &next = controlSlots_[reading_];
    if (next.world.session != current_.world.session)
        for (auto &voice : voices_)
            voice.targetLeft = voice.targetRight = 0.F;
    current_ = next;
    wetTarget_ = current_.world.submerged ? 1.F : 0.F;
    set_ambience(current_.world);
    for (std::size_t i = ambienceVoices; i < voices_.size(); ++i) {
        auto &voice = voices_[i];
        if (voice.pcm && voice.session == current_.world.session)
            update_effect(voice);
    }
}

void AudioMixer::update_effect(Voice &voice) noexcept {
    const bool ui = voice.gameCue == 0 && voice.cue == SoundCue::ui;
    float range = 0.F;
    float cueGain = 1.F;
    if (voice.gameCue != 0 && voice.gameCue <= kMaxGameSoundCues) {
        range = gameCues_[voice.gameCue - 1U].range;
        cueGain = gameCues_[voice.gameCue - 1U].gain;
    } else {
        range = voice.cue == SoundCue::loon ? 68.F : actionRanges_[index(voice.cue)];
    }
    const auto pan = range > 0.F
                         ? audio_spatial_gains(current_.world.listener, current_.world.forward,
                                               voice.origin, range)
                         : StereoGain{.707F, .707F};
    const float gain = voice.strength * cueGain * (ui ? .45F : current_.levels.effects) *
                       (current_.world.paused && !ui ? .30F : 1.F);
    voice.targetLeft = pan.left * gain;
    voice.targetRight = pan.right * gain;
}

void AudioMixer::play(const SoundEvent &event) noexcept {
    const bool ui = event.gameCue == 0 && event.cue == SoundCue::ui;
    if (!event.session || event.session != current_.world.session ||
        (current_.world.tick > event.tick && current_.world.tick - event.tick > 24) ||
        (current_.world.paused && !ui)) {
        ++staleEvents_;
        return;
    }
    if (event.gameCue != 0) {
        if (event.gameCue > kMaxGameSoundCues)
            return;
        const auto &registered = gameCues_[event.gameCue - 1U];
        if (registered.pcm.empty())
            return;
        const auto age = current_.world.tick > event.tick ? current_.world.tick - event.tick : 0;
        maxEventAgeTicks_.store(std::max(maxEventAgeTicks_.load(std::memory_order_relaxed),
                                         static_cast<std::uint32_t>(age)), std::memory_order_relaxed);
        const auto slot = std::find_if(voices_.begin() + ambienceVoices, voices_.end(),
                                       [](const auto &v) { return v.pcm == nullptr; });
        if (slot == voices_.end()) {
            ++voiceDrops_;
            return;
        }
        *slot = {.cue = SoundCue::none, .gameCue = event.gameCue, .pcm = &registered.pcm,
                 .session = event.session, .key = event.source, .origin = event.position,
                 .strength = event.strength};
        update_effect(*slot);
        lastMixedCue_.store(static_cast<std::uint32_t>(SoundCue::none), std::memory_order_relaxed);
        lastMixedGameCue_.store(event.gameCue, std::memory_order_relaxed);
        lastVariant_.store(0U, std::memory_order_relaxed);
        ++mixedEvents_;
        return;
    }
    if (event.cue == SoundCue::none || index(event.cue) >= clips_.size())
        return;
    const auto age = current_.world.tick > event.tick ? current_.world.tick - event.tick : 0;
    maxEventAgeTicks_.store(std::max(maxEventAgeTicks_.load(std::memory_order_relaxed),
                                     static_cast<std::uint32_t>(age)), std::memory_order_relaxed);
    auto cue = event.cue;
    if (cue == SoundCue::landing && event.surface == SoundCue::wet)
        cue = SoundCue::splash;
    if (cue == SoundCue::hitCritical && !clips_[index(cue)].count)
        cue = SoundCue::hitConfirm;
    const auto &bank = clips_[index(cue)];
    if (!bank.count)
        return;
    const bool local = cue != SoundCue::loon;
    if (!local && std::any_of(voices_.begin(), voices_.end(), [&](const auto &voice) {
            return voice.pcm && voice.cue == cue && voice.session == event.session;
        }))
        return;
    if (!local && lengthSquared(current_.world.listener - event.position) > 68.F * 68.F)
        return;
    const auto slot = std::find_if(voices_.begin() + ambienceVoices, voices_.end(),
                                   [](const auto &v) { return v.pcm == nullptr; });
    if (slot == voices_.end()) {
        ++voiceDrops_;
        return;
    }
    const auto variant = static_cast<std::uint8_t>((event.tick + event.order + event.tick / 7U) % bank.count);
    *slot = {.cue = cue, .pcm = &bank.clips[variant], .session = event.session, .key = event.source,
             .origin = event.position, .strength = event.strength};
    update_effect(*slot);
    if (cue == SoundCue::hitConfirm || cue == SoundCue::hitCritical) {
        // Its authored attack already has a tiny fade-in; don't round it off twice.
        slot->left = slot->targetLeft;
        slot->right = slot->targetRight;
    }
    lastMixedCue_.store(static_cast<std::uint32_t>(cue), std::memory_order_relaxed);
    lastMixedGameCue_.store(0U, std::memory_order_relaxed);
    lastVariant_.store(variant, std::memory_order_relaxed);
    ++mixedEvents_;
}

void AudioMixer::render(std::span<float> pcm) noexcept {
    const auto start = std::chrono::steady_clock::now();
    const auto frames = static_cast<std::uint32_t>(pcm.size() / kAudioChannels);
    if (!frames)
        return;
    auto read = read_.load(std::memory_order_relaxed);
    const auto write = write_.load(std::memory_order_acquire);
    accept_controls();
    while (read != write)
        play(events_[read++ % events_.size()]);
    read_.store(read, std::memory_order_release);

    const auto active = std::count_if(voices_.begin(), voices_.end(),
                                      [](const auto &v) { return v.pcm != nullptr; });
    mixedVoices_.store(static_cast<std::uint32_t>(active), std::memory_order_relaxed);
    std::uint32_t clipped = 0;
    constexpr float ramp = .00083F;
    const bool mono = current_.levels.mono;
    for (std::size_t i = 0; i < frames; ++i) {
        StereoGain world{}, dry{};
        for (auto &voice : voices_) {
            if (!voice.pcm)
                continue;
            const auto &samples = *voice.pcm;
            voice.left += (voice.targetLeft - voice.left) * (voice.looping ? ramp : .008F);
            voice.right += (voice.targetRight - voice.right) * (voice.looping ? ramp : .008F);
            auto &out = (voice.cue == SoundCue::ui || voice.cue == SoundCue::hitConfirm ||
                         voice.cue == SoundCue::hitCritical) ? dry : world;
            const float s = samples[voice.cursor++];
            out.left += s * voice.left;
            out.right += s * voice.right;
            if (voice.cursor == samples.size()) {
                voice.cursor = 0;
                if (!voice.looping)
                    voice.pcm = nullptr;
            }
            if (voice.targetLeft == 0.F && voice.targetRight == 0.F &&
                voice.left + voice.right < .00025F)
                voice.pcm = nullptr;
        }
        wet_ += (wetTarget_ - wet_) * .00030F;
        master_ += (current_.levels.master - master_) * ramp;
        submergedMemory_.left += (world.left - submergedMemory_.left) * .070F;
        submergedMemory_.right += (world.right - submergedMemory_.right) * .070F;
        const float l = master_ * (dry.left + std::lerp(world.left, .52F * submergedMemory_.left, wet_));
        const float r = master_ * (dry.right + std::lerp(world.right, .52F * submergedMemory_.right, wet_));
        const float mid = (l + r) * .5F;
        clipped += std::abs(l) > 1.F || std::abs(r) > 1.F;
        pcm[i * 2] = std::clamp(mono ? mid : l, -1.F, 1.F);
        pcm[i * 2 + 1] = std::clamp(mono ? mid : r, -1.F, 1.F);
    }
    frameClock_ += frames;
    clipping_.fetch_add(clipped, std::memory_order_relaxed);
    const auto usec = static_cast<std::uint32_t>(std::clamp<std::int64_t>(
        std::chrono::duration_cast<std::chrono::microseconds>(
            std::chrono::steady_clock::now() - start).count(), 0, 10000000));
    const auto used = std::uint64_t{usec} * kAudioRate;
    const auto budget = std::uint64_t{frames} * 1000000;
    if (used >= budget)
        ++deadlineMisses_;
    ++deadlineHistogram_[static_cast<std::size_t>(std::min(std::uint64_t{100}, used * 100U / budget))];
    worstMicros_.store(std::max(worstMicros_.load(std::memory_order_relaxed), usec), std::memory_order_relaxed);
    const auto low = minFrames_.load(std::memory_order_relaxed);
    minFrames_.store(low ? std::min(low, frames) : frames, std::memory_order_relaxed);
    maxFrames_.store(std::max(maxFrames_.load(std::memory_order_relaxed), frames), std::memory_order_relaxed);
    ++callbacks_;
}

AudioDiagnostics AudioMixer::diagnostics() const noexcept {
    AudioDiagnostics out{callbacks_.load(), minFrames_.load(), maxFrames_.load(), deadlineMisses_.load(),
                         clipping_.load(), queueDrops_.load(), staleEvents_.load(), voiceDrops_.load(),
                         mixedVoices_.load(), maxEventAgeTicks_.load(), worstMicros_.load(),
                         mixedEvents_.load(), static_cast<SoundCue>(lastMixedCue_.load()),
                         static_cast<GameSoundId>(lastMixedGameCue_.load()),
                         lastVariant_.load()};
    for (std::size_t i = 0; i < out.deadlineHistogram.size(); ++i)
        out.deadlineHistogram[i] = deadlineHistogram_[i].load(std::memory_order_relaxed);
    return out;
}
} // namespace birch
