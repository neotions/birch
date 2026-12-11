#pragma once

#include <cstdint>
#include <memory>

namespace birch::net {

// Paces a dedicated authority loop on a monotonic fixed-tick schedule.
// Windows' default sleep granularity is about 15.6 ms, so a 120 Hz loop built
// on sleep_until runs ticks in bursts and publishes snapshots unevenly. Where
// available this waits on a high-resolution waitable timer instead.
class HostTickPacer {
  public:
    explicit HostTickPacer(std::uint32_t ticksPerSecond, std::uint32_t maxCatchUpTicks = 4);
    ~HostTickPacer();
    HostTickPacer(const HostTickPacer &) = delete;
    HostTickPacer &operator=(const HostTickPacer &) = delete;

    // Waits until the next tick is due. A host more than maxCatchUpTicks
    // behind restarts the schedule instead of running a burst of ticks.
    void wait();
    [[nodiscard]] bool high_resolution() const noexcept;

  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace birch::net
