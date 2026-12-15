#pragma once

#include "birch/packed_world.hpp"
#include "dangerous_realm.hpp"
#include "gullrock_light.hpp"
#include "hazardous_realm.hpp"
#include "rainwatch_bend.hpp"
#include "world_catalog.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace birch_demo {

struct DemoPackRecipe {
    std::string_view name;
    WorldMode mode = WorldMode::peaceful;
    DemoSelection scene = DemoSelection::legacy;
    RainforestDensity density = RainforestDensity::dense;
};
inline constexpr std::array demoPackRecipes{
    DemoPackRecipe{"peaceful", WorldMode::peaceful},
    DemoPackRecipe{"mini", WorldMode::mini},
    DemoPackRecipe{"xtreme", WorldMode::xtreme},
    DemoPackRecipe{"mountain-vista", WorldMode::mountainVista},
    DemoPackRecipe{"laboratory", WorldMode::laboratory},
    DemoPackRecipe{"hazardous", WorldMode::peaceful, DemoSelection::hazardous},
    DemoPackRecipe{"hazardous-medium", WorldMode::peaceful, DemoSelection::hazardous,
                   RainforestDensity::medium},
    DemoPackRecipe{"hazardous-light", WorldMode::peaceful, DemoSelection::hazardous,
                   RainforestDensity::light},
    DemoPackRecipe{"dangerous", WorldMode::peaceful, DemoSelection::dangerous},
    DemoPackRecipe{"gullrock-light", WorldMode::peaceful, DemoSelection::gullrock},
    DemoPackRecipe{"rainwatch-bend", WorldMode::peaceful, DemoSelection::rainwatch},
};

// Change this when authored packed data or its material dictionary changes.
// Stable gameplay rules, names and callbacks are registered by this game.
inline constexpr std::uint64_t demo_pack_revision(const DemoPackRecipe &recipe) noexcept {
    if (recipe.scene == DemoSelection::gullrock)
        return 0x00070003;
    if (recipe.scene == DemoSelection::rainwatch)
        return 0x00070002;
    if (recipe.scene == DemoSelection::dangerous)
        return 0x00050204;
    return recipe.mode == WorldMode::mountainVista ? 0x00050500 : 0x00050000;
}

inline WorldMount authored_mount(const DemoPackRecipe &recipe) {
    if (recipe.scene == DemoSelection::gullrock)
        return {WorldDefinition{gullrock_light()}};
    if (recipe.scene == DemoSelection::rainwatch)
        return {WorldDefinition{rainwatch_bend()}};
    if (recipe.scene == DemoSelection::dangerous)
        return {WorldDefinition{dangerous_realm()}};
    if (recipe.scene == DemoSelection::hazardous)
        return {WorldDefinition{hazardous_realm(recipe.density)}};
    return mount_world(recipe.mode);
}

inline PackedCoverage demo_pack_coverage(const DemoPackRecipe &recipe) {
    // XTREME intentionally uses its deterministic recipe outside the baked seed
    // area. Mini preserves its inherited exterior halo but clips collision travel.
    return recipe.scene == DemoSelection::legacy &&
                   (recipe.mode == WorldMode::xtreme || recipe.mode == WorldMode::mini)
               ? PackedCoverage::sparse
               : PackedCoverage::complete;
}

inline auto demo_pack_path(const std::filesystem::path &directory, const DemoPackRecipe &recipe) {
    return directory / (std::string(recipe.name) + ".birchpack");
}

inline void bake_demo_world_pack(const std::filesystem::path &directory, std::string_view name) {
    const auto recipe = std::ranges::find(demoPackRecipes, name, &DemoPackRecipe::name);
    if (recipe == demoPackRecipes.end()) throw std::invalid_argument("Unknown Birch Demo world to bake");
    std::filesystem::create_directories(directory);
    auto mount = authored_mount(*recipe);
    const auto coverage = demo_pack_coverage(*recipe);
    std::vector<ColumnCoord> columns;
    if (coverage == PackedCoverage::sparse) {
        const auto spawn = mount.definition.spawn();
        const auto center = columnOf({static_cast<std::int64_t>(spawn.x / kWorldVoxelSize), 0,
                                      static_cast<std::int64_t>(spawn.z / kWorldVoxelSize)});
        const auto bounds = mount.playableWindow.value_or(mount.definition.bounds());
        const auto min = columnOf(bounds.min);
        const auto max = columnOf({bounds.max.x - 1, 0, bounds.max.z - 1});
        const bool mini = recipe->mode == WorldMode::mini;
        const auto firstX = mini ? min.x - 1 : std::max(min.x, center.x - 4);
        const auto lastX = mini ? max.x + 1 : std::min(max.x, center.x + 4);
        const auto firstZ = mini ? min.z - 1 : std::max(min.z, center.z - 4);
        const auto lastZ = mini ? max.z + 1 : std::min(max.z, center.z + 4);
        for (auto z = firstZ; z <= lastZ; ++z)
            for (auto x = firstX; x <= lastX; ++x)
                columns.push_back({x, z});
    }
    const auto path = demo_pack_path(directory, *recipe);
    const auto before = std::chrono::steady_clock::now();
    std::cout << "Baking " << name << std::endl;
    write_world_pack(path, mount.definition, columns, coverage, demo_pack_revision(*recipe));
    const auto packed = inspect_world_pack(path);
    const auto seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - before).count();
    std::cout << name << " pack columns=" << packed.columns << " bytes=" << packed.fileBytes
              << " seconds=" << seconds << '\n';
}

// Exercise exact cells and each typed view across the whole playable extent,
// not just the spawn. This also reaches intentionally unbaked XTREME columns.
inline void verify_demo_world_pack(const std::filesystem::path &directory, std::string_view name) {
    const auto recipe = std::ranges::find(demoPackRecipes, name, &DemoPackRecipe::name);
    if (recipe == demoPackRecipes.end()) throw std::invalid_argument("Unknown Birch Demo world to verify");
    const auto authored = authored_mount(*recipe);
    const auto path = demo_pack_path(directory, *recipe);
    const auto packed = mount_world_pack(path, authored.definition, demo_pack_coverage(*recipe), demo_pack_revision(*recipe));
    if (packed.weather_profile() != authored.definition.weather_profile())
        throw std::runtime_error("Packed weather profile mismatch");
    const auto bounds = authored.playableWindow.value_or(authored.definition.bounds());
    std::uint32_t random = 0x0b1c4a05;
    const auto choose = [&](std::int64_t min, std::int64_t max) {
        random = random * 1664525U + 1013904223U;
        return min + static_cast<std::int64_t>((random >> 8U) % static_cast<std::uint64_t>(max - min));
    };
    const auto same = [](DistantSurface a, DistantSurface b) {
        return a.height == b.height && a.color == b.color;
    };
    for (int i = 0; i < 96; ++i) {
        const auto x = choose(bounds.min.x, bounds.max.x);
        const auto z = choose(bounds.min.z, bounds.max.z);
        const auto y = choose(bounds.min.y, bounds.max.y);
        if (!same(packed.navigation_surface(x, z), authored.definition.navigation_surface(x, z)) ||
            !same(packed.exterior_surface(x, z), authored.definition.exterior_surface(x, z)) ||
            packed.ground_height(x, z) != authored.definition.ground_height(x, z) ||
            packed.material({x, y, z}) != authored.definition.material({x, y, z}))
            throw std::runtime_error("Pack parity mismatch in " + std::string(name) + " at " +
                                     std::to_string(x) + "," + std::to_string(y) + "," + std::to_string(z));
    }
    std::cout << name << " pack parity: 96 voxel and typed terrain samples passed\n";
}

inline WorldMount load_demo_world_pack(const std::filesystem::path &directory, WorldMode mode,
                                       DemoSelection scene, RainforestDensity density) {
    const auto recipe = std::ranges::find_if(demoPackRecipes, [&](const DemoPackRecipe &candidate) {
        return candidate.scene == scene &&
               (scene != DemoSelection::hazardous || candidate.density == density) &&
               (scene != DemoSelection::legacy || candidate.mode == mode);
    });
    if (recipe == demoPackRecipes.end()) throw std::logic_error("No packed world recipe for this choice");
    auto mount = authored_mount(*recipe);
    mount.definition = mount_world_pack(demo_pack_path(directory, *recipe), std::move(mount.definition),
                                        demo_pack_coverage(*recipe), demo_pack_revision(*recipe));
    return mount;
}

} // namespace birch_demo
