#pragma once
#include "birch/audio.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <stdexcept>

namespace birch::app {

class WalkthroughAudio {
public:
    explicit WalkthroughAudio(const std::filesystem::path &path) : out_(path,std::ios::binary) {
        if (!out_) throw std::runtime_error("Cannot open walkthrough audio");
        out_.write("RIFF",4); integer(0,4); out_.write("WAVEfmt ",8); integer(16,4);
        integer(1,2); integer(kAudioChannels,2); integer(kAudioRate,4);
        integer(kAudioRate*kAudioChannels*2,4); integer(kAudioChannels*2,2); integer(16,2);
        out_.write("data",4); integer(0,4);
    }
    void frame(AudioMixer &mixer) {
        static_assert(kAudioRate % 24 == 0);
        constexpr auto substep = kAudioRate / 120 * kAudioChannels;
        for (std::size_t offset = 0; offset < pcm_.size(); offset += substep)
            mixer.render(std::span{pcm_}.subspan(offset, substep));
        for (const auto sample : pcm_)
            integer(static_cast<std::uint16_t>(static_cast<std::int16_t>(
                std::lround(std::clamp(sample,-1.F,1.F)*32767.F))),2);
        bytes_+=static_cast<std::uint32_t>(pcm_.size()*2);
    }
    void finish() {
        out_.seekp(4); integer(36+bytes_,4);
        out_.seekp(40); integer(bytes_,4);
        out_.flush();
        if (!out_) throw std::runtime_error("Could not save walkthrough audio");
    }
private:
    void integer(std::uint32_t n,int bytes) {
        for (int i=0;i<bytes;++i) out_.put(static_cast<char>((n>>(i*8))&255U));
    }
    std::ofstream out_;
    std::array<float,kAudioRate/24*kAudioChannels> pcm_{};
    std::uint32_t bytes_{};
};

} // namespace birch::app
