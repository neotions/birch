#pragma once
#include <algorithm>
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
    static constexpr int minRenderDistance = 24, maxRenderDistance = 2048;
    static constexpr int defaultRenderDistance = 450;
    static std::optional<int> parseRenderDistance(std::string_view text) {
        const int metres = number(text);
        if (metres < minRenderDistance || metres > maxRenderDistance)
            return {};
        return metres;
    }
    bool showFps{true};
    std::size_t target{};
    // Camera clip only. ColumnRuntime intentionally owns residency separately.
    int renderDistance{defaultRenderDistance};
    void nextTarget() {
        target = (target + 1) % targets.size();
    }
};

// Independent of SDL so selection, cancellation and rollover can be tested.
struct DropdownCursor {
    int row = -1, item = 0;
    [[nodiscard]] bool open() const {
        return row >= 0;
    }
    void start(int anchor, int active, int count) {
        row = anchor;
        item = std::clamp(active, 0, count - 1);
    }
    void move(int amount, int count) {
        item = (item + count + amount) % count;
    }
    void cancel() {
        row = -1;
    }
};

} // namespace birch::app
