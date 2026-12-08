#pragma once

#include "../games/birch_demo/demo_worlds.hpp"

#include "birch/world_play.hpp"
#include <ranges>

namespace birch::app {

// The same high deck now opens across the mountain meadow.
inline constexpr float kVistaDeckYaw = 2.98F;
inline constexpr float kVistaDeckPitch = -.065F;

struct WorldRouteStop {
    Vec3 feet;
    std::optional<Vec3> water;
    std::string_view landmark{};
};

inline Vec3 road_feet(CellCoord cell) {
    return {(static_cast<float>(cell.x) + .5F) * kWorldVoxelSize,
            static_cast<float>(cell.y) * kWorldVoxelSize,
            (static_cast<float>(cell.z) + .5F) * kWorldVoxelSize};
}

inline std::vector<WorldRouteStop> garden_route(const WorldDefinition &world, bool mini,
                                                bool water) {
    const auto plant = world.plant_positions()[0][0];
    std::vector<WorldRouteStop> stops{
        {plant - Vec3{0, 0, .83F},
         water ? std::optional<Vec3>{plant + Vec3{0, .06F, 0}} : std::nullopt}};
    if (!mini) {
        const auto &road = world.landmarks()[0].waypoints;
        const float distance = 224.0F * kWorldVoxelSize;
        const auto spawn = world.spawn();
        for (const auto cell : road) {
            auto point = road_feet(cell);
            const auto delta = point - spawn;
            const auto horizontal = std::hypot(delta.x, delta.z);
            if (horizontal >= distance) {
                const Vec3 previous = stops.back().feet;
                const auto prior = std::hypot(previous.x - spawn.x, previous.z - spawn.z);
                point = lerp(previous, point, (distance - prior) / (horizontal - prior));
                stops.push_back({point, {}});
                break;
            }
            stops.push_back({point, {}});
        }
        // Return by the same bends. Skipping intermediate sections could cut
        // across ungraded terrain or put the camera on the wrong side of the sign.
        for (auto i = stops.size() - 1; i > 0; --i) {
            const auto point = stops[i - 1].feet;
            stops.push_back({point, {}});
        }
    }
    stops.push_back({world.spawn(), {}});
    return stops;
}

inline std::vector<WorldRouteStop> landmark_route(const WorldDefinition &world) {
    std::vector<WorldRouteStop> stops;
    const auto landmarks = world.landmarks();
    if (birch_demo::is_vista(world)) {
        const auto &saddle = landmarks[0];
        const auto &summit = landmarks[1];
        const auto &trailhead = landmarks[2];
        for (auto cell : trailhead.waypoints)
            stops.push_back({road_feet(cell), {}, cell == trailhead.waypoints.back()
                                                    ? trailhead.name : std::string_view{}});
        for (auto cell : summit.waypoints.subspan(1))
            stops.push_back({road_feet(cell), {}, cell == saddle.waypoints.back() ? saddle.name
                                                 : cell == summit.waypoints.back() ? summit.name
                                                                                   : std::string_view{}});
        for (auto cell : world.mountain_return().subspan(1))
            stops.push_back({road_feet(cell), {}});
        for (auto cell : trailhead.waypoints | std::views::reverse | std::views::drop(1))
            stops.push_back({road_feet(cell), {}});
        stops.push_back({world.spawn(), {}});
        return stops;
    }
    for (const auto &landmark : landmarks) {
        for (const auto cell : landmark.waypoints)
            stops.push_back({road_feet(cell), {}});
        stops.back().landmark = landmark.name;
        if (&landmark == &landmarks.back())
            break;
        for (auto it = landmark.waypoints.rbegin(); it != landmark.waypoints.rend(); ++it)
            stops.push_back({road_feet(*it), {}});
        stops.push_back({world.spawn(), {}});
    }
    return stops;
}

// Benchmark input is driven by fixed ticks and authored waypoints. Streaming
// can delay a waypoint; it cannot skip the intervening movement.
class WorldRoute {
  public:
    explicit WorldRoute(std::vector<WorldRouteStop> stops, bool sprint = false)
        : stops_(std::move(stops)), sprint_(sprint) {}
    [[nodiscard]] bool finished() const {
        return current_ == stops_.size();
    }
    [[nodiscard]] std::size_t stop() const {
        return current_;
    }
    [[nodiscard]] std::size_t size() const {
        return stops_.size();
    }
    [[nodiscard]] Vec3 target() const {
        return finished() ? Vec3{} : stops_[current_].feet;
    }
    [[nodiscard]] bool watered() const {
        return watered_;
    }
    [[nodiscard]] Vec3 aim() const {
        return aim_;
    }
    [[nodiscard]] std::span<const std::string_view> visited() const {
        return visited_;
    }

    void step(WorldPlay &play) {
        if (finished() || !play.ready())
            return;
        const auto &waypoint = stops_[current_];
        auto delta = waypoint.feet - play.position();
        delta.y = 0;
        const auto distance = length(delta);
        if (distance > .34F) {
            aim_ = normalized(delta + Vec3{0, -.07F * distance, 0});
            play.tick({normalized(delta) * std::min(1.0F, .15F + distance), false, sprint_});
            return;
        }
        if (waypoint.water) {
            aim_ = normalized(*waypoint.water - play.position() - kWorldEyeOffset);
            const auto hovered = play.hover(play.position() + kWorldEyeOffset, aim_);
            if (!hovered || !hovered->gardenHalf || *hovered->gardenHalf != 0)
                throw std::runtime_error("World replay could not aim at the garden");
            play.tick({}, aim_);
            watered_ = true;
        } else
            play.tick({});
        if (!waypoint.landmark.empty()) {
            if (std::abs(play.position().y - waypoint.feet.y) > .45F)
                throw std::runtime_error("World replay missed the landmark elevation");
            visited_.push_back(waypoint.landmark);
        }
        ++current_;
    }

  private:
    std::vector<WorldRouteStop> stops_;
    std::vector<std::string_view> visited_;
    std::size_t current_{};
    Vec3 aim_{0, -.08F, 1};
    bool watered_{};
    bool sprint_{};
};

} // namespace birch::app
