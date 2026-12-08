#include "hazardous_audio.hpp"
#include "birch/world_scene.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

namespace birch_demo {
namespace {

constexpr float tau = 2.F * std::numbers::pi_v<float>;
constexpr std::size_t loopFrames = 11U * birch::kAudioRate;
constexpr std::size_t seamFrames = birch::kAudioRate * 3U / 4U;

struct Random {
    std::uint32_t bits;

    [[nodiscard]] float unit() {
        bits ^= bits << 13U;
        bits ^= bits >> 17U;
        bits ^= bits << 5U;
        return static_cast<float>(bits >> 8U) / 16777216.F;
    }
    [[nodiscard]] float between(float lo, float hi) { return std::lerp(lo, hi, unit()); }
};

// Overlap the tail with the head, without a hard restart of the noise/filter state.
std::vector<float> loop_pcm(std::vector<float> raw) {
    for (std::size_t i = 0; i < seamFrames; ++i) {
        const float blend = static_cast<float>(i) / static_cast<float>(seamFrames);
        raw[i] = std::lerp(raw[loopFrames + i], raw[i], blend * blend * (3.F - 2.F * blend));
    }
    raw.resize(loopFrames);
    return raw;
}

std::vector<float> insects() {
    std::vector<float> raw(loopFrames + seamFrames);
    Random noise{0x8c72bd14U};
    float fast = 0.F, slow = 0.F;
    for (std::size_t i = 0; i < raw.size(); ++i) {
        const auto t = static_cast<float>(i) / static_cast<float>(birch::kAudioRate);
        const float n = noise.between(-1.F, 1.F);
        fast += (n - fast) * .38F;
        slow += (n - slow) * .20F;
        // A little low-level rustle between trills, not a wall of white noise.
        raw[i] = (fast - slow) * (.031F + .010F * std::sin(tau * .43F * t));
    }
    constexpr std::array pitches{2610.F, 3370.F, 3890.F};
    Random choices{0x40fe71b2U};
    for (std::size_t layer = 0; layer < pitches.size(); ++layer) {
        float start = .42F + static_cast<float>(layer) * .91F;
        while (start < 11.65F) {
            const float seconds = choices.between(.082F, .215F);
            const float hz = pitches[layer] * choices.between(.91F, 1.078F);
            const float strokes = choices.between(21.F, 43.F);
            const float gain = choices.between(.060F, .14F);
            const auto first = static_cast<std::size_t>(start * birch::kAudioRate);
            const auto end = std::min(raw.size(), first + static_cast<std::size_t>(seconds * birch::kAudioRate));
            for (std::size_t i = first; i < end; ++i) {
                const auto t = static_cast<float>(i - first) / static_cast<float>(birch::kAudioRate);
                const float fraction = t / seconds;
                const float envelope = std::clamp(std::min(fraction * 9.F, (1.F - fraction) * 4.F), 0.F, 1.F);
                const float gates = .18F + .82F * std::abs(std::sin(tau * .5F * strokes * t));
                const float phase = tau * hz * t * (1.F - .069F * fraction);
                raw[i] += gain * envelope * gates * (std::sin(phase) +
                          .24F * std::sin(phase * 1.93F) + .18F * noise.between(-1.F, 1.F));
            }
            start += seconds + choices.between(.19F, 1.34F);
        }
    }
    return loop_pcm(std::move(raw));
}

std::vector<float> frogs() {
    std::vector<float> raw(loopFrames + seamFrames);
    Random choices{0xe2fcab49U}, noise{0xf37d4530U};
    // Distinct groups of short calls with plenty of space between groups.
    constexpr std::array groups{.54F, 2.04F, 4.58F, 7.02F, 9.78F};
    for (const float onset : groups) {
        const float baseHz = choices.between(545.F, 1020.F);
        const unsigned calls = choices.unit() < .57F ? 2U : 3U;
        float start = onset;
        for (unsigned call = 0; call < calls; ++call) {
            const float hz = baseHz * choices.between(.89F, 1.09F);
            const float seconds = choices.between(.12F, .255F);
            const float gain = choices.between(.22F, .39F);
            const auto first = static_cast<std::size_t>(start * birch::kAudioRate);
            const auto end = std::min(raw.size(), first + static_cast<std::size_t>(seconds * birch::kAudioRate));
            float rasp = 0.F;
            for (std::size_t i = first; i < end; ++i) {
                const auto t = static_cast<float>(i - first) / static_cast<float>(birch::kAudioRate);
                const float fraction = t / seconds;
                const float shape = std::sin(std::numbers::pi_v<float> * fraction);
                const float envelope = shape * shape * (1.F - .48F * fraction);
                const float phase = tau * hz * t * (1.F + .32F * fraction - .26F * fraction * fraction);
                rasp += (noise.between(-1.F, 1.F) - rasp) * .19F;
                const float flutter = .77F + .23F * std::sin(tau * 54.F * t);
                raw[i] += gain * envelope * flutter * (.75F * std::sin(phase) +
                    .23F * std::sin(phase * 2.F) + .13F * std::sin(phase * 3.F) + .23F * rasp);
            }
            start += seconds + choices.between(.08F, .18F);
        }
    }
    return loop_pcm(std::move(raw));
}

// Original cave air and widely spaced damp stone ticks. Leave space for hits.
std::vector<float> cave() {
    std::vector<float> raw(loopFrames + seamFrames);
    Random noise{0x7b81778bU};
    float low = 0.F, deep = 0.F;
    for (std::size_t i = 0; i < raw.size(); ++i) {
        const auto t = static_cast<float>(i) / static_cast<float>(birch::kAudioRate);
        low += (noise.between(-1.F, 1.F) - low) * .026F;
        deep += (low - deep) * .003F;
        raw[i] = (low - deep) * (.115F + .045F * std::sin(tau * .24F * t));
    }
    for (const float start : std::array{.69F, 2.18F, 5.20F, 5.83F, 8.91F}) {
        const auto first = static_cast<std::size_t>(start * birch::kAudioRate);
        const auto pitch = noise.between(710.F, 1420.F);
        for (std::size_t j = 0; j < birch::kAudioRate / 5U; ++j) {
            const float t = static_cast<float>(j) / static_cast<float>(birch::kAudioRate);
            const float env = (1.F - std::exp(-850.F * t)) * std::exp(-34.F * t);
            const float phase = tau * (pitch * t - 320.F * t * t);
            raw[first + j] += env * (.13F * std::sin(phase) + .046F * std::sin(phase * 1.64F));
        }
    }
    return loop_pcm(std::move(raw));
}

} // namespace

void append_dangerous_ambience(birch::SoundSnapshot &sound) noexcept {
    using namespace birch;
    constexpr std::array anchors{Vec3{51.F, 45.F, 57.F}, Vec3{72.F, 22.F, 119.F},
                                 Vec3{112.F, 21.F, 148.F}, Vec3{190.F, 44.F, 191.F}};
    for (std::size_t i = 0; i < anchors.size() && sound.count < sound.sources.size(); ++i)
        sound.sources[sound.count++] = {2301U + i, anchors[i] * kWorldVoxelSize,
                                       SoundCue::none, .40F, kDangerousCaveLoop};
}

std::vector<birch::AudioLoopAsset> hazardous_audio_loops() {
    std::vector<birch::AudioLoopAsset> loops;
    loops.reserve(3);
    loops.push_back({kHazardousInsectsLoop, 43.F, insects()});
    loops.push_back({kHazardousFrogsLoop, 28.F, frogs()});
    loops.push_back({kDangerousCaveLoop, 26.F, cave()});
    return loops;
}

} // namespace birch_demo
