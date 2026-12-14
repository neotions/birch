#include "birch/chunk_streamer.hpp"
#include "birch/distant_terrain.hpp"
#include "birch/path.hpp"
#include "birch/render.hpp"

#include <SDL3/SDL.h>
#include <array>
#include <filesystem>
#include <memory>
#include <stdexcept>
#include <string>

namespace birch::test {
namespace {

void check(bool accepted, const char *message) {
    if (!accepted)
        throw std::runtime_error(message);
}

std::array<DrawVertex, 3> triangle(float z, Color color) {
    constexpr Vec3 normal{0, 0, -1};
    return {{DrawVertex{{-2, -1, z}, normal, color}, DrawVertex{{2, -1, z}, normal, color},
             DrawVertex{{0, 2, z}, normal, color}}};
}

std::array<int, 3> center_color(Renderer &renderer, const std::filesystem::path &capture) {
    renderer.draw({{0, 0, 0}, {0, 0, 1}, 90}, {}, {});
    renderer.capture(capture);
    const auto image = std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)>(
        SDL_LoadBMP(path_to_utf8(capture).c_str()), SDL_DestroySurface);
    check(bool(image), "could not read terrain edit capture");
    Uint8 r{}, g{}, b{}, a{};
    check(SDL_ReadSurfacePixel(image.get(), image->w / 2, image->h / 2, &r, &g, &b, &a),
          "could not sample terrain edit capture");
    return {r, g, b};
}

} // namespace

// Runs in the real render_tests Vulkan/Metal fixture. Counters alone wouldn't
// catch a partially uploaded candidate being drawn, or dropped alpha ranges.
void terrain_visual_stage_contract(Renderer &renderer, const std::filesystem::path &output) {
    const ColumnCoord key{9, 9};
    const auto old = triangle(4.F, {1, 0, 0, 1});
    const auto bed = triangle(4.F, {0, 1, 0, 1});
    const auto water = triangle(2.F, {0, 0, 1, .5F});
    const auto baselineBytes = renderer.streamed_terrain_bytes();
    const auto baselineTriangles = renderer.triangles();
    renderer.begin_terrain_column(key, old.size());
    renderer.upload_terrain_section(key, old, {0, 0, 4}, 2.F);
    renderer.publish_terrain_column(key);
    const auto one = renderer.streamed_terrain_bytes() - baselineBytes;
    check(one == Renderer::terrain_allocation_bytes(old.size()) && one == 20 * old.size(),
          "streaming budget must match the packed terrain allocation");
    check(one > 0 && renderer.triangles() == baselineTriangles + 1, "old terrain wasn't published");
    const auto red = center_color(renderer, output / "terrain-edit-before.bmp");
    check(red[0] > red[1] + 100 && red[0] > red[2] + 100, "missing red supporting terrain");

    const auto prepareHalf = [&] {
        renderer.begin_terrain_replacement(key, 6);
        renderer.upload_terrain_replacement_section(key, water, {0, 0, 2}, 2.F);
        check(renderer.streamed_terrain_bytes() == baselineBytes + 3 * one,
              "candidate must be charged alongside the old terrain buffer");
        check(renderer.triangles() == baselineTriangles + 1, "partial replacement counted as drawn");
    };
    // A failed begin must leave the same key usable, with no phantom reservation.
    bool rejectedSize = false;
    try {
        renderer.begin_terrain_replacement(key, 1);
    } catch (const std::invalid_argument &) {
        rejectedSize = true;
    }
    check(rejectedSize && renderer.streamed_terrain_bytes() == baselineBytes + one,
          "an invalid packed vertex count reserved replacement storage");

    prepareHalf();
    renderer.publish_terrain_replacement(key); // Incomplete cannot change the old drawable.
    check(center_color(renderer, output / "terrain-edit-partial.bmp") == red,
          "a candidate leaked into a submitted frame before all sections were uploaded");
    renderer.cancel_terrain_replacement(key);
    renderer.cancel_terrain_replacement(key);
    check(renderer.streamed_terrain_bytes() == baselineBytes + one &&
              renderer.triangles() == baselineTriangles + 1,
          "cancel lost the old column or leaked the staged buffer");

    prepareHalf();
    renderer.upload_terrain_replacement_section(key, bed, {0, 0, 4}, 2.F);
    check(center_color(renderer, output / "terrain-edit-precommit.bmp") == red,
          "completion of an upload is not a commit");
    renderer.publish_terrain_replacement(key);
    check(renderer.streamed_terrain_bytes() == baselineBytes + 2 * one &&
              renderer.triangles() == baselineTriangles + 2,
          "adoption failed to retire exactly the previous payload");
    const auto blended = center_color(renderer, output / "terrain-edit-after.bmp");
    check(blended[0] < 12 && blended[1] > 50 && blended[2] > 50,
          "new opaque and translucent ranges were not published together");

    renderer.begin_terrain_replacement(key, 0);
    renderer.publish_terrain_replacement(key);
    check(renderer.streamed_terrain_bytes() == baselineBytes && renderer.triangles() == baselineTriangles,
          "replacement by an empty column retained the old draw or allocation");
    renderer.begin_terrain_replacement(key, 3);
    renderer.remove_terrain_column(key);
    renderer.cancel_terrain_replacement(key);
    check(renderer.streamed_terrain_bytes() == baselineBytes && renderer.triangles() == baselineTriangles,
          "retirement leaked a pending replacement");

    bool rejected = false;
    try {
        renderer.begin_terrain_replacement(key, 3);
    } catch (const std::logic_error &) {
        rejected = true;
    }
    check(rejected && renderer.streamed_terrain_bytes() == baselineBytes,
          "replacement of a retired column must not recreate it");


    // Separate worlds can own the same key at the same time. Exercise actual
    // draw selection and staged-edit cleanup, not just the map's lookup.
    const auto previousLayer = renderer.terrain_layer();
    constexpr std::uint32_t outdoors = 17, cave = 18;
    const auto solidBlue = triangle(4.F, {0, 0, 1, 1});
    const auto upload = [&](std::span<const DrawVertex> vertices) {
        renderer.begin_terrain_column(key, vertices.size());
        renderer.upload_terrain_section(key, vertices, {0, 0, 4}, 2.F);
        renderer.publish_terrain_column(key);
    };
    renderer.set_terrain_layer(outdoors);
    upload(old);
    renderer.set_terrain_layer(cave);
    check(renderer.triangles() == 0, "a new instance drew geometry from the old world");
    upload(solidBlue);
    check(renderer.streamed_terrain_bytes() == baselineBytes + 2 * one &&
              renderer.triangles() == 1,
          "same-key buffers did not survive in two instances");
    const auto blue = center_color(renderer, output / "terrain-instance-cave.bmp");
    check(blue[2] > blue[0] + 100 && blue[2] > blue[1] + 100,
          "cave drew outdoors terrain with the same key");
    renderer.set_terrain_layer(outdoors);
    check(center_color(renderer, output / "terrain-instance-outdoors.bmp") == red,
          "returning outside did not reactivate its existing buffers");
    renderer.begin_terrain_replacement(key, bed.size());
    renderer.upload_terrain_replacement_section(key, bed, {0, 0, 4}, 2.F);
    renderer.set_terrain_layer(cave);
    renderer.publish_terrain_replacement(key);
    renderer.remove_terrain_column(key);
    check(renderer.streamed_terrain_bytes() == baselineBytes + 2 * one &&
              renderer.triangles() == 0, "cave retirement discarded another instance's edit");
    renderer.set_terrain_layer(outdoors);
    renderer.publish_terrain_replacement(key);
    check(renderer.streamed_terrain_bytes() == baselineBytes + one,
          "outdoors replacement did not survive the instance switch");
    const auto green = center_color(renderer, output / "terrain-instance-replaced.bmp");
    check(green[1] > green[0] + 100 && green[1] > green[2] + 100,
          "outdoors edit did not become visible after the switch");
    renderer.remove_terrain_column(key);

    const std::array ranges{DistantDrawRange{0, 3}};
    constexpr Aabb bounds{{-2.F, -2.F, 3.99F}, {2.F, 2.F, 4.01F}};
    renderer.upload_distant_patch(key, old, bounds);
    renderer.set_distant_ranges(key, ranges);
    renderer.set_terrain_layer(cave);
    renderer.upload_distant_patch(key, solidBlue, bounds);
    renderer.set_distant_ranges(key, ranges);
    check(center_color(renderer, output / "terrain-instance-cave-distant.bmp") == blue,
          "cave drew the other instance's distant patch");
    renderer.remove_distant_patch(key);
    renderer.set_terrain_layer(outdoors);
    check(center_color(renderer, output / "terrain-instance-outdoors-distant.bmp") == red,
          "cave teardown retired the other instance's distant patch");
    renderer.remove_distant_patch(key);
    renderer.set_terrain_layer(previousLayer);
    check(renderer.streamed_terrain_bytes() == baselineBytes &&
              renderer.triangles() == baselineTriangles, "instance cleanup leaked a terrain buffer");
}
} // namespace birch::test
