#pragma once

#include "birch/render.hpp"
#include "birch/world_scene.hpp"
#include "world_settings.hpp"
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

// Both hit testing and drawing use renderer pixels. SDL mouse events use window coordinates.
struct MenuLayout {
    float x, y, width;
    static constexpr float rowHeight = 32;
    MenuLayout(const Renderer &r, int rows)
        : x(std::max(8.F, (static_cast<float>(r.width()) - 480.F) * .5F)),
          y(std::max(45.F, (static_cast<float>(r.height()) - static_cast<float>(rows) * rowHeight) *
                               .5F)),
          width(std::min(480.F, static_cast<float>(r.width()) - 16.F)) {}
    int hit(const Renderer &r, const SDL_MouseButtonEvent &e, int rows) const {
        int w{}, h{};
        SDL_GetWindowSize(r.window(), &w, &h);
        const float px = e.x * static_cast<float>(r.width()) / static_cast<float>(std::max(1, w)),
                    py = e.y * static_cast<float>(r.height()) / static_cast<float>(std::max(1, h));
        if (px < x || px >= x + width || py < y || py >= y + static_cast<float>(rows) * rowHeight)
            return -1;
        return static_cast<int>((py - y) / rowHeight);
    }
    void heading(DrawList &ui, std::string_view title) const {
        ui.text(x, y - 32, std::string(title), 2.5F, {.92F, .96F, .8F, 1});
    }
    void row(DrawList &ui, int i, std::string_view label) const {
        const float top = y + static_cast<float>(i) * rowHeight;
        ui.rect(x, top, width, rowHeight - 2, {.08F, .16F, .14F, .96F});
        ui.text(x + 10, top + 8, std::string(label), 2.F, {.94F, .97F, .9F, 1});
    }
};

inline void draw_loading(Renderer &r, std::string_view title, std::string_view status) {
    DrawList ui;
    MenuLayout layout(r, 1);
    layout.heading(ui, title);
    layout.row(ui, 0, status);
    r.draw({{0, 0, 0}, {0, 0, 1}, 78, 48}, {}, ui);
}

inline std::optional<WorldMode> choose_mode(Renderer &r) {
    constexpr std::array modes{WorldMode::peaceful, WorldMode::xtreme, WorldMode::mini};
    while (true) {
        MenuLayout layout(r, 3);
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_EVENT_QUIT)
                return {};
            int index = -1;
            if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button == SDL_BUTTON_LEFT)
                index = layout.hit(r, e.button, 3);
            if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat) {
                if (e.key.scancode == SDL_SCANCODE_ESCAPE)
                    return {};
                if (e.key.scancode >= SDL_SCANCODE_1 && e.key.scancode <= SDL_SCANCODE_3)
                    index = e.key.scancode - SDL_SCANCODE_1;
            }
            if (index >= 0)
                return modes[static_cast<size_t>(index)];
        }
        DrawList ui;
        layout.heading(ui, "Choose a world");
        for (size_t i = 0; i < modes.size(); ++i)
            layout.row(ui, static_cast<int>(i),
                       std::to_string(i + 1) + "   " + std::string(mode_name(modes[i])));
        ui.text(layout.x, layout.y + 3 * layout.rowHeight + 12,
                "Esc in game for settings and traces", 1.5F, {.9F, .95F, .88F, 1});
        r.draw({{0, 0, 0}, {0, 0, 1}, 78, 48}, {}, ui);
        SDL_Delay(16);
    }
}

enum class EditField { none, resolution, fov };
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
    void apply(SDL_Window *window, float &fov) {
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
inline void draw_settings(DrawList &ui, const Renderer &renderer, const std::string &title,
                          const WorldSettings &settings, const SettingEditor &editor, float fov,
                          bool recording, unsigned markers) {
    const MenuLayout menu(renderer, 8);
    menu.heading(ui, title + "   Settings");
    menu.row(ui, 0, "Resume   Esc");
    menu.row(ui, 1, std::string("1   Show FPS   ") + (settings.showFps ? "On" : "Off"));
    int w{}, h{};
    SDL_GetWindowSize(renderer.window(), &w, &h);
    menu.row(ui, 2,
             editor.field == EditField::resolution
                 ? "Width x height   " + editor.input + "_"
                 : "2   Resolution   " + std::to_string(w) + "x" + std::to_string(h));
    const int cap = settings.targets[settings.target];
    menu.row(ui, 3, "3   Target FPS   " + (cap ? std::to_string(cap) : std::string("Unlimited")));
    menu.row(ui, 4,
             "4   Render distance   " + std::to_string(settings.distances[settings.distance]) +
                 " m");
    menu.row(ui, 5,
             editor.field == EditField::fov
                 ? "Field of view   " + editor.input + "_"
                 : "5   Field of view   " + std::to_string(static_cast<int>(fov)));
    menu.row(ui, 6, recording ? "F6   Stop and save trace" : "F6   Start CSV trace");
    menu.row(ui, 7, "F7   Mark trace   " + std::to_string(markers));
    if (editor.field != EditField::none)
        ui.text(menu.x, menu.y + 8 * menu.rowHeight + 5,
                editor.message.empty() ? "Enter to apply   Esc to cancel" : editor.message, 1.5F,
                {.95F, .98F, .91F, 1});
}

} // namespace birch::app
