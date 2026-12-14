#pragma once
#include <stdexcept>

namespace birch {

// The renderer may reject a new buffer before publishing it. No ownership
// transfers on failure. The streamer can then reclaim less important detail.
struct TerrainCapacityError final : std::length_error {
    using std::length_error::length_error;
};

} // namespace birch
