#pragma once
#include "game.hpp"

namespace bittitan {
struct RoundPanel {
    const DominationMatch &match;
    float scale, left, top;
    RoundPanel(const DominationMatch &m, const birch::Renderer &renderer)
        : match(m), scale(std::min(renderer.width() / 820.F, renderer.height() / 570.F)),
          left((renderer.width() - 768 * scale) * .5F),
          top((renderer.height() - 530 * scale) * .5F) {}
    bool replay() const {
        return match.results() && !match.online;
    }
    int buttons() const {
        return replay() ? 3 : 2;
    }
    int hit(float x, float y) const;
    void draw(birch::DrawList &ui, const birch::Renderer &renderer, int focus, bool roster) const;
};

inline bool in_round_panel(const Game &game) {
    return game.domination() && !game.match().opening() && !game.match().live();
}

void draw_loading_screen(birch::Renderer &renderer, std::string_view location,
                         std::string_view stage, float seconds);
bool opening_camera(const DominationMatch &match, birch::CameraView &camera);
void draw_countdown(birch::DrawList &ui, const DominationMatch &match, int width, int height);
} // namespace bittitan
