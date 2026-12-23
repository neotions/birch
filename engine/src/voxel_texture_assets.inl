// Native voxel texture array. A transparent texel (including all of slot zero)
// is a shader signal to keep the existing vertex tint and material behavior.
#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <span>
#include <vector>

// Keep the third-party implementation local to this translation unit. Decode
// only PNG, and bound its allocation paths as well as the input and dimensions.
#if defined(_MSC_VER)
#pragma warning(push, 0)
#elif defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wconversion"
#pragma GCC diagnostic ignored "-Wsign-conversion"
#pragma GCC diagnostic ignored "-Wshadow"
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wunused-but-set-variable"
#endif
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#define STBI_MAX_DIMENSIONS 4096
static thread_local std::size_t pngAllocationLimit=65536U;
#define STBI_MALLOC(bytes) ((bytes) <= pngAllocationLimit ? std::malloc(bytes) : nullptr)
#define STBI_REALLOC_SIZED(ptr, oldSize, newSize) ((newSize) <= pngAllocationLimit ? std::realloc(ptr, newSize) : nullptr)
#define STBI_FREE(ptr) std::free(ptr)
#include "../../third_party/stb_image.h"
#undef STBI_FREE
#undef STBI_REALLOC_SIZED
#undef STBI_MALLOC
#undef STBI_MAX_DIMENSIONS
#undef STBI_NO_STDIO
#undef STBI_ONLY_PNG
#undef STB_IMAGE_IMPLEMENTATION
#undef STB_IMAGE_STATIC
#undef STBIDEF
#if defined(_MSC_VER)
#pragma warning(pop)
#elif defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic pop
#endif

namespace birch {
namespace {
constexpr Uint32 voxelTileEdge = 16;
constexpr Uint32 voxelTileMips = 5;
constexpr Uint32 voxelTextureMaxLayers = 256;
constexpr std::size_t voxelPngMaxBytes = 64 * 1024;
// Also satisfies the stricter Direct3D/WebGPU transfer layout. This staging
// memory is discarded after upload; the resident texture stays tightly packed.
constexpr Uint32 voxelUploadRowBytes = 256;
constexpr Uint32 voxelUploadOffsetAlignment = 512;
constexpr Uint32 voxelRgbaBytes = 4;
using VoxelTile = std::array<Uint8, voxelTileEdge * voxelTileEdge * voxelRgbaBytes>;

Uint32 voxel_png_u32(const Uint8 *bytes) {
    return (Uint32{bytes[0]} << 24U) | (Uint32{bytes[1]} << 16U) |
           (Uint32{bytes[2]} << 8U) | Uint32{bytes[3]};
}

bool valid_voxel_png_container(std::span<const Uint8> blob, Uint32 w=voxelTileEdge, Uint32 h=voxelTileEdge) {
    constexpr std::array<Uint8, 8> magic{137, 80, 78, 71, 13, 10, 26, 10};
    if (blob.size() < 33 || !std::equal(magic.begin(), magic.end(), blob.begin()) ||
        voxel_png_u32(blob.data() + 8) != 13 ||
        std::memcmp(blob.data() + 12, "IHDR", 4) != 0 ||
        voxel_png_u32(blob.data() + 16) != w ||
        voxel_png_u32(blob.data() + 20) != h)
        return false;
    // stb checks the image, but explicitly doesn't enforce PNG's chunk CRCs.
    // Reject truncated/corrupt tiles instead of rendering partially damaged art.
    for (std::size_t offset = magic.size(); blob.size() - offset >= 12;) {
        const auto *chunk = blob.data() + offset;
        const std::size_t size = voxel_png_u32(chunk);
        if (size > blob.size() - offset - 12 ||
            SDL_crc32(0, chunk + 4, size + 4) != voxel_png_u32(chunk + 8 + size))
            return false;
        offset += size + 12;
        if (std::memcmp(chunk + 4, "IEND", 4) == 0)
            return size == 0 && offset == blob.size();
    }
    return false;
}

bool decode_voxel_tile(const std::filesystem::path &file, VoxelTile &tile, bool detail) {
    if (file.empty())
        return false;
    std::ifstream input(file, std::ios::binary | std::ios::ate);
    const auto length = input.tellg();
    if (length <= 0 || length > static_cast<std::streamoff>(voxelPngMaxBytes))
        return false;
    std::vector<Uint8> blob(static_cast<std::size_t>(length));
    if (!input.seekg(0).read(reinterpret_cast<char *>(blob.data()), static_cast<std::streamsize>(blob.size())) ||
        !valid_voxel_png_container(blob))
        return false;
    int w = 0, h = 0;
    // Decode to 16 bits so an almost opaque 16-bit tile isn't accidentally
    // accepted after its alpha has been rounded to opaque.
    const std::unique_ptr<stbi_us, decltype(&stbi_image_free)> pixels(
        stbi_load_16_from_memory(blob.data(), static_cast<int>(blob.size()), &w, &h, nullptr, STBI_rgb_alpha),
        stbi_image_free);
    if (!pixels || w != static_cast<int>(voxelTileEdge) || h != static_cast<int>(voxelTileEdge))
        return false;
    for (std::size_t i = 3; i < tile.size(); i += voxelRgbaBytes)
        if (!detail && pixels.get()[i] != 65535U)
            return false;
    for (std::size_t i = 0; i < tile.size(); ++i)
        tile[i] = static_cast<Uint8>((unsigned{pixels.get()[i]} + 128U) / 257U);
    return true;
}

Uint32 voxel_mip_upload_bytes(Uint32 mip) {
    const auto bytes = (voxelTileEdge >> mip) * voxelUploadRowBytes;
    return (bytes + voxelUploadOffsetAlignment - 1) & ~(voxelUploadOffsetAlignment - 1);
}

void stage_voxel_tile(Uint8 *dest, const VoxelTile &tile, const std::array<float, 256> &linear) {
    // Downsample in linear light, weighting RGB by coverage so transparent
    // texels cannot bleed color into a distant edge. Store straight alpha
    // because scene.frag applies coverage when mixing with the vertex tint.
    for (Uint32 y = 0; y < voxelTileEdge; ++y)
        std::memcpy(dest + y * voxelUploadRowBytes, tile.data() + y * voxelTileEdge * voxelRgbaBytes,
                    voxelTileEdge * voxelRgbaBytes);
    dest += voxel_mip_upload_bytes(0);
    for (Uint32 mip = 1; mip < voxelTileMips; ++mip) {
        const Uint32 scale = Uint32{1} << mip;
        const Uint32 edge = voxelTileEdge >> mip;
        for (Uint32 y = 0; y < edge; ++y) {
            for (Uint32 x = 0; x < edge; ++x) {
                std::array<float, 3> sum{};
                float coverage = 0;
                for (Uint32 dy = 0; dy < scale; ++dy) {
                    for (Uint32 dx = 0; dx < scale; ++dx) {
                        const auto source = ((y * scale + dy) * voxelTileEdge + x * scale + dx) * voxelRgbaBytes;
                        const float alpha = tile[source + 3] / 255.F;
                        coverage += alpha;
                        for (std::size_t c = 0; c < sum.size(); ++c)
                            sum[c] += alpha * linear[tile[source + c]];
                    }
                }
                auto *pixel = dest + y * voxelUploadRowBytes + x * voxelRgbaBytes;
                for (std::size_t c = 0; c < sum.size(); ++c) {
                    const float mean = coverage > 0.F ? sum[c] / coverage : 0.F;
                    const float encoded = mean <= 0.0031308F ? 12.92F * mean
                                                            : 1.055F * std::pow(mean, 1.F / 2.4F) - 0.055F;
                    pixel[c] = static_cast<Uint8>(std::lround(std::clamp(encoded, 0.F, 1.F) * 255.F));
                }
                pixel[3] = static_cast<Uint8>(std::lround(coverage * 255.F / static_cast<float>(scale * scale)));
            }
        }
        // Average directly from base texels: later mips don't accumulate the
        // quantization error from repeatedly encoding and decoding earlier mips.
        dest += voxel_mip_upload_bytes(mip);
    }
}

SDL_GPUTexture *load_voxel_texture_array(SDL_GPUDevice *gpu, std::span<const std::filesystem::path> files, std::size_t firstDetailLayer, float strength) {
    if (files.size() >= voxelTextureMaxLayers) {
        SDL_SetError("A voxel texture array supports at most %u tiles", voxelTextureMaxLayers - 1);
        return nullptr;
    }
    const auto layers = static_cast<Uint32>(files.size()) + 1;
    Uint32 layerStride = 0;
    for (Uint32 mip = 0; mip < voxelTileMips; ++mip)
        layerStride += voxel_mip_upload_bytes(mip);
    std::vector<Uint8> ready(static_cast<std::size_t>(layers) * layerStride, 0);
    std::array<float, 256> linear{};
    for (std::size_t i = 0; i < linear.size(); ++i) {
        const float s = static_cast<float>(i) / 255.F;
        linear[i] = s <= 0.04045F ? s / 12.92F : std::pow((s + 0.055F) / 1.055F, 2.4F);
    }
    for (std::size_t i = 0; i < files.size(); ++i) {
        VoxelTile tile;
        const bool detail=firstDetailLayer && i+1>=firstDetailLayer;
        const bool valid=decode_voxel_tile(files[i],tile,detail);
        if (valid && detail && strength<1.F)
            for(std::size_t n=3;n<tile.size();n+=4)
                tile[n]=static_cast<Uint8>(std::lround(tile[n]*strength));
        if (valid)
            stage_voxel_tile(ready.data() + (i + 1) * layerStride, tile, linear);
    }
    SDL_GPUTextureCreateInfo info{};
    info.type = SDL_GPU_TEXTURETYPE_2D_ARRAY;
    info.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM_SRGB;
    info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
    info.width = info.height = voxelTileEdge;
    info.layer_count_or_depth = layers;
    info.num_levels = voxelTileMips;
    info.sample_count = SDL_GPU_SAMPLECOUNT_1;
    auto *texture = SDL_CreateGPUTexture(gpu, &info);
    if (!texture)
        return nullptr;
    const SDL_GPUTransferBufferCreateInfo transferInfo{SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, layers * layerStride, 0};
    auto *transfer = SDL_CreateGPUTransferBuffer(gpu, &transferInfo);
    const auto discard = [&]() -> SDL_GPUTexture * {
        if (transfer)
            SDL_ReleaseGPUTransferBuffer(gpu, transfer);
        SDL_ReleaseGPUTexture(gpu, texture);
        return nullptr;
    };
    if (!transfer)
        return discard();
    auto *mapped = SDL_MapGPUTransferBuffer(gpu, transfer, false);
    if (!mapped)
        return discard();
    std::memcpy(mapped, ready.data(), ready.size());
    SDL_UnmapGPUTransferBuffer(gpu, transfer);

    auto *cmd = SDL_AcquireGPUCommandBuffer(gpu);
    if (!cmd)
        return discard();
    auto *pass = SDL_BeginGPUCopyPass(cmd);
    if (!pass) {
        SDL_CancelGPUCommandBuffer(cmd);
        return discard();
    }
    for (Uint32 layer = 0; layer < layers; ++layer) {
        auto offset = layer * layerStride;
        for (Uint32 mip = 0; mip < voxelTileMips; ++mip) {
            const auto edge = voxelTileEdge >> mip;
            const SDL_GPUTextureTransferInfo source{transfer, offset, voxelUploadRowBytes / voxelRgbaBytes, edge};
            const SDL_GPUTextureRegion region{texture, mip, layer, 0, 0, 0, edge, edge, 1};
            SDL_UploadToGPUTexture(pass, &source, &region, false);
            offset += voxel_mip_upload_bytes(mip);
        }
    }
    SDL_EndGPUCopyPass(pass);
    if (!SDL_SubmitGPUCommandBuffer(cmd))
        return discard();
    SDL_ReleaseGPUTransferBuffer(gpu, transfer);
    return texture;
}
} // namespace
} // namespace birch