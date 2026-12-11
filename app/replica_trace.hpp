#pragma once

#include "birch/math.hpp"

#include <chrono>
#include <cstdint>
#include <optional>

namespace birch::app {

// Observations only. No game authority or host/client clock synchronisation
// is implied. received is when this client polled the accepted snapshot.
struct ReplicaTrace {
    std::uint64_t receivedCount{}, presentedTick{};
    std::chrono::steady_clock::time_point received{};
    std::uint32_t acknowledgedMotion{};
    // Local movement prediction: lifetime corrections from host samples and
    // inputs the host hasn't applied yet. Zero for a replica that doesn't predict.
    std::uint64_t corrections{};
    std::uint32_t unacked{};
    struct Body {
        std::uint64_t actor{};
        Vec3 feet{};
        float yaw{};
    };
    std::optional<Body> peer;
};

} // namespace birch::app
