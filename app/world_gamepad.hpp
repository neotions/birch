#pragma once

#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>

namespace birch::app {

inline constexpr auto kWorldInteractKey = SDL_SCANCODE_F;

inline SDL_Scancode gamepad_key(SDL_GamepadButton button, bool menu) {
    if (button == SDL_GAMEPAD_BUTTON_BACK)
        return SDL_SCANCODE_M;
    if (button == SDL_GAMEPAD_BUTTON_NORTH)
        return SDL_SCANCODE_B;
    if (menu) {
        switch (button) {
        case SDL_GAMEPAD_BUTTON_DPAD_UP: return SDL_SCANCODE_UP;
        case SDL_GAMEPAD_BUTTON_DPAD_DOWN: return SDL_SCANCODE_DOWN;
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

    void translate(SDL_Event &event, bool menu) {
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
        const auto key = gamepad_key(static_cast<SDL_GamepadButton>(event.gbutton.button), menu);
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
