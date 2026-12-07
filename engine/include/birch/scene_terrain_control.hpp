#pragma once
#include "birch/world.hpp"

namespace birch {

// Data supplied by a game which wants an interactable terrain fixture. This
// is not a built-in terrain edit opcode or part of the World asset encoding.
struct SceneTerrainControl {
    std::string_view name;
    Vec3 controlFeet;
    WorldBounds editBox;       // Integer cell range, max exclusive.
    std::string_view material;
};

} // namespace birch

