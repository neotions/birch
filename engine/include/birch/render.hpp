#pragma once
#include "birch/draw_vertex.hpp"
#include "birch/render_settings.hpp"
#include "birch/world.hpp"
#include "birch/weather.hpp"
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
struct CameraView {
    Vec3 eye, target;
    float fov_deg = 78;
    float far_distance = 450;
    float haze_scale = 1;
    Atmosphere atmosphere{};
};
struct DrawList {
    enum class TextStyle { legacy, modern, nunito = modern };
    std::vector<DrawVertex> vertices;
    TextStyle text_style = TextStyle::legacy;
    float text_width(std::string_view text, float scale) const noexcept;
    void box(Vec3 minimum, Vec3 size, Color color);
    void ring(Vec3 center, float radius, float thickness, Color color, bool vertical = true);
    void rect(float x, float y, float w, float h, Color color);
    void text(float x, float y, const std::string &text, float scale, Color color);
};
class Renderer {
  public:
    Renderer(const std::string &title, const std::filesystem::path &shader_path, int width = 1440,
             int height = 900, bool weather = false,
             Antialiasing antialiasing = Antialiasing::msaa4);
    ~Renderer();
    Renderer(const Renderer &) = delete;
    Renderer &operator=(const Renderer &) = delete;
    SDL_Window *window() const noexcept;
    void set_world(const World &world);
    // Owner-thread terrain adoption. Work stays invisible until all sections
    // upload and the column is published. Removal also cancels staged work.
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
    // Staged and published vertex buffer payload. SDL manages in-flight copies.
    std::size_t streamed_terrain_bytes() const noexcept;
    // Foreground is screen-space scene geometry (e.g. held objects), in pixels.
    // It ignores world depth, but is resolved with the world before the HUD is drawn.
    void draw(const CameraView &, const DrawList &scene, const DrawList &ui,
              std::span<const DrawVertex> translucent = {},
              std::span<const DrawVertex> clouds = {},
              std::span<const DrawVertex> foreground = {});
    void capture(const std::filesystem::path &file);
    int width() const noexcept;
    int height() const noexcept;
    // Applies at a frame boundary; existing resources stay valid if creation fails.
    void set_antialiasing(Antialiasing mode);
    int antialias_samples() const noexcept;
    std::size_t triangles() const noexcept;
    const char *driver() const noexcept;

  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} // namespace birch
