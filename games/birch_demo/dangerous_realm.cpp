#include "dangerous_realm.hpp"
#include "voxel_textures.hpp"
#include "../shared/dangerous/dangerous_dungeon.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace birch_demo {
namespace {
using namespace birch;
constexpr int kSide = 256, kHeight = 96;
namespace dd = dangerous_dungeon;

constexpr Vec3 metres(float x, float y, float z) noexcept {
    return Vec3{x, y, z} * kWorldVoxelSize;
}

#include "dangerous_ruins.inl"
} // namespace

std::shared_ptr<const birch::WorldSceneProvider> dangerous_realm() {
    return std::make_shared<const DangerousScene>();
}

birch::LightingVolume dangerous_lighting(Vec3 eye, std::optional<PointLight> held) noexcept {
    LightingVolume volume{Aabb{metres(-1.F,-1.F,-1.F), metres(257.F,97.F,257.F)}, .32F, {}};
    std::array<float, 2> distances{std::numeric_limits<float>::max(),std::numeric_limits<float>::max()};
    const std::size_t first = held ? 1U : 0U;
    if (held)
        volume.lights[0] = *held;
    for (const auto &fixture : kFixtures) {
        // The light originates just in front of the solid crystal cell.
        const auto position = metres(static_cast<float>(fixture.x)+.5F,
            static_cast<float>(fixture.y)+.5F, static_cast<float>(fixture.z)-.15F);
        const auto score = lengthSquared(eye-position);
        for (std::size_t i = first; i < volume.lights.size(); ++i) {
            if (score >= distances[i])
                continue;
            if (i+1 < volume.lights.size()) {
                distances[i+1] = distances[i];
                volume.lights[i+1] = volume.lights[i];
            }
            distances[i] = score;
            volume.lights[i] = {position, fixture.radius, fixture.color};
            break;
        }
    }
    return volume;
}

} // namespace birch_demo
