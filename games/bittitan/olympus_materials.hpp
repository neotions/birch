#pragma once

#include "surface_mesh.hpp"

namespace bittitan::olympus {
inline birch::Vec3 terrain_face(birch::Vec3 normal, bool basalt, float shade) {
    return birch::encode_voxel_face(normal, basalt ? basaltTile : regolithTile, shade);
}
} // namespace bittitan::olympus
