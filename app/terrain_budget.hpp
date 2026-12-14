#pragma once
#include "birch/column_runtime.hpp"
#include "birch/video_memory.hpp"
#include <algorithm>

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

} // namespace birch::app
