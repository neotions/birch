#pragma once

#include "birch/render_settings.hpp"
#include "demo_world_play.hpp"
#include "lab_burst.hpp"
#include "lab_night_shade.hpp"

namespace birch_demo {

struct WorldMount {
    WorldDefinition definition;
    std::optional<WorldBounds> playableWindow{};
    std::optional<GraphicsProfile> graphics{};
};

// The demo selects content and composes the Lab wings before worker threads
// can read the source. Mini clips play, not the parent scene's geometry halo.
inline WorldMount mount_world(WorldMode mode) {
    if (mode == WorldMode::laboratory) {
        auto definition = lab_burst::definition();
        lab_night_shade::add_room(definition);
        return {std::move(definition)};
    }
    return {DemoWorldDefinition{mode},
            mode == WorldMode::mini ? std::optional{scene_bounds(true)} : std::nullopt};
}

} // namespace birch_demo
