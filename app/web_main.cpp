#include "world_figures.hpp"
#include "world_trace.hpp"
#include <emscripten.h>

#include <cstddef>
#include <utility>

namespace {
using namespace birch;

// The browser consumes the same packed vertices as the SDL renderer. Views into
// Wasm memory live only until the import returns; WebGL copies them on upload.
static_assert(sizeof(DrawVertex) == 40 && offsetof(DrawVertex, normal) == 12 &&
              offsetof(DrawVertex, color) == 24);
// clang-format off
EM_JS(void, begin_column, (int x, int z, unsigned count), {
    Module['display'].begin(x, z, count);
});
EM_JS(void, upload_section, (int x, int z, const void* p, unsigned bytes,
                             float cx, float cy, float cz, float half), {
    Module['display'].upload(x, z, HEAPU8.subarray(p, p + bytes), cx, cy, cz, half);
});
EM_JS(void, publish_column, (int x, int z), { Module['display'].publish(x, z); });
EM_JS(void, remove_column, (int x, int z), { Module['display'].remove(x, z); });
EM_JS(void, draw_frame, (const void* p, unsigned bytes, float x, float y, float z,
                         float yaw, float pitch, float fov), {
    Module['display'].draw(HEAPU8.subarray(p, p + bytes), x, y, z, yaw, pitch, fov);
});
EM_JS(void, describe_frame, (int ready, unsigned columns, unsigned jobs,
                             const char* name, unsigned length, const char* detail), {
    Module['hud'](ready, columns, jobs, length ? UTF8ToString(name, length) : "", UTF8ToString(detail));
});
EM_JS(void, report_error, (const char* message), { Module['showError'](UTF8ToString(message)); });
// clang-format on

class WebVisuals final : public ColumnVisuals {
    void begin_terrain_column(ColumnCoord c, std::size_t count) override {
        begin_column(static_cast<int>(c.x), static_cast<int>(c.z), count);
    }
    void upload_terrain_section(ColumnCoord c, std::span<const DrawVertex> vertices, Vec3 center,
                                float half) override {
        upload_section(static_cast<int>(c.x), static_cast<int>(c.z), vertices.data(),
                       vertices.size_bytes(), center.x, center.y, center.z, half);
    }
    void publish_terrain_column(ColumnCoord c) override {
        publish_column(static_cast<int>(c.x), static_cast<int>(c.z));
    }
    void remove_terrain_column(ColumnCoord c) noexcept override {
        remove_column(static_cast<int>(c.x), static_cast<int>(c.z));
    }
};

struct Session {
    explicit Session(WorldMode mode) : mini(mode == WorldMode::mini), play(mode, &visuals) {}
    bool mini;
    WebVisuals visuals;
    WorldPlay play;
    DrawList figures;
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
                                     int mark, int sprint) {
    try {
        auto &s = *session;
        if (reset)
            s.play.teleport(s.play.definition().spawn());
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
                s.play.tick({move, std::exchange(s.jump, false), sprint != 0},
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
        const auto hover = playing ? s.play.hover(eye, aim) : std::nullopt;
        const auto stats = s.play.terrain().stats();
        draw_frame(s.figures.vertices.data(), s.figures.vertices.size() * sizeof(DrawVertex), eye.x,
                   eye.y, eye.z, yaw, pitch, fov);
        describe_frame(s.play.ready(), stats.resident_columns, stats.pending_jobs,
                       hover ? hover->name.data() : "", hover ? hover->name.size() : 0,
                       hover ? hover->detail.c_str() : "");
        s.trace.frame(mark != 0, s.mini, s.frames++, static_cast<float>(ms), fov, aim, s.play,
                      stats, hover);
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
