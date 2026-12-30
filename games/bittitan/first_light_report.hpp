#pragma once
#include "first_light_life.hpp"
#include <memory>

namespace bittitan {

// The broadcast and the radio desk use the same 60 Hz cue sheet. Keep
// the original platform snapshot separate from the post-battle simulation.
struct StationReport {
    static constexpr int opening = 72;
    static constexpr int second = opening + 516 + 9;
    static constexpr int confirmation = second + 528 + 14;
    static constexpr int end = confirmation + 504 + 60;
    static constexpr int replay = second - 60;
    static constexpr int occupation = replay + 284;
    static constexpr int war = confirmation + 352;
    int tick{-1};
    int attackTick{};
    std::unique_ptr<StationLife> archive;
    std::unique_ptr<StationLife> playback;
    struct Witness {
        birch::Vec3 feet{};
        bool gunfire{};
    };
    std::array<Witness, occupation - replay> positions{};

    bool on_air() const {
        return tick >= 0;
    }
    bool recording() const {
        return tick >= replay && tick < occupation;
    }
    bool field() const {
        return tick >= replay && tick < confirmation;
    }
    bool finished() const {
        return tick >= end;
    }

    void record(int time, int strike, const StationLife &life, birch::Vec3 feet, bool gunfire) {
        if (strike == 0) {
            attackTick = time;
            archive = std::make_unique<StationLife>(life);
        } else if (strike > 0 && strike < occupation - replay) {
            positions[strike] = {feet, gunfire};
        }
    }

    void advance(bool skip) {
        if (skip && tick >= opening) {
            tick = end;
            return;
        }
        ++tick;
        if (tick == replay)
            playback = std::make_unique<StationLife>(*archive);
        if (recording() && tick > replay) {
            const int age = tick - replay;
            const auto &observer = positions[age];
            playback->step(attackTick + age, age, 0, observer.feet);
            if (observer.gunfire)
                playback->alarm(observer.feet);
        }
    }

    // The audio mixer releases a paused voice. Resume from the beginning
    // of the interrupted sentence, with the corresponding image and action.
    void resume() {
        if (tick < opening || finished())
            return;
        if (tick >= confirmation)
            tick = confirmation - 1;
        else if (tick >= second)
            tick = second - 1;
        else
            tick = opening - 1;
        if (recording()) {
            const int target = tick;
            tick = replay - 1;
            while (tick < target)
                advance(false);
        }
    }
};
} // namespace bittitan
