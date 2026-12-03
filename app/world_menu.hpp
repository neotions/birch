#pragma once

#include "birch/render.hpp"
#include "birch/world_scene.hpp"
#include "menu_layout.hpp"
#include "world_settings.hpp"
#include "world_ui.hpp"

#include <SDL3/SDL.h>
#include <optional>

namespace birch::app {
inline std::string_view mode_name(WorldMode mode) {
    switch (mode) {
    case WorldMode::xtreme:
        return "XTREME Mode";
    case WorldMode::mini:
        return "Mini";
    default:
        return "Peaceful Realm";
    }
}

inline MenuLayout menu_layout(const Renderer &renderer, int rows, float step) {
    return {static_cast<float>(renderer.width()), static_cast<float>(renderer.height()), rows,
            step};
}

inline int menu_hit(const MenuLayout &layout, const Renderer &renderer, float x, float y) {
    int w{}, h{};
    SDL_GetWindowSize(renderer.window(), &w, &h);
    return layout.hit(x * renderer.width() / static_cast<float>(std::max(1, w)),
                      y * renderer.height() / static_cast<float>(std::max(1, h)));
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

inline constexpr Color menuText{.94F, .97F, .90F, 1};
inline constexpr Color menuMuted{.71F, .81F, .73F, 1};
inline constexpr Color menuAccent{.81F, .91F, .66F, 1};

inline void menu_text(DrawList &ui, const MenuLayout &menu, float dx, float dy,
                      std::string_view label, float size, Color color) {
    ui.text(menu.x + dx * menu.scale, menu.y + dy * menu.scale, std::string(label),
            size * menu.scale, color);
}

inline void menu_panel(DrawList &ui, const MenuLayout &menu, std::string_view title,
                       std::string_view description) {
    const auto x = menu.x, y = menu.y, w = menu.width(), h = menu.height(), s = menu.scale;
    hud_rounded_fill(ui, x + 2*s, y + 5*s, w, h, 12*s, {.01F, .02F, .02F, .31F});
    hud_rounded_fill(ui, x, y, w, h, 12*s, {.60F, .71F, .58F, .46F});
    hud_rounded_fill(ui, x + s, y + s, w - 2*s, h - 2*s, 11*s,
                     {.035F, .069F, .060F, .94F});
    menu_text(ui, menu, 18, 16, title, 2.85F, menuText);
    menu_text(ui, menu, 18, 44, description, 1.4F, menuMuted);
}

inline void menu_row(DrawList &ui, const MenuLayout &menu, int index, std::string_view label,
                     std::string_view key = {}, std::string_view value = {},
                     std::string_view detail = {}, bool highlighted = false,
                     bool primary = false) {
    const float s = menu.scale, x = menu.left(), y = menu.rowTop(index);
    const float w = menu.right() - x, h = menu.rowHeight();
    const Color fill = highlighted ? Color{.26F, .42F, .30F, .96F}
                       : primary   ? Color{.17F, .29F, .19F, .91F}
                                   : Color{.085F, .15F, .13F, .92F};
    hud_rounded_fill(ui, x, y, w, h, 6*s, fill);
    if (!key.empty()) {
        hud_rounded_fill(ui, x + 8*s, y + (h - 18*s)*.5F, 34*s, 18*s, 4*s,
                         {.02F, .05F, .04F, .87F});
        const auto keyWidth = ui.text_width(key, 1.2F * s);
        ui.text(x + 25*s - keyWidth*.5F, y + (h - 8.4F*s)*.5F,
                std::string(key), 1.2F*s, menuAccent);
    }
    const float labelX = x + (key.empty() ? 11.F : 53.F)*s;
    ui.text(labelX, y + (detail.empty() ? (h - 12.6F*s)*.5F : 8*s),
            std::string(label), 1.8F*s, menuText);
    if (!detail.empty())
        ui.text(labelX, y + 28*s, std::string(detail), 1.35F*s, menuMuted);
    if (!value.empty()) {
        // Keep editor input right-aligned and separate from the row label.
        const float textWidth = ui.text_width(value, 1.5F * s);
        ui.text(x + w - 12*s - textWidth, y + (h - 10.5F*s)*.5F,
                std::string(value), 1.5F*s, menuAccent);
    }
}

inline constexpr std::array realmModes{WorldMode::peaceful, WorldMode::xtreme, WorldMode::mini};
inline constexpr std::array<std::string_view, 3> realmDetails{
    "Woods and roads from the crossroads",
    "An amplified terrain stress test",
    "The Cove house and its garden"};
inline constexpr float realmStep = 55.F, settingsStep = 34.F;

inline void draw_picker(Renderer &renderer, const MenuLayout &layout) {
    auto ui = make_world_ui();
    menu_panel(ui, layout, "Choose a world", "Pick a realm to explore");
    const int hovered = menu_hover(layout, renderer);
    for (std::size_t i = 0; i < realmModes.size(); ++i)
        menu_row(ui, layout, static_cast<int>(i), mode_name(realmModes[i]), std::to_string(i + 1),
                 {}, realmDetails[i], hovered == static_cast<int>(i), i == 0);
    menu_text(ui, layout, 18, MenuLayout::header + 3 * realmStep + 9,
              "Click or press 1-3   |   Esc to close", 1.4F, menuMuted);
    renderer.draw({{0, 0, 0}, {0, 0, 1}, 78, 48}, {}, ui);
}

inline void draw_loading(Renderer &renderer, std::string_view title, std::string_view status) {
    auto ui = make_world_ui();
    const auto layout = menu_layout(renderer, 1, settingsStep);
    menu_panel(ui, layout, title, "Loading world");
    menu_row(ui, layout, 0, status);
    renderer.draw({{0, 0, 0}, {0, 0, 1}, 78, 48}, {}, ui);
}

inline std::optional<WorldMode> choose_mode(Renderer &renderer) {
    while (true) {
        const auto layout = menu_layout(renderer, 3, realmStep);
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_EVENT_QUIT)
                return {};
            int index = -1;
            if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button == SDL_BUTTON_LEFT)
                index = menu_hit(layout, renderer, e.button.x, e.button.y);
            if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat) {
                if (e.key.scancode == SDL_SCANCODE_ESCAPE)
                    return {};
                if (e.key.scancode >= SDL_SCANCODE_1 && e.key.scancode <= SDL_SCANCODE_3)
                    index = e.key.scancode - SDL_SCANCODE_1;
            }
            if (index >= 0)
                return realmModes[static_cast<std::size_t>(index)];
        }
        draw_picker(renderer, layout);
        SDL_Delay(16);
    }
}

inline std::string distance_range() {
    return std::to_string(WorldSettings::minRenderDistance) + "-" +
           std::to_string(WorldSettings::maxRenderDistance) + " m";
}

enum class EditField { none, resolution, renderDistance, fov };
class SettingEditor {
  public:
    EditField field{};
    std::string input, message;
    void begin(SDL_Window *window, EditField which) {
        field = which;
        input.clear();
        message.clear();
        SDL_StartTextInput(window);
    }
    void finish(SDL_Window *window) {
        field = EditField::none;
        SDL_StopTextInput(window);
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
        } else if (field == EditField::renderDistance) {
            const auto metres = WorldSettings::parseRenderDistance(input);
            if (!metres) {
                message = "Enter a whole distance in " + distance_range();
                return;
            }
            settings.renderDistance = *metres;
        } else {
            const auto value = WorldSettings::number(input);
            if (value < 55 || value > 100) {
                message = "Enter a field of view from 55 to 100";
                return;
            }
            fov = static_cast<float>(value);
        }
        message.clear();
        finish(window);
    }
};
inline MenuLayout settings_layout(const Renderer &renderer) {
    return menu_layout(renderer, 8, settingsStep);
}
inline void draw_settings(DrawList &ui, const Renderer &renderer, const std::string &title,
                          const WorldSettings &settings, const SettingEditor &editor, float fov,
                          bool recording, unsigned markers) {
    const auto menu = settings_layout(renderer);
    menu_panel(ui, menu, "Paused", title);
    const int hovered = menu_hover(menu, renderer);
    auto row = [&](int index, std::string_view label, std::string_view key,
                   std::string_view value = {}) {
        menu_row(ui, menu, index, label, key, value, {}, hovered == index, index == 0);
    };
    row(0, "Resume", "Esc");
    row(1, "Show FPS", "1", settings.showFps ? "On" : "Off");
    int w{}, h{};
    if (!SDL_GetWindowSize(renderer.window(), &w, &h) || w <= 0 || h <= 0) {
        w = renderer.width();
        h = renderer.height();
    }
    row(2, "Resolution", "2",
        editor.field == EditField::resolution ? editor.input + "_"
                                              : std::to_string(w) + " x " + std::to_string(h));
    const int cap = settings.targets[settings.target];
    row(3, "Target FPS", "3", cap ? std::to_string(cap) : "Unlimited");
    row(4, "Render distance", "4",
        editor.field == EditField::renderDistance ? editor.input + "_"
                                                  : std::to_string(settings.renderDistance) + " m");
    row(5, "Field of view", "5",
        editor.field == EditField::fov ? editor.input + "_"
                                       : std::to_string(static_cast<int>(fov)) + " deg");
    row(6, recording ? "Stop and save trace" : "Start CSV trace", "F6");
    row(7, "Mark trace", "F7", std::to_string(markers));
    std::string hint = "4 sets camera range, not chunk loading";
    if (!editor.message.empty() && editor.field != EditField::none)
        hint = editor.message;
    else if (editor.field == EditField::renderDistance)
        hint = std::to_string(settings.renderDistance) + " m now | " + distance_range() + " | Enter / Esc";
    else if (editor.field != EditField::none)
        hint = "Enter to apply   |   Esc to cancel";
    // Keep driver error messages within the visible panel.
    const auto line = hint.size() > 50 ? hint.substr(0, 47) + "..." : hint;
    menu_text(ui, menu, 18, MenuLayout::header + 8 * settingsStep + 7, line, 1.4F, menuMuted);
}

} // namespace birch::app
