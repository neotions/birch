#pragma once

#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <string_view>

namespace birch::app {

inline constexpr auto kWorldInteractKey = SDL_SCANCODE_F;

inline SDL_Scancode gamepad_key(SDL_GamepadButton button, bool menu, bool columns = false) {
    if (button == SDL_GAMEPAD_BUTTON_BACK)
        return SDL_SCANCODE_M;
    if (button == SDL_GAMEPAD_BUTTON_NORTH)
        return SDL_SCANCODE_B;
    if (menu) {
        switch (button) {
        case SDL_GAMEPAD_BUTTON_DPAD_UP: return SDL_SCANCODE_UP;
        case SDL_GAMEPAD_BUTTON_DPAD_DOWN: return SDL_SCANCODE_DOWN;
        case SDL_GAMEPAD_BUTTON_DPAD_LEFT: return columns ? SDL_SCANCODE_LEFT : SDL_SCANCODE_UNKNOWN;
        case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: return columns ? SDL_SCANCODE_RIGHT : SDL_SCANCODE_UNKNOWN;
        case SDL_GAMEPAD_BUTTON_SOUTH: return SDL_SCANCODE_RETURN;
        case SDL_GAMEPAD_BUTTON_EAST: return SDL_SCANCODE_ESCAPE;
        case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: return SDL_SCANCODE_Q;
        default: break;
        }
    } else {
        switch (button) {
        case SDL_GAMEPAD_BUTTON_SOUTH: return SDL_SCANCODE_SPACE;
        case SDL_GAMEPAD_BUTTON_WEST: return kWorldInteractKey;
        case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: return SDL_SCANCODE_Q;
        default: break;
        }
    }
    return button == SDL_GAMEPAD_BUTTON_START ? SDL_SCANCODE_ESCAPE : SDL_SCANCODE_UNKNOWN;
}

class WorldGamepad {
  public:
    explicit WorldGamepad(bool enabled) : initialized_(enabled && SDL_InitSubSystem(SDL_INIT_GAMEPAD)) {
        if (initialized_)
            open_first();
    }
    ~WorldGamepad() {
        if (gamepad_)
            SDL_CloseGamepad(gamepad_);
        if (initialized_)
            SDL_QuitSubSystem(SDL_INIT_GAMEPAD);
    }
    WorldGamepad(const WorldGamepad &) = delete;
    WorldGamepad &operator=(const WorldGamepad &) = delete;

    void translate(SDL_Event &event, bool menu, bool columns = false) {
        if (!initialized_)
            return;
        if (event.type == SDL_EVENT_GAMEPAD_ADDED && !gamepad_)
            gamepad_ = SDL_OpenGamepad(event.gdevice.which);
        if (event.type == SDL_EVENT_GAMEPAD_REMOVED && gamepad_ &&
            SDL_GetGamepadID(gamepad_) == event.gdevice.which) {
            SDL_CloseGamepad(gamepad_);
            gamepad_ = nullptr;
            open_first();
        }
        if (event.type != SDL_EVENT_GAMEPAD_BUTTON_DOWN || !gamepad_ ||
            event.gbutton.which != SDL_GetGamepadID(gamepad_))
            return;
        const auto key = gamepad_key(static_cast<SDL_GamepadButton>(event.gbutton.button), menu, columns);
        if (key != SDL_SCANCODE_UNKNOWN) {
            event = {};
            event.key.type = SDL_EVENT_KEY_DOWN;
            event.key.scancode = key;
            event.key.down = true;
        }
    }

    bool held(SDL_GamepadButton button) const {
        return gamepad_ && SDL_GetGamepadButton(gamepad_, button);
    }
    void rumble(Uint16 low, Uint16 high, Uint32 milliseconds) const {
        if (gamepad_ && SDL_GetBooleanProperty(SDL_GetGamepadProperties(gamepad_),
                                               SDL_PROP_GAMEPAD_CAP_RUMBLE_BOOLEAN, false))
            SDL_RumbleGamepad(gamepad_, low, high, milliseconds);
    }
    bool owns(SDL_JoystickID id) const {
        return gamepad_ && SDL_GetGamepadID(gamepad_) == id;
    }

    std::string_view button_label(SDL_GamepadButton button, std::string_view fallback) const {
        if (!gamepad_)
            return fallback;
        switch (SDL_GetGamepadButtonLabel(gamepad_, button)) {
        case SDL_GAMEPAD_BUTTON_LABEL_A: return "A";
        case SDL_GAMEPAD_BUTTON_LABEL_B: return "B";
        case SDL_GAMEPAD_BUTTON_LABEL_X: return "X";
        case SDL_GAMEPAD_BUTTON_LABEL_Y: return "Y";
        case SDL_GAMEPAD_BUTTON_LABEL_CROSS: return "Cross";
        case SDL_GAMEPAD_BUTTON_LABEL_CIRCLE: return "Circle";
        case SDL_GAMEPAD_BUTTON_LABEL_SQUARE: return "Square";
        case SDL_GAMEPAD_BUTTON_LABEL_TRIANGLE: return "Triangle";
        default: return fallback;
        }
    }

    float axis(SDL_GamepadAxis axis) const {
        if (!gamepad_)
            return 0.F;
        const float raw = static_cast<float>(SDL_GetGamepadAxis(gamepad_, axis)) / 32768.F;
        return std::copysign(std::max(0.F, std::abs(raw) - .18F) / .82F, raw);
    }

  private:
    void open_first() {
        int count = 0;
        auto *ids = SDL_GetGamepads(&count);
        for (int i = 0; ids && !gamepad_ && i < count; ++i)
            gamepad_ = SDL_OpenGamepad(ids[i]);
        SDL_free(ids);
    }
    bool initialized_;
    SDL_Gamepad *gamepad_{};
};

} // namespace birch::app
