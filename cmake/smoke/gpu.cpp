#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <cstdio>
int main(int, char **) {
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
        return 1;
    }
#if defined(__APPLE__)
    auto *gpu = SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_MSL, false, "metal");
#else
    auto *gpu = SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_SPIRV, false, "vulkan");
#endif
    if (!gpu) {
        std::fprintf(stderr, "GPU: %s\n", SDL_GetError());
        return 2;
    }
    SDL_GPUTextureCreateInfo ti{};
    ti.type = SDL_GPU_TEXTURETYPE_2D;
    ti.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    ti.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
    ti.width = 4;
    ti.height = 4;
    ti.layer_count_or_depth = 1;
    ti.num_levels = 1;
    auto *texture = SDL_CreateGPUTexture(gpu, &ti);
    SDL_GPUTransferBufferCreateInfo bi{};
    bi.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
    bi.size = 64;
    auto *transfer = SDL_CreateGPUTransferBuffer(gpu, &bi);
    if (!texture || !transfer) {
        std::fprintf(stderr, "resources: %s\n", SDL_GetError());
        return 3;
    }
    auto *commands = SDL_AcquireGPUCommandBuffer(gpu);
    SDL_GPUColorTargetInfo ct{};
    ct.texture = texture;
    ct.clear_color = {0.2f, 0.4f, 0.6f, 1.0f};
    ct.load_op = SDL_GPU_LOADOP_CLEAR;
    ct.store_op = SDL_GPU_STOREOP_STORE;
    auto *render = SDL_BeginGPURenderPass(commands, &ct, 1, nullptr);
    SDL_EndGPURenderPass(render);
    auto *copy = SDL_BeginGPUCopyPass(commands);
    SDL_GPUTextureRegion region{};
    region.texture = texture;
    region.w = 4;
    region.h = 4;
    region.d = 1;
    SDL_GPUTextureTransferInfo dest{};
    dest.transfer_buffer = transfer;
    dest.pixels_per_row = 4;
    dest.rows_per_layer = 4;
    SDL_DownloadFromGPUTexture(copy, &region, &dest);
    SDL_EndGPUCopyPass(copy);
    auto *fence = SDL_SubmitGPUCommandBufferAndAcquireFence(commands);
    if (!fence || !SDL_WaitForGPUFences(gpu, true, &fence, 1)) {
        std::fprintf(stderr, "wait: %s\n", SDL_GetError());
        return 4;
    }
    auto *pixels = static_cast<unsigned char *>(SDL_MapGPUTransferBuffer(gpu, transfer, false));
    if (!pixels)
        return 5;
    bool valid = true;
    for (int i = 0; i < 16; i++)
        valid = valid && pixels[i * 4] == 51 && pixels[i * 4 + 1] == 102 &&
                pixels[i * 4 + 2] == 153 && pixels[i * 4 + 3] == 255;
    std::printf("SDL_GPU %s offscreen texture readback: %u,%u,%u,%u; %s\n",
                SDL_GetGPUDeviceDriver(gpu), pixels[0], pixels[1], pixels[2], pixels[3],
                valid ? "PASS" : "FAIL");
    SDL_UnmapGPUTransferBuffer(gpu, transfer);
    SDL_ReleaseGPUFence(gpu, fence);
    SDL_ReleaseGPUTransferBuffer(gpu, transfer);
    SDL_ReleaseGPUTexture(gpu, texture);
    SDL_DestroyGPUDevice(gpu);
    SDL_Quit();
    return valid ? 0 : 6;
}
