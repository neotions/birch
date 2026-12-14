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
        constexpr std::array filenames{"music-town.wav", "music-woods.wav", "music-dungeon.wav",
                                       "music-town-night.wav","music-woods-night.wav"};
        for (std::size_t i = 0; i < clips_.size(); ++i) {
            Uint8 *pcm{};
            Uint32 length{};
            const auto path = (directory / filenames[i]).u8string();
            if (!SDL_LoadWAV(reinterpret_cast<const char *>(path.c_str()), &clips_[i].spec, &pcm, &length) ||
                !length || clips_[i].spec.freq != 24000 || clips_[i].spec.channels != 2 ||
                clips_[i].spec.format != SDL_AUDIO_S16LE || length % bytesPerFrame != 0) {
                SDL_free(pcm);
                std::cerr << "Dangerous Cavern: missing or invalid soundtrack " << filenames[i] << '\n';
                if (i>=3) continue;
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

    void update(birch::Vec3 feet, bool dungeon, birch::AudioLevels levels, double, float hour) {
        if (!stream_) return;
        town_ = !dungeon && in_birch_brook(feet,town_ ? 10 : 0);
        auto desired = dungeon ? dungeonTrack : (town_ ? townTrack : woodsTrack);
        if (!dungeon && (hour >= 19.F || hour < 6.F) && clips_[desired+3].length)
            desired+=3;
        if (current_ != desired) {
            if (previous_ == desired) {
                std::swap(previous_,current_);
                std::swap(oldCursor_,cursor_);
                fade_=1.F-fade_;
            } else {
                if (fade_ >= .5F || !previous_) {
                    previous_=current_;
                    oldCursor_=cursor_;
                }
                current_=desired;
                cursor_=0;
                fade_=0;
            }
            if (diagnostics_) std::cout << "Cavern music=" << names[desired] << std::endl;
        }
        SDL_SetAudioStreamGain(stream_,.28F*levels.master*levels.ambience);
        std::array<Sint16,chunkBytes/2> mix{};
        const auto next = [&](std::size_t track, Uint32 &pos) {
            const auto &clip=clips_[track];
            const auto value=reinterpret_cast<const Sint16 *>(clip.pcm.get())[pos++];
            if (pos==clip.length/2) pos=0;
            return static_cast<float>(value);
        };
        int queued=SDL_GetAudioStreamQueued(stream_);
        while (queued>=0 && queued<queueTargetBytes) {
            for (auto &sample:mix) {
                fade_=std::min(1.F,fade_+1.F/(48000.F*(previous_ ? 4.F : .65F)));
                const float w=fade_*fade_*(3.F-2.F*fade_);
                const float old=previous_ ? next(*previous_,oldCursor_) : 0.F;
                sample=static_cast<Sint16>(std::lerp(old,next(*current_,cursor_),w));
            }
            if (fade_>=1.F) previous_.reset();
            if (!SDL_PutAudioStreamData(stream_,mix.data(),chunkBytes)) break;
            queued+=chunkBytes;
        }
    }

  private:
    static constexpr std::size_t townTrack = 0, woodsTrack = 1, dungeonTrack = 2;
    static constexpr Uint32 bytesPerFrame = 4, chunkBytes = 4800;
    static constexpr int queueTargetBytes = 19200;
    static constexpr std::array names{"Birch Brook", "Beyond Birch Brook", "Beneath the Roots","Last Light at the Mill","Under the Hemlocks"};
    struct FreeAudio { void operator()(Uint8 *p) const noexcept { SDL_free(p); } };
    struct Clip {
        SDL_AudioSpec spec{};
        std::unique_ptr<Uint8, FreeAudio> pcm;
        Uint32 length{};
    };
    std::array<Clip, 5> clips_;
    SDL_AudioStream *stream_{};
    bool ownsAudio_{}, diagnostics_{};
    std::optional<std::size_t> current_, previous_;
    Uint32 cursor_{}, oldCursor_{};
    float fade_{};
    bool town_{};
};

} // namespace dangerous_cavern
