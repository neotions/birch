#pragma once

#include "../birch_demo/gullrock_visual.hpp"
#include "birch/render.hpp"
#include "birch/world_play.hpp"
#include "world.hpp"

#include <array>
#include <cmath>
#include <vector>

namespace dangerous_cavern::brook {

// A packed grass root owns the shoots in its 8x8 cell patch. Only sample
// resident terrain when a column enters the view or its terrain changes.
class WindGrass {
    using Tuft = birch_demo::gullrock::Tuft;
    struct Patch {
        birch::ColumnCoord column{-1, -1};
        std::uint64_t revision{};
        std::vector<Tuft> shoots;
    };
    static constexpr int diameter = 5;
    std::array<Patch, diameter * diameter> patches_;

  public:
    static void grow(std::vector<Tuft> &out, const birch::WorldPlay &play,
                     std::span<const birch::ScenePlant> roots) {
        using namespace birch;
        const auto &materials = play.definition().materials();
        const auto sunny = materials.find("cavern:sunny-sod");
        const auto woods = materials.find("cavern:woodland-sod");
        const auto moss = materials.find("cavern:moss");
        for (const auto &plant : roots) {
            if (plant.name != "Grass tuft")
                continue;
            const int patchX = int(plant.root.x) / 8 * 8;
            const int patchZ = int(plant.root.z) / 8 * 8;
            const auto seed = CellHash{}(plant.root);
            for (int i = 0; i < 9; ++i) {
                const auto bits = static_cast<unsigned>(CellHash::mix(seed + i));
                const int x = patchX + (8 * (i % 3) + int(bits & 7U)) / 3;
                const int z = patchZ + (8 * (i / 3) + int((bits >> 3) & 7U)) / 3;
                if (x == plant.root.x && z == plant.root.z)
                    continue;
                const auto y = grass_floor(x, z);
                if (!y)
                    continue;
                const auto &terrain = play.terrain();
                const auto ground = terrain.resident_material({x, *y - 1, z});
                if (!ground || (ground != sunny && ground != woods && ground != moss))
                    continue;
                const bool shaded = ground != sunny;
                const float px = (x + .5F) * kWorldVoxelSize, pz = (z + .5F) * kWorldVoxelSize;
                const float patch =
                    .5F + .25F * (std::sin(px * .63F + pz * .17F) + std::cos(pz * .85F));
                if (float((bits >> 8) & 255U) / 255.F > .30F + .68F * patch)
                    continue;
                const float height = (shaded ? .36F : .22F) + patch * (shaded ? .40F : .22F) +
                                     .17F * float(bits >> 24) / 255.F;
                const int cells = int(std::ceil(height * 1.22F / kWorldVoxelSize));
                int clear = 0;
                while (clear < cells &&
                       terrain.resident_material({x, *y + clear, z}) == MaterialId{})
                    ++clear;
                if (clear == cells)
                    out.push_back({{px, *y * kWorldVoxelSize - .025F, pz},
                                   height,
                                   px * .64F + pz * .83F,
                                   bits,
                                   shaded});
            }
        }
    }

    void operator()(birch::DrawList &scene, const birch::WorldPlay &play,
                    const birch::WeatherSample &weather, birch::Vec3 eye, birch::Vec3 aim) {
        using namespace birch;
        const auto &terrain = play.terrain();
        constexpr float width = kColumnWidth * kWorldVoxelSize;
        const auto index = [](float v) { return int(std::floor(v / width)); };
        // A 31 m draw radius covers at most four columns along either axis.
        static_assert(width * (diameter - 1) >= 62.F);
        for (int z = index(eye.z - 31); z <= index(eye.z + 31); ++z)
            for (int x = index(eye.x - 31); x <= index(eye.x + 31); ++x) {
                const ColumnCoord key{x, z};
                const auto roots = terrain.column_plants(key);
                if (roots.empty())
                    continue;
                auto &patch = patches_[floorMod(z, diameter) * diameter + floorMod(x, diameter)];
                if (patch.column != key || patch.revision != terrain.terrain_revision()) {
                    patch.shoots.clear();
                    grow(patch.shoots, play, roots);
                    patch.column = key;
                    patch.revision = terrain.terrain_revision();
                }
                birch_demo::gullrock::append_grass(scene.vertices, patch.shoots, weather, eye, aim,
                                                   static_cast<float>(weather.elapsedSeconds));
            }
    }
};
} // namespace dangerous_cavern::brook
