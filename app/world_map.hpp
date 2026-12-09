#pragma once

#include "birch/terrain_views.hpp"
#include "birch/ui_components.hpp"
#include "birch/ui_style.hpp"
#include "birch/world_scene.hpp"
#include "ui_icons.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <future>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace birch::app {

// +X is east and +Z is south. The small fixtures fit at 1:1 aspect; larger
// realms use a local area clamped to playable bounds.
struct MapRegion {
    std::int64_t x{}, z{}, cells{};

    [[nodiscard]] Vec3 fraction(Vec3 metres) const {
        if (cells <= 0)
            return {};
        return {(metres.x / kWorldVoxelSize - static_cast<float>(x)) / static_cast<float>(cells),
                (metres.z / kWorldVoxelSize - static_cast<float>(z)) / static_cast<float>(cells), 0};
    }
};

inline MapRegion map_region(WorldBounds bounds, Vec3 feet, std::int64_t localCells) {
    const auto cells = std::min({localCells, bounds.max.x - bounds.min.x, bounds.max.z - bounds.min.z});
    if (cells <= 0)
        return {};
    const auto axis = [cells](float metres, std::int64_t low, std::int64_t high) {
        const auto center = static_cast<std::int64_t>(std::floor(metres / kWorldVoxelSize));
        return std::clamp(center - cells / 2, low, high - cells);
    };
    return {axis(feet.x, bounds.min.x, bounds.max.x), axis(feet.z, bounds.min.z, bounds.max.z), cells};
}

inline std::array<Vec3, 3> map_arrow(Vec3 point, Vec3 facing, float size) {
    return ui::map_arrow(point, {facing.x, facing.z, 0}, size);
}

// A borrowed view into the active objective snapshot. The maps never advance,
// filter by gameplay status, or otherwise mutate the objective system.
struct WorldMapObjective {
    Vec3 position;
    std::string_view label;
};

struct MapObjectivePoint {
    Vec3 position;
    bool atEdge;
};

inline bool finite_map_point(Vec3 p) {
    return std::isfinite(p.x) && std::isfinite(p.y);
}

// Preserve bearing for an objective beyond the visible map. Normalized points
// land slightly inside the edge so the marker is still visible as a whole.
inline std::optional<MapObjectivePoint> map_objective_point(Vec3 player, Vec3 target) {
    if (!finite_map_point(player) || !finite_map_point(target))
        return {};
    constexpr float low = .045F, high = 1.F - low;
    if (target.x >= 0.F && target.x <= 1.F && target.y >= 0.F && target.y <= 1.F)
        return MapObjectivePoint{{std::clamp(target.x, low, high), std::clamp(target.y, low, high), 0}, false};
    constexpr float originInset = .12F;
    const Vec3 origin{std::clamp(player.x, originInset, 1.F - originInset),
                      std::clamp(player.y, originInset, 1.F - originInset), 0};
    const Vec3 delta{target.x - origin.x, target.y - origin.y, 0};
    float along = 1.F;
    if (delta.x > 0.F)
        along = std::min(along, (high - origin.x) / delta.x);
    else if (delta.x < 0.F)
        along = std::min(along, (low - origin.x) / delta.x);
    if (delta.y > 0.F)
        along = std::min(along, (high - origin.y) / delta.y);
    else if (delta.y < 0.F)
        along = std::min(along, (low - origin.y) / delta.y);
    return MapObjectivePoint{origin + delta * along, true};
}

class WorldMap {
  public:
    static constexpr int tiles = 64;

    void sample(const TerrainViews &terrain, WorldBounds playableBounds, Vec3 feet,
                std::int64_t localCells, std::span<const SceneLandmark> landmarks) {
        sample_region(terrain, map_region(playableBounds, feet, localCells), landmarks);
    }

    void sample(const WorldDefinition &world, WorldBounds bounds, Vec3 feet) {
        sample(TerrainViews{world}, bounds, feet, world.terrain_presentation().mapCells,
               world.landmarks());
    }

    // This cache belongs to one mounted world. Static base terrain is shared
    // between the two map views; player and objective positions stay live.
    // Suppress tiny position-driven refreshes to avoid walking the provider
    // on each frame or on either side of a single voxel boundary.
    void refresh(const TerrainViews &terrain, WorldBounds playableBounds, Vec3 feet,
                 std::int64_t localCells, std::span<const SceneLandmark> landmarks) {
        const auto next = map_region(playableBounds, feet, localCells);
        if (needs_refresh(next, feet))
            sample_region(terrain, next, landmarks);
    }

    // Session-owned cache: the immutable terrain source must outlive this map.
    // Only one tile is in flight. Keep showing the last complete tile while
    // its replacement loads; never wait for packed column I/O on the HUD path.
    void refresh_background(TerrainViews terrain, WorldBounds playableBounds, Vec3 feet,
                            std::int64_t localCells, std::span<const SceneLandmark> landmarks) {
        const auto next = map_region(playableBounds, feet, localCells);
        if (pending_.valid()) {
            if (pending_.wait_for(std::chrono::seconds{0}) != std::future_status::ready)
                return;
            const auto sampled = pending_.get();
            // A teleport can make a completed job irrelevant. Leave the
            // published snapshot intact and immediately request the new area.
            if (sampled.region.cells == next.cells && covers(sampled.region, feet))
                publish(sampled, landmarks);
        }
        if (next.cells > 0 && needs_refresh(next, feet))
            pending_ = std::async(std::launch::async, [terrain, next] { return read_tile(terrain, next); });
    }

    [[nodiscard]] MapRegion region() const { return region_; }
    [[nodiscard]] const ui::MapTile &tile(int x, int z) const {
        return terrain_[static_cast<std::size_t>(z * tiles + x)];
    }

    [[nodiscard]] ui::MapView view(Vec3 feet, Vec3 facing) const {
        return make_view(region_.fraction(feet), facing, markers_);
    }

    // The returned view borrows the map storage and input labels. Consume it
    // before the next refresh or view call.
    [[nodiscard]] ui::MapView view(Vec3 feet, Vec3 facing,
                                   std::span<const WorldMapObjective> objectives) {
        const auto player = region_.fraction(feet);
        if (objectives.empty())
            return make_view(player, facing, markers_);
        visibleMarkers_.clear();
        visibleMarkers_.reserve(markers_.size() + objectives.size());
        // Let the panel's label collision policy favor active objectives.
        for (const auto &objective : objectives)
            if (const auto point = map_objective_point(player, region_.fraction(objective.position)))
                visibleMarkers_.push_back({point->position, objective.label, ui::UiIcon::map});
        visibleMarkers_.insert(visibleMarkers_.end(), markers_.begin(), markers_.end());
        return make_view(player, facing, visibleMarkers_);
    }

    void draw_minimap(DrawList &draw, ui::Viewport viewport, Vec3 feet, Vec3 facing,
                      std::span<const WorldMapObjective> objectives = {}, std::string_view location = {}) const {
        constexpr float margin = 14.F, top = 80.F, pad = 6.F, header = 20.F;
        // Keep clear of the left vitals column, the right Map/Bag controls and
        // the bottom action bar, rather than squeezing labels into tiny views.
        const auto side = std::min({154.F, viewport.width - 254.F, viewport.height - 188.F});
        const auto player = region_.fraction(feet);
        if (region_.cells <= 0 || side < 88.F || !std::isfinite(viewport.width) ||
            !std::isfinite(viewport.height) || !finite_map_point(player))
            return;

        const float x = viewport.width - margin - pad - side;
        constexpr float y = top + header;
        ui::hud_card(draw, x - pad, top, side + 2.F * pad, side + header + pad);
        constexpr auto text = ui::ui_neutral(.90F, 1.F);
        const auto savedStyle = draw.text_style;
        draw.text_style = DrawList::TextStyle::modern;
        draw.text(x, top + 6.F, "Local map", 1.1F, text);
        draw.text(x + side - draw.text_width("N ^", 1.1F), top + 6.F, "N ^", 1.1F, text);
        if (!location.empty()) {
            const auto label = std::string(location);
            const auto labelY = top + header + side + pad + 5.F;
            const auto labelScale = std::min(1.10F, 1.10F * side / std::max(1.F, draw.text_width(label, 1.10F)));
            ui::hud_card(draw, x - pad, labelY, side + 2.F * pad, 19.F);
            draw.text(x + (side - draw.text_width(label, labelScale)) * .5F, labelY + 5.F, label, labelScale, text);
        }
        draw.text_style = savedStyle;

        // Crop the already-sampled terrain at a local zoom. Drawing is bounded
        // at 16x16 quads regardless of world size and never calls the provider.
        const float extent = std::clamp(96.F / static_cast<float>(region_.cells), .25F, .75F);
        const float left = std::clamp(player.x - extent * .5F, 0.F, 1.F - extent);
        const float upper = std::clamp(player.y - extent * .5F, 0.F, 1.F - extent);
        const auto local = [=](Vec3 p) { return Vec3{(p.x - left) / extent, (p.y - upper) / extent, 0}; };
        const auto pixel = [=](Vec3 p) { return Vec3{x + p.x * side, y + p.y * side, 0}; };
        constexpr int grid = 16;
        const float block = side / grid;
        const auto index = [=](float start, int i) {
            const auto at = start + extent * (static_cast<float>(i) + .5F) / grid;
            return std::clamp(static_cast<int>(at * tiles), 0, tiles - 1);
        };
        for (int tz = 0; tz < grid; ++tz)
            for (int tx = 0; tx < grid; ++tx) {
                const int sx = index(left, tx), sz = index(upper, tz);
                const auto &sampled = tile(sx, sz);
                const float rise = tile(std::max(0, sx - 1), sz).elevation -
                                   tile(sx, std::max(0, sz - 1)).elevation;
                const float light = std::clamp(1.F + rise * .023F, .64F, 1.27F);
                draw.rect(x + static_cast<float>(tx) * block, y + static_cast<float>(tz) * block, block, block,
                          {std::min(1.F, sampled.color.r * light), std::min(1.F, sampled.color.g * light),
                           std::min(1.F, sampled.color.b * light), 1.F});
            }

        const auto here = local(player);
        const auto triangle = [&](Vec3 a, Vec3 b, Vec3 c, Color color) {
            constexpr Vec3 normal{0, 0, 1};
            draw.vertices.push_back({a, normal, color});
            draw.vertices.push_back({b, normal, color});
            draw.vertices.push_back({c, normal, color});
        };
        const auto diamond = [&](Vec3 p, float radius, Color color) {
            const auto n = p + Vec3{0, -radius, 0}, e = p + Vec3{radius, 0, 0};
            const auto s = p + Vec3{0, radius, 0}, w = p + Vec3{-radius, 0, 0};
            triangle(n, e, s, color);
            triangle(n, s, w, color);
        };
        constexpr auto contrast = ui::ui_neutral(.08F, 1.F);
        constexpr Color objectiveInk{.56F, .91F, .96F, 1.F};
        for (const auto &objective : objectives) {
            const auto target = local(region_.fraction(objective.position));
            if (const auto marker = map_objective_point(here, target)) {
                const auto p = pixel(marker->position);
                diamond(p, 6.F, contrast);
                diamond(p, 4.F, objectiveInk);
                if (marker->atEdge)
                    diamond(p, 2.F, contrast);
            }
        }
        constexpr float arrowInset = 8.F;
        const auto point = pixel({std::clamp(here.x, arrowInset / side, 1.F - arrowInset / side),
                                  std::clamp(here.y, arrowInset / side, 1.F - arrowInset / side), 0});
        const auto border = map_arrow(point, facing, arrowInset);
        triangle(border[0], border[1], border[2], contrast);
        const auto arrow = map_arrow(point, facing, 6.F);
        triangle(arrow[0], arrow[1], arrow[2], {.99F, .84F, .39F, 1.F});
    }

  private:
    struct SampledRegion {
        MapRegion region;
        std::array<CartographicSample, tiles * tiles> samples;
    };

    static bool covers(MapRegion region, Vec3 feet) {
        const auto point = region.fraction(feet);
        return region.cells > 0 && finite_map_point(point) &&
               point.x >= 0.F && point.x <= 1.F && point.y >= 0.F && point.y <= 1.F;
    }

    bool needs_refresh(MapRegion next, Vec3 feet) const {
        const auto movement = std::max(std::abs(next.x - region_.x), std::abs(next.z - region_.z));
        const auto limit = std::max<std::int64_t>(1, next.cells / 8);
        return next.cells != region_.cells || movement >= limit ||
               (!covers(region_, feet) && movement != 0);
    }

    static SampledRegion read_tile(const TerrainViews &terrain, MapRegion region) {
        SampledRegion result{region, {}};
        if (region.cells > 0)
            terrain.map_tile(CartographicLayer::navigation,
                             {region.x, region.z, region.cells, region.cells, tiles, tiles}, result.samples);
        return result;
    }

    void sample_region(const TerrainViews &terrain, MapRegion region, std::span<const SceneLandmark> landmarks) {
        publish(read_tile(terrain, region), landmarks);
    }

    void publish(const SampledRegion &result, std::span<const SceneLandmark> landmarks) {
        region_ = result.region;
        markers_.clear();
        if (region_.cells <= 0)
            return;
        for (std::size_t i = 0; i < terrain_.size(); ++i)
            terrain_[i] = {static_cast<float>(result.samples[i].height), result.samples[i].color};
        for (const auto &marker : landmarks)
            markers_.push_back({region_.fraction(marker.position), marker.name,
                marker.biome == "Laboratory" ? chamber_icon(marker.name) : std::nullopt});
    }

    [[nodiscard]] ui::MapView make_view(Vec3 player, Vec3 facing, std::span<const ui::MapMarker> markers) const {
        return {terrain_, tiles, player, {facing.x, facing.z, 0},
                static_cast<float>(region_.cells) * kWorldVoxelSize, markers, "M / Esc to close"};
    }

    MapRegion region_{};
    std::array<ui::MapTile, tiles * tiles> terrain_{};
    std::vector<ui::MapMarker> markers_;
    std::vector<ui::MapMarker> visibleMarkers_;
    // Destroying the session joins the single in-flight read before the
    // caller can release its terrain source.
    std::future<SampledRegion> pending_;
};

} // namespace birch::app
