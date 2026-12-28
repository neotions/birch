#pragma once

#include "birch/audio.hpp"
#include <chrono>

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
        countdownRound_ = countdownBeat_ = 0;
        shotIndex_ = 0;
        footstepIndex_ = 0;
        combatLevel_ = 0;
        air_ = {};
        titan_ = {};
    }
    bool check();
    bool check_output();
    birch::AudioLevels levels{.master = .75F, .effects = .67F, .ambience = .35F};
    void render(std::span<float> pcm) {
        mixer_.render(pcm);
    }

  private:
    bool ensure_output();
    bool playback_{};
    std::chrono::steady_clock::time_point nextCheck_{};
    std::uint32_t callbacks_{};
    std::uint64_t session_{1}, previousTick_{};
    unsigned countdownRound_{}, countdownBeat_{};
    unsigned shotIndex_{}, footstepIndex_{};
    bool sliding_{}, jetting_{};
    float combatLevel_{};
    // State transitions are evaluated once per new snapshot, never per rendered frame.
    struct AirCues {
        int acquisition{}, warning{}, thermalTicks{}, colossusCooldown{};
        std::uint64_t nextWarning{}, lastRotary{};
        std::uint64_t dives{};
        bool nightVision{}, spinning{}, collision{}, critical{};
    } air_;
    struct TitanCues {
        std::uint64_t nextClick{}, nextDetail{}, nextReport{};
        bool cloak{}, scan{}, shield{}, overdrive{}, escalation{};
    } titan_;
    birch::AudioMixer mixer_;
    std::unique_ptr<birch::AudioDevice> device_;
};
} // namespace bittitan
