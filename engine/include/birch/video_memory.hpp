#pragma once
#include <cstdint>
#include <optional>
#include <memory>

namespace birch {

struct LocalVideoMemory {
    std::uint64_t budget_bytes{}, usage_bytes{};
};

// Sample after creating the GPU device. Unknown or ambiguous adapters use the
// caller's preset. The process budget is not the card's installed capacity.
[[nodiscard]] std::optional<LocalVideoMemory> local_video_memory() noexcept;

struct GraphicsReading {
    double frameMs{}, mainThreadMs{}, gpuMs{};
    std::optional<LocalVideoMemory> memory;
    std::uint64_t sequence{};
};

// The main loop publishes one active frame per call. The worker polls OS
// counters at 1 Hz so DXGI and counter enumeration never block submission.
class GraphicsMonitor {
  public:
    GraphicsMonitor();
    ~GraphicsMonitor();
    GraphicsReading update(bool playing);

  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} // namespace birch
