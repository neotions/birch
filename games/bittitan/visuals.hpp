#pragma once

#include "birch/render.hpp"
#include "birch/light_selection.hpp"
#include "prompts.hpp"
#include <optional>
#include <string_view>

namespace bittitan {

class Game;
struct CombatLighting {
    birch::LightHistory history{};
    float muzzle{};
    int tick{-1};
    const Game *owner{};
};
class Arena;
void draw_match_status(birch::DrawList &ui, float width, float height, std::string_view readouts);
void draw_loadout_item(birch::DrawList &ui, const Game &game, std::optional<int> gun,
                       float centerX, float centerY, float width, float height, int ordnance);
enum class HarborTime : unsigned;
void basin_sky(birch::CameraView &camera, float haze, int tick, HarborTime mode);

void harbor_lights(birch::CameraView &camera, const Arena &arena, birch::DrawList &alpha,
                   float storm = 0.F);
void draw_headquarters_lifts(birch::DrawList &scene, birch::DrawList &alpha, int elapsed);

birch::ShadowCasterRange draw_start_scene(const Game &game, birch::CameraView &camera,
                                          birch::DrawList &scene, birch::DrawList &alpha, int width,
                                          int height);

// The caller supplies the gameplay camera and a scene with the static arena already submitted.
// All lists are appended to, allowing the host to reuse their storage between frames.
birch::ShadowCasterRange draw_game(const Game &game, birch::CameraView &camera,
                                   birch::DrawList &scene, birch::DrawList &translucent,
                                   birch::DrawList &ui, birch::DrawList &foreground, int width,
                                   int height, bool selecting = false, const Prompts &keys = {},
                                   CombatLighting *lighting = nullptr);

void present(birch::Renderer &renderer, const Game &game, birch::CameraView camera,
             const birch::DrawList &scene, const birch::DrawList &alpha, const birch::DrawList &ui,
             const birch::DrawList &foreground, bool reverseTerrain = false,
             birch::ShadowCasterRange actorCasters = {});
} // namespace bittitan
