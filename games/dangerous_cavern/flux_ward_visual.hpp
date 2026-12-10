#pragma once

#include "disciplines.hpp"
#include "birch/render.hpp"

namespace dangerous_cavern {

// A low light wave in world space, not an overlay or a new renderer light
// lane. The caller leaves the moving-light slot to visible projectiles first.
inline std::optional<birch::PointLight> draw_flux_ward(birch::DrawList &translucent, birch::Vec3 feet,
                                                       DisciplineActions::WardPulse pulse) {
    using namespace birch;
    if (pulse.gain <= .002F)
        return {};
    const float radius = AnimationTrack<float>{.57F,2.35F,AnimationCurve::smooth}.sample(pulse.phase);
    const float lift = AnimationTrack<float>{.34F,.94F,AnimationCurve::smooth}.sample(pulse.phase);
    const auto first = translucent.vertices.size();
    translucent.ring(feet+Vec3{0.F,lift,0.F}, radius, .042F,
                     {.73F,.48F,1.F,.48F*pulse.gain}, false);
    for (auto i = first; i < translucent.vertices.size(); ++i)
        translucent.vertices[i].normal = kEmissiveWorldNormal;
    return PointLight{feet+Vec3{0.F,.48F,0.F}, 3.6F,
                      Vec3{.58F,.24F,.97F}*pulse.gain};
}

} // namespace dangerous_cavern
