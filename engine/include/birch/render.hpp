#pragma once
#include "birch/world.hpp"
#include <filesystem>
#include <memory>
#include <span>
#include <string>
#include <vector>
struct SDL_Window;
namespace birch {
struct CameraView {
    Vec3 eye, target;
    float fov_deg = 78;
};
struct DrawVertex {
    Vec3 position, normal;
    Color color;
};
struct DrawList {
    std::vector<DrawVertex> vertices;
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
    void draw(const CameraView &, const DrawList &scene, const DrawList &ui);
    void capture(const std::filesystem::path &file);
    int width() const noexcept;
    int height() const noexcept;
    std::size_t triangles() const noexcept;
    const char *driver() const noexcept;

  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} // namespace birch
