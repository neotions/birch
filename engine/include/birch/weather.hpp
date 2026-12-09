#pragma once

#include "birch/draw_vertex.hpp"
#include "birch/lighting.hpp"

#include <array>
#include <cstdint>
#include <vector>

namespace birch {

inline constexpr std::uint64_t kWorldTicksPerSecond = 120;
inline constexpr std::uint64_t kWorldTicksPerHour = 60 * kWorldTicksPerSecond;
inline constexpr std::uint64_t kWorldTicksPerDay = 24 * kWorldTicksPerHour;
inline constexpr unsigned kWorldDaysPerYear = 365;

struct WorldCalendar {
    std::uint64_t year;
    unsigned day, hour, minute;
    float solarHour;
};

[[nodiscard]] WorldCalendar world_calendar(std::uint64_t elapsedTicks) noexcept;

// Session clock for lighting and calendar UI. Setting an hour never changes
// the simulation tick or replays scheduled gameplay. Call with monotonic ticks.
class WorldClock {
  public:
    [[nodiscard]] WorldCalendar calendar(std::uint64_t simulationTicks) const noexcept;
    [[nodiscard]] bool set_hour(std::uint64_t simulationTicks, unsigned hour) noexcept;

  private:
    std::uint64_t simulationEpoch_{}, dayEpoch_{};
    unsigned hourEpoch_{8};
};

// Five std140 float4s. Colors are linear; the final channel carries a weight.
struct Atmosphere {
    std::array<float, 4> sun{}, horizon{}, zenith{}, key{}, ambient{};
};
[[nodiscard]] Atmosphere sample_atmosphere(float solarHour, float cycleWeight,
                                           AtmosphereLighting lighting = {}) noexcept;

enum class CloudType { cumulus, stratus, cirrus };
inline constexpr int kWeatherTile = 640;
inline constexpr float kMaxCloudDistance = 8192.F;

struct WeatherState {
    std::uint64_t seed{39};
    std::array<float, 3> coverage{.53F, .28F, .36F};
};

struct CloudSample {
    Vec3 origin;
    unsigned variant;
    int cellSize;
    bool present;
};

// Immutable tile sampling is independent of the terrain and observer. Future
// weather logic can provide a new coverage sample without changing voxel terrain.
[[nodiscard]] CloudSample sample_cloud(const WeatherState &, CloudType, std::int64_t tileX,
                                       std::int64_t tileZ) noexcept;

// Templates own their exposed faces once. The per-view buffer only sorts and
// expands front-facing faces from the bounded visible placements.
class CloudLayer {
  public:
    explicit CloudLayer(WeatherState state = {});
    void append(std::vector<DrawVertex> &out, Vec3 eye, Vec3 aim, float terrainDistance,
                float fov = 78.F, float aspect = 16.F / 9.F);

  private:
    struct Face {
        std::array<Vec3, 4> corners;
        Vec3 center, normal;
    };
    struct Placement {
        CloudSample sample;
        CloudType type;
    };
    struct VisibleFace {
        const Face *face;
        Vec3 origin;
        float depth;
        Color color;
    };

    WeatherState state_;
    std::array<std::array<std::vector<Face>, 4>, 3> shapes_;
    std::vector<Placement> placements_;
    std::vector<VisibleFace> visible_;
    std::int64_t tileX_{}, tileZ_{};
    int radius_{-1};
};

} // namespace birch
