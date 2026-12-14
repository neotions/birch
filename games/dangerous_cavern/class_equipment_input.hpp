#pragma once

#include <SDL3/SDL.h>

#include <cstdint>

namespace dangerous_cavern {

class ClassEquipmentInput {
    enum class Device : std::uint8_t { none, keyboard, gamepad };
    Device active_{};
    bool lastGamepad_{};

  public:
    [[nodiscard]] bool aiming() const noexcept { return active_ != Device::none; }
    [[nodiscard]] bool prompt_gamepad() const noexcept { return lastGamepad_; }
    void cancel() noexcept { active_ = Device::none; }

    // Only the corresponding release can cast. A cancellation discards the
    // press, including a release delivered after a menu, travel or focus change.
    template<class Cast> bool event(const SDL_Event &event, bool available, Cast cast) {
        if (active_ == Device::gamepad && event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN &&
            event.gbutton.button == SDL_GAMEPAD_BUTTON_EAST) {
            cancel();
            return true;
        }
        if (aiming() && (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN ||
                        event.type == SDL_EVENT_MOUSE_BUTTON_UP)) {
            if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && event.button.button == SDL_BUTTON_RIGHT)
                cancel();
            return true;
        }
        Device device{};
        if ((event.type == SDL_EVENT_KEY_DOWN || event.type == SDL_EVENT_KEY_UP) &&
            event.key.scancode == SDL_SCANCODE_E)
            device = Device::keyboard;
        else if ((event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN || event.type == SDL_EVENT_GAMEPAD_BUTTON_UP) &&
                 event.gbutton.button == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER)
            device = Device::gamepad;
        if (device == Device::none)
            return false;
        const bool press = event.type == SDL_EVENT_KEY_DOWN || event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN;
        lastGamepad_ = device == Device::gamepad;
        if (press) {
            const bool repeat = device == Device::keyboard && event.key.repeat;
            if (!aiming() && !repeat && available)
                active_ = device;
        } else if (device == active_) {
            cancel();
            if (available)
                cast();
        }
        return true;
    }
};

} // namespace dangerous_cavern
