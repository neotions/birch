#pragma once

#include "world.hpp"
#include "birch/audio.hpp"

#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <filesystem>
#include <iostream>
#include <memory>
#include <optional>

namespace dangerous_cavern {

// Cavern owns its score and region mapping. Small, bounded SDL buffers keep
// playback separate from positional effects and don't queue whole tracks.
class Soundtrack {
  public:
    Soundtrack(const std::filesystem::path &directory, bool diagnostics) : diagnostics_(diagnostics) {
        constexpr std::array filenames{"music-town.wav", "music-woods.wav", "music-dungeon.wav"};
        for (std::size_t i = 0; i < clips_.size(); ++i) {
            Uint8 *pcm{};
            Uint32 length{};
            const auto path = (directory / filenames[i]).u8string();
            if (!SDL_LoadWAV(reinterpret_cast<const char *>(path.c_str()), &clips_[i].spec, &pcm, &length) ||
                !length || clips_[i].spec.freq != 24000 || clips_[i].spec.channels != 2 ||
                clips_[i].spec.format != SDL_AUDIO_S16LE || length % bytesPerFrame != 0) {
                SDL_free(pcm);
                std::cerr << "Dangerous Cavern: missing or invalid soundtrack " << filenames[i] << '\n';
                return;
            }
            clips_[i].pcm.reset(pcm);
            clips_[i].length = length;
        }
        ownsAudio_ = SDL_InitSubSystem(SDL_INIT_AUDIO);
        if (!ownsAudio_) return;
        stream_ = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &clips_[0].spec, nullptr, nullptr);
        if (!stream_ || !SDL_ResumeAudioStreamDevice(stream_)) {
            std::cerr << "Dangerous Cavern: soundtrack output unavailable: " << SDL_GetError() << '\n';
            SDL_DestroyAudioStream(stream_);
            stream_ = nullptr;
        }
    }

    ~Soundtrack() {
        if (stream_) SDL_DestroyAudioStream(stream_);
        if (ownsAudio_) SDL_QuitSubSystem(SDL_INIT_AUDIO);
    }
    Soundtrack(const Soundtrack &) = delete;
    Soundtrack &operator=(const Soundtrack &) = delete;

    void update(birch::Vec3 feet, bool dungeon, birch::AudioLevels levels, double elapsed) {
        if (!stream_) return;
        const auto desired = dungeon ? dungeonTrack :
            (in_birch_brook(feet, current_ == townTrack ? 10 : 0) ? townTrack : woodsTrack);
        const auto step = static_cast<float>(std::clamp(elapsed, 0.0, .10)) * 1.8F;
        if (current_ && *current_ != desired)
            envelope_ = std::max(0.F, envelope_ - step);
        if (!current_ || (*current_ != desired && envelope_ == 0.F)) {
            SDL_ClearAudioStream(stream_);
            current_ = desired;
            cursor_ = 0;
            if (diagnostics_) std::cout << "Cavern music=" << names[desired] << std::endl;
        } else if (*current_ == desired) {
            envelope_ = std::min(1.F, envelope_ + step);
        }
        SDL_SetAudioStreamGain(stream_, .28F * levels.master * levels.ambience * envelope_);
        const auto &clip = clips_[*current_];
        int queued = SDL_GetAudioStreamQueued(stream_);
        while (queued >= 0 && queued < queueTargetBytes) {
            const auto bytes = std::min<Uint32>(clip.length - cursor_, chunkBytes);
            if (!SDL_PutAudioStreamData(stream_, clip.pcm.get() + cursor_, static_cast<int>(bytes))) break;
            cursor_ = (cursor_ + bytes) % clip.length;
            queued += static_cast<int>(bytes);
        }
    }

  private:
    static constexpr std::size_t townTrack = 0, woodsTrack = 1, dungeonTrack = 2;
    static constexpr Uint32 bytesPerFrame = 4, chunkBytes = 4800;
    static constexpr int queueTargetBytes = 19200;
    static constexpr std::array names{"Birch Brook", "Beyond Birch Brook", "Beneath the Roots"};
    struct FreeAudio { void operator()(Uint8 *p) const noexcept { SDL_free(p); } };
    struct Clip {
        SDL_AudioSpec spec{};
        std::unique_ptr<Uint8, FreeAudio> pcm;
        Uint32 length{};
    };
    std::array<Clip, 3> clips_;
    SDL_AudioStream *stream_{};
    bool ownsAudio_{}, diagnostics_{};
    std::optional<std::size_t> current_;
    Uint32 cursor_{};
    float envelope_{};
};

} // namespace dangerous_cavern
