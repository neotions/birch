#pragma once
#include "birch/column_runtime.hpp"
#include "birch/video_memory.hpp"
#include <algorithm>
#include "stream_settings.hpp"

namespace birch::app {

// Set a ceiling once per mounted view. Only demanded columns allocate memory.
// Leave two thirds of unused local budget for other views, targets, staging
// and device allocations. Always admit one full primary collision ring.
inline std::size_t terrain_gpu_budget(const ColumnRuntimeConfig &config,
                                      std::optional<LocalVideoMemory> memory,
                                      std::size_t packedVertexBytes) {
    if (!memory || !memory->budget_bytes) return config.gpu_bytes;
    const auto available = memory->budget_bytes - std::min(memory->usage_bytes, memory->budget_bytes);
    const auto side = std::size_t{2} * static_cast<std::size_t>(config.radii.ready) + 1;
    const auto perColumn = (config.column_bytes / sizeof(DrawVertex)) * packedVertexBytes;
    const auto floor = std::max({config.column_bytes, perColumn * side * side,
                                 config.prefetch_reserve_bytes.value_or(0)});
    return std::max(floor, static_cast<std::size_t>(available / 3));
}

inline void configure_stream(ColumnRuntimeConfig &config, StreamSettings s, unsigned cores,
                             std::optional<LocalVideoMemory> memory, std::size_t vertexBytes) {
    constexpr std::size_t MiB = 1024U * 1024U;
    config.radii.prefetch = s.radius;
    config.radii.retain = s.radius + s.retention;
    config.radii.regionCells = s.cells;
    config.workers = terrain_workers(s, cores);
    config.pending_columns = config.workers * 2;
    config.resident_bytes = static_cast<std::size_t>(s.ramMiB) * MiB;
    config.upload_bytes = static_cast<std::size_t>(s.uploadMiB) * MiB;
    config.commit_budget = std::chrono::microseconds{s.commitUs};
    config.spawn_visual_radius = std::min(s.warmup, s.radius);
    // With no adapter telemetry use the host fallback. Explicit requests may
    // use more than Auto but leave at least a quarter of reported headroom.
    if (!s.gpuMiB) {
        config.gpu_bytes = terrain_gpu_budget(config, memory, vertexBytes);
    } else {
        config.gpu_bytes = static_cast<std::size_t>(s.gpuMiB) * MiB;
        if (memory && memory->budget_bytes) {
            const auto free = memory->budget_bytes - std::min(memory->usage_bytes, memory->budget_bytes);
            const auto safe = std::max(terrain_gpu_budget(config, memory, vertexBytes),
                                       static_cast<std::size_t>(free - free / 4));
            config.gpu_bytes = std::min(safe, config.gpu_bytes);
        }
    }
}

} // namespace birch::app
