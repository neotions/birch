#include "birch/video_memory.hpp"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <dxgi1_4.h>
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

} // namespace birch
