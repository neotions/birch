#pragma once

#include "birch/choice_form.hpp"
#include "world_gamepad.hpp"

#include <SDL3/SDL.h>

#include <functional>

namespace birch::app {

inline void handle_form_key(ui::ChoiceForm &form, SDL_Scancode key, SDL_Keymod modifiers) {
    if (key >= SDL_SCANCODE_1 && key <= SDL_SCANCODE_9) {
        form.pick(static_cast<std::size_t>(key - SDL_SCANCODE_1));
    } else if (key == SDL_SCANCODE_ESCAPE) {
        form.cancel();
    } else if (key == SDL_SCANCODE_UP || key == SDL_SCANCODE_LEFT) {
        form.move_focus(true);
    } else if (key == SDL_SCANCODE_DOWN || key == SDL_SCANCODE_RIGHT) {
        form.move_focus(false);
    } else if (key == SDL_SCANCODE_TAB) {
        form.move_focus((modifiers & SDL_KMOD_SHIFT) != 0);
    } else if (key == SDL_SCANCODE_RETURN || key == SDL_SCANCODE_KP_ENTER || key == SDL_SCANCODE_SPACE) {
        form.activate_focused();
    }
}

// The host opts in before constructing its world; cancel never starts or
// modifies a session. SDL translates window/controller input, the form owns
// focus and confirmation, and only the caller interprets the resulting ID.
inline std::optional<ui::ChoiceId> choose_form(Renderer &renderer, WorldGamepad &gamepad,
                                               const ui::ChoiceFormView &view,
                                               std::optional<std::size_t> initial = {},
                                               const std::function<bool()> &continueForm = {},
                                               bool *windowClosed = nullptr) {
    ui::ChoiceForm form(view);
    if (initial) form.pick(*initial);
    auto *const window = renderer.window();
    if (!form.valid() || !window)
        return {};
    const auto windowId = SDL_GetWindowID(window);
    const auto hit = [&](const ui::ChoiceFormLayout &geometry, float x, float y) {
        int width{}, height{};
        if (!SDL_GetWindowSize(window, &width, &height) || width <= 0 || height <= 0)
            return std::optional<std::size_t>{};
        return geometry.hit(x * static_cast<float>(renderer.width()) / static_cast<float>(width),
                            y * static_cast<float>(renderer.height()) / static_cast<float>(height));
    };
    while (form.status() == ui::ChoiceFormStatus::choosing) {
        if (continueForm && !continueForm()) {
            form.cancel();
            break;
        }
        const auto geometry = form.layout(static_cast<float>(renderer.width()), static_cast<float>(renderer.height()));
        SDL_Event event;
        while (form.status() == ui::ChoiceFormStatus::choosing && SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT ||
                (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED && event.window.windowID == windowId)) {
                if (windowClosed)
                    *windowClosed = true;
                form.cancel();
                break;
            }
            gamepad.translate(event, true);
            if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat &&
                (event.key.windowID == windowId || event.key.windowID == 0))
                handle_form_key(form, event.key.scancode, event.key.mod);
            if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && event.button.windowID == windowId &&
                event.button.button == SDL_BUTTON_LEFT)
                if (const auto control = hit(geometry, event.button.x, event.button.y))
                    form.activate(*control);
        }
        if (form.status() == ui::ChoiceFormStatus::choosing) {
            DrawList overlay;
            float x{}, y{};
            SDL_GetMouseState(&x, &y);
            form.draw(overlay, geometry, hit(geometry, x, y));
            renderer.draw({{0, 0, 0}, {0, 0, 1}, 78.F, 48.F}, {}, overlay);
            SDL_Delay(16);
        }
    }
    return form.result();
}

} // namespace birch::app
