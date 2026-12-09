#include "birch/weather.hpp"

#include "section_mesh.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace birch {
namespace {
constexpr unsigned spawnHour = 8;

float ramp(float start, float end, float value) {
    const float t = std::clamp((value - start) / (end - start), 0.F, 1.F);
    return t * t * (3.F - 2.F * t);
}
constexpr Vec3 linear(Vec3 display) {
    return {display.x * display.x, display.y * display.y, display.z * display.z};
}
constexpr std::array<float, 4> rgba(Vec3 color, float amount) {
    return {color.x, color.y, color.z, amount};
}

struct CloudProfile {
    int cell, height, halfX, halfZ, altitude;
    Color tint;
};
constexpr std::array profiles{
    CloudProfile{32, 5, 7, 5, 352, {.89F, .92F, .96F, .40F}},
    CloudProfile{32, 2, 9, 7, 544, {.73F, .79F, .86F, .30F}},
    CloudProfile{16, 2, 15, 7, 672, {.93F, .95F, .99F, .32F}},
};
constexpr auto index(CloudType type) {
    return static_cast<std::size_t>(type);
}
std::uint64_t hash(std::uint64_t seed, std::int64_t x, std::int64_t z) {
    return CellHash::mix(static_cast<std::uint64_t>(x) ^
                         CellHash::mix(static_cast<std::uint64_t>(z) + seed));
}
float fraction(std::uint64_t bits) {
    return static_cast<float>(bits >> 40U) / 16777216.F;
}
float lobe(float x, float y, float z, Vec3 center, Vec3 radius) {
    const Vec3 d{(x - center.x) / radius.x, (y - center.y) / radius.y,
                 (z - center.z) / radius.z};
    return 1.F - lengthSquared(d);
}

bool filled(CloudType type, const CloudProfile &p, unsigned variant, int x, int y, int z) {
    if (x < -p.halfX || x >= p.halfX || z < -p.halfZ || z >= p.halfZ || y < 0 || y >= p.height)
        return false;
    if (variant & 1U)
        x = -x - 1;
    if (variant & 2U)
        z = -z - 1;
    const float u = static_cast<float>(x) + .5F, v = static_cast<float>(y) + .5F,
                w = static_cast<float>(z) + .5F;
    const float grain = fraction(hash(71 + variant, x, z));
    if (type == CloudType::cumulus) {
        const auto volume = std::max({
            lobe(u, v, w, {-1.F, 1.5F, 0.F}, {5.5F, 1.65F, 3.6F}),
            lobe(u, v, w, {-3.1F, 2.1F, -1.F}, {3.1F, 2.2F, 2.7F}),
            lobe(u, v, w, {2.3F, 2.4F, .3F}, {3.4F, 2.3F, 3.F}),
            lobe(u, v, w, {4.F, 1.1F, 2.2F}, {3.1F, 1.12F, 2.1F}),
        });
        return volume + .22F * (grain - .5F) > 0.F;
    }
    if (type == CloudType::stratus) {
        // Thin banks break around two offset openings.
        const auto sheet = std::max(
            lobe(u, v, w, {-2.5F, .35F, -1.8F}, {6.7F, 1.28F, 4.5F}),
            lobe(u, v, w, {2.F, .5F, 1.4F}, {6.7F, 1.15F, 4.8F}));
        const auto hole = std::max(lobe(u, 0, w, {.3F, 0, 0}, {2.8F, 1.F, 1.6F}),
                                   lobe(u, 0, w, {-4.2F, 0, -3.4F}, {1.5F, 1.F, 1.1F}));
        return sheet + .25F * (grain - .5F) > 0.F && hole < 0.F;
    }
    // Fine cells give the three wind-swept ribbons thinner tapered edges.
    const float bend = .20F * u + .014F * u * u;
    const float streak = std::max({
        lobe(u, v, w - bend, {-2.F, .48F, -1.4F}, {12.F, .80F, 1.28F}),
        lobe(u, v, w - bend, {3.F, .58F, 1.6F}, {9.F, .60F, 1.08F}),
        lobe(u, v, w - bend, {-5.F, .48F, -4.1F}, {8.F, .64F, .74F}),
    });
    return streak + .16F * (grain - .5F) > 0.F;
}
} // namespace

namespace {
WorldCalendar calendar_from_epoch(std::uint64_t elapsedTicks, std::uint64_t day, unsigned hour) noexcept {
    const auto afterMidnight = elapsedTicks % kWorldTicksPerDay + hour * kWorldTicksPerHour;
    const auto days = day + elapsedTicks / kWorldTicksPerDay + afterMidnight / kWorldTicksPerDay;
    const auto inDay = afterMidnight % kWorldTicksPerDay;
    return {1 + days / kWorldDaysPerYear, 1 + static_cast<unsigned>(days % kWorldDaysPerYear),
            static_cast<unsigned>(inDay / kWorldTicksPerHour),
            static_cast<unsigned>(inDay % kWorldTicksPerHour / (kWorldTicksPerHour / 60U)),
            static_cast<float>(inDay) / static_cast<float>(kWorldTicksPerHour)};
}

} // namespace

WorldCalendar world_calendar(std::uint64_t elapsedTicks) noexcept {
    return calendar_from_epoch(elapsedTicks, 0, spawnHour);
}

WorldCalendar WorldClock::calendar(std::uint64_t simulationTicks) const noexcept {
    return calendar_from_epoch(simulationTicks - simulationEpoch_, dayEpoch_, hourEpoch_);
}

bool WorldClock::set_hour(std::uint64_t simulationTicks, unsigned hour) noexcept {
    if (hour >= 24 || simulationTicks < simulationEpoch_)
        return false;
    const auto current = calendar(simulationTicks);
    dayEpoch_ = (current.year - 1) * kWorldDaysPerYear + current.day - 1;
    hourEpoch_ = hour;
    simulationEpoch_ = simulationTicks;
    return true;
}

Atmosphere sample_atmosphere(float hour, float weight, AtmosphereLighting lighting) noexcept {
    if (!lighting.valid())
        lighting = {};
    const float phase = (hour - 6.F) * (std::numbers::pi_v<float> / 12.F);
    const float rise = std::sin(phase);
    const Vec3 sun = normalize({std::cos(phase), .87F * rise, -.42F * rise});
    const float day = ramp(-.19F, .36F, sun.y);
    const float warm = (1.F - ramp(.035F, .39F, std::abs(sun.y))) * ramp(-.25F, -.025F, sun.y);
    const float twilight = ramp(-.24F, -.09F, sun.y) * (1.F - ramp(-.08F, .017F, sun.y));
    const float key = ramp(-.017F, .19F, sun.y);
    const auto sunlight = lerp(linear({1.F, .49F, .22F}), linear({1.F, .94F, .82F}),
                               ramp(.035F, .6F, sun.y));
    return {
        rgba(sun, std::clamp(weight, 0.F, 1.F)),
        rgba(lerp(linear({.105F, .151F, .25F}), linear({.67F, .82F, .88F}), day) * lighting.skyGain, warm),
        rgba(lerp(linear({.039F, .061F, .13F}), linear({.20F, .46F, .73F}), day) * lighting.skyGain, twilight),
        rgba(sunlight * (.42F * key) * lighting.keyGain, ramp(-.014F, .038F, sun.y)),
        rgba(lerp(linear({.27F, .34F, .51F}), linear({.82F, .87F, .94F}), day) * lighting.ambientGain, day)
    };
}

CloudSample sample_cloud(const WeatherState &state, CloudType type, std::int64_t tx,
                         std::int64_t tz) noexcept {
    const auto i = index(type);
    const auto &profile = profiles[i];
    const auto bits = hash(state.seed + 503U * i, tx, tz);
    // A protected margin keeps adjacent tiles' closed surfaces disjoint.
    const auto x = static_cast<int>((bits >> 12U) & 1U);
    const auto z = static_cast<int>((bits >> 19U) & 1U);
    return {{static_cast<float>(tx) * kWeatherTile + kWeatherTile / 2.F +
                 static_cast<float>(x * profile.cell),
             static_cast<float>(profile.altitude),
             static_cast<float>(tz) * kWeatherTile + kWeatherTile / 2.F +
                 static_cast<float>(z * profile.cell)},
            static_cast<unsigned>((bits >> 32U) & 3U), profile.cell,
            fraction(bits) < state.coverage[i]};
}

CloudLayer::CloudLayer(WeatherState state) : state_(state) {
    for (std::size_t i = 0; i < profiles.size(); ++i) {
        const auto type = static_cast<CloudType>(i);
        const auto &profile = profiles[i];
        for (unsigned variant = 0; variant < shapes_[i].size(); ++variant) {
            auto &shape = shapes_[i][variant];
            const std::array minima{-profile.halfX, 0, -profile.halfZ};
            const std::array sizes{2 * profile.halfX, profile.height, 2 * profile.halfZ};
            // Merge only coplanar faces in a template. Gaps and the stepped
            // outline stay identical, while the per-view sort sees fewer faces.
            for (std::size_t face = 0; face < detail::kFaceDirections.size(); ++face) {
                const auto axis = face / 2;
                const auto u = (axis + 1) % 3, v = (axis + 2) % 3;
                const int columns = sizes[u], rows = sizes[v];
                std::vector<std::uint8_t> mask(static_cast<std::size_t>(columns * rows));
                const auto exposed = [&](int x, int y) -> std::uint8_t & {
                    return mask[static_cast<std::size_t>(y * columns + x)];
                };
                for (int plane = 0; plane < sizes[axis]; ++plane) {
                    auto cell = minima;
                    cell[axis] += plane;
                    for (int y = 0; y < rows; ++y)
                        for (int x = 0; x < columns; ++x) {
                            cell[u] = minima[u] + x;
                            cell[v] = minima[v] + y;
                            auto neighbor = cell;
                            neighbor[axis] += face % 2 == 0 ? 1 : -1;
                            exposed(x, y) =
                                filled(type, profile, variant, cell[0], cell[1], cell[2]) &&
                                !filled(type, profile, variant, neighbor[0], neighbor[1], neighbor[2]);
                        }
                    for (int y = 0; y < rows; ++y)
                        for (int x = 0; x < columns; ++x) {
                            if (!exposed(x, y))
                                continue;
                            int width = 1, height = 1;
                            while (x + width < columns && exposed(x + width, y))
                                ++width;
                            for (int next = y + 1; next < rows; ++next) {
                                int span = 0;
                                while (span < width && exposed(x + span, next))
                                    ++span;
                                if (span != width)
                                    break;
                                ++height;
                            }
                            for (int dy = 0; dy < height; ++dy)
                                for (int dx = 0; dx < width; ++dx)
                                    exposed(x + dx, y + dy) = 0;
                            cell[u] = minima[u] + x;
                            cell[v] = minima[v] + y;
                            std::array<float, 3> extents{1.F, 1.F, 1.F};
                            extents[u] = static_cast<float>(width);
                            extents[v] = static_cast<float>(height);
                            Face surface{};
                            for (std::size_t k = 0; k < surface.corners.size(); ++k) {
                                const auto corner = detail::kFaceCorners[face][k];
                                surface.corners[k] =
                                    Vec3{static_cast<float>(cell[0]) + corner.x * extents[0],
                                         static_cast<float>(cell[1]) + corner.y * extents[1],
                                         static_cast<float>(cell[2]) + corner.z * extents[2]} *
                                    static_cast<float>(profile.cell);
                            }
                            surface.center = (surface.corners[0] + surface.corners[2]) * .5F;
                            surface.normal = detail::kFaceNormals[face];
                            shape.push_back(surface);
                        }
                }
            }
        }
    }
}

void CloudLayer::append(std::vector<DrawVertex> &out, Vec3 eye, Vec3 aim, float terrainDistance,
                        float fov, float aspect) {
    if (!finite(eye) || !finite(aim) || !std::isfinite(terrainDistance) ||
        std::abs(eye.x) > 1000000.F || std::abs(eye.z) > 1000000.F)
        return;
    aim = normalized(aim);
    const float tangent = std::tan(std::clamp(fov, 1.F, 150.F) * (std::numbers::pi_v<float> / 360.F));
    const float cone = 1.F / std::sqrt(1.F + tangent * tangent * (1.F + aspect * aspect));
    const float distance = std::clamp(terrainDistance * 1.5F, 1800.F, kMaxCloudDistance);
    const int radius = static_cast<int>(std::ceil(distance / kWeatherTile)) + 1;
    const auto tx = static_cast<std::int64_t>(std::floor(eye.x / kWeatherTile));
    const auto tz = static_cast<std::int64_t>(std::floor(eye.z / kWeatherTile));
    if (radius != radius_ || tx != tileX_ || tz != tileZ_) {
        placements_.clear();
        tileX_ = tx;
        tileZ_ = tz;
        radius_ = radius;
        for (auto z = tz - radius; z <= tz + radius; ++z)
            for (auto x = tx - radius; x <= tx + radius; ++x)
                for (std::size_t i = 0; i < profiles.size(); ++i) {
                    const auto type = static_cast<CloudType>(i);
                    const auto sample = sample_cloud(state_, type, x, z);
                    if (sample.present)
                        placements_.push_back({sample, type});
                }
    }

    visible_.clear();
    for (const auto &placement : placements_) {
        const auto &sample = placement.sample;
        const auto &profile = profiles[index(placement.type)];
        const float halfHeight = static_cast<float>(profile.height * sample.cellSize) * .5F;
        const Vec3 relative = sample.origin + Vec3{0, halfHeight, 0} - eye;
        const float range = length(relative);
        if (range >= distance || dot(relative, aim) < cone * range - 440.F)
            continue;
        auto tint = profile.tint;
        tint.a *= 1.F - ramp(distance * .66F, distance, range);
        if (tint.a <= .005F)
            continue;
        const auto &shape = shapes_[index(placement.type)][sample.variant];
        for (const auto &face : shape) {
            const auto delta = sample.origin + face.center - eye;
            if (dot(delta, face.normal) >= 0.F)
                continue; // A shell contributes only the faces the eye can see from outside.
            const float depth = dot(delta, aim);
            if (depth < -32.F)
                continue;
            visible_.push_back({&face, sample.origin, depth, tint});
        }
    }

    std::sort(visible_.begin(), visible_.end(), [](const VisibleFace &a, const VisibleFace &b) {
        if (a.depth != b.depth)
            return a.depth > b.depth;
        const Vec3 pa = a.origin + a.face->center, pb = b.origin + b.face->center;
        if (pa.y != pb.y)
            return pa.y < pb.y;
        if (pa.x != pb.x)
            return pa.x < pb.x;
        return pa.z < pb.z;
    });
    out.reserve(out.size() + visible_.size() * 6U);
    for (const auto &face : visible_)
        for (const auto corner : detail::kTriangleCorners)
            out.push_back({face.origin + face.face->corners[corner], face.face->normal, face.color});
}

} // namespace birch
