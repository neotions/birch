// Start at Renderer::draw for the order of a frame. Renderer::Impl owns the
// resources that survive it. See docs/renderer.md for the pass diagrams.
// C++ records copies and draws here. The GPU runs the programs in engine/shaders.
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
#include "birch/render.hpp"
#include "birch/video_memory.hpp"
#include "birch/terrain_capacity.hpp"
#include "birch/distant_terrain.hpp"
#include "../assets/menu_font_atlas.hpp"
#include "birch/chunk_streamer.hpp"
#include "birch/path.hpp"
#include <SDL3/SDL.h>
#include "cloud_coverage.hpp"
#include "scattering.hpp"
#include "voxel_texture_assets.inl"
#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <fstream>
#include <limits>
#include <map>
#include <stdexcept>
#include <type_traits>
#include <unordered_map>
namespace birch {
namespace {
// These are CPU wall times. A fence wait is already part of its enclosing
// upload time, so adding the two would count the stall twice.
class RenderTimer {
  public:
    explicit RenderTimer(double *out) noexcept : out_(out) {
        if (out_)
            start_ = Clock::now();
    }
    ~RenderTimer() {
        if (out_)
            *out_ += std::chrono::duration<double, std::milli>(Clock::now() - start_).count();
    }
    RenderTimer(const RenderTimer &) = delete;
    RenderTimer &operator=(const RenderTimer &) = delete;
  private:
    using Clock = std::chrono::steady_clock;
    double *out_;
    Clock::time_point start_{};
};
constexpr float pi = 3.14159265358979323846F;
constexpr Uint32 standardShadowSize = 1024, highShadowSize = 2048;

Antialiasing initial_antialiasing(Antialiasing mode) {
    // Keep the existing process-local override for capture and benchmarking.
    if (const char *hint = SDL_GetHint("BIRCH_MSAA")) {
        if (std::strcmp(hint, "0") == 0) return Antialiasing::off;
        if (std::strcmp(hint, "2") == 0) return Antialiasing::msaa2;
        if (std::strcmp(hint, "4") == 0) return Antialiasing::msaa4;
        if (std::strcmp(hint, "8") == 0) return Antialiasing::msaa8;
    }
    return mode;
}
SDL_GPUSampleCount scene_sample_count(SDL_GPUDevice *gpu, Antialiasing mode) {
    if (mode == Antialiasing::off)
        return SDL_GPU_SAMPLECOUNT_1;
    const auto supported = [gpu](SDL_GPUSampleCount count) {
        return SDL_GPUTextureSupportsSampleCount(gpu, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
                                                count) &&
               SDL_GPUTextureSupportsSampleCount(gpu, SDL_GPU_TEXTUREFORMAT_D32_FLOAT, count);
    };
    // Color, depth and every pipeline in a scene pass must agree. Some Vulkan
    // devices support 4x but not 2x; test the preferred count independently.
    if (mode == Antialiasing::msaa8 && supported(SDL_GPU_SAMPLECOUNT_8))
        return SDL_GPU_SAMPLECOUNT_8;
    if (mode >= Antialiasing::msaa4 && supported(SDL_GPU_SAMPLECOUNT_4))
        return SDL_GPU_SAMPLECOUNT_4;
    return supported(SDL_GPU_SAMPLECOUNT_2) ? SDL_GPU_SAMPLECOUNT_2 : SDL_GPU_SAMPLECOUNT_1;
}

// Terrain keeps full position precision. Normalized byte attributes halve its GPU payload.
struct TerrainVertex {
    Vec3 position;
    std::array<std::int8_t, 4> normal;
    std::array<std::uint8_t, 4> color;
};
static_assert(sizeof(TerrainVertex) == 20);

TerrainVertex pack_terrain_vertex(const DrawVertex &vertex) {
    const auto normal = [](float value) {
        return static_cast<std::int8_t>(std::round(std::clamp(value, -1.F, 1.F) * 127.F));
    };
    const auto color = [](float value) {
        return static_cast<std::uint8_t>(std::clamp(value, 0.F, 1.F) * 255.F + .5F);
    };
    // Reserve 255 for opaque faces. Rounding a liquid up to 255 would put it
    // above the 0.998 cutoff in both the scene and depth shaders.
    const auto alpha = vertex.color.a < 1.F ? std::min<std::uint8_t>(color(vertex.color.a), 254)
                                           : std::uint8_t{255};
    // Undo encode_voxel_face before the signed bytes clamp to [-1, 1].
    // The integer part carries layer + 2, the fraction half the occlusion
    // factor. Keep that factor in the length of xyz and put -layer in w.
    const float encoded = length(vertex.normal);
    const int layer = encoded >= 3.F ? static_cast<int>(std::floor(encoded)) - 2 : 0;
    const auto direction = layer > 0 ?
        vertex.normal * (2.F * (encoded - std::floor(encoded)) / encoded) : vertex.normal;
    return {vertex.position, {normal(direction.x), normal(direction.y), normal(direction.z),
                              static_cast<std::int8_t>(-std::clamp(layer, 0, 127))},
            {color(vertex.color.r), color(vertex.color.g), color(vertex.color.b), alpha}};
}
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
static_assert(sizeof(Atmosphere) == 80);
// SDL copies these bytes verbatim to fragment slot 0. Match the order and
// 16-byte array stride in scene.frag and scene.metal. The GLSL shadow
// variant extends the lighting block with shadowVP at the end.
struct alignas(16) SceneFragmentUniforms {
    Atmosphere atmosphere;
    std::array<float, 4> volumeMin{}, volumeMax{};
    std::array<std::array<float, 4>, 8> lightPosition{}, lightColor{};
    std::array<float, 4> spotPosition{}, spotAxis{}, spotColor{};
    std::array<std::array<float, 4>, kMaxDynamicPointLights> dynamicPosition{}, dynamicColor{};
    std::array<float, 4> haze{}, surface{};
    std::array<std::array<float, 4>, 16> roof{};
    std::array<float, 4> surfaceStyle{}, graphicsEffects{};
    // dynamicCount, emissiveFogScale, localLightSoftCap, foregroundEnabled
    std::array<float, 4> lightingExt{0.F, 1.F, 0.F, 0.F};
    // worldAnchor.xyz, ambientFloor
    std::array<float, 4> foregroundAnchor{};
    // localLightGain, sunGain, unused, unused
    std::array<float, 4> foregroundParams{};
    std::array<float, 4> limb{}, bank{}, drift{}, scatterLow{}, scatterHigh{};
    Matrix shadowVP{};
    std::array<Matrix, 13> localVP{};
    std::array<scattering::Vector, 3> localPosition{}, localTile{};
};
static_assert(sizeof(SceneFragmentUniforms) == 2112);
static_assert(offsetof(SceneFragmentUniforms, volumeMin) == 80);
static_assert(offsetof(SceneFragmentUniforms, lightPosition) == 112);
static_assert(offsetof(SceneFragmentUniforms, lightColor) == 240);
static_assert(offsetof(SceneFragmentUniforms, dynamicPosition) == 416);
static_assert(offsetof(SceneFragmentUniforms, dynamicColor) == 544);
static_assert(offsetof(SceneFragmentUniforms, surface) == 688);
static_assert(offsetof(SceneFragmentUniforms, surfaceStyle) == 960);
static_assert(offsetof(SceneFragmentUniforms, lightingExt) == 992);
static_assert(offsetof(SceneFragmentUniforms, foregroundAnchor) == 1008);
static_assert(offsetof(SceneFragmentUniforms, foregroundParams) == 1024);
static_assert(offsetof(SceneFragmentUniforms, limb) == 1040);
static_assert(offsetof(SceneFragmentUniforms, shadowVP) == 1120);
static_assert(LightingVolume{}.lights.size() == SceneFragmentUniforms{}.lightColor.size());
static_assert(sizeof(DrawVertex) == 40);
static_assert(offsetof(DrawVertex, normal) == 12);
static_assert(offsetof(DrawVertex, color) == 24);

struct ShaderBackend {
    const char *driver;
    SDL_GPUShaderFormat format;
    const char *vertexFile, *fragmentFile;
    const char *vertexEntry, *fragmentEntry;
    const char *weatherFile, *weatherEntry;
};
#if defined(SDL_PLATFORM_MACOS)
// SDL compiles the shipped MSL source with Metal at runtime; no Vulkan loader,
// MoltenVK, external shader translator or developer tools are needed to play.
constexpr ShaderBackend nativeBackend{"metal",       SDL_GPU_SHADERFORMAT_MSL, "scene.metal",
                                      "scene.metal", "birch_vertex", "birch_fragment",
                                      "scene.metal", "birch_weather_fragment"};
#else
// Windows and Linux intentionally use Vulkan. Advertising DXIL/DXBC here would
// allow SDL to select D3D12, for which Birch does not ship shader artifacts.
constexpr ShaderBackend nativeBackend{
    "vulkan", SDL_GPU_SHADERFORMAT_SPIRV, "scene.vert.spv", "scene.frag.spv", "main", "main",
    "scene_world_lighting.frag.spv", "main"};
#endif
struct OptionalShader {
    const char *file, *entry;
};
constexpr OptionalShader optional_shader(const char *spirv, const char *metalEntry) {
    if constexpr (nativeBackend.format == SDL_GPU_SHADERFORMAT_MSL)
        return {"scene.metal", metalEntry};
    return {spirv, "main"};
}

template <auto Release> struct GpuRelease {
    SDL_GPUDevice *device;
    void operator()(auto *resource) const noexcept {
        Release(device, resource);
    }
};
using Texture = std::unique_ptr<SDL_GPUTexture, GpuRelease<SDL_ReleaseGPUTexture>>;
using Pipeline =
    std::unique_ptr<SDL_GPUGraphicsPipeline, GpuRelease<SDL_ReleaseGPUGraphicsPipeline>>;
using Shader = std::unique_ptr<SDL_GPUShader, GpuRelease<SDL_ReleaseGPUShader>>;
using Sampler = std::unique_ptr<SDL_GPUSampler, GpuRelease<SDL_ReleaseGPUSampler>>;
constexpr auto sceneFormat = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
constexpr auto depthFormat = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
constexpr auto filterUsage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
constexpr auto sampledDepthUsage =
    SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
Matrix multiply(const Matrix &a, const Matrix &b) {
    Matrix c{};
    for (std::size_t col = 0; col < 4; ++col)
        for (std::size_t row = 0; row < 4; ++row)
            for (std::size_t k = 0; k < 4; ++k)
                c[col * 4 + row] += a[k * 4 + row] * b[col * 4 + k];
    return c;
}
enum class DepthOrder { forward, reversed };
Matrix viewProjection(const CameraView &c, float aspect, DepthOrder order) {
    // SDL GPU uses left-handed clip space: +Y up and depth 0..1. SDL applies
    // Vulkan's viewport Y inversion itself, so neither shader needs a Y flip.
    const auto [f, r, u] = c.axes();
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
    const float s = 1 / std::tan(c.fov_deg * pi / 360), nearPlane = .07F, farPlane = c.far_distance;
    Matrix p{};
    p[0] = s / aspect;
    p[5] = s;
    // Map distant surfaces directly toward zero in the floating-point scene
    // buffer. Subtracting a conventional projected depth from one would
    // already have lost the separation between a wall and its window panes.
    const bool reversed = order == DepthOrder::reversed;
    p[10] = (reversed ? -nearPlane : farPlane) / (farPlane - nearPlane);
    p[11] = 1;
    p[14] = (reversed ? nearPlane : -nearPlane) * farPlane / (farPlane - nearPlane);
    return multiply(p, v);
}
Vec3 skyRay(const CameraView &camera, float aspect, float x, float y) {
    const auto [forward, right, up] = camera.axes();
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
        // SDL GPU clips to 0..w. Reversing depth swaps the two Z planes.
        auto &p = result[plane];
        for (std::size_t col = 0; col < p.size(); ++col)
            p[col] = (plane == 4 ? 0.0F : worldVP[col * 4 + 3]) + sign * worldVP[col * 4 + row];
    }
    return result;
}

bool intersects(const Frustum &frustum, Vec3 center, float halfSize) {
    // Project the cube onto each plane normal. Both terms scale with the
    // normal's length, so we can reject a whole range without normalizing.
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

struct SunShadowView {
    Matrix vp;
    float strength;
    bool atmosphere;
};
std::optional<SunShadowView> sun_shadow_view(const CameraView &camera, float strength,
                                            Uint32 shadowSize) {
    const auto &at = camera.atmosphere;
    const float weight = std::clamp(at.sun[3], 0.F, 1.F);
    const bool atmosphere = weight > 0.5F;
    strength *= std::abs(2.F * weight - 1.F);
    const Vec3 sun =
        atmosphere ? Vec3{at.sun[0], at.sun[1], at.sun[2]} : Vec3{-.431F, .861F, -.267F};
    const Vec3 forward = normalized(camera.target - camera.eye);
    if (!(strength > 0.F) || !finite(sun) || lengthSquared(sun) < .25F || !finite(camera.eye) ||
        !finite(forward) || (atmosphere && std::max({at.key[0], at.key[1], at.key[2]}) <= .001F))
        return std::nullopt;

    const Vec3 f = normalized(sun) * -1.F;
    // A basis around the downward hemisphere avoids flipping the shadow grid
    // when the moving sun or a banked camera passes near vertical.
    const float spread = 1.F - f.y;
    const Vec3 r = spread > .0001F ? Vec3{1.F - f.x * f.x / spread, f.x, -f.x * f.z / spread}
                                   : normalized(cross(Vec3{0, 0, 1}, f));
    const Vec3 u = cross(f, r);
    const Vec3 center = camera.eye + forward * 12.F;
    const float halfWidth = shadowSize >= 8192 ? 64.F : shadowSize >= 4096 ? 48.F : 32.F;
    const float xy = 1.F / halfWidth;
    constexpr float z = 1.F / 128.F;
    const float step = 2.F * halfWidth / float(shadowSize);
    const auto snap = [step](float v) { return std::round(v / step) * step; };
    // The near plane leaves 64 m for casters in the direction of the sun.
    // Snap only the lateral axes of the orthographic projection to texels.
    return SunShadowView{{r.x * xy, u.x * xy, f.x * z, 0, r.y * xy, u.y * xy, f.y * z, 0, r.z * xy,
                          u.z * xy, f.z * z, 0, -snap(dot(r, center)) * xy,
                          -snap(dot(u, center)) * xy, .5F - dot(f, center) * z, 1},
                         strength,
                         atmosphere};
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

constexpr int personalAtlasRows = 256;
constexpr int personalDisplayPixels = 128;
struct LocalFontAtlas {
    std::array<menu_font::Glyph, 95> glyphs{};
    std::array<menu_font::Glyph, 95> display{};
    std::vector<std::uint8_t> coverage =
        std::vector<std::uint8_t>(menu_font::width * personalAtlasRows);
    int rows = personalAtlasRows;
};
std::unique_ptr<const LocalFontAtlas> localFont;

// Keep each constant evaluation within the MSVC step budget even with the
// larger heading glyphs. Each run is a pair of bytes.
template <std::size_t Start>
constexpr std::size_t atlasBytes = [] {
    constexpr auto end = std::min(Start + 16384, sizeof(menu_font::coverage));
    std::size_t count = 0;
    for (std::size_t i = Start; i < end; i += 2)
        count += menu_font::coverage[i];
    if constexpr (end < sizeof(menu_font::coverage))
        count += atlasBytes<end>;
    return count;
}();
static_assert(sizeof(menu_font::coverage) % 2 == 0);
static_assert(atlasBytes<0> == menu_font::width * menu_font::height);

bool personalGlyph(unsigned char ch, DrawList::TextStyle style) {
    return localFont && (style == DrawList::TextStyle::personal ||
                         style == DrawList::TextStyle::sharpMono || (ch >= '0' && ch <= '9'));
}

const menu_font::Glyph *uiGlyph(unsigned char ch, DrawList::TextStyle style) {
    if ((ch & 0xc0) == 0x80)
        return nullptr; // A UTF-8 character outside the native atlas gets one '?'.
    const auto index = (ch >= 32 && ch <= 126 ? ch : '?') - 32;
    return personalGlyph(ch, style) ? &localFont->glyphs[static_cast<std::size_t>(index)] : &menu_font::glyphs[index];
}
} // namespace

bool load_local_ui_font_atlas(const std::filesystem::path &file) {
    if (localFont)
        return true;
    auto atlas = std::make_unique<LocalFontAtlas>();
    constexpr std::string_view magic = "BIRCHPF1"; // scripts/generate_ui_font.py --private
    std::ifstream in(file, std::ios::binary | std::ios::ate);
    constexpr std::size_t glyphBytes = 9;
    if (!in || in.tellg() != static_cast<std::streamoff>(
            magic.size() + glyphBytes * atlas->glyphs.size() + atlas->coverage.size()))
        return false;
    std::array<char, magic.size()> header{};
    if (!in.seekg(0).read(header.data(), static_cast<std::streamsize>(header.size())) ||
        !std::equal(header.begin(), header.end(), magic.begin()))
        return false;
    for (auto &glyph : atlas->glyphs) {
        std::array<std::uint8_t, glyphBytes> row{};
        if (!in.read(reinterpret_cast<char *>(row.data()), static_cast<std::streamsize>(row.size())))
            return false;
        const auto x = static_cast<std::uint16_t>(row[0] | (unsigned{row[1]} << 8));
        const auto y = static_cast<std::uint16_t>(row[2] | (unsigned{row[3]} << 8));
        const auto w = row[4], h = row[5];
        if (x < 2 || y < 2 || x + w + 2 > menu_font::width || y + h + 2 > personalAtlasRows ||
            w > 64 || h > 64 || row[6] > 128 || row[7] > 128 || !row[8] || row[8] > 64)
            return false;
        glyph = {x, static_cast<std::uint16_t>(y + menu_font::height), w, h,
                 static_cast<std::int8_t>(static_cast<int>(row[6]) - 64),
                 static_cast<std::int8_t>(static_cast<int>(row[7]) - 64), static_cast<float>(row[8])};
    }
    if (!in.read(reinterpret_cast<char *>(atlas->coverage.data()),
                 static_cast<std::streamsize>(atlas->coverage.size())))
        return false;
    localFont = std::move(atlas);
    return true;
}

bool load_local_ui_font(const std::filesystem::path &file, const std::wstring &family) {
#ifdef _WIN32
    if (localFont)
        return true;
    std::ifstream in(file, std::ios::binary | std::ios::ate);
    const auto length = in.tellg();
    if (length <= 0 || length > 2 * 1024 * 1024)
        return false;
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(length));
    if (!in.seekg(0).read(reinterpret_cast<char *>(bytes.data()), static_cast<std::streamsize>(length)))
        return false;
    struct FontResources {
        HANDLE resource{};
        HDC dc{};
        HFONT font{};
        HGDIOBJ old{};
        ~FontResources() {
            if (dc && old && old != HGDI_ERROR) SelectObject(dc, old);
            if (font) DeleteObject(font);
            if (dc) DeleteDC(dc);
            if (resource) RemoveFontMemResourceEx(resource);
        }
    } gdi;
    DWORD fonts{};
    gdi.resource = AddFontMemResourceEx(bytes.data(), static_cast<DWORD>(bytes.size()), nullptr, &fonts);
    if (!gdi.resource || fonts != 1)
        return false;
    gdi.dc = CreateCompatibleDC(nullptr);
    gdi.font = CreateFontW(-menu_font::pixels, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                          OUT_TT_ONLY_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY, FIXED_PITCH, family.c_str());
    if (!gdi.dc || !gdi.font)
        return false;
    gdi.old = SelectObject(gdi.dc, gdi.font);
    wchar_t face[LF_FACESIZE]{};
    if (!gdi.old || gdi.old == HGDI_ERROR || GetTextFaceW(gdi.dc, LF_FACESIZE, face) <= 0 || family != face)
        return false;
    auto atlas = std::make_unique<LocalFontAtlas>();
    const auto rasterize = [&](auto &glyphs, int firstRow, int maxRows, DWORD limit) {
        MAT2 transform{};
        transform.eM11.value = transform.eM22.value = 1;
        int x = 2, y = firstRow + 2, row = 0;
        for (UINT ch = 32; ch <= 126; ++ch) {
            GLYPHMETRICS metrics{};
            const auto size =
                GetGlyphOutlineW(gdi.dc, ch, GGO_GRAY8_BITMAP, &metrics, 0, nullptr, &transform);
            if (size == GDI_ERROR || size > 65536 || metrics.gmBlackBoxX > limit ||
                metrics.gmBlackBoxY > limit || metrics.gmptGlyphOrigin.x < -128 ||
                metrics.gmptGlyphOrigin.x > 127 || metrics.gmptGlyphOrigin.y < -127 ||
                metrics.gmptGlyphOrigin.y > 128 || metrics.gmCellIncX <= 0)
                return false;
            const int w = static_cast<int>(metrics.gmBlackBoxX),
                      h = static_cast<int>(metrics.gmBlackBoxY);
            if (x + w + 2 > menu_font::width) {
                x = 2;
                y += row + 4;
                row = 0;
            }
            if (y + h + 2 > maxRows)
                return false;
            if (y + h + 2 > atlas->rows) {
                atlas->rows = y + h + 2;
                atlas->coverage.resize(static_cast<std::size_t>(atlas->rows) * menu_font::width);
            }
            if (size && w && h) {
                std::vector<std::uint8_t> bitmap(size);
                const auto stride = (w + 3) & ~3;
                if (static_cast<std::size_t>(stride * h) > bitmap.size() ||
                    GetGlyphOutlineW(gdi.dc, ch, GGO_GRAY8_BITMAP, &metrics, size, bitmap.data(),
                                     &transform) == GDI_ERROR)
                    return false;
                for (int j = 0; j < h; ++j)
                    for (int i = 0; i < w; ++i)
                        atlas->coverage[static_cast<std::size_t>((y + j) * menu_font::width + x +
                                                                 i)] =
                            static_cast<std::uint8_t>(std::min(
                                255,
                                static_cast<int>(bitmap[static_cast<std::size_t>(j * stride + i)]) *
                                    4));
            }
            glyphs[ch - 32] = {static_cast<std::uint16_t>(x),
                               static_cast<std::uint16_t>(y + menu_font::height),
                               static_cast<std::uint16_t>(w),
                               static_cast<std::uint16_t>(h),
                               static_cast<std::int8_t>(metrics.gmptGlyphOrigin.x),
                               static_cast<std::int8_t>(-metrics.gmptGlyphOrigin.y),
                               static_cast<float>(metrics.gmCellIncX)};
            x += w + 4;
            row = std::max(row, h);
        }
        return true;
    };
    if (!rasterize(atlas->glyphs, 0, personalAtlasRows, 64))
        return false;

    // Append display coverage only for local outline fonts. A missing or oversized
    // display face must leave the original HUD and BIRCHPF1 layout usable.
    LOGFONTW description{};
    if (GetObjectW(gdi.font, sizeof(description), &description)) {
        description.lfHeight = -personalDisplayPixels;
        if (HFONT heading = CreateFontIndirectW(&description)) {
            const auto previous = SelectObject(gdi.dc, heading);
            if (previous && previous != HGDI_ERROR) {
                if (!rasterize(atlas->display, personalAtlasRows, 4096 - menu_font::height, 192)) {
                    atlas->rows = personalAtlasRows;
                    atlas->coverage.resize(menu_font::width * personalAtlasRows);
                }
                SelectObject(gdi.dc, previous);
            }
            DeleteObject(heading);
        }
    }
    localFont = std::move(atlas);
    return true;
#else
    (void)file;
    (void)family;
    return false;
#endif
}

float DrawList::text_width(std::string_view text, float scale) const noexcept {
    float line = 0, widest = 0;
    for (const char byte : text) {
        const auto ch = static_cast<unsigned char>(byte);
        if (ch == '\n') {
            widest = std::max(widest, line);
            line = 0;
        } else if (text_style == TextStyle::legacy) {
            line += 6 * scale;
        } else if (const auto *g = uiGlyph(ch, text_style)) {
            line += (text_style == TextStyle::sharpMono ? 20.F : g->advance) * menuFontScale(scale);
        }
    }
    return std::max(widest, line);
}

void DrawList::text(float x, float y, const std::string &t, float scale, Color c) {
    const bool mono = text_style == TextStyle::sharpMono;
    const auto draw_atlas_glyph = [&](const menu_font::Glyph &g, float baseline, float px) {
        if (!g.width || !g.height)
            return;
        constexpr auto u = 1.0F / menu_font::width;
        const auto v = 1.0F / static_cast<float>(menu_font::height + (localFont ? localFont->rows : 0));
        // The extra texel lets the UI pass sample coverage without changing
        // draw order. The -2 tag selects the glyph atlas in the unlit pass.
        const float l = x + float(g.left - 1) * px;
        const float a = baseline + float(g.top - 1) * px;
        const float r = l + float(g.width + 2) * px;
        const float b = a + float(g.height + 2) * px;
        const float u0 = float(g.x - 1) * u, u1 = float(g.x + g.width + 1) * u;
        const float v0 = float(g.y - 1) * v, v1 = float(g.y + g.height + 1) * v;
        const Vec3 position[] = {{l, a, 0}, {r, a, 0}, {r, b, 0}, {l, b, 0}};
        const float tag = mono ? -3.F : -2.F;
        const Vec3 uv[] = {{u0, v0, tag}, {u1, v0, tag}, {u1, v1, tag}, {u0, v1, tag}};
        for (int i : {0, 1, 2, 0, 2, 3})
            vertices.push_back({position[i], uv[i], c});
    };
    if (text_style != TextStyle::legacy) {
        const float px = menuFontScale(scale);
        const float origin = x;
        float baseline = y + 29 * px;
        for (const char byte : t) {
            const auto ch = static_cast<unsigned char>(byte);
            if (ch == '\n') {
                x = origin;
                baseline += 40 * px;
                continue;
            }
            const auto *g = uiGlyph(ch, text_style);
            if (!g)
                continue;
            // Preserve the measured advances, line breaks and baseline across
            // sizes. Display bitmaps never determine the advance.
            const float cell = x;
            if (mono)
                x += (20.F - g->advance) * .5F * px;
            const bool personal = personalGlyph(ch, text_style);
            // Use denser coverage near native size to avoid magnifying rounded glyph bounds.
            if (personal && px >= .95F && localFont->rows > personalAtlasRows) {
                const auto index = static_cast<std::size_t>(g - localFont->glyphs.data());
                draw_atlas_glyph(localFont->display[index], baseline,
                                 px * menu_font::pixels / personalDisplayPixels);
            } else if (!personal && (mono || px >= 1.4F)) {
                const auto &large = menu_font::displayGlyphs[g - menu_font::glyphs];
                draw_atlas_glyph(large, baseline, px * menu_font::pixels / menu_font::displayPixels);
            } else {
                draw_atlas_glyph(*g, baseline, px);
            }
            x = cell + (mono ? 20.F : g->advance) * px;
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
        if (localFont && ch >= '0' && ch <= '9') {
            // Retain the old six-pixel cell and baseline for legacy labels.
            const float px = menuFontScale(scale);
            draw_atlas_glyph(*uiGlyph(static_cast<unsigned char>(ch), text_style), y + 29 * px, px);
            x += 6 * scale;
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
    RenderFrameTiming measured{};
    GraphicsStatus graphicsStatus{};
    bool timing_enabled{};
    [[nodiscard]] double *measure(double RenderFrameTiming::*field) noexcept {
        return timing_enabled ? &(measured.*field) : nullptr;
    }
    SDL_Window *window = nullptr;
    SDL_GPUDevice *gpu = nullptr;
    SDL_GPUShader *vertexShader = nullptr, *fragmentShader = nullptr;
    SDL_GPUGraphicsPipeline *worldPipeline = nullptr, *translucentPipeline = nullptr;
    bool weather = false;
    std::filesystem::path shaderRoot;
    struct Filters {
        explicit Filters(SDL_GPUDevice *gpu)
            : replace(nullptr, {gpu}), soft(nullptr, {gpu}), bloom(nullptr, {gpu}),
              additive(nullptr, {gpu}), half(nullptr, {gpu}), quarter(nullptr, {gpu}),
              eighth(nullptr, {gpu}), sixteenth(nullptr, {gpu}) {}
        Pipeline replace, soft, bloom, additive;
        Texture half, quarter, eighth, sixteenth;
        Uint32 width{}, height{};
    };
    struct EmissionMrt {
        explicit EmissionMrt(SDL_GPUDevice *gpu)
            : color(nullptr, {gpu}), samplesTexture(nullptr, {gpu}), fragment(nullptr, {gpu}),
              shadowFragment(nullptr, {gpu}), sky(nullptr, {gpu}), foreground(nullptr, {gpu}),
              world(nullptr, {gpu}), packed(nullptr, {gpu}), translucent(nullptr, {gpu}),
              water(nullptr, {gpu}), shadowWorld(nullptr, {gpu}), shadowPacked(nullptr, {gpu}),
              shadowTranslucent(nullptr, {gpu}), shadowWater(nullptr, {gpu}) {}
        Texture color, samplesTexture;
        Shader fragment, shadowFragment;
        Pipeline sky, foreground, world, packed, translucent, water;
        Pipeline shadowWorld, shadowPacked, shadowTranslucent, shadowWater;
        SDL_GPUSampleCount samples{};
        Uint32 width{}, height{};
    };
    struct SuperScene {
        explicit SuperScene(SDL_GPUDevice *gpu)
            : color(nullptr, {gpu}), msaa(nullptr, {gpu}), depth(nullptr, {gpu}),
              emission(nullptr, {gpu}), emissionMsaa(nullptr, {gpu}), half(nullptr, {gpu}) {}
        Texture color, msaa, depth, emission, emissionMsaa, half;
        Uint32 width{}, height{}, percent{};
        SDL_GPUSampleCount samples{};
        std::size_t bytes{};
    };
    std::unique_ptr<SuperScene> superScene;
    std::array<Uint32, 5> scaleRequest{};
    std::unique_ptr<Filters> filters;
    std::unique_ptr<EmissionMrt> emissionMrt;
    bool filterInitFailed{};
    bool mrtInitFailed{};
    std::array<Uint32, 2> filterSizeFailed{};
    std::array<Uint32, 2> mrtSizeFailed{};
    struct DepthMap {
        explicit DepthMap(SDL_GPUDevice *gpu)
            : world(nullptr, {gpu}), packed(nullptr, {gpu}), texture(nullptr, {gpu}) {}
        Pipeline world, packed;
        Texture texture;
    };
    struct SceneDepth {
        explicit SceneDepth(SDL_GPUDevice *gpu)
            : map(gpu), composite(nullptr, {gpu}), nearest(nullptr, {gpu}) {}
        DepthMap map;
        Pipeline composite;
        Sampler nearest;
        Uint32 width{}, height{};
    };
    struct Shadows {
        explicit Shadows(SDL_GPUDevice *gpu)
            : map(gpu), world(nullptr, {gpu}), packed(nullptr, {gpu}), translucent(nullptr, {gpu}),
              water(nullptr, {gpu}), fragment(nullptr, {gpu}), compare(nullptr, {gpu}) {}
        DepthMap map;
        Pipeline world, packed, translucent, water;
        Shader fragment;
        Sampler compare;
        SDL_GPUSampleCount samples{};
        Uint32 size{};
        Uint32 failedSize{};
    };
    struct AirPass {
        explicit AirPass(SDL_GPUDevice *gpu)
            : local(gpu), color(nullptr, {gpu}), march(nullptr, {gpu}), resolve(nullptr, {gpu}),
              water(nullptr, {gpu}), flowing(nullptr, {gpu}), compare(nullptr, {gpu}) {}
        DepthMap local;
        Texture color;
        Pipeline march, resolve, water, flowing;
        Sampler compare;
        Uint32 tilePixels{};
        Uint32 width{}, height{};
    };
    std::unique_ptr<AirPass> air;
    std::array<Uint32, 2> airFailed{};
    std::unique_ptr<SceneDepth> sceneDepth;
    std::unique_ptr<Shadows> shadows;
    bool depthInitFailed{};
    std::array<Uint32, 2> depthSizeFailed{};
    std::optional<SDL_GPUSampleCount> shadowSamplesFailed;
    SDL_GPUGraphicsPipeline *terrainPipeline = nullptr, *terrainWaterPipeline = nullptr;
    SDL_GPUGraphicsPipeline *skyPipeline = nullptr, *foregroundPipeline = nullptr;
    SDL_GPUGraphicsPipeline *uiPipeline = nullptr;
    SDL_GPUSampleCount samples = SDL_GPU_SAMPLECOUNT_1;
    SDL_GPUBuffer *terrain = nullptr, *dynamic = nullptr;
    SDL_GPUTransferBuffer *transfer = nullptr;
    // Keep a bounded number of terrain copies in flight, reusing their upload memory.
    struct TerrainUpload {
        SDL_GPUTransferBuffer *buffer = nullptr;
        SDL_GPUFence *fence = nullptr;
        Uint32 capacity = 0;
    };
    // A column arrives in many small sections. Preserve four slots for
    // large copies, and keep another 3 MiB at most for the small ones.
    static constexpr std::size_t largeUploadSlots = 4;
    static constexpr Uint32 smallUploadBytes = 192 * 1024;
    std::array<TerrainUpload, largeUploadSlots + 16> terrainUploads{};
    std::size_t nextLargeUpload = 0, nextSmallUpload = 0;
    SDL_GPUTexture *color = nullptr, *sceneSamples = nullptr, *depth = nullptr;
    SDL_GPUTexture *fontCoverage = nullptr;
    SDL_GPUTextureSamplerBinding cloudCoverage{};
    bool cloudInitFailed{};
    struct Backdrop { SDL_GPUTexture *texture{}; Uint32 w{},h{}; };
    std::array<Backdrop, Renderer::backdropSlots> backdrops{};
    SDL_GPUSampler *fontSampler = nullptr;
    SDL_GPUTexture *voxelTexture = nullptr;
    SDL_GPUSampler *voxelSampler = nullptr;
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
    struct TerrainPayload {
        explicit TerrainPayload(SDL_GPUDevice *device) : buffer(nullptr, BufferRelease{device}) {}
        std::unique_ptr<SDL_GPUBuffer, BufferRelease> buffer;
        Uint32 vertexCount = 0, uploaded = 0;
        bool published = false;
        std::vector<Range> ranges, translucent;
    };
    struct TerrainColumn : TerrainPayload {
        using TerrainPayload::TerrainPayload;
        std::unique_ptr<TerrainPayload> replacement;
    };
    std::vector<Range> ranges;
    struct DistantPatch {
        explicit DistantPatch(SDL_GPUDevice *device) : buffer(nullptr, BufferRelease{device}) {}
        std::unique_ptr<SDL_GPUBuffer, BufferRelease> buffer;
        Vec3 center{};
        float half{};
        std::array<DistantDrawRange, kDistantMaxDrawRanges> ranges{};
        std::size_t rangeCount{};
    };
    struct TerrainLayer {
        std::map<ColumnCoord, TerrainColumn> columns;
        std::map<ColumnCoord, DistantPatch> distant;
        std::size_t publishedVertices{};
    };
    std::map<std::uint32_t, TerrainLayer> terrainLayers;
    std::uint32_t selectedTerrainLayer{};
    std::size_t streamedBytes{};
    [[nodiscard]] TerrainLayer *active_terrain_layer() noexcept {
        const auto it = terrainLayers.find(selectedTerrainLayer);
        return it == terrainLayers.end() ? nullptr : &it->second;
    }
    static unsigned draw_ranges(SDL_GPURenderPass *pass, const Frustum &frustum,
                                SDL_GPUBuffer *buffer, const std::vector<Range> &ranges) {
        // All ranges share a buffer. Bind it on the first visible range so
        // a fully culled column records no GPU commands.
        unsigned draws = 0;
        for (const auto &range : ranges) {
            if (!intersects(frustum, range.center, range.halfSize))
                continue;
            if (!draws) {
                const SDL_GPUBufferBinding binding{buffer, 0};
                SDL_BindGPUVertexBuffers(pass, 0, &binding, 1);
            }
            SDL_DrawGPUPrimitives(pass, range.count, 1, range.first, 0);
            ++draws;
        }
        return draws;
    }
    static unsigned draw_distant(SDL_GPURenderPass *pass, const Frustum &frustum,
                                 const TerrainLayer &layer) {
        unsigned draws = 0;
        for (const auto &[key, patch] : layer.distant) {
            if (!patch.rangeCount || !intersects(frustum, patch.center, patch.half))
                continue;
            const SDL_GPUBufferBinding binding{patch.buffer.get(), 0};
            SDL_BindGPUVertexBuffers(pass, 0, &binding, 1);
            for (std::size_t n = 0; n < patch.rangeCount; ++n) {
                const auto range = patch.ranges[n];
                SDL_DrawGPUPrimitives(pass, range.count, 1, range.first, 0);
                ++draws;
            }
        }
        return draws;
    }
    static unsigned draw_columns(SDL_GPURenderPass *pass, const Frustum &frustum,
                                 const TerrainLayer &layer, bool translucent = false) {
        unsigned draws = 0;
        for (const auto &[key, column] : layer.columns)
            if (column.published && column.buffer)
                draws += draw_ranges(pass, frustum, column.buffer.get(),
                                     translucent ? column.translucent : column.ranges);
        return draws;
    }
    void prune_terrain_layer() noexcept {
        if (const auto *active = active_terrain_layer();
            active && active->columns.empty() && active->distant.empty())
            terrainLayers.erase(selectedTerrainLayer);
    }
    ~Impl() {
        if (gpu) {
            SDL_WaitForGPUIdle(gpu);
            // The resource deleters borrow gpu. Run them here, before
            // SDL_DestroyGPUDevice and the implicit member destructors.
            filters.reset();
            emissionMrt.reset();
            superScene.reset();
            air.reset();
            sceneDepth.reset();
            shadows.reset();
            terrainLayers.clear();
            for (auto *fence : offscreenFrames)
                if (fence)
                    SDL_ReleaseGPUFence(gpu, fence);
            if (terrain)
                SDL_ReleaseGPUBuffer(gpu, terrain);
            if (dynamic)
                SDL_ReleaseGPUBuffer(gpu, dynamic);
            if (transfer)
                SDL_ReleaseGPUTransferBuffer(gpu, transfer);
            for (auto &upload : terrainUploads) {
                if (upload.fence)
                    SDL_ReleaseGPUFence(gpu, upload.fence);
                if (upload.buffer)
                    SDL_ReleaseGPUTransferBuffer(gpu, upload.buffer);
            }
            if (voxelTexture)
                SDL_ReleaseGPUTexture(gpu, voxelTexture);
            if (voxelSampler)
                SDL_ReleaseGPUSampler(gpu, voxelSampler);
            if (fontSampler)
                SDL_ReleaseGPUSampler(gpu, fontSampler);
            for (auto &bg:backdrops) if(bg.texture) SDL_ReleaseGPUTexture(gpu,bg.texture);
            if (fontCoverage)
                SDL_ReleaseGPUTexture(gpu, fontCoverage);
            if (cloudCoverage.texture)
                SDL_ReleaseGPUTexture(gpu, cloudCoverage.texture);
            if (cloudCoverage.sampler)
                SDL_ReleaseGPUSampler(gpu, cloudCoverage.sampler);
            if (color)
                SDL_ReleaseGPUTexture(gpu, color);
            if (sceneSamples)
                SDL_ReleaseGPUTexture(gpu, sceneSamples);
            if (depth)
                SDL_ReleaseGPUTexture(gpu, depth);
            if (worldPipeline)
                SDL_ReleaseGPUGraphicsPipeline(gpu, worldPipeline);
            if (translucentPipeline)
                SDL_ReleaseGPUGraphicsPipeline(gpu, translucentPipeline);
            if (terrainPipeline)
                SDL_ReleaseGPUGraphicsPipeline(gpu, terrainPipeline);
            if (terrainWaterPipeline)
                SDL_ReleaseGPUGraphicsPipeline(gpu, terrainWaterPipeline);
            if (skyPipeline)
                SDL_ReleaseGPUGraphicsPipeline(gpu, skyPipeline);
            if (foregroundPipeline)
                SDL_ReleaseGPUGraphicsPipeline(gpu, foregroundPipeline);
            if (uiPipeline)
                SDL_ReleaseGPUGraphicsPipeline(gpu, uiPipeline);
            if (vertexShader)
                SDL_ReleaseGPUShader(gpu, vertexShader);
            if (fragmentShader)
                SDL_ReleaseGPUShader(gpu, fragmentShader);
            if (window)
                SDL_ReleaseWindowFromGPUDevice(gpu, window);
            SDL_DestroyGPUDevice(gpu);
        }
        if (window)
            SDL_DestroyWindow(window);
        SDL_Quit();
    }
    SDL_GPUShader *shader(const std::filesystem::path &p, SDL_GPUShaderStage stage,
                          const char *entrypoint, Uint32 uniforms, Uint32 samplers) {
        auto b = bytes(p);
        if (b.empty())
            throw std::runtime_error("BIRCH_ASSET: empty shader " + path_to_utf8(p));
        SDL_GPUShaderCreateInfo s{};
        s.code_size = b.size();
        s.code = b.data();
        s.entrypoint = entrypoint;
        s.format = nativeBackend.format;
        s.stage = stage;
        // Counts describe this compiled variant. For example, adding sun
        // shadows adds sampler 2 to the two bound by bind_atlas.
        s.num_uniform_buffers = uniforms;
        s.num_samplers = samplers;
        auto *out = SDL_CreateGPUShader(gpu, &s);
        if (!out)
            fail("shader creation");
        return out;
    }
    Shader load_optional(OptionalShader source, SDL_GPUShaderStage stage, Uint32 uniforms,
                         Uint32 samplers) {
        return Shader(shader(shaderRoot / source.file, stage, source.entry, uniforms, samplers),
                      {gpu});
    }
    Texture effect_texture(Uint32 width, Uint32 height, SDL_GPUTextureFormat format,
                           SDL_GPUTextureUsageFlags usage, SDL_GPUSampleCount count = SDL_GPU_SAMPLECOUNT_1) {
        SDL_GPUTextureCreateInfo info{};
        info.type = SDL_GPU_TEXTURETYPE_2D;
        info.format = format;
        info.usage = usage;
        info.width = width;
        info.height = height;
        info.layer_count_or_depth = info.num_levels = 1;
        info.sample_count = count;
        Texture texture(SDL_CreateGPUTexture(gpu, &info), {gpu});
        if (!texture)
            fail("graphics effects texture");
        return texture;
    }
    Sampler effect_sampler(SDL_GPUFilter filter, bool compare = false,
                           SDL_GPUSamplerAddressMode address = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE) {
        SDL_GPUSamplerCreateInfo info{};
        info.min_filter = info.mag_filter = filter;
        info.address_mode_u = info.address_mode_v = info.address_mode_w = address;
        info.enable_compare = compare;
        info.compare_op = SDL_GPU_COMPAREOP_LESS_OR_EQUAL;
        Sampler sampler(SDL_CreateGPUSampler(gpu, &info), {gpu});
        if (!sampler)
            fail("graphics effects sampler");
        return sampler;
    }
    enum class FilterBlend { replace, soft, bloom, additive };
    Pipeline filter_pipeline(SDL_GPUShader *vertex, SDL_GPUShader *fragment, FilterBlend blend) {
        SDL_GPUColorTargetDescription target{};
        target.format = sceneFormat;
        if (blend != FilterBlend::replace) {
            // Soft blends use the shader's alpha as a mixing weight. Bloom
            // uses screen blending, src + dst * (1 - src), per RGB channel.
            // Additive accumulates progressive pyramid mip levels.
            // All leave the scene alpha intact for subsequent passes.
            auto &state = target.blend_state;
            state.enable_blend = state.enable_color_write_mask = true;
            state.color_write_mask =
                SDL_GPU_COLORCOMPONENT_R | SDL_GPU_COLORCOMPONENT_G | SDL_GPU_COLORCOMPONENT_B;
            state.src_color_blendfactor =
                blend == FilterBlend::soft ? SDL_GPU_BLENDFACTOR_SRC_ALPHA : SDL_GPU_BLENDFACTOR_ONE;
            state.dst_color_blendfactor = blend == FilterBlend::additive
                                              ? SDL_GPU_BLENDFACTOR_ONE
                                              : blend == FilterBlend::bloom
                                                    ? SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_COLOR
                                                    : SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
            state.color_blend_op = state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
            state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ZERO;
            state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
        }
        SDL_GPUGraphicsPipelineCreateInfo info{};
        info.vertex_shader = vertex;
        info.fragment_shader = fragment;
        info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
        info.rasterizer_state.enable_depth_clip = true;
        info.target_info = {&target, 1, SDL_GPU_TEXTUREFORMAT_INVALID, false, 0, 0, 0};
        Pipeline result(SDL_CreateGPUGraphicsPipeline(gpu, &info), {gpu});
        if (!result)
            fail("graphics effects pipeline");
        return result;
    }
    bool prepare_filters(Uint32 width, Uint32 height) {
        try {
            if (!filters && !filterInitFailed) {
                auto next = std::make_unique<Filters>(gpu);
                const auto vertex =
                    load_optional(optional_shader("graphics.vert.spv", "birch_filter_vertex"),
                                  SDL_GPU_SHADERSTAGE_VERTEX, 0, 0);
                const auto fragment =
                    load_optional(optional_shader("graphics.frag.spv", "birch_filter_fragment"),
                                  SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 1);
                next->replace = filter_pipeline(vertex.get(), fragment.get(), FilterBlend::replace);
                next->soft = filter_pipeline(vertex.get(), fragment.get(), FilterBlend::soft);
                next->bloom = filter_pipeline(vertex.get(), fragment.get(), FilterBlend::bloom);
                next->additive =
                    filter_pipeline(vertex.get(), fragment.get(), FilterBlend::additive);
                filters = std::move(next);
            }
            if (!filters)
                return false;
            if (filters->width == width && filters->height == height)
                return true;
            if (filterSizeFailed == std::array{width, height})
                return false;
            // Round up so the last row and column survive an odd window
            // size. graphics.frag clamps the final 2x2 footprint at the edge.
            auto half = effect_texture((width + 1) / 2, (height + 1) / 2, sceneFormat, filterUsage);
            auto quarter =
                effect_texture((width + 3) / 4, (height + 3) / 4, sceneFormat, filterUsage);
            auto eighth =
                effect_texture((width + 7) / 8, (height + 7) / 8, sceneFormat, filterUsage);
            auto sixteenth =
                effect_texture((width + 15) / 16, (height + 15) / 16, sceneFormat, filterUsage);
            filters->half = std::move(half);
            filters->quarter = std::move(quarter);
            filters->eighth = std::move(eighth);
            filters->sixteenth = std::move(sixteenth);
            filters->width = width;
            filters->height = height;
            filterSizeFailed = {};
            return true;
        } catch (const std::exception &e) {
            if (!filters)
                filterInitFailed = true;
            else
                filterSizeFailed = {width, height};
            SDL_LogWarn(SDL_LOG_CATEGORY_RENDER, "Optional color filters: %s", e.what());
            return false;
        }
    }
    void filter_pass(SDL_GPUCommandBuffer *cmd, SDL_GPUTexture *target, SDL_GPUTexture *source,
                     SDL_GPUGraphicsPipeline *pipeline, std::array<float, 4> settings, bool load,
                     SDL_GPUTexture *depthSource = nullptr, SDL_GPUSampler *depthSampler = nullptr,
                     std::span<const DrawList::BlurRegion> regions = {},
                     const SDL_GPUViewport *viewport = nullptr) {
        SDL_GPUColorTargetInfo info{};
        info.texture = target;
        // A full overwrite can discard old pixels. Compositing needs them
        // for blending and must preserve everything outside the scissor.
        info.load_op = load ? SDL_GPU_LOADOP_LOAD : SDL_GPU_LOADOP_DONT_CARE;
        info.store_op = SDL_GPU_STOREOP_STORE;
        auto *pass = SDL_BeginGPURenderPass(cmd, &info, 1, nullptr);
        if (!pass)
            fail("graphics filter pass");
        SDL_BindGPUGraphicsPipeline(pass, pipeline);
        if (viewport)
            SDL_SetGPUViewport(pass, viewport);
        const SDL_GPUTextureSamplerBinding bindings[]{{source, fontSampler},
                                                      {depthSource, depthSampler}};
        SDL_BindGPUFragmentSamplers(pass, 0, bindings, depthSource ? 2U : 1U);
        SDL_PushGPUFragmentUniformData(cmd, 0, settings.data(), sizeof(settings));
        if (regions.empty()) {
            SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
        } else {
            // Scissor the same filtered scene under every card. Three bands
            // keep the softened image inside the rounded silhouette.
            for (const auto &region : regions) {
                const auto clip = [](float value, int limit) {
                    return int(std::round(std::clamp(value, 0.F, float(limit))));
                };
                const auto band = [&](float top, float bottom, float inset) {
                    const int x = clip(region.x + inset, w), y = clip(top, h);
                    const SDL_Rect rect{x, y, clip(region.x + region.w - inset, w) - x,
                                        clip(bottom, h) - y};
                    if (rect.w > 0 && rect.h > 0) {
                        SDL_SetGPUScissor(pass, &rect);
                        SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
                    }
                };
                if (!(region.w > 0 && region.h > 0 && region.radius >= 0) ||
                    !std::isfinite(region.x + region.y + region.w + region.h + region.radius))
                    continue;
                if (region.fadeRight) {
                    const std::array<float, 4> fade{6, 1, region.x, region.w};
                    SDL_PushGPUFragmentUniformData(cmd, 0, fade.data(), sizeof(fade));
                }
                const float r = std::min({region.radius, region.w * .5F, region.h * .5F});
                const float bottom = region.y + region.h;
                band(region.y, region.y + r * .5F, r);
                band(region.y + r * .5F, bottom - r * .5F, r * .15F);
                band(bottom - r * .5F, bottom, r);
                if (region.fadeRight)
                    SDL_PushGPUFragmentUniformData(cmd, 0, settings.data(), sizeof(settings));
            }
        }
        SDL_EndGPURenderPass(pass);
        ++graphicsStatus.filterPasses;
    }
    void run_filter(SDL_GPUCommandBuffer *cmd, bool bloom, bool chromaAware = false) {
        // settings.x selects the operation in graphics.frag. Downsample
        // twice (0), then blur (1) back into half. Each pass reads a
        // different texture from its target. The caller composites half
        // onto the original color with soft blend (2) or bloom (3).
        auto *half = filters->half.get();
        auto *quarter = filters->quarter.get();
        auto *replace = filters->replace.get();
        filter_pass(cmd, half, color, replace,
                    {0, bloom ? 1.F : 0.F, bloom && chromaAware ? 1.F : 0.F, 0}, false);
        filter_pass(cmd, quarter, half, replace, {0, 0, 0, 0}, false);
        filter_pass(cmd, half, quarter, replace, {1, bloom ? 1.55F : 1.F, 0, 0}, false);
    }
    void run_bloom_pyramid(SDL_GPUCommandBuffer *cmd, SDL_GPUTexture *source, bool thresholdChroma) {
        // 4-level progressive downsample + 3-level additive tent upsample
        // for smooth, multi-scale optical bloom without boxy single-radius edges.
        auto *half = filters->half.get();
        auto *quarter = filters->quarter.get();
        auto *eighth = filters->eighth.get();
        auto *sixteenth = filters->sixteenth.get();
        auto *replace = filters->replace.get();
        auto *add = filters->additive.get();
        filter_pass(cmd, half, source, replace,
                    {0, thresholdChroma ? 1.F : 0.F, thresholdChroma ? 1.F : 0.F, 0}, false);
        filter_pass(cmd, quarter, half, replace, {0, 0, 0, 0}, false);
        filter_pass(cmd, eighth, quarter, replace, {0, 0, 0, 0}, false);
        filter_pass(cmd, sixteenth, eighth, replace, {0, 0, 0, 0}, false);
        filter_pass(cmd, eighth, sixteenth, add, {1, 1.35F, .72F, 0}, true);
        filter_pass(cmd, quarter, eighth, add, {1, 1.35F, .75F, 0}, true);
        filter_pass(cmd, half, quarter, add, {1, 1.35F, .78F, 0}, true);
    }
    Texture upload_coverage(Uint32 width, Uint32 height, auto fill) {
        auto texture = effect_texture(width, height, SDL_GPU_TEXTUREFORMAT_R8_UNORM,
                                      SDL_GPU_TEXTUREUSAGE_SAMPLER);
        SDL_GPUTransferBufferCreateInfo staging{SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, width * height,
                                                0};
        const auto release = [this](SDL_GPUTransferBuffer *buffer) {
            SDL_ReleaseGPUTransferBuffer(gpu, buffer);
        };
        const std::unique_ptr<SDL_GPUTransferBuffer, decltype(release)> atlasTransfer(
            SDL_CreateGPUTransferBuffer(gpu, &staging), release);
        if (!atlasTransfer)
            fail("coverage texture staging buffer");
        auto *dst =
            static_cast<std::uint8_t *>(SDL_MapGPUTransferBuffer(gpu, atlasTransfer.get(), false));
        if (!dst)
            fail("coverage texture staging map");
        fill(dst);
        SDL_UnmapGPUTransferBuffer(gpu, atlasTransfer.get());

        auto *cmd = SDL_AcquireGPUCommandBuffer(gpu);
        if (!cmd)
            fail("coverage texture upload command buffer");
        auto *copy = SDL_BeginGPUCopyPass(cmd);
        if (!copy) {
            SDL_CancelGPUCommandBuffer(cmd);
            fail("coverage texture copy pass");
        }
        const SDL_GPUTextureTransferInfo from{atlasTransfer.get(), 0, width, height};
        SDL_GPUTextureRegion to{};
        to.texture = texture.get();
        to.w = width;
        to.h = height;
        to.d = 1;
        SDL_UploadToGPUTexture(copy, &from, &to, false);
        SDL_EndGPUCopyPass(copy);
        // SDL keeps staging alive until this command finishes. The immutable
        // atlas is only bound for sampling after this upload is submitted.
        if (!SDL_SubmitGPUCommandBuffer(cmd))
            fail("coverage texture submission");
        return texture;
    }

    void load_font_atlas() {
        const auto height = static_cast<Uint32>(menu_font::height + (localFont ? localFont->rows : 0));
        fontSampler = effect_sampler(SDL_GPU_FILTER_LINEAR).release();
        fontCoverage = upload_coverage(menu_font::width, height, [this](std::uint8_t *dst) {
            for (std::size_t j = 0; j < sizeof(menu_font::coverage); j += 2) {
                std::fill_n(dst, menu_font::coverage[j], menu_font::coverage[j + 1]);
                dst += menu_font::coverage[j];
            }
            if (localFont)
                std::copy(localFont->coverage.begin(), localFont->coverage.end(), dst);
        }).release();
    }

    bool prepare_cloud_coverage() {
        if (!cloudCoverage.texture && !cloudInitFailed) {
            try {
                auto sampler = effect_sampler(SDL_GPU_FILTER_LINEAR, false,
                                              SDL_GPU_SAMPLERADDRESSMODE_REPEAT);
                auto tile = upload_coverage(cloud_coverage::edge, cloud_coverage::edge,
                                            cloud_coverage::bake);
                cloudCoverage = {tile.release(), sampler.release()};
            } catch (const std::exception &e) {
                cloudInitFailed = true;
                SDL_LogWarn(SDL_LOG_CATEGORY_RENDER, "Optional cloud coverage: %s", e.what());
            }
        }
        return cloudCoverage.texture != nullptr;
    }

    static constexpr Uint32 shadowSamplers =
        nativeBackend.format == SDL_GPU_SHADERFORMAT_SPIRV ? 4U : 3U;
    void bind_atlas(SDL_GPURenderPass *pass, bool shadow = false, bool bank = false) const {
        // Only projected draws can sample glyphs. Sky and world draws can
        // share their binding for the high-altitude cloud coverage instead.
        const SDL_GPUTextureSamplerBinding bindings[]{
            bank ? cloudCoverage : SDL_GPUTextureSamplerBinding{fontCoverage, fontSampler},
            {voxelTexture, voxelSampler},
            {shadow ? (graphicsStatus.active.shadows > 0 ? shadows->map.texture.get()
                                                         : air->local.texture.get())
                    : nullptr,
             shadow ? shadows->compare.get() : nullptr},
            {shadow ? (graphicsStatus.localShadowViews ? air->local.texture.get()
                                                       : shadows->map.texture.get())
                    : nullptr,
             shadow ? shadows->compare.get() : nullptr}};
        SDL_BindGPUFragmentSamplers(pass, 0, bindings, shadow ? shadowSamplers : 2U);
    }

    // These select pipeline state. Several can run inside the same SDL
    // render pass while its color and depth attachments stay bound.
    enum class Pass { world, translucent, sky, foreground, ui };
    SDL_GPUGraphicsPipeline *pipeline(Pass layer, SDL_GPUSampleCount count,
                                      bool packedTerrain = false,
                                      SDL_GPUShader *optionalFragment = nullptr,
                                      bool depthOnly = false, Uint32 colorTargets = 1) {
        SDL_GPUVertexBufferDescription vb{0, sizeof(DrawVertex), SDL_GPU_VERTEXINPUTRATE_VERTEX, 0};
        SDL_GPUVertexAttribute attrs[] = {
            {0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, offsetof(DrawVertex, position)},
            // For unpacked draws the fourth float is color.r (>= 0), never a
            // negative voxel-layer tag. Packed terrain explicitly supplies it.
            {1, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, offsetof(DrawVertex, normal)},
            {2, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, offsetof(DrawVertex, color)}};
        if (packedTerrain) {
            vb.pitch = sizeof(TerrainVertex);
            attrs[0].offset = offsetof(TerrainVertex, position);
            attrs[1] = {1, 0, SDL_GPU_VERTEXELEMENTFORMAT_BYTE4_NORM,
                        offsetof(TerrainVertex, normal)};
            attrs[2] = {2, 0, SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4_NORM,
                        offsetof(TerrainVertex, color)};
        }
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
        info.vertex_shader = vertexShader;
        info.fragment_shader = optionalFragment ? optionalFragment : fragmentShader;
        info.vertex_input_state = {&vb, 1, attrs, 3};
        info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
        info.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
        // Keep world and HUD triangles two-sided. SDL normalizes winding across
        // its backends; do not reverse indices just for Metal or Vulkan.
        info.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
        info.rasterizer_state.front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE;
        info.rasterizer_state.enable_depth_clip = true;
        info.multisample_state.sample_count = layer == Pass::ui ? SDL_GPU_SAMPLECOUNT_1 : count;
        // Pair each comparison with its projection and clear in draw().
        // Camera and sun maps clear to 1 (nearer is smaller). Scene depth
        // clears to 0 (nearer is larger). Equal foreground depths let a
        // later flat overlay draw over an earlier one.
        info.depth_stencil_state.compare_op = depthOnly ? SDL_GPU_COMPAREOP_LESS
            : layer == Pass::foreground ? SDL_GPU_COMPAREOP_GREATER_OR_EQUAL
                                         : SDL_GPU_COMPAREOP_GREATER;
        info.depth_stencil_state.enable_depth_test =
            layer == Pass::world || layer == Pass::translucent || layer == Pass::foreground;
        // Opaque surfaces occlude water and particles. A translucent
        // fragment must still let later layers blend through the same pixel.
        info.depth_stencil_state.enable_depth_write = layer == Pass::world || layer == Pass::foreground;
        const std::array<SDL_GPUColorTargetDescription, 2> targets{ct, ct};
        info.target_info = {depthOnly ? nullptr : targets.data(),
                            depthOnly ? 0U : colorTargets,
                            depthFormat,
                            layer != Pass::ui,
                            0,
                            0,
                            0};
        auto *p = SDL_CreateGPUGraphicsPipeline(gpu, &info);
        if (!p)
            fail("pipeline creation");
        return p;
    }
    void prepare_depth_pipelines(DepthMap &map) {
        const auto shader =
            load_optional(optional_shader("graphics_depth.frag.spv", "birch_depth_fragment"),
                          SDL_GPU_SHADERSTAGE_FRAGMENT, 0, 0);
        map.world.reset(pipeline(Pass::world, SDL_GPU_SAMPLECOUNT_1, false, shader.get(), true));
        map.packed.reset(pipeline(Pass::world, SDL_GPU_SAMPLECOUNT_1, true, shader.get(), true));
    }
    bool prepare_scene_depth(Uint32 width, Uint32 height) {
        try {
            if (!sceneDepth && !depthInitFailed) {
                auto next = std::make_unique<SceneDepth>(gpu);
                prepare_depth_pipelines(next->map);
                auto vertex =
                    load_optional(optional_shader("graphics.vert.spv", "birch_filter_vertex"),
                                  SDL_GPU_SHADERSTAGE_VERTEX, 0, 0);
                auto fragment = load_optional(optional_shader("graphics_filter_depth.frag.spv",
                                                              "birch_filter_depth_fragment"),
                                              SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 2);
                next->composite = filter_pipeline(vertex.get(), fragment.get(), FilterBlend::soft);
                next->nearest = effect_sampler(SDL_GPU_FILTER_NEAREST);
                sceneDepth = std::move(next);
            }
            if (!sceneDepth)
                return false;
            if (sceneDepth->width == width && sceneDepth->height == height)
                return true;
            if (depthSizeFailed == std::array{width, height})
                return false;
            sceneDepth->map.texture = effect_texture(width, height, depthFormat, sampledDepthUsage);
            sceneDepth->width = width;
            sceneDepth->height = height;
            depthSizeFailed = {};
            return true;
        } catch (const std::exception &e) {
            if (!sceneDepth)
                depthInitFailed = true;
            else
                depthSizeFailed = {width, height};
            SDL_LogWarn(SDL_LOG_CATEGORY_RENDER, "Optional depth effects: %s", e.what());
            return false;
        }
    }
    bool prepare_shadows(Uint32 requestedSize) {
        if (shadowSamplesFailed == samples)
            return false;
        try {
            if (!shadows) {
                auto next = std::make_unique<Shadows>(gpu);
                prepare_depth_pipelines(next->map);
                next->fragment =
                    load_optional(optional_shader("scene_shadow.frag.spv", "birch_shadow_fragment"),
                                  SDL_GPU_SHADERSTAGE_FRAGMENT, 1, shadowSamplers);
                next->compare = effect_sampler(SDL_GPU_FILTER_NEAREST, true);
                shadows = std::move(next);
            }
            const auto resize = [&](Uint32 size) {
                if (shadows->size != size) {
                    shadows->map.texture = effect_texture(size, size, depthFormat, sampledDepthUsage);
                    shadows->size = size;
                }
            };
            if (requestedSize && requestedSize != shadows->failedSize) {
                auto size = requestedSize;
                for (;;) {
                    try {
                        resize(size);
                        shadows->failedSize = size == requestedSize ? 0U : requestedSize;
                        break;
                    } catch (const std::exception &) {
                        if (size <= standardShadowSize)
                            throw;
                        size /= 2;
                    }
                }
            }
            if (!shadows->world || shadows->samples != samples) {
                const auto make = [&](Pass pass, bool packed) {
                    return Pipeline(pipeline(pass, samples, packed, shadows->fragment.get()),
                                    {gpu});
                };
                auto world = make(Pass::world, false);
                auto packed = make(Pass::world, true);
                auto translucent = make(Pass::translucent, false);
                auto water = make(Pass::translucent, true);
                shadows->world = std::move(world);
                shadows->packed = std::move(packed);
                shadows->translucent = std::move(translucent);
                shadows->water = std::move(water);
                shadows->samples = samples;
            }
            shadowSamplesFailed.reset();
            return true;
        } catch (const std::exception &e) {
            shadowSamplesFailed = samples;
            SDL_LogWarn(SDL_LOG_CATEGORY_RENDER, "Optional sun shadows: %s", e.what());
            return false;
        }
    }
    bool prepare_emission_mrt(Uint32 width, Uint32 height, bool needShadow) {
        try {
            if (!emissionMrt && !mrtInitFailed) {
                auto next = std::make_unique<EmissionMrt>(gpu);
                next->fragment =
                    load_optional(optional_shader("scene_mrt.frag.spv", "birch_mrt_fragment"),
                                  SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 2);
                next->shadowFragment = load_optional(
                    optional_shader("scene_shadow_mrt.frag.spv", "birch_shadow_mrt_fragment"),
                    SDL_GPU_SHADERSTAGE_FRAGMENT, 1, shadowSamplers);
                emissionMrt = std::move(next);
            }
            if (!emissionMrt)
                return false;
            if (emissionMrt->width != width || emissionMrt->height != height ||
                emissionMrt->samples != samples) {
                if (mrtSizeFailed == std::array{width, height} && emissionMrt->samples == samples)
                    return false;
                auto resolved = effect_texture(width, height, sceneFormat, filterUsage);
                Texture msaa(nullptr, {gpu});
                if (samples != SDL_GPU_SAMPLECOUNT_1) {
                    SDL_GPUTextureCreateInfo info{};
                    info.type = SDL_GPU_TEXTURETYPE_2D;
                    info.format = sceneFormat;
                    info.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
                    info.width = width;
                    info.height = height;
                    info.layer_count_or_depth = info.num_levels = 1;
                    info.sample_count = samples;
                    msaa.reset(SDL_CreateGPUTexture(gpu, &info));
                    if (!msaa)
                        fail("emission MRT multisample target creation");
                }
                const auto makeMrt = [&](Pass pass, bool packed, SDL_GPUShader *frag) {
                    return Pipeline(pipeline(pass, samples, packed, frag, false, 2), {gpu});
                };
                if (!emissionMrt->world || emissionMrt->samples != samples) {
                    auto *frag = emissionMrt->fragment.get();
                    auto *sFrag = emissionMrt->shadowFragment.get();
                    auto skyP = makeMrt(Pass::sky, false, frag);
                    auto fgP = makeMrt(Pass::foreground, false, frag);
                    auto worldP = makeMrt(Pass::world, false, frag);
                    auto packedP = makeMrt(Pass::world, true, frag);
                    auto transP = makeMrt(Pass::translucent, false, frag);
                    auto waterP = makeMrt(Pass::translucent, true, frag);
                    auto sWorldP = makeMrt(Pass::world, false, sFrag);
                    auto sPackedP = makeMrt(Pass::world, true, sFrag);
                    auto sTransP = makeMrt(Pass::translucent, false, sFrag);
                    auto sWaterP = makeMrt(Pass::translucent, true, sFrag);
                    emissionMrt->sky = std::move(skyP);
                    emissionMrt->foreground = std::move(fgP);
                    emissionMrt->world = std::move(worldP);
                    emissionMrt->packed = std::move(packedP);
                    emissionMrt->translucent = std::move(transP);
                    emissionMrt->water = std::move(waterP);
                    emissionMrt->shadowWorld = std::move(sWorldP);
                    emissionMrt->shadowPacked = std::move(sPackedP);
                    emissionMrt->shadowTranslucent = std::move(sTransP);
                    emissionMrt->shadowWater = std::move(sWaterP);
                }
                emissionMrt->color = std::move(resolved);
                emissionMrt->samplesTexture = std::move(msaa);
                emissionMrt->width = width;
                emissionMrt->height = height;
                emissionMrt->samples = samples;
                mrtSizeFailed = {};
            }
            (void)needShadow;
            return true;
        } catch (const std::exception &e) {
            if (!emissionMrt)
                mrtInitFailed = true;
            else
                mrtSizeFailed = {width, height};
            SDL_LogWarn(SDL_LOG_CATEGORY_RENDER, "Optional emission MRT: %s", e.what());
            return false;
        }
    }
    bool prepare_air(Uint32 width, Uint32 height, Uint32 tilePixels) {
        if (airFailed == std::array{width, height})
            return false;
        try {
            if (!air) {
                auto next = std::make_unique<AirPass>(gpu);
                auto vert = load_optional(optional_shader("graphics.vert.spv", ""),
                                          SDL_GPU_SHADERSTAGE_VERTEX, 0, 0);
                auto march = load_optional(optional_shader("scattering.frag.spv", ""),
                                           SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 3);
                auto resolve = load_optional(optional_shader("scattering_resolve.frag.spv", ""),
                                             SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 2);
                auto water = load_optional(optional_shader("water_depth.frag.spv", ""),
                                           SDL_GPU_SHADERSTAGE_FRAGMENT, 0, 0);
                next->march = filter_pipeline(vert.get(), march.get(), FilterBlend::replace);
                next->resolve = filter_pipeline(vert.get(), resolve.get(), FilterBlend::bloom);
                next->water.reset(
                    pipeline(Pass::world, SDL_GPU_SAMPLECOUNT_1, true, water.get(), true));
                next->flowing.reset(
                    pipeline(Pass::world, SDL_GPU_SAMPLECOUNT_1, false, water.get(), true));
                next->compare = effect_sampler(SDL_GPU_FILTER_NEAREST, true);
                air = std::move(next);
            }
            if (tilePixels && air->tilePixels != tilePixels) {
                if (!air->local.texture)
                    prepare_depth_pipelines(air->local);
                const auto edge = tilePixels * scattering::tilesAcross;
                air->local.texture = effect_texture(edge, edge, depthFormat, sampledDepthUsage);
                air->tilePixels = tilePixels;
            }
            if (air->width != width || air->height != height) {
                air->color = effect_texture(width, height, sceneFormat, filterUsage);
                air->width = width;
                air->height = height;
            }
            airFailed = {};
            return true;
        } catch (const std::exception &e) {
            airFailed = {width, height};
            SDL_LogWarn(SDL_LOG_CATEGORY_RENDER, "Optional light scattering: %s", e.what());
            return false;
        }
    }

    void scatter(SDL_GPUCommandBuffer *cmd, const scattering::Frame &frame, bool sun, bool local) {
        SDL_GPUColorTargetInfo target{};
        target.texture = air->color.get();
        target.load_op = SDL_GPU_LOADOP_DONT_CARE;
        target.store_op = SDL_GPU_STOREOP_STORE;
        auto *pass = SDL_BeginGPURenderPass(cmd, &target, 1, nullptr);
        if (!pass)
            fail("light scattering");
        auto *depthMap = sceneDepth->map.texture.get();
        const SDL_GPUTextureSamplerBinding bindings[]{
            {depthMap, sceneDepth->nearest.get()},
            {sun ? shadows->map.texture.get() : depthMap, air->compare.get()},
            {local ? air->local.texture.get() : depthMap, air->compare.get()}};
        SDL_BindGPUGraphicsPipeline(pass, air->march.get());
        SDL_BindGPUFragmentSamplers(pass, 0, bindings, 3);
        SDL_PushGPUFragmentUniformData(cmd, 0, &frame, sizeof(frame));
        SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
        SDL_EndGPURenderPass(pass);
        filter_pass(cmd, color, air->color.get(), air->resolve.get(),
                    {frame.control[1], 0, 0, frame.origin[3]}, true, depthMap,
                    sceneDepth->nearest.get());
        graphicsStatus.scatteringPasses = 2;
    }

    // Allocate the whole set together. A rejected scale must never leave
    // MSAA, color, depth or emission at different dimensions.
    SuperScene *prepare_scale(Uint32 width, Uint32 height, Uint32 requested, bool mrt) {
        const std::array<Uint32, 5> key{width, height, requested, Uint32(samples), Uint32(mrt)};
        if (scaleRequest == key)
            return superScene.get();
        scaleRequest = key;
        superScene.reset();
        if (requested == 100)
            return nullptr;
        const auto memory = local_video_memory();
        for (Uint32 scale : {400U, 200U, 150U}) {
            if (scale > requested)
                continue;
            const auto x = (width * scale + 99) / 100, y = (height * scale + 99) / 100;
            if (x > 8192 || y > 8192)
                continue;
            const auto aa = 1U << Uint32(samples);
            const auto colors = (mrt ? 2U : 1U) * (1U + (aa > 1 ? aa : 0U));
            const auto bytes = std::size_t(x) * y * (4 * (aa + colors) + (scale == 400 ? 1 : 0));
            if (memory && bytes + memory->usage_bytes > memory->budget_bytes * .90)
                continue;
            try {
                auto next = std::make_unique<SuperScene>(gpu);
                next->width = x;
                next->height = y;
                next->percent = scale;
                next->bytes = bytes;
                next->samples = samples;
                next->color = effect_texture(x, y, sceneFormat, filterUsage);
                next->depth = effect_texture(x, y, depthFormat,
                                             SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET, samples);
                if (mrt)
                    next->emission = effect_texture(x, y, sceneFormat, filterUsage);
                if (aa > 1) {
                    next->msaa = effect_texture(x, y, sceneFormat,
                                                SDL_GPU_TEXTUREUSAGE_COLOR_TARGET, samples);
                    if (mrt)
                        next->emissionMsaa = effect_texture(
                            x, y, sceneFormat, SDL_GPU_TEXTUREUSAGE_COLOR_TARGET, samples);
                }
                if (scale == 400)
                    next->half = effect_texture(x / 2, y / 2, sceneFormat, filterUsage);
                superScene = std::move(next);
                break;
            } catch (const std::exception &e) {
                SDL_LogWarn(SDL_LOG_CATEGORY_RENDER, "Supersampling %u%%: %s", scale, e.what());
            }
        }
        return superScene.get();
    }

    void resolve_scale(SDL_GPUCommandBuffer *cmd, SDL_GPUTexture *source, SDL_GPUTexture *output) {
        auto x = superScene->width, y = superScene->height;
        const auto blit = [&](SDL_GPUTexture *to, Uint32 width, Uint32 height) {
            SDL_GPUBlitInfo pass{};
            pass.source.texture = source;
            pass.source.w = x;
            pass.source.h = y;
            pass.destination.texture = to;
            pass.destination.w = width;
            pass.destination.h = height;
            pass.load_op = SDL_GPU_LOADOP_DONT_CARE;
            pass.filter = SDL_GPU_FILTER_LINEAR;
            SDL_BlitGPUTexture(cmd, &pass);
            source = to;
            x = width;
            y = height;
        };
        // A 4:1 linear blit misses twelve of sixteen samples. Two exact
        // 2:1 reductions include every sample before native post and HUD.
        if (superScene->half)
            blit(superScene->half.get(), x / 2, y / 2);
        blit(output, Uint32(w), Uint32(h));
    }

    std::size_t effect_texture_bytes() const noexcept {
        std::size_t bytes = cloudCoverage.texture ? cloud_coverage::edge * cloud_coverage::edge : 0;
        if (superScene)
            bytes += superScene->bytes;
        if (filters && filters->half) {
            const auto width = std::size_t(filters->width), height = std::size_t(filters->height);
            bytes += 4 * (((width + 1) / 2) * ((height + 1) / 2) +
                          ((width + 3) / 4) * ((height + 3) / 4) +
                          ((width + 7) / 8) * ((height + 7) / 8) +
                          ((width + 15) / 16) * ((height + 15) / 16));
        }
        if (emissionMrt && emissionMrt->color) {
            const auto pixels = std::size_t(emissionMrt->width) * emissionMrt->height;
            const std::size_t mult = emissionMrt->samplesTexture
                                         ? (std::size_t{1} << static_cast<unsigned>(emissionMrt->samples))
                                         : 0U;
            bytes += 4 * pixels * (1 + mult);
        }
        if (air) {
            bytes += 4 * std::size_t(air->width) * air->height;
            if (air->local.texture)
                bytes += 4 * air->tilePixels * air->tilePixels * scattering::tilesAcross * scattering::tilesAcross;
        }
        if (sceneDepth)
            bytes += 4 * std::size_t(sceneDepth->width) * sceneDepth->height;
        if (shadows)
            bytes += 4 * std::size_t(shadows->size) * shadows->size;
        return bytes;
    }
    void targets(int width, int height, SDL_GPUSampleCount count) {
        if (color && width == w && height == h && count == samples)
            return;
        const bool resize = !color || width != w || height != h;
        SDL_GPUTextureCreateInfo t{};
        t.type = SDL_GPU_TEXTURETYPE_2D;
        t.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
        t.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
        t.width = Uint32(width);
        t.height = Uint32(height);
        t.layer_count_or_depth = 1;
        t.num_levels = 1;
        t.sample_count = SDL_GPU_SAMPLECOUNT_1;
        const auto release = [this](SDL_GPUTexture *texture) { SDL_ReleaseGPUTexture(gpu, texture); };
        Texture newColor(resize ? SDL_CreateGPUTexture(gpu, &t) : nullptr, {gpu});
        if (resize && !newColor)
            fail("scene color target creation");
        t.sample_count = count;
        t.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
        Texture newSamples(count != SDL_GPU_SAMPLECOUNT_1 ? SDL_CreateGPUTexture(gpu, &t) : nullptr,
                           {gpu});
        if (count != SDL_GPU_SAMPLECOUNT_1 && !newSamples)
            fail("multisample color target creation");
        t.format = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
        t.usage = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET;
        Texture newDepth(SDL_CreateGPUTexture(gpu, &t), {gpu});
        if (!newDepth)
            fail("scene depth target creation");

        // All targets are valid before releasing any current attachment.
        // SDL defers releasing backing resources referenced by submitted frames.
        if (resize) {
            if (color)
                release(color);
            color = newColor.release();
        }
        if (sceneSamples)
            release(sceneSamples);
        if (depth)
            release(depth);
        sceneSamples = newSamples.release();
        depth = newDepth.release();
        w = width;
        h = height;
    }
    void configure_scene(int width, int height, SDL_GPUSampleCount count) {
        const auto release = [this](SDL_GPUGraphicsPipeline *p) {
            SDL_ReleaseGPUGraphicsPipeline(gpu, p);
        };
        const auto make = [&](Pass pass, bool packed = false) {
            return Pipeline(pipeline(pass, count, packed), {gpu});
        };
        auto world = make(Pass::world);
        auto translucent = make(Pass::translucent);
        auto packedWorld = make(Pass::world, true);
        auto water = make(Pass::translucent, true);
        auto sky = make(Pass::sky);
        auto foreground = make(Pass::foreground);
        targets(width, height, count);
        const auto replace = [&](SDL_GPUGraphicsPipeline *&current, Pipeline &next) {
            if (current)
                release(current);
            current = next.release();
        };
        replace(worldPipeline, world);
        replace(translucentPipeline, translucent);
        replace(terrainPipeline, packedWorld);
        replace(terrainWaterPipeline, water);
        replace(skyPipeline, sky);
        replace(foregroundPipeline, foreground);
        samples = count;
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
                        std::span<const DrawVertex> vertices, bool packedTerrain = false) {
        const auto size = static_cast<Uint32>(vertices.size() *
            (packedTerrain ? sizeof(TerrainVertex) : sizeof(DrawVertex)));
        const RenderTimer upload{measure(&RenderFrameTiming::terrain_upload_ms)};
        const bool small = size <= smallUploadBytes;
        auto slots = std::span{terrainUploads};
        auto pool = small ? slots.subspan(largeUploadSlots) : slots.first(largeUploadSlots);
        auto &next = small ? nextSmallUpload : nextLargeUpload;
        auto &staging = pool[next];
        // Wrapping the ring is the point where the CPU could overwrite
        // bytes still being read by a copy. Wait only for this slot.
        if (staging.fence) {
            const RenderTimer wait{measure(&RenderFrameTiming::terrain_fence_wait_ms)};
            if (!SDL_WaitForGPUFences(gpu, true, &staging.fence, 1))
                fail("terrain transfer wait");
            SDL_ReleaseGPUFence(gpu, staging.fence);
            staging.fence = nullptr;
        }
        if (size > staging.capacity) {
            const auto newCapacity = small ? smallUploadBytes : std::max<Uint32>(size, 1024 * 1024);
            const SDL_GPUTransferBufferCreateInfo info{SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD,
                                                       newCapacity, 0};
            auto *newBuffer = SDL_CreateGPUTransferBuffer(gpu, &info);
            if (!newBuffer)
                fail("terrain transfer allocation");
            if (staging.buffer)
                SDL_ReleaseGPUTransferBuffer(gpu, staging.buffer);
            staging.buffer = newBuffer;
            staging.capacity = newCapacity;
        }
        auto *mapped = SDL_MapGPUTransferBuffer(gpu, staging.buffer, false);
        if (!mapped)
            fail("terrain transfer map");
        if (packedTerrain) {
            std::transform(vertices.begin(), vertices.end(), static_cast<TerrainVertex *>(mapped),
                           pack_terrain_vertex);
        } else {
            std::memcpy(mapped, vertices.data(), size);
        }
        SDL_UnmapGPUTransferBuffer(gpu, staging.buffer);
        auto *command = SDL_AcquireGPUCommandBuffer(gpu);
        if (!command)
            fail("terrain command buffer");
        auto *pass = SDL_BeginGPUCopyPass(command);
        if (!pass) {
            SDL_CancelGPUCommandBuffer(command);
            fail("terrain copy pass");
        }
        const SDL_GPUTransferBufferLocation from{staging.buffer, 0};
        const SDL_GPUBufferRegion to{buffer, offset, size};
        // A section fills part of a persistent column. Cycling the destination
        // could lose the sections we already uploaded into the same buffer.
        SDL_UploadToGPUBuffer(pass, &from, &to, false);
        SDL_EndGPUCopyPass(pass);
        // The queue orders this copy before later draws. The fence protects staging reuse.
        staging.fence = SDL_SubmitGPUCommandBufferAndAcquireFence(command);
        if (!staging.fence)
            fail("terrain upload");
        next = (next + 1) % pool.size();
        if (timing_enabled)
            measured.terrain_upload_bytes += size;
    }
};
Renderer::Renderer(const std::string &title, const std::filesystem::path &shaders, int width,
                   int height, bool weather, Antialiasing antialiasing)
    : impl_(std::make_unique<Impl>()) {
    auto &i = *impl_;
    i.weather = weather;
    i.shaderRoot = shaders;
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
    // The historical "weather" switch selects the extended lighting shader.
    // It also gates optional effects. A capable device can still fail to
    // allocate them at the requested window size, handled in draw().
    i.graphicsStatus.surfaceSupported = weather;
    i.graphicsStatus.filtersSupported =
        weather &&
        SDL_GPUTextureSupportsFormat(i.gpu, sceneFormat, SDL_GPU_TEXTURETYPE_2D, filterUsage);
    const bool sampleableDepth =
        weather &&
        SDL_GPUTextureSupportsFormat(i.gpu, depthFormat, SDL_GPU_TEXTURETYPE_2D,
                                     sampledDepthUsage) &&
        SDL_GPUTextureSupportsSampleCount(i.gpu, depthFormat, SDL_GPU_SAMPLECOUNT_1);
    i.graphicsStatus.depthSupported = sampleableDepth;
    i.graphicsStatus.shadowsSupported = sampleableDepth;
    if (i.window) {
        if (!SDL_ClaimWindowForGPUDevice(i.gpu, i.window))
            fail("window GPU claim");
        SDL_SetGPUSwapchainParameters(i.gpu, i.window, SDL_GPU_SWAPCHAINCOMPOSITION_SDR,
                                      SDL_GPU_PRESENTMODE_VSYNC);
    }
    i.vertexShader = i.shader(shaders / nativeBackend.vertexFile, SDL_GPU_SHADERSTAGE_VERTEX,
                              nativeBackend.vertexEntry, 1, 0);
    i.fragmentShader = i.shader(
        shaders / (weather ? nativeBackend.weatherFile : nativeBackend.fragmentFile),
        SDL_GPU_SHADERSTAGE_FRAGMENT,
        weather ? nativeBackend.weatherEntry : nativeBackend.fragmentEntry, weather ? 1U : 0U, 2);
    i.uiPipeline = i.pipeline(Impl::Pass::ui, SDL_GPU_SAMPLECOUNT_1);
    i.load_font_atlas();
    SDL_GPUSamplerCreateInfo tiles{};
    tiles.mag_filter = SDL_GPU_FILTER_NEAREST;
    tiles.min_filter = SDL_GPU_FILTER_LINEAR;
    tiles.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_LINEAR;
    tiles.address_mode_u = tiles.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_REPEAT;
    tiles.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    tiles.max_lod = 4.F;
    i.voxelSampler = SDL_CreateGPUSampler(i.gpu, &tiles);
    if (!i.voxelSampler)
        fail("voxel texture sampler");
    set_voxel_texture_files({});
    i.configure_scene(width, height, scene_sample_count(i.gpu, initial_antialiasing(antialiasing)));
}
Renderer::~Renderer() = default;
void Renderer::set_voxel_texture_files(std::span<const std::filesystem::path> files, std::size_t firstDetailLayer, float strength) {
    if (!(strength>=0 && strength<=1)) throw std::invalid_argument("texture strength");
    if (files.size() > 127)
        throw std::invalid_argument("too many voxel texture layers");
    auto &i = *impl_;
    auto *replacement = load_voxel_texture_array(i.gpu, files, firstDetailLayer,strength);
    if (!replacement)
        fail("voxel texture upload");
    if (i.voxelTexture)
        SDL_ReleaseGPUTexture(i.gpu, i.voxelTexture);
    i.voxelTexture = replacement;
}
bool Renderer::set_backdrop(unsigned slot,const std::filesystem::path &file) {
    auto &i=*impl_;
    if (!slot || slot>i.backdrops.size()) return false;
    std::ifstream in(file,std::ios::binary|std::ios::ate);
    const auto length=in.tellg();
    if (length<33 || length>std::streamoff(16*1024*1024)) return false;
    std::vector<Uint8> blob(static_cast<std::size_t>(length));
    if(!in.seekg(0).read(reinterpret_cast<char*>(blob.data()),static_cast<std::streamsize>(length))) return false;
    const Uint32 w=voxel_png_u32(blob.data()+16), h=voxel_png_u32(blob.data()+20);
    if(!w || !h || w>4096 || h>4096 || w*h>8388608U || !valid_voxel_png_container(blob,w,h)) return false;
    int width{},height{};
    pngAllocationLimit=64U*1024*1024;
    std::unique_ptr<Uint8,decltype(&stbi_image_free)> pixels(
        stbi_load_from_memory(blob.data(),static_cast<int>(length),&width,&height,nullptr,4),stbi_image_free);
    pngAllocationLimit=65536U;
    if(!pixels || Uint32(width)!=w || Uint32(height)!=h) return false;
    SDL_GPUTextureCreateInfo info{};
    info.type=SDL_GPU_TEXTURETYPE_2D;
    info.format=SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    info.usage=SDL_GPU_TEXTUREUSAGE_SAMPLER;
    info.width=w; info.height=h; info.layer_count_or_depth=info.num_levels=1;
    auto release=[&](SDL_GPUTexture *p){SDL_ReleaseGPUTexture(i.gpu,p);};
    std::unique_ptr<SDL_GPUTexture,decltype(release)> image(SDL_CreateGPUTexture(i.gpu,&info),release);
    const Uint32 pitch=(w+63U)&~63U;
    SDL_GPUTransferBufferCreateInfo staging{SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD,pitch*h*4U,0};
    auto drop=[&](SDL_GPUTransferBuffer *p){SDL_ReleaseGPUTransferBuffer(i.gpu,p);};
    std::unique_ptr<SDL_GPUTransferBuffer,decltype(drop)> upload(SDL_CreateGPUTransferBuffer(i.gpu,&staging),drop);
    if(!image || !upload) return false;
    auto *dst=static_cast<Uint8*>(SDL_MapGPUTransferBuffer(i.gpu,upload.get(),false));
    if(!dst) return false;
    for(Uint32 y=0;y<h;++y) std::memcpy(dst+y*pitch*4,pixels.get()+y*w*4,w*4);
    SDL_UnmapGPUTransferBuffer(i.gpu,upload.get());
    auto *cmd=SDL_AcquireGPUCommandBuffer(i.gpu);
    if(!cmd) return false;
    auto *copy=SDL_BeginGPUCopyPass(cmd);
    if(!copy) {SDL_CancelGPUCommandBuffer(cmd);return false;}
    const SDL_GPUTextureTransferInfo from{upload.get(),0,pitch,h};
    SDL_GPUTextureRegion to{};
    to.texture=image.get(); to.w=w; to.h=h; to.d=1;
    SDL_UploadToGPUTexture(copy,&from,&to,false);
    SDL_EndGPUCopyPass(copy);
    if(!SDL_SubmitGPUCommandBuffer(cmd)) return false;
    auto &existing=i.backdrops[slot-1];
    if(existing.texture) release(existing.texture);
    existing={image.release(),w,h};
    return true;
}

void Renderer::prepare_window_targets() {
    auto &i = *impl_;
    int width{}, height{};
    if (!i.window || !SDL_SyncWindow(i.window) ||
        !SDL_GetWindowSizeInPixels(i.window, &width, &height) || width <= 0 || height <= 0)
        fail("window resize");
    i.targets(width, height, i.samples);
}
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
    const auto *layer = impl_->active_terrain_layer();
    const auto legacy = terrain_layer() == 0 ? impl_->terrainCount : 0U;
    return (legacy + (layer ? layer->publishedVertices : 0U)) / 3;
}
void Renderer::set_antialiasing(Antialiasing mode) {
    auto &i = *impl_;
    const auto count = scene_sample_count(i.gpu, mode);
    if (count != i.samples)
        i.configure_scene(i.w, i.h, count);
}
bool Renderer::supports_antialiasing(Antialiasing mode) const noexcept {
    const auto count = scene_sample_count(impl_->gpu, mode);
    switch (mode) {
    case Antialiasing::off: return true;
    case Antialiasing::msaa2: return count == SDL_GPU_SAMPLECOUNT_2;
    case Antialiasing::msaa4: return count == SDL_GPU_SAMPLECOUNT_4;
    case Antialiasing::msaa8: return count == SDL_GPU_SAMPLECOUNT_8;
    }
    return false;
}
int Renderer::antialias_samples() const noexcept {
    switch (impl_->samples) {
    case SDL_GPU_SAMPLECOUNT_8:
        return 8;
    case SDL_GPU_SAMPLECOUNT_4:
        return 4;
    case SDL_GPU_SAMPLECOUNT_2:
        return 2;
    default:
        return 1;
    }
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
void Renderer::set_terrain_layer(std::uint32_t layer) noexcept {
    impl_->selectedTerrainLayer = layer;
}
std::uint32_t Renderer::terrain_layer() const noexcept {
    return impl_->selectedTerrainLayer;
}

#include "terrain_visual_stage.inl"
void Renderer::upload_distant_patch(ColumnCoord first, std::span<const DrawVertex> vertices,
                                    Aabb bounds) {
    auto &i = *impl_;
    Impl::DistantPatch patch(i.gpu);
    const auto half = (bounds.max - bounds.min) * .5F;
    patch.center = bounds.min + half;
    patch.half = std::max({half.x, half.y, half.z});
    if (vertices.size() > std::numeric_limits<Uint32>::max() / sizeof(TerrainVertex))
        throw std::invalid_argument("invalid distant terrain vertex count");
    SDL_GPUBufferCreateInfo info{SDL_GPU_BUFFERUSAGE_VERTEX,
                                 static_cast<Uint32>(vertices.size() * sizeof(TerrainVertex)), 0};
    patch.buffer.reset(SDL_CreateGPUBuffer(i.gpu, &info));
    if (!patch.buffer)
        fail("distant patch allocation");
    i.upload_terrain(patch.buffer.get(), 0, vertices, true);
    // Only replace the resident record after submitting the new buffer.
    // SDL keeps the old buffer alive while any earlier frame uses it.
    i.terrainLayers[i.selectedTerrainLayer].distant.insert_or_assign(first, std::move(patch));
}
void Renderer::set_distant_ranges(ColumnCoord first, std::span<const DistantDrawRange> ranges) {
    auto &patch = impl_->terrainLayers.at(terrain_layer()).distant.at(first);
    if (ranges.size() > patch.ranges.size())
        throw std::invalid_argument("too many distant draws for patch");
    std::copy(ranges.begin(), ranges.end(), patch.ranges.begin());
    patch.rangeCount = ranges.size();
}
void Renderer::remove_distant_patch(ColumnCoord first) noexcept {
    if (auto *layer = impl_->active_terrain_layer()) {
        layer->distant.erase(first);
        impl_->prune_terrain_layer();
    }
}
std::size_t Renderer::streamed_terrain_bytes() const noexcept {
    return impl_->streamedBytes;
}
void Renderer::begin_frame_timing(bool enabled) noexcept {
    impl_->timing_enabled = enabled;
    if (enabled)
        impl_->measured = {};
}
RenderFrameTiming Renderer::frame_timing() const noexcept {
    return impl_->timing_enabled ? impl_->measured : RenderFrameTiming{};
}
GraphicsStatus Renderer::graphics_status() const noexcept {
    return impl_->graphicsStatus;
}
void Renderer::draw(const CameraView &camera, const DrawList &scene, const DrawList &ui,
                    std::span<const DrawVertex> translucent,
                    std::span<const DrawVertex> clouds,
                    std::span<const DrawVertex> foreground,
                    std::span<const DrawVertex> behindTransparentTerrain) {
    auto &i = *impl_;
    const bool validProfile = is_valid_graphics_profile(camera.graphics);
    auto profile = i.weather && validProfile ? camera.graphics : GraphicsProfile{};
    i.graphicsStatus.failure = {};
    if (!validProfile)
        i.graphicsStatus.failure = "Invalid graphics profile";
    if (!i.weather)
        clouds = {};
    const auto &sky = camera.altitudeSky;
    const bool useBank = i.weather && nativeBackend.format == SDL_GPU_SHADERFORMAT_SPIRV &&
                         sky.horizonDip > 0 && sky.limbWidth > 0 && sky.bankScale > 0 &&
                         sky.bankRelief > 0 && i.prepare_cloud_coverage();
    // Pack all transient geometry into one upload. These starts are vertex
    // indices for SDL_DrawGPUPrimitives. Only the copy uses byte counts.
    // The first six vertices form the sky quad, so scene starts at 6.
    const auto behindTerrainStart = scene.vertices.size() + 6;
    const auto translucentStart = behindTerrainStart + behindTransparentTerrain.size();
    const auto cloudStart = translucentStart + translucent.size();
    const auto foregroundStart = cloudStart + clouds.size();
    const auto uiStart = foregroundStart + foreground.size();
    const auto count = uiStart + ui.vertices.size();
    if (count > 1000000)
        throw std::runtime_error("BIRCH_BUDGET: frame geometry exceeds one million vertices");
    i.ensure(Uint32(std::max<std::size_t>(count, 1) * sizeof(DrawVertex)));
    auto *cmd = SDL_AcquireGPUCommandBuffer(i.gpu);
    if (!cmd)
        fail("command buffer");
    SDL_GPUTexture *swap = nullptr;
    Uint32 sw = Uint32(i.w), sh = Uint32(i.h);
    if (i.window) {
        {
            const RenderTimer wait{i.measure(&RenderFrameTiming::swapchain_wait_ms)};
            if (!SDL_WaitAndAcquireGPUSwapchainTexture(cmd, i.window, &swap, &sw, &sh))
                fail("swapchain acquisition");
        }
        if (!swap) {
            {
                const RenderTimer submit{i.measure(&RenderFrameTiming::submit_ms)};
                SDL_SubmitGPUCommandBuffer(cmd);
            }
            SDL_Delay(10); // Minimized windows must not busy-spin.
            return;
        }
        i.targets(int(sw), int(sh), i.samples);
    }
    // Resolve the requested effects against this frame's actual targets.
    // Only the local profile changes on failure. The caller can compare
    // graphicsStatus.active with the original request in camera.graphics.
    const auto has_image = [&](unsigned slot) {
        return slot && slot <= i.backdrops.size() && i.backdrops[slot - 1].texture;
    };
    const bool hasBackdrop = has_image(ui.backdrop);
    if (hasBackdrop)
        profile = {};
    if (profile.air.steps && (nativeBackend.format != SDL_GPU_SHADERFORMAT_SPIRV ||
                              !i.graphicsStatus.filtersSupported)) {
        profile.air = {};
        i.graphicsStatus.failure = "Light scattering unavailable on this backend";
    }
    if (!profile.air.steps)
        i.airFailed = {};
    const auto needsDepth = [&] {
        return profile.air.steps || profile.distanceBlur > 0.F || profile.outlines > 0.F ||
               profile.contactOcclusion > 0.F;
    };
    if (needsDepth()) {
        if (!i.graphicsStatus.depthSupported || !i.prepare_scene_depth(sw, sh)) {
            profile.air = {};
            profile.distanceBlur = profile.outlines = profile.contactOcclusion = 0.F;
            i.graphicsStatus.failure = "Scene depth resources unavailable";
        }
    } else {
        i.depthInitFailed = false;
        i.depthSizeFailed = {};
    }
    bool blurUi = !ui.blurRegions.empty() && !ui.vertices.empty();
    bool blendBackdrop = hasBackdrop && !ui.backdropLayers.empty();
    if (blurUi || blendBackdrop || profile.bloom > 0.F || profile.softBlend > 0.F ||
        profile.distanceBlur > 0.F) {
        if (!i.graphicsStatus.filtersSupported || !i.prepare_filters(sw, sh)) {
            blurUi = blendBackdrop = false;
            profile.bloom = profile.softBlend = profile.distanceBlur = 0.F;
            i.graphicsStatus.failure = "Color filter resources unavailable";
        }
    } else {
        i.filterInitFailed = false;
        i.filterSizeFailed = {};
    }
    const auto requestedSize = profile.sunMapOverride          ? profile.sunMapOverride
                               : profile.highResolutionShadows ? highShadowSize
                                                               : standardShadowSize;
    auto shadow = profile.shadows > 0.F ? sun_shadow_view(camera, profile.shadows, requestedSize)
                                        : std::nullopt;
    if (shadow && (!i.graphicsStatus.shadowsSupported || !i.prepare_shadows(requestedSize))) {
        shadow.reset();
        i.graphicsStatus.failure = "Sun shadow resources unavailable";
    } else if (shadow && i.shadows->size != requestedSize) {
        shadow = sun_shadow_view(camera, profile.shadows, i.shadows->size);
        i.graphicsStatus.failure = "Using reduced shadow resolution";
    }
    profile.highResolutionShadows = shadow && i.shadows->size >= highShadowSize;
    profile.sunMapOverride = shadow && i.shadows->size > highShadowSize ? i.shadows->size : 0U;
    if (profile.shadows == 0.F)
        i.shadowSamplesFailed.reset();
    profile.shadows = shadow ? shadow->strength : 0.F;
    bool useMrt = profile.bloom > 0.F && profile.bloomMode == BloomMode::emissionMrt;
    if (useMrt && !i.prepare_emission_mrt(sw, sh, shadow.has_value())) {
        useMrt = false;
        profile.bloomMode = BloomMode::chromaAwareSdr;
    } else if (!useMrt) {
        i.mrtSizeFailed = {};
    }
    scattering::Plan scatteringPlan;
    bool drawAir = false;
    if (profile.air.steps && profile.air.density > 0.F) {
        scatteringPlan.prepare(camera, profile.air, float(sw) / float(sh));
        if (shadow) {
            auto &data = scatteringPlan.frame;
            data.sunVP = shadow->vp;
            const auto &key = camera.atmosphere.key;
            data.sunDir = shadow->atmosphere ? camera.atmosphere.sun
                                             : scattering::Vector{-.431F, .861F, -.267F, 0.F};
            const auto gain = .8F * shadow->strength;
            const auto tint =
                shadow->atmosphere ? Vec3{key[0], key[1], key[2]} : Vec3{1, .90F, .76F};
            data.sunlight = scattering::vector(tint * gain, gain);
        }
        if (scatteringPlan.views && !shadow && !i.prepare_shadows(0)) {
            scatteringPlan.views = 0;
            profile.air.localViews = 0;
            i.graphicsStatus.failure = "Local shadow resources unavailable";
        }
        if (shadow || scatteringPlan.views) {
            const auto d = profile.air.divisor;
            drawAir = i.prepare_air((sw + d - 1) / d, (sh + d - 1) / d, scatteringPlan.views ? profile.air.tilePixels : 0U);
            if (!drawAir) {
                profile.air = {};
                i.graphicsStatus.failure = "Light scattering resources unavailable";
            }
        }
    }
    i.graphicsStatus.localShadowViews = drawAir ? scatteringPlan.views : 0;
    i.graphicsStatus.scatteringPasses = 0;
    auto *scaled = hasBackdrop ? nullptr : i.prepare_scale(sw, sh, profile.scenePercent, useMrt);
    const auto effectiveScale = scaled ? scaled->percent : 100U;
    if (profile.scenePercent != effectiveScale)
        i.graphicsStatus.failure = "Reduced render scale for available memory or texture limits";
    profile.scenePercent = effectiveScale;
    i.graphicsStatus.active = profile;
    i.graphicsStatus.cachedTextureBytes = i.effect_texture_bytes();
    i.graphicsStatus.filterPasses = i.graphicsStatus.depthDraws = i.graphicsStatus.shadowDraws = 0;
    if (count) {
        // We replace the entire used range each frame. Passing cycle=true
        // here and on the upload lets SDL use fresh backing memory if a
        // previous frame still reads the transfer or vertex buffer.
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
        std::copy(behindTransparentTerrain.begin(), behindTransparentTerrain.end(), dst + behindTerrainStart);
        std::copy(translucent.begin(), translucent.end(), dst + translucentStart);
        std::copy(clouds.begin(), clouds.end(), dst + cloudStart);
        std::copy(foreground.begin(), foreground.end(), dst + foregroundStart);
        std::copy(ui.vertices.begin(), ui.vertices.end(), dst + uiStart);
        SDL_UnmapGPUTransferBuffer(i.gpu, i.transfer);
        auto *cp = SDL_BeginGPUCopyPass(cmd);
        SDL_GPUTransferBufferLocation from{i.transfer, 0};
        SDL_GPUBufferRegion to{i.dynamic, 0, Uint32(count * sizeof(DrawVertex))};
        SDL_UploadToGPUBuffer(cp, &from, &to, true);
        SDL_EndGPUCopyPass(cp);
    }
    const float aspect = float(sw) / float(sh);
    FrameUniforms uniform{viewProjection(camera, aspect, DepthOrder::reversed),
                          {camera.eye.x, camera.eye.y, camera.eye.z, 1},
                          {0, camera.haze_scale, 0, 0}};
    const Matrix worldVP = uniform.vp;
    const Frustum frustum = frustumPlanes(worldVP);
    const auto *terrainLayer = i.active_terrain_layer();
    const SDL_GPUBufferBinding dyn{i.dynamic, 0};
    // The main depth attachment can be multisampled and is discarded at
    // pass end. Effects read separate single-sample maps. Both use forward
    // depth and graphics_depth.frag to exclude translucent surfaces.
    const auto drawDepth = [&](const Impl::DepthMap &map, const Matrix &vp, const Frustum &bounds,
                               bool shadowMap, int tile = -1) {
        SDL_GPUDepthStencilTargetInfo target{};
        target.texture = map.texture.get();
        target.clear_depth = 1.F;
        target.load_op = tile > 0 ? SDL_GPU_LOADOP_LOAD : SDL_GPU_LOADOP_CLEAR;
        target.store_op = SDL_GPU_STOREOP_STORE;
        target.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
        target.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
        auto *pass = SDL_BeginGPURenderPass(cmd, nullptr, 0, &target);
        if (!pass)
            fail("sampleable depth pass");
        if (tile >= 0) {
            const int side = int(i.air->tilePixels);
            const SDL_Rect scissor{tile % 4 * side, tile / 4 * side, side, side};
            const SDL_GPUViewport viewport{
                float(scissor.x), float(scissor.y), float(side), float(side), 0, 1};
            SDL_SetGPUViewport(pass, &viewport);
            SDL_SetGPUScissor(pass, &scissor);
        }
        FrameUniforms depthUniform = uniform;
        depthUniform.vp = vp;
        SDL_PushGPUVertexUniformData(cmd, 0, &depthUniform, sizeof(depthUniform));
        unsigned draws = 0;
        if (terrainLayer) {
            SDL_BindGPUGraphicsPipeline(pass, map.packed.get());
            if (!shadowMap)
                draws += Impl::draw_distant(pass, bounds, *terrainLayer);
            draws += Impl::draw_columns(pass, bounds, *terrainLayer);
            // Stop the view ray at the surface, even with a much deeper lake bed.
            if (drawAir && !shadowMap) {
                SDL_BindGPUGraphicsPipeline(pass, i.air->water.get());
                draws += Impl::draw_columns(pass, bounds, *terrainLayer, true);
            }
        }
        SDL_BindGPUGraphicsPipeline(pass, map.world.get());
        if (i.terrain && i.selectedTerrainLayer == 0)
            draws += Impl::draw_ranges(pass, bounds, i.terrain, i.ranges);
        SDL_BindGPUVertexBuffers(pass, 0, &dyn, 1);
        if (shadowMap) {
            // Casters refer to triangles in the caller's scene list. Validate
            // there before translating past the sky quad in the GPU buffer.
            for (const auto &range : camera.shadowCasters) {
                if (!range.count || range.first % 3 || range.count % 3 ||
                    range.first > scene.vertices.size() ||
                    range.count > scene.vertices.size() - range.first)
                    continue;
                SDL_DrawGPUPrimitives(pass, Uint32(range.count), 1, Uint32(range.first + 6), 0);
                ++draws;
            }
        } else {
            if (!scene.vertices.empty()) {
                SDL_DrawGPUPrimitives(pass, Uint32(scene.vertices.size()), 1, 6, 0);
                ++draws;
            }
            if (drawAir && camera.waterVertices && camera.waterVertices <= translucent.size() &&
                camera.waterVertices % 3 == 0) {
                SDL_BindGPUGraphicsPipeline(pass, i.air->flowing.get());
                SDL_DrawGPUPrimitives(pass, Uint32(camera.waterVertices), 1,
                                      Uint32(translucentStart), 0);
                SDL_BindGPUGraphicsPipeline(pass, map.world.get());
            }
            if (!foreground.empty()) {
                // Preserve the projected foreground without relying on its
                // depth interval or the camera's haze multiplier.
                depthUniform.vp = ortho(float(sw), float(sh));
                depthUniform.vp[10] = 0;
                depthUniform.params[0] = 1;
                SDL_PushGPUVertexUniformData(cmd, 0, &depthUniform, sizeof(depthUniform));
                SDL_DrawGPUPrimitives(pass, Uint32(foreground.size()), 1, Uint32(foregroundStart),
                                      0);
                ++draws;
            }
        }
        SDL_EndGPURenderPass(pass);
        return draws;
    };
    if (needsDepth())
        i.graphicsStatus.depthDraws = drawDepth(i.sceneDepth->map,
            viewProjection(camera, aspect, DepthOrder::forward), frustum, false);
    // A caster outside the camera view can still shade a visible surface.
    if (shadow)
        i.graphicsStatus.shadowDraws =
            drawDepth(i.shadows->map, shadow->vp, frustumPlanes(shadow->vp), true);

    for (unsigned tile = 0; tile < i.graphicsStatus.localShadowViews; ++tile) {
        const auto &vp = scatteringPlan.frame.localVP[tile];
        i.graphicsStatus.shadowDraws +=
            drawDepth(i.air->local, vp, frustumPlanes(vp), true, int(tile));
    }

    // The GPU queue orders these writes after the previous frame's blits.
    // Reuse one set of supersampled attachments. Cycling a full set for each
    // in-flight frame would multiply the memory estimate in prepare_scale.
    const bool cycleScene = scaled == nullptr;
    SDL_GPUColorTargetInfo colorTargets[2]{};
    auto *sceneColor = scaled ? scaled->color.get() : i.color;
    auto *msaa = scaled ? scaled->msaa.get() : i.sceneSamples;
    colorTargets[0].texture = msaa ? msaa : sceneColor;
    colorTargets[0].clear_color = {.66F, .82F, .83F, 1};
    colorTargets[0].load_op = SDL_GPU_LOADOP_CLEAR;
    colorTargets[0].store_op = msaa ? SDL_GPU_STOREOP_RESOLVE : SDL_GPU_STOREOP_STORE;
    colorTargets[0].resolve_texture = msaa ? sceneColor : nullptr;
    colorTargets[0].cycle_resolve_texture = cycleScene && msaa != nullptr;
    colorTargets[0].cycle = cycleScene;
    if (useMrt) {
        auto *emSamples = scaled ? scaled->emissionMsaa.get() : i.emissionMrt->samplesTexture.get();
        auto *emResolved = scaled ? scaled->emission.get() : i.emissionMrt->color.get();
        colorTargets[1].texture = emSamples ? emSamples : emResolved;
        colorTargets[1].clear_color = {0, 0, 0, 0};
        colorTargets[1].load_op = SDL_GPU_LOADOP_CLEAR;
        colorTargets[1].store_op = emSamples ? SDL_GPU_STOREOP_RESOLVE : SDL_GPU_STOREOP_STORE;
        colorTargets[1].resolve_texture = emSamples ? emResolved : nullptr;
        colorTargets[1].cycle_resolve_texture = cycleScene && emSamples != nullptr;
        colorTargets[1].cycle = cycleScene;
    }
    SDL_GPUDepthStencilTargetInfo depth{};
    depth.texture = scaled ? scaled->depth.get() : i.depth;
    depth.clear_depth = 0;
    depth.load_op = SDL_GPU_LOADOP_CLEAR;
    depth.store_op = SDL_GPU_STOREOP_DONT_CARE;
    depth.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
    depth.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
    depth.cycle = cycleScene;
    auto *pass = SDL_BeginGPURenderPass(cmd, colorTargets, useMrt ? 2U : 1U, &depth);
    if (!pass)
        fail("render pass");
    uniform.vp = ortho(float(sw), float(sh));
    uniform.params[0] = 2; // Sky rays are in the normal attribute of the fullscreen quad.
    SDL_PushGPUVertexUniformData(cmd, 0, &uniform, sizeof(uniform));
    if (i.weather) {
        SceneFragmentUniforms fragment{camera.atmosphere};
        if (i.graphicsStatus.localShadowViews) {
            const auto &data = scatteringPlan.frame;
            fragment.localVP = data.localVP;
            fragment.localPosition = data.position;
            for (unsigned n = 0; n < scatteringPlan.sources; ++n)
                fragment.localTile[n] = {data.tint[n][3], data.cone[n][1], 0, 0};
        }
        const auto &a = camera.altitudeSky;
        if (useBank) {
            fragment.limb = {a.horizonDip, a.limbWidth, a.starGain, a.extinction};
            fragment.bank = {a.bankHeight, a.bankRelief, a.bankSlope, a.bankScale};
            fragment.drift = {a.displacement.x, a.displacement.y, a.displacement.z, a.immersion};
            fragment.scatterLow = {a.shadow.x, a.shadow.y, a.shadow.z, 0};
            fragment.scatterHigh = {a.sunlight.x, a.sunlight.y, a.sunlight.z, 0};
        }
        fragment.surfaceStyle = {profile.saturation, profile.darkWarmth, profile.lightWarmth,
                                 profile.lift};
        fragment.graphicsEffects[0] = profile.banding;
        if (shadow) {
            fragment.shadowVP = shadow->vp;
            fragment.graphicsEffects[1] = shadow->strength;
            fragment.graphicsEffects[2] = shadow->atmosphere ? 1.F : 0.F;
        }
        fragment.surface[0] = camera.waterMotion ? 1.F : 0.F;
        fragment.surface[1] = std::isfinite(camera.surfaceSeconds) ? camera.surfaceSeconds : 0.F;
        if (camera.lighting) {
            const auto &v = *camera.lighting;
            const auto pos = [](const PointLight &light) {
                return std::array{light.position.x, light.position.y, light.position.z, light.radius};
            };
            const auto tint = [&](const PointLight &light) {
                const auto color = light.color * (i.graphicsStatus.localShadowViews
                                                      ? scatteringPlan.fixture_gain(light)
                                                      : light.unshadowedGain);
                return std::array{color.x, color.y, color.z, light.worldSpace ? 1.F : 0.F};
            };
            fragment.volumeMin = {v.bounds.min.x, v.bounds.min.y, v.bounds.min.z, 1.F};
            fragment.volumeMax = {v.bounds.max.x, v.bounds.max.y, v.bounds.max.z, v.ambient};
            if (v.hazeDensity > 0.F && std::isfinite(v.hazeDensity) && finite(v.hazeColor))
                fragment.haze = {v.hazeColor.x, v.hazeColor.y, v.hazeColor.z, v.hazeDensity};
            std::size_t activeLights = 0;
            // Pack valid lamps contiguously. scene.frag loops to surfaceParams.z
            // per fragment and skips the outdoor loop entirely unless at least
            // one lamp can light surfaces outside the volume.
            for (const auto &light : v.lights) {
                if (!(light.radius > 0.F) || !std::isfinite(light.radius) ||
                    !finite(light.position) || !finite(light.color))
                    continue;
                fragment.lightPosition[activeLights] = pos(light);
                fragment.lightColor[activeLights++] = tint(light);
                if (light.worldSpace)
                    fragment.graphicsEffects[3] = 1.F;
            }
            fragment.surface[2] = static_cast<float>(activeLights);
            if (v.skyFalloff > 0 && std::isfinite(v.skyFalloff) && v.bounds.max.z > v.bounds.min.z) {
                fragment.surface[3] = v.skyFalloff;
                for (std::size_t sample=0; sample<v.roof.size(); ++sample)
                    fragment.roof[sample] = {v.roof[sample].edgeX, v.roof[sample].topY, 0, 0};
            }
        }
        if (camera.spotlight) {
            const auto &spot = *camera.spotlight;
            const auto &light = spot.light;
            fragment.spotPosition = {light.position.x, light.position.y, light.position.z, light.radius};
            fragment.spotAxis = {spot.direction.x, spot.direction.y, spot.direction.z, spot.outerCos};
            fragment.spotColor = {light.color.x, light.color.y, light.color.z, spot.innerCos};
        }
        std::size_t activeDynamic = 0;
        const auto pushDynamic = [&](const PointLight &light) {
            if (activeDynamic >= kMaxDynamicPointLights || !(light.radius > 0.F) ||
                !std::isfinite(light.radius) || !finite(light.position) || !finite(light.color))
                return;
            fragment.dynamicPosition[activeDynamic] = {light.position.x, light.position.y,
                                                       light.position.z, light.radius};
            fragment.dynamicColor[activeDynamic++] = {light.color.x, light.color.y, light.color.z,
                                                      0.F};
        };
        for (const auto &light : camera.point_lights())
            pushDynamic(light);
        const bool fgEnabled = camera.foregroundLighting.enabled &&
                               finite(camera.foregroundLighting.worldAnchor) &&
                               std::isfinite(camera.foregroundLighting.ambientFloor) &&
                               std::isfinite(camera.foregroundLighting.localLightGain) &&
                               std::isfinite(camera.foregroundLighting.sunGain);
        fragment.lightingExt = {static_cast<float>(activeDynamic), profile.emissiveFogScale,
                                profile.localLightSoftCap, fgEnabled ? 1.F : 0.F};
        if (fgEnabled) {
            const auto &fg = camera.foregroundLighting;
            fragment.foregroundAnchor = {fg.worldAnchor.x, fg.worldAnchor.y, fg.worldAnchor.z,
                                         std::clamp(fg.ambientFloor, 0.F, 1.F)};
            fragment.foregroundParams = {std::clamp(fg.localLightGain, 0.F, 4.F),
                                         std::clamp(fg.sunGain, 0.F, 2.F), 0.F, 0.F};
        }
        SDL_PushGPUFragmentUniformData(cmd, 0, &fragment, sizeof(fragment));
    }
    SDL_BindGPUGraphicsPipeline(pass, useMrt ? i.emissionMrt->sky.get() : i.skyPipeline);
    i.bind_atlas(pass, false, useBank);
    SDL_GPUBufferBinding background{i.dynamic, 0};
    SDL_BindGPUVertexBuffers(pass, 0, &background, 1);
    SDL_DrawGPUPrimitives(pass, 6, 1, 0, 0);
    if (!clouds.empty()) {
        // The weather lies above all playable terrain. Drawing it between sky
        // and solids gives it an independent far plane and lets land occlude it.
        auto cloudCamera = camera;
        cloudCamera.far_distance = kMaxCloudDistance;
        uniform.vp = viewProjection(cloudCamera, aspect, DepthOrder::reversed);
        uniform.params[0] = 4;
        SDL_PushGPUVertexUniformData(cmd, 0, &uniform, sizeof(uniform));
        SDL_DrawGPUPrimitives(pass, Uint32(clouds.size()), 1, Uint32(cloudStart), 0);
    }
    // Halving reversed depth preserves the D32 mantissa for the world. Keep
    // the upper half for projected models, with a gap at the near clip plane.
    const auto setDepthRange = [&](float nearZ, float farZ) {
        const SDL_GPUViewport viewport{0, 0, float(scaled ? scaled->width : sw),
                                      float(scaled ? scaled->height : sh), nearZ, farZ};
        SDL_SetGPUViewport(pass, &viewport);
    };
    if (!foreground.empty())
        setDepthRange(0.F, .5F);
    uniform.vp = worldVP;
    uniform.params[0] = 0;
    SDL_PushGPUVertexUniformData(cmd, 0, &uniform, sizeof(uniform));
    // Streamed columns and patches share the 20-byte layout. Switch back
    // to 40-byte DrawVertex before set_world geometry and dynamic draws.
    const bool mapped = shadow.has_value() || i.graphicsStatus.localShadowViews;
    auto *packedPipe =
        useMrt ? (mapped ? i.emissionMrt->shadowPacked.get() : i.emissionMrt->packed.get())
               : (mapped ? i.shadows->packed.get() : i.terrainPipeline);
    auto *worldPipe = useMrt
                          ? (mapped ? i.emissionMrt->shadowWorld.get() : i.emissionMrt->world.get())
                          : (mapped ? i.shadows->world.get() : i.worldPipeline);
    auto *transPipe = useMrt ? (mapped ? i.emissionMrt->shadowTranslucent.get()
                                       : i.emissionMrt->translucent.get())
                             : (mapped ? i.shadows->translucent.get() : i.translucentPipeline);
    auto *waterPipe = useMrt
                          ? (mapped ? i.emissionMrt->shadowWater.get() : i.emissionMrt->water.get())
                          : (mapped ? i.shadows->water.get() : i.terrainWaterPipeline);
    SDL_BindGPUGraphicsPipeline(pass, packedPipe);
    i.bind_atlas(pass, mapped, useBank);
    if (terrainLayer) {
        Impl::draw_distant(pass, frustum, *terrainLayer);
        Impl::draw_columns(pass, frustum, *terrainLayer);
    }
    SDL_BindGPUGraphicsPipeline(pass, worldPipe);
    i.bind_atlas(pass, mapped, useBank);
    if (i.terrain && i.selectedTerrainLayer == 0)
        Impl::draw_ranges(pass, frustum, i.terrain, i.ranges);
    SDL_BindGPUVertexBuffers(pass, 0, &dyn, 1);
    if (!scene.vertices.empty())
        SDL_DrawGPUPrimitives(pass, Uint32(scene.vertices.size()), 1, 6, 0);
    if (!behindTransparentTerrain.empty()) {
        SDL_BindGPUGraphicsPipeline(pass, transPipe);
        i.bind_atlas(pass, mapped, useBank);
        SDL_DrawGPUPrimitives(pass, Uint32(behindTransparentTerrain.size()), 1, Uint32(behindTerrainStart), 0);
    }
    // Draw the connected water surface after the bed, banks and wildlife so
    // it blends with the scene behind it and respects foreground depth.
    SDL_BindGPUGraphicsPipeline(pass, waterPipe);
    i.bind_atlas(pass, mapped, useBank);
    if (terrainLayer)
        Impl::draw_columns(pass, frustum, *terrainLayer, true);
    if (!translucent.empty()) {
        SDL_BindGPUGraphicsPipeline(pass, transPipe);
        i.bind_atlas(pass, mapped, useBank);
        SDL_BindGPUVertexBuffers(pass, 0, &dyn, 1);
        SDL_DrawGPUPrimitives(pass, Uint32(translucent.size()), 1, Uint32(translucentStart), 0);
    }
    if (!foreground.empty()) {
        setDepthRange(.51F, 1.F);
        uniform.vp = ortho(float(sw), float(sh));
        // Callers supply 0 at the front and 1 at the back. Convert to
        // reversed Z before the viewport puts the model above the world.
        uniform.vp[10] = -1.F;
        uniform.vp[14] = 1.F;
        uniform.params[0] = 1;
        SDL_PushGPUVertexUniformData(cmd, 0, &uniform, sizeof(uniform));
        SDL_BindGPUGraphicsPipeline(pass, useMrt ? i.emissionMrt->foreground.get() : i.foregroundPipeline);
        i.bind_atlas(pass);
        SDL_BindGPUVertexBuffers(pass, 0, &dyn, 1);
        SDL_DrawGPUPrimitives(pass, Uint32(foreground.size()), 1, Uint32(foregroundStart), 0);
    }
    SDL_EndGPURenderPass(pass);
    if (scaled) {
        i.resolve_scale(cmd, sceneColor, i.color);
        if (useMrt)
            i.resolve_scale(cmd, scaled->emission.get(), i.emissionMrt->color.get());
    }
    // The camera map contains single-sample forward depths even for reversed-Z
    // MSAA scenes. Composite after resolve and before bloom and all HUD draws.
    if (profile.contactOcclusion > 0.F) {
        const float focalPixels = .5F * float(sh) / std::tan(camera.fov_deg * pi / 360.F);
        i.filter_pass(cmd, i.color, i.fontCoverage, i.sceneDepth->composite.get(),
                      {5, profile.contactOcclusion, focalPixels, camera.far_distance}, true,
                      i.sceneDepth->map.texture.get(), i.sceneDepth->nearest.get());
    }
    if (drawAir)
        i.scatter(cmd, scatteringPlan.frame, shadow.has_value(), scatteringPlan.views > 0);
    // Each composite updates i.color. Distance blur therefore sees bloom,
    // while outlines stay sharp. Both blur controls share one filter run.
    if (profile.bloom > 0.F) {
        if (profile.bloomMode == BloomMode::legacyLuma) {
            i.run_filter(cmd, true, false);
            i.filter_pass(cmd, i.color, i.filters->half.get(), i.filters->bloom.get(),
                          {3, profile.bloom, 0, 0}, true);
        } else {
            i.run_bloom_pyramid(cmd, useMrt ? i.emissionMrt->color.get() : i.color, !useMrt);
            // Multi-mip pyramid accumulates 4 scales into half; scale composite gain
            // so wide glows stay lush without blowing out cores.
            i.filter_pass(cmd, i.color, i.filters->half.get(), i.filters->bloom.get(),
                          {3, profile.bloom * .62F, 0, 0}, true);
        }
    }
    if (profile.softBlend > 0.F || profile.distanceBlur > 0.F) {
        i.run_filter(cmd, false);
        if (profile.distanceBlur > 0.F) {
            i.filter_pass(cmd, i.color, i.filters->half.get(), i.sceneDepth->composite.get(),
                          {2, profile.softBlend, profile.distanceBlur, camera.far_distance}, true,
                          i.sceneDepth->map.texture.get(), i.sceneDepth->nearest.get());
        } else {
            i.filter_pass(cmd, i.color, i.filters->half.get(), i.filters->soft.get(),
                          {2, profile.softBlend, 0, 0}, true);
        }
    }
    if (profile.outlines > 0.F) {
        // Op 4 reads only depth. Fill image slot 0 with a valid texture
        // that cannot alias the color attachment being written.
        i.filter_pass(cmd, i.color, i.fontCoverage, i.sceneDepth->composite.get(),
                      {4, profile.outlines, 0, camera.far_distance}, true,
                      i.sceneDepth->map.texture.get(), i.sceneDepth->nearest.get());
    }
    const auto image_crop = [&](unsigned slot, Uint32 w, Uint32 h) {
        const auto &bg = i.backdrops[slot - 1];
        SDL_GPUBlitRegion crop{};
        crop.texture = bg.texture;
        crop.w = Uint32(std::clamp<Uint64>(Uint64(bg.h) * w / h, 1, bg.w));
        crop.h = Uint32(std::clamp<Uint64>(Uint64(bg.w) * h / w, 1, bg.h));
        crop.x = (bg.w - crop.w) / 2;
        crop.y = (bg.h - crop.h) / 2;
        return crop;
    };
    const auto blit_image = [&](unsigned slot, Uint32 x, Uint32 y, Uint32 w, Uint32 h,
                                SDL_GPULoadOp load) {
        if (!has_image(slot) || !w || !h || x >= sw || y >= sh || w > sw - x || h > sh - y)
            return;
        SDL_GPUBlitInfo b{};
        b.source = image_crop(slot, w, h);
        b.destination.texture = i.color;
        b.destination.x = x;
        b.destination.y = y;
        b.destination.w = w;
        b.destination.h = h;
        b.load_op = load;
        b.filter = SDL_GPU_FILTER_LINEAR;
        SDL_BlitGPUTexture(cmd, &b);
    };
    if (hasBackdrop)
        blit_image(ui.backdrop, 0, 0, sw, sh, SDL_GPU_LOADOP_DONT_CARE);
    if (blendBackdrop) {
        for (const auto &layer : ui.backdropLayers) {
            if (!has_image(layer.slot) || !(layer.opacity > 0.F))
                continue;
            // Map the same source crop as the opaque blit onto the drawable.
            // This keeps both images aligned without a full-size scratch texture.
            const auto &bg = i.backdrops[layer.slot - 1];
            const auto crop = image_crop(layer.slot, sw, sh);
            const float sx = float(sw) / crop.w, sy = float(sh) / crop.h;
            const SDL_GPUViewport viewport{
                -float(crop.x) * sx, -float(crop.y) * sy, bg.w * sx, bg.h * sy, 0, 1};
            i.filter_pass(cmd, i.color, bg.texture, i.filters->soft.get(),
                          {2, std::min(layer.opacity, 1.F), 0, 0}, true, nullptr, nullptr, {},
                          &viewport);
        }
    }
    if (blurUi) {
        i.run_filter(cmd, false);
        // Broaden the kernel for fading backdrops without softening ordinary HUD cards.
        // Reuse the two filter targets so the wider blur needs no extra textures.
        if (hasBackdrop && std::ranges::any_of(ui.blurRegions, &DrawList::BlurRegion::fadeRight)) {
            auto *half = i.filters->half.get();
            auto *quarter = i.filters->quarter.get();
            auto *replace = i.filters->replace.get();
            i.filter_pass(cmd, quarter, half, replace, {1, 2.5F, 0, 0}, false);
            i.filter_pass(cmd, half, quarter, replace, {1, 2.F, 0, 0}, false);
        }
        i.filter_pass(cmd, i.color, i.filters->half.get(), i.filters->soft.get(),
                      {2, 1, 0, 0}, true, nullptr, nullptr, ui.blurRegions);
    }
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
                              Uint32(uiStart), 0);
        SDL_EndGPURenderPass(pass);
    }
    for (const auto &image : ui.images)
        blit_image(image.slot, Uint32(image.x), Uint32(image.y), Uint32(image.w), Uint32(image.h),
                   SDL_GPU_LOADOP_LOAD);
    if (swap) {
        // Keep the completed frame in i.color for capture. Only the window
        // path needs this last copy into the image SDL will present.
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
        const RenderTimer submit{i.measure(&RenderFrameTiming::submit_ms)};
        if (!SDL_SubmitGPUCommandBuffer(cmd))
            fail("frame submission");
    } else {
        // Offscreen has no swapchain acquisition to limit frames in flight.
        // Bound cycling of color/depth and dynamic buffers on a slow GPU.
        auto &oldest = i.offscreenFrames[i.nextFrame];
        if (oldest) {
            const RenderTimer wait{i.measure(&RenderFrameTiming::frame_fence_wait_ms)};
            if (!SDL_WaitForGPUFences(i.gpu, true, &oldest, 1))
                fail("offscreen frame wait");
            SDL_ReleaseGPUFence(i.gpu, oldest);
        }
        {
            const RenderTimer submit{i.measure(&RenderFrameTiming::submit_ms)};
            oldest = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);
        }
        if (!oldest)
            fail("offscreen frame submission");
        i.nextFrame = (i.nextFrame + 1) % i.offscreenFrames.size();
    }
}
void Renderer::capture(const std::filesystem::path &file) {
    // This is a synchronous readback. The fence makes the copy visible
    // before the CPU reads it. The surface borrows those mapped bytes
    // through SDL_SaveBMP, so destroy it before unmapping.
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
