#pragma once

#include "demo_worlds.hpp"
#include "birch/world_play.hpp"

namespace birch_demo {

[[nodiscard]] ColumnRuntimeConfig demo_streaming_config(WorldMode mode);

// Used by the demo front ends and scenario tests. The engine constructor
// accepts the already selected source, tuning, and optional playable window.
class DemoWorldPlay : public WorldPlay {
  public:
    explicit DemoWorldPlay(WorldMode mode = WorldMode::peaceful, ColumnVisuals *visuals = nullptr)
        : DemoWorldPlay(mode, visuals, demo_streaming_config(mode)) {}
    DemoWorldPlay(WorldMode mode, ColumnVisuals *visuals, ColumnRuntimeConfig config,
                  PlayerContent content = {})
        : WorldPlay(DemoWorldDefinition(mode), visuals, config, std::move(content),
                    mode == WorldMode::mini ? std::optional{scene_bounds(true)} : std::nullopt) {}
    explicit DemoWorldPlay(bool mini, ColumnVisuals *visuals = nullptr, ColumnRuntimeConfig config = {})
        : DemoWorldPlay(mini ? WorldMode::mini : WorldMode::peaceful, visuals, config) {}
    using WorldPlay::WorldPlay;
};

} // namespace birch_demo
