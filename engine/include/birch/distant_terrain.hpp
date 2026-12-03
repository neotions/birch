#pragma once

#include "birch/draw_vertex.hpp"
#include "birch/world_scene.hpp"

#include <map>
#include <set>

namespace birch {

// 8 x 8 ordinary columns per GPU buffer. Every column occupies a fixed
// contiguous range, so publication masks can change without re-uploading it.
inline constexpr int kDistantPatchSide = 8;
inline constexpr int kDistantSampleStep = 32;
inline constexpr std::uint32_t kDistantColumnVertices =
    6 * (kColumnWidth / kDistantSampleStep) * (kColumnWidth / kDistantSampleStep);
struct DistantDrawRange {
    std::uint32_t first{}, count{};
};
struct DistantTerrainSink {
    virtual ~DistantTerrainSink() = default;
    virtual void upload_distant(ColumnCoord first, std::span<const DrawVertex>, Aabb) = 0;
    virtual void draw_distant_ranges(ColumnCoord first, std::span<const DistantDrawRange>) = 0;
    virtual void remove_distant(ColumnCoord first) noexcept = 0;
};

// Presentation residency only. Knows nothing about physics, sim ticks or the
// full-detail request queue. All methods are called on the draw-owner thread.
class DistantTerrain {
  public:
    explicit DistantTerrain(DistantTerrainSink &sink) : sink_(sink) {}
    void update(const WorldDefinition &, Vec3 observer, int distanceMetres);
    void detail_published(ColumnCoord);
    void detail_removed(ColumnCoord);
    std::size_t patch_count() const noexcept { return patches_.size(); }

  private:
    struct Window {
        ColumnCoord first, last;
        friend bool operator==(const Window &, const Window &) = default;
        bool contains(ColumnCoord c) const noexcept {
            return c.x >= first.x && c.z >= first.z && c.x <= last.x && c.z <= last.z;
        }
    };
    void refresh_ranges(ColumnCoord first);
    DistantTerrainSink &sink_;
    std::optional<Window> window_;
    std::optional<ColumnCoord> observerPatch_;
    std::vector<ColumnCoord> pending_;
    std::size_t next_{};
    std::set<ColumnCoord> patches_, detailed_;
};

} // namespace birch
