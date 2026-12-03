#pragma once

#include "birch/draw_vertex.hpp"
#include "birch/physics.hpp"
#include "birch/world_scene.hpp"

#include <chrono>
#include <memory>
#include <span>

namespace birch {

// Main-thread adapter. The runtime also works headlessly with no visual adapter.
struct ColumnVisuals {
    virtual ~ColumnVisuals() = default;
    virtual void begin_terrain_column(ColumnCoord column, std::size_t vertex_count) = 0;
    virtual void upload_terrain_section(ColumnCoord column, std::span<const DrawVertex> vertices,
                                        Vec3 center, float half_size) = 0;
    virtual void publish_terrain_column(ColumnCoord column) = 0;
    virtual void remove_terrain_column(ColumnCoord column) noexcept = 0;
};

struct ColumnRuntimeConfig {
    StreamRadii radii{1, 2, 3};
    std::size_t workers{2};
    std::size_t pending_columns{4};
    std::size_t column_bytes{8U * 1024U * 1024U};
    std::size_t resident_bytes{128U * 1024U * 1024U};
    std::size_t gpu_bytes{128U * 1024U * 1024U};
    std::size_t upload_bytes{512U * 1024U};
    std::size_t collider_changes{4};
    std::chrono::microseconds commit_budget{2000};
    std::chrono::milliseconds worker_delay{}; // Exercise late work and movement gating.
};

struct ColumnRuntimeStats {
    // Pending bytes are reservations. Resident bytes cover retained voxel,
    // mesh and Jolt shape payloads; GPU bytes count staged and visible buffers.
    std::size_t resident_columns{}, pending_jobs{}, resident_bytes{}, gpu_bytes{}, pending_bytes{};
    std::size_t collider_bytes{};
    std::size_t peak_resident_bytes{}, peak_gpu_bytes{}, peak_pending_bytes{}, peak_pending_jobs{};
    std::size_t collision_stalls{}, stale_results{}, loaded_columns{}, retired_columns{};
    double last_commit_ms{}, max_commit_ms{}, build_ms{}, sample_ms{}, mesh_ms{}, packing_ms{};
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
    void pump();
    [[nodiscard]] bool resident(ColumnCoord column) const;
    [[nodiscard]] std::vector<ColumnCoord> resident_columns() const;
    // Borrowed until pump/observer updates. The simulation copies live identity data.
    [[nodiscard]] std::span<const ScenePlant> column_plants(ColumnCoord column) const;
    [[nodiscard]] bool collision_ready(ColumnCoord column) const;
    [[nodiscard]] bool ready_around(CellCoord cell) const;
    [[nodiscard]] bool allows_motion(Vec3 current, Vec3 destination, float capsule_radius);
    [[nodiscard]] MotorMovementGuard movement_guard();
    [[nodiscard]] std::optional<MaterialId> resident_material(CellCoord cell) const;
    [[nodiscard]] RayQuery visible_ray(Vec3 origin, Vec3 direction, float max_distance) const;
    [[nodiscard]] ColumnRuntimeStats stats() const;

  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace birch
