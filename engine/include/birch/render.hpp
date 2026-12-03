#pragma once
#include "birch/draw_vertex.hpp"
#include "birch/world.hpp"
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
             int height = 900);
    ~Renderer();
    Renderer(const Renderer &) = delete;
    Renderer &operator=(const Renderer &) = delete;
    SDL_Window *window() const noexcept;
    void set_world(const World &world);
    // Owner-thread terrain adoption. Work stays invisible until all sections
    // upload and the column is published. Removal also cancels staged work.
    void begin_terrain_column(ColumnCoord column, std::size_t vertexCount);
    void upload_terrain_section(ColumnCoord column, std::span<const DrawVertex> vertices,
                                Vec3 center, float halfSize);
    void publish_terrain_column(ColumnCoord column);
    void remove_terrain_column(ColumnCoord column) noexcept;
    void upload_distant_patch(ColumnCoord first, std::span<const DrawVertex> vertices, Aabb bounds);
    void set_distant_ranges(ColumnCoord first, std::span<const DistantDrawRange> ranges);
    void remove_distant_patch(ColumnCoord first) noexcept;
    // Staged and published vertex buffer payload. SDL manages in-flight copies.
    std::size_t streamed_terrain_bytes() const noexcept;
    void draw(const CameraView &, const DrawList &scene, const DrawList &ui);
    void capture(const std::filesystem::path &file);
    int width() const noexcept;
    int height() const noexcept;
    int antialias_samples() const noexcept;
    std::size_t triangles() const noexcept;
    const char *driver() const noexcept;

  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} // namespace birch
