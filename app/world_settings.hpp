#pragma once
#include <array>
#include <charconv>
#include <cstddef>
#include <optional>
#include <string_view>
namespace birch::app {
struct WorldSettings {
    struct Size {
        int width, height;
    };
    static int number(std::string_view text) {
        if (text.empty())
            return -1;
        int value{};
        const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
        return error == std::errc{} && end == text.data() + text.size() ? value : -1;
    }
    static std::optional<Size> parseSize(std::string_view text) {
        const auto split = text.find_first_of("xX");
        if (split == text.npos)
            return {};
        const Size size{number(text.substr(0, split)), number(text.substr(split + 1))};
        if (size.width < 640 || size.width > 8192 || size.height < 360 || size.height > 8192)
            return {};
        return size;
    }
    static constexpr std::array targets{0, 30, 60, 120};
    static constexpr std::array distances{24, 48, 96, 450};
    bool showFps{true};
    size_t target{}, distance{3};
    void nextTarget() {
        target = (target + 1) % targets.size();
    }
    void nextDistance() {
        distance = (distance + 1) % distances.size();
    }
};
} // namespace birch::app
