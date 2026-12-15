#pragma once

#include "birch/lighting.hpp"
#include "birch/world_scene.hpp"
#include "knockwater_enemy_visual.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace dangerous_cavern::dimension {
using namespace birch;
inline constexpr WorldBounds extent{{0, 0, 0}, {256, 128, 256}};
inline constexpr Vec3 landing{42.5F, 8.F, 15.F};
inline constexpr Vec3 gate{42.5F, 8.F, 10.F};
inline constexpr float pitch = -.12F;

inline bool returning(Vec3 feet) {
    return std::abs(feet.x - gate.x) < 1.9F && std::abs(feet.z - gate.z) < .75F && feet.y >= 7.9F &&
           feet.y < 12.F;
}

// Coordinates are voxel cells, three per metre. Both shores share one volume.
class Shore final : public WorldSceneProvider {
    MaterialRegistry palette;
    const MaterialId rock = palette.add({"strange:basalt", {.31F, .29F, .51F, 1}});
    const MaterialId shale = palette.add({"strange:shale", {.47F, .44F, .68F, 1}});
    const MaterialId slate = palette.add({"strange:slate", {.38F, .35F, .59F, 1}});
    const MaterialId blue = palette.add({"strange:vein", {.36F, .73F, .93F, 1}});
    const MaterialId lake =
        palette.add({"strange:lake", {.21F, .51F, .89F, .72F}, false, true, true});
    const MaterialId bark = palette.add({"strange:bark", {.91F, .84F, .84F, 1}});
    const MaterialId scar = palette.add({"strange:scar", {.25F, .18F, .35F, 1}});
    const MaterialId crown = palette.add({"strange:leaves", {.75F, .47F, .72F, 1}});
    const MaterialId blush = palette.add({"strange:blush", {.98F, .63F, .84F, 1}});
    struct Birch {
        int x, z, height;
    };
    static constexpr std::array birches{Birch{105, 76, 17}, Birch{158, 90, 22},
                                        Birch{113, 148, 18}};
    static constexpr int water = 22, ceiling = 56;

    static int ground(int x, int z) {
        const int dx = x - 127, d = std::abs(dx);
        // Leave an unbroken spine of dry rock between the pools. The ledges
        // fan out on either side so the rises don't line up like stairs.
        const int bend = std::clamp(dx / 2, -12, 12);
        const float slope =
            1.7F * std::sin(.048F * z + .23F * bend) + 1.3F * std::cos(.084F * z - .31F * bend);
        const float weathering =
            std::min(1.F, .16F * std::abs(bend)) * std::sin(.51F * x + .28F * z);
        const float rise = std::clamp((z - 52) / 18.F, 0.F, 1.F);
        const int bank = std::max(23, 24 + int((slope + weathering) * rise));
        const int width = 14 + int(5 * std::sin(.09F * z) + 4 * std::cos(.16F * z + .08F * dx));
        const int edge = d - width;
        const int cut = std::clamp(edge, 0, bank - 15);
        const int rim = std::min({x, z, 255 - x, 255 - z});
        const int cliff = int(7 * std::sin(z * .13F) + 3 * std::sin(z * .31F + dx * .17F) +
                              5 * std::cos(x * .14F));
        const int wall = std::max({0, 21 - rim + cliff / 2, d - 65 + cliff,
                                   12 - std::abs(x - 101) - std::abs(z - 113) / 2 + cliff / 3,
                                   16 - std::abs(x - 163) - std::abs(z - 160) / 2 + cliff / 3});
        const int ridge = int(5 * std::sin(.19F * x + .4F * z) + 4 * std::cos(.32F * x - .15F * z));
        const int ledge = std::clamp(3 + ridge, 0, std::max(0, d - 17));
        return bank - cut + ledge + std::min(56, wall * 2);
    }

    struct Ray {
        int ground, top;
        std::optional<ScenePlant> plant;
    };
    Ray paint(int x, int z, std::span<MaterialId> cells) const {
        const unsigned noise = (x * 73856093U) ^ (z * 19349663U);
        const int floor = ground(x, z);
        std::optional<ScenePlant> plant;
        int top = 0;
        auto fill = [&](int a, int b, MaterialId id) {
            if (b <= a)
                return;
            for (int i = a; i < b && i < int(cells.size()); ++i)
                cells[i] = id;
            top = std::max(top, b);
        };
        fill(0, floor, rock);
        const bool mineral = std::abs(x - 127) > 19 && floor < 36 && noise % 6 == 0;
        fill(floor - 2, floor - 1, noise % 3 ? slate : rock);
        fill(floor - 1, floor, mineral ? blue : noise % 5 ? shale : slate);
        fill(floor, water, lake);

        // A second, inverted waterline cuts through the hanging stone.
        const int ripple =
            int(4 * std::cos(x * .19F - z * .09F) + 3 * std::sin(z * .27F + x * .16F));
        const int edge = std::max({std::abs(x - 127) - 40, 42 - z, z - 155}) + ripple;
        if (floor < ceiling) {
            const int bottom = ceiling - std::clamp(edge / 2 + ripple, 0, 15);
            fill(ceiling - 3, bottom, lake);
            fill(bottom, ceiling + 8, rock);
            fill(bottom, bottom + 1, noise % 5 ? slate : shale);
        }
        for (const auto &tree : birches) {
            const int a = x - tree.x, b = z - tree.z;
            if (std::abs(a) > 9 || std::abs(b) > 9)
                continue;
            const int tip = ceiling - tree.height;
            if (a >= 0 && a < 2 && b >= 0 && b < 2) {
                fill(tip, ceiling, bark);
                const int mark = ceiling - 7 - 3 * a - b * 2;
                fill(mark, mark + 1, scar);
            } else if (a * a + b * b > 58 + int(noise % 15))
                continue;
            // Overlapping lobes leave a ragged fringe below the trunk.
            const auto lobe = [&](int u, int v, int y, int radius) {
                const int distance = (a - u) * (a - u) + (b - v) * (b - v);
                if (distance > radius * radius)
                    return;
                const int depth = 1 + (radius * radius - distance) / 9;
                fill(y - depth, y + depth, crown);
                fill(y - depth, y - depth + 1, noise % 4 ? crown : blush);
            };
            lobe(0, 0, tip, 6);
            lobe(-4, 2, tip + 3, 4);
            lobe(4, -2, tip + 2, 4);
            lobe(1, -1, tip - 3, 3);
            plant = ScenePlant{{tree.x, ceiling - 1, tree.z}, "Inverted birch"};
        }
        return {floor, top, plant};
    }

    // Small fronds use the same sub-voxel plant models as Knockwater.
    static SceneResident fern(int x, int z, bool flowering = true) {
        constexpr Color stem{.22F, .47F, .67F, 1}, leaf{.32F, .75F, .86F, 1},
            tip{.62F, .92F, .99F, 1}, pink{.96F, .53F, .84F, 1};
        static constexpr std::array fronds{SceneBox{{0, .15F, 0}, {.085F, .30F, .085F}, stem},
                                           SceneBox{{-.14F, .18F, 0}, {.27F, .07F, .11F}, leaf},
                                           SceneBox{{-.28F, .23F, 0}, {.12F, .11F, .09F}, tip},
                                           SceneBox{{.11F, .26F, -.04F}, {.23F, .07F, .105F}, leaf},
                                           SceneBox{{.25F, .32F, -.04F}, {.12F, .13F, .09F}, tip},
                                           SceneBox{{0, .1F, -.14F}, {.09F, .08F, .24F}, leaf},
                                           SceneBox{{0, .15F, -.26F}, {.08F, .11F, .09F}, tip},
                                           SceneBox{{-.04F, .21F, .10F}, {.11F, .08F, .22F}, leaf},
                                           SceneBox{{-.04F, .28F, .23F}, {.08F, .10F, .09F}, tip},
                                           SceneBox{{0, .46F, 0}, {.055F, .36F, .055F}, stem},
                                           SceneBox{{-.065F, .44F, 0}, {.14F, .045F, .065F}, leaf},
                                           SceneBox{{-.14F, .49F, 0}, {.065F, .1F, .065F}, pink},
                                           SceneBox{{.065F, .64F, 0}, {.17F, .09F, .085F}, pink},
                                           SceneBox{{.135F, .58F, 0}, {.075F, .09F, .075F}, tip}};
        return {.name = "Tarn fern",
                .home = {x, ground(x, z), z},
                .radius = .36F,
                .height = flowering ? .7F : .4F,
                .model = std::span{fronds}.first(flowering ? fronds.size() : 9),
                .plant = true};
    }
    const std::array<SceneResident, 12> plants{
        fern(120, 61),        fern(122, 60, false),  fern(140, 67, false),  fern(143, 70),
        fern(142, 72, false), fern(119, 95),         fern(134, 125, false), fern(135, 127),
        fern(111, 167),       fern(108, 169, false), fern(139, 195),        fern(137, 196, false)};

  public:
    WorldBounds bounds() const noexcept override {
        return extent;
    }
    SceneBiome biome() const noexcept override {
        return {"strange-dimension", "Strange Dimension"};
    }
    const MaterialRegistry &materials() const noexcept override {
        return palette;
    }
    Vec3 spawn() const noexcept override {
        return landing;
    }
    MaterialId deep_material() const noexcept override {
        return rock;
    }
    std::optional<float> fixed_solar_hour() const noexcept override {
        return 18.6F;
    }
    std::size_t plant_capacity() const noexcept override {
        return birches.size();
    }
    std::span<const SceneResident> residents() const noexcept override {
        return plants;
    }
    SoundCue step_sound(MaterialId) const noexcept override {
        return SoundCue::dirt;
    }
    SceneColumnSample sample_column(std::int64_t x, std::int64_t z,
                                    std::span<MaterialId> cells) const override {
        if (!extent.contains({x, 0, z}))
            return {};
        std::ranges::fill(cells, MaterialId{});
        const auto ray = paint(int(x), int(z), cells);
        const auto &p = ray.plant;
        return {ray.top, p && p->root.x == x && p->root.z == z ? p : std::nullopt};
    }
    std::optional<CellCoord> plant_owner(CellCoord c, MaterialId id) const override {
        if (!extent.contains(c) || id < bark || id > blush)
            return {};
        std::array<MaterialId, 128> cells{};
        const auto ray = paint(int(c.x), int(c.z), cells);
        if (ray.plant && cells[std::size_t(c.y)] == id)
            return ray.plant->root;
        return {};
    }
    MaterialId material(CellCoord c) const override {
        if (!extent.contains(c))
            return {};
        std::array<MaterialId, 128> cells{};
        paint(int(c.x), int(c.z), cells);
        return cells[std::size_t(c.y)];
    }
    DistantSurface navigation_surface(std::int64_t x, std::int64_t z) const override {
        if (!extent.contains({x, 0, z}))
            return {};
        std::array<MaterialId, 128> cells{};
        const int y = paint(int(x), int(z), cells).ground;
        return {y, palette[cells[y - 1]].color};
    }
};

inline WorldDefinition world() {
    static const auto scene = std::make_shared<const Shore>();
    return WorldDefinition{scene};
}

inline std::optional<LightingVolume> lighting(Vec3, std::optional<PointLight> cast) {
    LightingVolume light{{{0, 0, 0}, {86, 43, 86}}, .47F};
    light.hazeColor = {.36F, .30F, .60F};
    light.hazeDensity = .046F;
    light.lights[0] = {gate + Vec3{0, 1, 0}, 5, {2.6F, 1.2F, 5.F}};
    light.lights[1] = {{39, 12, 21}, 12, {.27F, .63F, 1.1F}};
    light.lights[2] = {{49, 10, 32}, 15, {1.6F, .44F, 1.53F}};
    light.lights[4] = {{34, 10, 57}, 15, {.26F, .72F, 1.36F}};
    if (cast)
        light.lights[3] = *cast;
    return light;
}

inline void fixtures(DrawList &draw, float seconds) {
    using knockwater::bestiary::cube;
    constexpr Color silver{.62F, .92F, 1, 1}, pink{1, .69F, .93F, 1}, violet{.75F, .53F, 1, 1};
    // Draw time alone drives the drift. Each mote shrinks away before it wraps.
    for (int i = 0; i < 240; ++i) {
        const float angle = i * 2.39996F;
        const float phase = seconds * (.041F + .004F * (i % 7)) + i * .414214F;
        const float t = phase - std::floor(phase);
        const float wind = .46F * seconds + angle;
        const float size = (.036F + .011F * (i % 5)) * std::sin(t * 3.141593F);
        const Vec3 p{landing.x + (3 + i % 14) * std::sin(angle) + .6F * std::cos(wind),
                     7.5F + 9 * t, 13.F + float((i * 73) % 597) * .1F + .6F * std::sin(wind)};
        cube(draw, p, {size, size, size}, i % 3 ? silver : pink, wind, true);
    }
    // A concentrated updraft of light marks the return, behind the landing.
    for (int i = 0; i < 62; ++i) {
        const float phase = i * .414214F + seconds * .29F;
        const float t = phase - std::floor(phase);
        const float angle = i * 2.39996F + t * .9F;
        const float r = (.5F + .14F * (i % 10)) * (1 - .55F * t);
        const float size = .065F * std::sin(t * 3.141593F);
        cube(draw, gate + Vec3{r * std::cos(angle), t * 3.4F, .33F * r * std::sin(angle)},
             {size, 2 * size, size}, i % 3 ? violet : silver, angle, true);
    }
}
} // namespace dangerous_cavern::dimension
