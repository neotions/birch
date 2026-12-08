#pragma once

namespace birch {

// Requested sampling quality. A device may step down when it cannot support
// both the color and depth targets at the requested count.
enum class Antialiasing { off, msaa2, msaa4, msaa8 };

} // namespace birch
