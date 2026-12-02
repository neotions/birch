#pragma once

#include "birch/math.hpp"

namespace birch {

// World-space triangle input shared by the CPU builder and renderer.
struct DrawVertex {
    Vec3 position, normal;
    Color color;
};

} // namespace birch
