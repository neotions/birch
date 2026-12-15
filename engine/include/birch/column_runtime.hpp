#pragma once

#include "birch/draw_vertex.hpp"
#include "birch/physics.hpp"
#include "birch/world_scene.hpp"

#include <chrono>
#include <functional>
#include <stdexcept>
#include <memory>
#include <span>

namespace birch {

// Main-thread adapter. The runtime also works headlessly with no visual adapter.
struct ColumnVisuals {
    virtual ~ColumnVisuals() = default;
    // GPU payload allocated at begin, independently of worker and upload formats.
    virtual std::size_t terrain_allocation_bytes(std::size_t vertex_count) const noexcept {
        return vertex_count * sizeof(DrawVertex);
    }
    virtual void begin_terrain_column(ColumnCoord column, std::size_t vertex_count) = 0;
    virtual void upload_terrain_section(ColumnCoord column, std::span<const DrawVertex> vertices,
                                        Vec3 center, float half_size) = 0;
    virtual void publish_terrain_column(ColumnCoord column) = 0;
    virtual void remove_terrain_column(ColumnCoord column) noexcept = 0;
    // Detached replacement allocations must not disturb the old drawable.
    virtual bool supports_terrain_replacement() const noexcept { return false; }
    virtual void begin_terrain_replacement(ColumnCoord, std::size_t) {
        throw std::logic_error("terrain replacement unavailable");
    }
    virtual void upload_terrain_replacement_section(ColumnCoord, std::span<const DrawVertex>, Vec3, float) {
        throw std::logic_error("terrain replacement unavailable");
    }
    virtual void publish_terrain_replacement(ColumnCoord) noexcept {}
    virtual void cancel_terrain_replacement(ColumnCoord) noexcept {}
};

enum class TerrainEditStatus { idle, preparing, ready, committed, busy, invalid,
                               unavailable, occupied, capacity, stale, failed };

struct ColumnRuntimeConfig {
    StreamRadii radii{1, 2, 3};
    int spawn_visual_radius{}; // Desired warmup detail. Pressure may trim visuals, never collision.
    std::size_t workers{2};
    std::size_t pending_columns{4};
    std::size_t column_bytes{8U * 1024U * 1024U};
    std::size_t resident_bytes{128U * 1024U * 1024U};
    std::size_t gpu_bytes{128U * 1024U * 1024U};
    std::size_t upload_bytes{512U * 1024U};
    std::size_t collider_changes{4};
    std::chrono::microseconds commit_budget{2000};
    std::chrono::milliseconds worker_delay{}; // Exercise late work and movement gating.
    // Deterministic replay only: retain a finished ordinary result in its
    // existing bounded slot. Nonblocking, no reentry, borrowed payload.
    std::function<bool(ChunkRequest, const BuiltColumn &)> admit_worker_result;
    // All worlds shed optional detail at the hard cap. A reserve additionally
    // leaves space outside the warmup ring for nearby columns and edits.
    std::optional<std::size_t> prefetch_reserve_bytes{};
};

struct ColumnRuntimeStats {
    // Pending bytes are reservations. Resident bytes cover retained voxel,
    // mesh and Jolt shape payloads; GPU bytes count staged and visible buffers.
    std::size_t resident_columns{}, pending_jobs{}, resident_bytes{}, gpu_bytes{}, pending_bytes{};
    std::size_t collider_bytes{};
    std::size_t peak_resident_bytes{}, peak_gpu_bytes{}, peak_pending_bytes{}, peak_pending_jobs{};
    std::size_t collision_stalls{}, stale_results{}, loaded_columns{}, retired_columns{};
    std::size_t liquid_cells{}, liquid_frontier{}, liquid_visits{}, liquid_remeshes{};
    bool liquid_reached_receiver{};
    double last_commit_ms{}, max_commit_ms{}, build_ms{}, sample_ms{}, mesh_ms{}, packing_ms{};
    ColumnSourceTiming packed_source_total{};
    std::size_t accepted_results{};
    std::size_t pressure_evictions{}, pressure_deferrals{};
    int warmup_visual_radius{};
};

enum class LiquidKind { dry, still, supportedFlow, falling };

struct LiquidSample {
    LiquidKind kind{LiquidKind::dry};
    float fill{}; // Fraction of the sampled voxel covered by the rendered surface.
    float pooled_depth{}; // Metres of supported water above the point; zero in a falling sheet.
    Vec3 direction{}; // Unit current, zero for still water.
    [[nodiscard]] bool wet() const noexcept { return kind != LiquidKind::dry; }
};

// A resident query. Missing columns are unavailable, distinct from known dry cells.
// Current is horizontal and dimensionless. The consumer chooses a drift speed.
struct LiquidSurface {
    bool available{};
    LiquidKind kind{LiquidKind::dry};
    float height{};
    Vec3 current{};
    float turbulence{};
    [[nodiscard]] bool supported() const noexcept {
        return available && (kind == LiquidKind::still || kind == LiquidKind::supportedFlow);
    }
};

struct ColumnQueueSnapshot {
    std::size_t queued{}, working{}, done{}, staged{};
};

// Owned and driven between fixed simulation ticks. The definition, physics world
// and optional visual adapter must outlive the runtime and its joined workers.
class ColumnRuntime {
  public:
    ColumnRuntime(const WorldDefinition &definition, WorldBounds bounds, PhysicsWorld &physics,
                  ColumnVisuals *visuals = nullptr, ColumnRuntimeConfig config = {});
    ~ColumnRuntime();
    ColumnRuntime(const ColumnRuntime &) = delete;
    ColumnRuntime &operator=(const ColumnRuntime &) = delete;

    void update_observer(CellCoord cell);
    // Additional actor demand shares the existing job, byte, and collider budgets.
    void set_additional_observers(std::span<const ColumnCoord> columns);
    void pump();
    // Static resident terrain only, separately from dynamic bodies and liquid.
    [[nodiscard]] CellRead read_terrain(CellCoord cell) const noexcept;
    struct RainSurface {
        float height;
        bool water;
    };
    // World cell coordinates in, metres out. Unknown and retired columns are dry.
    [[nodiscard]] std::optional<RainSurface> rain_surface(std::int64_t x,
                                                          std::int64_t z) const noexcept;
    [[nodiscard]] TerrainEditStatus begin_terrain_edit(std::span<const VoxelEdit> edits);
    // Call on the owner thread immediately before motion. These actor/body
    // bounds describe the current tick, not what was clear during preflight.
    [[nodiscard]] TerrainEditStatus commit_terrain_edit(std::span<const Aabb> liveOccupancy);
    [[nodiscard]] TerrainEditStatus terrain_edit_status() const noexcept;
    // Gameplay starts with this receipted variant; an unqualified commit cannot
    // publish it. Save the live nonzero token after a preparing result. Terminal
    // outcomes stay ticketed until a new real batch; no-op/rejected starts issue none.
    [[nodiscard]] TerrainEditStatus begin_receipted_terrain_edit(std::span<const VoxelEdit> edits);
    [[nodiscard]] std::uint64_t terrain_edit_ticket() const noexcept;
    [[nodiscard]] TerrainEditStatus terrain_edit_status(std::uint64_t ticket) const noexcept;
    [[nodiscard]] TerrainEditStatus commit_terrain_edit(std::uint64_t ticket,
                                                      std::span<const Aabb> liveOccupancy);
    void cancel_terrain_edit(std::uint64_t ticket) noexcept;
    [[nodiscard]] std::uint64_t terrain_revision() const noexcept;
    [[nodiscard]] std::span<const ColumnCoord> last_terrain_edit_columns() const noexcept;
    void advance_liquid();
    // Replace the closed gates together. Only authored air in the flow domain is
    // gateable; this does not change physical collision or finite pool levels.
    // Returns false for an invalid set or a no-op. Wetness/mesh are withdrawn
    // immediately, then the bounded source-fed flow advances on fixed ticks.
    bool set_liquid_gates(std::span<const CellCoord> closed);
    bool set_liquid_gate(CellCoord cell, bool closed);
    void append_liquid_vertices(std::vector<DrawVertex> &out, double seconds = -1.0) const;
    void enable_flow_sounds();
    [[nodiscard]] std::span<const SoundSource> flow_sounds() const noexcept;
    void append_liquid_flecks(std::vector<DrawVertex> &out, double seconds) const;
    [[nodiscard]] bool resident(ColumnCoord column) const;
    [[nodiscard]] std::vector<ColumnCoord> resident_columns() const;
    // Borrowed until pump/observer updates. A retiring column keeps its plant
    // owners while its published visual is still drawable.
    [[nodiscard]] std::span<const ScenePlant> column_plants(ColumnCoord column) const;
    [[nodiscard]] std::size_t plant_revision() const noexcept;
    [[nodiscard]] bool collision_ready(ColumnCoord column) const;
    [[nodiscard]] bool ready_around(CellCoord cell) const;
    [[nodiscard]] bool allows_motion(Vec3 current, Vec3 destination, float capsule_radius);
    [[nodiscard]] MotorMovementGuard movement_guard();
    [[nodiscard]] std::optional<MaterialId> resident_material(CellCoord cell) const;
    [[nodiscard]] LiquidSurface liquid_surface(Vec3 position) const;
    [[nodiscard]] LiquidSample liquid_sample(Vec3 position) const;
    // Geometric surface distance for legacy surface probes. Movement must use
    // pooled_depth from liquid_sample, not the height of a falling column.
    [[nodiscard]] float liquid_depth(Vec3 position) const;
    [[nodiscard]] RayQuery visible_ray(Vec3 origin, Vec3 direction, float max_distance) const;
    [[nodiscard]] RayQuery solid_ray(Vec3 origin, Vec3 direction, float max_distance) const;
    [[nodiscard]] ColumnRuntimeStats stats() const;
    [[nodiscard]] ColumnQueueSnapshot queue_snapshot() const;
    [[nodiscard]] std::optional<ColumnWindow> prefetch_window() const noexcept;

  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace birch
