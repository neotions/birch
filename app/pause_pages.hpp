#pragma once

#include "menu_layout.hpp"
#include "world_settings.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <span>
#include <string_view>

namespace birch::app {

// Stable action IDs from the original settings list. A menu row is never
// itself an action ID once the list has been split into pages.
inline constexpr int walkingBobRow = controlsRow + 1;
inline constexpr int windowModeRow = walkingBobRow + 1;
inline constexpr int streamRow = windowModeRow + 1;
inline constexpr int lightingRow = streamRow + 1, contactRow = lightingRow + 1;
inline constexpr int detailRow = contactRow + 1, advancedRow = detailRow + 1,
                     advisorRow = advancedRow + 1;
inline constexpr int graphicsBackRow = advisorRow + 1, firstGraphic = graphicsBackRow + 1;
inline constexpr int graphicEnd = firstGraphic + controlCount;
inline constexpr int leaveRow = 20, resetRow = 21;
inline constexpr std::array<std::string_view, 6> pauseCategories{
    "Display", "Graphics", "Audio", "Controls", "Interface & motion", "World & diagnostics"};

struct PausePages {
    static constexpr int back = static_cast<int>(pauseCategories.size());
    static constexpr int mainRows = 4;
    static constexpr float railWidth = 202.F;
    static constexpr float step = 52.F;
    bool enabled{}, online{}, allowClock{true};
    bool settings{}, inPage{}, offerWindowMode{}, offerStreaming{};
    int home{}, rail{}, page{};
    int graphicsSection{};
    void graphics_page(int section) {
        graphicsSection = section;
        selected[1] = 0;
    }
    std::array<int, pauseCategories.size()> selected{};
    // A game can offer its own lighting preset alongside the standard view.
    std::string_view lightingPreset{}, contactLabel{};

    [[nodiscard]] std::span<const int> items(int group) const {
        static constexpr std::array display{2, 3, 5, windowModeRow};
        static constexpr std::array graphics{antialiasingRow, 4, 8, streamRow};
        static constexpr std::array lighting{antialiasingRow, 4,         8,        lightingRow,
                                             contactRow,      detailRow, streamRow};
        static constexpr std::array detail{firstGraphic,     firstGraphic + 1, firstGraphic + 2,
                                           firstGraphic + 3, advancedRow,      advisorRow,
                                           firstGraphic + int(sceneScale), graphicsBackRow};
        static constexpr std::array advanced{firstGraphic + 4, firstGraphic + 5, firstGraphic + 6,
                                             firstGraphic + 7, firstGraphic + 8, advisorRow,
                                             firstGraphic + int(localDetail), graphicsBackRow};
        static constexpr std::array advisor{graphicsBackRow};
        static constexpr std::array audio{10, 11, 12, 13};
        static constexpr std::array controls{controlsRow, mouseSensitivityRow, stickSensitivityRow, 14, cavernHandednessRow};
        static constexpr std::array interfaceRows{walkingBobRow, heldDetailsRow, 1, showCoordinatesRow, showGameTimeRow};
        static constexpr std::array world{9, 6, 7, resetRow};
        switch (group) {
        case 0: return std::span{display}.first(offerWindowMode ? 4U : 3U);
        case 1:
            if (!lightingPreset.empty()) {
                if (graphicsSection == 1)
                    return detail;
                if (graphicsSection == 2)
                    return advanced;
                if (graphicsSection == 3)
                    return advisor;
                return std::span{lighting}.first(offerStreaming ? 7U : 6U);
            }
            return std::span{graphics}.first(offerStreaming ? 4U : 3U);
        case 2: return audio;
        case 3: return controls;
        case 4: return interfaceRows;
        default: return std::span{world}.subspan(allowClock ? 0U : 1U);
        }
    }
    [[nodiscard]] MenuLayout layout(float width, float height) const {
        if (!settings) return {width, height, mainRows, step};
        // Retain the normal width for the option column and its dropdowns.
        // The whole sheet, including the rail, scales as a unit.
        const auto scale = std::min(1.2F, (width - 24.F) / (MenuLayout::panelWidth + railWidth));
        const auto rows = std::max(back + 1, int(items(page).size()));
        MenuLayout body{MenuLayout::panelWidth * scale + 24.F, height, rows, step * (back + 1) / rows};
        body.x = (width - body.width() + railWidth * body.scale) * .5F;
        return body;
    }
    [[nodiscard]] int rail_hit(const MenuLayout &body, float x, float y) const {
        if (!settings || x < body.x - (railWidth - 12.F) * body.scale || x >= body.x - 12.F * body.scale)
            return -1;
        const int index = body.hit(body.left(), y);
        return index <= back ? index : -1;
    }
    [[nodiscard]] int row_of(int action) const {
        const auto rows = items(page);
        const auto match = std::ranges::find(rows, action);
        return match == rows.end() ? -1 : static_cast<int>(match - rows.begin());
    }
    void select_group(int index) {
        inPage = false;
        rail = index;
        if (rail != back) page = rail;
    }
    bool reveal(int action) {
        if (graphicsSection &&
            (action == 4 || action == 8 || action == antialiasingRow || action == lightingRow ||
             action == contactRow || action == streamRow))
            graphics_page(0);
        for (int i = 0; i < back; ++i) {
            const auto rows = items(i);
            const auto found = std::ranges::find(rows, action);
            if (found == rows.end()) continue;
            settings = inPage = true;
            home = 1;
            page = rail = i;
            selected[page] = static_cast<int>(found - rows.begin());
            return true;
        }
        return false;
    }
    void move(int delta) {
        const auto next = [delta](int value, int count) { return (value + count + delta) % count; };
        if (!settings) home = next(home, mainRows);
        else if (!inPage) select_group(next(rail, back + 1));
        else selected[page] = next(selected[page], static_cast<int>(items(page).size()));
    }
    void close_page() {
        if (graphicsSection)
            graphics_page(0);
        settings = inPage = false;
        rail = page;
    }
    // Returns a setting ID, or -1 when only navigation changed.
    int activate() {
        if (!settings) {
            if (home == 0) return 0;
            if (home == 2) return controlsRow;
            if (home == 3) return leaveRow;
            settings = true;
        } else if (!inPage) {
            if (rail == back) close_page();
            else inPage = true;
        } else {
            return items(page)[selected[page]];
        }
        return -1;
    }
};

inline constexpr std::array antialiasingChoices{Antialiasing::off, Antialiasing::msaa2,
                                               Antialiasing::msaa4, Antialiasing::msaa8};
struct SampleChoices {
    std::array<Antialiasing, antialiasingChoices.size()> modes = antialiasingChoices;
    int count{static_cast<int>(antialiasingChoices.size())};

    void filter(auto supports) {
        count = 0;
        for (auto mode : antialiasingChoices)
            if (mode == Antialiasing::off || supports(mode))
                modes[count++] = mode;
    }
    int index(Antialiasing requested) const {
        for (int i = count - 1; i > 0; --i)
            if (modes[i] <= requested) return i;
        return 0;
    }
};

// Only a confirmed trial changes preferences. A crash or a window close
// during the trial will still reopen at the previous confirmed size.
struct DisplayTrial {
    WorldSettings::Size previous{}, next{};
    std::uint64_t deadline{};
    [[nodiscard]] unsigned remaining(std::uint64_t now) const {
        return now >= deadline ? 0U : static_cast<unsigned>((deadline - now + 999U) / 1000U);
    }
};

} // namespace birch::app
