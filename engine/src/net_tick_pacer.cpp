#include "birch/net_tick_pacer.hpp"

#include <algorithm>
#include <chrono>
#include <stdexcept>
#include <thread>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif
#endif

namespace birch::net {

struct HostTickPacer::Impl {
    using Clock = std::chrono::steady_clock;
    Clock::duration period;
    Clock::time_point next;
    std::uint32_t maxCatchUp;
#ifdef _WIN32
    HANDLE timer{};
#endif
};

HostTickPacer::HostTickPacer(std::uint32_t ticksPerSecond, std::uint32_t maxCatchUpTicks)
    : impl_(std::make_unique<Impl>()) {
    if (ticksPerSecond == 0 || ticksPerSecond > 1000)
        throw std::invalid_argument("Host tick rate must be in [1, 1000] Hz");
    using namespace std::chrono;
    impl_->period = duration_cast<Impl::Clock::duration>(duration<double>{1.0 / ticksPerSecond});
    impl_->next = Impl::Clock::now();
    impl_->maxCatchUp = std::max<std::uint32_t>(1, maxCatchUpTicks);
#ifdef _WIN32
    // Windows 10 1803+; older systems fall back to the standard sleep.
    impl_->timer = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,
                                          TIMER_ALL_ACCESS);
#endif
}

HostTickPacer::~HostTickPacer() {
#ifdef _WIN32
    if (impl_ && impl_->timer)
        CloseHandle(impl_->timer);
#endif
}

bool HostTickPacer::high_resolution() const noexcept {
#ifdef _WIN32
    return impl_->timer != nullptr;
#else
    return true;
#endif
}

void HostTickPacer::wait() {
    // The schedule advances by a fixed period from the previous deadline, not from
    // "now", so one slow tick is repaid by shorter waits and the long-run rate stays
    // exactly ticksPerSecond. Only a host far behind (a debugger pause, a laptop
    // sleeping) resets the schedule rather than racing through the missed ticks.
    auto &pacer = *impl_;
    pacer.next += pacer.period;
    const auto now = Impl::Clock::now();
    if (now > pacer.next + pacer.period * pacer.maxCatchUp) {
        pacer.next = now;
        return;
    }
    if (pacer.next <= now)
        return;
#ifdef _WIN32
    if (pacer.timer) {
        using HundredNs = std::chrono::duration<LONGLONG, std::ratio<1, 10'000'000>>;
        LARGE_INTEGER due{};
        due.QuadPart = -std::max<LONGLONG>(1, std::chrono::duration_cast<HundredNs>(pacer.next - now).count());
        if (SetWaitableTimerEx(pacer.timer, &due, 0, nullptr, nullptr, nullptr, 0) &&
            WaitForSingleObject(pacer.timer, INFINITE) == WAIT_OBJECT_0)
            return;
    }
#endif
    std::this_thread::sleep_until(pacer.next);
}

} // namespace birch::net
