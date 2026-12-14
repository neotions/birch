#pragma once

#include "birch/packed_world.hpp"
#include "knockwater_layout.hpp"

namespace dangerous_cavern::knockwater {

inline constexpr std::string_view packName = "cavern-vertical.birchpack";
inline constexpr std::uint64_t packRevision = 6U;
inline constexpr std::size_t prefetchReserveBytes = 48U * 1024U * 1024U;

[[nodiscard]] std::shared_ptr<const birch::WorldSceneProvider> scene();
[[nodiscard]] inline birch::WorldDefinition load_pack(const std::filesystem::path &path) {
    return birch::mount_world_pack(path, birch::WorldDefinition{scene()},
                                   birch::PackedCoverage::complete, packRevision);
}
[[nodiscard]] std::optional<birch::LightingVolume>
lighting(Vec3 eye, std::optional<birch::PointLight> cast = {});
[[nodiscard]] unsigned tier(Vec3 feet) noexcept;
[[nodiscard]] birch::DistantSurface map_surface(unsigned layer, std::int64_t x, std::int64_t z);

} // namespace dangerous_cavern::knockwater
