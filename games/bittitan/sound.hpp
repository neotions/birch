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
        air_ = {};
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
    // State transitions are evaluated once per new snapshot, never per rendered frame.
    struct AirCues {
        int acquisition{}, warning{}, thermalTicks{}, colossusCooldown{};
        std::uint64_t nextWarning{}, lastRotary{};
        bool nightVision{}, spinning{}, collision{}, critical{};
    } air_;
    birch::AudioMixer mixer_;
    std::unique_ptr<birch::AudioDevice> device_;
};
} // namespace bittitan
