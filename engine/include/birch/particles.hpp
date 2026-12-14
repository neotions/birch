#pragma once
#include "birch/animation.hpp"

#include <span>

namespace birch {
// Sample an immutable world-space event at a simulation age in seconds.
// The caller owns timing, rendering and output storage. No physics or damage.
inline constexpr std::size_t kMaxBurstParticles = 512;
struct ParticleBurst {
    std::size_t count{};
    float lifetime{1};
    Vec3 minimumVelocity{}, maximumVelocity{}, acceleration{0, -9.81F, 0};
    AnimationTrack<float> size{1, 0};
    AnimationTrack<Vec3> tint{{1, 1, 1}, {1, 1, 1}};
};
struct ParticleSample {
    Vec3 position, velocity, tint;
    float size;
    friend bool operator==(const ParticleSample &, const ParticleSample &) = default;
};
struct ParticleBatch {
    std::size_t written{}, dropped{};
};

// Invalid, future or expired events return no live samples. A smaller budget
// retains the same prefix, so other effects cannot reshuffle surviving sparks.
[[nodiscard]] inline ParticleBatch sample_burst(const ParticleBurst &p, Vec3 origin,
                                                std::uint32_t seed, float seconds,
                                                std::span<ParticleSample> output) noexcept {
    if (!std::isfinite(seconds) || seconds < 0 || !std::isfinite(p.lifetime) ||
        seconds >= p.lifetime || !finite(origin) || !finite(p.minimumVelocity) ||
        !finite(p.maximumVelocity) || !finite(p.acceleration) || !finite(p.tint.from) ||
        !finite(p.tint.to) || !std::isfinite(p.size.from) || !std::isfinite(p.size.to) ||
        p.size.from < 0 || p.size.to < 0)
        return {};
    const auto count = std::min({p.count, output.size(), kMaxBurstParticles});
    const float phase = seconds / p.lifetime;
    const auto tint = p.tint.sample(phase);
    const auto size = p.size.sample(phase);
    auto random = [&](float lo, float hi) {
        seed = seed * 1664525u + 1013904223u;
        return std::lerp(lo, hi, float(seed >> 8U) / 16777216.F);
    };
    const auto lo = p.minimumVelocity, hi = p.maximumVelocity, dv = p.acceleration * seconds;
    for (std::size_t i = 0; i < count; ++i) {
        const Vec3 v{random(lo.x, hi.x), random(lo.y, hi.y), random(lo.z, hi.z)};
        const ParticleSample sample{origin + (v + dv * .5F) * seconds, v + dv, tint, size};
        if (!finite(sample.position) || !finite(sample.velocity) || !finite(tint) ||
            !std::isfinite(size))
            return {};
        output[i] = sample;
    }
    return {count, p.count - count};
}
} // namespace birch
