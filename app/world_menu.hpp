#pragma once

#include "../games/birch_demo/demo_worlds.hpp"

#include "birch/render.hpp"
#include "birch/world_scene.hpp"
#include "menu_layout.hpp"
#include "world_settings.hpp"
#include "preferences.hpp"
#include "world_gamepad.hpp"
#include "world_ui.hpp"

#include <SDL3/SDL.h>
#include <optional>

namespace birch::app {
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
                     bool select = false) {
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
        const float textWidth = ui.text_width(value, 1.65F * s);
        ui.text(x + w - (select ? 26.F : 12.F) * s - textWidth, y + (h - 13 * s) * .5F,
                std::string(value), 1.65F * s, select ? menuText : menuAccent);
    }
}

struct DemoWorldChoice {
    std::optional<WorldMode> legacyMode;
    std::string_view title, detail;
    bool dangerous{};
    bool tideglass{};
};
inline constexpr std::array realmModes{
    DemoWorldChoice{WorldMode::peaceful, "Peaceful Realm", "Woods, paths and the crossroads"},
    DemoWorldChoice{WorldMode::xtreme, "XTREME Mode", "Amplified terrain to explore"},
    DemoWorldChoice{WorldMode::mini, "Mini", "The Cove house and its garden"},
    DemoWorldChoice{WorldMode::mountainVista, "Mountain Vista", "A deck above a trail into the valley"},
    DemoWorldChoice{WorldMode::laboratory, "The Laboratory", "A suite of engine test chambers"},
    DemoWorldChoice{std::nullopt, "Hazardous Realm", "A Peruvian rainforest at night"},
    DemoWorldChoice{std::nullopt, "Dangerous Realm", "Lights in a cavern full of shadows", true},
    DemoWorldChoice{std::nullopt, "Tideglass Atoll", "Lagoon, sea arch, lighthouse and glider", false, true},
};
inline constexpr float realmStep = 54.F, settingsStep = 36.F;
inline constexpr int settingRows = 20, cavernHandednessRow = settingRows;
inline constexpr int setting_rows(bool standalone) noexcept { return settingRows + (standalone ? 1 : 0); }
inline constexpr int showCoordinatesRow = 16, showGameTimeRow = 17;
inline constexpr int antialiasingRow = 15;
inline constexpr std::array antialiasingChoices{Antialiasing::off, Antialiasing::msaa2,
                                               Antialiasing::msaa4, Antialiasing::msaa8};
inline constexpr int qualityPickerRow = static_cast<int>(realmModes.size());
inline constexpr int workerPickerRow = qualityPickerRow + 1;
inline constexpr int pickerRows = workerPickerRow + 1;
inline constexpr std::array settingKeys{
    SDL_SCANCODE_ESCAPE, SDL_SCANCODE_1,  SDL_SCANCODE_2,  SDL_SCANCODE_3, SDL_SCANCODE_4,
    SDL_SCANCODE_5,      SDL_SCANCODE_F6, SDL_SCANCODE_F7, SDL_SCANCODE_6,
    SDL_SCANCODE_7,      SDL_SCANCODE_8, SDL_SCANCODE_9,  SDL_SCANCODE_0, SDL_SCANCODE_F11,
    SDL_SCANCODE_I, SDL_SCANCODE_F2, SDL_SCANCODE_C, SDL_SCANCODE_T,
    SDL_SCANCODE_F8, SDL_SCANCODE_DELETE, SDL_SCANCODE_H};
static_assert(settingKeys.size() == setting_rows(true));

inline void draw_picker(Renderer &renderer, const MenuLayout &layout,
                        TerrainQuality quality = TerrainQuality::standard, std::size_t workerChoice = 0,
                        int focused = -1) {
    auto ui = make_world_ui();
    menu_panel(ui, layout, "Choose a world", "");
    draw_status_hud(ui, static_cast<float>(renderer.width()), BIRCH_HUD_VERSION);
    const int hovered = menu_hover(layout, renderer);
    for (std::size_t i = 0; i < realmModes.size(); ++i)
        menu_row(ui, layout, static_cast<int>(i), realmModes[i].title, std::to_string(i + 1),
                 {}, realmModes[i].detail,
                 hovered == static_cast<int>(i) || focused == static_cast<int>(i), i == 0);
    menu_row(ui, layout, qualityPickerRow, "Terrain quality", "Q",
             std::string(terrainQualityNames[quality_index(quality)]),
             "More detailed terrain, longer sightlines", hovered == qualityPickerRow ||
                 focused == qualityPickerRow);
    menu_row(ui, layout, workerPickerRow, "Terrain workers", "W",
             workerChoice ? std::to_string(workerChoice) : "Auto",
             "CPU cores for terrain builds", hovered == workerPickerRow ||
                 focused == workerPickerRow);
    menu_text(ui, layout, 22, MenuLayout::header + static_cast<float>(pickerRows) * realmStep + 8,
              "1-8 opens a world   |   Q quality   |   W workers", 1.3F, menuMuted);
    renderer.draw({{0, 0, 0}, {0, 0, 1}, 78, 48}, {}, ui);
}

inline void draw_loading(Renderer &renderer, std::string_view title, std::string_view status) {
    auto ui = make_world_ui();
    const auto layout = menu_layout(renderer, 1, settingsStep);
    menu_panel(ui, layout, title, "Loading world");
    draw_status_hud(ui, static_cast<float>(renderer.width()), status_title(title, BIRCH_HUD_VERSION));
    menu_row(ui, layout, 0, status);
    renderer.draw({{0, 0, 0}, {0, 0, 1}, 78, 48}, {}, ui);
}

inline std::optional<DemoWorldChoice> choose_mode(Renderer &renderer, PreferencesStore &preferences,
                                            WorldGamepad &gamepad) {
    auto &quality = preferences.current.quality;
    auto &workerChoice = preferences.current.workerChoice;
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
                if (key >= SDL_SCANCODE_1 && key <= SDL_SCANCODE_8)
                    index = key - SDL_SCANCODE_1;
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
                quality = static_cast<TerrainQuality>((quality_index(quality) + 1) %
                                                      terrainQualityNames.size());
                focused = index;
            } else if (index == workerPickerRow) {
                const auto it = std::find(terrainWorkerChoices.begin(), terrainWorkerChoices.end(),
                                          workerChoice);
                const auto next = static_cast<std::size_t>(it - terrainWorkerChoices.begin()) + 1;
                workerChoice = terrainWorkerChoices[next % terrainWorkerChoices.size()];
                focused = index;
            } else if (index >= 0 && index < qualityPickerRow) {
                return realmModes[static_cast<std::size_t>(index)];
            }
            if (index == qualityPickerRow || index == workerPickerRow)
                preferences.persist_changes(before);
        }
        draw_picker(renderer, layout, quality, workerChoice, focused);
        SDL_Delay(16);
    }
}

inline std::string distance_range() {
    return std::to_string(WorldSettings::minRenderDistance) + "-" +
           std::to_string(WorldSettings::maxRenderDistance) + " m";
}

enum class EditField { none, resolution, renderDistance, fov };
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

inline int choices(int row) {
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
    case antialiasingRow:
        return static_cast<int>(antialiasingChoices.size());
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
    if (row == antialiasingRow)
        return static_cast<int>(std::ranges::find(antialiasingChoices, settings.antialiasing) -
                                antialiasingChoices.begin());
    return static_cast<int>(std::find(viewFovs.begin(), viewFovs.end(), static_cast<int>(fov)) -
                            viewFovs.begin());
}

inline std::string choice_label(int row, int item) {
    const auto i = static_cast<std::size_t>(item);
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
    case antialiasingRow:
        return i == 0 ? "Off" : i == 1 ? "2x MSAA" : i == 2 ? "4x MSAA" : "8x MSAA";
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
    bool mouseNavigation = false;
    std::string input, message;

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
        focus = row;
        message.clear();
        dropdown.start(row, chosen(row, renderer, settings, fov), choices(row));
    }

    void apply(SDL_Window *window, WorldSettings &settings, float &fov) {
        if (field == EditField::resolution) {
            const auto size = WorldSettings::parseSize(input);
            if (!size) {
                message = "Use WIDTHxHEIGHT (640-8192 by 360-8192)";
                return;
            }
            if (!SDL_SetWindowSize(window, size->width, size->height)) {
                message = SDL_GetError();
                return;
            }
            settings.window = *size;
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
        }
        finish(window);
    }

    void pick(SDL_Window *window, WorldSettings &settings, float &fov) {
        const int row = dropdown.row;
        const auto i = static_cast<std::size_t>(dropdown.item);
        dropdown.cancel();
        switch (row) {
        case 2:
            if (i == resolutions.size())
                begin(window, EditField::resolution);
            else if (SDL_SetWindowSize(window, resolutions[i].width, resolutions[i].height))
                settings.window = resolutions[i];
            else
                message = SDL_GetError();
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
        case antialiasingRow:
            settings.antialiasing = antialiasingChoices[i];
            break;
        }
    }
};

inline MenuLayout settings_layout(const Renderer &renderer, bool standalone = false) {
    return menu_layout(renderer, setting_rows(standalone), settingsStep);
}

struct PauseInput {
    bool consumed = false;
    SDL_Scancode action = SDL_SCANCODE_UNKNOWN;
    bool returnToPicker = false;
};

inline PauseInput pause_input(SettingEditor &state, const Renderer &renderer,
                              WorldSettings &settings, float &fov, const SDL_Event &event,
                              bool standalone = false) {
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
        if (click) {
            const int row = menu_hit(menu_layout(renderer, 2, settingsStep), renderer,
                                     event.button.x, event.button.y);
            if (row >= 0) {
                state.returnChoice.reset();
                return {true, SDL_SCANCODE_UNKNOWN, row == 1};
            }
        } else if (pressed && !event.key.repeat) {
            if (confirm || key == SDL_SCANCODE_Y) {
                const bool leave = key == SDL_SCANCODE_Y || *state.returnChoice == 1;
                state.returnChoice.reset();
                return {true, SDL_SCANCODE_UNKNOWN, leave};
            }
            if (key == SDL_SCANCODE_ESCAPE || key == SDL_SCANCODE_N)
                state.returnChoice.reset();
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
            if (!event.key.repeat && (key == SDL_SCANCODE_RETURN || key == SDL_SCANCODE_KP_ENTER))
                state.apply(renderer.window(), settings, fov);
        }
        return {true};
    }

    const auto layout = settings_layout(renderer, standalone);
    const int rows = setting_rows(standalone);
    if (state.dropdown.open()) {
        const int count = choices(state.dropdown.row);
        if (click || event.type == SDL_EVENT_MOUSE_MOTION) {
            const auto position =
                drawable_pointer(renderer, click ? event.button.x : event.motion.x,
                                 click ? event.button.y : event.motion.y);
            const int item =
                DropdownLayout(layout, state.dropdown.row, count).hit(position.x, position.y);
            if (item >= 0) {
                state.dropdown.item = item;
                if (click)
                    state.pick(renderer.window(), settings, fov);
            } else if (click)
                state.dropdown.cancel();
        } else if (pressed) {
            if (key == SDL_SCANCODE_ESCAPE)
                state.dropdown.cancel();
            else if (key == SDL_SCANCODE_TAB) {
                state.dropdown.cancel();
                const int offset = event.key.mod & SDL_KMOD_SHIFT ? -1 : 1;
                state.focus = (state.focus + rows + offset) % rows;
            } else if (key == SDL_SCANCODE_UP || key == SDL_SCANCODE_DOWN)
                state.dropdown.move(key == SDL_SCANCODE_UP ? -1 : 1, count);
            else if (key == SDL_SCANCODE_HOME || key == SDL_SCANCODE_END)
                state.dropdown.item = key == SDL_SCANCODE_HOME ? 0 : count - 1;
            else if (confirm && !event.key.repeat)
                state.pick(renderer.window(), settings, fov);
        }
        return {true};
    }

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

inline void draw_settings(DrawList &ui, const Renderer &renderer, const std::string &title,
                          std::string_view worldDate, const WorldSettings &settings,
                          const SettingEditor &editor, float fov, bool recording, unsigned markers,
                          bool standalone = false) {
    if (editor.returnChoice) {
        const auto confirm = menu_layout(renderer, 2, settingsStep);
        const int hovered = menu_hover(confirm, renderer);
        const int focus = hovered >= 0 && editor.mouseNavigation ? hovered : *editor.returnChoice;
        menu_panel(ui, confirm, standalone ? "Quit Dangerous Cavern?" : "Return to Main Menu?",
                   "Progress in this world will be lost.");
        menu_row(ui, confirm, 0, "No, stay here", "N", {}, {}, focus == 0);
        menu_row(ui, confirm, 1, "Yes, leave world", "Y", {}, {}, focus == 1);
        return;
    }
    const auto menu = settings_layout(renderer, standalone);
    menu_panel(ui, menu, "Paused", title);
    if (settings.showGameTime) {
        constexpr float dateSize = 2.F;
        const auto dateX = MenuLayout::panelWidth - 22.F - ui.text_width(worldDate, dateSize);
        menu_text(ui, menu, dateX, 24.F, worldDate, dateSize, menuAccent);
    }
    const int hovered = menu_hover(menu, renderer);
    auto row = [&](int index, std::string_view label, std::string_view key, std::string value = {},
                   bool select = false) {
        menu_row(ui, menu, index, label, key, value, {},
                 (hovered >= 0 && editor.mouseNavigation && !editor.dropdown.open()
                      ? hovered
                      : editor.focus) == index,
                 index == 0, select);
    };
    row(0, "Resume", "Esc");
    row(1, "Show FPS", "1", settings.showFps ? "On" : "Off");
    const auto size = display_size(renderer);
    row(2, "Resolution", "2",
        editor.field == EditField::resolution ? editor.input + "_"
                                              : size_label(size.width, size.height),
        true);
    row(3, "Frame cap", "3", rate_label(settings.targets[settings.target]), true);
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
    const auto aa = chosen(antialiasingRow, renderer, settings, fov);
    const auto actual = renderer.antialias_samples();
    auto aaLabel = choice_label(antialiasingRow, aa);
    if (actual != (1 << aa))
        aaLabel += actual == 1 ? " (off active)" : " (" + std::to_string(actual) + "x active)";
    row(antialiasingRow, "Anti-aliasing", "F2", std::move(aaLabel), true);
    row(showCoordinatesRow, "Show Coordinates", "C", settings.showCoordinates ? "On" : "Off");
    row(showGameTimeRow, "Show Game Time", "T", settings.showGameTime ? "On" : "Off");
    row(18, standalone ? "Quit game" : "Return to Main Menu", "F8");
    row(19, "Reset preferences", "Del");
    if (standalone)
        row(cavernHandednessRow, "Warrior mouse buttons", "H",
            settings.cavernWarriorLeftHanded ? "Left-handed" : "Right-handed");

    std::string hint = title == mode_name(WorldMode::mini)
                           ? "Mini stays four columns"
                           : "Distant terrain only; collision stays nearby";
    if (!editor.message.empty())
        hint = editor.message;
    else if (editor.field == EditField::renderDistance)
        hint = std::to_string(settings.renderDistance) + " m now | " + distance_range() +
               " | Enter / Esc";
    else if (editor.field != EditField::none)
        hint = "Type a value | Enter to apply | Esc to cancel";
    else if (editor.dropdown.open())
        hint = "Up / Down to choose | Enter applies | Esc closes";
    const auto line = hint.size() > 68 ? hint.substr(0, 65) + "..." : hint;
    menu_text(ui, menu, 22, MenuLayout::header + setting_rows(standalone) * settingsStep + 8, line, 1.3F,
              menuMuted);

    if (!editor.dropdown.open())
        return;
    const auto list = DropdownLayout(menu, editor.dropdown.row, choices(editor.dropdown.row));
    const auto s = list.scale;
    menu_sheet(ui, list.x, list.y, list.width, list.height(), s, true);
    const auto current = chosen(editor.dropdown.row, renderer, settings, fov);
    for (int i = 0; i < list.rows; ++i) {
        const float y = list.rowTop(i);
        if (i == editor.dropdown.item)
            hud_rounded_fill(ui, list.x + 4 * s, y + 2 * s, list.width - 8 * s, list.step - 4 * s,
                             5 * s, {.26F, .33F, .45F, .84F});
        ui.text(list.x + 14 * s, y + 6 * s, choice_label(editor.dropdown.row, i), 1.65F * s,
                i == current ? menuAccent : menuText);
        if (i == current)
            ui.rect(list.x + list.width - 12 * s, y + 11 * s, 4 * s, 4 * s, menuAccent);
    }
}

} // namespace birch::app
