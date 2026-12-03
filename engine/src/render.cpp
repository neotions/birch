#include "birch/render.hpp"
#include "birch/distant_terrain.hpp"
#include "../assets/menu_font_atlas.hpp"
#include "birch/chunk_streamer.hpp"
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
#include <map>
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
    for (std::size_t col = 0; col < 4; ++col)
        for (std::size_t row = 0; row < 4; ++row)
            for (std::size_t k = 0; k < 4; ++k)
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
    const float s = 1 / std::tan(c.fov_deg * pi / 360), near = .07F, far = c.far_distance;
    Matrix p{};
    p[0] = s / aspect;
    p[5] = s;
    p[10] = far / (far - near);
    p[11] = 1;
    p[14] = -near * far / (far - near);
    return multiply(p, v);
}
Vec3 skyRay(const CameraView &camera, float aspect, float x, float y) {
    const auto forward = normalized(camera.target - camera.eye);
    const auto right = normalized(cross(Vec3{0, 1, 0}, forward));
    const auto up = cross(forward, right);
    const auto span = std::tan(camera.fov_deg * pi / 360);
    return forward + right * (x * span * aspect) + up * (y * span);
}
Matrix ortho(float w, float h) {
    return {2 / w, 0, 0, 0, 0, -2 / h, 0, 0, 0, 0, 1, 0, -1, 1, 0, 1};
}
using Frustum = std::array<std::array<float, 4>, 6>;

Frustum frustumPlanes(const Matrix &worldVP) {
    Frustum result{};
    for (std::size_t plane = 0; plane < result.size(); ++plane) {
        const std::size_t row = plane / 2;
        const float sign = plane % 2 == 0 ? 1.0F : -1.0F;
        // SDL GPU depth is 0..w; its near plane is row Z rather than W+Z.
        auto &p = result[plane];
        for (std::size_t col = 0; col < p.size(); ++col)
            p[col] = (plane == 4 ? 0.0F : worldVP[col * 4 + 3]) + sign * worldVP[col * 4 + row];
    }
    return result;
}

bool intersects(const Frustum &frustum, Vec3 center, float halfSize) {
    for (const auto &plane : frustum) {
        const float distance =
            plane[0] * center.x + plane[1] * center.y + plane[2] * center.z + plane[3];
        const float radius =
            halfSize * (std::abs(plane[0]) + std::abs(plane[1]) + std::abs(plane[2]));
        if (distance < -radius)
            return false;
    }
    return true;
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
        {'\'', {4, 4, 8, 0, 0, 0, 0}},       {'(', {2, 4, 8, 8, 8, 4, 2}},
        {')', {8, 4, 2, 2, 2, 4, 8}}};
    auto it = g.find(static_cast<char>(std::toupper(static_cast<unsigned char>(c))));
    return it == g.end() ? std::array<unsigned char, 7>{} : it->second;
}
} // namespace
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
namespace {
constexpr float menuFontScale(float scale) {
    return scale * (8.0F / menu_font::pixels);
}

const menu_font::Glyph *uiGlyph(unsigned char ch) {
    if ((ch & 0xc0) == 0x80)
        return nullptr; // A UTF-8 character outside the native atlas gets one '?'.
    return &menu_font::glyphs[(ch >= 32 && ch <= 126 ? ch : '?') - 32];
}
} // namespace

float DrawList::text_width(std::string_view text, float scale) const noexcept {
    float line = 0, widest = 0;
    for (const char byte : text) {
        const auto ch = static_cast<unsigned char>(byte);
        if (ch == '\n') {
            widest = std::max(widest, line);
            line = 0;
        } else if (text_style == TextStyle::legacy) {
            line += 6 * scale;
        } else if (const auto *g = uiGlyph(ch)) {
            line += g->advance * menuFontScale(scale);
        }
    }
    return std::max(widest, line);
}

void DrawList::text(float x, float y, const std::string &t, float scale, Color c) {
    if (text_style == TextStyle::modern) {
        const float px = menuFontScale(scale);
        const float origin = x;
        float baseline = y + 29 * px;
        constexpr auto u = 1.0F / menu_font::width, v = 1.0F / menu_font::height;
        for (const char byte : t) {
            const auto ch = static_cast<unsigned char>(byte);
            if (ch == '\n') {
                x = origin;
                baseline += 40 * px;
                continue;
            }
            const auto *g = uiGlyph(ch);
            if (!g)
                continue;
            if (g->width && g->height) {
                // Draw a single quad, including one transparent texel at each
                // edge; the UI pass samples coverage without changing its order.
                const float l = x + float(g->left - 1) * px;
                const float a = baseline + float(g->top - 1) * px;
                const float r = l + float(g->width + 2) * px;
                const float b = a + float(g->height + 2) * px;
                const float u0 = float(g->x - 1) * u, u1 = float(g->x + g->width + 1) * u;
                const float v0 = float(g->y - 1) * v, v1 = float(g->y + g->height + 1) * v;
                const Vec3 position[] = {{l, a, 0}, {r, a, 0}, {r, b, 0}, {l, b, 0}};
                // In the unlit 2D pass only: normal.xy is UV, -2 is the atlas tag.
                const Vec3 uv[] = {{u0, v0, -2}, {u1, v0, -2}, {u1, v1, -2}, {u0, v1, -2}};
                for (int i : {0, 1, 2, 0, 2, 3})
                    vertices.push_back({position[i], uv[i], c});
            }
            x += g->advance * px;
        }
        return;
    }
    float origin = x;
    for (char ch : t) {
        if (ch == '\n') {
            y += 9 * scale;
            x = origin;
            continue;
        }
        auto g = glyph(ch);
        for (std::size_t row = 0; row < g.size(); ++row)
            for (int col = 0; col < 5; ++col)
                if (g[row] & (1 << (4 - col)))
                    rect(x + float(col) * scale, y + float(row) * scale, scale, scale, c);
        x += 6 * scale;
    }
}
struct Renderer::Impl {
    SDL_Window *window = nullptr;
    SDL_GPUDevice *gpu = nullptr;
    SDL_GPUGraphicsPipeline *worldPipeline = nullptr, *skyPipeline = nullptr, *uiPipeline = nullptr;
    SDL_GPUSampleCount samples = SDL_GPU_SAMPLECOUNT_1;
    SDL_GPUBuffer *terrain = nullptr, *dynamic = nullptr;
    SDL_GPUTransferBuffer *transfer = nullptr;
    SDL_GPUTexture *color = nullptr, *sceneSamples = nullptr, *depth = nullptr;
    SDL_GPUTexture *fontCoverage = nullptr;
    SDL_GPUSampler *fontSampler = nullptr;
    int w = 0, h = 0;
    Uint32 terrainCount = 0, capacity = 0;
    std::array<SDL_GPUFence *, 2> offscreenFrames{};
    std::size_t nextFrame{};
    struct Range {
        Uint32 first, count;
        Vec3 center;
        float halfSize;
    };
    struct BufferRelease {
        SDL_GPUDevice *device;
        void operator()(SDL_GPUBuffer *buffer) const noexcept {
            SDL_ReleaseGPUBuffer(device, buffer);
        }
    };
    struct TerrainColumn {
        explicit TerrainColumn(SDL_GPUDevice *device) : buffer(nullptr, BufferRelease{device}) {}
        std::unique_ptr<SDL_GPUBuffer, BufferRelease> buffer;
        Uint32 vertexCount = 0, uploaded = 0;
        bool published = false;
        std::vector<Range> ranges;
    };
    std::vector<Range> ranges;
    struct DistantPatch {
        explicit DistantPatch(SDL_GPUDevice *device) : buffer(nullptr, BufferRelease{device}) {}
        std::unique_ptr<SDL_GPUBuffer, BufferRelease> buffer;
        Vec3 center{};
        float half{};
        std::array<DistantDrawRange, kDistantPatchSide * kDistantPatchSide> ranges{};
        std::size_t rangeCount{};
    };
    std::map<ColumnCoord, TerrainColumn> columns;
    std::map<ColumnCoord, DistantPatch> distant;
    std::size_t streamedBytes = 0, publishedVertices = 0;
    ~Impl() {
        if (gpu) {
            SDL_WaitForGPUIdle(gpu);
            columns.clear();
            distant.clear();
            for (auto *fence : offscreenFrames)
                if (fence)
                    SDL_ReleaseGPUFence(gpu, fence);
            if (terrain)
                SDL_ReleaseGPUBuffer(gpu, terrain);
            if (dynamic)
                SDL_ReleaseGPUBuffer(gpu, dynamic);
            if (transfer)
                SDL_ReleaseGPUTransferBuffer(gpu, transfer);
            if (fontSampler)
                SDL_ReleaseGPUSampler(gpu, fontSampler);
            if (fontCoverage)
                SDL_ReleaseGPUTexture(gpu, fontCoverage);
            if (color)
                SDL_ReleaseGPUTexture(gpu, color);
            if (sceneSamples)
                SDL_ReleaseGPUTexture(gpu, sceneSamples);
            if (depth)
                SDL_ReleaseGPUTexture(gpu, depth);
            if (worldPipeline)
                SDL_ReleaseGPUGraphicsPipeline(gpu, worldPipeline);
            if (skyPipeline)
                SDL_ReleaseGPUGraphicsPipeline(gpu, skyPipeline);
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
        s.num_samplers = stage == SDL_GPU_SHADERSTAGE_FRAGMENT ? 1 : 0;
        auto *out = SDL_CreateGPUShader(gpu, &s);
        if (!out)
            fail("shader creation");
        return out;
    }
    void load_font_atlas() {
        constexpr Uint32 width = menu_font::width, height = menu_font::height;
        constexpr auto decodedSize = [] {
            std::size_t count = 0;
            for (std::size_t j = 0; j < sizeof(menu_font::coverage); j += 2)
                count += menu_font::coverage[j];
            return count;
        }();
        static_assert(decodedSize == width * height);
        SDL_GPUTextureCreateInfo info{};
        info.type = SDL_GPU_TEXTURETYPE_2D;
        info.format = SDL_GPU_TEXTUREFORMAT_R8_UNORM;
        info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
        info.width = width;
        info.height = height;
        info.layer_count_or_depth = info.num_levels = 1;
        info.sample_count = SDL_GPU_SAMPLECOUNT_1;
        fontCoverage = SDL_CreateGPUTexture(gpu, &info);
        if (!fontCoverage)
            fail("font atlas texture");

        SDL_GPUSamplerCreateInfo sampler{};
        sampler.min_filter = sampler.mag_filter = SDL_GPU_FILTER_LINEAR;
        sampler.address_mode_u = sampler.address_mode_v = sampler.address_mode_w =
            SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        fontSampler = SDL_CreateGPUSampler(gpu, &sampler);
        if (!fontSampler)
            fail("font atlas sampler");

        SDL_GPUTransferBufferCreateInfo staging{SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, width * height,
                                                0};
        const auto release = [this](SDL_GPUTransferBuffer *buffer) {
            SDL_ReleaseGPUTransferBuffer(gpu, buffer);
        };
        const std::unique_ptr<SDL_GPUTransferBuffer, decltype(release)> atlasTransfer(
            SDL_CreateGPUTransferBuffer(gpu, &staging), release);
        if (!atlasTransfer)
            fail("font atlas staging buffer");
        auto *dst =
            static_cast<std::uint8_t *>(SDL_MapGPUTransferBuffer(gpu, atlasTransfer.get(), false));
        if (!dst)
            fail("font atlas staging map");
        for (std::size_t j = 0; j < sizeof(menu_font::coverage); j += 2) {
            std::fill_n(dst, menu_font::coverage[j], menu_font::coverage[j + 1]);
            dst += menu_font::coverage[j];
        }
        SDL_UnmapGPUTransferBuffer(gpu, atlasTransfer.get());

        auto *cmd = SDL_AcquireGPUCommandBuffer(gpu);
        if (!cmd)
            fail("font atlas upload command buffer");
        auto *copy = SDL_BeginGPUCopyPass(cmd);
        if (!copy) {
            SDL_CancelGPUCommandBuffer(cmd);
            fail("font atlas copy pass");
        }
        const SDL_GPUTextureTransferInfo from{atlasTransfer.get(), 0, width, height};
        SDL_GPUTextureRegion to{};
        to.texture = fontCoverage;
        to.w = width;
        to.h = height;
        to.d = 1;
        SDL_UploadToGPUTexture(copy, &from, &to, false);
        SDL_EndGPUCopyPass(copy);
        // SDL keeps staging alive until this command finishes. The immutable
        // atlas is only bound for sampling after this upload is submitted.
        if (!SDL_SubmitGPUCommandBuffer(cmd))
            fail("font atlas submission");
    }

    void bind_atlas(SDL_GPURenderPass *pass) const {
        const SDL_GPUTextureSamplerBinding binding{fontCoverage, fontSampler};
        SDL_BindGPUFragmentSamplers(pass, 0, &binding, 1);
    }

    enum class Pass { world, sky, ui };
    SDL_GPUGraphicsPipeline *pipeline(SDL_GPUShader *vs, SDL_GPUShader *fs, Pass layer) {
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
        info.multisample_state.sample_count = layer == Pass::ui ? SDL_GPU_SAMPLECOUNT_1 : samples;
        info.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS;
        info.depth_stencil_state.enable_depth_test = layer == Pass::world;
        info.depth_stencil_state.enable_depth_write = layer == Pass::world;
        info.target_info = {&ct, 1, SDL_GPU_TEXTUREFORMAT_D32_FLOAT, layer != Pass::ui, 0, 0, 0};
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
        if (sceneSamples)
            SDL_ReleaseGPUTexture(gpu, sceneSamples);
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
        t.sample_count = samples;
        if (samples != SDL_GPU_SAMPLECOUNT_1) {
            t.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
            sceneSamples = SDL_CreateGPUTexture(gpu, &t);
        }
        t.format = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
        t.usage = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET;
        depth = SDL_CreateGPUTexture(gpu, &t);
        if (!color || !depth || (samples != SDL_GPU_SAMPLECOUNT_1 && !sceneSamples))
            fail("render target creation");
    }
    void ensure(Uint32 size) {
        if (size <= capacity)
            return;
        const auto newCapacity = std::max<Uint32>(size, 1024 * 1024);
        SDL_GPUBufferCreateInfo b{SDL_GPU_BUFFERUSAGE_VERTEX, newCapacity, 0};
        auto *newDynamic = SDL_CreateGPUBuffer(gpu, &b);
        if (!newDynamic)
            fail("dynamic buffer allocation");
        SDL_GPUTransferBufferCreateInfo t{SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, newCapacity, 0};
        auto *newTransfer = SDL_CreateGPUTransferBuffer(gpu, &t);
        if (!newTransfer) {
            SDL_ReleaseGPUBuffer(gpu, newDynamic);
            fail("dynamic transfer allocation");
        }
        // SDL defers reclamation until any previous frames stop using a buffer.
        if (dynamic)
            SDL_ReleaseGPUBuffer(gpu, dynamic);
        if (transfer)
            SDL_ReleaseGPUTransferBuffer(gpu, transfer);
        capacity = newCapacity;
        dynamic = newDynamic;
        transfer = newTransfer;
    }
    void upload_terrain(SDL_GPUBuffer *buffer, Uint32 offset,
                        std::span<const DrawVertex> vertices) {
        const auto size = static_cast<Uint32>(vertices.size_bytes());
        const SDL_GPUTransferBufferCreateInfo info{SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, size, 0};
        const auto release = [this](SDL_GPUTransferBuffer *transferBuffer) {
            SDL_ReleaseGPUTransferBuffer(gpu, transferBuffer);
        };
        const std::unique_ptr<SDL_GPUTransferBuffer, decltype(release)> staging(
            SDL_CreateGPUTransferBuffer(gpu, &info), release);
        if (!staging)
            fail("terrain transfer allocation");
        auto *mapped = SDL_MapGPUTransferBuffer(gpu, staging.get(), false);
        if (!mapped)
            fail("terrain transfer map");
        std::memcpy(mapped, vertices.data(), size);
        SDL_UnmapGPUTransferBuffer(gpu, staging.get());
        auto *command = SDL_AcquireGPUCommandBuffer(gpu);
        if (!command)
            fail("terrain command buffer");
        auto *pass = SDL_BeginGPUCopyPass(command);
        if (!pass) {
            SDL_CancelGPUCommandBuffer(command);
            fail("terrain copy pass");
        }
        const SDL_GPUTransferBufferLocation from{staging.get(), 0};
        const SDL_GPUBufferRegion to{buffer, offset, size};
        SDL_UploadToGPUBuffer(pass, &from, &to, false);
        SDL_EndGPUCopyPass(pass);
        // Copy commands precede later draws on the GPU timeline. Releasing
        // the transfer buffer only schedules its reclamation once safe.
        if (!SDL_SubmitGPUCommandBuffer(command))
            fail("terrain upload");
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
        // 2x is a modest starting budget. Disable with BIRCH_MSAA=0 for comparisons.
        const char *msaa = SDL_GetHint("BIRCH_MSAA");
        if ((!msaa || std::strcmp(msaa, "0") != 0) &&
            SDL_GPUTextureSupportsSampleCount(i.gpu, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
                                              SDL_GPU_SAMPLECOUNT_2) &&
            SDL_GPUTextureSupportsSampleCount(i.gpu, SDL_GPU_TEXTUREFORMAT_D32_FLOAT,
                                              SDL_GPU_SAMPLECOUNT_2))
            i.samples = SDL_GPU_SAMPLECOUNT_2;
        i.worldPipeline = i.pipeline(v, f, Impl::Pass::world);
        i.skyPipeline = i.pipeline(v, f, Impl::Pass::sky);
        i.uiPipeline = i.pipeline(v, f, Impl::Pass::ui);
    } catch (...) {
        SDL_ReleaseGPUShader(i.gpu, v);
        if (f)
            SDL_ReleaseGPUShader(i.gpu, f);
        throw;
    }
    SDL_ReleaseGPUShader(i.gpu, v);
    SDL_ReleaseGPUShader(i.gpu, f);
    i.load_font_atlas();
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
    return (impl_->terrainCount + impl_->publishedVertices) / 3;
}
int Renderer::antialias_samples() const noexcept {
    return impl_->samples == SDL_GPU_SAMPLECOUNT_2 ? 2 : 1;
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
    try {
        candidate = SDL_CreateGPUBuffer(i.gpu, &b);
        if (!candidate)
            fail("terrain buffer allocation");
        i.upload_terrain(candidate, 0, vertices);
        // Synchronous version adoption is intentional for the first bounded course.
        // The previous terrain and ranges remain intact if preparation fails.
        if (!SDL_WaitForGPUIdle(i.gpu))
            fail("terrain upload completion");
    } catch (...) {
        if (candidate)
            SDL_ReleaseGPUBuffer(i.gpu, candidate);
        throw;
    }
    if (i.terrain)
        SDL_ReleaseGPUBuffer(i.gpu, i.terrain);
    i.terrain = candidate;
    i.ranges.swap(ranges);
    i.terrainCount = Uint32(vertices.size());
}
void Renderer::begin_terrain_column(ColumnCoord column, std::size_t vertexCount) {
    if (vertexCount % 3 != 0 ||
        vertexCount > std::numeric_limits<Uint32>::max() / sizeof(DrawVertex))
        throw std::invalid_argument("invalid streamed terrain vertex count");
    auto &i = *impl_;
    const auto [entry, inserted] = i.columns.try_emplace(column, i.gpu);
    if (!inserted)
        throw std::logic_error("streamed terrain column already exists");
    if (vertexCount == 0)
        return;

    auto &staged = entry->second;
    const auto size = static_cast<Uint32>(vertexCount * sizeof(DrawVertex));
    SDL_GPUBufferCreateInfo info{SDL_GPU_BUFFERUSAGE_VERTEX, size, 0};
    staged.buffer.reset(SDL_CreateGPUBuffer(i.gpu, &info));
    if (!staged.buffer) {
        i.columns.erase(entry);
        fail("streamed terrain buffer allocation");
    }
    staged.vertexCount = static_cast<Uint32>(vertexCount);
    i.streamedBytes += size;
}
void Renderer::upload_terrain_section(ColumnCoord column, std::span<const DrawVertex> vertices,
                                      Vec3 center, float halfSize) {
    auto &i = *impl_;
    auto &staged = i.columns.at(column);
    if (staged.published || vertices.empty() || vertices.size() % 3 != 0 ||
        vertices.size() > staged.vertexCount - staged.uploaded || !finite(center) ||
        !std::isfinite(halfSize) || halfSize <= 0.0F)
        throw std::invalid_argument("invalid streamed terrain section");
    const auto count = static_cast<Uint32>(vertices.size());
    staged.ranges.push_back({staged.uploaded, count, center, halfSize});
    try {
        i.upload_terrain(staged.buffer.get(),
                         static_cast<Uint32>(staged.uploaded * sizeof(DrawVertex)), vertices);
    } catch (...) {
        staged.ranges.pop_back();
        throw;
    }
    staged.uploaded += count;
}
void Renderer::publish_terrain_column(ColumnCoord column) {
    auto &i = *impl_;
    auto &staged = i.columns.at(column);
    if (staged.published || staged.uploaded != staged.vertexCount)
        throw std::logic_error("streamed terrain column has invalid publication state");
    staged.published = true;
    i.publishedVertices += staged.vertexCount;
}
void Renderer::remove_terrain_column(ColumnCoord column) noexcept {
    auto &i = *impl_;
    const auto entry = i.columns.find(column);
    if (entry == i.columns.end())
        return;
    i.streamedBytes -= entry->second.vertexCount * sizeof(DrawVertex);
    if (entry->second.published)
        i.publishedVertices -= entry->second.vertexCount;
    // Erasure removes the draw ranges and releases the buffer. SDL keeps the
    // allocation alive until any already-submitted frames finish using it.
    i.columns.erase(entry);
}
void Renderer::upload_distant_patch(ColumnCoord first, std::span<const DrawVertex> vertices,
                                    Aabb bounds) {
    auto &i = *impl_;
    const auto [it, inserted] = i.distant.try_emplace(first, i.gpu);
    if (!inserted)
        throw std::logic_error("distant patch already allocated");
    auto &patch = it->second;
    const auto half = (bounds.max - bounds.min) * .5F;
    patch.center = bounds.min + half;
    patch.half = std::max({half.x, half.y, half.z});
    try {
        SDL_GPUBufferCreateInfo info{SDL_GPU_BUFFERUSAGE_VERTEX,
                                     static_cast<Uint32>(vertices.size_bytes()), 0};
        patch.buffer.reset(SDL_CreateGPUBuffer(i.gpu, &info));
        if (!patch.buffer)
            fail("distant patch allocation");
        i.upload_terrain(patch.buffer.get(), 0, vertices);
    } catch (...) {
        i.distant.erase(it);
        throw;
    }
}
void Renderer::set_distant_ranges(ColumnCoord first, std::span<const DistantDrawRange> ranges) {
    auto &patch = impl_->distant.at(first);
    if (ranges.size() > patch.ranges.size())
        throw std::invalid_argument("too many distant draws for patch");
    std::copy(ranges.begin(), ranges.end(), patch.ranges.begin());
    patch.rangeCount = ranges.size();
}
void Renderer::remove_distant_patch(ColumnCoord first) noexcept {
    impl_->distant.erase(first);
}
std::size_t Renderer::streamed_terrain_bytes() const noexcept {
    return impl_->streamedBytes;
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
        const float aspect = float(sw) / float(sh);
        const std::array<Vec3, 4> corners{
            {{0, 0, 0}, {float(sw), 0, 0}, {float(sw), float(sh), 0}, {0, float(sh), 0}}};
        const std::array<Vec3, 4> rays{skyRay(camera, aspect, -1, 1), skyRay(camera, aspect, 1, 1),
                                       skyRay(camera, aspect, 1, -1),
                                       skyRay(camera, aspect, -1, -1)};
        constexpr std::array<int, 6> triangles{0, 1, 2, 0, 2, 3};
        for (std::size_t j = 0; j < triangles.size(); ++j) {
            const auto corner = static_cast<std::size_t>(triangles[j]);
            dst[j] = {corners[corner], rays[corner], {}};
        }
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
    color.texture = i.sceneSamples ? i.sceneSamples : i.color;
    color.clear_color = {.66F, .82F, .83F, 1};
    color.load_op = SDL_GPU_LOADOP_CLEAR;
    color.store_op = i.sceneSamples ? SDL_GPU_STOREOP_RESOLVE : SDL_GPU_STOREOP_STORE;
    color.resolve_texture = i.sceneSamples ? i.color : nullptr;
    color.cycle_resolve_texture = i.sceneSamples != nullptr;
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
    uniform.params[0] = 2; // Sky rays are in the normal attribute of the fullscreen quad.
    SDL_PushGPUVertexUniformData(cmd, 0, &uniform, sizeof(uniform));
    SDL_BindGPUGraphicsPipeline(pass, i.skyPipeline);
    i.bind_atlas(pass);
    SDL_GPUBufferBinding background{i.dynamic, 0};
    SDL_BindGPUVertexBuffers(pass, 0, &background, 1);
    SDL_DrawGPUPrimitives(pass, 6, 1, 0, 0);
    uniform.vp = worldVP;
    uniform.params[0] = 0;
    SDL_PushGPUVertexUniformData(cmd, 0, &uniform, sizeof(uniform));
    SDL_BindGPUGraphicsPipeline(pass, i.worldPipeline);
    i.bind_atlas(pass);
    const auto frustum = frustumPlanes(worldVP);
    const auto drawTerrain = [&](SDL_GPUBuffer *buffer, const std::vector<Impl::Range> &ranges) {
        bool bound = false;
        for (const auto &r : ranges) {
            if (intersects(frustum, r.center, r.halfSize)) {
                if (!bound) {
                    const SDL_GPUBufferBinding binding{buffer, 0};
                    SDL_BindGPUVertexBuffers(pass, 0, &binding, 1);
                    bound = true;
                }
                SDL_DrawGPUPrimitives(pass, r.count, 1, r.first, 0);
            }
        }
    };
    for (const auto &[key, patch] : i.distant) {
        if (!patch.rangeCount || !intersects(frustum, patch.center, patch.half))
            continue;
        const SDL_GPUBufferBinding binding{patch.buffer.get(), 0};
        SDL_BindGPUVertexBuffers(pass, 0, &binding, 1);
        for (std::size_t index = 0; index < patch.rangeCount; ++index) {
            const auto range = patch.ranges[index];
            SDL_DrawGPUPrimitives(pass, range.count, 1, range.first, 0);
        }
    }
    if (i.terrain)
        drawTerrain(i.terrain, i.ranges);
    for (const auto &entry : i.columns)
        if (entry.second.published && entry.second.buffer)
            drawTerrain(entry.second.buffer.get(), entry.second.ranges);
    SDL_GPUBufferBinding dyn{i.dynamic, 0};
    SDL_BindGPUVertexBuffers(pass, 0, &dyn, 1);
    if (!scene.vertices.empty())
        SDL_DrawGPUPrimitives(pass, Uint32(scene.vertices.size()), 1, 6, 0);
    SDL_EndGPURenderPass(pass);
    if (!ui.vertices.empty()) {
        // Draw UI after resolving so text and the crosshair stay pixel-sharp.
        SDL_GPUColorTargetInfo hud{};
        hud.texture = i.color;
        hud.load_op = SDL_GPU_LOADOP_LOAD;
        hud.store_op = SDL_GPU_STOREOP_STORE;
        pass = SDL_BeginGPURenderPass(cmd, &hud, 1, nullptr);
        if (!pass)
            fail("HUD render pass");
        uniform.vp = ortho(float(sw), float(sh));
        uniform.params[0] = 1;
        SDL_PushGPUVertexUniformData(cmd, 0, &uniform, sizeof(uniform));
        SDL_BindGPUGraphicsPipeline(pass, i.uiPipeline);
        i.bind_atlas(pass);
        SDL_BindGPUVertexBuffers(pass, 0, &dyn, 1);
        SDL_DrawGPUPrimitives(pass, Uint32(ui.vertices.size()), 1,
                              Uint32(scene.vertices.size() + 6), 0);
        SDL_EndGPURenderPass(pass);
    }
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
    if (i.window) {
        if (!SDL_SubmitGPUCommandBuffer(cmd))
            fail("frame submission");
    } else {
        // Offscreen has no swapchain acquisition to limit frames in flight.
        // Bound cycling of color/depth and dynamic buffers on a slow GPU.
        auto &oldest = i.offscreenFrames[i.nextFrame];
        if (oldest) {
            if (!SDL_WaitForGPUFences(i.gpu, true, &oldest, 1))
                fail("offscreen frame wait");
            SDL_ReleaseGPUFence(i.gpu, oldest);
        }
        oldest = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);
        if (!oldest)
            fail("offscreen frame submission");
        i.nextFrame = (i.nextFrame + 1) % i.offscreenFrames.size();
    }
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
