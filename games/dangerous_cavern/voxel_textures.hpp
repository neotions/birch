#pragma once

#include "../birch_demo/voxel_textures.hpp"

#include <algorithm>
#include <array>
#include <filesystem>

namespace dangerous_cavern {
enum CavernTexture : birch::VoxelTextureLayer {
    meadowStipple = birch_demo::VoxelTexture::deck + 1,
    forestStipple, limewash, dampStone,
};

// Keep the inherited material IDs stable. The standalone game adds layers;
// Birch Demo still sees exactly the original set.
inline auto voxel_texture_files(const std::filesystem::path &assetRoot) {
    const auto shared = birch_demo::voxel_texture_files(assetRoot);
    const auto local = assetRoot / "games/dangerous_cavern/textures";
    std::array<std::filesystem::path, dampStone> tiles{};
    std::ranges::copy(shared, tiles.begin());
    tiles[meadowStipple-1] = local / "meadow-stipple.png";
    tiles[forestStipple-1] = local / "forest-stipple.png";
    tiles[limewash-1] = local / "limewash.png";
    tiles[dampStone-1] = local / "damp-stone.png";
    return tiles;
}
} // namespace dangerous_cavern
