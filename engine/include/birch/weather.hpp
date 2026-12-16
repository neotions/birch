#pragma once

#include "birch/draw_vertex.hpp"
#include "birch/lighting.hpp"

#include <array>
#include <cstdint>
#include <optional>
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

// The world owns this immutable recipe. Seconds are active simulation time,
// distances and horizontal velocities are in metres and metres per second.
// Altitude band in metres with smooth transitions at both limits.
// A missing band keeps all precipitation liquid.
struct SnowBand {
    float starts{}, full{};
    bool operator==(const SnowBand &) const = default;
};

struct WeatherProfile {
    unsigned periodSeconds{};
    std::array<float, 4> cloudPhases{}; // build start/end, clearing start/end
    std::array<float, 3> bankCoverage{};
    Vec3 direction{1, 0, 0}; // Horizontal unit direction of the rain front.
    float cloudSpeed{}, frontSpeed{}, frontOrigin{};
    float rise{}, hold{}, fade{};
    Vec3 horizon{}, zenith{}; // Linear-light overcast palette.
    float keyGain{1}, ambientGain{1}, diskGain{1};
    // Clouds follow the front's direction unless the world specifies wind aloft.
    std::optional<Vec3> cloudDirection{};
    // Zero retains the terrain-derived range. A positive radius in metres
    // controls only cloud tiles and their fade, independently of terrain.
    float cloudDistance{};
    // Horizontal prevailing wind near the ground. A gust adds up to
    // gustSpeed along this vector. Zero wind keeps the air still.
    Vec3 wind{};
    float gustSpeed{};
    std::optional<SnowBand> snow{};
    [[nodiscard]] bool valid() const noexcept;
    bool operator==(const WeatherProfile &) const = default;
};

struct WeatherSample {
    WeatherProfile profile;
    float seconds{}, overcast{};
    double cloudTravel{}, elapsedSeconds{};
    // rain_at is the total intensity of the moving front, including snow.
    [[nodiscard]] float rain_at(Vec3 point) const noexcept;
    [[nodiscard]] float snow_fraction(Vec3 point) const noexcept;
    // Open-air velocity in world space. Consumers apply local shelter.
    [[nodiscard]] Vec3 wind_at(Vec3 point) const noexcept;
    [[nodiscard]] Atmosphere shade(Atmosphere fair) const noexcept;
};
// Requires a validated profile. The rain and coverage envelopes loop.
// Cloud displacement and wind follow the whole elapsed tick count.
[[nodiscard]] WeatherSample sample_weather(const WeatherProfile &, std::uint64_t tick) noexcept;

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
                float fov = 78.F, float aspect = 16.F / 9.F,
                const WeatherSample *weather = nullptr);

  private:
    struct Face {
        std::array<Vec3, 4> corners;
        Vec3 center, normal;
    };
    struct Placement {
        CloudSample sample;
        CloudType type;
        bool bank{};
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
    std::int64_t shiftX_{}, shiftZ_{};
    std::array<float, 3> bankCoverage_{};
    int radius_{-1};
};

} // namespace birch
