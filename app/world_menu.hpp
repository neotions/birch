#pragma once

#include "../games/birch_demo/demo_worlds.hpp"

#include "birch/render.hpp"
#include "birch/world_scene.hpp"
#include "menu_layout.hpp"
#include "pause_pages.hpp"
#include "world_settings.hpp"
#include "preferences.hpp"
#include "graphics_runtime.hpp"
#include "world_gamepad.hpp"
#include "world_ui.hpp"

#include <SDL3/SDL.h>
#include <optional>
#include <stdexcept>

namespace birch::app {
using birch_demo::DemoSelection;
using birch_demo::WorldMode;
inline std::string_view mode_name(WorldMode mode) {
    switch (mode) {
    case WorldMode::xtreme:
        return "XTREME Mode";
    case WorldMode::mini:
        return "Mini";
    case WorldMode::mountainVista:
        return "Mountain Vista";
    case WorldMode::laboratory:
        return "The Laboratory";
    default:
        return "Peaceful Realm";
    }
}

inline MenuLayout menu_layout(const Renderer &renderer, int rows, float step) {
    return {static_cast<float>(renderer.width()), static_cast<float>(renderer.height()), rows,
            step};
}

inline Vec3 drawable_pointer(const Renderer &renderer, float x, float y) {
    int w{}, h{};
    if (!SDL_GetWindowSize(renderer.window(), &w, &h) || w <= 0 || h <= 0)
        return {x, y, 0};
    return {x * renderer.width() / static_cast<float>(w),
            y * renderer.height() / static_cast<float>(h), 0};
}

inline int menu_hit(const MenuLayout &layout, const Renderer &renderer, float x, float y) {
    const auto pixel = drawable_pointer(renderer, x, y);
    return layout.hit(pixel.x, pixel.y);
}

inline int menu_hover(const MenuLayout &layout, const Renderer &renderer) {
    float x{}, y{};
    SDL_GetMouseState(&x, &y);
    return menu_hit(layout, renderer, x, y);
}

inline DrawList make_world_ui() {
    DrawList ui;
    ui.text_style = DrawList::TextStyle::nunito;
    return ui;
}

inline constexpr Color menuText{.95F, .96F, .99F, 1};
inline constexpr Color menuMuted{.72F, .75F, .80F, 1};
inline constexpr Color menuAccent{.79F, .87F, .99F, 1};

inline void menu_sheet(DrawList &ui, float x, float y, float w, float h, float s, bool popup) {
    hud_rounded_fill(ui, x + 2 * s, y + 6 * s, w, h, 12 * s, ui_neutral(.01F, .34F));
    hud_rounded_fill(ui, x, y, w, h, 12 * s, panelBorder);
    hud_rounded_fill(ui, x + s, y + s, w - 2 * s, h - 2 * s, 11 * s,
                     popup ? ui_neutral(panelBackground.r, .96F) : panelBackground);
}

inline void menu_text(DrawList &ui, const MenuLayout &menu, float dx, float dy,
                      std::string_view label, float size, Color color) {
    ui.text(menu.x + dx * menu.scale, menu.y + dy * menu.scale, std::string(label),
            size * menu.scale, color);
}

inline void menu_panel(DrawList &ui, const MenuLayout &menu, std::string_view title,
                       std::string_view description) {
    menu_sheet(ui, menu.x, menu.y, menu.width(), menu.height(), menu.scale, false);
    menu_text(ui, menu, 22, 14, title, 3.08F, menuText);
    menu_text(ui, menu, 22, 43, description, 1.35F, menuMuted);
    ui.rect(menu.left(), menu.y + 61 * menu.scale, menu.right() - menu.left(), menu.scale,
            {.76F, .80F, .89F, .15F});
}

inline void menu_row(DrawList &ui, const MenuLayout &menu, int index, std::string_view label,
                     std::string_view key = {}, std::string_view value = {},
                     std::string_view detail = {}, bool highlighted = false, bool primary = false,
                     bool select = false, bool fitValue = false) {
    const float s = menu.scale, x = menu.left(), y = menu.rowTop(index);
    const float w = menu.right() - x, h = menu.rowHeight();
    if (highlighted || primary)
        hud_rounded_fill(ui, x, y, w, h, 6 * s,
                         highlighted ? ui_neutral(.54F, .36F) : ui_neutral(.50F, .22F));
    else
        ui.rect(x + 6 * s, y + h, w - 12 * s, s, {.76F, .80F, .89F, .10F});

    if (!key.empty())
        ui.text(x + 11 * s, y + (h - 10 * s) * .5F, std::string(key), 1.24F * s, menuMuted);
    const float labelX = x + (key.empty() ? 11.F : 49.F) * s;
    ui.text(labelX, y + (detail.empty() ? (h - 14 * s) * .5F : 9 * s), std::string(label),
            1.84F * s, menuText);
    if (!detail.empty())
        ui.text(labelX, y + 29 * s, std::string(detail), 1.33F * s, menuMuted);
    if (select) {
        const float left = x + w - 180 * s;
        hud_rounded_fill(ui, left, y + 3 * s, 180 * s, h - 6 * s, 4 * s, {.73F, .78F, .88F, .29F});
        hud_rounded_fill(ui, left + s, y + 4 * s, 178 * s, h - 8 * s, 3 * s,
                         panelBackground);
        constexpr Vec3 normal{0, 0, 1};
        const Vec3 tip{x + w - 14 * s, y + (h + 3 * s) * .5F, 0};
        ui.vertices.push_back({tip + Vec3{-4 * s, -4 * s, 0}, normal, menuMuted});
        ui.vertices.push_back({tip + Vec3{4 * s, -4 * s, 0}, normal, menuMuted});
        ui.vertices.push_back({tip, normal, menuMuted});
    }
    if (!value.empty()) {
        float size = 1.65F * s;
        if (fitValue)
            size *= std::min(1.F, 146.F * s / std::max(1.F, ui.text_width(value, size)));
        const float textWidth = ui.text_width(value, size);
        ui.text(x + w - (select ? 26.F : 12.F) * s - textWidth, y + (h - 13 * s) * .5F,
                std::string(value), size, select ? menuText : menuAccent);
    }
}

struct DemoWorldChoice {
    int shortcut;
    std::optional<WorldMode> legacyMode;
    std::string_view title, detail;
    DemoSelection scene = DemoSelection::legacy;
};
inline constexpr std::array realmModes{
    DemoWorldChoice{1, WorldMode::peaceful, "Peaceful Realm", "Woods, paths and the crossroads"},
    DemoWorldChoice{2, WorldMode::xtreme, "XTREME Mode", "Amplified terrain to explore"},
    DemoWorldChoice{3, WorldMode::mini, "Mini", "The Cove house and its garden"},
    DemoWorldChoice{4, WorldMode::mountainVista, "Mountain Vista",
                    "A deck above a trail into the valley"},
    DemoWorldChoice{5, WorldMode::laboratory, "The Laboratory", "A suite of engine test chambers"},
    DemoWorldChoice{6, std::nullopt, "Hazardous Realm", "A Peruvian rainforest at night",
                    DemoSelection::hazardous},
    DemoWorldChoice{7, std::nullopt, "Dangerous Realm", "Lights in a cavern full of shadows",
                    DemoSelection::dangerous},
    DemoWorldChoice{8, std::nullopt, "Gullrock Light", "Sea grass, gulls and a passing squall",
                    DemoSelection::gullrock},
    DemoWorldChoice{9, std::nullopt, "Rainwatch Bend", "Watch a shower cross the oxbow",
                    DemoSelection::rainwatch},
};
inline constexpr int world_shortcut_row(SDL_Scancode key) {
    if (key >= SDL_SCANCODE_1 && key <= SDL_SCANCODE_9) {
        const int shortcut = 1 + key - SDL_SCANCODE_1;
        for (std::size_t i = 0; i < realmModes.size(); ++i)
            if (realmModes[i].shortcut == shortcut)
                return static_cast<int>(i);
    }
    return -1;
}
static_assert(realmModes[static_cast<std::size_t>(world_shortcut_row(SDL_SCANCODE_8))].scene ==
              DemoSelection::gullrock);
static_assert(realmModes[static_cast<std::size_t>(world_shortcut_row(SDL_SCANCODE_9))].scene ==
              DemoSelection::rainwatch);
inline constexpr float realmStep = 54.F, dialogStep = 36.F;
inline constexpr int qualityPickerRow = static_cast<int>(realmModes.size());
inline constexpr int workerPickerRow = qualityPickerRow + 1;
inline constexpr int pickerRows = workerPickerRow + 1;
inline constexpr std::array settingKeys{
    SDL_SCANCODE_ESCAPE, SDL_SCANCODE_1,  SDL_SCANCODE_2,  SDL_SCANCODE_3, SDL_SCANCODE_4,
    SDL_SCANCODE_5,      SDL_SCANCODE_F6, SDL_SCANCODE_F7, SDL_SCANCODE_6,
    SDL_SCANCODE_7,      SDL_SCANCODE_8, SDL_SCANCODE_9,  SDL_SCANCODE_0, SDL_SCANCODE_F11,
    SDL_SCANCODE_I, SDL_SCANCODE_L, SDL_SCANCODE_G, SDL_SCANCODE_F2, SDL_SCANCODE_C, SDL_SCANCODE_T,
    SDL_SCANCODE_F8, SDL_SCANCODE_DELETE, SDL_SCANCODE_H, SDL_SCANCODE_V, SDL_SCANCODE_K};
static_assert(settingKeys.size() == setting_rows(true, true));

inline void draw_picker(Renderer &renderer, const MenuLayout &layout,
                        StreamSettings stream = streamPresets.front().values,
                        int focused = -1) {
    auto ui = make_world_ui();
    menu_panel(ui, layout, "Choose a world", "");
    draw_status_hud(ui, static_cast<float>(renderer.width()), BIRCH_HUD_VERSION);
    const int hovered = menu_hover(layout, renderer);
    for (std::size_t i = 0; i < realmModes.size(); ++i)
        menu_row(ui, layout, static_cast<int>(i), realmModes[i].title,
                 std::to_string(realmModes[i].shortcut), {}, realmModes[i].detail,
                 hovered == static_cast<int>(i) || focused == static_cast<int>(i), i == 0);
    menu_row(ui, layout, qualityPickerRow, "Terrain quality", "Q",
             std::string(stream_name(stream)),
             "Edit individual values with P while paused", hovered == qualityPickerRow ||
                 focused == qualityPickerRow);
    menu_row(ui, layout, workerPickerRow, "Terrain workers", "W",
             stream.workers ? std::to_string(stream.workers) : "Auto",
             "CPU cores for terrain builds", hovered == workerPickerRow ||
                 focused == workerPickerRow);
    menu_text(ui, layout, 22, MenuLayout::header + static_cast<float>(pickerRows) * realmStep + 8,
              "1-9 opens a world   |   Q quality   |   W workers", 1.3F, menuMuted);
    renderer.draw({{0, 0, 0}, {0, 0, 1}, 78, 48}, {}, ui);
}

inline void draw_loading(Renderer &renderer, std::string_view title, std::string_view status) {
    auto ui = make_world_ui();
    const auto layout = menu_layout(renderer, 1, dialogStep);
    menu_panel(ui, layout, title, "Loading world");
    draw_status_hud(ui, static_cast<float>(renderer.width()), status_title(title, BIRCH_HUD_VERSION));
    menu_row(ui, layout, 0, status);
    renderer.draw({{0, 0, 0}, {0, 0, 1}, 78, 48}, {}, ui);
}

inline std::optional<DemoWorldChoice> choose_mode(Renderer &renderer, PreferencesStore &preferences,
                                            WorldGamepad &gamepad) {
    auto &stream = preferences.current.terrain;
    constexpr int rows = pickerRows;
    int focused = 0;
    while (true) {
        const auto layout = menu_layout(renderer, rows, realmStep);
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_EVENT_QUIT)
                return {};
            gamepad.translate(e, true);
            int index = -1;
            if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button == SDL_BUTTON_LEFT)
                index = menu_hit(layout, renderer, e.button.x, e.button.y);
            if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat) {
                const auto key = e.key.scancode;
                if (key == SDL_SCANCODE_ESCAPE)
                    return {};
                if (key == SDL_SCANCODE_Q)
                    index = qualityPickerRow;
                if (key == SDL_SCANCODE_W)
                    index = workerPickerRow;
                if (const int row = world_shortcut_row(key); row >= 0)
                    index = row;
                if (key == SDL_SCANCODE_UP || key == SDL_SCANCODE_DOWN || key == SDL_SCANCODE_TAB)
                    focused = (focused + rows +
                               ((key == SDL_SCANCODE_UP ||
                                 (key == SDL_SCANCODE_TAB && (e.key.mod & SDL_KMOD_SHIFT)))
                                    ? -1
                                    : 1)) %
                              rows;
                if (key == SDL_SCANCODE_RETURN || key == SDL_SCANCODE_KP_ENTER)
                    index = focused;
            }
            const auto before = preferences.current;
            if (index == qualityPickerRow) {
                stream = cycle_preset(stream, 1);
                focused = index;
            } else if (index == workerPickerRow) {
                constexpr std::array choices{0, 2, 4, 8, 12, 16};
                const auto next = std::upper_bound(choices.begin(), choices.end(), stream.workers);
                stream.workers = next == choices.end() ? 0 : *next;
                focused = index;
            } else if (index >= 0 && index < qualityPickerRow) {
                return realmModes[static_cast<std::size_t>(index)];
            }
            if (index == qualityPickerRow || index == workerPickerRow)
                preferences.persist_changes(before);
        }
        draw_picker(renderer, layout, stream, focused);
        SDL_Delay(16);
    }
}

inline std::string distance_range() {
    return std::to_string(WorldSettings::minRenderDistance) + "-" +
           std::to_string(WorldSettings::maxRenderDistance) + " m";
}

enum class EditField { none, resolution, renderDistance, fov, mouseSensitivity, stickSensitivity };
inline std::string sensitivity_range() {
    return std::to_string(WorldSettings::minSensitivity) + "-" +
           std::to_string(WorldSettings::maxSensitivity) + "%";
}
inline constexpr std::array resolutions{
    WorldSettings::Size{1280, 720}, WorldSettings::Size{1600, 900}, WorldSettings::Size{1920, 1080},
    WorldSettings::Size{2560, 1440}, WorldSettings::Size{3840, 2160}};
inline constexpr std::array viewDistances{24,   48,   96,   450,
                                          1024, 2048, 4096, WorldSettings::maxRenderDistance};
inline constexpr std::array viewFovs{65, 78, 90, 100};

inline std::string size_label(int w, int h) {
    return std::to_string(w) + " x " + std::to_string(h);
}

inline std::string rate_label(int rate) {
    return rate ? std::to_string(rate) + " FPS" : "Display default";
}

inline WorldSettings::Size display_size(const Renderer &renderer) {
    int w{}, h{};
    if (!SDL_GetWindowSize(renderer.window(), &w, &h) || w <= 0 || h <= 0)
        return {renderer.width(), renderer.height()};
    return {w, h};
}

inline bool graphic_control(int row) {
    return row >= firstGraphic && row < graphicEnd;
}

inline int choices(int row) {
    if (graphic_control(row))
        return int(graphicChoices[row - firstGraphic].count);
    switch (row) {
    case 2:
        return static_cast<int>(resolutions.size()) + 1;
    case 3:
        return static_cast<int>(WorldSettings::targets.size());
    case 4:
        return static_cast<int>(viewDistances.size()) + 1;
    case 5:
        return static_cast<int>(viewFovs.size()) + 1;
    case 8:
        return static_cast<int>(hazeNames.size());
    case mouseSensitivityRow:
    case stickSensitivityRow:
        return static_cast<int>(WorldSettings::sensitivityPresets.size()) + 1;
    case antialiasingRow:
        return static_cast<int>(antialiasingChoices.size());
    case lightingRow:
        return static_cast<int>(lightingPresets.size());
    case contactRow:
        return static_cast<int>(contactNames.size());
    case walkingBobRow:
        return static_cast<int>(walkingBobNames.size());
    default:
        return 0;
    }
}

inline int chosen(int row, const Renderer &renderer, const WorldSettings &settings, float fov) {
    if (row == 2) {
        const auto size = display_size(renderer);
        const auto found = std::find_if(resolutions.begin(), resolutions.end(), [&](const auto s) {
            return size.width == s.width && size.height == s.height;
        });
        return static_cast<int>(found - resolutions.begin());
    }
    if (row == 3)
        return static_cast<int>(settings.target);
    if (row == 4)
        return static_cast<int>(
            std::find(viewDistances.begin(), viewDistances.end(), settings.renderDistance) -
            viewDistances.begin());
    if (row == 8)
        return static_cast<int>(settings.haze);
    if (row == mouseSensitivityRow || row == stickSensitivityRow) {
        const auto value = row == mouseSensitivityRow ? settings.mouseSensitivity : settings.stickSensitivity;
        const auto &presets = WorldSettings::sensitivityPresets;
        return static_cast<int>(std::ranges::find(presets, value) - presets.begin());
    }
    if (row == antialiasingRow)
        return static_cast<int>(std::ranges::find(antialiasingChoices, settings.antialiasing) -
                                antialiasingChoices.begin());
    if (row == walkingBobRow)
        return static_cast<int>(settings.walkingBob);
    if (graphic_control(row))
        return int(settings.graphics[row - firstGraphic]);
    if (row == lightingRow)
        return settings.lighting_index();
    if (row == contactRow)
        return static_cast<int>(settings.contactLevel);
    return static_cast<int>(std::find(viewFovs.begin(), viewFovs.end(), static_cast<int>(fov)) -
                            viewFovs.begin());
}

inline std::string choice_label(int row, int item, std::string_view = {}) {
    const auto i = static_cast<std::size_t>(item);
    if (graphic_control(row))
        return std::string(graphicChoices[row - firstGraphic].values[i]);
    switch (row) {
    case 2:
        return i == resolutions.size() ? "Custom..."
                                       : size_label(resolutions[i].width, resolutions[i].height);
    case 3:
        return rate_label(WorldSettings::targets[i]);
    case 4:
        return i == viewDistances.size() ? "Custom..." : std::to_string(viewDistances[i]) + " m";
    case 8:
        return std::string(hazeNames[i]);
    case mouseSensitivityRow:
    case stickSensitivityRow:
        if (i == WorldSettings::sensitivityPresets.size())
            return "Custom...";
        return std::to_string(WorldSettings::sensitivityPresets[i]) +
               (WorldSettings::sensitivityPresets[i] == 100 ? "% (default)" : "%");
    case antialiasingRow:
        return i == 0 ? "Off" : i == 1 ? "2x MSAA" : i == 2 ? "4x MSAA" : "8x MSAA";
    case walkingBobRow:
        return std::string(walkingBobNames[i]);
    case lightingRow:
        return i < lightingPresets.size() ? std::string(lightingPresets[i].name) : "Custom";
    case contactRow:
        return std::string(contactNames[i]);
    default:
        return i == viewFovs.size() ? "Custom..." : std::to_string(viewFovs[i]) + " deg";
    }
}

class SettingEditor {
  public:
    EditField field{};
    DropdownCursor dropdown;
    int focus = 0;
    std::optional<int> returnChoice;
    PausePages pages;
    AdvisorSnapshot advisor;
    SampleChoices samples;
    std::optional<DisplayTrial> trial;
    bool resetPending{};
    bool mouseNavigation = false;
    std::string input, message;

    void group_settings(const Renderer &renderer, bool online, bool worldClock) {
        pages.enabled = true;
        pages.lightingPreset = "Ultra";
        pages.contactLabel = "Contact shading";
        pages.online = online;
        pages.allowClock = !online && worldClock;
        samples.filter([&](Antialiasing mode) { return renderer.supports_antialiasing(mode); });
    }

    [[nodiscard]] int count(int row) const { return row == antialiasingRow ? samples.count : choices(row); }
    [[nodiscard]] int current(int row, const Renderer &renderer, const WorldSettings &settings, float fov) const {
        return row == antialiasingRow ? samples.index(settings.antialiasing) : chosen(row, renderer, settings, fov);
    }
    [[nodiscard]] DropdownLayout list(const MenuLayout &body) const {
        const int anchor = pages.enabled ? pages.row_of(dropdown.row) : dropdown.row;
        return {body, anchor, count(dropdown.row)};
    }

    bool resize(SDL_Window *window, WorldSettings &settings, WorldSettings::Size size) {
        WorldSettings::Size old{};
        if (!SDL_GetWindowSize(window, &old.width, &old.height) ||
            !SDL_SetWindowSize(window, size.width, size.height)) {
            message = SDL_GetError();
            return false;
        }
        if (pages.enabled && (old.width != size.width || old.height != size.height)) {
            trial = DisplayTrial{old, size};
            returnChoice = 0;
        } else {
            settings.window = size;
        }
        return true;
    }

    void finish_trial(SDL_Window *window, WorldSettings &settings, bool keep) {
        if (!trial) return;
        if (keep && trial->remaining(SDL_GetTicks()))
            settings.window = trial->next;
        else if (!SDL_SetWindowSize(window, trial->previous.width, trial->previous.height) || !SDL_SyncWindow(window))
            message = "Could not restore the previous window size";
        trial.reset();
        returnChoice.reset();
    }

    void prepare_trial(Renderer &renderer, WorldSettings &settings) {
        if (!trial) return;
        try {
            renderer.prepare_window_targets();
            trial->next = display_size(renderer);
            trial->deadline = SDL_GetTicks() + 15000;
        } catch (const std::runtime_error &) {
            message = "The display could not use this resolution.";
            finish_trial(renderer.window(), settings, false);
        }
    }

    void begin(SDL_Window *window, EditField which) {
        field = which;
        input.clear();
        message.clear();
        SDL_StartTextInput(window);
    }

    void finish(SDL_Window *window) {
        field = EditField::none;
        message.clear();
        SDL_StopTextInput(window);
    }

    void open_choice(int row, const Renderer &renderer, const WorldSettings &settings, float fov) {
        if (pages.enabled && !pages.reveal(row)) return;
        focus = row;
        message.clear();
        dropdown.start(row, current(row, renderer, settings, fov), count(row));
    }

    void apply(SDL_Window *window, WorldSettings &settings, float &fov) {
        if (field == EditField::resolution) {
            const auto size = WorldSettings::parseSize(input);
            if (!size) {
                message = "Use WIDTHxHEIGHT (640-8192 by 360-8192)";
                return;
            }
            if (!resize(window, settings, *size)) return;
        } else if (field == EditField::renderDistance) {
            const auto metres = WorldSettings::parseRenderDistance(input);
            if (!metres) {
                message = "Enter a whole distance in " + distance_range();
                return;
            }
            settings.renderDistance = *metres;
        } else if (field == EditField::fov) {
            const auto value = WorldSettings::number(input);
            if (value < 55 || value > 100) {
                message = "Enter a field of view from 55 to 100";
                return;
            }
            fov = static_cast<float>(value);
        } else if (field == EditField::mouseSensitivity || field == EditField::stickSensitivity) {
            const auto value = WorldSettings::parseSensitivity(input);
            if (!value) {
                message = "Enter a whole number in " + sensitivity_range();
                return;
            }
            if (field == EditField::mouseSensitivity)
                settings.mouseSensitivity = *value;
            else
                settings.stickSensitivity = *value;
        }
        finish(window);
    }

    void pick(SDL_Window *window, WorldSettings &settings, float &fov) {
        const int row = dropdown.row;
        const auto i = static_cast<std::size_t>(dropdown.item);
        dropdown.cancel();
        if (graphic_control(row)) {
            if (i < graphicChoices[row - firstGraphic].count)
                settings.graphics[row - firstGraphic] = static_cast<unsigned>(i);
            return;
        }
        switch (row) {
        case 2:
            if (i == resolutions.size())
                begin(window, EditField::resolution);
            else
                resize(window, settings, resolutions[i]);
            break;
        case 3:
            settings.target = i;
            break;
        case 4:
            if (i == viewDistances.size())
                begin(window, EditField::renderDistance);
            else
                settings.renderDistance = viewDistances[i];
            break;
        case 5:
            if (i == viewFovs.size())
                begin(window, EditField::fov);
            else
                fov = static_cast<float>(viewFovs[i]);
            break;
        case 8:
            settings.haze = i;
            break;
        case mouseSensitivityRow:
        case stickSensitivityRow:
            if (i == WorldSettings::sensitivityPresets.size())
                begin(window, row == mouseSensitivityRow ? EditField::mouseSensitivity : EditField::stickSensitivity);
            else if (row == mouseSensitivityRow)
                settings.mouseSensitivity = WorldSettings::sensitivityPresets[i];
            else
                settings.stickSensitivity = WorldSettings::sensitivityPresets[i];
            break;
        case antialiasingRow:
            settings.antialiasing = samples.modes[i];
            break;
        case lightingRow:
            settings.choose_lighting(i);
            break;
        case contactRow:
            settings.contactLevel = i;
            settings.contactOverride = true;
            break;
        case walkingBobRow:
            settings.walkingBob = static_cast<WalkingBob>(i);
            break;
        }
    }
};

inline MenuLayout settings_layout(const Renderer &renderer, bool standalone = false, bool controls = false) {
    return menu_layout(renderer, setting_rows(standalone, controls), settingsStep);
}

struct PauseInput {
    bool consumed = false;
    SDL_Scancode action = SDL_SCANCODE_UNKNOWN;
    bool returnToPicker = false;
};

inline PauseInput page_input(SettingEditor &editor, const Renderer &renderer, WorldSettings &settings,
                             float fov, const SDL_Event &event, const MenuLayout &layout, bool confirm) {
    auto &nav = editor.pages;
    int action = -1;
    if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && event.button.button == SDL_BUTTON_LEFT) {
        const auto point = drawable_pointer(renderer, event.button.x, event.button.y);
        const auto rail = nav.rail_hit(layout, point.x, point.y);
        const int row = layout.hit(point.x, point.y);
        if (rail >= 0) {
            nav.select_group(rail);
            if (rail == PausePages::back) nav.close_page();
            editor.message.clear();
            return {true};
        }
        if (row < 0) return {true};
        if (nav.settings) {
            if (row >= static_cast<int>(nav.items(nav.page).size())) return {true};
            nav.inPage = true;
            nav.rail = nav.page;
            nav.selected[nav.page] = row;
        } else {
            nav.home = row;
        }
        action = nav.activate();
    } else if (event.type == SDL_EVENT_KEY_DOWN) {
        const auto key = event.key.scancode;
        editor.message.clear();
        if (key == SDL_SCANCODE_UP || key == SDL_SCANCODE_DOWN || key == SDL_SCANCODE_TAB) {
            const bool reverse = key == SDL_SCANCODE_UP || (key == SDL_SCANCODE_TAB && (event.key.mod & SDL_KMOD_SHIFT));
            nav.move(reverse ? -1 : 1);
        } else if (event.key.repeat) {
            return {true};
        } else if (key == SDL_SCANCODE_ESCAPE && nav.settings) {
            if (nav.page == 1 && nav.graphicsSection)
                nav.graphics_page(nav.graphicsSection == 1 ? 0 : 1);
            else
                nav.close_page();
        } else if (key == SDL_SCANCODE_LEFT && nav.settings) {
            nav.select_group(nav.page);
        } else if (key == SDL_SCANCODE_RIGHT && nav.settings && nav.rail != PausePages::back) {
            nav.inPage = true;
        } else if (confirm) {
            action = nav.activate();
        } else if (key == SDL_SCANCODE_S && !nav.settings) {
            nav.home = 1;
            action = nav.activate();
        } else if (key == SDL_SCANCODE_W) {
            action = walkingBobRow;
        } else {
            const auto hotkey = std::ranges::find(settingKeys, key);
            if (hotkey == settingKeys.end()) return {};
            action = static_cast<int>(hotkey - settingKeys.begin());
            if (action != 0 && action != leaveRow && action != controlsRow && !nav.reveal(action))
                return {true}; // No local clock controls on an authoritative or fixed-time world.
        }
    } else {
        return {};
    }
    if (action >= detailRow && action <= graphicsBackRow) {
        nav.graphics_page(action == detailRow       ? 1
                          : action == advancedRow   ? 2
                          : action == advisorRow    ? 3
                          : nav.graphicsSection > 1 ? 1
                                                    : 0);
    } else if (action == resetRow) {
        editor.resetPending = true;
        editor.returnChoice = 0;
    } else if (action == streamRow) {
        return {true, SDL_SCANCODE_P};
    } else if (action == windowModeRow) {
        return {true, SDL_SCANCODE_F10};
    } else if (action == walkingBobRow || action == lightingRow || action == contactRow ||
               graphic_control(action)) {
        editor.open_choice(action, renderer, settings, fov);
    } else if (action >= 0) {
        return {true, settingKeys[static_cast<std::size_t>(action)]};
    }
    return {true};
}

inline PauseInput pause_input(SettingEditor &state, Renderer &renderer,
                              WorldSettings &settings, float &fov, const SDL_Event &event,
                              bool standalone = false, bool controls = false) {
    const bool pressed = event.type == SDL_EVENT_KEY_DOWN;
    if (pressed)
        state.mouseNavigation = false;
    else if (event.type == SDL_EVENT_MOUSE_MOTION || event.type == SDL_EVENT_MOUSE_BUTTON_DOWN)
        state.mouseNavigation = true;
    const bool click =
        event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && event.button.button == SDL_BUTTON_LEFT;
    const auto key = pressed ? event.key.scancode : SDL_SCANCODE_UNKNOWN;
    const bool confirm =
        key == SDL_SCANCODE_RETURN || key == SDL_SCANCODE_KP_ENTER || key == SDL_SCANCODE_SPACE;
    if (state.returnChoice) {
        const auto resolve = [&](bool yes) -> PauseInput {
            state.returnChoice.reset();
            if (state.trial) {
                state.finish_trial(renderer.window(), settings, yes);
                return {true};
            }
            if (state.resetPending) {
                state.resetPending = false;
                return {true, yes ? SDL_SCANCODE_DELETE : SDL_SCANCODE_UNKNOWN};
            }
            return {true, SDL_SCANCODE_UNKNOWN, yes};
        };
        if (click) {
            const int row = menu_hit(menu_layout(renderer, 2, dialogStep), renderer,
                                     event.button.x, event.button.y);
            if (row >= 0) return resolve(row == 1);
        } else if (pressed && !event.key.repeat) {
            if (confirm || key == SDL_SCANCODE_Y)
                return resolve(key == SDL_SCANCODE_Y || *state.returnChoice == 1);
            if (key == SDL_SCANCODE_ESCAPE || key == SDL_SCANCODE_N)
                return resolve(false);
            else if (key == SDL_SCANCODE_TAB || key == SDL_SCANCODE_UP || key == SDL_SCANCODE_DOWN)
                *state.returnChoice = 1 - *state.returnChoice;
        }
        return {true};
    }
    if (state.field != EditField::none) {
        if (event.type == SDL_EVENT_TEXT_INPUT) {
            const std::string_view text(event.text.text);
            state.input.append(text.substr(0, 25 - state.input.size()));
            state.message.clear();
        }
        if (pressed) {
            if (key == SDL_SCANCODE_BACKSPACE && !state.input.empty()) {
                state.input.pop_back();
                state.message.clear();
            }
            if (key == SDL_SCANCODE_ESCAPE)
                state.finish(renderer.window());
            if (!event.key.repeat && (key == SDL_SCANCODE_RETURN || key == SDL_SCANCODE_KP_ENTER)) {
                state.apply(renderer.window(), settings, fov);
                state.prepare_trial(renderer, settings);
            }
        }
        return {true};
    }

    const auto layout = state.pages.enabled
        ? state.pages.layout(static_cast<float>(renderer.width()), static_cast<float>(renderer.height()))
        : settings_layout(renderer, standalone, controls);
    const int rows = layout.rows;
    if (state.dropdown.open()) {
        const int count = state.count(state.dropdown.row);
        const auto pick = [&] {
            state.pick(renderer.window(), settings, fov);
            state.prepare_trial(renderer, settings);
        };
        if (click || event.type == SDL_EVENT_MOUSE_MOTION) {
            const auto position =
                drawable_pointer(renderer, click ? event.button.x : event.motion.x,
                                 click ? event.button.y : event.motion.y);
            const int item = state.list(layout).hit(position.x, position.y);
            if (item >= 0) {
                state.dropdown.item = item;
                if (click)
                    pick();
            } else if (click)
                state.dropdown.cancel();
        } else if (event.type == SDL_EVENT_MOUSE_WHEEL && state.pages.enabled && event.wheel.y != 0.F) {
            state.dropdown.move(event.wheel.y > 0.F ? -1 : 1, count);
        } else if (pressed) {
            if (key == SDL_SCANCODE_ESCAPE)
                state.dropdown.cancel();
            else if (key == SDL_SCANCODE_TAB) {
                state.dropdown.cancel();
                const int offset = event.key.mod & SDL_KMOD_SHIFT ? -1 : 1;
                if (state.pages.enabled) state.pages.move(offset);
                else state.focus = (state.focus + rows + offset) % rows;
            } else if (key == SDL_SCANCODE_UP || key == SDL_SCANCODE_DOWN)
                state.dropdown.move(key == SDL_SCANCODE_UP ? -1 : 1, count);
            else if (key == SDL_SCANCODE_HOME || key == SDL_SCANCODE_END)
                state.dropdown.item = key == SDL_SCANCODE_HOME ? 0 : count - 1;
            else if (confirm && !event.key.repeat)
                pick();
        }
        return {true};
    }

    if (state.pages.enabled)
        return page_input(state, renderer, settings, fov, event, layout, confirm);

    if (click) {
        const int row = menu_hit(layout, renderer, event.button.x, event.button.y);
        if (row >= 0) {
            state.focus = row;
            return {true, settingKeys[static_cast<std::size_t>(row)]};
        }
        return {true};
    }
    if (pressed &&
        (key == SDL_SCANCODE_TAB || key == SDL_SCANCODE_UP || key == SDL_SCANCODE_DOWN)) {
        const bool back =
            key == SDL_SCANCODE_UP || (key == SDL_SCANCODE_TAB && (event.key.mod & SDL_KMOD_SHIFT));
        state.focus = (state.focus + rows + (back ? -1 : 1)) % rows;
        return {true};
    }
    if (confirm)
        return {true, event.key.repeat ? SDL_SCANCODE_UNKNOWN
                                       : settingKeys[static_cast<std::size_t>(state.focus)]};
    return {};
}

inline void draw_settings_rail(DrawList &ui, const Renderer &renderer, const MenuLayout &body,
                               const SettingEditor &editor) {
    const auto &nav = editor.pages;
    const float s = body.scale, rail = PausePages::railWidth * s, x = body.x - rail;
    menu_sheet(ui, x, body.y, body.width() + rail, body.height(), s, true);
    const auto rule = ui_neutral(.78F, .15F);
    ui.rect(body.x, body.y + 16.F*s, s, body.height() - 32.F*s, rule);
    ui.text(x + 22.F*s, body.y + 20.F*s, "Settings", 2.45F*s, menuMuted);
    constexpr std::array<std::string_view, 4> heading{"Graphics", "Lighting detail", "Advanced",
                                                      "Performance advisor"};
    menu_text(ui, body, 22.F, 18.F,
              nav.page == 1 ? heading[nav.graphicsSection] : pauseCategories[nav.page], 2.7F,
              menuText);
    ui.rect(body.left(), body.y + 58.F*s, body.right() - body.left(), s, rule);
    int hover = -1;
    if (editor.mouseNavigation && !editor.dropdown.open() && editor.field == EditField::none) {
        float mx{}, my{};
        SDL_GetMouseState(&mx, &my);
        const auto point = drawable_pointer(renderer, mx, my);
        hover = nav.rail_hit(body, point.x, point.y);
    }
    for (int i = 0; i <= PausePages::back; ++i) {
        const auto label = i == PausePages::back ? std::string_view{"Back   Esc"} : pauseCategories[i];
        const float top = body.rowTop(i), height = body.rowHeight();
        const bool selected = i == nav.page;
        const bool focused = i == hover || (hover < 0 && !nav.inPage && i == nav.rail);
        if (selected || focused)
            hud_rounded_fill(ui, x + 12.F*s, top, rail - 24.F*s, height, 6.F*s,
                             focused ? ui_neutral(.56F,.38F) : ui_neutral(.48F,.18F));
        if (selected)
            ui.rect(x + 12.F*s, top + 8.F*s, 2.F*s, height - 16.F*s, menuAccent);
        const float size = std::min(1.64F*s, (rail - 46.F*s) / std::max(1.F, ui.text_width(label, 1.F)));
        ui.text(x + 23.F*s, top + (height - 8.F*size)*.5F, std::string(label), size,
                selected || focused ? menuText : menuMuted);
    }
}

inline std::string graphics_projection(const Renderer &renderer, const WorldSettings &settings,
                                       const WorldSettings *before = nullptr) {
    const auto estimate = [&](const WorldSettings &s) {
        return scattering_cost(s.graphics, renderer.width(), renderer.height());
    };
    const auto value = estimate(settings);
    const auto samples = [](const ScatteringCost &cost) {
        return std::to_string(cost.samples / 1000000) + "." +
               std::to_string(cost.samples / 100000 % 10) + "M";
    };
    const auto memory = [](const ScatteringCost &cost) {
        return std::to_string((cost.bytes + 524288) >> 20);
    };
    if (before) {
        const auto was = estimate(*before);
        if (was.samples != value.samples || was.views != value.views)
            return "Air max   " + samples(was) + " to " + samples(value) + " steps   " +
                   std::to_string(was.views) + " to " + std::to_string(value.views) + " views   ~" +
                   memory(was) + " to " + memory(value) + " MiB";
    }
    if (!value.samples)
        return "Scattering off   No ray samples or local shadow passes";
    return "Air   " + samples(value) + " steps max   " + std::to_string(value.views) +
           " views max   ~" + memory(value) + " MiB incl. depth";
}

inline void draw_advisor(DrawList &ui, const MenuLayout &menu, const Renderer &renderer,
                         const SettingEditor &editor, const WorldSettings &settings) {
    const auto &sample = editor.advisor;
    const auto &t = sample.timing;
    const auto milliseconds = [](double value) {
        if (!(value > 0))
            return std::string{"Unavailable"};
        const auto tenths = std::lround(value * 10);
        return std::to_string(tenths / 10) + "." + std::to_string(tenths % 10) + " ms";
    };
    const auto budget = 1000. / sample.targetHz;
    auto line = [&](int i, std::string_view label, std::string value) {
        menu_row(ui, menu, i, label, {}, value, {}, false);
    };
    line(1, "Target frame",
         std::to_string(std::lround(sample.targetHz)) + " Hz / " + milliseconds(budget));
    const auto age = (SDL_GetTicks() - sample.sampleTime) / 1000;
    line(2, t.sequence ? "Frame avg (" + std::to_string(age) + "s ago)" : "Frame average",
         milliseconds(t.frameMs));
    line(3, "CPU main thread", milliseconds(t.mainThreadMs));
    line(4, "GPU 3D average", milliseconds(t.gpuMs));
    line(5, "VRAM used / budget",
         t.memory ? std::to_string(t.memory->usage_bytes >> 20) + " / " +
                        std::to_string(t.memory->budget_bytes >> 20) + " MiB"
                  : "Unavailable");
    auto tip = !t.sequence ? "Play for a few seconds to collect a sample."
               : t.memory && t.memory->usage_bytes > t.memory->budget_bytes * .9
                   ? "VRAM high. Reduce terrain detail or MSAA."
               : t.mainThreadMs > budget && t.mainThreadMs > t.gpuMs
                   ? "CPU busy. Try a shorter render distance."
               : t.gpuMs > budget         ? "GPU busy. Reduce scattering size or MSAA."
               : t.frameMs > budget * 1.1 ? "Below target. Check frame cap and streaming."
                                          : "Frame time near or below target.";
    const auto fit = [&](float offset, std::string text, Color color) {
        const auto size = std::min(1.5F, 420.F / std::max(1.F, ui.text_width(text, 1.F)));
        menu_text(ui, menu, 22.F, MenuLayout::header + 6 * menu.step + offset, text, size, color);
    };
    fit(1, tip, menuText);
    const auto status = renderer.graphics_status();
    fit(22,
        status.failure.empty() ? graphics_projection(renderer, settings)
                               : std::string(status.failure),
        menuMuted);
}

inline void draw_settings(DrawList &ui, const Renderer &renderer, const std::string &title,
                          std::string_view worldDate, const WorldSettings &settings,
                          const SettingEditor &editor, float fov, bool recording, unsigned markers,
                          bool standalone = false, bool controls = false,
                          std::string_view mouseButtonsLabel = "Warrior mouse buttons") {
    if (editor.returnChoice) {
        const auto confirm = menu_layout(renderer, 2, dialogStep);
        const int hovered = menu_hover(confirm, renderer);
        const int focus = hovered >= 0 && editor.mouseNavigation ? hovered : *editor.returnChoice;
        if (editor.trial) {
            menu_panel(ui, confirm, "Keep this resolution?",
                       "Restoring the previous size in " + std::to_string(editor.trial->remaining(SDL_GetTicks())) + " s");
            menu_row(ui, confirm, 0, "Restore previous size", "N", {}, {}, focus == 0);
            menu_row(ui, confirm, 1, "Keep this size", "Y", {}, {}, focus == 1);
        } else if (editor.resetPending) {
            menu_panel(ui, confirm, "Reset all preferences?", "Resets display, sound, controls and bindings. Saves are safe.");
            menu_row(ui, confirm, 0, "Keep my preferences", "N", {}, {}, focus == 0);
            menu_row(ui, confirm, 1, "Restore defaults", "Y", {}, {}, focus == 1);
        } else {
            menu_panel(ui, confirm, editor.pages.enabled ? "Leave game?" :
                       standalone ? "Quit Dangerous Cavern?" : "Return to Main Menu?",
                       editor.pages.online ? "Disconnect from the server." : editor.pages.enabled ?
                       "This will end your current run." : "Progress in this world will be lost.");
            menu_row(ui, confirm, 0, "No, stay here", "N", {}, {}, focus == 0);
            menu_row(ui, confirm, 1, "Yes, leave world", "Y", {}, {}, focus == 1);
        }
        return;
    }
    const auto &nav = editor.pages;
    const auto menu = nav.enabled
        ? nav.layout(static_cast<float>(renderer.width()), static_cast<float>(renderer.height()))
        : settings_layout(renderer, standalone, controls);
    if (nav.enabled && nav.settings)
        draw_settings_rail(ui, renderer, menu, editor);
    else
        menu_panel(ui, menu, nav.online ? "Game menu" : "Paused",
                   nav.online ? "Multiplayer   /   The world is still running." : title);
    if (!nav.settings && settings.showGameTime) {
        constexpr float dateSize = 2.F;
        const auto dateX = MenuLayout::panelWidth - 22.F - ui.text_width(worldDate, dateSize);
        menu_text(ui, menu, dateX, 24.F, worldDate, dateSize, menuAccent);
    }
    const int hovered = menu_hover(menu, renderer);
    if (nav.enabled && !nav.settings) {
        constexpr std::array names{"Resume", "Settings", "Controls", "Leave game"};
        constexpr std::array keys{"Esc", "S", "K", "F8"};
        const int focus = hovered >= 0 && editor.mouseNavigation ? hovered : nav.home;
        for (int i = 0; i < PausePages::mainRows; ++i)
            menu_row(ui, menu, i, names[i], keys[i], {}, {}, focus == i);
        return;
    }
    auto row = [&](int index, std::string_view label, std::string_view key, std::string value = {},
                   bool select = false) {
        const int position = nav.enabled ? nav.row_of(index) : index;
        if (position < 0) return;
        const bool hover = hovered >= 0 && editor.mouseNavigation && !editor.dropdown.open() &&
                           editor.field == EditField::none;
        const int focused = nav.enabled ? (nav.inPage ? nav.selected[nav.page] : -1) : editor.focus;
        menu_row(ui, menu, position, label, key, value, {}, (hover ? hovered : focused) == position,
                 index == 0, select, index == lightingRow);
    };
    row(0, "Resume", "Esc");
    row(1, "Show FPS", "1", settings.showFps ? "On" : "Off");
    const auto size = display_size(renderer);
    row(2, "Resolution", "2",
        editor.field == EditField::resolution ? editor.input + "_"
                                              : size_label(size.width, size.height),
        true);
    row(3, "Frame cap", "3", rate_label(settings.targets[settings.target]), true);
    if (nav.enabled && nav.offerWindowMode)
        row(windowModeRow, "Display mode", "F10",
            renderer.window() && (SDL_GetWindowFlags(renderer.window()) & SDL_WINDOW_FULLSCREEN)
                ? "Borderless" : "Windowed");
    row(4, "Render distance", "4",
        editor.field == EditField::renderDistance ? editor.input + "_"
                                                  : std::to_string(settings.renderDistance) + " m",
        true);
    row(5, "Field of view", "5",
        editor.field == EditField::fov ? editor.input + "_"
                                       : std::to_string(static_cast<int>(fov)) + " deg",
        true);
    row(6, recording ? "Stop and save trace" : "Record trace", "F6");
    row(7, "Mark trace", "F7", std::to_string(markers));
    row(8, "Haze", "6", std::string(hazeNames[settings.haze]), true);
    row(9, "Day/night cycle", "7", settings.dayNight ? "On" : "Off");
    const auto volume = [](float value) {
        return std::to_string(static_cast<int>(std::lround(value * 100.F))) + "%";
    };
    row(10, "Master volume", "8", volume(settings.sound.master));
    row(11, "Effects volume", "9", volume(settings.sound.effects));
    row(12, "Ambience volume", "0", volume(settings.sound.ambience));
    row(13, "Audio output", "F11", settings.sound.mono ? "Mono" : "Stereo");
    row(14, "Invert vertical look", "I", settings.invertY ? "On" : "Off");
    row(mouseSensitivityRow, "Mouse sensitivity", "L",
        editor.field == EditField::mouseSensitivity ? editor.input + "_"
                                                    : std::to_string(settings.mouseSensitivity) + "%",
        true);
    row(stickSensitivityRow, "Stick sensitivity", "G",
        editor.field == EditField::stickSensitivity ? editor.input + "_"
                                                    : std::to_string(settings.stickSensitivity) + "%",
        true);
    const auto aa = chosen(antialiasingRow, renderer, settings, fov);
    const auto actual = renderer.antialias_samples();
    auto aaLabel = choice_label(antialiasingRow, aa);
    if (nav.enabled)
        aaLabel = actual == 1 ? "Off" : std::to_string(actual) + "x MSAA";
    else if (actual != (1 << aa))
        aaLabel += actual == 1 ? " (off active)" : " (" + std::to_string(actual) + "x active)";
    row(antialiasingRow, "Anti-aliasing", "F2", std::move(aaLabel), true);
    if (nav.enabled && !nav.lightingPreset.empty()) {
        row(lightingRow, "Lighting", {}, choice_label(lightingRow, settings.lighting_index()),
            true);
        row(contactRow, nav.contactLabel, {},
            settings.contactOverride || settings.enhancedLighting
                ? std::string(contactNames[settings.contactLevel])
                : "Game",
            true);
        row(detailRow, "Lighting detail", {}, "Open...");
        row(advancedRow, "Advanced", {}, "Open...");
        row(advisorRow, "Performance advisor", {}, "Open...");
        row(graphicsBackRow, "Back", "Esc");
        for (int control = 0; control < int(controlCount); ++control)
            row(firstGraphic + control, graphicChoices[control].label, {},
                choice_label(firstGraphic + control, int(settings.graphics[control])), true);
        if (nav.page == 1 && nav.graphicsSection == 3)
            draw_advisor(ui, menu, renderer, editor, settings);
    }
    row(showCoordinatesRow, "Show Coordinates", "C", settings.showCoordinates ? "On" : "Off");
    row(showGameTimeRow, "Show Game Time", "T", settings.showGameTime ? "On" : "Off");
    row(20, standalone ? "Quit game" : "Return to Main Menu", "F8");
    row(21, nav.enabled ? "Reset all preferences" : "Reset preferences", "Del");
    if (standalone)
        row(cavernHandednessRow, mouseButtonsLabel, "H",
            settings.cavernWarriorLeftHanded ? "Left-handed" : "Right-handed");
    if (standalone) row(heldDetailsRow, "Held item details", "V", settings.showHeldDetails ? "On":"Off");
    if (standalone && controls) row(controlsRow, nav.enabled ? "Key bindings" : "Controls", "K");
    if (nav.enabled)
        row(walkingBobRow, "Walking bob", "W", std::string(walkingBobNames[static_cast<std::size_t>(settings.walkingBob)]), true);

    if (nav.enabled && nav.offerStreaming) row(streamRow, "Terrain streaming", "P", "Edit...");
    std::string hint = title == mode_name(WorldMode::mini)
                           ? "Mini stays four columns"
                           : nav.offerStreaming ? "P   Terrain streaming   /   Next world load" : "Fixed terrain window";
    if (nav.enabled) {
        hint = "Left / Right switch columns    Enter selects    Esc goes back";
        if (nav.page == 1)
            hint = "Anti-aliasing shows the active mode supported by this device.";
        if (nav.page == 5 && !nav.allowClock)
            hint = nav.online ? "The server controls the time of day." : "Time of day is fixed in this area.";
    }
    if (!editor.message.empty())
        hint = editor.message;
    else if (editor.field == EditField::renderDistance)
        hint = std::to_string(settings.renderDistance) + " m now | " + distance_range() +
               " | Enter / Esc";
    else if (editor.field == EditField::mouseSensitivity || editor.field == EditField::stickSensitivity)
        hint = sensitivity_range() + " | Enter to apply | Esc to cancel";
    else if (editor.field != EditField::none)
        hint = "Type a value | Enter to apply | Esc to cancel";
    else if (editor.dropdown.open())
        hint = "Up / Down to choose | Enter applies | Esc closes";
    if (nav.enabled && nav.page == 1 && editor.message.empty() && editor.field == EditField::none) {
        const auto entries = nav.items(1);
        const int index = editor.mouseNavigation && hovered >= 0 ? hovered : nav.selected[1];
        int action = index >= 0 && index < int(entries.size()) ? entries[index] : -1;
        if (editor.dropdown.open())
            action = editor.dropdown.row;
        if (graphic_control(action))
            hint = graphicChoices[action - firstGraphic].help;
        else if (action == lightingRow)
            hint = "Presets set lighting and render scale. Terrain stays separate.";
        else if (action == antialiasingRow)
            hint = "GPU + VRAM   MSAA smooths edges. Lower it to save memory.";
        else if (action == streamRow)
            hint = "CPU + VRAM   Controls terrain streaming independently.";
        else if (action == 4)
            hint = "CPU + GPU   Shorter views reduce visible terrain.";
        else if (action == 8)
            hint = "Distance haze softens the horizon. Low GPU cost.";
        else if (action == contactRow)
            hint = "GPU medium   Darken creases and nearby contact points.";
        else if (action == detailRow)
            hint = "Shadows, glow, scattering, advanced controls and advisor.";
        else if (action == advisorRow)
            hint = "View the last gameplay sample before pausing.";
        else if (action == graphicsBackRow) {
            hint = "Esc returns to the previous graphics page.";
            if (nav.graphicsSection == 3) {
                const auto status = renderer.graphics_status();
                hint = "Active   " + std::to_string(status.active.scenePercent) + "%   " +
                       std::to_string(status.active.air.steps) + " samples   " +
                       std::to_string(status.localShadowViews) + " local views   Esc back";
            }
        }
        if (editor.dropdown.open() && (graphic_control(action) || action == lightingRow)) {
            auto preview = settings;
            if (action == lightingRow)
                preview.choose_lighting(editor.dropdown.item);
            else
                preview.graphics[action - firstGraphic] = unsigned(editor.dropdown.item);
            const auto control = action - firstGraphic;
            if (control == sunQuality) {
                constexpr std::array costs{"Authored sun shadows", "No sun map or sunlight shafts",
                                           "GPU   1024 x 1024 shadow map   ~4 MiB",
                                           "GPU   2048 x 2048 shadow map   ~16 MiB",
                                           "GPU   4096 x 4096 shadows across 96 m   ~64 MiB",
                                           "GPU   8192 x 8192 shadows across 128 m   ~256 MiB"};
                hint = costs[editor.dropdown.item];
            } else if (control == sceneScale || (action == lightingRow && preview.graphics[sceneScale])) {
                const auto percent = scaleFor[preview.graphics[sceneScale]];
                const auto x = (renderer.width() * percent + 99) / 100;
                const auto y = (renderer.height() * percent + 99) / 100;
                const auto samples = renderer.antialias_samples();
                const auto mb = percent == 100 ? 0 : (std::uint64_t(x) * y * 4 *
                    (1 + samples + (samples > 1 ? samples : 0)) + 524288) >> 20;
                hint = "Scene " + std::to_string(x) + " x " + std::to_string(y) +
                       "   +" + std::to_string(mb) + " MiB color/depth before bloom";
            } else if (action == lightingRow || control == airStrength || control == airSteps ||
                       control == airLights || control == airScale || control == localDetail)
                hint = graphics_projection(renderer, preview, &settings);
        }
    }
    const auto line = hint.size() > 68 ? hint.substr(0, 65) + "..." : hint;
    menu_text(ui, menu, 22, MenuLayout::header + menu.rows * menu.step + 8, line, 1.3F,
              menuMuted);

    if (!editor.dropdown.open())
        return;
    const auto list = editor.list(menu);
    const auto s = list.scale;
    menu_sheet(ui, list.x, list.y, list.width, list.height(), s, true);
    const auto current = editor.current(editor.dropdown.row, renderer, settings, fov);
    for (int i = 0; i < list.rows; ++i) {
        const float y = list.rowTop(i);
        if (i == editor.dropdown.item)
            hud_rounded_fill(ui, list.x + 4 * s, y + 2 * s, list.width - 8 * s, list.step - 4 * s,
                             5 * s, {.26F, .33F, .45F, .84F});
        const int choice = editor.dropdown.row == antialiasingRow ? static_cast<int>(editor.samples.modes[i]) : i;
        const auto label = choice_label(editor.dropdown.row, choice, nav.lightingPreset);
        float labelSize = 1.65F * s;
        if (editor.dropdown.row == lightingRow)
            labelSize *= std::min(1.F, (list.width - 30 * s) / std::max(1.F, ui.text_width(label, labelSize)));
        ui.text(list.x + 14 * s, y + 6 * s, label, labelSize,
                i == current ? menuAccent : menuText);
        if (i == current)
            ui.rect(list.x + list.width - 12 * s, y + 11 * s, 4 * s, 4 * s, menuAccent);
    }
}

} // namespace birch::app
