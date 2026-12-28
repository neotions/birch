#pragma once

#include "birch/sound_events.hpp"

#include <array>
#include <atomic>
#include <filesystem>
#include <memory>
#include <vector>

namespace birch {

inline constexpr unsigned kAudioRate = 48000;
inline constexpr unsigned kAudioChannels = 2;
inline constexpr unsigned kAudioVoices = 32;
inline constexpr std::size_t kAudioLoopAssets = 10;
inline constexpr std::size_t kAudioLoopMaxFrames = 12U * kAudioRate;
inline constexpr std::size_t kMaxGameSoundCues = 128;

struct AudioLoopAsset {
    SoundLoopId id{}; // 1..kAudioLoopAssets; zero is reserved for built-in cues.
    float range{};
    std::vector<float> pcm; // Seamless mono kAudioRate; normalized finite samples.
};

struct AudioActionAsset {
    SoundCue slot;
    std::filesystem::path wav;
    float range{}; // Positive metres enables spatial playback; zero stays centered.
};

struct GameSoundAsset {
    GameSoundId id{}; // 1..kMaxGameSoundCues; zero is reserved for stock cues.
    std::filesystem::path wav;
    float range{}; // Positive metres enables spatial playback; zero stays centered.
    float gain{1.F};
};

struct AudioLevels {
    float master{.75F}, effects{.75F}, ambience{.75F};
    bool mono{};
};

struct AudioDiagnostics {
    std::uint32_t callbacks{}, minFrames{}, maxFrames{}, deadlineMisses{}, clipping{};
    std::uint32_t queueDrops{}, staleEvents{}, voiceDrops{}, mixedVoices{}, maxEventAgeTicks{};
    std::uint32_t worstMicros{}, mixedEvents{};
    SoundCue lastMixedCue{};
    GameSoundId lastMixedGameCue{};
    std::uint32_t lastVariant{};
    std::array<std::uint32_t, 101> deadlineHistogram{}; // Percent of block elapsed, 100 is overflow.
};

struct StereoGain {
    float left{}, right{};
};

[[nodiscard]] StereoGain audio_spatial_gains(Vec3 listener, Vec3 forward, Vec3 source, float range);
[[nodiscard]] const char *sound_cue_name(SoundCue cue) noexcept;

// Owns decoded PCM and a fixed voice pool. One game-thread producer and one PCM
// consumer. The PCM consumer can be a device callback or an offline test.
class AudioMixer {
  public:
    // Game-owned loop PCM is validated and moved before the callback starts.
    // Invalid clips and duplicate IDs are ignored (first valid entry wins).
    explicit AudioMixer(const std::filesystem::path &assetDirectory,
                        std::vector<AudioLoopAsset> loops = {},
                        const std::filesystem::path &hitConfirmation = {},
                        std::span<const AudioActionAsset> actions = {},
                        const std::filesystem::path &criticalConfirmation = {},
                        std::span<const GameSoundAsset> gameCues = {});
    void publish(const SoundSnapshot &snapshot, AudioLevels levels) noexcept;
    bool enqueue(const SoundEvent &event) noexcept;
    void render(std::span<float> interleavedStereo) noexcept;
    [[nodiscard]] AudioDiagnostics diagnostics() const noexcept;
    [[nodiscard]] std::size_t decoded_bytes() const noexcept;
    [[nodiscard]] bool has_loon() const noexcept;

  private:
    struct Control { SoundSnapshot world; AudioLevels levels; };
    struct Voice {
        SoundCue cue{};
        GameSoundId gameCue{};
        const std::vector<float> *pcm{};
        std::uint64_t session{}, key{};
        std::size_t cursor{};
        float left{}, right{}, targetLeft{}, targetRight{};
        bool looping{};
        Vec3 origin{};
        float strength{};
    };
    struct ClipBank { std::array<std::vector<float>, 8> clips; std::size_t count{}; };
    struct GameCueSlot { std::vector<float> pcm; float range{}; float gain{1.F}; };
    void accept_controls() noexcept;
    void play(const SoundEvent &event) noexcept;
    void set_ambience(const SoundSnapshot &world) noexcept;
    void update_effect(Voice &voice) noexcept;
    void set_loop(const SoundSource &source, const SoundSnapshot &world) noexcept;

    std::array<Control, 3> controlSlots_{};
    std::atomic<unsigned> exchange_{1};
    unsigned writing_{}, reading_{2};
    std::array<SoundEvent, 128> events_{};
    std::atomic<std::uint32_t> read_{}, write_{};
    std::array<ClipBank, static_cast<std::size_t>(SoundCue::count)> clips_{};
    std::array<float, static_cast<std::size_t>(SoundCue::count)> actionRanges_{};
    std::array<GameCueSlot, kMaxGameSoundCues> gameCues_{};
    std::array<AudioLoopAsset, kAudioLoopAssets> loops_{};
    std::array<Voice, kAudioVoices> voices_{};
    Control current_{};
    StereoGain submergedMemory_{};
    float wet_{}, wetTarget_{}, master_{};
    std::size_t frameClock_{};
    std::atomic<std::uint32_t> callbacks_{}, minFrames_{}, maxFrames_{}, worstMicros_{};
    std::atomic<std::uint32_t> deadlineMisses_{}, clipping_{}, queueDrops_{}, staleEvents_{};
    std::atomic<std::uint32_t> voiceDrops_{}, mixedVoices_{}, maxEventAgeTicks_{};
    std::atomic<std::uint32_t> mixedEvents_{}, lastMixedCue_{}, lastMixedGameCue_{}, lastVariant_{};
    std::array<std::atomic<std::uint32_t>, 101> deadlineHistogram_{};
};

struct AudioDeviceFormat {
    unsigned rate{}, channels{}, period{};
    const char *sampleType{};
};

class AudioDevice {
  public:
    virtual ~AudioDevice() = default;
    [[nodiscard]] virtual const char *driver() const noexcept = 0;
    [[nodiscard]] virtual AudioDeviceFormat device_format() const noexcept = 0;
};

// Only the native composition target supplies this factory. A build-time null
// implementation returns an empty device without linking a playback library.
[[nodiscard]] std::unique_ptr<AudioDevice> open_audio_device(AudioMixer &mixer);
[[nodiscard]] const char *audio_backend_name() noexcept;

} // namespace birch
