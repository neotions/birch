#pragma once
#include "../../app/world_menu.hpp"
#include "birch/input_actions.hpp"
#include "ui.hpp"
#include <fstream>

namespace casino {
namespace app = birch::app;
app::WorldPreferences defaults();
std::filesystem::path preference_path();

struct Menu {
    using Keys = birch::InputActions<SDL_Scancode, 10>;
    using Key = Keys::Action;
    Keys keys{std::array{Key{"Forward", SDL_SCANCODE_W}, Key{"Back", SDL_SCANCODE_S},
                         Key{"Left", SDL_SCANCODE_A}, Key{"Right", SDL_SCANCODE_D},
                         Key{"Run", SDL_SCANCODE_LSHIFT}, Key{"Jump", SDL_SCANCODE_SPACE},
                         Key{"Slide while running", SDL_SCANCODE_LCTRL},
                         Key{"Interact", SDL_SCANCODE_E}, Key{"Hide HUD", SDL_SCANCODE_H},
                         Key{"Mute", SDL_SCANCODE_M}}};
    explicit Menu(app::PreferencesStore &store);
    app::PreferencesStore &store;
    app::WorldSettings &options;
    app::SettingEditor editor;
    Action handle(birch::Renderer &renderer, const SDL_Event &event);
    void draw(birch::Renderer &renderer, birch::DrawList &ui, unsigned tick);
    void hud(Input &input, unsigned tick, Vec3 position) const;
    void frame(unsigned tick, Vec3 position, float ms);

  private:
    bool bindings{}, listening{}, mouse{};
    int row{}, fps{}, frames{};
    float elapsed{};
    unsigned markers{};
    std::ofstream trace;
    std::string message;
    void bind(const birch::Renderer &renderer, const SDL_Event &event);
    void draw_bindings(const birch::Renderer &renderer, birch::DrawList &ui) const;
    void toggle_trace();
};
} // namespace casino
