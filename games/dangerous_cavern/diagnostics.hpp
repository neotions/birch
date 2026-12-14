#pragma once

#include "../../app/playtest_diagnostics.hpp"
#include "knockwater_props.hpp"
#include "knockwater_scene.hpp"
#include "launch.hpp"

namespace dangerous_cavern {
static_assert(packRevision == 14 && knockwater::packRevision == 6);
inline constexpr auto diagnosticPacks = "brook14-knockwater6";

inline std::string_view room_tag(birch::Vec3 eye) {
    using namespace knockwater;
    if (eye.y < 32.F && eye.x > 408.F) return "upfall";
    if (lengthSquared(eye - fishery) < 23.F * 23.F ||
        lengthSquared(eye - oldKnock) < 22.F * 22.F) return "fishery";
    const auto at = std::ranges::min_element(route, {}, [eye](auto p) { return lengthSquared(p - eye); });
    const auto i = at - route.begin();
    return i < 7 ? "swallow" : i < 17 ? "flutes" : i < 29 ? "cathedral" :
           i < 38 ? "whalefall" : i < 48 ? "hanging-wood" : "tarn";
}

inline void observe_focus(bool online, bool cave, birch::Vec3 eye, std::string_view name) {
#ifdef BIRCH_ALPHA_CONSOLE
    // Only these authored IDs can leave the client, even on a modded host.
    auto tag = name.empty() ? "none" : "other";
    if (cave) {
        for (const auto &s : knockwater::stations) {
            if (s.name != name) continue;
            using knockwater::Use;
            tag = s.use == Use::supper ? "ned" : s.use == Use::supply ? "shelf" :
                  s.use == Use::feed ? "chute" : s.use == Use::hammer ? "hammer" : "station";
            break;
        }
    }
    birch::app::diagnostics::location(online ? "multiplayer" : "solo", cave ? room_tag(eye) : "brook", tag);
#else
    (void)online; (void)cave; (void)eye; (void)name;
#endif
}
} // namespace dangerous_cavern
