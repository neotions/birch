#pragma once
#include "../../app/preferences.hpp"
#include "birch/render.hpp"

namespace bittitan {
enum class ControlCheck { all, film, menus, gauntlet };
void check_controls(birch::Renderer &renderer, const std::filesystem::path &evidence,
                    ControlCheck mode);
#if defined(_WIN32) || defined(__linux__)
struct DominationControlsCheck {
    static void run(birch::Renderer &renderer, birch::app::PreferencesStore &prefs,
                    const std::filesystem::path &assets, const std::filesystem::path &evidence = {});
};
#endif
} // namespace bittitan
