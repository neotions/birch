#pragma once

#include "birch/light_selection.hpp"
#include "birch/render.hpp"
#include <array>
#include <cmath>

namespace birch::scattering {

using Matrix = std::array<float, 16>;
using Vector = std::array<float, 4>;
inline constexpr unsigned tilesAcross = 4;

struct alignas(16) Frame {
    Matrix sunVP{};
    std::array<Matrix, 13> localVP{};
    Vector origin{}, forward{}, right{}, up{}, sunlight{}, sunDir{}, control{};
    std::array<Vector, 3> position{}, tint{}, axis{}, cone{};
    Vector volumeMin{}, volumeMax{};
    std::array<Vector, 16> roof{};
};
static_assert(sizeof(Frame) == 14 * 64 + 37 * 16);

inline Vector vector(Vec3 v, float w = 0) {
    return {v.x, v.y, v.z, w};
}

// Square left-handed projection. Use a second reference axis for cube poles
// and for spotlights pointing directly up or down.
inline Matrix light_projection(Vec3 eye, Vec3 f, float scale, float radius) {
    const auto ref = std::abs(f.y) > .99F ? Vec3{0, 0, 1} : Vec3{0, 1, 0};
    const auto r = normalized(cross(ref, f)) * scale;
    const auto u = cross(f, r);
    constexpr float nearPlane = .035F;
    const float z = radius / (radius - nearPlane);
    return {r.x,         u.x,     f.x * z,      f.x,          r.y,
            u.y,         f.y * z, f.y,          r.z,          u.z,
            f.z * z,     f.z,     -dot(r, eye), -dot(u, eye), -(dot(f, eye) + nearPlane) * z,
            -dot(f, eye)};
}

struct Plan {
    Frame frame;
    unsigned views{}, sources{};

    [[nodiscard]] float fixture_gain(const PointLight &light) const {
        for (unsigned i = 0; i < sources; ++i)
            if (frame.position[i] == vector(light.position, light.radius))
                return 1.F;
        return light.unshadowedGain;
    }

    void prepare(const CameraView &camera, Volumetrics air, float aspect) {
        *this = {};
        constexpr float radians = .00872664626F;
        const auto axes = camera.axes();
        const float scale = std::tan(camera.fov_deg * radians);
        frame.origin = vector(camera.eye, camera.far_distance);
        frame.forward = vector(axes.forward);
        frame.right = vector(axes.right * (scale * aspect));
        frame.up = vector(axes.up * scale);
        frame.control = {float(air.steps), air.reach, air.density, 0.F};
        if (camera.lighting) {
            const auto &v = *camera.lighting;
            frame.volumeMin = vector(v.bounds.min, 1.F);
            const bool overhang = v.bounds.max.z > v.bounds.min.z && std::isfinite(v.skyFalloff);
            frame.volumeMax = vector(v.bounds.max, overhang ? v.skyFalloff : 0.F);
            for (std::size_t i = 0; i < v.roof.size(); ++i)
                frame.roof[i] = {v.roof[i].edgeX, v.roof[i].topY, 0, 0};
        }
        auto offer = [&](const PointLight &light, Vec3 direction, float outer, float inner,
                         bool interiorOnly = false) {
            const bool cube = outer < .02F;
            const unsigned cost = cube ? 6 : 1;
            if (sources >= frame.position.size() || views + cost > air.localViews ||
                !finite(light.position) || !finite(light.color) || !std::isfinite(light.radius) ||
                light.radius <= .04F || lengthSquared(light.color) <= 0.F ||
                lengthSquared(light.position - camera.eye) >
                    (air.reach + light.radius) * (air.reach + light.radius))
                return;
            const auto n = sources++;
            frame.position[n] = vector(light.position, light.radius);
            frame.tint[n] = vector(light.color * .68F, float(views));
            frame.axis[n] = vector(direction, outer);
            frame.cone[n] = {inner, cube ? 1.F : 0.F, interiorOnly ? 1.F : 0.F, 0.F};
            if (cube) {
                constexpr Vec3 faces[]{{1, 0, 0},  {-1, 0, 0}, {0, 1, 0},
                                       {0, -1, 0}, {0, 0, 1},  {0, 0, -1}};
                for (auto face : faces)
                    frame.localVP[views++] =
                        light_projection(light.position, face, 1.F, light.radius);
            } else {
                const float zoom = outer / std::sqrt(1.F - outer * outer);
                frame.localVP[views++] =
                    light_projection(light.position, direction, zoom, light.radius);
            }
        };
        if (camera.spotlight) {
            const auto &spot = *camera.spotlight;
            if (spot.outerCos == -1.F)
                offer(spot.light, {}, -1.F, 1.F);
            else if (spot.outerCos > -1.F && spot.outerCos < spot.innerCos &&
                     spot.innerCos <= 1.F && finite(spot.direction) &&
                     lengthSquared(spot.direction) > .01F)
                offer(spot.light, normalized(spot.direction), spot.outerCos, spot.innerCos);
        }
        auto points = camera.point_lights();
        for (auto &light : points.first(std::min(points.size(), kMaxDynamicPointLights)))
            offer(light, {}, -1.F, 1.F);
        if (camera.lighting && views + 6 <= air.localViews) {
            const auto &v = *camera.lighting;
            const auto p = camera.eye;
            const bool inside = p.x >= v.bounds.min.x && p.y >= v.bounds.min.y &&
                                p.z >= v.bounds.min.z && p.x <= v.bounds.max.x &&
                                p.y <= v.bounds.max.y && p.z <= v.bounds.max.z;
            // Prefer nearby, bright fixtures in view. Reserve held and gameplay
            // lights first. Stationary fixtures need no interpolation history.
            LightHistory scratch;
            LightSelection ranked(scratch, 1.F);
            for (std::size_t index = 0; index < v.lights.size(); ++index) {
                const auto &light = v.lights[index];
                if (!inside && !light.worldSpace)
                    continue;
                const auto delta = light.position - p;
                const float facing = dot(delta, axes.forward) < -light.radius ? .1F : 1.F;
                const float area = light.radius * light.radius / (1.F + lengthSquared(delta));
                ranked.offer(index + 1, facing * area * length(light.color), light);
            }
            std::array<PointLight, kMaxDynamicPointLights> lamps{};
            const auto count = ranked.publish(scratch, lamps);
            for (std::size_t i = 0; i < count; ++i)
                offer(lamps[i], {}, -1.F, 1.F, !lamps[i].worldSpace);
        }
        frame.control[3] = float(sources);
    }
};

} // namespace birch::scattering
