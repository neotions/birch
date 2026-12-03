#include "birch/distant_terrain.hpp"
#include "birch/path.hpp"
#include "birch/render.hpp"
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>

namespace {
using namespace birch;
using Surface = std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)>;

void require(bool pass, const std::string &message) {
    if (!pass)
        throw std::runtime_error(message);
}
Surface capture(Renderer &renderer, const std::filesystem::path &path) {
    renderer.capture(path);
    Surface result(SDL_LoadBMP(path_to_utf8(path).c_str()), SDL_DestroySurface);
    require(bool(result), "read render capture: " + std::string(SDL_GetError()));
    return result;
}
std::array<int, 4> pixel(SDL_Surface *surface, int x, int y) {
    Uint8 r = 0, g = 0, b = 0, a = 0;
    require(SDL_ReadSurfacePixel(surface, x, y, &r, &g, &b, &a), "read capture pixel");
    return {r, g, b, a};
}
void expect(SDL_Surface *surface, int x, int y, std::array<int, 4> expected,
            const std::string &label, int tolerance = 2) {
    const auto actual = pixel(surface, x, y);
    for (std::size_t c = 0; c < actual.size(); ++c)
        require(std::abs(actual[c] - expected[c]) <= tolerance,
                label + ": channel " + std::to_string(c) + " = " + std::to_string(actual[c]) +
                    ", expected " + std::to_string(expected[c]));
}
void quad(DrawList &list, Vec3 origin, float depth, float radius, Color color, bool reversed) {
    const std::array<Vec3, 4> corners = {{{-radius, -radius, depth},
                                          {radius, -radius, depth},
                                          {radius, radius, depth},
                                          {-radius, radius, depth}}};
    constexpr std::array<int, 6> front = {0, 1, 2, 0, 2, 3}, back = {0, 2, 1, 0, 3, 2};
    for (int index : reversed ? back : front)
        list.vertices.push_back(
            {origin + corners[static_cast<std::size_t>(index)], {0, 0, -1}, color});
}
void ui_contract(Renderer &renderer, const std::filesystem::path &output) {
    const CameraView camera{{0, 0, 0}, {0, 0, 1}, 90};
    renderer.draw(camera, {}, {}); // Acquire the native window's actual drawable size.
    const int w = renderer.width(), h = renderer.height();
    require(w >= 32 && h >= 32, "render target is large enough for pixel tests");
    const float halfW = static_cast<float>(w) / 2, halfH = static_cast<float>(h) / 2;
    DrawList ui;
    ui.rect(0, 0, halfW, halfH, {1, 0, 0, 1});
    ui.rect(halfW, 0, halfW, halfH, {0, 1, 0, 1});
    ui.rect(0, halfH, halfW, halfH, {0, 0, 1, 1});
    ui.rect(halfW, halfH, halfW, halfH, {1, 1, 0, 1});
    ui.rect(2, 2, 12, 12, {1, 1, 1, 0.5F});
    renderer.draw(camera, {}, ui);
    auto image = capture(renderer, output / "renderer-ui.bmp");
    expect(image.get(), w / 4, h / 4, {255, 0, 0, 255}, "top-left red / +Y screen convention");
    expect(image.get(), 3 * w / 4, h / 4, {0, 255, 0, 255}, "top-right green / vertex attributes");
    expect(image.get(), w / 4, 3 * h / 4, {0, 0, 255, 255}, "bottom-left blue / uniform matrix");
    expect(image.get(), 3 * w / 4, 3 * h / 4, {255, 255, 0, 255}, "bottom-right / UI unlit flag");
    expect(image.get(), 8, 8, {255, 128, 128, 255}, "source-alpha blend");
}
void font_contract(Renderer &renderer, const std::filesystem::path &output) {
    DrawList ui;
    require(ui.text_width("ii", 3) == ui.text_width("WW", 3), "Fabric text remains monospaced");
    ui.text_style = DrawList::TextStyle::modern;
    require(ui.text_width("ii", 3) < ui.text_width("WW", 3), "Atkinson advances are proportional");
    require(ui.text_width("i\nWW", 3) == ui.text_width("WW", 3), "line width is the longest run");
    ui.rect(0, 0, 230, 84, {0, 0, 0, 1});
    const auto rectVertices = ui.vertices.size();
    ui.text(8, 8, "World settings", 3, {1, 1, 1, 1});
    require(ui.vertices.size() == rectVertices + 13 * 6, "one quad per non-space glyph");

    const CameraView camera{{0, 0, 0}, {0, 0, 1}, 90};
    renderer.draw(camera, {}, ui);
    const auto image = capture(renderer, output / "renderer-atkinson.bmp");
    int solid = 0, edge = 0;
    for (int y = 8; y < 52; ++y)
        for (int x = 8; x < 224; ++x) {
            const auto red = pixel(image.get(), x, y)[0];
            solid += red > 225 ? 1 : 0;
            edge += red > 24 && red < 225 ? 1 : 0;
        }
    require(solid > 30 && edge > 30, "font has filled strokes and antialiased coverage");
}

void world_contract(Renderer &renderer, const std::filesystem::path &output, bool reversed) {
    // Translation exercises the entire column-major matrix and eye uniform.
    // A distant, fractional world origin makes an incorrect eye-buffer offset
    // visible as fog, without sampling a deliberately darkened voxel edge.
    const Vec3 eye{50.25F, 30.25F, -70.25F};
    const CameraView camera{eye, eye + Vec3{0, 0, 1}, 90};
    DrawList scene, ui;
    quad(scene, eye, 2, 0.8F, {1, 0, 0, 1}, reversed);
    quad(scene, eye, 4, 1.6F, {0, 0, 1, 1}, reversed);     // Drawn later but behind red.
    quad(scene, eye, 0.03F, 0.8F, {0, 1, 0, 1}, reversed); // Before the near plane.
    quad(scene, eye, -2, 0.8F, {0, 1, 0, 1}, reversed);    // Behind the camera.
    ui.rect(0, 0, 16, 16, {1, 1, 1, 1});
    renderer.draw(camera, scene, ui);
    auto image = capture(
        renderer, output / (reversed ? "renderer-world-back.bmp" : "renderer-world-front.bmp"));
    const auto center = pixel(image.get(), renderer.width() / 2, renderer.height() / 2);
    require(center[0] >= 195 && center[0] <= 205 && center[1] < 3 && center[2] < 3,
            "lit red foreground survives depth test, near clipping and either winding; got " +
                std::to_string(center[0]) + "," + std::to_string(center[1]) + "," +
                std::to_string(center[2]));
    expect(image.get(), 8, 8, {255, 255, 255, 255}, "HUD draws unlit after world uniforms");
    const auto skyTop = pixel(image.get(), renderer.width() - 8, 8);
    const auto skyBottom = pixel(image.get(), renderer.width() - 8, renderer.height() - 8);
    require(skyTop[0] < skyBottom[0] && skyTop[1] < skyBottom[1],
            "sky gradient retains top-to-bottom orientation");
}
class GpuDistantTerrain final : public DistantTerrainSink {
  public:
    explicit GpuDistantTerrain(Renderer &renderer) : renderer_(renderer) {}
    void upload_distant(ColumnCoord key, std::span<const DrawVertex> vertices, Aabb bounds) override {
        renderer_.upload_distant_patch(key, vertices, bounds);
        active_.insert(key);
    }
    void draw_distant_ranges(ColumnCoord key, std::span<const DistantDrawRange> ranges) override {
        renderer_.set_distant_ranges(key, ranges);
    }
    void remove_distant(ColumnCoord key) noexcept override {
        renderer_.remove_distant_patch(key);
        active_.erase(key);
    }
    ~GpuDistantTerrain() override {
        for (auto key : active_)
            renderer_.remove_distant_patch(key);
    }
    bool contains(ColumnCoord key) const { return active_.contains(key); }

  private:
    Renderer &renderer_;
    std::set<ColumnCoord> active_;
};

void distant_seam_contract(Renderer &renderer, const std::filesystem::path &output) {
    const WorldDefinition world(WorldMode::xtreme);
    const auto observer = world.spawn();
    constexpr int patchCells = kDistantPatchSide * kColumnWidth;
    constexpr float patchMetres = patchCells * kWorldVoxelSize;
    // East edge of the original 3x3 refined ring. The camera stays fixed while
    // observer updates change Alpha/stepped neighbors on either side of it.
    const auto observerX = static_cast<int>(std::floor(observer.x / patchMetres));
    const auto observerZ = static_cast<int>(std::floor(observer.z / patchMetres));
    const int edgeX = (observerX + 2) * patchCells;
    const int centerZ = observerZ * patchCells + patchCells / 2;
    const Vec3 focus{static_cast<float>(edgeX) * kWorldVoxelSize,
                     static_cast<float>(world.distant_surface(edgeX, centerZ).height) *
                         kWorldVoxelSize,
                     static_cast<float>(centerZ) * kWorldVoxelSize};
    const CameraView camera{focus + Vec3{0, 48, -5}, focus, 50};
    renderer.draw(camera, {}, {});
    const auto sky = capture(renderer, output / "renderer-distant-empty.bmp");
    GpuDistantTerrain sink(renderer);
    DistantTerrain range(sink, DistantLod::stepped);
    const auto check = [&](Vec3 eye, const char *name) {
        for (int i = 0; i < 100; ++i)
            range.update(world, eye, 450);
        require(range.stats().refined_patches == 9u, "distant fixture filled nine fine patches");
        renderer.draw(camera, {}, {});
        const auto covered = capture(renderer, output / (std::string("renderer-distant-") +
                                                         name + ".bmp"));
        const int centerX = renderer.width() / 2, centerY = renderer.height() / 2;
        for (int y = centerY - 10; y <= centerY + 10; ++y)
            for (int x = centerX - 2; x <= centerX + 2; ++x) {
                const auto clear = pixel(sky.get(), x, y), actual = pixel(covered.get(), x, y);
                const int difference = std::abs(clear[0] - actual[0]) + std::abs(clear[1] - actual[1]) +
                                       std::abs(clear[2] - actual[2]);
                require(difference > 12, std::string("sky leaking through distant seam: ") +
                                             name + " at " + std::to_string(x) + "," +
                                             std::to_string(y));
            }
    };
    check(observer, "stepped-to-alpha");
    check(observer + Vec3{3 * patchMetres, 0, 0}, "alpha-to-stepped");
    const ColumnCoord west{edgeX / kColumnWidth - kDistantPatchSide,
                           centerZ / patchCells * kDistantPatchSide};
    const ColumnCoord east{west.x + kDistantPatchSide, west.z};
    require(sink.contains(west) && sink.contains(east), "both mixed patches exist before eviction");
    for (int i = 0; i < 100; ++i)
        range.update(world, observer + Vec3{7 * patchMetres, 0, 0}, 24);
    require(!sink.contains(west) && !sink.contains(east), "evicted both seam patches");
    check(observer, "return");
}
} // namespace

int main(int argc, char **argv) {
    if (argc != 3) {
        std::cerr << "Usage: render_tests SHADER_DIRECTORY CAPTURE_DIRECTORY\n";
        return 2;
    }
    try {
        const auto output = path_from_utf8(argv[2]);
        std::filesystem::create_directories(output);
        Renderer renderer("Birch renderer regression", path_from_utf8(argv[1]), 256, 192);
#if defined(SDL_PLATFORM_MACOS)
        require(std::string(renderer.driver()) == "metal", "native macOS driver is Metal");
#else
        require(std::string(renderer.driver()) == "vulkan", "Windows/Linux driver is Vulkan");
#endif
        const auto *msaa = SDL_GetHint("BIRCH_MSAA");
        require(renderer.antialias_samples() == 1 ||
                    (renderer.antialias_samples() == 2 && (!msaa || std::string(msaa) != "0")),
                "2x is optional, with a usable 1x path");
        ui_contract(renderer, output);
        font_contract(renderer, output);
        world_contract(renderer, output, false);
        world_contract(renderer, output, true);
        distant_seam_contract(renderer, output);
        std::cout << "PASS: renderer " << renderer.driver()
                  << " samples=" << renderer.antialias_samples()
                  << ", shader attributes, uniform layout, orientation, lighting, depth, winding, "
                     "HUD, alpha blending and distant patch seams\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << "FAIL: renderer " << error.what() << '\n';
        return 1;
    }
}
