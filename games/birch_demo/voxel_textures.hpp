#pragma once
#include "birch/world.hpp"
#include <filesystem>

namespace birch_demo {
enum VoxelTexture : birch::VoxelTextureLayer { dirt = 1, bark, stone, grotto, deck };
inline auto voxel_texture_files(const std::filesystem::path &assetRoot) {
    const auto tiles = assetRoot / "games/birch_demo/textures";
    return std::array{tiles / "dirt.png", tiles / "bark.png", tiles / "stone.png",
                      tiles / "grotto.png", tiles / "deck.png"};
}
} // namespace birch_demo
