#pragma once

#include "birch/audio.hpp"

namespace bittitan {
class Game;

class Sound {
  public:
    explicit Sound(const std::filesystem::path &assets, bool playback);
    void step(const Game &game, bool paused = false);
    void new_run() {
        ++session_;
        previousTick_ = 0;
        sliding_ = jetting_ = false;
        shotIndex_ = 0;
        footstepIndex_ = 0;
    }
    bool check();
    birch::AudioLevels levels{.master = .75F, .effects = .67F, .ambience = .35F};
    void render(std::span<float> pcm) {
        mixer_.render(pcm);
    }

  private:
    std::uint64_t session_{1}, previousTick_{};
    unsigned shotIndex_{}, footstepIndex_{};
    bool sliding_{}, jetting_{};
    birch::AudioMixer mixer_;
    std::unique_ptr<birch::AudioDevice> device_;
};
} // namespace bittitan
