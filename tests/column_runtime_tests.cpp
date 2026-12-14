#include "../games/birch_demo/demo_world_play.hpp"
#include "birch/column_runtime.hpp"
#include "birch/terrain_capacity.hpp"
#include "../app/terrain_budget.hpp"
#include "birch/content.hpp"
#include "birch/world_play.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <map>
#include <set>
#include <stdexcept>
#include <thread>

namespace {
using namespace birch;
using namespace birch_demo;
using namespace std::chrono_literals;

void check(bool condition, const char *message) {
    if (!condition)
        throw std::runtime_error(message);
}

template <class Condition> void pump_until(ColumnRuntime &runtime, Condition done) {
    const auto deadline = std::chrono::steady_clock::now() + 10s;
    while (!done()) {
        check(std::chrono::steady_clock::now() < deadline, "World stream did not advance");
        runtime.pump();
        std::this_thread::sleep_for(1ms);
    }
}

struct FakeVisuals : ColumnVisuals {
    struct Column {
        std::size_t expected{}, uploaded{};
        bool published{};
    };
    std::map<ColumnCoord, Column> columns;
    bool fail_upload{};
    std::size_t removals{};

    void begin_terrain_column(ColumnCoord key, std::size_t count) override {
        check(columns.try_emplace(key, Column{count}).second, "duplicate GPU column allocation");
    }

    void upload_terrain_section(ColumnCoord key, std::span<const DrawVertex> vertices, Vec3,
                                float) override {
        if (fail_upload) {
            fail_upload = false;
            throw std::runtime_error("injected upload error");
        }
        auto &column = columns.at(key);
        check(!column.published && !vertices.empty() && vertices.size() % 3 == 0 &&
                  vertices.size() <= column.expected - column.uploaded,
              "invalid staged upload");
        column.uploaded += vertices.size();
    }

    void publish_terrain_column(ColumnCoord key) override {
        auto &column = columns.at(key);
        check(!column.published && column.uploaded == column.expected,
              "partially uploaded column reached draw list");
        column.published = true;
    }

    void remove_terrain_column(ColumnCoord key) noexcept override {
        removals += columns.erase(key);
    }
};

void laboratory_packs_all_visual_columns() {
    FakeVisuals visuals;
    auto config = birch_demo::demo_streaming_config(WorldMode::laboratory);
    config.spawn_visual_radius = config.radii.prefetch;
    DemoWorldPlay play(WorldMode::laboratory, &visuals, config);
    std::set<ColumnCoord> checked;
    for (const auto &spot : play.definition().landmarks()) {
        play.teleport(spot.position);
        const auto deadline = std::chrono::steady_clock::now() + 12s;
        while (!play.ready()) {
            check(std::chrono::steady_clock::now() < deadline, "Laboratory never reached rendered room");
            play.pump();
            std::this_thread::sleep_for(1ms);
        }
        for (const auto &[key, column] : visuals.columns) {
            if (!column.published)
                continue;
            check(column.expected > 0 && column.uploaded == column.expected,
                  "Laboratory published an incomplete visual column");
            checked.insert(key);
        }
    }
    check(checked.size() == 16, "Laboratory did not publish all sixteen columns");
}

ColumnRuntimeConfig test_config() {
    ColumnRuntimeConfig config;
    config.radii = {0, 0, 0};
    config.workers = 1;
    config.pending_columns = 1;
    config.upload_bytes = 64U * 1024U;
    config.worker_delay = 20ms;
    return config;
}

void stale_and_retry() {
    DemoWorldDefinition definition;
    PhysicsWorld physics;
    FakeVisuals visuals;
    constexpr CellCoord spawn{kWorldSceneCenter + 16, 33, kWorldSceneCenter + 16},
        east{kWorldSceneCenter + 80, 33, kWorldSceneCenter + 16};
    const ColumnCoord second = columnOf(east);
    {
        ColumnRuntime runtime(definition, kWorldSceneBounds, physics, &visuals, test_config());
        runtime.update_observer(spawn);
        runtime.pump();
        check(!runtime.collision_ready(kMiniColumn), "slow worker fabricated spawn collision");
        check(runtime.visible_ray(definition.spawn(), {1, 0, 0}, 1).status ==
                  QueryStatus::missingWorld,
              "hover inspected unloaded cells");

        pump_until(runtime, [&] { return visuals.columns.contains(kMiniColumn); });
        check(!runtime.resident(kMiniColumn) && !visuals.columns.at(kMiniColumn).published &&
                  physics.section_count() == 0,
              "column published before its upload completed");
        runtime.update_observer(east);
        pump_until(runtime, [&] { return runtime.collision_ready(second); });
        check(!visuals.columns.contains(kMiniColumn) && runtime.stats().stale_results == 1 &&
                  runtime.stats().loaded_columns == 1,
              "stale partially uploaded column reached SDL or physics");

        runtime.update_observer(spawn);
        visuals.fail_upload = true;
        bool failed = false;
        try {
            pump_until(runtime, [&] { return runtime.collision_ready(kMiniColumn); });
        } catch (const std::runtime_error &error) {
            check(std::string_view(error.what()) == "injected upload error",
                  "unexpected World graphics failure");
            failed = true;
        }
        check(failed && !runtime.resident(kMiniColumn), "partial result published after failure");
        pump_until(runtime, [&] { return runtime.collision_ready(kMiniColumn); });
        check(runtime.stats().loaded_columns == 2 && runtime.stats().retired_columns == 1 &&
                  runtime.stats().collider_bytes == physics.section_bytes(),
              "column retry corrupted residency or accounting");
    }
    check(physics.section_count() == 0 && physics.section_bytes() == 0 && visuals.columns.empty() &&
              visuals.removals == 3,
          "runtime did not release its GPU and Jolt allocations");
}

void optional_detail_yields_to_movement() {
    const DemoWorldDefinition definition(WorldMode::mini);
    PhysicsWorld physics;
    FakeVisuals visuals;
    auto config = test_config();
    config.radii = {0, 1, 1};
    // Reserve the entire soft budget. Only the required column can publish.
    config.prefetch_reserve_bytes = config.gpu_bytes;
    config.worker_delay = 0ms;
    constexpr CellCoord spawn{kWorldSceneCenter + 16, 33, kWorldSceneCenter + 16},
        east{kWorldSceneCenter + 80, 33, kWorldSceneCenter + 16};
    ColumnRuntime runtime(definition, scene_bounds(true), physics, &visuals, config);
    for (auto point : {spawn, east, spawn}) {
        runtime.update_observer(point);
        runtime.pump(); // Backtracking can start on an already-ready retained column.
        pump_until(runtime, [&] {
            return runtime.ready_around(point) && runtime.stats().pending_jobs == 0;
        });
        std::size_t expected = 0;
        for (const auto &[key, buffer] : visuals.columns) {
            check(runtime.resident(key) && buffer.published, "orphaned optional column");
            expected += buffer.expected * sizeof(DrawVertex);
        }
        check(visuals.columns.at(columnOf(point)).published && visuals.columns.size() <= 2 &&
              runtime.stats().gpu_bytes == expected && runtime.stats().peak_gpu_bytes <= config.gpu_bytes,
              "prefetch pressure lost required terrain or leaked GPU storage");
        const auto builds = runtime.stats().accepted_results;
        for (int i = 0; i < 10; ++i) runtime.pump();
        check(runtime.stats().accepted_results == builds && runtime.stats().pending_jobs == 0,
              "optional detail resubmitted without observer movement");
    }
}

void spawn_waits_for_visual_ring() {
    const DemoWorldDefinition definition(WorldMode::mini);
    PhysicsWorld physics;
    FakeVisuals visuals;
    auto config = test_config();
    config.radii = {0, 1, 1};
    config.spawn_visual_radius = 1;
    ColumnRuntime runtime(definition, scene_bounds(true), physics, &visuals, config);
    constexpr CellCoord spawn{kWorldSceneCenter + 16, 33, kWorldSceneCenter + 16};
    runtime.update_observer(spawn);
    pump_until(runtime, [&] { return runtime.collision_ready(kMiniColumn); });
    check(!runtime.ready_around(spawn), "spawn became ready while the adjacent visual ring loaded");
    pump_until(runtime, [&] { return runtime.ready_around(spawn); });
    check(runtime.stats().resident_columns == 4, "spawn did not wait for clipped visual ring");
    check(!runtime.collision_ready({kMiniColumn.x + 1, kMiniColumn.z + 1}),
          "visual warmup expanded the physics window");
}

void inlet_survives_streaming_and_replays() {
    const DemoWorldDefinition definition;
    const auto source = definition.liquid_source();
    check(source && definition.material(source->cell) == MaterialId{0},
          "inlet begins at a source over a dry authored bed");
    const auto sourceColumn = columnOf(source->cell);
    // Walk the first streaming seam downstream of the source.
    constexpr auto offset = kWorldSceneCenter - 2048;
    const CellCoord seam{2077 + offset, 49, 2112 + offset};
    const CellCoord upstreamSeam{2077 + offset, 49, 2111 + offset};
    check(columnOf(seam) != columnOf(upstreamSeam), "fixture crosses a streamed column seam");
    const Vec3 feet{(static_cast<float>(source->cell.x) + .5F) * kWorldVoxelSize,
                    static_cast<float>(source->cell.y) * kWorldVoxelSize + .02F,
                    (static_cast<float>(source->cell.z) + .5F) * kWorldVoxelSize};
    const auto play = [&](bool evictDuringFlow) {
        PhysicsWorld physics;
        FakeVisuals visuals;
        auto config = test_config();
        config.worker_delay = {};
        config.upload_bytes = 2U * 1024U * 1024U;
        ColumnRuntime runtime(definition, definition.bounds(), physics, &visuals, config);
        runtime.update_observer(source->cell);
        pump_until(runtime, [&] { return runtime.collision_ready(sourceColumn); });
        const auto colliders = physics.section_count();
        const auto colliderBytes = physics.section_bytes();
        for (int step = 0; step < 180 && runtime.stats().liquid_frontier; ++step) {
            const auto before = runtime.stats();
            runtime.advance_liquid();
            check(runtime.stats().liquid_visits - before.liquid_visits <= 12, "bounded liquid step");
            if (evictDuringFlow && step == 3) {
                runtime.update_observer(seam);
                pump_until(runtime, [&] { return runtime.collision_ready(columnOf(seam)); });
                check(!runtime.resident_material(source->cell), "source column genuinely evicted");
            }
            if (evictDuringFlow && step == 20) {
                runtime.update_observer(source->cell);
                pump_until(runtime, [&] { return runtime.collision_ready(sourceColumn); });
            }
        }
        const auto settled = runtime.stats();
        check(settled.liquid_cells > 100 && settled.liquid_cells < 2048 &&
                  settled.liquid_reached_receiver && settled.liquid_frontier == 0,
              "flow crosses multiple columns and reaches Birch Pond within the budget");
        check(runtime.resident_material(source->cell) == source->material &&
                  runtime.liquid_depth(feet) > .15F &&
                  runtime.liquid_depth(feet + Vec3{0, .25F, 0}) == 0.F,
              "returning source reports the same shallow liquid depth");
        if (!evictDuringFlow)
            check(physics.section_count() == colliders && physics.section_bytes() == colliderBytes,
                  "flow does not rebuild terrain colliders");
        for (int i = 0; i < 30; ++i)
            runtime.advance_liquid();
        check(runtime.stats().liquid_visits == settled.liquid_visits &&
                  runtime.stats().liquid_remeshes == settled.liquid_remeshes,
              "settled fluid performs no visits or remeshing");

        std::vector<DrawVertex> meshes;
        runtime.append_liquid_vertices(meshes);
        check(!meshes.empty(), "resident creek sections have a visible mesh");
        runtime.update_observer(seam);
        pump_until(runtime, [&] { return runtime.collision_ready(columnOf(seam)); });
        check(runtime.resident_material(seam) == source->material,
              "settled water survives publication downstream of the seam");
        return std::pair{settled, meshes};
    };
    const auto [first, a] = play(false);
    const auto [replayed, b] = play(true);
    check(first.liquid_cells == replayed.liquid_cells &&
              first.liquid_visits == replayed.liquid_visits &&
              first.liquid_remeshes == replayed.liquid_remeshes,
          "flow endpoint and exact work are independent of eviction");
    check(std::equal(a.begin(), a.end(), b.begin(), b.end(), [](auto x, auto y) {
              return x.position == y.position && x.normal == y.normal && x.color == y.color;
          }),
          "eviction replay produces identical visible geometry");
}

CellCoord water_cell(Vec3 point) {
    const auto cells = point / kWorldVoxelSize;
    return {static_cast<std::int64_t>(std::floor(cells.x)),
            static_cast<std::int64_t>(std::floor(cells.y)),
            static_cast<std::int64_t>(std::floor(cells.z))};
}

void creek_mesh_and_flecks_follow_wet_terrain() {
    const DemoWorldDefinition definition;
    PhysicsWorld physics;
    FakeVisuals visuals;
    auto config = test_config();
    config.radii = {1, 1, 1};
    config.spawn_visual_radius = 1;
    config.upload_bytes = 2U * 1024U * 1024U;
    ColumnRuntime runtime(definition, definition.bounds(), physics, &visuals, config);
    constexpr auto offset = kWorldSceneCenter - 2048;
    constexpr CellCoord seam{2077 + offset, 49, 2112 + offset};
    runtime.update_observer(seam);
    pump_until(runtime, [&] { return runtime.ready_around(seam); });
    for (int step = 0; step < 180 && runtime.stats().liquid_frontier; ++step)
        runtime.advance_liquid();
    check(runtime.stats().liquid_reached_receiver, "creek fixture did not reach its outlet");

    std::vector<DrawVertex> mesh;
    runtime.append_liquid_vertices(mesh);
    using Point = std::array<float, 3>;
    const auto point = [](Vec3 p) -> Point { return {p.x, p.y, p.z}; };
    std::set<std::array<Point, 3>> triangles;
    std::map<std::array<Point, 2>, unsigned> topEdges;
    bool exposedAir = false, matchedDrop = false;
    const float seamZ = static_cast<float>(seam.z) * kWorldVoxelSize;
    check(!mesh.empty() && mesh.size() % 6 == 0, "creek surface consists of whole quads");
    for (std::size_t i = 0; i < mesh.size(); i += 6) {
        for (std::size_t triangle = i; triangle < i + 6; triangle += 3) {
            std::array corners{point(mesh[triangle].position), point(mesh[triangle + 1].position),
                               point(mesh[triangle + 2].position)};
            std::sort(corners.begin(), corners.end());
            check(triangles.insert(corners).second, "duplicate transparent creek triangle");
        }
        const auto &normal = mesh[i].normal;
        if (normal.y == 1.F) {
            const std::array corners{point(mesh[i].position), point(mesh[i + 1].position),
                                     point(mesh[i + 2].position), point(mesh[i + 5].position)};
            for (std::size_t edge = 0; edge < corners.size(); ++edge) {
                std::array endpoints{corners[edge], corners[(edge + 1) % corners.size()]};
                std::sort(endpoints.begin(), endpoints.end());
                check(++topEdges[endpoints] <= 2, "more than two faces meet at a creek edge");
            }
            continue;
        }
        auto outside = (mesh[i + 1].position + mesh[i + 2].position) * .5F + normal * .025F;
        outside.y -= .035F;
        const auto cell = water_cell(outside);
        const auto authored = definition.material(cell);
        check(!definition.materials()[authored].visible, "creek wall overlaps a bank or still water");
        exposedAir |= definition.liquid_space(cell) == LiquidSpace::blocked;
        const auto foot = mesh[i].position.y / kWorldVoxelSize;
        if (std::abs(foot - std::floor(foot) - .65F) < .001F) {
            outside.y = mesh[i].position.y - .04F;
            const auto lowerDepth = runtime.liquid_depth(outside);
            if (std::abs(lowerDepth - .04F) >= .002F)
                std::cerr << "cascade foot at " << outside.x << ',' << outside.y << ',' << outside.z
                          << ": lower depth " << lowerDepth << ", foot in cells " << foot << '\n';
            check(std::abs(lowerDepth - .04F) < .002F, "cascade foot misses the lower water surface");
            matchedDrop = true;
        }
    }
    check(std::any_of(topEdges.begin(), topEdges.end(), [&](const auto &edge) {
              return edge.second == 2 && edge.first[0][2] == seamZ && edge.first[1][2] == seamZ;
          }),
          "shared top vertices did not join across the streamed seam");
    check(exposedAir && matchedDrop, "fixture needs an exposed air boundary and a joined cascade");

    std::vector<DrawVertex> now, later;
    const auto center = [](const auto &vertices, std::size_t i) {
        return (vertices[i].position + vertices[i + 2].position) * .5F;
    };
    bool followedHorizontal = false, acceleratedOnDrop = false, fadedAtOutlet = false;
    for (int frame = 0; frame < 160; ++frame) {
        now.clear();
        later.clear();
        const double time = frame * .11 + .03;
        runtime.append_liquid_flecks(now, time);
        runtime.append_liquid_flecks(later, time + .025);
        check(!now.empty() && now.size() <= 24 * 6 && now.size() % 6 == 0, "bounded creek flecks");
        check(length(now[2].position - now[0].position) >= .16F,
              "the current streak should read from standing height");
        for (const auto &vertex : now)
            check(runtime.liquid_depth(vertex.position) > 0.F, "creek fleck escaped onto dry land");
        if (now.size() != later.size())
            continue;
        for (std::size_t i = 0; i < now.size(); i += 6) {
            const auto at = center(now, i);
            const auto change = center(later, i) - at;
            const float horizontal = std::hypot(change.x, change.z);
            followedHorizontal |= horizontal > .017F && horizontal < .026F &&
                                  std::abs(change.y) < .001F;
            acceleratedOnDrop |= horizontal < .001F && change.y < -.040F && change.y > -.052F;
            const auto cell = water_cell(at);
            if (horizontal > .002F && horizontal < .006F && std::abs(change.y) < .001F &&
                definition.materials()[definition.material(cell)].liquid)
                fadedAtOutlet |= later[i].color.a < now[i].color.a && later[i].color.a < .35F;
        }
    }
    check(followedHorizontal && acceleratedOnDrop && fadedAtOutlet,
          "flecks must travel downstream, speed up on drops and slow and fade into the pond");

    const DemoWorldDefinition still(WorldMode::mini);
    ColumnRuntime stillRuntime(still, still.bounds(), physics, nullptr, test_config());
    now.clear();
    stillRuntime.append_liquid_flecks(now, 2.0);
    check(now.empty(), "a world with still water has no moving flecks");
}


class WaterFixture final : public WorldSceneProvider {
  public:
    explicit WaterFixture(bool motion = false, bool curtain = false, int width = 1)
        : motion_(motion), curtain_(curtain), width_(width) {
        rock_ = materials_.add({"fixture:rock", {.2F,.3F,.2F,1.F}, true, true, false, 0});
        water_ = materials_.add({"fixture:water", {.2F,.4F,.6F,.7F}, false, true, true, 0});
    }
    WorldBounds bounds() const noexcept override { return {{0,0,0},{width_ * kColumnWidth,64,64}}; }
    SceneBiome biome() const noexcept override { return {"water-fixture", "Water fixture"}; }
    const MaterialRegistry &materials() const noexcept override { return materials_; }
    Vec3 spawn() const noexcept override { return at({6,1,8}); }
    static Vec3 at(CellCoord p) {
        return Vec3{static_cast<float>(p.x) + .5F, static_cast<float>(p.y) + .10F,
                    static_cast<float>(p.z) + .5F} * kWorldVoxelSize;
    }
    std::optional<LiquidSource> liquid_source() const noexcept override {
        return LiquidSource{{8,42,8},water_,{.2F,.4F,.6F,.7F}};
    }
    bool water_motion() const noexcept override { return motion_; }
    Vec3 liquid_current(Vec3) const noexcept override { return {.5F,.2F,.3F}; }
    LiquidSpace liquid_space(CellCoord p) const noexcept override {
        if (p.z == 8 && ((p.x == 8 && p.y >= 7 && p.y <= 42) ||
                         (p.x >= 9 && p.x <= 10 && p.y == 7)))
            return LiquidSpace::flowable;
        if (p == CellCoord{11,7,8})
            return LiquidSpace::receivingWater;
        return LiquidSpace::blocked;
    }
    MaterialId material(CellCoord p) const override {
        if (!bounds().contains(p))
            return 0;
        if (p.y == 0 || (p.z == 8 && p.x >= 8 && p.x <= 10 && p.y == 6))
            return rock_;
        if (curtain_ && p.x == 15 && p.z == 8 && p.y <= 13)
            return water_;
        if (p.x >= 11 && p.x <= 17 && p.y <= 7 && p.z >= 6 && p.z <= 10)
            return water_;
        return 0;
    }
    SceneColumnSample sample_column(std::int64_t x, std::int64_t z,
                                    std::span<MaterialId> cells) const override {
        for (std::size_t y = 0; y < cells.size(); ++y)
            cells[y] = material({x,static_cast<std::int64_t>(y),z});
        return {curtain_ && x == 15 && z == 8 ? 14 : 8,{}};
    }
    DistantSurface navigation_surface(std::int64_t, std::int64_t) const override { return {1,{}}; }

  private:
    MaterialRegistry materials_;
    MaterialId rock_{}, water_{};
    bool motion_{}, curtain_{};
    int width_;
};

std::size_t dry_column_bytes(const WorldDefinition &definition) {
    std::size_t bytes = 0;
    for (const auto &section : build_column(definition, {1, 0}).sections)
        bytes += section.indices.size() * sizeof(DrawVertex);
    return bytes;
}

void adaptive_terrain_budget() {
    constexpr std::size_t MiB = 1024U * 1024U;
    auto config = test_config();
    config.column_bytes = 48 * MiB;
    config.gpu_bytes = 512 * MiB;
    config.radii = {1, 4, 6};
    check(app::terrain_gpu_budget(config, std::nullopt, 20) == config.gpu_bytes,
          "unknown adapter did not use the preset");
    check(app::terrain_gpu_budget(config, LocalVideoMemory{7168 * MiB, 1024 * MiB}, 20) == 2048 * MiB,
          "terrain budget failed to use available local memory");
    check(app::terrain_gpu_budget(config, LocalVideoMemory{128 * MiB, 256 * MiB}, 20) ==
              9 * (config.column_bytes / sizeof(DrawVertex)) * 20,
          "over-budget adapter underflowed or surrendered primary collision");
}

void rejected_buffer_reclaims_detail() {
    // Simulate GPU headroom shrinking independently of the configured limit.
    struct TightDevice : FakeVisuals {
        std::size_t limit = 3, rejections{};
        std::size_t terrain_allocation_bytes(std::size_t count) const noexcept override {
            return count * 20;
        }
        void begin_terrain_column(ColumnCoord key, std::size_t count) override {
            if (columns.size() >= limit) {
                ++rejections;
                throw TerrainCapacityError("test buffer refused");
            }
            FakeVisuals::begin_terrain_column(key, count);
        }
    } device;
    const WorldDefinition definition{std::make_shared<const WaterFixture>(false, false, 9)};
    auto config = test_config();
    config.radii = {1, 2, 4};
    config.spawn_visual_radius = 2;
    config.worker_delay = {};
    PhysicsWorld physics;
    ColumnRuntime runtime(definition, definition.bounds(), physics, &device, config);
    for (int x : {3, 4, 3}) {
        const CellCoord feet{x * kColumnWidth + 8, 1, 8};
        runtime.update_observer(feet);
        runtime.pump();
        pump_until(runtime, [&] { return runtime.ready_around(feet) && !runtime.stats().pending_jobs; });
        std::size_t total = 0;
        for (const auto &[key, column] : device.columns) {
            check(column.published && runtime.collision_ready(key), "missing mandatory column after rejection");
            total += device.terrain_allocation_bytes(column.expected);
        }
        check(device.columns.size() == 3 && runtime.stats().gpu_bytes == total,
              "device rejection leaked or double-charged a terrain buffer");
    }
    check(device.rejections && runtime.stats().pressure_deferrals && runtime.stats().pressure_evictions,
          "driver refusal did not trigger bounded reclamation");
    device.limit = 0;
    runtime.update_observer({6 * kColumnWidth + 8, 1, 8});
    bool failed = false;
    try {
        pump_until(runtime, [&] { return runtime.collision_ready({6, 0}); });
    } catch (const TerrainCapacityError &) {
        failed = true;
    }
    check(failed && !runtime.collision_ready({6, 0}), "impossible minimum was silently accepted");
}

void partial_upload_yields_to_nearby_collision() {
    const WorldDefinition definition{std::make_shared<const WaterFixture>(false, false, 9)};
    const auto columnBytes = dry_column_bytes(definition);
    auto config = test_config();
    config.radii = {1, 2, 3};
    config.spawn_visual_radius = config.radii.prefetch;
    config.gpu_bytes = 4 * columnBytes;
    config.column_bytes = config.gpu_bytes;
    config.upload_bytes = columnBytes / 16;
    config.pending_columns = 5;
    config.worker_delay = {};
    // Let all five products finish first. On movement, column 6 must be
    // available to preempt the upload of 2 regardless of worker scheduling.
    bool admit = false;
    config.admit_worker_result = [&](ChunkRequest, const BuiltColumn &) { return admit; };
    PhysicsWorld physics;
    FakeVisuals visuals;
    ColumnRuntime runtime(definition, definition.bounds(), physics, &visuals, config);
    runtime.update_observer({4 * kColumnWidth + 8, 1, 8});
    pump_until(runtime, [&] { return runtime.queue_snapshot().done == config.pending_columns; });
    admit = true;
    constexpr ColumnCoord partial{2, 0};
    pump_until(runtime, [&] {
        const auto it = visuals.columns.find(partial);
        return it != visuals.columns.end() && it->second.uploaded > 0;
    });
    const auto buffer = visuals.columns.at(partial);
    check(buffer.uploaded < buffer.expected && !buffer.published &&
              runtime.stats().gpu_bytes == config.gpu_bytes && runtime.stats().loaded_columns == 3,
          "fixture did not interrupt an optional upload at capacity");

    // Column 2 is still inside retention. Its allocation must yield to 6
    // before any of the three closer published columns is removed.
    constexpr CellCoord next{5 * kColumnWidth + 8, 1, 8};
    runtime.update_observer(next);
    pump_until(runtime, [&] {
        check(runtime.stats().gpu_bytes == visuals.columns.size() * columnBytes &&
                  runtime.stats().peak_gpu_bytes <= config.gpu_bytes,
              "interrupted upload leaked GPU budget");
        check(!runtime.resident(partial) && runtime.resident({3, 0}) &&
                  runtime.resident({4, 0}) && runtime.resident({5, 0}),
              "interrupted upload displaced closer published terrain");
        return runtime.ready_around(next) && !runtime.stats().pending_jobs;
    });
    check(visuals.removals == 1 && !visuals.columns.contains(partial) &&
              runtime.stats().pressure_evictions == 1 && runtime.stats().loaded_columns == 4 &&
              runtime.collision_ready({6, 0}) && visuals.columns.at({6, 0}).published,
          "mandatory terrain did not reclaim the partial buffer exactly once");
}

void full_visual_warmup_under_gpu_pressure() {
    // Clip the fixture to nine identical, dry interior columns. Five fit on the
    // GPU. The requested visual ring needs four at an edge and seven at center.
    const WorldDefinition definition{std::make_shared<const WaterFixture>(false, false, 11)};
    auto bounds = definition.bounds();
    bounds.min.x += kColumnWidth;
    bounds.max.x -= kColumnWidth;
    const auto columnBytes = dry_column_bytes(definition);
    auto config = test_config();
    config.radii = {1, 3, 5};
    config.spawn_visual_radius = config.radii.prefetch;
    config.gpu_bytes = 5 * columnBytes;
    config.column_bytes = config.gpu_bytes;
    config.upload_bytes = columnBytes / 4;
    config.pending_columns = 3;
    config.worker_delay = {};
    PhysicsWorld physics;
    FakeVisuals visuals;
    ColumnRuntime runtime(definition, bounds, physics, &visuals, config);
    bool partial = false;
    const auto audit = [&] {
        std::size_t reserved = 0;
        for (const auto &[key, buffer] : visuals.columns) {
            reserved += buffer.expected * sizeof(DrawVertex);
            partial |= buffer.uploaded > 0 && buffer.uploaded < buffer.expected;
            check(buffer.published || !runtime.resident(key), "partial column became resident");
        }
        const auto &stats = runtime.stats();
        check(stats.gpu_bytes == reserved && reserved <= config.gpu_bytes &&
                  stats.peak_gpu_bytes <= config.gpu_bytes && stats.collider_bytes == physics.section_bytes(),
              "GPU pressure lost a staged allocation or corrupted collider accounting");
    };
    const auto visit = [&](int x, bool second = false) {
        const CellCoord point{x * kColumnWidth + 8, 1, 8};
        runtime.update_observer(point);
        runtime.pump();
        pump_until(runtime, [&] {
            audit();
            if (!runtime.ready_around(point))
                return false;
            for (int i = std::max(1, x - 1); i <= std::min(9, x + 1); ++i)
                check(runtime.collision_ready({i, 0}), "visual pressure released nearby collision");
            if (x == 1 || x == 9)
                check(runtime.resident({x == 1 ? 4 : 6, 0}), "clipped visual warmup did not recover");
            if (second && (!runtime.collision_ready({8, 0}) || !runtime.collision_ready({9, 0})))
                return false;
            return runtime.stats().pending_jobs == 0;
        });
        if (!second && x == 5)
            for (int i = 3; i <= 7; ++i)
                check(runtime.resident({i, 0}), "distant detail displaced closer terrain");
        const auto builds = runtime.stats().accepted_results;
        for (int i = 0; i < 10; ++i) {
            runtime.pump();
            audit();
            check(!second || (runtime.collision_ready({8, 0}) && runtime.collision_ready({9, 0})),
                  "visual warmup displaced the second observer's collision");
            check(runtime.stats().pending_jobs == 0 && runtime.stats().accepted_results == builds,
                  "deferred visual ring rebuilt while stationary");
        }
    };
    visit(1);
    visit(5);
    runtime.set_additional_observers(std::array{ColumnCoord{9, 0}});
    visit(5, true);
    runtime.set_additional_observers({});
    visit(9);
    visit(5);
    visit(1);
    check(partial && runtime.stats().peak_gpu_bytes == config.gpu_bytes && visuals.removals > 0,
          "fixture did not exercise partial uploads at the hard GPU limit");
}

void liquid_rendering_follows_contact() {
    const auto contacts = [](bool motion, bool curtain) {
        const WorldDefinition fixture{std::make_shared<const WaterFixture>(motion, curtain)};
        return build_column(fixture, {0,0}).liquidContactCount;
    };
    check(contacts(true, true) > 0 && contacts(true, false) == 0 && contacts(false, true) == 0,
          "only an animated static waterfall touching an open pool emits splash rings");
    const auto scene = std::make_shared<const WaterFixture>(true);
    auto config = test_config();
    config.worker_delay = {};
    WorldPlay play{WorldDefinition{scene}, nullptr, config, {}, scene->bounds()};
    const auto deadline = std::chrono::steady_clock::now() + 10s;
    while (!play.ready()) {
        check(std::chrono::steady_clock::now() < deadline, "animated waterfall failed to stream");
        play.pump();
        std::this_thread::sleep_for(1ms);
    }
    const auto settle = [&] {
        for (int i = 0; i < 1800 && play.terrain().stats().liquid_frontier; ++i)
            play.tick({});
        check(!play.terrain().stats().liquid_frontier, "animated fixture exhausted its budget");
    };
    settle();
    std::vector<DrawVertex> wet, dry;
    play.terrain().append_liquid_vertices(wet, 1.2);
    check(std::ranges::any_of(wet, [](const DrawVertex &v) { return v.normal.y == -.75F; }),
          "live falling sides carry a vertical current tag");
    check(std::ranges::any_of(wet, [](const DrawVertex &v) {
              return v.normal.y > .9F && v.normal.y < 1.F && v.normal.x > .5F;
          }), "live supported flow carries downstream direction and turbulence");
    const auto spray = [](const DrawVertex &v) {
        return v.normal == kEmissiveWorldNormal && v.position.y < 3.5F;
    };
    check(std::ranges::count_if(wet, spray) >= 8 * 6 + 4 * 36, "rings and spray at the wet landing");
    constexpr std::array gate{CellCoord{8,20,8}};
    check(play.set_liquid_gates(gate), "close gate above the impact point");
    settle();
    play.terrain().append_liquid_vertices(dry, 1.2);
    check(std::ranges::none_of(dry, spray), "impact foam disappears when the lower shaft dries");
}

void falling_contact_gate_and_pool_are_distinct() {
    const auto scene = std::make_shared<const WaterFixture>();
    auto config = test_config();
    config.worker_delay = {};
    WorldPlay play{WorldDefinition{scene},nullptr,config,{},scene->bounds()};
    const auto deadline = std::chrono::steady_clock::now() + 10s;
    while (!play.ready()) {
        check(std::chrono::steady_clock::now() < deadline, "water fixture failed to stream");
        play.pump();
        std::this_thread::sleep_for(1ms);
    }
    const auto settle = [&] {
        for (int i = 0; i < 1800 && play.terrain().stats().liquid_frontier; ++i)
            play.tick({});
        check(play.terrain().stats().liquid_frontier == 0, "bounded water fixture did not settle");
    };

    const auto shaft = WaterFixture::at({8,20,8});
    const auto landing = WaterFixture::at({9,7,8});
    const auto tail = WaterFixture::at({10,7,8});
    const auto pool = WaterFixture::at({12,1,8});
    constexpr CellCoord gate{9,7,8};
    settle();
    const auto before = play.terrain().stats();
    const auto fall = play.terrain().liquid_sample(shaft);
    const auto bath = play.terrain().liquid_sample(pool);
    const auto surface = play.terrain().liquid_surface(pool);
    check(surface.supported() && surface.current.y == 0.F &&
          std::abs(surface.height - pool.y - bath.pooled_depth) < .0001F &&
          !play.terrain().liquid_surface(shaft).supported() &&
          play.terrain().liquid_surface(landing).supported() &&
          !play.terrain().liquid_surface({-1.e8F,0,0}).available, "resident surface queries");
    check(fall.kind == LiquidKind::falling && fall.wet() && fall.pooled_depth == 0 &&
              fall.direction.y == -1.F && play.terrain().liquid_depth(shaft) > 3.F,
          "tall falling curtain must be wet without becoming pooled water");
    check(bath.kind == LiquidKind::still && bath.pooled_depth > .92F &&
              play.terrain().liquid_sample(landing).kind == LiquidKind::supportedFlow,
          "nearby real pond and shallow supported flow must retain depth");
    check(before.liquid_reached_receiver && play.terrain().liquid_sample(tail).wet(),
          "open flow must reach the receiving pool");

    std::vector<DrawVertex> base, moving, later;
    play.terrain().append_liquid_vertices(base);
    play.terrain().append_liquid_vertices(moving, 2.);
    play.terrain().append_liquid_vertices(later, 2.06);
    check(moving.size() > base.size() && moving.size() == later.size() &&
              moving.size() - base.size() <= 96 * 6 &&
              std::abs(moving.back().position.y - later.back().position.y) > .001F,
          "waterfall current must move on wet faces with bounded additions");

    play.teleport(shaft);
    play.pump();
    check(play.ready(), "water fixture teleport did not commit");
    play.tick({});
    check(play.water_movement() != WaterMovement::swimming && !play.camera_underwater() &&
              !play.breath_submerged(),
          "the player cannot swim or drown while crossing a falling sheet");
    play.teleport(pool);
    play.pump();
    check(play.ready(), "water fixture teleport did not commit");
    play.tick({});
    check(play.water_movement() == WaterMovement::swimming && play.camera_underwater() &&
              play.breath_submerged(),
          "the same player still swims and holds breath in the actual pool");

    constexpr std::array invalid{gate, CellCoord{31,31,31}};
    check(!play.set_liquid_gates(invalid) && play.terrain().liquid_sample(tail).wet(),
          "an invalid gate batch cannot mutate committed water");
    check(play.set_liquid_gates(std::span{&gate,1}) &&
              !play.terrain().liquid_sample(tail).wet() &&
              !play.terrain().stats().liquid_reached_receiver,
          "closing a gate atomically withdraws the stale downstream path");
    settle();
    check(!play.terrain().liquid_sample(landing).wet() &&
              play.terrain().liquid_sample(pool).pooled_depth == bath.pooled_depth &&
              !play.set_liquid_gates(std::span{&gate,1}),
          "closed gate remains dry, an idempotent update does no work, and the fixed pool is unchanged");
    check(play.set_liquid_gates({}), "opening must restart source-fed propagation");
    settle();
    check(play.terrain().liquid_sample(tail).wet() &&
              play.terrain().stats().liquid_reached_receiver &&
              play.terrain().stats().liquid_cells == before.liquid_cells,
          "reopening must reconnect the same wet path deterministically");
    check(play.set_liquid_gates(std::span{&gate,1}), "second close must commit");
    settle();
    check(!play.terrain().liquid_sample(tail).wet() &&
              !play.terrain().stats().liquid_reached_receiver,
          "close, open, close must never retain ghost flow");
}

void guard_preserves_vertical_motion() {
    World world;
    std::vector<VoxelEdit> floor;
    for (std::int64_t z = 0; z < 6; ++z)
        for (std::int64_t x = 0; x < 6; ++x)
            floor.push_back({{x, 0, z}, MaterialId{1}, std::nullopt});
    check(world.edit(floor).ok, "build guarded motor floor");
    PhysicsWorld physics;
    for (const auto &[section, mesh] : world.meshes())
        check(physics.set_section_mesh(section, mesh), "adopt guarded motor floor");
    CharacterMotor motor(physics, MotorConfig{}, {2, 1, 2});
    for (int tick = 0; tick < 12; ++tick)
        motor.fixed_step({});
    check(motor.grounded(), "motor fixture has no floor");

    const MotorMovementGuard guard{
        nullptr, [](void *, Vec3, Vec3 end, float radius) { return end.x + radius <= 2.5F; }};
    motor.add_impulse({20, 0, 0});
    for (int tick = 0; tick < 12; ++tick)
        motor.fixed_step({{1, 0, 0}, tick == 0}, 1.0F / 120.0F, guard);
    check(motor.position().x < 2.15F && motor.position().y > 1.2F,
          "streaming boundary blocked a jump or allowed prior momentum through");
    // Air steering first has to reverse the velocity accumulated on the
    // safe side. Leave enough ticks for that reversal and a clear retreat.
    for (int tick = 0; tick < 48; ++tick)
        motor.fixed_step({{-1, 0, 0}, false}, 1.0F / 120.0F, guard);
    check(motor.position().x < 1.9F, "guard trapped player against the boundary");
}
} // namespace

int main() {
    try {
        stale_and_retry();
        laboratory_packs_all_visual_columns();
        spawn_waits_for_visual_ring();
        optional_detail_yields_to_movement();
        adaptive_terrain_budget();
        rejected_buffer_reclaims_detail();
        partial_upload_yields_to_nearby_collision();
        full_visual_warmup_under_gpu_pressure();
        inlet_survives_streaming_and_replays();
        creek_mesh_and_flecks_follow_wet_terrain();
        falling_contact_gate_and_pool_are_distinct();
        liquid_rendering_follows_contact();
        guard_preserves_vertical_motion();
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
