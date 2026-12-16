#pragma once

#include "birch/chunk_streamer.hpp"
#include "birch/draw_vertex.hpp"
#include "birch/terrain_views.hpp"

#include <array>
#include <bitset>
#include <limits>
#include <map>
#include <set>
#include <utility>

namespace birch {

// 8 x 8 ordinary columns per GPU buffer. Each owns a contiguous range;
// independently gated risers connect two coarse columns within the patch.
inline constexpr int kMinTerrainDrawDistance = 24;
inline constexpr int kMaxTerrainDrawDistance = 8192;
inline constexpr int kDistantPatchSide = 8;
inline constexpr int kDistantSampleStep = 32;
inline constexpr std::uint32_t kDistantColumnVertices =
    6 * (kColumnWidth / kDistantSampleStep) * (kColumnWidth / kDistantSampleStep);
inline constexpr int kDistantColumnsPerPatch = kDistantPatchSide * kDistantPatchSide;
inline constexpr int kDistantSeamsPerPatch = 2 * kDistantPatchSide * (kDistantPatchSide - 1);
inline constexpr int kDistantMaxDrawRanges = kDistantColumnsPerPatch + kDistantSeamsPerPatch;
// Relief uses the packed 8-voxel exterior lattice to promote raised columns.
enum class DistantLod { alpha, fine, stepped, relief };

struct DistantTerrainStats {
    std::size_t refined_patches{}, raised_columns{};
    std::size_t resident_bytes{}, peak_resident_bytes{};
    std::size_t uploaded_bytes{}, max_upload_bytes{};
    double max_build_ms{}, max_upload_ms{};
};

struct DistantDrawRange {
    std::uint32_t first{}, count{};
};
struct DistantTerrainSink {
    virtual ~DistantTerrainSink() = default;
    // The same key can be replaced. The prior representation must remain
    // drawable until the new upload succeeds.
    virtual void upload_distant(ColumnCoord first, std::span<const DrawVertex>, Aabb) = 0;
    virtual void draw_distant_ranges(ColumnCoord first, std::span<const DistantDrawRange>) = 0;
    virtual void remove_distant(ColumnCoord first) noexcept = 0;
};

// A raised structure cannot be encoded as one height and color per ray.
// Its immutable, world-space triangles belong to the same column masks as
// the ground underneath. The original scene still owns exact occupancy.
struct DistantStructure {
    WorldBounds footprint; // Half-open XZ. min.y is the ground under the model.
    Color ground;
    std::map<ColumnCoord, std::vector<DrawVertex>> columns;
};

// Presentation residency only. Knows nothing about physics, sim ticks or the
// full-detail request queue. All methods are called on the draw-owner thread.
class DistantTerrain {
  public:
    // Structures are borrowed from the mounted scene for the cache's lifetime.
    explicit DistantTerrain(DistantTerrainSink &sink, DistantLod lod = DistantLod::alpha,
                            std::span<const DistantStructure> structures = {})
        : sink_(sink), lod_(lod), structures_(structures) {}
    ~DistantTerrain();
    DistantTerrain(const DistantTerrain &) = delete;
    DistantTerrain &operator=(const DistantTerrain &) = delete;
    // The reader is the same immutable mount on each update; create a new
    // presentation cache when a different mount becomes active.
    void update(const TerrainViews &, Vec3 observer, int distanceMetres);
    void detail_published(ColumnCoord);
    void detail_removed(ColumnCoord);
    // Visual-only transition faces. The interval is invalidated by publication,
    // eviction, and replacement of coarse terrain.
    std::span<const DrawVertex> detail_bridges(const TerrainViews &);
    std::size_t patch_count() const noexcept { return patches_.size(); }
    const DistantTerrainStats &stats() const noexcept { return stats_; }

  private:
    struct Window {
        ColumnCoord first, last;
        friend bool operator==(const Window &, const Window &) = default;
        bool contains(ColumnCoord c) const noexcept {
            return c.x >= first.x && c.z >= first.z && c.x <= last.x && c.z <= last.z;
        }
    };
    struct Seam {
        DistantDrawRange draw;
        int firstColumn{}, secondColumn{};
    };
    struct Patch {
        DistantLod lod{};
        std::size_t bytes{};
        std::bitset<kDistantColumnsPerPatch> raised;
        // Remain valid throughout this eye-height interval. No terrain queries
        // or mesh uploads are needed while the same columns qualify.
        float promoteBelow{-std::numeric_limits<float>::infinity()};
        float demoteAbove{std::numeric_limits<float>::infinity()};
        std::array<DistantDrawRange, kDistantColumnsPerPatch> columns{};
        std::vector<Seam> seams;
        // Each coarse edge records its actual rendered endpoints, including
        // caps/skirts at a refined patch's perimeter.
        std::vector<std::array<float, 2>> edge_heights;
        int edge_step{};
    };
    ExteriorSample ground(const TerrainViews &, std::int64_t x, std::int64_t z) const;
    void adopt(const TerrainViews &, ColumnCoord, DistantLod, float eyeHeight);
    void refresh_ranges(ColumnCoord first);
    DistantTerrainSink &sink_;
    DistantLod lod_;
    std::span<const DistantStructure> structures_;
    DistantTerrainStats stats_;
    std::optional<Window> window_;
    std::optional<ColumnCoord> observerPatch_;
    std::vector<ColumnCoord> pending_;
    std::size_t next_{};
    std::map<ColumnCoord, Patch> patches_;
    std::set<ColumnCoord> detailed_;
    // Immutable exact edge samples belong to one mounted provider and one
    // resident detail column. Coarse patch endpoints are never cached here.
    using EdgeProfile = std::array<ExteriorSample, kColumnWidth>;
    std::map<std::pair<ColumnCoord, int>, EdgeProfile> detail_profiles_;
    std::vector<DrawVertex> bridges_;
    bool bridges_dirty_{true};
};

} // namespace birch
