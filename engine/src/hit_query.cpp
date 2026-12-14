#include "birch/hit_query.hpp"

#include <algorithm>
#include <cmath>
#include <tuple>

namespace birch {
namespace {
std::optional<float> entry(Vec3 origin, Vec3 delta, Aabb box) noexcept {
    if (!finite(box.min) || !finite(box.max) || !finite(delta))
        return {};
    const float lo[]{box.min.x, box.min.y, box.min.z};
    const float hi[]{box.max.x, box.max.y, box.max.z};
    const float at[]{origin.x, origin.y, origin.z};
    const float move[]{delta.x, delta.y, delta.z};
    double first = 0.0, last = 1.0;
    for (unsigned i = 0; i != 3; ++i) {
        if (lo[i] > hi[i])
            return {};
        if (move[i] == 0.F) {
            if (at[i] < lo[i] || at[i] > hi[i])
                return {};
            continue;
        }
        const double a = (static_cast<double>(lo[i]) - at[i]) / move[i];
        const double b = (static_cast<double>(hi[i]) - at[i]) / move[i];
        first = std::max(first, std::min(a, b));
        last = std::min(last, std::max(a, b));
        if (first > last)
            return {};
    }
    return static_cast<float>(first);
}
} // namespace

PointHit cast_point(Vec3 start, Vec3 end, HitTime time, const RayQuery &terrain,
                    std::span<const HitBox> boxes, std::span<const EntityHandle> exclude) noexcept {
    const auto delta = end - start;
    const float metres = std::sqrt(lengthSquared(delta));
    if (!finite(start) || !finite(end) || !std::isfinite(metres) || metres <= 0.F ||
        terrain.status == QueryStatus::invalid)
        return {HitStatus::invalid, 0.F, start, {}, 0, {}};
    const auto at = [&](HitStatus status, float fraction) {
        return PointHit{status, fraction, start + delta * fraction, {}, 0, {}};
    };
    const auto fraction = [&](float d) { return std::clamp(d / metres, 0.F, 1.F); };
    const auto against = [&](const HitBox &box) -> std::optional<float> {
        if (std::ranges::find(exclude, box.entity) != exclude.end())
            return {};
        const auto relative = delta - (time == HitTime::interval ? box.translation : Vec3{});
        if (box.yaw == 0.F)
            return entry(start, relative, box.start);
        if (!std::isfinite(box.yaw))
            return {};
        // Move the ray into the proxy frame. This keeps both the original
        // parameter and terrain distance valid for moving, oriented boxes.
        const float c = std::cos(box.yaw), s = std::sin(box.yaw);
        const auto inverse = [c, s](Vec3 v) {
            return Vec3{c * v.x + s * v.z, v.y, c * v.z - s * v.x};
        };
        const auto centre = (box.start.min + box.start.max) * .5F;
        const auto half = (box.start.max - box.start.min) * .5F;
        const auto local = inverse(start - centre);
        if (!finite(local))
            return {};
        return entry(local, inverse(relative), {half * -1.F, half});
    };
    float nearest = terrain.hit ? fraction(terrain.hit->distance) : 1.F;
    for (const auto &box : boxes)
        if (const auto t = against(box))
            nearest = std::min(nearest, *t);
    // Compare each candidate with the same global minimum, never pairwise.
    const float slop = std::min(.0001F / metres, .001F);
    if (terrain.status == QueryStatus::missingWorld) {
        const float boundary = fraction(terrain.firstUnproved.value_or(0.F));
        if (boundary <= nearest + slop)
            return at(terrain.outsideWorld ? HitStatus::outside : HitStatus::unavailable, boundary);
    }
    // A solid voxel wins a tie over an entity-backed blocker or scoring plate.
    if (terrain.hit && fraction(terrain.hit->distance) <= nearest + slop) {
        auto result = at(HitStatus::blocked, fraction(terrain.hit->distance));
        result.voxel = terrain.hit;
        return result;
    }
    const HitBox *chosen = nullptr;
    float chosenTime = 1.F;
    for (const auto &box : boxes) {
        const auto t = against(box);
        if (!t || *t > nearest + slop)
            continue;
        if (!chosen || std::tuple{!box.blocker, box.entity, box.region, *t} <
                           std::tuple{!chosen->blocker, chosen->entity, chosen->region, chosenTime}) {
            chosen = &box;
            chosenTime = *t;
        }
    }
    if (!chosen)
        return at(HitStatus::clear, 1.F);
    auto result = at(chosen->blocker ? HitStatus::blocked : HitStatus::target, chosenTime);
    result.entity = chosen->entity;
    result.region = chosen->region;
    return result;
}

} // namespace birch
