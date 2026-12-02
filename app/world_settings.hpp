#pragma once
#include <array>
#include <cstddef>
namespace birch::app {
struct WorldSettings {
    struct Size {
        int width, height;
    };
    static constexpr std::array sizes{Size{960, 600}, Size{1280, 800}, Size{1600, 1000}};
    static constexpr std::array targets{0, 30, 60, 120};
    static constexpr std::array distances{24, 48, 96, 450};
    bool showFps{true};
    size_t resolution{1}, target{}, distance{3};
    void nextResolution() {
        resolution = (resolution + 1) % sizes.size();
    }
    void nextTarget() {
        target = (target + 1) % targets.size();
    }
    void nextDistance() {
        distance = (distance + 1) % distances.size();
    }
};
} // namespace birch::app
