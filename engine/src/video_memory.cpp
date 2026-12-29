#include "birch/video_memory.hpp"
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <dxgi1_4.h>
#include <winperf.h>
#include <pdh.h>
#include <pdhmsg.h>
#include <wrl/client.h>
#endif

namespace birch {

std::optional<LocalVideoMemory> local_video_memory() noexcept {
#ifdef _WIN32
    using Microsoft::WRL::ComPtr;
    ComPtr<IDXGIFactory1> factory;
    if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) return std::nullopt;
    // SDL owns Vulkan device selection. Use only an unambiguous hardware
    // adapter with allocations in this process, never guess by installed VRAM.
    std::optional<LocalVideoMemory> active;
    for (UINT index = 0;; ++index) {
        ComPtr<IDXGIAdapter1> adapter;
        const auto result = factory->EnumAdapters1(index, &adapter);
        if (result == DXGI_ERROR_NOT_FOUND) return active;
        if (FAILED(result)) return std::nullopt;
        DXGI_ADAPTER_DESC1 desc{};
        if (FAILED(adapter->GetDesc1(&desc))) return std::nullopt;
        if (desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) continue;
        ComPtr<IDXGIAdapter3> memory;
        DXGI_QUERY_VIDEO_MEMORY_INFO info{};
        if (FAILED(adapter.As(&memory)) ||
            FAILED(memory->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &info)))
            return std::nullopt;
        if (!info.CurrentUsage) continue;
        if (active || !info.Budget) return std::nullopt;
        active = LocalVideoMemory{info.Budget, info.CurrentUsage};
    }
#else
    return std::nullopt;
#endif
}

namespace {
#ifdef _WIN32
// Match the process 3D-engine counter used by measure-lighting.ps1. Never
// combine overlapping hardware queues or report submission time as GPU time.
struct GpuCounter {
    PDH_HQUERY query{};
    PDH_HCOUNTER counter{};
    std::wstring identity;
    GpuCounter() {
        const std::wstring path = L"\\GPU Engine(pid_" + std::to_wstring(GetCurrentProcessId()) +
                                  L"_*engtype_3D)\\Utilization Percentage";
        if (PdhOpenQueryW(nullptr, 0, &query) == ERROR_SUCCESS &&
            PdhAddEnglishCounterW(query, path.c_str(), 0, &counter) != ERROR_SUCCESS)
            counter = nullptr;
        if (counter) {
            DWORD bytes = 0;
            if (PdhGetCounterInfoW(counter, FALSE, &bytes, nullptr) != PDH_MORE_DATA || !bytes ||
                bytes > 1024 * 1024) {
                counter = nullptr;
                return;
            }
            std::vector<PDH_COUNTER_INFO_W> info(bytes / sizeof(PDH_COUNTER_INFO_W) + 1);
            if (PdhGetCounterInfoW(counter, FALSE, &bytes, info.data()) != ERROR_SUCCESS ||
                info.front().dwType != PERF_100NSEC_TIMER)
                counter = nullptr;
        }
    }
    ~GpuCounter() {
        if (query)
            PdhCloseQuery(query);
    }
    double sample() {
        if (!counter || PdhCollectQueryData(query) != ERROR_SUCCESS)
            return 0;
        DWORD bytes{}, count{};
        if (PdhGetRawCounterArrayW(counter, &bytes, &count, nullptr) != PDH_MORE_DATA ||
            bytes == 0 || bytes > 1024 * 1024)
            return 0;
        std::vector<PDH_RAW_COUNTER_ITEM_W> items(bytes / sizeof(PDH_RAW_COUNTER_ITEM_W) + 1);
        if (PdhGetRawCounterArrayW(counter, &bytes, &count, items.data()) != ERROR_SUCCESS ||
            count != 1 || items[0].RawValue.CStatus > 1)
            return 0;
        if (identity != items[0].szName) {
            identity = items[0].szName;
            return 0;
        }
        return double(items[0].RawValue.FirstValue) * .0001;
    }
};
double thread_ms() {
    FILETIME start{}, end{}, kernel{}, user{};
    if (!GetThreadTimes(GetCurrentThread(), &start, &end, &kernel, &user))
        return 0;
    const auto time = [](FILETIME value) {
        return double((std::uint64_t(value.dwHighDateTime) << 32) | value.dwLowDateTime);
    };
    return (time(kernel) + time(user)) * .0001;
}
#else
struct GpuCounter {
    double sample() {
        return 0;
    }
};
double thread_ms() {
    return 0;
}
#endif
} // namespace

struct GraphicsMonitor::Impl {
    std::mutex mutex;
    std::condition_variable wake;
    bool done{}, active{};
    std::uint64_t frames{}, epoch{};
    double cpu{};
    GraphicsReading reading;
    std::thread worker;
    Impl() : worker([this] { run(); }) {}
    ~Impl() {
        {
            std::lock_guard lock(mutex);
            done = true;
        }
        wake.notify_one();
        worker.join();
    }
    void run() {
        using Clock = std::chrono::steady_clock;
        GpuCounter gpu;
        auto last = Clock::now();
        std::uint64_t previousEpoch{}, previousFrame{};
        double previousGpu{}, previousCpu{};
        std::unique_lock lock(mutex);
        while (!wake.wait_for(lock, std::chrono::seconds(1), [&] { return done; })) {
            if (!active)
                continue;
            lock.unlock();
            const auto memory = local_video_memory();
            const auto gpuNow = gpu.sample();
            const auto now = Clock::now();
            lock.lock();
            const double elapsed = std::chrono::duration<double, std::milli>(now - last).count();
            const auto n = double(frames - previousFrame);
            if (active && previousEpoch == epoch && n >= 2 && elapsed < 2500) {
                const double gpuDelta = gpuNow - previousGpu;
                reading.gpuMs = previousGpu > 0 && gpuDelta > 0 && gpuDelta <= elapsed * 1.05
                                    ? gpuDelta / n
                                    : 0;
                reading.mainThreadMs =
                    previousCpu > 0 && cpu > previousCpu ? (cpu - previousCpu) / n : 0;
                reading.memory = memory;
                reading.frameMs = elapsed / n;
                ++reading.sequence;
            }
            previousFrame = frames;
            previousEpoch = epoch;
            previousCpu = cpu;
            previousGpu = gpuNow;
            last = now;
        }
    }
};
GraphicsMonitor::GraphicsMonitor() : impl_(std::make_unique<Impl>()) {}
GraphicsMonitor::~GraphicsMonitor() = default;
GraphicsReading GraphicsMonitor::update(bool playing) {
    std::lock_guard lock(impl_->mutex);
    if (playing != impl_->active) {
        ++impl_->epoch;
        impl_->active = playing;
    }
    if (playing) {
        ++impl_->frames;
        impl_->cpu = thread_ms();
    }
    return impl_->reading;
}
} // namespace birch
