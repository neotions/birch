#include "birch/path.hpp"
#include "birch/render.hpp"
#include "birch/world_play.hpp"
#include "world_figures.hpp"
#include "birch/distant_terrain.hpp"
#include "world_hud.hpp"
#include "world_menu.hpp"
#include "world_route.hpp"
#include "world_trace.hpp"
#include "world_ui.hpp"
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <thread>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#include <charconv>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <utility>

namespace {
using namespace birch;
using app::WorldRoute;
using Clock = std::chrono::steady_clock;

struct Options {
    std::optional<WorldMode> mode;
    bool replay{}, sprintReplay{}, tour{}, diagnostics{};
    std::string_view captureMenu;
    std::optional<int> renderDistance, detailRadius, streamWorkers, uploadMiB;
    std::optional<DistantLod> distantLod;
    app::TerrainQuality terrainQuality{app::TerrainQuality::standard};
    std::optional<std::size_t> haze;
    bool nearOnly{}, ridgeView{}, vistaOverlook{};
    int frames{};
    std::filesystem::path capture, trace;
};

Options parse(int argc, char *argv[]) {
    Options options;
    for (int i = 1; i < argc; ++i) {
        const std::string_view option = argv[i];
        if (option == "--mini" || option == "--xtreme" || option == "--peaceful" ||
            option == "--mountain-vista") {
            if (options.mode)
                throw std::invalid_argument("Choose one world mode");
            options.mode = option == "--mini"     ? WorldMode::mini
                           : option == "--xtreme" ? WorldMode::xtreme
                           : option == "--mountain-vista" ? WorldMode::mountainVista
                                                  : WorldMode::peaceful;
        } else if (option == "--replay")
            options.replay = true;
        else if (option == "--sprint-replay") {
            options.replay = true;
            options.sprintReplay = true;
        } else if (option == "--tour")
            options.tour = true;
        else if (option == "--diagnostics")
            options.diagnostics = true;
        else if (option == "--ridge-view")
            options.ridgeView = true;
        else if (option == "--vista-overlook")
            options.vistaOverlook = true;
        else if (option == "--near-only")
            options.nearOnly = true;
        else if (option == "--terrain-quality" && i + 1 < argc) {
            const auto quality = app::parse_terrain_quality(argv[++i]);
            if (!quality)
                throw std::invalid_argument("--terrain-quality requires standard, high, or ultra");
            options.terrainQuality = *quality;
        } else if ((option == "--detail-radius" || option == "--stream-workers" ||
                    option == "--upload-mib") && i + 1 < argc) {
            const auto value = app::WorldSettings::number(argv[++i]);
            const int minimum = option == "--upload-mib" ? 1 : 2;
            const int maximum = option == "--stream-workers" ? 16 : 8;
            if (value < minimum || value > maximum)
                throw std::invalid_argument(std::string(option) + " is outside the supported range");
            if (option == "--detail-radius") options.detailRadius = value;
            else if (option == "--stream-workers") options.streamWorkers = value;
            else options.uploadMiB = value;
        } else if (option == "--haze" && i + 1 < argc) {
            const std::string_view mode = argv[++i];
            if (mode == "normal") options.haze = 0;
            else if (mode == "light") options.haze = 1;
            else if (mode == "clear") options.haze = 2;
            else if (mode == "off") options.haze = 3;
            else throw std::invalid_argument("--haze requires normal, light, clear, or off");
        } else if (option == "--distant-lod" && i + 1 < argc) {
            const std::string_view mode = argv[++i];
            if (mode == "alpha")
                options.distantLod = DistantLod::alpha;
            else if (mode == "fine")
                options.distantLod = DistantLod::fine;
            else if (mode == "stepped")
                options.distantLod = DistantLod::stepped;
            else
                throw std::invalid_argument("--distant-lod requires alpha, fine, or stepped");
        } else if (option == "--view-distance" && i + 1 < argc) {
            options.renderDistance = app::WorldSettings::number(argv[++i]);
            if (*options.renderDistance < 24 || *options.renderDistance > 2048)
                throw std::invalid_argument("--view-distance requires 24-2048 whole metres");
        } else if (option == "--capture-menu" && i + 1 < argc)
            options.captureMenu = argv[++i];
        else if (option == "--capture" && i + 1 < argc)
            options.capture = path_from_utf8(argv[++i]);
        else if (option == "--trace" && i + 1 < argc)
            options.trace = path_from_utf8(argv[++i]);
        else if (option == "--frames" && i + 1 < argc) {
            const std::string_view count = argv[++i];
            const auto [next, error] =
                std::from_chars(count.data(), count.data() + count.size(), options.frames);
            if (error != std::errc{} || next != count.data() + count.size() || options.frames < 1)
                throw std::invalid_argument("--frames expects a positive integer");
        } else
            throw std::invalid_argument("unknown World option " + std::string(option));
    }
    if (options.mode == WorldMode::mountainVista && options.replay)
        throw std::invalid_argument("Use --tour for Mountain Vista; garden replays require Peaceful or Mini.");
    if (options.mode == WorldMode::xtreme && (options.tour || options.replay))
        throw std::invalid_argument("The authored replays require Peaceful Realm or Mini.");
    if (options.tour && (options.mode == WorldMode::mini || options.replay))
        throw std::invalid_argument("--tour opens the full World by itself");
    if (!options.captureMenu.empty() &&
        (options.capture.empty() || options.replay || options.tour || options.frames ||
         (options.captureMenu != "picker" && options.captureMenu != "pause" &&
          options.captureMenu != "distance")))
        throw std::invalid_argument(
            "--capture-menu requires picker, pause or distance, plus --capture FILE");
    if (options.vistaOverlook &&
        (!options.frames || options.replay || options.tour || options.mode != WorldMode::mountainVista))
        throw std::invalid_argument("--vista-overlook requires --mountain-vista and --frames");
    if (options.ridgeView &&
        (!options.frames || options.replay || options.tour ||
         (options.mode && options.mode != WorldMode::peaceful)))
        throw std::invalid_argument("--ridge-view requires Peaceful and --frames");
    return options;
}

std::filesystem::path shader_path() {
    const auto *base = SDL_GetBasePath();
    const auto directory = base ? path_from_utf8(base) : std::filesystem::current_path();
    std::ifstream marker(directory / "birch-development-root.txt", std::ios::binary);
    if (marker) {
        std::string line;
        std::getline(marker, line);
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        const auto source = path_from_utf8(line);
        if (!source.is_absolute())
            throw std::runtime_error("Invalid World development asset root");
        return source / "engine/shaders";
    }
    return directory / "engine/shaders";
}

class TerrainVisuals final : public ColumnVisuals, public DistantTerrainSink {
  public:
    TerrainVisuals(Renderer &renderer, DistantLod lod) : renderer_(renderer), distant(*this, lod) {}
    void begin_terrain_column(ColumnCoord column, std::size_t vertices) override {
        renderer_.begin_terrain_column(column, vertices);
    }
    void upload_terrain_section(ColumnCoord column, std::span<const DrawVertex> vertices,
                                Vec3 center, float halfSize) override {
        renderer_.upload_terrain_section(column, vertices, center, halfSize);
    }
    void publish_terrain_column(ColumnCoord column) override {
        renderer_.publish_terrain_column(column);
        distant.detail_published(column);
    }
    void remove_terrain_column(ColumnCoord column) noexcept override {
        renderer_.remove_terrain_column(column);
        distant.detail_removed(column);
    }

    void upload_distant(ColumnCoord first, std::span<const DrawVertex> vertices, Aabb bounds) override {
        renderer_.upload_distant_patch(first, vertices, bounds);
    }
    void draw_distant_ranges(ColumnCoord first, std::span<const DistantDrawRange> ranges) override {
        renderer_.set_distant_ranges(first, ranges);
    }
    void remove_distant(ColumnCoord first) noexcept override { renderer_.remove_distant_patch(first); }

  private:
    Renderer &renderer_;
  public:
    DistantTerrain distant;
};

constexpr Color cardBackground{12.0F / 255, 27.0F / 255, 25.0F / 255, .68F};

void panel(DrawList &ui, float x, float y, std::string text, float scale = 2.0F) {
    ui.rect(x - 5, y - 4, ui.text_width(text, scale) + 10, 8 * scale + 8, cardBackground);
    ui.text(x, y, text, scale, {.95F, .98F, .91F, 1});
}

std::string detected_display() {
#ifdef _WIN32
    DISPLAY_DEVICEA adapter{};
    adapter.cb = sizeof(adapter);
    for (DWORD index = 0; EnumDisplayDevicesA(nullptr, index, &adapter, 0); ++index) {
        if ((adapter.StateFlags & DISPLAY_DEVICE_PRIMARY_DEVICE) != 0 && adapter.DeviceString[0])
            return std::string(adapter.DeviceString).substr(0, 44);
        adapter = {};
        adapter.cb = sizeof(adapter);
    }
#endif
    return {};
}

void draw_focus(DrawList &ui, const WorldAim &aim, float width, float height) {
    std::string detail = aim.detail;
    constexpr std::string_view action = "  E to water";
    const bool water = aim.gardenHalf && detail.ends_with(action);
    if (water)
        detail.resize(detail.size() - action.size());
    constexpr float titleScale = 1.45F, bodyScale = 1.15F, pad = 10;
    const float titleW = ui.text_width(aim.name, titleScale);
    const float actionW = 22 + ui.text_width("Water", bodyScale);
    const float detailW = ui.text_width(detail, bodyScale) + (water ? 12 + actionW : 0.F);
    const float w = std::max(titleW, detailW) + pad * 2;
    const float x = std::clamp(width * .5F + 16, 8.F, std::max(8.F, width - w - 8));
    const float y = height * .5F + 12;
    const float h = detail.empty() ? 31.F : 48.F;
    app::hud_card(ui, x, y, w, h);
    ui.text(x + pad, y + 9, std::string(aim.name), titleScale, {.97F, .98F, .93F, 1});
    if (!detail.empty())
        ui.text(x + pad, y + 28, detail, bodyScale, {.76F, .84F, .75F, 1});
    if (water) {
        const float actionX = x + w - pad - actionW;
        app::hud_rounded_fill(ui, actionX, y + 24, 16, 16, 4, {.73F, .85F, .72F, .24F});
        ui.text(actionX + (16 - ui.text_width("E", bodyScale)) * .5F, y + 28, "E", bodyScale,
                {.96F, .99F, .92F, 1});
        ui.text(actionX + 22, y + 28, "Water", bodyScale, {.91F, .96F, .86F, 1});
    }
}

void draw_diagnostic(DrawList &ui, const Renderer &renderer, const WorldPlay &play,
                     const ColumnRuntimeStats &stats, float ms, const std::string &display) {
    constexpr float x = 22, y = 58;
    const float scale = std::min(1.2F, (static_cast<float>(renderer.width()) - 48) / 360.F);
    constexpr Color text{.9F, .95F, .88F, 1};
    char engine[375]{}, host[160]{};
    std::snprintf(engine, sizeof(engine),
                  "Frame %.1f ms  |  Commit %.2f ms\n"
                  "Columns %zu  |  Jobs %zu  |  Stalls %zu\n"
                  "Terrain CPU %.1f MiB | GPU payload %.1f MiB\n"
                  "Pending reservation %.1f MiB | Tick %llu",
                  static_cast<double>(ms), stats.last_commit_ms, stats.resident_columns,
                  stats.pending_jobs, stats.collision_stalls, app::hud_mib(stats.resident_bytes),
                  app::hud_mib(renderer.streamed_terrain_bytes()),
                  app::hud_mib(stats.pending_bytes), static_cast<unsigned long long>(play.time()));
    const int hostRam = SDL_GetSystemRAM();
    const int logicalCpus = SDL_GetNumLogicalCPUCores();
    std::snprintf(host, sizeof(host), "%s | %s | CPU %s\nHost RAM %s | GPU model unknown",
                  SDL_GetPlatform(), renderer.driver(),
                  logicalCpus > 0 ? std::to_string(logicalCpus).c_str() : "unknown",
                  hostRam > 0 ? (std::to_string(hostRam) + " MiB").c_str() : "unknown");
    app::hud_card(ui, 12, 45, std::min(392.F, static_cast<float>(renderer.width()) - 24.F), 169);
    ui.text(x, y, "Runtime", 1.35F, {.88F, .96F, .81F, 1});
    ui.text(x, y + 16, engine, scale, text);
    ui.text(x, y + 66, host, scale, text);
    if (!display.empty())
        ui.text(x, y + 88, "Primary display: " + display, scale, text);
    ui.text(x, y + 101, app::hud_garden(play), scale, text);
    ui.text(x, y + 135, app::hud_growth_rule(), scale, text);
}

class FrameHistory {
  public:
    void add(float ms) {
        graph_[next_] = ms;
        next_ = (next_ + 1) % graph_.size();
    }
    void draw(DrawList &ui) const {
        constexpr float top = 223;
        app::hud_card(ui, 12, top, 244, 56);
        ui.rect(14, top + 37.3F, 240, 1, {.59F, .61F, .54F, 1});
        for (std::size_t i = 0; i < graph_.size(); ++i) {
            const auto ms = graph_[(next_ + i) % graph_.size()];
            const auto h = std::min(ms, 52.0F);
            ui.rect(14.0F + static_cast<float>(i) * 2, top + 54 - h, 1, h,
                    ms <= 16.7F ? Color{.41F, .86F, .56F, 1} : Color{.90F, .61F, .31F, 1});
        }
    }

  private:
    std::array<float, 120> graph_{};
    std::size_t next_{};
};

void print_frames(std::string_view label, std::vector<float> &samples,
                  const ColumnRuntimeStats &stats, const ColumnRuntimeStats &before,
                  double commitMs, const WorldPlay &play) {
    if (samples.empty())
        return;
    std::sort(samples.begin(), samples.end());
    const auto percentile = [&](float p) {
        const auto index =
            static_cast<std::size_t>(std::ceil(p * static_cast<float>(samples.size())));
        return samples[index - 1];
    };
    std::cout << label << " frames=" << samples.size() << " p95_ms=" << percentile(.95F)
              << " p99_ms=" << percentile(.99F) << " worst_ms=" << samples.back()
              << " max_commit_ms=" << commitMs
              << " stalls=" << stats.collision_stalls - before.collision_stalls
              << " sample_ms=" << stats.sample_ms - before.sample_ms
              << " mesh_ms=" << stats.mesh_ms - before.mesh_ms
              << " pack_ms=" << stats.packing_ms - before.packing_ms
              << " peak_pending_jobs=" << stats.peak_pending_jobs
              << " peak_pending_bytes=" << stats.peak_pending_bytes
              << " peak_cpu_bytes=" << stats.peak_resident_bytes
              << " peak_gpu_bytes=" << stats.peak_gpu_bytes << " position=" << play.position().x
              << ',' << play.position().y << ',' << play.position().z << std::endl;
    samples.clear();
}

ColumnRuntimeConfig terrain_config(WorldMode mode, app::TerrainQuality quality) {
    auto config = WorldPlay::default_config(mode);
    if (quality == app::TerrainQuality::standard)
        return config;
    constexpr std::size_t MiB = 1024U * 1024U;
    const bool ultra = quality == app::TerrainQuality::ultra;
    // Keep the collision-ready radius unchanged. Higher presets buy visual
    // residency and CPU throughput, not a larger synchronized physics world.
    config.radii.prefetch = ultra ? 6 : 4;
    config.radii.retain = ultra ? 7 : 5;
    config.workers = app::terrain_workers(quality, std::thread::hardware_concurrency());
    config.pending_columns = 2 * config.workers;
    config.resident_bytes = (ultra ? 2048 : 1024) * MiB;
    config.gpu_bytes = (ultra ? 1536 : 768) * MiB;
    config.upload_bytes = (ultra ? 4 : 2) * MiB;
    return config;
}

int play_world(const Options &options) {
    const auto shaders = shader_path();
    Renderer renderer("Birch Alpha " BIRCH_VERSION, shaders, 1280, 800);
    // Use the same draw path as the live launcher for offscreen visual checks.
    if (options.captureMenu == "picker") {
        app::draw_picker(renderer, app::menu_layout(renderer, app::pickerRows, app::realmStep),
                         options.terrainQuality,
                         static_cast<std::size_t>(options.streamWorkers.value_or(0)));
        renderer.capture(options.capture);
        return 0;
    }
    const bool capturePause = options.captureMenu == "pause" || options.captureMenu == "distance";
    const bool scripted = options.replay || options.tour;
    WorldMode mode = options.mode.value_or(WorldMode::peaceful);
    auto quality = options.terrainQuality;
    auto workerChoice = static_cast<std::size_t>(options.streamWorkers.value_or(0));
    if (!options.mode && !scripted && !options.frames && options.trace.empty() &&
        options.capture.empty()) {
        const auto choice = app::choose_mode(renderer, quality, workerChoice);
        if (!choice)
            return 0;
        mode = *choice;
    }
    const std::string title(app::mode_name(mode));
    SDL_SetWindowTitle(renderer.window(), ("Birch Alpha " BIRCH_VERSION " - " + title).c_str());
    app::draw_loading(renderer, title, "Preparing terrain");
    const auto distantLod = options.distantLod.value_or(
        quality == app::TerrainQuality::standard ? DistantLod::alpha : DistantLod::stepped);
    TerrainVisuals visuals(renderer, distantLod);
    auto tuning = terrain_config(mode, quality);
    constexpr std::size_t MiB = 1024U * 1024U;
    if (options.detailRadius) {
        tuning.radii.prefetch = *options.detailRadius;
        tuning.radii.retain = *options.detailRadius + 1;
        if (*options.detailRadius > 2) {
            tuning.resident_bytes = 2048 * MiB;
            tuning.gpu_bytes = 1536 * MiB;
        }
    }
    if (workerChoice) {
        tuning.workers = workerChoice;
        tuning.pending_columns = 2 * tuning.workers;
    }
    if (options.uploadMiB)
        tuning.upload_bytes = static_cast<std::size_t>(*options.uploadMiB) * MiB;
    WorldPlay play(mode, &visuals, tuning);
    std::optional<WorldRoute> route;
    enum class Pass { idle, cold, warm, tour, done };
    Pass pass = options.tour ? Pass::tour : Pass::idle;
    if (options.tour)
        route.emplace(app::landmark_route(play.definition()));
    std::vector<float> samples;
    if (scripted)
        samples.reserve(24000);
    app::WorldSettings settings;
    settings.renderDistance = options.renderDistance.value_or(
        app::terrainQualityDistance[app::quality_index(quality)]);
    settings.haze = options.haze.value_or(app::quality_index(quality));
    app::SettingEditor editor;
    bool running = true, paused = capturePause, diagnostics = options.diagnostics, jump = false,
         use = false;
    if (!scripted && !options.frames && !capturePause)
        SDL_SetWindowRelativeMouseMode(renderer.window(), true);
    float yaw = .45F, pitch = .10F, fov = 78, fps = 60;
    if (mode == WorldMode::mountainVista) {
        const auto saddle = play.definition().landmarks().front().position;
        auto toward = saddle - play.definition().spawn();
        if (options.vistaOverlook) {
            play.teleport(saddle);
            toward = play.definition().spawn() - saddle;
        }
        yaw = std::atan2(toward.x, toward.z);
        pitch = -std::atan2(toward.y, std::hypot(toward.x, toward.z)) * .70F;
    }
    if (options.ridgeView) {
        const auto road = play.definition().landmarks()[2].waypoints;
        const auto ridge = app::road_feet(road[road.size() - 2]);
        play.teleport(ridge);
        const auto toward = play.definition().spawn() - ridge;
        yaw = std::atan2(toward.x, toward.z);
        pitch = .18F;
    }
    if (options.captureMenu == "distance")
        editor.open_choice(4, renderer, settings, fov);
    double accumulator = 0;
    double maxDistantMs = 0;
    FrameHistory history;
    const auto primaryDisplay = detected_display();
    app::WorldTrace trace;
    std::string traceStatus;
    if (!options.trace.empty()) {
        trace.start(options.trace);
        std::cout << "Recording " << path_to_utf8(trace.path()) << std::endl;
    }
    auto previous = Clock::now();
    auto tickStart = play.time();
    bool idleTiming = false;
    auto lastStopTick = tickStart;
    std::size_t lastStop = 0;
    int frames = 0;
    bool evicted = false, returned = false;
    bool hadPlot = false;
    ColumnRuntimeStats passStart;
    double maxCommitMs = 0;
    const auto endPass = [&](std::string_view label, const ColumnRuntimeStats &stats) {
        print_frames(label, samples, stats, passStart, maxCommitMs, play);
        passStart = stats;
        maxCommitMs = 0;
    };
    while (running) {
        bool traceMarker = false;
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT)
                running = false;
            if (scripted)
                continue;
            if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST && !options.frames) {
                paused = true;
                jump = use = false;
                SDL_SetWindowRelativeMouseMode(renderer.window(), false);
            }
            if (event.type == SDL_EVENT_MOUSE_MOTION && !paused) {
                yaw += event.motion.xrel * .0024F;
                pitch = std::clamp(pitch + event.motion.yrel * .0024F, -1.45F, 1.45F);
            }
            const auto menuInput = paused ? app::pause_input(editor, renderer, settings, fov, event)
                                          : app::PauseInput{};
            if (menuInput.consumed && menuInput.action == SDL_SCANCODE_UNKNOWN)
                continue;
            auto action = menuInput.action;
            if (!menuInput.consumed && event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat)
                action = event.key.scancode;
            if (action != SDL_SCANCODE_UNKNOWN) {
                switch (action) {
                case SDL_SCANCODE_ESCAPE:
                    paused = !paused;
                    jump = use = false;
                    SDL_SetWindowRelativeMouseMode(renderer.window(), !paused);
                    break;
                case SDL_SCANCODE_1:
                    if (paused)
                        settings.showFps = !settings.showFps;
                    break;
                case SDL_SCANCODE_2:
                    if (paused)
                        editor.open_choice(2, renderer, settings, fov);
                    break;
                case SDL_SCANCODE_3:
                    if (paused)
                        editor.open_choice(3, renderer, settings, fov);
                    break;
                case SDL_SCANCODE_4:
                    if (paused)
                        editor.open_choice(4, renderer, settings, fov);
                    break;
                case SDL_SCANCODE_5:
                    if (paused)
                        editor.open_choice(5, renderer, settings, fov);
                    break;
                case SDL_SCANCODE_6:
                    if (paused)
                        editor.open_choice(8, renderer, settings, fov);
                    break;
                case SDL_SCANCODE_SPACE:
                    jump = !paused;
                    break;
                case SDL_SCANCODE_E:
                    use = !paused;
                    break;
                case SDL_SCANCODE_F3:
                    diagnostics = !diagnostics;
                    break;
                case SDL_SCANCODE_F6:
                    try {
                        if (trace.active()) {
                            trace.stop();
                            traceStatus = "Saved " + path_to_utf8(trace.path().lexically_proximate(
                                                         std::filesystem::current_path()));
                            std::cout << "Saved " << path_to_utf8(trace.path()) << std::endl;
                        } else {
                            const auto id = std::chrono::duration_cast<std::chrono::milliseconds>(
                                                std::chrono::system_clock::now().time_since_epoch())
                                                .count();
                            const auto directory =
                                shaders.parent_path().parent_path() / "artifacts/world-traces";
                            trace.start(directory / ("world-" + std::to_string(id) + ".csv"));
                            traceStatus.clear();
                            std::cout << "Recording " << path_to_utf8(trace.path()) << std::endl;
                        }
                    } catch (const std::exception &error) {
                        traceStatus = error.what();
                    }
                    break;
                case SDL_SCANCODE_F7:
                    traceMarker = trace.active();
                    break;
                case SDL_SCANCODE_LEFTBRACKET:
                    fov = std::max(55.0F, fov - 3);
                    break;
                case SDL_SCANCODE_RIGHTBRACKET:
                    fov = std::min(100.0F, fov + 3);
                    break;
                case SDL_SCANCODE_R:
                    play.teleport(play.definition().spawn());
                    break;
                default:
                    break;
                }
            }
        }
        if (!running)
            break;
        const auto now = Clock::now();
        const double elapsed = std::chrono::duration<double>(now - previous).count();
        previous = now;
        const auto ms = static_cast<float>(elapsed * 1000);
        history.add(ms);
        fps = fps * .94F + .06F * 1000 / std::max(ms, 1.0F);
        play.pump();
        if (scripted && play.ready() && play.time() > 0)
            samples.push_back(ms);
        auto aim = Vec3{std::sin(yaw) * std::cos(pitch), -std::sin(pitch),
                        std::cos(yaw) * std::cos(pitch)};
        if (scripted && route)
            aim = route->aim();
        const auto focus = [&] {
            if (scripted)
                return Vec3{};
            const auto *keys = SDL_GetKeyboardState(nullptr);
            const float x =
                static_cast<float>(keys[SDL_SCANCODE_D]) - static_cast<float>(keys[SDL_SCANCODE_A]);
            const float z =
                static_cast<float>(keys[SDL_SCANCODE_W]) - static_cast<float>(keys[SDL_SCANCODE_S]);
            return Vec3{x * std::cos(yaw) + z * std::sin(yaw), 0,
                        z * std::cos(yaw) - x * std::sin(yaw)};
        }();
        if (play.ready() && !paused) {
            accumulator += std::min(elapsed, .1) * (options.tour ? 3.0 : 1.0);
            while (accumulator >= kWorldFixedStep) {
                if (scripted && route && !route->finished()) {
                    route->step(play);
                    aim = route->aim();
                } else
                    play.tick({focus, std::exchange(jump, false),
                               SDL_GetKeyboardState(nullptr)[SDL_SCANCODE_LSHIFT] ||
                                   SDL_GetKeyboardState(nullptr)[SDL_SCANCODE_RSHIFT]},
                              std::exchange(use, false) ? std::optional<Vec3>{aim} : std::nullopt);
                accumulator -= kWorldFixedStep;
            }
        } else
            accumulator = 0;
        const auto stats = play.terrain().stats();
        if (scripted && play.ready()) {
            if (pass == Pass::idle && !idleTiming && stats.pending_jobs == 0) {
                idleTiming = true;
                tickStart = play.time();
                passStart = stats;
                maxCommitMs = 0;
                samples.clear();
            }
            maxCommitMs = std::max(maxCommitMs, stats.last_commit_ms);
            if (play.plot_visible()) {
                returned = returned || evicted;
                hadPlot = true;
            } else if (hadPlot)
                evicted = true;
            if (options.replay && pass == Pass::idle && idleTiming &&
                play.time() - tickStart >= 240) {
                endPass("idle", stats);
                route.emplace(app::garden_route(play.definition(), mode == WorldMode::mini, true),
                              options.sprintReplay);
                pass = Pass::cold;
                lastStop = 0;
                lastStopTick = play.time();
            } else if (route && route->finished()) {
                const char *label = pass == Pass::cold   ? "cold"
                                    : pass == Pass::warm ? "warm"
                                                         : "tour";
                endPass(label, stats);
                for (const auto landmark : route->visited())
                    std::cout << "Visited " << landmark << '\n';
                if (pass == Pass::cold) {
                    if (mode != WorldMode::mini && (!evicted || !returned))
                        throw std::runtime_error(
                            "World replay did not evict and revisit the garden");
                    route.emplace(
                        app::garden_route(play.definition(), mode == WorldMode::mini, false),
                        options.sprintReplay);
                    pass = Pass::warm;
                    lastStop = 0;
                    lastStopTick = play.time();
                } else {
                    pass = Pass::done;
                    running = false;
                }
            }
            if (route && !route->finished()) {
                if (lastStop != route->stop()) {
                    lastStop = route->stop();
                    lastStopTick = play.time();
                } else if (play.time() - lastStopTick > 120U * 30U) {
                    std::cerr << "World replay stalled at waypoint " << route->stop() << '/'
                              << route->size() << " target=" << route->target().x << ','
                              << route->target().z << " from=" << play.position().x << ','
                              << play.position().z << '\n';
                    throw std::runtime_error("World replay stalled");
                }
            }
        }

        const auto width = static_cast<float>(renderer.width());
        const auto height = static_cast<float>(renderer.height());
        DrawList scene;
        auto ui = app::make_world_ui();
        app::draw_figures(scene, play.figures());
        const auto eye = play.eye();
        std::size_t transitionBytes = 0;
        if (mode != WorldMode::mini && !options.nearOnly) {
            const auto before = Clock::now();
            visuals.distant.update(play.definition(), eye, settings.renderDistance);
            const auto bridges = visuals.distant.detail_bridges(play.definition());
            scene.vertices.insert(scene.vertices.end(), bridges.begin(), bridges.end());
            transitionBytes = bridges.size_bytes();
            const auto distantMs =
                std::chrono::duration<double, std::milli>(Clock::now() - before).count();
            maxDistantMs = std::max(maxDistantMs, distantMs);
        }
        const auto hover = !paused ? play.hover(eye, aim) : std::nullopt;
        char line[128]{};
        std::snprintf(line, sizeof(line), "%.0f FPS", static_cast<double>(fps));
        if (settings.showFps)
            panel(ui, 14, 14, line, 1.35F);
        if (play.ready()) {
            const auto coordinates = app::hud_coordinates(play.position());
            constexpr float coordinateScale = 1.35F;
            const auto extent = ui.text_width(coordinates, coordinateScale);
            panel(ui, width - extent - 14, 14, coordinates, coordinateScale);
        }
        if (paused) {
            ui.rect(0, 0, width, height, {.016F, .019F, .026F, .33F});
            app::draw_settings(ui, renderer, title, settings, editor, fov, trace.active(),
                               trace.markers());
        } else {
            constexpr Color crosshair{.97F, .98F, .94F, 1};
            ui.rect(width * .5F - 5, height * .5F, 11, 1, crosshair);
            ui.rect(width * .5F, height * .5F - 5, 1, 11, crosshair);
            if (hover && hover->showPrompt)
                draw_focus(ui, *hover, width, height);
        }
        if (diagnostics && !paused) {
            draw_diagnostic(ui, renderer, play, stats, ms, primaryDisplay);
            history.draw(ui);
        }
        try {
            trace.frame(traceMarker, mode == WorldMode::mini, frames, ms, fov, aim, play, stats,
                        hover, {settings.renderDistance, tuning.radii.prefetch, tuning.workers,
                                visuals.distant.patch_count(), visuals.distant.stats().resident_bytes,
                                transitionBytes});
        } catch (const std::exception &error) {
            if (!options.trace.empty())
                throw;
            traceStatus = error.what();
            std::cerr << traceStatus << '\n';
        }
        if (trace.active())
            panel(ui, 14, height - 30, "REC  F7 marker " + std::to_string(trace.markers()), 1.5F);
        else if (!traceStatus.empty())
            panel(ui, 14, height - 30, traceStatus, 1.5F);
        if (!play.ready())
            app::draw_loading(renderer, title,
                              "Loading spawn columns   " + std::to_string(stats.resident_columns) +
                                  " ready");
        else
            renderer.draw({eye, eye + aim, fov, static_cast<float>(settings.renderDistance),
                           app::hazeScale[settings.haze]}, scene,
                          ui);
        if (const int target = settings.targets[settings.target])
            std::this_thread::sleep_until(previous + std::chrono::duration<double>(1.0 / target));
        ++frames;
        if ((capturePause || (options.frames && frames >= options.frames)) && play.ready())
            running = false;
    }
    if (!options.capture.empty())
        renderer.capture(options.capture);
    if (trace.active()) {
        trace.stop();
        std::cout << "Saved " << path_to_utf8(trace.path()) << '\n';
    }
    const auto &distantStats = visuals.distant.stats();
    const char *lodName = distantLod == DistantLod::fine      ? "fine"
                          : distantLod == DistantLod::stepped ? "stepped"
                                                                       : "alpha";
    std::cout << "World " << title << " driver=" << renderer.driver() << " frames=" << frames
              << " triangles=" << renderer.triangles()
              << " terrain_quality=" << app::terrainQualityKeys[app::quality_index(quality)]
              << " detail_columns=" << play.terrain().stats().resident_columns
              << " detail_radius=" << tuning.radii.prefetch << " workers=" << tuning.workers
              << " detail_cpu_bytes=" << play.terrain().stats().peak_resident_bytes
              << " detail_gpu_bytes=" << play.terrain().stats().peak_gpu_bytes
              << " distant_lod=" << lodName << " distant_patches=" << visuals.distant.patch_count()
              << " distant_refined_patches=" << distantStats.refined_patches
              << " distant_resident_bytes=" << distantStats.resident_bytes
              << " distant_peak_bytes=" << distantStats.peak_resident_bytes
              << " distant_uploaded_bytes=" << distantStats.uploaded_bytes
              << " distant_max_upload_bytes=" << distantStats.max_upload_bytes
              << " distant_max_build_ms=" << distantStats.max_build_ms
              << " distant_max_upload_ms=" << distantStats.max_upload_ms
              << " max_distant_ms=" << maxDistantMs << " garden_evicted=" << evicted
              << " garden_returned=" << returned << '\n';
    return scripted && pass != Pass::done ? 1 : 0;
}

} // namespace

int main(int argc, char *argv[]) {
    try {
        if (argc == 2 && std::string_view(argv[1]) == "--version") {
            std::cout << "Birch Alpha " BIRCH_VERSION " | world playtest\n";
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--help") {
            std::cout << "world_playtest [--peaceful | --mini | --xtreme | --mountain-vista] [--replay | "
                         "--sprint-replay | --tour] [--frames N] "
                         "[--terrain-quality standard|high|ultra] [--haze normal|light|clear|off] "
                         "[--detail-radius 2-8] [--stream-workers 2-16] [--upload-mib 1-8] "
                         "[--view-distance METRES] [--distant-lod alpha|fine|stepped] "
                         "[--near-only] [--ridge-view | --vista-overlook] "
                         "[--capture FILE] [--capture-menu picker|pause|distance] [--trace FILE]\n";
            return 0;
        }
        return play_world(parse(argc, argv));
    } catch (const std::exception &error) {
        std::cerr << "World: " << error.what() << '\n';
        return 1;
    }
}
