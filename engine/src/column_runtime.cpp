#include "birch/column_runtime.hpp"
#include "voxel_ray.hpp"

#include <condition_variable>
#include <exception>
#include <limits>
#include <map>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <tuple>
#include <utility>
#include <vector>

namespace birch {
namespace {

using Clock = std::chrono::steady_clock;
using Milliseconds = std::chrono::duration<double, std::milli>;

// Retained voxel and collision input remain useful after the temporary vertex
// stream has been transferred to SDL. Keep those payloads in separate buffers.
struct ColumnResult {
    ChunkRequest request;
    BuiltColumn column;
    std::vector<DrawVertex> vertices;
    std::vector<std::size_t> section_offsets;
    std::exception_ptr error;
    double packing_ms{};
};

ColumnResult build(const WorldDefinition &definition, ChunkRequest request, std::size_t byte_limit,
                   bool render) {
    ColumnResult result{};
    result.request = request;
    try {
        result.column = build_column(definition, request.column, byte_limit);
        const auto start = Clock::now();
        if (render) {
            const auto used = result.column.storage_bytes();
            std::size_t count = 0;
            for (const auto &section : result.column.sections)
                count += section.indices.size();
            const auto offsetBytes = (result.column.sections.size() + 1) * sizeof(std::size_t);
            if (used > byte_limit || offsetBytes > byte_limit - used ||
                count > (byte_limit - used - offsetBytes) / sizeof(DrawVertex))
                throw std::length_error("World column exceeds packed worker byte budget");
            result.vertices.reserve(count);
            result.section_offsets.reserve(result.column.sections.size() + 1);
            for (const auto &section : result.column.sections) {
                result.section_offsets.push_back(result.vertices.size());
                for (const auto index : section.indices) {
                    const auto &v = section.vertices.at(index);
                    result.vertices.push_back({v.position + section.origin, v.normal, v.color});
                }
            }
            result.section_offsets.push_back(result.vertices.size());
        }
        for (auto &section : result.column.sections) {
            std::vector<Vertex>().swap(section.vertices);
            std::vector<std::uint32_t>().swap(section.indices);
            section.revision = request.ticket;
        }
        result.packing_ms = Milliseconds(Clock::now() - start).count();
    } catch (...) {
        result.error = std::current_exception();
    }
    return result;
}

// A slot owns a request until its result is consumed. Workers do not acquire
// residency policy, SDL or Jolt locks, and shutdown joins before any input dies.
class ColumnWorkers {
  public:
    ColumnWorkers(const WorldDefinition &definition, const ColumnRuntimeConfig &config, bool render)
        : definition_(definition), config_(config), render_(render),
          slots_(config.pending_columns) {
        threads_.reserve(config_.workers);
        try {
            for (std::size_t i = 0; i < config_.workers; ++i)
                threads_.emplace_back(&ColumnWorkers::work, this);
        } catch (...) {
            // If thread creation fails, already-started workers still reference this pool.
            stop();
            throw;
        }
    }

    ~ColumnWorkers() {
        stop();
    }

    void stop() noexcept {
        {
            std::lock_guard lock(mutex_);
            stopping_ = true;
        }
        signal_.notify_all();
        for (auto &thread : threads_)
            thread.join();
        threads_.clear();
    }

    void submit(ChunkRequest request) {
        std::lock_guard lock(mutex_);
        for (auto &slot : slots_)
            if (slot.state == State::free) {
                slot.request = request;
                slot.state = State::queued;
                signal_.notify_one();
                return;
            }
        throw std::logic_error("World worker slots exhausted");
    }

    void drop_stale_queue(const ChunkStreamer &policy) {
        std::lock_guard lock(mutex_);
        for (auto &slot : slots_)
            if (slot.state == State::queued && !policy.accepts(slot.request))
                slot.state = State::free;
    }

    std::optional<ColumnResult> take_result() {
        std::lock_guard lock(mutex_);
        for (auto &slot : slots_)
            if (slot.state == State::done) {
                auto result = std::move(slot.result);
                slot.result.reset();
                slot.state = State::free;
                return result;
            }
        return std::nullopt;
    }

    std::size_t count() const {
        std::lock_guard lock(mutex_);
        return static_cast<std::size_t>(
            std::count_if(slots_.begin(), slots_.end(),
                          [](const auto &slot) { return slot.state != State::free; }));
    }

  private:
    enum class State { free, queued, working, done };
    struct Slot {
        ChunkRequest request{};
        std::optional<ColumnResult> result;
        State state{};
    };

    Slot *oldest_job() {
        Slot *next = nullptr;
        for (auto &slot : slots_)
            if (slot.state == State::queued &&
                (!next || slot.request.ticket < next->request.ticket))
                next = &slot;
        return next;
    }

    void work() {
        for (;;) {
            std::unique_lock lock(mutex_);
            signal_.wait(lock, [this] { return stopping_ || oldest_job() != nullptr; });
            if (stopping_)
                return;
            auto &slot = *oldest_job();
            const auto request = slot.request;
            slot.state = State::working;
            if (config_.worker_delay.count() > 0 &&
                signal_.wait_for(lock, config_.worker_delay, [this] { return stopping_; }))
                return;
            lock.unlock();
            auto result = build(definition_, request, config_.column_bytes, render_);
            lock.lock();
            slot.result.emplace(std::move(result));
            slot.state = State::done;
        }
    }

    const WorldDefinition &definition_;
    const ColumnRuntimeConfig &config_;
    bool render_;
    mutable std::mutex mutex_;
    std::condition_variable signal_;
    bool stopping_{}; // Guarded by mutex_ along with the slot states.
    std::vector<Slot> slots_;
    std::vector<std::thread> threads_;
};

ColumnRuntimeConfig checked_config(ColumnRuntimeConfig config) {
    if (config.workers == 0 || config.workers > 16 || config.pending_columns < config.workers ||
        config.pending_columns > 32 || config.column_bytes == 0 ||
        config.column_bytes > 64U * 1024U * 1024U || config.resident_bytes < config.column_bytes ||
        config.gpu_bytes < config.column_bytes || config.upload_bytes < 3 * sizeof(DrawVertex) ||
        config.collider_changes == 0 || config.commit_budget.count() <= 0 ||
        config.worker_delay.count() < 0)
        throw std::invalid_argument("invalid World streaming budgets");
    return config;
}

WorldBounds checked_bounds(WorldBounds bounds, WorldBounds extent) {
    if (bounds.min.y != extent.min.y || bounds.max.y != extent.max.y ||
        bounds.min.x < extent.min.x || bounds.min.z < extent.min.z || bounds.max.x > extent.max.x ||
        bounds.max.z > extent.max.z || bounds.min.x % kColumnWidth || bounds.min.z % kColumnWidth ||
        bounds.max.x % kColumnWidth || bounds.max.z % kColumnWidth)
        throw std::invalid_argument("World play bounds must select whole authored columns");
    return bounds;
}

struct ResidentColumn {
    BuiltColumn data;
    std::size_t bytes{}, gpu_bytes{}, next_collider{};
    bool collision_ready{};
    bool retiring{};
    bool has_visual{};
};

struct StagedColumn {
    ColumnResult result;
    std::size_t section{}, offset{};
    bool has_visual{};
};

struct CommitBudget {
    Clock::time_point deadline;
    std::size_t upload_bytes, collider_changes;
    bool did_work{};

    bool has_time() const {
        return !did_work || Clock::now() < deadline;
    }
};

} // namespace

struct ColumnRuntime::Impl {
    const WorldDefinition &definition;
    WorldBounds bounds;
    PhysicsWorld &physics;
    ColumnVisuals *visuals;
    ColumnRuntimeConfig config;
    ChunkStreamer policy;
    ColumnWorkers workers;
    std::optional<ColumnCoord> observer;
    std::map<ColumnCoord, ResidentColumn> columns;
    std::vector<StagedColumn> staging;
    ColumnRuntimeStats stats;

    Impl(const WorldDefinition &def, WorldBounds range, PhysicsWorld &physical,
         ColumnVisuals *adapter, ColumnRuntimeConfig tuning)
        : definition(def), bounds(checked_bounds(range, def.bounds())), physics(physical),
          visuals(adapter), config(checked_config(tuning)), policy(bounds, config.radii),
          workers(definition, config, visuals != nullptr) {
        staging.reserve(config.pending_columns);
        update_collider_bytes();
        if (stats.resident_bytes > config.resident_bytes)
            throw std::invalid_argument("initial World physics exceeds resident byte budget");
    }

    ~Impl() {
        workers.stop();
        for (const auto &stage : staging)
            if (stage.has_visual)
                visuals->remove_terrain_column(stage.result.request.column);
        for (auto &[key, col] : columns) {
            if (col.has_visual)
                visuals->remove_terrain_column(key);
            for (std::size_t i = 0; i < col.next_collider; ++i)
                if (!col.data.sections[i].collisionIndices.empty())
                    physics.remove_section(col.data.sections[i].section);
        }
    }

    bool valid(ColumnCoord column) const {
        const auto min = columnOf(bounds.min);
        const auto max = columnOf({bounds.max.x - 1, 0, bounds.max.z - 1});
        return column.x >= min.x && column.x <= max.x && column.z >= min.z && column.z <= max.z;
    }

    bool near(ColumnCoord column) const {
        return std::max(std::abs(column.x - observer->x), std::abs(column.z - observer->z)) <=
               config.radii.ready;
    }

    auto priority(ColumnCoord column) const {
        const auto dx = column.x - observer->x, dz = column.z - observer->z;
        return std::tuple{!near(column), dx * dx + dz * dz, column};
    }

    bool has_retirement_pending() const {
        return std::any_of(columns.begin(), columns.end(),
                           [](const auto &entry) { return entry.second.retiring; }) ||
               std::any_of(staging.begin(), staging.end(), [&](const auto &stage) {
                   return !policy.accepts(stage.result.request);
               });
    }

    void update_collider_bytes() {
        stats.resident_bytes -= stats.collider_bytes;
        stats.collider_bytes = physics.section_bytes();
        stats.resident_bytes += stats.collider_bytes;
    }

    void update_observer(CellCoord cell) {
        if (!bounds.contains(cell))
            throw std::out_of_range("World observer is outside active bounds");
        const auto next = columnOf(cell);
        if (observer == next)
            return;
        for (const auto key : policy.moveObserver(cell)) {
            auto &column = columns.at(key);
            column.retiring = true;
            --stats.resident_columns;
            ++stats.retired_columns;
        }
        observer = next;
        workers.drop_stale_queue(policy);
    }

    void retire(CommitBudget &budget) {
        for (auto it = columns.begin(); it != columns.end() && budget.has_time();) {
            auto &[key, col] = *it;
            if (!col.retiring) {
                ++it;
                continue;
            }
            if (col.has_visual) {
                visuals->remove_terrain_column(key);
                stats.gpu_bytes -= col.gpu_bytes;
                col.has_visual = false;
                budget.did_work = true;
            }
            while (col.next_collider && budget.collider_changes && budget.has_time()) {
                const auto &mesh = col.data.sections[--col.next_collider];
                if (mesh.collisionIndices.empty())
                    continue;
                physics.remove_section(mesh.section);
                update_collider_bytes();
                --budget.collider_changes;
                budget.did_work = true;
            }
            if (col.next_collider == 0) {
                stats.resident_bytes -= col.bytes;
                it = columns.erase(it);
            } else {
                ++it;
            }
        }
    }

    void promote_collision(CommitBudget &budget) {
        while (budget.collider_changes && budget.has_time()) {
            auto next = columns.end();
            for (auto it = columns.begin(); it != columns.end(); ++it)
                if (!it->second.collision_ready && !it->second.retiring && near(it->first) &&
                    (next == columns.end() || priority(it->first) < priority(next->first)))
                    next = it;
            if (next == columns.end())
                return;
            auto &col = next->second;
            while (col.next_collider < col.data.sections.size() && budget.collider_changes &&
                   budget.has_time()) {
                const auto &mesh = col.data.sections[col.next_collider];
                if (!mesh.collisionIndices.empty()) {
                    try {
                        if (!physics.set_section_mesh(mesh,
                                                      config.resident_bytes - stats.resident_bytes))
                            throw std::logic_error(
                                "World collider did not accept current revision");
                    } catch (const std::length_error &) {
                        if (has_retirement_pending())
                            return;
                        throw;
                    }
                    update_collider_bytes();
                    --budget.collider_changes;
                    budget.did_work = true;
                }
                ++col.next_collider;
            }
            col.collision_ready = col.next_collider == col.data.sections.size();
        }
    }

    void collect() {
        while (auto ready = workers.take_result()) {
            if (!policy.accepts(ready->request)) {
                ++stats.stale_results;
                continue;
            }
            if (ready->error)
                std::rethrow_exception(ready->error);
            stats.sample_ms += ready->column.sample_ms;
            stats.mesh_ms += ready->column.mesh_ms;
            stats.packing_ms += ready->packing_ms;
            stats.build_ms = stats.sample_ms + stats.mesh_ms + stats.packing_ms;
            staging.push_back({std::move(*ready)});
        }
    }

    void discard_stale_stages(CommitBudget &budget) {
        for (auto it = staging.begin(); it != staging.end() && budget.has_time();) {
            if (policy.accepts(it->result.request)) {
                ++it;
                continue;
            }
            if (it->has_visual) {
                visuals->remove_terrain_column(it->result.request.column);
                stats.gpu_bytes -= it->result.vertices.size() * sizeof(DrawVertex);
            }
            ++stats.stale_results;
            it = staging.erase(it);
            budget.did_work = true;
        }
    }

    bool upload(StagedColumn &stage, CommitBudget &budget) {
        if (!visuals)
            return true;
        const auto key = stage.result.request.column;
        if (!stage.has_visual) {
            const auto bytes = stage.result.vertices.size() * sizeof(DrawVertex);
            if (bytes > config.gpu_bytes - stats.gpu_bytes) {
                if (!has_retirement_pending())
                    throw std::length_error("World exceeds resident GPU byte budget");
                return false;
            }
            visuals->begin_terrain_column(key, stage.result.vertices.size());
            stage.has_visual = true;
            stats.gpu_bytes += bytes;
            budget.did_work = true;
        }
        const auto &sections = stage.result.column.sections;
        const auto &offsets = stage.result.section_offsets;
        constexpr auto half = kSectionSize * kWorldVoxelSize / 2;
        while (stage.section < sections.size()) {
            const auto first = offsets[stage.section] + stage.offset;
            const auto end = offsets[stage.section + 1];
            if (first == end) {
                ++stage.section;
                stage.offset = 0;
                continue;
            }
            const auto triangles = budget.upload_bytes / (3 * sizeof(DrawVertex));
            if (!triangles || !budget.has_time())
                return false;
            const auto count = std::min(end - first, triangles * 3);
            const auto vertices = std::span{stage.result.vertices}.subspan(first, count);
            const auto center = sections[stage.section].origin + Vec3{half, half, half};
            visuals->upload_terrain_section(key, vertices, center, half);
            budget.upload_bytes -= count * sizeof(DrawVertex);
            stage.offset += count;
            budget.did_work = true;
        }
        return true;
    }

    void publish(CommitBudget &budget) {
        while (budget.has_time() && !staging.empty()) {
            auto next = staging.end();
            for (auto it = staging.begin(); it != staging.end(); ++it) {
                const auto key = it->result.request.column;
                if (policy.accepts(it->result.request) && !columns.contains(key) &&
                    (next == staging.end() ||
                     priority(key) < priority(next->result.request.column)))
                    next = it;
            }
            if (next == staging.end())
                return;
            const auto request = next->result.request;
            const auto bytes = next->result.column.storage_bytes();
            if (bytes > config.resident_bytes - stats.resident_bytes) {
                if (!has_retirement_pending())
                    throw std::length_error("World exceeds resident CPU byte budget");
                return;
            }
            if (!upload(*next, budget) || !budget.has_time())
                return;

            // No simulation step or draw interleaves this commit. A staged GPU
            // buffer has one owner until its fully uploaded column goes live.
            auto &column = columns.try_emplace(request.column).first->second;
            if (visuals)
                visuals->publish_terrain_column(request.column);
            column.bytes = bytes;
            column.gpu_bytes = next->result.vertices.size() * sizeof(DrawVertex);
            column.has_visual = next->has_visual;
            column.data = std::move(next->result.column);
            if (!policy.markResident(request))
                throw std::logic_error("World column ticket changed during main-thread commit");
            staging.erase(next);
            stats.resident_bytes += bytes;
            ++stats.resident_columns;
            ++stats.loaded_columns;
            budget.did_work = true;
        }
    }

    void dispatch() {
        auto count = workers.count() + staging.size();
        while (count < config.pending_columns) {
            const auto next = policy.takeRequest();
            if (!next)
                break;
            workers.submit(*next);
            ++count;
        }
        stats.pending_jobs = count;
        stats.pending_bytes = count * config.column_bytes;
        stats.peak_pending_jobs = std::max(stats.peak_pending_jobs, count);
        stats.peak_pending_bytes = std::max(stats.peak_pending_bytes, stats.pending_bytes);
        stats.peak_resident_bytes = std::max(stats.peak_resident_bytes, stats.resident_bytes);
        stats.peak_gpu_bytes = std::max(stats.peak_gpu_bytes, stats.gpu_bytes);
    }
};

ColumnRuntime::ColumnRuntime(const WorldDefinition &definition, WorldBounds bounds,
                             PhysicsWorld &physics, ColumnVisuals *visuals,
                             ColumnRuntimeConfig config)
    : impl_(std::make_unique<Impl>(definition, bounds, physics, visuals, config)) {}
ColumnRuntime::~ColumnRuntime() = default;

void ColumnRuntime::update_observer(CellCoord cell) {
    impl_->update_observer(cell);
}

void ColumnRuntime::pump() {
    auto &p = *impl_;
    if (!p.observer)
        return;
    const auto start = Clock::now();
    CommitBudget budget{start + p.config.commit_budget, p.config.upload_bytes,
                        p.config.collider_changes};
    p.collect();
    p.discard_stale_stages(budget);
    p.retire(budget);
    p.promote_collision(budget);
    p.publish(budget);
    p.promote_collision(budget);
    p.stats.last_commit_ms = Milliseconds(Clock::now() - start).count();
    p.stats.max_commit_ms = std::max(p.stats.max_commit_ms, p.stats.last_commit_ms);
    p.dispatch();
}

bool ColumnRuntime::resident(ColumnCoord column) const {
    return impl_->policy.resident(column);
}

std::vector<ColumnCoord> ColumnRuntime::resident_columns() const {
    std::vector<ColumnCoord> result;
    result.reserve(impl_->stats.resident_columns);
    for (const auto &[key, column] : impl_->columns)
        if (!column.retiring)
            result.push_back(key);
    return result;
}

std::span<const ScenePlant> ColumnRuntime::column_plants(ColumnCoord column) const {
    const auto it = impl_->columns.find(column);
    if (it == impl_->columns.end() || it->second.retiring)
        return {};
    return it->second.data.plants;
}

bool ColumnRuntime::collision_ready(ColumnCoord column) const {
    const auto it = impl_->columns.find(column);
    return it != impl_->columns.end() && it->second.collision_ready && !it->second.retiring;
}

bool ColumnRuntime::ready_around(CellCoord cell) const {
    if (!impl_->bounds.contains(cell))
        return false;
    const auto at = columnOf(cell);
    const int radius = impl_->config.radii.ready;
    for (auto z = at.z - radius; z <= at.z + radius; ++z)
        for (auto x = at.x - radius; x <= at.x + radius; ++x)
            if (impl_->valid({x, z}) && !collision_ready({x, z}))
                return false;
    return true;
}

bool ColumnRuntime::allows_motion(Vec3 current, Vec3 destination, float capsule_radius) {
    // Check the entire swept footprint, including diagonals and existing
    // velocity. It is conservative at cell corners and independent of camera Y.
    if (!finite(current) || !finite(destination) || !std::isfinite(capsule_radius) ||
        capsule_radius <= 0.0F || capsule_radius > 2.0F)
        return false;
    const auto minX = (std::min(current.x, destination.x) - capsule_radius) / kWorldVoxelSize;
    const auto maxX = (std::max(current.x, destination.x) + capsule_radius) / kWorldVoxelSize;
    const auto minZ = (std::min(current.z, destination.z) - capsule_radius) / kWorldVoxelSize;
    const auto maxZ = (std::max(current.z, destination.z) + capsule_radius) / kWorldVoxelSize;
    const auto bounds = impl_->bounds;
    if (minX < static_cast<float>(bounds.min.x) || maxX >= static_cast<float>(bounds.max.x) ||
        minZ < static_cast<float>(bounds.min.z) || maxZ >= static_cast<float>(bounds.max.z))
        return false;

    const CellCoord lo{static_cast<std::int64_t>(std::floor(minX)), 0,
                       static_cast<std::int64_t>(std::floor(minZ))};
    const CellCoord hi{static_cast<std::int64_t>(std::floor(maxX)), 0,
                       static_cast<std::int64_t>(std::floor(maxZ))};
    const auto loCol = columnOf(lo), hiCol = columnOf(hi);
    for (auto z = loCol.z; z <= hiCol.z; ++z)
        for (auto x = loCol.x; x <= hiCol.x; ++x)
            if (!collision_ready({x, z})) {
                ++impl_->stats.collision_stalls;
                return false;
            }
    for (auto z = lo.z; z <= hi.z; ++z)
        for (auto x = lo.x; x <= hi.x; ++x)
            if (impl_->definition.pond_depth(x, z) > 0)
                return false;
    return true;
}

MotorMovementGuard ColumnRuntime::movement_guard() {
    return {this, [](void *context, Vec3 start, Vec3 end, float radius) {
                return static_cast<ColumnRuntime *>(context)->allows_motion(start, end, radius);
            }};
}

std::optional<MaterialId> ColumnRuntime::resident_material(CellCoord cell) const {
    if (!impl_->bounds.contains(cell))
        return std::nullopt;
    const auto found = impl_->columns.find(columnOf(cell));
    if (found == impl_->columns.end() || found->second.retiring)
        return std::nullopt;
    return found->second.data.material_at(cell);
}

RayQuery ColumnRuntime::visible_ray(Vec3 origin, Vec3 direction, float max_distance) const {
    if (!finite(origin) || !finite(direction) || !std::isfinite(max_distance) || max_distance < 0 ||
        max_distance > 32.0F || std::abs(origin.x) > 100000.F || std::abs(origin.y) > 4096.0F ||
        std::abs(origin.z) > 100000.F)
        return {QueryStatus::invalid, {}};
    const CellCoord initial{static_cast<std::int64_t>(std::floor(origin.x / kWorldVoxelSize)),
                            static_cast<std::int64_t>(std::floor(origin.y / kWorldVoxelSize)),
                            static_cast<std::int64_t>(std::floor(origin.z / kWorldVoxelSize))};
    return detail::ray_cells(
        origin, direction, max_distance, kWorldVoxelSize, initial,
        [this](CellCoord cell) {
            if (const auto material = resident_material(cell))
                return CellRead{CellStatus::resident, *material};
            return CellRead{CellStatus::unloaded, {}};
        },
        [this](MaterialId id) { return impl_->definition.materials()[id].visible; });
}

ColumnRuntimeStats ColumnRuntime::stats() const {
    return impl_->stats;
}

} // namespace birch
