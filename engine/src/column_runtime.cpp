#include "birch/column_runtime.hpp"
#include "birch/terrain_collision_stage.hpp"
#include "birch/terrain_capacity.hpp"
#include "birch/terrain_delta.hpp"
#include "birch/terrain_views.hpp"
#include "liquid_flow.hpp"
#include <algorithm>
#include <array>
#include "voxel_ray.hpp"

#include <atomic>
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

// Binding identity survives a mount address being reused. This allocator is
// cold-path only, distinct from ChunkStreamer's per-mount worker ticket space.
std::uint64_t issue_terrain_edit_ticket() noexcept {
    static std::atomic<std::uint64_t> next{1};
    auto value = next.load(std::memory_order_relaxed);
    do {
        if (value == std::numeric_limits<std::uint64_t>::max()) return 0;
    } while (!next.compare_exchange_weak(value, value + 1, std::memory_order_relaxed));
    return value;
}

// Retained voxel and collision input remain useful after the temporary vertex
// stream has been transferred to SDL. Keep those payloads in separate buffers.
struct SectionDrawOffsets {
    std::size_t first, translucent;
};

struct ColumnResult {
    ChunkRequest request;
    TerrainDeltaSnapshot inputs;
    bool replacement{};
    BuiltColumn column;
    std::vector<DrawVertex> vertices;
    std::vector<SectionDrawOffsets> section_offsets;
    std::exception_ptr error;
    double packing_ms{};
};

ColumnResult build(const WorldDefinition &definition, ChunkRequest request, std::size_t byte_limit,
                   bool render, const TerrainDeltaSnapshot &inputs, bool replacement) {
    ColumnResult result{};
    result.request = request;
    result.inputs = inputs;
    result.replacement = replacement;
    try {
        result.column = build_column(definition, request.column, byte_limit, inputs);
        const auto start = Clock::now();
        if (render) {
            const auto used = result.column.storage_bytes();
            std::size_t count = 0;
            for (const auto &section : result.column.sections)
                count += section.indices.size();
            const auto offsetBytes =
                (result.column.sections.size() + 1) * sizeof(SectionDrawOffsets);
            if (used > byte_limit || offsetBytes > byte_limit - used ||
                count > (byte_limit - used - offsetBytes) / sizeof(DrawVertex))
                throw std::length_error("World column exceeds packed worker byte budget");
            result.vertices.reserve(count);
            result.section_offsets.reserve(result.column.sections.size() + 1);
            const bool waterMotion = definition.water_motion();
            for (const auto &section : result.column.sections) {
                const auto first = result.vertices.size();
                const auto append = [&](std::size_t triangle) {
                    for (std::size_t i = triangle; i < triangle + 3; ++i) {
                        const auto &v = section.vertices.at(section.indices[i]);
                        const auto &material = definition.materials()[v.material];
                        const auto position = v.position + section.origin;
                        const auto normal = waterMotion && material.liquid
                            ? encode_liquid_face(v.normal, definition.liquid_current(position))
                            : encode_voxel_face(v.normal, material.textureLayer,
                                                static_cast<float>(v.ambientShade) / 255.F);
                        result.vertices.push_back({position, normal, v.color});
                    }
                };
                // Each voxel face uses one opacity. Keep triangles with the
                // same opacity class together so each upload has one draw pass.
                const auto translucent = [&](std::size_t triangle) {
                    return section.vertices.at(section.indices[triangle]).color.a < 1.F;
                };
                for (std::size_t i = 0; i < section.indices.size(); i += 3)
                    if (!translucent(i))
                        append(i);
                const auto firstTranslucent = result.vertices.size();
                if (firstTranslucent - first != section.indices.size())
                    for (std::size_t i = 0; i < section.indices.size(); i += 3)
                        if (translucent(i))
                            append(i);
                result.section_offsets.push_back({first, firstTranslucent});
            }
            const auto end = result.vertices.size();
            result.section_offsets.push_back({end, end});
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

    void submit(ChunkRequest request, const TerrainDeltaSnapshot &inputs, bool replacement = false) {
        std::lock_guard lock(mutex_);
        for (auto &slot : slots_)
            if (slot.state == State::free) {
                slot.request = request;
                slot.inputs = inputs;
                slot.replacement = replacement;
                slot.state = State::queued;
                signal_.notify_one();
                return;
            }
        throw std::logic_error("World worker slots exhausted");
    }

    void drop_stale_queue(const ChunkStreamer &policy) {
        std::lock_guard lock(mutex_);
        for (auto &slot : slots_)
            if (slot.state == State::queued && !slot.replacement && !policy.accepts(slot.request)) {
                slot.inputs = {};
                slot.state = State::free;
            }
    }

    std::optional<ColumnResult> take_result() {
        std::lock_guard lock(mutex_);
        for (auto &slot : slots_)
            if (slot.state == State::done) {
                if (!slot.replacement && config_.admit_worker_result &&
                    !config_.admit_worker_result(slot.request, slot.result->column)) continue;
                auto result = std::move(slot.result);
                slot.result.reset();
                slot.inputs = {};
                slot.state = State::free;
                return result;
            }
        return std::nullopt;
    }

    ColumnQueueSnapshot queue_snapshot() const {
        std::lock_guard lock(mutex_);
        ColumnQueueSnapshot snapshot;
        for (const auto &slot : slots_)
            switch (slot.state) {
            case State::queued: ++snapshot.queued; break;
            case State::working: ++snapshot.working; break;
            case State::done: ++snapshot.done; break;
            case State::free: break;
            }
        return snapshot;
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
        TerrainDeltaSnapshot inputs;
        bool replacement{};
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
            const auto inputs = slot.inputs;
            const bool replacement = slot.replacement;
            slot.state = State::working;
            if (config_.worker_delay.count() > 0 &&
                signal_.wait_for(lock, config_.worker_delay, [this] { return stopping_; }))
                return;
            lock.unlock();
            auto result = build(definition_, request, config_.column_bytes, render_, inputs, replacement);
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
        config.worker_delay.count() < 0 || config.spawn_visual_radius < 0 ||
        config.spawn_visual_radius > config.radii.prefetch ||
        config.prefetch_reserve_bytes.value_or(0) > config.gpu_bytes)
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
    std::uint64_t publishedTicket{};
    BuiltColumn data;
    std::size_t bytes{}, gpu_bytes{}, next_collider{};
    bool collision_ready{};
    bool retiring{};
    bool has_visual{};
};

struct StagedColumn {
    ColumnResult result;
    std::size_t section{}, offset{}, gpu_bytes{};
    bool has_visual{};
};

struct EditProduct {
    ColumnCoord key{};
    std::uint64_t oldTicket{}, ticket{};
    bool hadCollision{}, drawComplete{};
    std::optional<StagedColumn> built;
};

struct EditBatch {
    TerrainDeltaStage candidate;
    std::vector<EditProduct> products;
    std::vector<SectionCoord> dirty;
    std::unique_ptr<TerrainCollisionStage> collision;
    std::size_t sectionCursor{}, preparedShapes{};
    bool receiptRequired{};
};

bool inside_voxel_bounds(Vec3 local, const WorldBounds &bounds) {
    return finite(local) &&
           local.x >= static_cast<float>(bounds.min.x) && local.x < static_cast<float>(bounds.max.x) &&
           local.y >= static_cast<float>(bounds.min.y) && local.y < static_cast<float>(bounds.max.y) &&
           local.z >= static_cast<float>(bounds.min.z) && local.z < static_cast<float>(bounds.max.z);
}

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
    detail::LiquidFlow liquid;
    std::optional<ColumnCoord> observer;
    std::vector<ColumnCoord> additional;
    std::map<ColumnCoord, ResidentColumn> columns;
    std::vector<StagedColumn> staging;
    ColumnRuntimeStats stats;
    std::size_t plant_revision{};

    // Optional transactions have a pre-motion commit instead of automatic adoption.
#include "column_edits.inl"

    bool normal_current(const ColumnResult &r) const {
        return policy.accepts(r.request) && !blocks_ordinary(r.request.column) &&
               terrainHead.same_build_inputs(r.request.column, r.inputs);
    }

    Impl(const WorldDefinition &def, WorldBounds range, PhysicsWorld &physical,
         ColumnVisuals *adapter, ColumnRuntimeConfig tuning)
        : definition(def), bounds(checked_bounds(range, def.bounds())), physics(physical),
          visuals(adapter), config(checked_config(tuning)), policy(bounds, config.radii),
          workers(definition, config, visuals != nullptr), liquid(definition) {
        staging.reserve(config.pending_columns);
        update_collider_bytes();
        if (stats.resident_bytes > config.resident_bytes)
            throw std::invalid_argument("initial World physics exceeds resident byte budget");
    }

    ~Impl() {
        workers.stop();
        cancel_edit(TerrainEditStatus::stale);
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
        return policy.distance(column) <= config.radii.ready;
    }

    auto priority(ColumnCoord column) const {
        return std::tuple{!near(column), policy.squared_distance(column), column};
    }

    bool has_retirement_pending() const {
        return std::any_of(columns.begin(), columns.end(),
                           [](const auto &entry) { return entry.second.retiring; }) ||
               std::any_of(staging.begin(), staging.end(), [&](const auto &stage) {
                   return !normal_current(stage.result);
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
        update_demand(cell);
        observer = next;
    }

    void queue_retirement(ColumnCoord key) {
        auto &column = columns.at(key);
        column.retiring = true;
        if (!column.has_visual && !column.data.plants.empty())
            ++plant_revision;
        --stats.resident_columns;
        ++stats.retired_columns;
    }

    void update_demand(CellCoord cell) {
        stats.warmup_visual_radius = visuals ? config.spawn_visual_radius : 0;
        for (const auto key : policy.moveObserver(cell, additional, stats.warmup_visual_radius)) {
            if (blocks_ordinary(key)) cancel_edit(TerrainEditStatus::stale);
            queue_retirement(key);
        }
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
                if (!col.data.plants.empty())
                    ++plant_revision;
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
                if (!it->second.collision_ready && !it->second.retiring && !blocks_ordinary(it->first) && near(it->first) &&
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
                                                      cpu_headroom()))
                            throw std::logic_error(
                                "World collider did not accept current revision");
                    } catch (const std::length_error &) {
                        if (reclaim(next->first, true, false)) {
                            budget.collider_changes = 0;
                            return;
                        }
                        throw TerrainCapacityError("World collision ring exceeds resident CPU byte budget");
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

    void record_build(const ColumnResult &result) {
        ++stats.accepted_results;
        stats.sample_ms += result.column.sample_ms;
        stats.mesh_ms += result.column.mesh_ms;
        stats.packing_ms += result.packing_ms;
        stats.build_ms = stats.sample_ms + stats.mesh_ms + stats.packing_ms;
        const auto &source = result.column.source_timing;
        auto &total = stats.packed_source_total;
        total.pin_ms += source.pin_ms;
        total.read_ms += source.read_ms;
        total.decode_ms += source.decode_ms;
        total.cache_hits += source.cache_hits;
        total.cache_misses += source.cache_misses;
        total.encoded_bytes += source.encoded_bytes;
    }

    void collect() {
        while (auto ready = workers.take_result()) {
            if (ready->replacement) { receive_edit(std::move(*ready)); continue; }
            if (!normal_current(*ready)) {
                policy.abandon(ready->request);
                ++stats.stale_results;
                continue;
            }
            if (ready->error)
                std::rethrow_exception(ready->error);
            record_build(*ready);
            staging.push_back({std::move(*ready)});
        }
    }

    void discard_stale_stages(CommitBudget &budget) {
        for (auto it = staging.begin(); it != staging.end() && budget.has_time();) {
            if (normal_current(it->result)) {
                ++it;
                continue;
            }
            if (it->has_visual) {
                visuals->remove_terrain_column(it->result.request.column);
                stats.gpu_bytes -= it->gpu_bytes;
            }
            policy.abandon(it->result.request);
            ++stats.stale_results;
            it = staging.erase(it);
            budget.did_work = true;
        }
    }

    bool upload(StagedColumn &stage, CommitBudget &budget, bool replacement = false) {
        if (!visuals)
            return true;
        const auto key = stage.result.request.column;
        if (!stage.has_visual) {
            const auto bytes = visuals->terrain_allocation_bytes(stage.result.vertices.size());
            if (bytes > config.gpu_bytes - stats.gpu_bytes) {
                if (replacement) throw std::length_error("insufficient headroom for terrain replacement");
                throw std::logic_error("terrain allocation changed after admission");
            }
            if (replacement) {
                visuals->begin_terrain_replacement(key, stage.result.vertices.size());
            } else {
                try {
                    visuals->begin_terrain_column(key, stage.result.vertices.size());
                } catch (const TerrainCapacityError &) {
                    // The driver's available memory can shrink after the mount.
                    // Never retry an unchanged allocation indefinitely.
                    if (reclaim(key, false, true)) return false;
                    throw;
                }
            }
            stage.has_visual = true;
            stage.gpu_bytes = bytes;
            stats.gpu_bytes += bytes;
            stats.peak_gpu_bytes = std::max(stats.peak_gpu_bytes, stats.gpu_bytes);
            budget.did_work = true;
        }
        const auto &sections = stage.result.column.sections;
        const auto &offsets = stage.result.section_offsets;
        constexpr auto half = kSectionSize * kWorldVoxelSize / 2;
        while (stage.section < sections.size()) {
            const auto &section = offsets[stage.section];
            const auto first = section.first + stage.offset;
            const auto end = offsets[stage.section + 1].first;
            if (first == end) {
                ++stage.section;
                stage.offset = 0;
                continue;
            }
            const auto triangles = budget.upload_bytes / (3 * sizeof(DrawVertex));
            if (!triangles || !budget.has_time())
                return false;
            const auto passEnd = first < section.translucent ? section.translucent : end;
            const auto count = std::min(passEnd - first, triangles * 3);
            const auto vertices = std::span{stage.result.vertices}.subspan(first, count);
            const auto center = sections[stage.section].origin + Vec3{half, half, half};
            const auto extent = half + (definition.has_garden() ? kGrassBladeHeightLimit : 0.F);
            if (replacement) visuals->upload_terrain_replacement_section(key, vertices, center, extent);
            else visuals->upload_terrain_section(key, vertices, center, extent);
            budget.upload_bytes -= count * sizeof(DrawVertex);
            stage.offset += count;
            budget.did_work = true;
        }
        return true;
    }

    // A deferred ticket stays absent until an observer changes the demand.
    // Shrink only visual warmup, so a teleport cannot wait on a dropped ring.
    bool defer_detail(ColumnCoord key) {
        if (!policy.defer_optional(key, config.radii.ready)) return false;
        const auto distance = policy.distance(key);
        if (distance <= stats.warmup_visual_radius)
            stats.warmup_visual_radius = static_cast<int>(distance - 1);
        return true;
    }

    // Make one bounded retirement decision per attempt. Published columns and
    // interrupted uploads release their allocations via the usual pump paths.
    bool reclaim(ColumnCoord key, bool cpu, bool gpu) {
        if (has_retirement_pending()) return true;
        const auto rank = [&](ColumnCoord c) {
            return std::tuple{policy.distance(c), policy.squared_distance(c), c};
        };
        std::optional<ColumnCoord> victim;
        auto consider = [&](ColumnCoord candidate) {
            if (near(candidate) || blocks_ordinary(candidate) ||
                rank(candidate) <= rank(victim.value_or(key))) return;
            victim = candidate;
        };
        for (const auto &[candidate, col] : columns)
            if (cpu || (gpu && col.gpu_bytes)) consider(candidate);
        if (gpu)
            for (const auto &stage : staging)
                if (stage.gpu_bytes) consider(stage.result.request.column);

        if (victim && defer_detail(*victim)) {
            if (columns.contains(*victim)) queue_retirement(*victim);
            ++stats.pressure_evictions;
            return true;
        }
        if (defer_detail(key)) {
            ++stats.pressure_deferrals;
            return true;
        }
        // Mandatory collision takes priority over an uncommitted edit. Its
        // old drawable and collider remain live and may be reclaimed next.
        if (edit) {
            cancel_edit(TerrainEditStatus::capacity);
            return true;
        }
        return false;
    }

    bool defer_for_space(const StagedColumn &incoming, std::size_t cpuBytes) {
        const auto key = incoming.result.request.column;
        const bool outer = policy.distance(key) > std::max(config.spawn_visual_radius, config.radii.ready);
        const auto limit = config.gpu_bytes - (outer ? config.prefetch_reserve_bytes.value_or(0) : 0);
        const auto gpuBytes = visuals && !incoming.has_visual
            ? visuals->terrain_allocation_bytes(incoming.result.vertices.size()) : 0;
        const bool cpu = cpuBytes > cpu_headroom();
        const bool gpu = stats.gpu_bytes > limit || gpuBytes > limit - stats.gpu_bytes;
        if (!cpu && !gpu) return false;
        if (reclaim(key, cpu, gpu)) return true;
        // Only the mandatory working set is left. Never publish incomplete
        // collision or wait forever on a configuration that cannot fit it.
        throw TerrainCapacityError(cpu ? "World collision ring exceeds resident CPU byte budget"
                                       : "World collision ring exceeds resident GPU byte budget");
    }

    void publish(CommitBudget &budget) {
        while (budget.has_time() && !staging.empty()) {
            auto next = staging.end();
            for (auto it = staging.begin(); it != staging.end(); ++it) {
                const auto key = it->result.request.column;
                if (normal_current(it->result) && !columns.contains(key) &&
                    (next == staging.end() ||
                     priority(key) < priority(next->result.request.column)))
                    next = it;
            }
            if (next == staging.end())
                return;
            const auto request = next->result.request;
            const auto bytes = next->result.column.storage_bytes();
            if (defer_for_space(*next, bytes)) return;
            if (!upload(*next, budget) || !budget.has_time())
                return;

            // No simulation step or draw interleaves this commit. A staged GPU
            // buffer has one owner until its fully uploaded column goes live.
            auto &column = columns.try_emplace(request.column).first->second;
            if (visuals)
                visuals->publish_terrain_column(request.column);
            column.publishedTicket = request.ticket;
            column.bytes = bytes;
            column.gpu_bytes = next->gpu_bytes;
            column.has_visual = next->has_visual;
            column.data = std::move(next->result.column);
            if (!policy.markResident(request))
                throw std::logic_error("World column ticket changed during main-thread commit");
            staging.erase(next);
            stats.resident_bytes += bytes;
            ++stats.resident_columns;
            ++stats.loaded_columns;
            if (!column.data.plants.empty())
                ++plant_revision;
            budget.did_work = true;
        }
    }

    void dispatch() {
        auto count = workers.count() + staging.size() + edit_slots_held();
        dispatch_edit(count);
        const auto held = edit ? std::span<const ColumnCoord>(edit->candidate.affected_columns)
                               : std::span<const ColumnCoord>{};
        while (count < config.pending_columns) {
            const auto next = policy.takeRequest(held);
            if (!next)
                break;
            workers.submit(*next, terrainHead);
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

void ColumnRuntime::set_additional_observers(std::span<const ColumnCoord> columns) {
    auto &p = *impl_;
    if (columns.size() > ChunkStreamer::maxAdditionalObservers ||
        std::ranges::any_of(columns, [&](auto c){ return !p.valid(c); }))
        throw std::invalid_argument("invalid actor streaming columns");
    if (std::ranges::equal(p.additional,columns)) return;
    p.additional.assign(columns.begin(),columns.end());
    if (p.observer) p.update_demand({p.observer->x*kColumnWidth,0,p.observer->z*kColumnWidth});
}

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
    p.stage_edit(budget);
    p.promote_collision(budget);
    p.publish(budget);
    p.promote_collision(budget);
    p.stats.last_commit_ms = Milliseconds(Clock::now() - start).count();
    p.stats.max_commit_ms = std::max(p.stats.max_commit_ms, p.stats.last_commit_ms);
    p.dispatch();
}

CellRead ColumnRuntime::read_terrain(CellCoord cell) const noexcept {
    if (!impl_->bounds.contains(cell)) return {CellStatus::outsideWorld, {}};
    const auto it = impl_->columns.find(columnOf(cell));
    if (it == impl_->columns.end() || it->second.retiring) return {CellStatus::unloaded, {}};
    return {CellStatus::resident, it->second.data.material_at(cell)};
}

std::optional<ColumnRuntime::RainSurface>
ColumnRuntime::rain_surface(std::int64_t x, std::int64_t z) const noexcept {
    const CellCoord cell{x, 0, z};
    if (!impl_->bounds.contains(cell))
        return {};
    const auto it = impl_->columns.find(columnOf(cell));
    if (it == impl_->columns.end() || it->second.retiring)
        return {};
    const auto &stops = it->second.data.rainStops;
    if (stops.empty())
        return {};
    const auto top = stops[static_cast<std::size_t>(floorMod(z, kColumnWidth) * kColumnWidth +
                                                    floorMod(x, kColumnWidth))];
    if (!top)
        return {};
    return RainSurface{static_cast<float>(std::abs(top)) * kWorldVoxelSize, top < 0};
}

TerrainEditStatus ColumnRuntime::begin_terrain_edit(std::span<const VoxelEdit> edits) {
    return impl_->begin_edit(edits, false);
}
TerrainEditStatus ColumnRuntime::commit_terrain_edit(std::span<const Aabb> liveOccupancy) {
    return impl_->commit_edit(liveOccupancy);
}
TerrainEditStatus ColumnRuntime::terrain_edit_status() const noexcept { return impl_->editStatus; }
#include "column_edit_ticket_api.inl"
std::uint64_t ColumnRuntime::terrain_revision() const noexcept { return impl_->terrainRevision; }
std::span<const ColumnCoord> ColumnRuntime::last_terrain_edit_columns() const noexcept {
    return impl_->lastEditedColumns;
}

void ColumnRuntime::advance_liquid() {
    impl_->liquid.advance();
}

bool ColumnRuntime::set_liquid_gates(std::span<const CellCoord> closed) {
    return impl_->liquid.set_gates(closed);
}

bool ColumnRuntime::set_liquid_gate(CellCoord cell, bool closed) {
    return impl_->liquid.set_gate(cell, closed);
}

void ColumnRuntime::append_liquid_vertices(std::vector<DrawVertex> &out, double seconds) const {
    auto count = impl_->liquid.append(out, seconds, [this](ColumnCoord column) { return resident(column); });
    if (!impl_->definition.water_motion() || !std::isfinite(seconds) || seconds < 0.)
        return;
    for (const auto &[key, column] : impl_->columns) {
        if (!column.data.liquidContactCount || !resident(key))
            continue;
        for (std::size_t i = 0; i < column.data.liquidContactCount; ++i) {
            if (count == detail::LiquidFlow::maxSplashes)
                return;
            detail::LiquidFlow::append_splash(out, column.data.liquidContacts[i] + Vec3{0,.016F,0}, seconds);
            ++count;
        }
    }
}

void ColumnRuntime::enable_flow_sounds() {
    impl_->liquid.enable_flow_sounds();
}

std::span<const SoundSource> ColumnRuntime::flow_sounds() const noexcept {
    return impl_->liquid.flow_sounds();
}

void ColumnRuntime::append_liquid_flecks(std::vector<DrawVertex> &out, double seconds) const {
    impl_->liquid.append_flecks(out, seconds, [this](ColumnCoord column) { return resident(column); });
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
    if (it == impl_->columns.end() || (it->second.retiring && !it->second.has_visual))
        return {};
    return it->second.data.plants;
}

std::size_t ColumnRuntime::plant_revision() const noexcept {
    return impl_->plant_revision;
}

bool ColumnRuntime::collision_ready(ColumnCoord column) const {
    const auto it = impl_->columns.find(column);
    return it != impl_->columns.end() && it->second.collision_ready && !it->second.retiring;
}

bool ColumnRuntime::ready_around(CellCoord cell) const {
    if (!impl_->bounds.contains(cell))
        return false;
    const auto at = columnOf(cell);
    const int physicsRadius = impl_->config.radii.ready;
    const int visualRadius = impl_->stats.warmup_visual_radius;
    const int radius = std::max(physicsRadius, visualRadius);
    for (auto z = at.z - radius; z <= at.z + radius; ++z)
        for (auto x = at.x - radius; x <= at.x + radius; ++x) {
            const ColumnCoord key{x, z};
            if (!impl_->valid(key))
                continue;
            const auto distance = std::max(std::abs(x - at.x), std::abs(z - at.z));
            if (distance <= physicsRadius ? !collision_ready(key) : !resident(key))
                return false;
        }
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
    return true;
}

MotorMovementGuard ColumnRuntime::movement_guard() {
    return {this, [](void *context, Vec3 start, Vec3 end, float radius) {
                return static_cast<ColumnRuntime *>(context)->allows_motion(start, end, radius);
            }};
}

std::optional<MaterialId> ColumnRuntime::resident_material(CellCoord cell) const {
    const auto exact = read_terrain(cell);
    if (exact.status != CellStatus::resident) return std::nullopt;
    if (const auto liquid = impl_->liquid.material_at(cell)) return liquid;
    return exact.material;
}

LiquidSample ColumnRuntime::liquid_sample(Vec3 position) const {
    const auto bounds = impl_->bounds;
    const auto local = position / kWorldVoxelSize;
    if (!inside_voxel_bounds(local, bounds))
        return {};
    CellCoord cell{static_cast<std::int64_t>(std::floor(local.x)),
                   static_cast<std::int64_t>(std::floor(local.y)),
                   static_cast<std::int64_t>(std::floor(local.z))};
    const auto found = impl_->columns.find(columnOf(cell));
    if (found == impl_->columns.end() || !found->second.collision_ready || found->second.retiring)
        return {};
    const auto &data = found->second.data;
    const auto &materials = impl_->definition.materials();
    if (!materials[data.material_at(cell)].liquid)
        return impl_->liquid.sample(cell, local.y - static_cast<float>(cell.y));
    do {
        ++cell.y;
    } while (cell.y < bounds.max.y && materials[data.material_at(cell)].liquid);
    return {LiquidKind::still, 1.F, static_cast<float>(cell.y) * kWorldVoxelSize - position.y, {}};
}

LiquidSurface ColumnRuntime::liquid_surface(Vec3 position) const {
    const auto local = position / kWorldVoxelSize;
    const auto bounds = impl_->bounds;
    if (!inside_voxel_bounds(local, bounds))
        return {};
    const CellCoord cell{static_cast<std::int64_t>(std::floor(local.x)),
                         static_cast<std::int64_t>(std::floor(local.y)),
                         static_cast<std::int64_t>(std::floor(local.z))};
    const auto found = impl_->columns.find(columnOf(cell));
    if (found == impl_->columns.end() || !found->second.collision_ready || found->second.retiring)
        return {};
    const auto sample = liquid_sample(position);
    LiquidSurface out{true, sample.kind};
    if (!out.supported()) return out;
    out.height = position.y + sample.pooled_depth;
    const auto authored = impl_->definition.liquid_current({position.x, out.height, position.z});
    const auto flow = sample.kind == LiquidKind::still ? authored : sample.direction;
    out.current = {flow.x, 0.F, flow.z};
    out.turbulence = std::clamp(authored.y, 0.F, 1.F);
    return out;
}

float ColumnRuntime::liquid_depth(Vec3 position) const {
    const auto bounds = impl_->bounds;
    const auto local = position / kWorldVoxelSize;
    if (!inside_voxel_bounds(local, bounds))
        return 0.F;
    CellCoord cell{static_cast<std::int64_t>(std::floor(local.x)),
                   static_cast<std::int64_t>(std::floor(local.y)),
                   static_cast<std::int64_t>(std::floor(local.z))};
    const auto found = impl_->columns.find(columnOf(cell));
    if (found == impl_->columns.end() || !found->second.collision_ready || found->second.retiring)
        return 0.F;
    if (const auto surface = impl_->liquid.surface_at(cell))
        return std::max(0.F, *surface - position.y);
    const auto &data = found->second.data;
    const auto &materials = impl_->definition.materials();
    if (!materials[data.material_at(cell)].liquid)
        return 0.F;
    do {
        ++cell.y;
    } while (cell.y < bounds.max.y && materials[data.material_at(cell)].liquid);
    return static_cast<float>(cell.y) * kWorldVoxelSize - position.y;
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
        [this](MaterialId id) {
            const auto &material = impl_->definition.materials()[id];
            return material.visible && !material.liquid;
        });
}

RayQuery ColumnRuntime::solid_ray(Vec3 origin, Vec3 direction, float max_distance) const {
    if (!finite(origin) || !finite(direction) || !std::isfinite(max_distance) ||
        max_distance < 0.F || max_distance > 32.F ||
        std::abs(origin.x) > 100000.F || std::abs(origin.y) > 4096.F ||
        std::abs(origin.z) > 100000.F)
        return {QueryStatus::invalid, {}};
    const CellCoord initial{static_cast<std::int64_t>(std::floor(origin.x / kWorldVoxelSize)),
                            static_cast<std::int64_t>(std::floor(origin.y / kWorldVoxelSize)),
                            static_cast<std::int64_t>(std::floor(origin.z / kWorldVoxelSize))};
    return detail::ray_cells(origin, direction, max_distance, kWorldVoxelSize, initial,
                             [this](CellCoord cell) { return read_terrain(cell); },
                             [this](MaterialId id) { return impl_->definition.materials()[id].solid; });
}

std::optional<ColumnWindow> ColumnRuntime::prefetch_window() const noexcept {
    return impl_->policy.prefetch_window();
}

ColumnQueueSnapshot ColumnRuntime::queue_snapshot() const {
    auto result = impl_->workers.queue_snapshot();
    result.staged = impl_->staging.size();
    return result;
}

ColumnRuntimeStats ColumnRuntime::stats() const {
    auto stats = impl_->stats;
    impl_->liquid.add_stats(stats);
    return stats;
}

} // namespace birch
