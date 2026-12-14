#pragma once
#include <cstdint>
#include <optional>

namespace birch {

struct LocalVideoMemory {
    std::uint64_t budget_bytes{}, usage_bytes{};
};

// Sample after creating the GPU device. Unknown or ambiguous adapters use the
// caller's preset. The process budget is not the card's installed capacity.
[[nodiscard]] std::optional<LocalVideoMemory> local_video_memory() noexcept;

} // namespace birch
