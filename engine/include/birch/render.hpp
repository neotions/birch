#pragma once
#include "birch/draw_vertex.hpp"
#include "birch/render_settings.hpp"
#include "birch/world.hpp"
#include "birch/weather.hpp"
#include "birch/lighting.hpp"
#include <cmath>
#include <cstdint>
#include <optional>
#include <filesystem>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>
struct SDL_Window;
namespace birch {
struct ColumnCoord;
struct DistantDrawRange;
struct ShadowCasterRange {
    std::size_t first{}, count{};
};
struct CameraAxes {
    Vec3 forward, right, up;
};
// Optional Vulkan high-altitude view. The owner advances the bank and its
// wind displacement in world metres. Scattering colours are display RGB.
struct HighAltitudeSky {
    float horizonDip{}; // Sine of the angle below horizontal. Zero disables.
    float limbWidth{}, starGain{}, extinction{};
    float bankHeight{}, bankRelief{}, bankSlope{}, bankScale{};
    Vec3 displacement{};
    float immersion{};
    Vec3 shadow{}, sunlight{};
};
struct CameraView {
    Vec3 eye, target;
    float fov_deg = 78;
    float far_distance = 450;
    float haze_scale = 1;
    Atmosphere atmosphere{};
    std::optional<LightingVolume> lighting{};
    std::optional<SpotLight> spotlight{};
    std::optional<PointLight> movingLight{};
    bool waterMotion{};
    float surfaceSeconds{}; // World presentation time, independent of sun angle.
    GraphicsProfile graphics{};
    // Optional triangle ranges in this draw's scene.vertices. Published opaque
    // terrain already casts; games supply dynamic casters with this view.
    std::span<const ShadowCasterRange> shadowCasters{};
    float roll{}; // Radians. A positive bank tips the camera's right edge down.
    // Bounded dynamic point lights (up to kMaxDynamicPointLights). When empty,
    // movingLight maps to slot 0 so existing callers remain unchanged.
    std::span<const PointLight> dynamicLights{};
    ForegroundLighting foregroundLighting{};
    HighAltitudeSky altitudeSky{};
    // Optional owned selection for callers building a transient camera.
    std::array<PointLight, kMaxDynamicPointLights> selectedLights{};
    std::size_t selectedCount{};
    float precipitation{};
    // Only this leading triangle range of the translucent stream is liquid.
    std::size_t waterVertices{};

    [[nodiscard]] std::span<const PointLight> point_lights() const {
        if (!dynamicLights.empty())
            return dynamicLights;
        if (selectedCount)
            return {selectedLights.data(), std::min(selectedCount, selectedLights.size())};
        return movingLight ? std::span<const PointLight>{&*movingLight, 1}
                           : std::span<const PointLight>{};
    }

    [[nodiscard]] CameraAxes axes() const noexcept {
        const auto forward = normalized(target - eye);
        const auto right = normalized(cross(Vec3{0, 1, 0}, forward));
        const auto up = cross(forward, right);
        if (roll == 0.F)
            return {forward, right, up};
        const float c = std::cos(roll), s = std::sin(roll);
        return {forward, right * c - up * s, up * c + right * s};
    }
};
struct GraphicsStatus {
    GraphicsProfile active{};
    bool surfaceSupported{}, filtersSupported{}, depthSupported{}, shadowsSupported{};
    std::string_view failure{};
    std::size_t cachedTextureBytes{}; // Nominal uncompressed size of optional attachments.
    unsigned filterPasses{}, depthDraws{}, shadowDraws{};
    unsigned localShadowViews{}, scatteringPasses{};
};
struct DrawList {
    // sharpMono uses fixed cells and high-contrast glyph coverage for compact readouts.
    enum class TextStyle { legacy, modern, personal, sharpMono, nunito = modern };
    std::vector<DrawVertex> vertices;
    TextStyle text_style = TextStyle::legacy;
    unsigned backdrop{}; // Optional preloaded, aspect-fill image under the UI. Zero disables.
    // Optional pixel-space masks for scene blur before the sharp UI pass.
    struct BlurRegion {
        float x, y, w, h, radius;
        bool fadeRight{}; // Blend from fully blurred at x to sharp at x + w.
    };
    std::vector<BlurRegion> blurRegions;
    // Opaque, aspect-fill images above UI geometry in drawable pixels. The
    // renderer owns the same one-based slots as backdrop. Invalid or partially
    // out-of-bounds rectangles are skipped, leaving their fallback visible.
    struct Image {
        unsigned slot;
        int x, y, w, h;
    };
    std::vector<Image> images;
    // Optional aspect-fill images composited in order over backdrop, before UI blur.
    // Missing slots or unavailable color filters leave the base image visible.
    struct BackdropLayer {
        unsigned slot;
        float opacity;
    };
    std::vector<BackdropLayer> backdropLayers;
    void clear_geometry() {
        vertices.clear();
        blurRegions.clear();
        images.clear();
        backdropLayers.clear();
    }
    float text_width(std::string_view text, float scale) const noexcept;
    void box(Vec3 minimum, Vec3 size, Color color);
    void ring(Vec3 center, float radius, float thickness, Color color, bool vertical = true);
    void rect(float x, float y, float w, float h, Color color);
    void text(float x, float y, const std::string &text, float scale, Color color);
};
// Optional workstation font, configured once before constructing a renderer.
bool load_local_ui_font(const std::filesystem::path &file, const std::wstring &family);
// Optional pre-rasterized private face for development hosts without Windows GDI.
bool load_local_ui_font_atlas(const std::filesystem::path &file);

// CPU wall time spent in renderer API calls, not GPU execution timestamps.
struct RenderFrameTiming {
    double terrain_upload_ms{}, terrain_fence_wait_ms{};
    double swapchain_wait_ms{}, frame_fence_wait_ms{}, submit_ms{};
    std::size_t terrain_upload_bytes{};
};

class Renderer {
  public:
    Renderer(const std::string &title, const std::filesystem::path &shader_path, int width = 1440,
             int height = 900, bool weather = false,
             Antialiasing antialiasing = Antialiasing::msaa4);
    ~Renderer();
    // Register tiles in texture-array order (first entry is texture layer 1). Call before drawing.
    // Each layer from firstDetailLayer (one-based) may blend over the material tint. Zero keeps strict opacity.
    void set_voxel_texture_files(std::span<const std::filesystem::path> files, std::size_t firstDetailLayer = 0, float strength = 1.F);
    Renderer(const Renderer &) = delete;
    Renderer &operator=(const Renderer &) = delete;
    // One-based slots 1..backdropSlots. Upload before rendering. Reject invalid PNGs without altering the slot.
    static constexpr unsigned backdropSlots = 11;
    [[nodiscard]] bool set_backdrop(unsigned slot, const std::filesystem::path &path);
    SDL_Window *window() const noexcept;
    // Complete a requested window resize before acquiring another swapchain
    // image. Allocation failure leaves the existing attachments intact.
    void prepare_window_targets();
    void set_world(const World &world);
    // Owner-thread selection for streamed columns, distant patches, and drawing.
    // Layer zero is the default and also shows legacy set_world geometry.
    // Switching does not allocate or evict terrain. The owning ColumnVisuals
    // must select its layer for cleanup as well as for upload.
    void set_terrain_layer(std::uint32_t layer) noexcept;
    [[nodiscard]] std::uint32_t terrain_layer() const noexcept;
    // Owner-thread terrain adoption. Work stays invisible until all sections
    // upload and the column is published. Removal also cancels staged work.
    static std::size_t terrain_allocation_bytes(std::size_t vertexCount) noexcept;
    void begin_terrain_column(ColumnCoord column, std::size_t vertexCount);
    // Each upload contains either opaque or translucent triangles, classified by alpha.
    void upload_terrain_section(ColumnCoord column, std::span<const DrawVertex> vertices,
                                Vec3 center, float halfSize);
    void publish_terrain_column(ColumnCoord column);
    void remove_terrain_column(ColumnCoord column) noexcept;
    // Replacement uses a second buffer, charged alongside the live one.
    // Publish only after all sections have uploaded; cancellation keeps the old draw.
    [[nodiscard]] constexpr bool supports_terrain_replacement() const noexcept { return true; }
    void begin_terrain_replacement(ColumnCoord column, std::size_t vertexCount);
    void upload_terrain_replacement_section(ColumnCoord column, std::span<const DrawVertex> vertices,
                                            Vec3 center, float halfSize);
    void publish_terrain_replacement(ColumnCoord column) noexcept;
    void cancel_terrain_replacement(ColumnCoord column) noexcept;
    void upload_distant_patch(ColumnCoord first, std::span<const DrawVertex> vertices, Aabb bounds);
    void set_distant_ranges(ColumnCoord first, std::span<const DistantDrawRange> ranges);
    void remove_distant_patch(ColumnCoord first) noexcept;
    // Staged and published streamed payload across all layers. SDL manages in-flight copies.
    std::size_t streamed_terrain_bytes() const noexcept;
    // Foreground uses pixel XY and independent [0,1] depth (near to far).
    // Equal depths keep submission order. Draw background halos at 1, then
    // projected opaque geometry, then any flat overlays at 0. Scene MSAA
    // resolves before the separate HUD pass.
    void draw(const CameraView &, const DrawList &scene, const DrawList &ui,
              std::span<const DrawVertex> translucent = {},
              std::span<const DrawVertex> clouds = {},
              std::span<const DrawVertex> foreground = {},
              // Back-to-front transparent geometry known to be behind transparent terrain.
              std::span<const DrawVertex> behindTransparentTerrain = {});
    // Reset once per app frame. Off means no profiling clocks in renderer hot paths.
    void begin_frame_timing(bool enabled) noexcept;
    [[nodiscard]] RenderFrameTiming frame_timing() const noexcept;
    [[nodiscard]] GraphicsStatus graphics_status() const noexcept;
    void capture(const std::filesystem::path &file);
    int width() const noexcept;
    int height() const noexcept;
    // Applies at a frame boundary; existing resources stay valid if creation fails.
    void set_antialiasing(Antialiasing mode);
    [[nodiscard]] bool supports_antialiasing(Antialiasing mode) const noexcept;
    int antialias_samples() const noexcept;
    std::size_t triangles() const noexcept;
    const char *driver() const noexcept;

  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} // namespace birch
