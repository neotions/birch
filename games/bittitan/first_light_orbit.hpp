#pragma once

#include "birch/render.hpp"

namespace bittitan::outer_ring {
// Four spans of the neighbouring habitat separate during the first volley.
// All other spans stay in the immutable city mesh.
inline constexpr int first = 12, past = 16, count = 80;
inline constexpr int impactTick = 74;
inline constexpr birch::Vec3 hub{-309, 248, 245};
inline constexpr float radius = 276.F;
void draw_hull(birch::DrawList &scene, birch::DrawList &alpha, float open);
birch::Vec3 center();
void draw_spans(birch::DrawList &scene, int strike);
} // namespace bittitan::outer_ring
