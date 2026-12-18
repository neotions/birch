#pragma once
#include "../../app/preferences.hpp"
#include "birch/render.hpp"

namespace bittitan {
void check_controls(birch::Renderer &renderer, const std::filesystem::path &evidence, bool film);
#if defined(_WIN32) || defined(__linux__)
struct DominationControlsCheck {
    static void run(birch::Renderer &renderer, birch::app::PreferencesStore &prefs,
                    const std::filesystem::path &assets);
};
#endif
} // namespace bittitan
