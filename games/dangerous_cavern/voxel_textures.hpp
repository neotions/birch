#pragma once

#include "../birch_demo/voxel_textures.hpp"

#include <algorithm>
#include <array>
#include <filesystem>

namespace dangerous_cavern {
enum CavernTexture : birch::VoxelTextureLayer {
    meadowStipple = birch_demo::VoxelTexture::deck + 1,
    forestStipple, limewash, dampStone,
    gravelDetail, boneDetail, mossDetail, foliageDetail, pineDetail, grainDetail, flowstoneDetail, birchDetail, slateDetail, brickDetail, shinglesDetail,
};

// Keep the inherited material IDs stable. The standalone game adds layers;
// Birch Demo still sees exactly the original set.
inline auto voxel_texture_files(const std::filesystem::path &assetRoot) {
    const auto shared = birch_demo::voxel_texture_files(assetRoot);
    const auto local = assetRoot / "games/dangerous_cavern/textures";
    std::array<std::filesystem::path, shinglesDetail> tiles{};
    std::ranges::copy(shared, tiles.begin());
    tiles[meadowStipple-1] = local / "meadow-stipple.png";
    tiles[forestStipple-1] = local / "forest-stipple.png";
    tiles[limewash-1] = local / "limewash.png";
    tiles[dampStone-1] = local / "damp-stone.png";
    tiles[gravelDetail-1] = local / "gravel.png";
    tiles[boneDetail-1] = local / "bone.png";
    tiles[mossDetail-1] = local / "moss.png";
    tiles[foliageDetail-1] = local / "foliage.png";
    tiles[pineDetail-1] = local / "pine.png";
    tiles[grainDetail-1] = local / "grain.png";
    tiles[flowstoneDetail-1] = local / "flowstone.png";
    tiles[birchDetail-1] = local / "birch.png";
    tiles[slateDetail-1] = local / "slate.png";
    tiles[brickDetail-1] = local / "brick.png";
    tiles[shinglesDetail-1] = local / "shingles.png";
    return tiles;
}
} // namespace dangerous_cavern
