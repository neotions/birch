#pragma once

#include "birch/render.hpp"

namespace bittitan {

class Game;
void basin_sky(birch::CameraView &camera, float haze, int tick, bool cycle);

// The caller supplies the gameplay camera and a scene with the static arena already submitted.
// All lists are appended to, allowing the host to reuse their storage between frames.
birch::ShadowCasterRange draw_game(const Game &game, birch::CameraView &camera, birch::DrawList &scene,
                                    birch::DrawList &translucent, birch::DrawList &ui, birch::DrawList &foreground,
                                    int width, int height, bool selecting = false);

void present(birch::Renderer &renderer, const Game &game, birch::CameraView camera,
             birch::DrawList &scene, birch::DrawList &alpha, const birch::DrawList &ui,
             birch::DrawList &foreground, bool reverseTerrain = false,
             birch::ShadowCasterRange actorCasters = {});
} // namespace bittitan
