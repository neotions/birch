#pragma once
#include "stream_settings.hpp"
#include "graphics_options.hpp"
#include "birch/distant_terrain.hpp"
#include "birch/audio.hpp"
#include "birch/render_settings.hpp"
#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <optional>
#include <string_view>
namespace birch::app {
enum class WalkingBob : std::size_t { off, subtle, normal };
inline constexpr std::array<std::string_view, 3> walkingBobNames{"Off", "Subtle", "Normal"};
inline constexpr std::array<std::string_view, 4> hazeNames{"Normal", "Light", "Clear", "Off"};
inline constexpr std::array hazeScale{1.F, .42F, .27F, 0.F};
inline constexpr std::array<std::string_view, 3> contactNames{"Off", "Light", "Full"};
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
    static constexpr int minRenderDistance = kMinTerrainDrawDistance;
    static constexpr int maxRenderDistance = kMaxTerrainDrawDistance;
    static constexpr int defaultRenderDistance = 450;
    static std::optional<int> parseRenderDistance(std::string_view text) {
        const int metres = number(text);
        if (metres < minRenderDistance || metres > maxRenderDistance)
            return {};
        return metres;
    }
    static constexpr int minSensitivity = 10, maxSensitivity = 400;
    static constexpr std::array sensitivityPresets{minSensitivity, 25, 50, 75, 90, 95, 100, 105,
                                                   110, 125, 150, 175, 200, 250, 300, maxSensitivity};
    static std::optional<int> parseSensitivity(std::string_view text) {
        const int percent = number(text);
        if (percent < minSensitivity || percent > maxSensitivity)
            return {};
        return percent;
    }
    Antialiasing antialiasing = Antialiasing::msaa4;
    GraphicValues graphics = lightingPresets[0].values;
    // Preserve legacy contact levels when returning to the authored look.
    void choose_lighting(std::size_t index) {
        const auto &preset = lightingPresets.at(index);
        graphics = preset.values;
        enhancedLighting = preset.enhanced;
        contactLevel = preset.contact;
        contactOverride = index != 0;
    }
    int lighting_index() const {
        for (std::size_t i = 0; i < lightingPresets.size(); ++i) {
            const auto &preset = lightingPresets[i];
            if (graphics == preset.values && enhancedLighting == preset.enhanced &&
                (i == 0 ? !contactOverride : contactLevel == preset.contact))
                return static_cast<int>(i);
        }
        return -1;
    }
    bool enhancedLighting{}, contactOverride{};
    std::size_t contactLevel{2};
    bool showFps{true}, showCoordinates{true}, showGameTime{true};
    bool cavernWarriorLeftHanded{false}, showHeldDetails{true};
    WalkingBob walkingBob{WalkingBob::normal};
    bool dayNight = true;
    bool invertY{};
    int mouseSensitivity = 100, stickSensitivity = 100;
    float mouseLookRate() const {
        return .0024F * (static_cast<float>(mouseSensitivity) / 100.F);
    }
    float stickLookRate() const {
        return 2.25F * (static_cast<float>(stickSensitivity) / 100.F);
    }
    AudioLevels sound;
    Size window{1280, 800};
    std::size_t target{};
    // Camera clip and coarse terrain range. Full-detail residency has its own preset.
    int renderDistance{defaultRenderDistance};
    std::size_t haze{};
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
