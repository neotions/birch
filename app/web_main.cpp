#include "../games/birch_demo/demo_world_play.hpp"
#include "world_figures.hpp"
#include "birch/distant_terrain.hpp"
#include "world_hud.hpp"
#include "world_trace.hpp"
#include <emscripten.h>

#include <cstddef>
#include <cstdio>
#include <utility>

namespace {
using namespace birch;
using namespace birch_demo;

// The browser consumes the same packed vertices as the SDL renderer. Views into
// Wasm memory live only until the import returns; WebGL copies them on upload.
static_assert(sizeof(DrawVertex) == 40 && offsetof(DrawVertex, normal) == 12 &&
              offsetof(DrawVertex, color) == 24);
// clang-format off
EM_JS(void, begin_column, (int x, int z, unsigned count), {
    Module['display'].begin(x, z, count);
});
EM_JS(void, upload_section, (int x, int z, const void* p, unsigned bytes,
                             float cx, float cy, float cz, float half, int translucent), {
    Module['display'].upload(x, z, HEAPU8.subarray(p, p + bytes), cx, cy, cz, half, translucent);
});
EM_JS(void, publish_column, (int x, int z), { Module['display'].publish(x, z); });
EM_JS(void, remove_column, (int x, int z), { Module['display'].remove(x, z); });
EM_JS(void, upload_distant_patch, (int x, int z, const void* p, unsigned bytes,
                                  float minX, float minY, float minZ,
                                  float maxX, float maxY, float maxZ), {
    Module['display'].uploadDistant(x, z, HEAPU8.subarray(p, p + bytes),
                                    [minX, minY, minZ], [maxX, maxY, maxZ]);
});
EM_JS(void, set_distant_ranges, (int x, int z, const void* p, unsigned pairs), {
    Module['display'].distantRanges(x, z, HEAPU32.subarray(p >>> 2, (p >>> 2) + pairs*2));
});
EM_JS(void, remove_distant_patch, (int x, int z), { Module['display'].removeDistant(x, z); });
EM_JS(void, draw_frame, (const void* p, unsigned bytes, unsigned opaque, float x, float y, float z,
                         float yaw, float pitch, float fov, int submerged,
                         const void* sky, const void* clouds, unsigned cloudBytes), {
    Module['display'].draw(HEAPU8.subarray(p, p + bytes), opaque, x, y, z, yaw, pitch, fov, submerged,
        HEAPF32.subarray(sky >>> 2, (sky >>> 2) + 20), HEAPU8.subarray(clouds, clouds + cloudBytes));
});
EM_JS(float, weather_aspect, (), { return Module['display'].aspect(); });
EM_JS(void, describe_frame, (int ready, const char* name, unsigned length, const char* detail,
                             int canWater, const char* coordinates, const char* diagnostics), {
    Module['hud'](ready, length ? UTF8ToString(name, length) : "", UTF8ToString(detail),
                  canWater, UTF8ToString(coordinates), UTF8ToString(diagnostics));
});
EM_JS(void, report_error, (const char* message), { Module['showError'](UTF8ToString(message)); });
// clang-format on

static_assert(sizeof(DistantDrawRange) == 2 * sizeof(std::uint32_t));
class WebVisuals final : public ColumnVisuals, public DistantTerrainSink {
  public:
    DistantTerrain distant{*this};
  private:
    void begin_terrain_column(ColumnCoord c, std::size_t count) override {
        begin_column(static_cast<int>(c.x), static_cast<int>(c.z), count);
    }
    void upload_terrain_section(ColumnCoord c, std::span<const DrawVertex> vertices, Vec3 center,
                                float half) override {
        upload_section(static_cast<int>(c.x), static_cast<int>(c.z), vertices.data(),
                       vertices.size_bytes(), center.x, center.y, center.z, half,
                       vertices.front().color.a < 1.F);
    }
    void publish_terrain_column(ColumnCoord c) override {
        publish_column(static_cast<int>(c.x), static_cast<int>(c.z));
        distant.detail_published(c);
    }
    void remove_terrain_column(ColumnCoord c) noexcept override {
        remove_column(static_cast<int>(c.x), static_cast<int>(c.z));
        distant.detail_removed(c);
    }
    void upload_distant(ColumnCoord c, std::span<const DrawVertex> vertices, Aabb bounds) override {
        upload_distant_patch(static_cast<int>(c.x), static_cast<int>(c.z), vertices.data(),
                             vertices.size_bytes(), bounds.min.x, bounds.min.y, bounds.min.z,
                             bounds.max.x, bounds.max.y, bounds.max.z);
    }
    void draw_distant_ranges(ColumnCoord c, std::span<const DistantDrawRange> ranges) override {
        set_distant_ranges(static_cast<int>(c.x), static_cast<int>(c.z), ranges.data(), ranges.size());
    }
    void remove_distant(ColumnCoord c) noexcept override {
        remove_distant_patch(static_cast<int>(c.x), static_cast<int>(c.z));
    }
};

struct Session {
    explicit Session(WorldMode mode) : mini(mode == WorldMode::mini), play(mode, &visuals) {}
    bool mini;
    WebVisuals visuals;
    DemoWorldPlay play;
    DrawList figures;
    CloudLayer cloudLayer;
    std::vector<DrawVertex> cloudVertices;
    float cycleWeight{};
    app::WorldTrace trace;
    int frames{};
    bool jump{}, water{};
    double accumulator{};
};
std::unique_ptr<Session> session;
} // namespace

extern "C" {
EMSCRIPTEN_KEEPALIVE int birch_start(int mode) {
    try {
        session = std::make_unique<Session>(mode == 2   ? WorldMode::xtreme
                                            : mode == 1 ? WorldMode::mini
                                                        : WorldMode::peaceful);
        return 1;
    } catch (const std::exception &error) {
        report_error(error.what());
        return 0;
    }
}

EMSCRIPTEN_KEEPALIVE int birch_frame(double ms, int playing, float strafe, float forward, float yaw,
                                     float pitch, float fov, int jump, int water, int reset,
                                     int mark, int sprint, int inspect, int distance,
                                     float swimAxis, int dayNight) {
    try {
        auto &s = *session;
        if (reset)
            s.play.return_to_spawn();
        s.play.pump();
        const Vec3 aim{std::sin(yaw) * std::cos(pitch), -std::sin(pitch),
                       std::cos(yaw) * std::cos(pitch)};
        if (s.play.ready() && playing) {
            s.jump |= jump != 0;
            s.water |= water != 0;
            s.accumulator += ms * .001;
            const Vec3 move{strafe * std::cos(yaw) + forward * std::sin(yaw), 0,
                            forward * std::cos(yaw) - strafe * std::sin(yaw)};
            // Limit catch-up per animation frame; keep surplus time for later frames.
            for (int i = 0; i < 12 && s.accumulator >= kWorldFixedStep; ++i) {
                s.play.tick({move, std::exchange(s.jump, false), sprint != 0, swimAxis, aim.y * forward},
                            std::exchange(s.water, false) ? std::optional<Vec3>{aim}
                                                          : std::nullopt);
                s.accumulator -= kWorldFixedStep;
            }
        } else {
            s.accumulator = 0;
            s.jump = s.water = false;
        }
        s.figures.vertices.clear();
        app::draw_figures(s.figures, s.play.figures());
        const auto eye = s.play.eye();
        std::size_t transitionBytes = 0;
        if (s.play.definition().terrain_presentation().useExteriorLod) {
            const TerrainViews views{s.play.definition()};
            s.visuals.distant.update(views, eye, distance);
            const auto bridges = s.visuals.distant.detail_bridges(views);
            s.figures.vertices.insert(s.figures.vertices.end(), bridges.begin(), bridges.end());
            transitionBytes = bridges.size_bytes();
        }
        const auto hover = playing ? s.play.hover(eye, aim) : std::nullopt;
        const auto stats = s.play.terrain().stats();
        const auto opaque = s.figures.vertices.size();
        s.play.terrain().append_liquid_vertices(s.figures.vertices);
        s.play.terrain().append_liquid_flecks(s.figures.vertices, s.play.time() * double{kWorldFixedStep});
        s.cloudVertices.clear();
        const auto calendar = s.play.calendar();
        const auto blendStep = static_cast<float>(std::clamp(ms, 0.0, 100.0) * .0018);
        s.cycleWeight += std::clamp((dayNight ? 1.F : 0.F) - s.cycleWeight, -blendStep, blendStep);
        if (s.play.ready())
            s.cloudLayer.append(s.cloudVertices, eye, aim, static_cast<float>(distance), fov,
                                weather_aspect());
        const auto atmosphere = sample_atmosphere(calendar.solarHour, s.cycleWeight);
        draw_frame(s.figures.vertices.data(), s.figures.vertices.size() * sizeof(DrawVertex),
                   opaque, eye.x, eye.y, eye.z, yaw, pitch, fov, s.play.camera_underwater(),
                   &atmosphere, s.cloudVertices.data(), s.cloudVertices.size() * sizeof(DrawVertex));
        std::string detail = hover ? hover->detail : "";
        constexpr auto waterHint = kWorldWaterHint;
        const bool canWater = hover && hover->gardenHalf && detail.ends_with(waterHint);
        if (canWater)
            detail.resize(detail.size() - waterHint.size());
        const auto coords = s.play.ready()
                                ? app::hud_coordinates(s.play.position()) + "  |  " + app::hud_date(calendar) +
                                      (s.play.player_dead() ? "  |  Dead" : "")
                                : "";
        std::string diagnostics;
        if (inspect && s.play.ready()) {
            char runtime[360]{};
            std::snprintf(runtime, sizeof(runtime),
                          "Frame %.1f ms  |  Commit %.2f ms\n"
                          "Columns %zu  |  Jobs %zu  |  Stalls %zu\n"
                          "Terrain CPU %.1f MiB  |  GPU payload %.1f MiB\n"
                          "Pending reservation %.1f MiB  |  Tick %llu\n"
                          "Visual terrain patches %zu\n",
                          ms, stats.last_commit_ms, stats.resident_columns, stats.pending_jobs,
                          stats.collision_stalls, app::hud_mib(stats.resident_bytes),
                          app::hud_mib(stats.gpu_bytes), app::hud_mib(stats.pending_bytes),
                          static_cast<unsigned long long>(s.play.time()),
                          s.visuals.distant.patch_count());
            diagnostics =
                std::string(runtime) + app::hud_garden(s.play) + "\n" + app::hud_growth_rule() +
                "\n" + app::hud_gameplay_event(s.play);
        }
        const auto visiblePrompt = hover && hover->showPrompt;
        describe_frame(s.play.ready(), visiblePrompt ? hover->name.data() : "",
                       visiblePrompt ? hover->name.size() : 0, detail.c_str(), canWater, coords.c_str(),
                       diagnostics.c_str());
        s.trace.frame(mark != 0, s.mini, s.frames++, static_cast<float>(ms), fov, aim, s.play,
                      stats, hover, {distance, 2, 2, s.visuals.distant.patch_count(),
                                    s.visuals.distant.stats().resident_bytes, transitionBytes});
        return 1;
    } catch (const std::exception &error) {
        report_error(error.what());
        return 0;
    }
}

// The JS download action reads and unlinks the closed file from Emscripten MEMFS.
EMSCRIPTEN_KEEPALIVE int birch_trace(int record) {
    try {
        if (record)
            session->trace.start("/birch-trace.csv");
        else
            session->trace.stop();
        return 1;
    } catch (const std::exception &error) {
        report_error(error.what());
        return 0;
    }
}
}
