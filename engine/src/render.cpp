#include "birch/render.hpp"
#include "birch/path.hpp"
#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <unordered_map>
namespace birch {
namespace {
constexpr float pi = 3.14159265358979323846F;
using Matrix = std::array<float, 16>;
// Matches GLSL std140 Frame and MSL Frame in engine/shaders. Both backends use
// one vertex uniform buffer at slot 0 and a column-major matrix.
struct alignas(16) FrameUniforms {
    Matrix vp;
    std::array<float, 4> eye, params;
};
static_assert(sizeof(FrameUniforms) == 96);
static_assert(offsetof(FrameUniforms, eye) == 64);
static_assert(offsetof(FrameUniforms, params) == 80);
static_assert(sizeof(DrawVertex) == 40);
static_assert(offsetof(DrawVertex, normal) == 12);
static_assert(offsetof(DrawVertex, color) == 24);

struct ShaderBackend {
    const char *driver;
    SDL_GPUShaderFormat format;
    const char *vertexFile, *fragmentFile;
    const char *vertexEntry, *fragmentEntry;
};
#if defined(SDL_PLATFORM_MACOS)
// SDL compiles the shipped MSL source with Metal at runtime; no Vulkan loader,
// MoltenVK, external shader translator or developer tools are needed to play.
constexpr ShaderBackend nativeBackend{"metal",       SDL_GPU_SHADERFORMAT_MSL, "scene.metal",
                                      "scene.metal", "birch_vertex",           "birch_fragment"};
#else
// Windows and Linux intentionally use Vulkan. Advertising DXIL/DXBC here would
// allow SDL to select D3D12, for which Birch does not ship shader artifacts.
constexpr ShaderBackend nativeBackend{
    "vulkan", SDL_GPU_SHADERFORMAT_SPIRV, "scene.vert.spv", "scene.frag.spv", "main", "main"};
#endif
Matrix multiply(const Matrix &a, const Matrix &b) {
    Matrix c{};
    for (int col = 0; col < 4; ++col)
        for (int row = 0; row < 4; ++row)
            for (int k = 0; k < 4; ++k)
                c[col * 4 + row] += a[k * 4 + row] * b[col * 4 + k];
    return c;
}
Matrix viewProjection(const CameraView &c, float aspect) {
    // SDL GPU uses left-handed clip space: +Y up and depth 0..1. SDL applies
    // Vulkan's viewport Y inversion itself, so neither shader needs a Y flip.
    const Vec3 f = normalized(c.target - c.eye), r = normalized(cross(Vec3{0, 1, 0}, f)),
               u = cross(f, r);
    const Matrix v = {r.x,
                      u.x,
                      f.x,
                      0,
                      r.y,
                      u.y,
                      f.y,
                      0,
                      r.z,
                      u.z,
                      f.z,
                      0,
                      -dot(r, c.eye),
                      -dot(u, c.eye),
                      -dot(f, c.eye),
                      1};
    const float s = 1 / std::tan(c.fov_deg * pi / 360), near = .07F, far = 450;
    Matrix p{};
    p[0] = s / aspect;
    p[5] = s;
    p[10] = far / (far - near);
    p[11] = 1;
    p[14] = -near * far / (far - near);
    return multiply(p, v);
}
Matrix ortho(float w, float h) {
    return {2 / w, 0, 0, 0, 0, -2 / h, 0, 0, 0, 0, 1, 0, -1, 1, 0, 1};
}
[[noreturn]] void fail(const char *context) {
    throw std::runtime_error(std::string("BIRCH_GPU: ") + context + ": " + SDL_GetError());
}
std::vector<unsigned char> bytes(const std::filesystem::path &p) {
    std::ifstream f(p, std::ios::binary);
    if (!f)
        throw std::runtime_error("BIRCH_ASSET: cannot read shader " + path_to_utf8(p));
    return {std::istreambuf_iterator<char>(f), {}};
}
// Original compact 5x7 raster alphabet, included as original Birch project code.
std::array<unsigned char, 7> glyph(char c) {
    static const std::unordered_map<char, std::array<unsigned char, 7>> g = {
        {'A', {14, 17, 17, 31, 17, 17, 17}}, {'B', {30, 17, 17, 30, 17, 17, 30}},
        {'C', {14, 17, 16, 16, 16, 17, 14}}, {'D', {30, 17, 17, 17, 17, 17, 30}},
        {'E', {31, 16, 16, 30, 16, 16, 31}}, {'F', {31, 16, 16, 30, 16, 16, 16}},
        {'G', {14, 17, 16, 23, 17, 17, 15}}, {'H', {17, 17, 17, 31, 17, 17, 17}},
        {'I', {31, 4, 4, 4, 4, 4, 31}},      {'J', {7, 2, 2, 2, 18, 18, 12}},
        {'K', {17, 18, 20, 24, 20, 18, 17}}, {'L', {16, 16, 16, 16, 16, 16, 31}},
        {'M', {17, 27, 21, 21, 17, 17, 17}}, {'N', {17, 25, 25, 21, 19, 19, 17}},
        {'O', {14, 17, 17, 17, 17, 17, 14}}, {'P', {30, 17, 17, 30, 16, 16, 16}},
        {'Q', {14, 17, 17, 17, 21, 18, 13}}, {'R', {30, 17, 17, 30, 20, 18, 17}},
        {'S', {15, 16, 16, 14, 1, 1, 30}},   {'T', {31, 4, 4, 4, 4, 4, 4}},
        {'U', {17, 17, 17, 17, 17, 17, 14}}, {'V', {17, 17, 17, 17, 17, 10, 4}},
        {'W', {17, 17, 17, 21, 21, 21, 10}}, {'X', {17, 17, 10, 4, 10, 17, 17}},
        {'Y', {17, 17, 10, 4, 4, 4, 4}},     {'Z', {31, 1, 2, 4, 8, 16, 31}},
        {'0', {14, 17, 19, 21, 25, 17, 14}}, {'1', {4, 12, 4, 4, 4, 4, 14}},
        {'2', {14, 17, 1, 2, 4, 8, 31}},     {'3', {30, 1, 1, 14, 1, 1, 30}},
        {'4', {2, 6, 10, 18, 31, 2, 2}},     {'5', {31, 16, 16, 30, 1, 1, 30}},
        {'6', {14, 16, 16, 30, 17, 17, 14}}, {'7', {31, 1, 2, 4, 8, 8, 8}},
        {'8', {14, 17, 17, 14, 17, 17, 14}}, {'9', {14, 17, 17, 15, 1, 1, 14}},
        {'.', {0, 0, 0, 0, 0, 6, 6}},        {':', {0, 6, 6, 0, 6, 6, 0}},
        {'-', {0, 0, 0, 31, 0, 0, 0}},       {'/', {1, 2, 2, 4, 8, 8, 16}},
        {'|', {4, 4, 4, 4, 4, 4, 4}},        {'+', {0, 4, 4, 31, 4, 4, 0}},
        {'!', {4, 4, 4, 4, 4, 0, 4}},        {'?', {14, 17, 1, 2, 4, 0, 4}},
        {'(', {2, 4, 8, 8, 8, 4, 2}},        {')', {8, 4, 2, 2, 2, 4, 8}}};
    auto it = g.find(static_cast<char>(std::toupper(static_cast<unsigned char>(c))));
    return it == g.end() ? std::array<unsigned char, 7>{} : it->second;
}
} // namespace
void DrawList::box(Vec3 p, Vec3 s, Color c) {
    const Vec3 v[] = {p,
                      p + Vec3{s.x, 0, 0},
                      p + Vec3{s.x, s.y, 0},
                      p + Vec3{0, s.y, 0},
                      p + Vec3{0, 0, s.z},
                      p + Vec3{s.x, 0, s.z},
                      p + s,
                      p + Vec3{0, s.y, s.z}};
    constexpr int faces[6][4] = {{0, 3, 2, 1}, {5, 6, 7, 4}, {4, 7, 3, 0},
                                 {1, 2, 6, 5}, {3, 7, 6, 2}, {4, 0, 1, 5}};
    const Vec3 norms[] = {{0, 0, -1}, {0, 0, 1}, {-1, 0, 0}, {1, 0, 0}, {0, 1, 0}, {0, -1, 0}};
    for (int f = 0; f < 6; ++f)
        for (int i : {0, 1, 2, 0, 2, 3})
            vertices.push_back({v[faces[f][i]], norms[f], c});
}
void DrawList::ring(Vec3 center, float radius, float thick, Color c, bool vertical) {
    for (int i = 0; i < 36; ++i) {
        float a = float(i) * pi / 18;
        Vec3 q = vertical ? Vec3{std::cos(a) * radius, std::sin(a) * radius, 0}
                          : Vec3{std::cos(a) * radius, 0, std::sin(a) * radius};
        box(center + q - Vec3{thick, thick, thick} * .5F, {thick, thick, thick}, c);
    }
}
void DrawList::rect(float x, float y, float w, float h, Color c) {
    const Vec3 p[] = {{x, y, 0}, {x + w, y, 0}, {x + w, y + h, 0}, {x, y + h, 0}};
    for (int i : {0, 1, 2, 0, 2, 3})
        vertices.push_back({p[i], {0, 0, 1}, c});
}
void DrawList::text(float x, float y, const std::string &t, float scale, Color c) {
    float origin = x;
    for (char ch : t) {
        if (ch == '\n') {
            y += 9 * scale;
            x = origin;
            continue;
        }
        auto g = glyph(ch);
        for (int row = 0; row < 7; ++row)
            for (int col = 0; col < 5; ++col)
                if (g[row] & (1 << (4 - col)))
                    rect(x + float(col) * scale, y + float(row) * scale, scale, scale, c);
        x += 6 * scale;
    }
}
struct Renderer::Impl {
    SDL_Window *window = nullptr;
    SDL_GPUDevice *gpu = nullptr;
    SDL_GPUGraphicsPipeline *worldPipeline = nullptr, *uiPipeline = nullptr;
    SDL_GPUBuffer *terrain = nullptr, *dynamic = nullptr;
    SDL_GPUTransferBuffer *transfer = nullptr;
    SDL_GPUTexture *color = nullptr, *depth = nullptr;
    int w = 0, h = 0;
    Uint32 terrainCount = 0, capacity = 0;
    struct Range {
        Uint32 first, count;
        Vec3 center;
        float halfSize;
    };
    std::vector<Range> ranges;
    ~Impl() {
        if (gpu) {
            SDL_WaitForGPUIdle(gpu);
            if (terrain)
                SDL_ReleaseGPUBuffer(gpu, terrain);
            if (dynamic)
                SDL_ReleaseGPUBuffer(gpu, dynamic);
            if (transfer)
                SDL_ReleaseGPUTransferBuffer(gpu, transfer);
            if (color)
                SDL_ReleaseGPUTexture(gpu, color);
            if (depth)
                SDL_ReleaseGPUTexture(gpu, depth);
            if (worldPipeline)
                SDL_ReleaseGPUGraphicsPipeline(gpu, worldPipeline);
            if (uiPipeline)
                SDL_ReleaseGPUGraphicsPipeline(gpu, uiPipeline);
            if (window)
                SDL_ReleaseWindowFromGPUDevice(gpu, window);
            SDL_DestroyGPUDevice(gpu);
        }
        if (window)
            SDL_DestroyWindow(window);
        SDL_Quit();
    }
    SDL_GPUShader *shader(const std::filesystem::path &p, SDL_GPUShaderStage stage,
                          const char *entrypoint) {
        auto b = bytes(p);
        if (b.empty())
            throw std::runtime_error("BIRCH_ASSET: empty shader " + path_to_utf8(p));
        SDL_GPUShaderCreateInfo s{};
        s.code_size = b.size();
        s.code = b.data();
        s.entrypoint = entrypoint;
        s.format = nativeBackend.format;
        s.stage = stage;
        s.num_uniform_buffers = stage == SDL_GPU_SHADERSTAGE_VERTEX ? 1 : 0;
        auto *out = SDL_CreateGPUShader(gpu, &s);
        if (!out)
            fail("shader creation");
        return out;
    }
    SDL_GPUGraphicsPipeline *pipeline(SDL_GPUShader *vs, SDL_GPUShader *fs, bool ui) {
        SDL_GPUVertexBufferDescription vb{0, sizeof(DrawVertex), SDL_GPU_VERTEXINPUTRATE_VERTEX, 0};
        SDL_GPUVertexAttribute attrs[] = {
            {0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, offsetof(DrawVertex, position)},
            {1, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, offsetof(DrawVertex, normal)},
            {2, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, offsetof(DrawVertex, color)}};
        SDL_GPUColorTargetDescription ct{};
        ct.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
        ct.blend_state.enable_blend = true;
        ct.blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
        ct.blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
        ct.blend_state.color_blend_op = SDL_GPU_BLENDOP_ADD;
        ct.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
        ct.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
        ct.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
        SDL_GPUGraphicsPipelineCreateInfo info{};
        info.vertex_shader = vs;
        info.fragment_shader = fs;
        info.vertex_input_state = {&vb, 1, attrs, 3};
        info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
        info.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
        // Keep world and HUD triangles two-sided. SDL normalizes winding across
        // its backends; do not reverse indices just for Metal or Vulkan.
        info.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
        info.rasterizer_state.front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE;
        info.rasterizer_state.enable_depth_clip = true;
        info.multisample_state.sample_count = SDL_GPU_SAMPLECOUNT_1;
        info.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS;
        info.depth_stencil_state.enable_depth_test = !ui;
        info.depth_stencil_state.enable_depth_write = !ui;
        info.target_info = {&ct, 1, SDL_GPU_TEXTUREFORMAT_D32_FLOAT, true, 0, 0, 0};
        auto *p = SDL_CreateGPUGraphicsPipeline(gpu, &info);
        if (!p)
            fail("pipeline creation");
        return p;
    }
    void targets(int width, int height) {
        if (width == w && height == h)
            return;
        if (color)
            SDL_ReleaseGPUTexture(gpu, color);
        if (depth)
            SDL_ReleaseGPUTexture(gpu, depth);
        w = width;
        h = height;
        SDL_GPUTextureCreateInfo t{};
        t.type = SDL_GPU_TEXTURETYPE_2D;
        t.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
        t.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
        t.width = Uint32(w);
        t.height = Uint32(h);
        t.layer_count_or_depth = 1;
        t.num_levels = 1;
        t.sample_count = SDL_GPU_SAMPLECOUNT_1;
        color = SDL_CreateGPUTexture(gpu, &t);
        t.format = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
        t.usage = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET;
        depth = SDL_CreateGPUTexture(gpu, &t);
        if (!color || !depth)
            fail("render target creation");
    }
    void ensure(Uint32 size) {
        if (size <= capacity)
            return;
        SDL_WaitForGPUIdle(gpu);
        if (dynamic)
            SDL_ReleaseGPUBuffer(gpu, dynamic);
        if (transfer)
            SDL_ReleaseGPUTransferBuffer(gpu, transfer);
        capacity = std::max<Uint32>(size, 1024 * 1024);
        SDL_GPUBufferCreateInfo b{SDL_GPU_BUFFERUSAGE_VERTEX, capacity, 0};
        dynamic = SDL_CreateGPUBuffer(gpu, &b);
        SDL_GPUTransferBufferCreateInfo t{SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, capacity, 0};
        transfer = SDL_CreateGPUTransferBuffer(gpu, &t);
        if (!dynamic || !transfer)
            fail("dynamic buffer allocation");
    }
};
Renderer::Renderer(const std::string &title, const std::filesystem::path &shaders, int width,
                   int height)
    : impl_(std::make_unique<Impl>()) {
    auto &i = *impl_;
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD))
        fail("SDL initialization");
    const bool offscreen = std::string(SDL_GetCurrentVideoDriver()) == "offscreen";
    if (!offscreen) {
        i.window = SDL_CreateWindow(title.c_str(), width, height, SDL_WINDOW_RESIZABLE);
        if (!i.window)
            fail("window creation");
    }
    i.gpu = SDL_CreateGPUDevice(nativeBackend.format, false, nativeBackend.driver);
    if (!i.gpu)
        fail((std::string(nativeBackend.driver) + " device creation").c_str());
    if ((SDL_GetGPUShaderFormats(i.gpu) & nativeBackend.format) == 0)
        throw std::runtime_error("BIRCH_GPU: selected driver cannot load the shipped shaders");
    if (i.window) {
        if (!SDL_ClaimWindowForGPUDevice(i.gpu, i.window))
            fail("window GPU claim");
        SDL_SetGPUSwapchainParameters(i.gpu, i.window, SDL_GPU_SWAPCHAINCOMPOSITION_SDR,
                                      SDL_GPU_PRESENTMODE_VSYNC);
    }
    auto *v = i.shader(shaders / nativeBackend.vertexFile, SDL_GPU_SHADERSTAGE_VERTEX,
                       nativeBackend.vertexEntry);
    SDL_GPUShader *f = nullptr;
    try {
        f = i.shader(shaders / nativeBackend.fragmentFile, SDL_GPU_SHADERSTAGE_FRAGMENT,
                     nativeBackend.fragmentEntry);
        i.worldPipeline = i.pipeline(v, f, false);
        i.uiPipeline = i.pipeline(v, f, true);
    } catch (...) {
        SDL_ReleaseGPUShader(i.gpu, v);
        if (f)
            SDL_ReleaseGPUShader(i.gpu, f);
        throw;
    }
    SDL_ReleaseGPUShader(i.gpu, v);
    SDL_ReleaseGPUShader(i.gpu, f);
    i.targets(width, height);
}
Renderer::~Renderer() = default;
SDL_Window *Renderer::window() const noexcept {
    return impl_->window;
}
int Renderer::width() const noexcept {
    return impl_->w;
}
int Renderer::height() const noexcept {
    return impl_->h;
}
std::size_t Renderer::triangles() const noexcept {
    return impl_->terrainCount / 3;
}
const char *Renderer::driver() const noexcept {
    return SDL_GetGPUDeviceDriver(impl_->gpu);
}
void Renderer::set_world(const World &world) {
    auto &i = *impl_;
    std::vector<DrawVertex> vertices;
    std::vector<Impl::Range> ranges;
    const float half = 8.0F * world.voxelSize();
    for (const auto &[key, mesh] : world.meshes()) {
        (void)key;
        const Uint32 first = Uint32(vertices.size());
        for (auto index : mesh.indices) {
            const auto &v = mesh.vertices.at(index);
            vertices.push_back({v.position + mesh.origin, v.normal, v.color});
        }
        ranges.push_back(
            {first, Uint32(vertices.size()) - first, mesh.origin + Vec3{half, half, half}, half});
    }
    if (vertices.empty())
        throw std::runtime_error("BIRCH_WORLD: render mesh is empty");
    if (vertices.size() > std::numeric_limits<Uint32>::max() / sizeof(DrawVertex))
        throw std::runtime_error("BIRCH_BUDGET: terrain GPU buffer exceeds supported size");
    const Uint32 size = Uint32(vertices.size() * sizeof(DrawVertex));
    SDL_GPUBufferCreateInfo b{SDL_GPU_BUFFERUSAGE_VERTEX, size, 0};
    SDL_GPUBuffer *candidate = nullptr;
    SDL_GPUTransferBuffer *transfer = nullptr;
    SDL_GPUCommandBuffer *command = nullptr;
    try {
        candidate = SDL_CreateGPUBuffer(i.gpu, &b);
        SDL_GPUTransferBufferCreateInfo t{SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, size, 0};
        transfer = SDL_CreateGPUTransferBuffer(i.gpu, &t);
        if (!candidate || !transfer)
            fail("terrain buffer allocation");
        void *data = SDL_MapGPUTransferBuffer(i.gpu, transfer, false);
        if (!data)
            fail("terrain buffer map");
        std::memcpy(data, vertices.data(), size);
        SDL_UnmapGPUTransferBuffer(i.gpu, transfer);
        command = SDL_AcquireGPUCommandBuffer(i.gpu);
        if (!command)
            fail("terrain command buffer");
        auto *pass = SDL_BeginGPUCopyPass(command);
        if (!pass)
            fail("terrain copy pass");
        SDL_GPUTransferBufferLocation from{transfer, 0};
        SDL_GPUBufferRegion to{candidate, 0, size};
        SDL_UploadToGPUBuffer(pass, &from, &to, false);
        SDL_EndGPUCopyPass(pass);
        const bool submitted = SDL_SubmitGPUCommandBuffer(command);
        command = nullptr;
        if (!submitted)
            fail("terrain upload");
        // Synchronous version adoption is intentional for the first bounded course.
        // The previous terrain and ranges remain intact if preparation fails.
        if (!SDL_WaitForGPUIdle(i.gpu))
            fail("terrain upload completion");
    } catch (...) {
        if (command)
            SDL_CancelGPUCommandBuffer(command);
        if (candidate)
            SDL_ReleaseGPUBuffer(i.gpu, candidate);
        if (transfer)
            SDL_ReleaseGPUTransferBuffer(i.gpu, transfer);
        throw;
    }
    if (i.terrain)
        SDL_ReleaseGPUBuffer(i.gpu, i.terrain);
    SDL_ReleaseGPUTransferBuffer(i.gpu, transfer);
    i.terrain = candidate;
    i.ranges.swap(ranges);
    i.terrainCount = Uint32(vertices.size());
}
void Renderer::draw(const CameraView &camera, const DrawList &scene, const DrawList &ui) {
    auto &i = *impl_;
    const auto count = scene.vertices.size() + ui.vertices.size() + 6;
    if (count > 1000000)
        throw std::runtime_error("BIRCH_BUDGET: frame geometry exceeds one million vertices");
    i.ensure(Uint32(std::max<std::size_t>(count, 1) * sizeof(DrawVertex)));
    auto *cmd = SDL_AcquireGPUCommandBuffer(i.gpu);
    if (!cmd)
        fail("command buffer");
    SDL_GPUTexture *swap = nullptr;
    Uint32 sw = Uint32(i.w), sh = Uint32(i.h);
    if (i.window) {
        if (!SDL_WaitAndAcquireGPUSwapchainTexture(cmd, i.window, &swap, &sw, &sh))
            fail("swapchain acquisition");
        if (!swap) {
            SDL_SubmitGPUCommandBuffer(cmd);
            SDL_Delay(10); // Minimized windows must not busy-spin.
            return;
        }
        i.targets(int(sw), int(sh));
    }
    if (count) {
        auto *dst = static_cast<DrawVertex *>(SDL_MapGPUTransferBuffer(i.gpu, i.transfer, true));
        if (!dst)
            fail("frame buffer map");
        const Color high{.12F, .52F, .70F, 1}, low{.67F, .88F, .84F, 1};
        const std::array<DrawVertex, 6> sky = {{{{0, 0, 0}, {0, 0, 1}, high},
                                                {{float(sw), 0, 0}, {0, 0, 1}, high},
                                                {{float(sw), float(sh), 0}, {0, 0, 1}, low},
                                                {{0, 0, 0}, {0, 0, 1}, high},
                                                {{float(sw), float(sh), 0}, {0, 0, 1}, low},
                                                {{0, float(sh), 0}, {0, 0, 1}, low}}};
        std::copy(sky.begin(), sky.end(), dst);
        std::copy(scene.vertices.begin(), scene.vertices.end(), dst + 6);
        std::copy(ui.vertices.begin(), ui.vertices.end(), dst + scene.vertices.size() + 6);
        SDL_UnmapGPUTransferBuffer(i.gpu, i.transfer);
        auto *cp = SDL_BeginGPUCopyPass(cmd);
        SDL_GPUTransferBufferLocation from{i.transfer, 0};
        SDL_GPUBufferRegion to{i.dynamic, 0, Uint32(count * sizeof(DrawVertex))};
        SDL_UploadToGPUBuffer(cp, &from, &to, true);
        SDL_EndGPUCopyPass(cp);
    }
    SDL_GPUColorTargetInfo color{};
    color.texture = i.color;
    color.clear_color = {.40F, .77F, .81F, 1};
    color.load_op = SDL_GPU_LOADOP_CLEAR;
    color.store_op = SDL_GPU_STOREOP_STORE;
    color.cycle = true;
    SDL_GPUDepthStencilTargetInfo depth{};
    depth.texture = i.depth;
    depth.clear_depth = 1;
    depth.load_op = SDL_GPU_LOADOP_CLEAR;
    depth.store_op = SDL_GPU_STOREOP_DONT_CARE;
    depth.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
    depth.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
    depth.cycle = true;
    auto *pass = SDL_BeginGPURenderPass(cmd, &color, 1, &depth);
    if (!pass)
        fail("render pass");
    FrameUniforms uniform{viewProjection(camera, float(sw) / float(sh)),
                          {camera.eye.x, camera.eye.y, camera.eye.z, 1},
                          {0, 0, 0, 0}};
    const Matrix worldVP = uniform.vp;
    uniform.vp = ortho(float(sw), float(sh));
    uniform.params[0] = 1;
    SDL_PushGPUVertexUniformData(cmd, 0, &uniform, sizeof(uniform));
    SDL_BindGPUGraphicsPipeline(pass, i.uiPipeline);
    SDL_GPUBufferBinding background{i.dynamic, 0};
    SDL_BindGPUVertexBuffers(pass, 0, &background, 1);
    SDL_DrawGPUPrimitives(pass, 6, 1, 0, 0);
    uniform.vp = worldVP;
    uniform.params[0] = 0;
    SDL_PushGPUVertexUniformData(cmd, 0, &uniform, sizeof(uniform));
    SDL_BindGPUGraphicsPipeline(pass, i.worldPipeline);
    if (i.terrain) {
        SDL_GPUBufferBinding bind{i.terrain, 0};
        SDL_BindGPUVertexBuffers(pass, 0, &bind, 1);
        for (const auto &r : i.ranges) {
            bool visible = true;
            for (int plane = 0; plane < 6; ++plane) {
                const int row = plane / 2;
                const float sign = plane % 2 == 0 ? 1.0F : -1.0F;
                // SDL GPU depth is 0..w; its near plane is row Z rather than W+Z.
                std::array<float, 4> p{};
                for (int col = 0; col < 4; ++col)
                    p[col] =
                        (plane == 4 ? 0.0F : worldVP[col * 4 + 3]) + sign * worldVP[col * 4 + row];
                const float distance =
                    p[0] * r.center.x + p[1] * r.center.y + p[2] * r.center.z + p[3];
                const float radius =
                    r.halfSize * (std::abs(p[0]) + std::abs(p[1]) + std::abs(p[2]));
                if (distance < -radius) {
                    visible = false;
                    break;
                }
            }
            if (visible)
                SDL_DrawGPUPrimitives(pass, r.count, 1, r.first, 0);
        }
    }
    SDL_GPUBufferBinding dyn{i.dynamic, 0};
    SDL_BindGPUVertexBuffers(pass, 0, &dyn, 1);
    if (!scene.vertices.empty())
        SDL_DrawGPUPrimitives(pass, Uint32(scene.vertices.size()), 1, 6, 0);
    uniform.vp = ortho(float(sw), float(sh));
    uniform.params[0] = 1;
    SDL_PushGPUVertexUniformData(cmd, 0, &uniform, sizeof(uniform));
    SDL_BindGPUGraphicsPipeline(pass, i.uiPipeline);
    if (!ui.vertices.empty())
        SDL_DrawGPUPrimitives(pass, Uint32(ui.vertices.size()), 1,
                              Uint32(scene.vertices.size() + 6), 0);
    SDL_EndGPURenderPass(pass);
    if (swap) {
        SDL_GPUBlitInfo blit{};
        blit.source.texture = i.color;
        blit.source.w = sw;
        blit.source.h = sh;
        blit.destination.texture = swap;
        blit.destination.w = sw;
        blit.destination.h = sh;
        blit.load_op = SDL_GPU_LOADOP_DONT_CARE;
        blit.filter = SDL_GPU_FILTER_NEAREST;
        SDL_BlitGPUTexture(cmd, &blit);
    }
    if (!SDL_SubmitGPUCommandBuffer(cmd))
        fail("frame submission");
}
void Renderer::capture(const std::filesystem::path &file) {
    auto &i = *impl_;
    const Uint32 size = Uint32(i.w * i.h * 4);
    SDL_GPUTransferBufferCreateInfo info{SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD, size, 0};
    auto *t = SDL_CreateGPUTransferBuffer(i.gpu, &info);
    if (!t)
        fail("capture buffer");
    auto *c = SDL_AcquireGPUCommandBuffer(i.gpu);
    auto *p = SDL_BeginGPUCopyPass(c);
    SDL_GPUTextureRegion source{};
    source.texture = i.color;
    source.w = Uint32(i.w);
    source.h = Uint32(i.h);
    source.d = 1;
    SDL_GPUTextureTransferInfo dest{};
    dest.transfer_buffer = t;
    dest.pixels_per_row = Uint32(i.w);
    dest.rows_per_layer = Uint32(i.h);
    SDL_DownloadFromGPUTexture(p, &source, &dest);
    SDL_EndGPUCopyPass(p);
    auto *f = SDL_SubmitGPUCommandBufferAndAcquireFence(c);
    if (!f)
        fail("capture submission");
    SDL_WaitForGPUFences(i.gpu, true, &f, 1);
    SDL_ReleaseGPUFence(i.gpu, f);
    void *data = SDL_MapGPUTransferBuffer(i.gpu, t, false);
    if (!data)
        fail("capture map");
    auto *s = SDL_CreateSurfaceFrom(i.w, i.h, SDL_PIXELFORMAT_RGBA32, data, i.w * 4);
    if (!s || !SDL_SaveBMP(s, path_to_utf8(file).c_str()))
        fail("capture file");
    SDL_DestroySurface(s);
    SDL_UnmapGPUTransferBuffer(i.gpu, t);
    SDL_ReleaseGPUTransferBuffer(i.gpu, t);
}
} // namespace birch
