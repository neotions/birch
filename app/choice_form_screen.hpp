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
template<class Layout, class Draw, class Key>
inline std::optional<ui::ChoiceId> run_choice_form(Renderer &renderer, WorldGamepad &gamepad,
                                                   ui::ChoiceForm &form, Layout layout, Draw draw, Key key,
                                                   const std::function<bool()> &continueForm, bool *windowClosed) {
    auto *const window = renderer.window();
    if (!form.valid() || !window)
        return {};
    const auto windowId = SDL_GetWindowID(window);
    const auto hit = [&](const auto &geometry, float x, float y) {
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
        const auto geometry = layout(static_cast<float>(renderer.width()), static_cast<float>(renderer.height()));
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
            if (event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && gamepad.owns(event.gbutton.which)) {
                if (event.gbutton.button == SDL_GAMEPAD_BUTTON_DPAD_LEFT)
                    key(form, SDL_SCANCODE_LEFT, SDL_KMOD_NONE);
                if (event.gbutton.button == SDL_GAMEPAD_BUTTON_DPAD_RIGHT)
                    key(form, SDL_SCANCODE_RIGHT, SDL_KMOD_NONE);
            }
            if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat &&
                (event.key.windowID == windowId || event.key.windowID == 0))
                key(form, event.key.scancode, event.key.mod);
            if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && event.button.windowID == windowId &&
                event.button.button == SDL_BUTTON_LEFT)
                if (const auto control = hit(geometry, event.button.x, event.button.y))
                    form.activate(*control);
        }
        if (form.status() == ui::ChoiceFormStatus::choosing) {
            DrawList overlay;
            float x{}, y{};
            SDL_GetMouseState(&x, &y);
            draw(overlay, geometry, hit(geometry, x, y));
            renderer.draw({{0, 0, 0}, {0, 0, 1}, 78.F, 48.F}, {}, overlay);
            SDL_Delay(16);
        }
    }
    return form.result();
}

inline std::optional<ui::ChoiceId> choose_form(Renderer &renderer, WorldGamepad &gamepad,
                                               const ui::ChoiceFormView &view,
                                               std::optional<std::size_t> initial = {},
                                               const std::function<bool()> &continueForm = {},
                                               bool *windowClosed = nullptr,
                                               const std::function<void(DrawList &,const ui::ChoiceFormLayout &,
                                                   std::size_t,float,float)> &art = {}) {
    ui::ChoiceForm form(view);
    if (initial) form.pick(*initial);
    return run_choice_form(renderer, gamepad, form,
        [&](float w, float h) { return form.layout(w,h); },
        [&](DrawList &overlay, const auto &geometry, auto hovered) {
            if (art) art(overlay,geometry,form.selection().value_or(form.focused_control()),
                         static_cast<float>(renderer.width()),static_cast<float>(renderer.height()));
            form.draw(overlay, geometry, hovered);
        }, handle_form_key, continueForm, windowClosed);
}

} // namespace birch::app
