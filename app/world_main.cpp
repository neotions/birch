#include "birch/path.hpp"
#ifdef BIRCH_ALPHA_CONSOLE
#include "alpha_console.hpp"
#endif
#include "birch/script.hpp"
#include "birch/render.hpp"
#include "birch/world_play.hpp"
#include "world_figures.hpp"
#include "birch/distant_terrain.hpp"
#include "world_hud.hpp"
#include "world_menu.hpp"
#include "player_panels.hpp"
#include "laboratory_capture.hpp"
#include "world_map.hpp"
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
    bool audioOff{}, audioMono{}, audioStats{};
    std::string_view captureMenu, capturePond, captureResident, captureLab;
    std::optional<int> renderDistance, detailRadius, streamWorkers, uploadMiB;
    std::optional<DistantLod> distantLod;
    std::optional<app::TerrainQuality> terrainQuality;
    std::optional<std::size_t> haze;
    bool nearOnly{}, ridgeView{}, vistaOverlook{};
    int frames{};
    std::filesystem::path capture, trace, profile;
};

Options parse(int argc, char *argv[]) {
    Options options;
    for (int i = 1; i < argc; ++i) {
        const std::string_view option = argv[i];
        if (option == "--mini" || option == "--xtreme" || option == "--peaceful" ||
            option == "--mountain-vista" || option == "--laboratory") {
            if (options.mode)
                throw std::invalid_argument("Choose one world mode");
            options.mode = option == "--mini"     ? WorldMode::mini
                           : option == "--xtreme" ? WorldMode::xtreme
                           : option == "--mountain-vista" ? WorldMode::mountainVista
                           : option == "--laboratory" ? WorldMode::laboratory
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
        else if (option == "--audio-off")
            options.audioOff = true;
        else if (option == "--audio-mono")
            options.audioMono = true;
        else if (option == "--audio-stats")
            options.audioStats = true;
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
            options.renderDistance = app::WorldSettings::parseRenderDistance(argv[++i]);
            if (!options.renderDistance)
                throw std::invalid_argument("--view-distance requires " + app::distance_range());
        } else if (option == "--capture-menu" && i + 1 < argc)
            options.captureMenu = argv[++i];
        else if (option == "--capture-pond" && i + 1 < argc)
            options.capturePond = argv[++i];
        else if (option == "--capture-resident" && i + 1 < argc)
            options.captureResident = argv[++i];
        else if (option == "--capture-lab" && i + 1 < argc)
            options.captureLab = argv[++i];
        else if (option == "--capture" && i + 1 < argc)
            options.capture = path_from_utf8(argv[++i]);
        else if (option == "--profile" && i + 1 < argc)
            options.profile = path_from_utf8(argv[++i]);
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
    if ((options.mode == WorldMode::xtreme || options.mode == WorldMode::laboratory) &&
        (options.tour || options.replay))
        throw std::invalid_argument("The authored replays require Peaceful Realm or Mini.");
    if (options.tour && (options.mode == WorldMode::mini || options.replay))
        throw std::invalid_argument("--tour opens the full World by itself");
    if (!options.captureMenu.empty() &&
        (options.capture.empty() || options.replay || options.tour || options.frames ||
         (options.captureMenu != "picker" && options.captureMenu != "pause" &&
          options.captureMenu != "distance" && options.captureMenu != "confirm")))
        throw std::invalid_argument(
            "--capture-menu requires picker, pause, distance or confirm, plus --capture FILE");
    if (!options.capturePond.empty() &&
        (options.capture.empty() || !options.captureMenu.empty() || options.replay ||
         options.tour || options.frames || (options.mode && options.mode != WorldMode::peaceful) ||
         (options.capturePond != "shore" && options.capturePond != "underwater" &&
          options.capturePond != "creek" && options.capturePond != "loon-dive")))
        throw std::invalid_argument(
            "--capture-pond requires shore, underwater, creek, or loon-dive, plus --capture FILE");
    if (!options.captureResident.empty() &&
        (options.capture.empty() || !options.captureMenu.empty() || !options.capturePond.empty() ||
         options.replay || options.tour || options.frames))
        throw std::invalid_argument("--capture-resident NAME requires --capture FILE");
    if (!options.captureLab.empty()) {
        if (options.capture.empty() || !options.captureMenu.empty() || !options.capturePond.empty() ||
            !options.captureResident.empty() || options.replay || options.tour || options.frames ||
            (options.mode && options.mode != WorldMode::laboratory) ||
            std::ranges::find(app::laboratoryShots, options.captureLab) == app::laboratoryShots.end())
            throw std::invalid_argument("--capture-lab requires a Laboratory view and --capture FILE");
        options.mode = WorldMode::laboratory;
    }
    if (options.vistaOverlook &&
        (!options.frames || options.replay || options.tour || options.mode != WorldMode::mountainVista))
        throw std::invalid_argument("--vista-overlook requires --mountain-vista and --frames");
    if (options.ridgeView &&
        (!options.frames || options.replay || options.tour ||
         (options.mode && options.mode != WorldMode::peaceful)))
        throw std::invalid_argument("--ridge-view requires Peaceful and --frames");
    return options;
}

struct WorldPaths { std::filesystem::path assets; bool development{}; };

WorldPaths world_paths() {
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
        return {source, true};
    }
    return {directory, false};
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

    bool supports_terrain_replacement() const noexcept override { return true; }
    void begin_terrain_replacement(ColumnCoord column, std::size_t count) override {
        renderer_.begin_terrain_replacement(column, count);
    }
    void upload_terrain_replacement_section(ColumnCoord column, std::span<const DrawVertex> vertices,
                                            Vec3 center, float halfSize) override {
        renderer_.upload_terrain_replacement_section(column, vertices, center, halfSize);
    }
    void publish_terrain_replacement(ColumnCoord column) noexcept override {
        renderer_.publish_terrain_replacement(column);
    }
    void cancel_terrain_replacement(ColumnCoord column) noexcept override {
        renderer_.cancel_terrain_replacement(column);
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


void panel(DrawList &ui, float x, float y, std::string text, float scale = 2.0F) {
    ui.rect(x - 5, y - 4, ui.text_width(text, scale) + 10, 8 * scale + 8, app::panelBackground);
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
    constexpr auto action = kWorldWaterHint;
    const bool water = aim.gardenHalf && detail.ends_with(action);
    if (water)
        detail.resize(detail.size() - action.size());
    constexpr float titleScale = 1.45F, bodyScale = 1.15F, pad = 10;
    const auto icon = app::chamber_icon(aim.name);
    const float iconWidth = icon ? 21.F : 0.F;
    const float titleW = ui.text_width(aim.name, titleScale) + iconWidth;
    const float actionW = 22 + ui.text_width("Water", bodyScale);
    const float detailW = ui.text_width(detail, bodyScale) + (water ? 12 + actionW : 0.F);
    const float w = std::max(titleW, detailW) + pad * 2;
    const float x = std::clamp(width * .5F + 16, 8.F, std::max(8.F, width - w - 8));
    const float y = height * .5F + 12;
    const float h = detail.empty() ? 31.F : 48.F;
    app::hud_card(ui, x, y, w, h);
    if (icon)
        app::draw_icon(ui, *icon, x + pad, y + 6, 17.F);
    ui.text(x + pad + iconWidth, y + 9, std::string(aim.name), titleScale, {.97F, .98F, .93F, 1});
    if (!detail.empty())
        ui.text(x + pad, y + 28, detail, bodyScale, {.76F, .84F, .75F, 1});
    if (water) {
        const float actionX = x + w - pad - actionW;
        app::hud_rounded_fill(ui, actionX, y + 24, 16, 16, 4, app::ui_neutral(.78F, .24F));
        ui.text(actionX + (16 - ui.text_width("F", bodyScale)) * .5F, y + 28, "F", bodyScale,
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
    const auto samples = renderer.antialias_samples();
    const auto antialias = samples > 1 ? std::to_string(samples) + "x MSAA" : "AA off";
    std::snprintf(host, sizeof(host), "%s | %s | CPU %s\nHost RAM %s | %s",
                  SDL_GetPlatform(), renderer.driver(),
                  logicalCpus > 0 ? std::to_string(logicalCpus).c_str() : "unknown",
                  hostRam > 0 ? (std::to_string(hostRam) + " MiB").c_str() : "unknown",
                  antialias.c_str());
    app::hud_card(ui, 12, 45, std::min(392.F, static_cast<float>(renderer.width()) - 24.F), 205);
    ui.text(x, y, "Runtime", 1.35F, {.88F, .96F, .81F, 1});
    ui.text(x, y + 16, engine, scale, text);
    ui.text(x, y + 66, host, scale, text);
    if (!display.empty())
        ui.text(x, y + 88, "Primary display: " + display, scale, text);
    ui.text(x, y + 101, app::hud_garden(play), scale, text);
    ui.text(x, y + 135, app::hud_growth_rule(), scale, text);
    ui.text(x, y + 151, app::hud_gameplay_event(play), scale, text);
    ui.text(x, y + 167, app::hud_lever_state(play), scale, text);
    ui.text(x, y + 181, "Terrain revision " + std::to_string(play.terrain().terrain_revision()),
            scale, text);
}

class FrameHistory {
  public:
    void add(float ms) {
        graph_[next_] = ms;
        next_ = (next_ + 1) % graph_.size();
    }
    void draw(DrawList &ui) const {
        constexpr float top = 259;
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
    if (mode == WorldMode::mini || mode == WorldMode::laboratory)
        return config;
    constexpr std::size_t MiB = 1024U * 1024U;
    const auto preset = app::quality_index(quality);
    constexpr std::array<std::size_t, 3> residentMiB{640, 1536, 2560};
    constexpr std::array<std::size_t, 3> gpuMiB{512, 1024, 2304};
    constexpr std::array<std::size_t, 3> uploadMiB{2, 4, 8};
    // Full detail needs time to arrive well outside the collision window.
    config.radii.prefetch = app::terrainDetailRadii[preset];
    config.radii.retain = config.radii.prefetch + 2;
    config.workers = app::terrain_workers(quality, std::thread::hardware_concurrency());
    config.pending_columns = 2 * config.workers;
    config.resident_bytes = residentMiB[preset] * MiB;
    config.gpu_bytes = gpuMiB[preset] * MiB;
    config.upload_bytes = uploadMiB[preset] * MiB;
    return config;
}

enum class SessionResult { closed, returnToPicker, replayIncomplete };

void print_audio_stats(const AudioMixer &mix) {
    const auto stats = mix.diagnostics();
    const auto percentile = [&](unsigned percent) {
        const auto rank = (std::uint64_t{stats.callbacks} * percent + 99U) / 100U;
        std::uint64_t total = 0;
        for (std::size_t i = 0; i < stats.deadlineHistogram.size(); ++i) {
            total += stats.deadlineHistogram[i];
            if (total >= rank)
                return i;
        }
        return stats.deadlineHistogram.size() - 1;
    };
    std::cout << "Audio callbacks=" << stats.callbacks << " frames=" << stats.minFrames << '-'
              << stats.maxFrames << " budget_p50_p95_p99_pct=" << percentile(50) << ','
              << percentile(95) << ',' << percentile(99) << " worst_us=" << stats.worstMicros
              << " deadline_misses=" << stats.deadlineMisses << " device_underruns=unavailable"
              << " clipped_frames=" << stats.clipping << " dropped_queue=" << stats.queueDrops
              << " dropped_stale=" << stats.staleEvents << " dropped_voice=" << stats.voiceDrops
              << " mixed_voices=" << stats.mixedVoices << " max_event_age_ticks="
              << stats.maxEventAgeTicks << " mixed_events=" << stats.mixedEvents
              << " last_mixed_cue=" << sound_cue_name(stats.lastMixedCue)
              << " variant=" << stats.lastVariant << " decoded_bytes=" << mix.decoded_bytes() << '\n';
}


SessionResult run_world_session(const Options &options, Renderer &renderer,
                                const std::filesystem::path &shaders, WorldMode mode,
                                app::PreferencesStore &preferences, app::WorldGamepad &gamepad,
                                const PlayerContent &content, AudioMixer *audio, std::uint64_t session) {
    const bool capturePause = !options.captureMenu.empty();
    const bool capturePond = !options.capturePond.empty();
    const bool captureResident = !options.captureResident.empty();
    const bool captureLab = !options.captureLab.empty();
    const bool captureScene = capturePond || captureResident || captureLab;
    bool pendingLabShot = captureLab;
    const bool scripted = options.replay || options.tour;
    const std::string title(app::mode_name(mode));
    const auto statusTitle = app::status_title(title, BIRCH_HUD_VERSION);
    SDL_SetWindowTitle(renderer.window(), ("Birch " BIRCH_VERSION " - " + title).c_str());
    app::draw_loading(renderer, title, "Preparing terrain");
    const auto distantLod = options.distantLod.value_or(DistantLod::fine);
    TerrainVisuals visuals(renderer, distantLod);
    const auto quality = preferences.current.quality;
    const auto workerChoice = preferences.current.workerChoice;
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
    tuning.spawn_visual_radius = tuning.radii.prefetch;
    WorldPlay play(mode, &visuals, tuning, content);
    const TerrainViews terrainViews{play.definition()};
    const auto presentation = play.definition().terrain_presentation();
    const auto sampleMap = [&](app::WorldMap &map) {
        const auto bounds = mode == WorldMode::mini ? scene_bounds(true) : terrainViews.bounds();
        map.sample(terrainViews, bounds, play.position(), presentation.mapCells,
                   play.definition().landmarks());
    };
    if (audio)
        play.enable_sound(session);
    std::optional<SoundEvent> lastSound;
    bool uiSound = false;
    std::optional<WorldRoute> route;
    enum class Pass { idle, cold, warm, tour, done };
    Pass pass = options.tour ? Pass::tour : Pass::idle;
    if (options.tour)
        route.emplace(app::landmark_route(play.definition()));
    std::vector<float> samples;
    if (scripted)
        samples.reserve(24000);
    auto &settings = preferences.current.settings;
    auto &fov = preferences.current.fov;
    app::SettingEditor editor;
    bool running = true, paused = capturePause, diagnostics = options.diagnostics, jump = false,
         use = false, returnToPicker = false;
    std::optional<ItemUseRequest> useHeld;
    std::optional<TerrainToolRequest> useTool;
    birch::ui::ActionBar actionBar;
    constexpr float actionBarBottom = 80.F;
    bool barPointer = false;
    const auto playerUi = app::world_ui_visibility(mode);
    auto playerPanel = app::PlayerPanel::closed;
    app::WorldMap playerMap;
    if (!scripted && !options.frames && !capturePause && !captureScene)
        SDL_SetWindowRelativeMouseMode(renderer.window(), true);
    float yaw = .45F, pitch = .10F, fps = 60;
    const auto cameraAim = [&] {
        const auto cosPitch = std::cos(pitch);
        return Vec3{std::sin(yaw) * cosPitch, -std::sin(pitch), std::cos(yaw) * cosPitch};
    };
    if (mode == WorldMode::laboratory) {
        yaw = pitch = 0.F;
    }
    if (mode == WorldMode::mountainVista) {
        yaw = app::kVistaDeckYaw;
        pitch = app::kVistaDeckPitch;
        if (options.vistaOverlook) {
            const auto saddle = play.definition().landmarks().front().position;
            play.teleport(saddle);
            const auto toward = play.definition().spawn() - saddle;
            yaw = std::atan2(toward.x, toward.z);
            pitch = -std::atan2(toward.y, std::hypot(toward.x, toward.z)) * .70F;
        }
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
    if (options.captureMenu == "confirm")
        editor.returnChoice = 0;
    std::optional<GrowthTick> captureTick;
    std::optional<Vec3> captureEye;
    if (capturePond) {
        auto feet = play.definition().landmarks()[3].position;
        yaw = 0;
        pitch = .23F;
        if (options.capturePond == "underwater") {
            feet += Vec3{.67F, -2.7F, 15.F};
            pitch = .30F;
        } else if (options.capturePond == "creek") {
            feet = play.definition().spawn();
            const auto spring = app::road_feet(play.definition().liquid_source()->cell);
            captureEye = spring + Vec3{-5.F, 21.F, -7.F};
            const auto view = spring + Vec3{-8.F, -4.F, 17.F} - *captureEye;
            yaw = std::atan2(view.x, view.z);
            pitch = -std::atan2(view.y, std::hypot(view.x, view.z));
            captureTick = 1800;
        } else if (options.capturePond == "loon-dive") {
            captureTick = 615;
        }
        play.teleport(feet);
    } else if (captureResident) {
        captureTick = 0;
    }
    double accumulator = 0;
    CloudLayer cloudLayer;
    std::vector<DrawVertex> cloudVertices;
    float cycleWeight = 0.F;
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
    std::vector<DrawVertex> flowingWater;
    while (running) {
        const auto beforeSettings = preferences.current;
        bool settingsInput = false;
        bool traceMarker = false;
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT)
                running = false;
            if (scripted || captureLab)
                continue;
            gamepad.translate(event, paused || playerPanel != app::PlayerPanel::closed);
            settingsInput |= event.type == SDL_EVENT_KEY_DOWN ||
                             event.type == SDL_EVENT_MOUSE_BUTTON_DOWN;
            if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST && !options.frames) {
                paused = true;
                playerPanel = app::PlayerPanel::closed;
                barPointer = false;
                jump = use = false;
                useHeld.reset();
                useTool.reset();
                SDL_SetWindowRelativeMouseMode(renderer.window(), false);
            }
            if (!paused && play.ready()) {
                if (playerPanel == app::PlayerPanel::closed && playerUi.actionBar &&
                    (event.type == SDL_EVENT_KEY_DOWN || event.type == SDL_EVENT_KEY_UP) &&
                    event.key.scancode == SDL_SCANCODE_LALT && !event.key.repeat) {
                    barPointer = event.type == SDL_EVENT_KEY_DOWN;
                    jump = use = false;
                    if (barPointer)
                        useTool.reset();
                    SDL_SetWindowRelativeMouseMode(renderer.window(), !barPointer);
                    continue;
                }
                if (playerPanel == app::PlayerPanel::closed && playerUi.actionBar &&
                    event.type == SDL_EVENT_MOUSE_WHEEL) {
                    const float wheel = event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -event.wheel.y : event.wheel.y;
                    actionBar.move_selection(wheel < 0.F ? 1 : wheel > 0.F ? -1 : 0);
                    continue;
                }
                auto panelKey = SDL_SCANCODE_UNKNOWN;
                if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat)
                    panelKey = event.key.scancode;
                const auto next = app::player_panel_action(playerPanel, panelKey, app::bag_input_view(play), playerUi);
                auto nextPanel = next.panel;
                auto item = next.action ? std::optional{app::item_request(*next.action)} : std::nullopt;
                if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
                    const birch::ui::Viewport viewport{static_cast<float>(renderer.width()),
                                                         static_cast<float>(renderer.height())};
                    const auto pixel = app::drawable_pointer(renderer, event.button.x, event.button.y);
                    const bool focused = (SDL_GetWindowFlags(renderer.window()) & SDL_WINDOW_INPUT_FOCUS) != 0;
                    const bool captured = SDL_GetWindowRelativeMouseMode(renderer.window());
                    const auto click = app::player_click_action(event,
                        {playerPanel, paused, barPointer, playerUi, viewport, pixel, actionBarBottom,
                         focused, captured, cameraAim()},
                        actionBar, play);
                    nextPanel = click.panel;
                    item = click.item;
                    if (nextPanel == playerPanel) {
                        if (item)
                            useHeld = item;
                        if (click.tool && !useTool)
                            useTool = click.tool;
                        continue;
                    }
                }
                if (nextPanel != playerPanel) {
                    playerPanel = nextPanel;
                    barPointer = false;
                    jump = use = false;
                    useHeld = item;
                    useTool.reset();
                    const bool showGame = playerPanel == app::PlayerPanel::closed;
                    SDL_SetWindowRelativeMouseMode(renderer.window(), showGame);
                    if (playerPanel == app::PlayerPanel::map)
                        sampleMap(playerMap);
                    uiSound = audio != nullptr;
                    continue;
                }
                if (playerPanel != app::PlayerPanel::closed)
                    continue;
                if (event.type == SDL_EVENT_KEY_DOWN) {
                    const auto command = app::world_action_for_key(actionBar, app::world_action_slots(play),
                        event.key.scancode, {true, event.key.repeat}, playerUi);
                    if (command)
                        useHeld = app::item_request(*command);
                }
            }
            if (event.type == SDL_EVENT_MOUSE_MOTION && !paused && !barPointer) {
                yaw += event.motion.xrel * .0024F;
                pitch = std::clamp(pitch + event.motion.yrel * (settings.invertY ? -.0024F : .0024F), -1.45F, 1.45F);
            }
            const auto menuInput = paused ? app::pause_input(editor, renderer, settings, fov, event)
                                          : app::PauseInput{};
            if (menuInput.returnToPicker) {
                returnToPicker = true;
                running = false;
                break;
            }
            if (menuInput.consumed && menuInput.action == SDL_SCANCODE_UNKNOWN)
                continue;
            auto action = menuInput.action;
            if (!menuInput.consumed && event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat)
                action = event.key.scancode;
            if (action != SDL_SCANCODE_UNKNOWN) {
                if (paused && audio)
                    uiSound = true;
                const auto cycleVolume = [](float &gain) {
                    gain = gain >= 1.F ? 0.F : std::min(1.F, gain + .25F);
                };
                switch (action) {
                case SDL_SCANCODE_ESCAPE:
                    paused = !paused;
                    barPointer = false;
                    jump = use = false;
                    useHeld.reset();
                    useTool.reset();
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
                case SDL_SCANCODE_7:
                    if (paused)
                        settings.dayNight = !settings.dayNight;
                    break;
                case SDL_SCANCODE_8:
                    if (paused)
                        cycleVolume(settings.sound.master);
                    break;
                case SDL_SCANCODE_9:
                    if (paused)
                        cycleVolume(settings.sound.effects);
                    break;
                case SDL_SCANCODE_0:
                    if (paused)
                        cycleVolume(settings.sound.ambience);
                    break;
                case SDL_SCANCODE_F11:
                    if (paused)
                        settings.sound.mono = !settings.sound.mono;
                    break;
                case SDL_SCANCODE_F9:
                    if (!paused && play.sound_facts())
                        play.sound_facts()->request_call();
                    break;
                case SDL_SCANCODE_F10:
                    if (audio) {
                        print_audio_stats(*audio);
                        const auto snapshot = play.sound_snapshot({0, 0, 1}, paused);
                        for (std::size_t i = 0; i < snapshot.count; ++i) {
                            const auto &source = snapshot.sources[i];
                            std::cout << "Audio source=" << source.key
                                      << " cue=" << sound_cue_name(source.cue)
                                      << " strength=" << source.strength << " at="
                                      << source.position.x << ',' << source.position.y << ','
                                      << source.position.z << '\n';
                        }
                        if (lastSound) {
                            const auto &e = *lastSound;
                            std::cout << "Audio cue=" << sound_cue_name(e.cue)
                                      << " surface=" << sound_cue_name(e.surface)
                                      << " session=" << e.session << " tick=" << e.tick
                                      << " order=" << static_cast<unsigned>(e.order)
                                      << " source=" << e.source << " at=" << e.position.x << ','
                                      << e.position.y << ',' << e.position.z
                                      << " facts_dropped=" << play.sound_facts()->dropped() << '\n';
                        }
                    }
                    break;
                case SDL_SCANCODE_I:
                    if (paused)
                        settings.invertY = !settings.invertY;
                    break;
                case SDL_SCANCODE_F2:
                    if (paused)
                        editor.open_choice(app::antialiasingRow, renderer, settings, fov);
                    break;
                case SDL_SCANCODE_DELETE:
                    if (paused) {
                        try {
                            renderer.set_antialiasing(app::WorldSettings{}.antialiasing);
                            preferences.reset();
                            SDL_SetWindowSize(renderer.window(), settings.window.width,
                                              settings.window.height);
                        } catch (const std::exception &error) {
                            editor.message = "Could not reset anti-aliasing";
                            std::cerr << "Birch anti-aliasing: " << error.what() << '\n';
                        }
                    }
                    break;
                case SDL_SCANCODE_F8:
                    if (paused)
                        editor.returnChoice = 0;
                    break;
                case SDL_SCANCODE_SPACE:
                    jump = !paused && !barPointer;
                    break;
                case app::kWorldInteractKey:
                    use = !paused && !barPointer;
                    break;
                case SDL_SCANCODE_Q:
                    if (!paused)
                        useHeld = play.held_item_use();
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
                    play.return_to_spawn();
                    break;
                default:
                    break;
                }
            }
        }
        if (settingsInput) {
            if (settings.antialiasing != beforeSettings.settings.antialiasing) {
                try {
                    renderer.set_antialiasing(settings.antialiasing);
                } catch (const std::exception &error) {
                    settings.antialiasing = beforeSettings.settings.antialiasing;
                    editor.message = "Could not change anti-aliasing";
                    std::cerr << "Birch anti-aliasing: " << error.what() << '\n';
                }
            }
            preferences.persist_changes(beforeSettings);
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
        if (pendingLabShot && play.ready()) {
            const auto shot = app::stage_laboratory_shot(play, options.captureLab);
            yaw = shot.yaw;
            pitch = shot.pitch;
            playerPanel = shot.panel;
            if (options.captureLab == "shovel")
                actionBar.move_selection(static_cast<int>(app::worldTerrainToolSlot));
            if (playerPanel == app::PlayerPanel::map)
                sampleMap(playerMap);
            pendingLabShot = false;
        }
        if (captureTick && play.ready()) {
            while (play.time() < *captureTick)
                play.tick({});
            play.pump();
            if (captureResident || options.capturePond == "loon-dive") {
                const auto name = captureResident ? options.captureResident : std::string_view{"Loon"};
                const auto figures = play.figures();
                const auto subject = std::ranges::find(figures, name, &WorldFigure::name);
                if (subject == figures.end())
                    throw std::runtime_error(std::string(name) + " is missing from the capture area");
                const auto center = (subject->bounds.min + subject->bounds.max) * .5F;
                if (captureResident) {
                    const auto facing = subject->facing;
                    const Vec3 side{facing.z, 0.F, -facing.x};
                    for (const float angle : {.48F, -.48F, 0.F}) {
                        const auto viewpoint = center + facing * 1.08F + side * angle + Vec3{0, .39F, 0};
                        const auto hover = play.hover(viewpoint, center - viewpoint);
                        if (hover && hover->entity == subject->entity) {
                            captureEye = viewpoint;
                            break;
                        }
                    }
                    if (!captureEye)
                        throw std::runtime_error(std::string(name) + " is occluded in the capture area");
                }
                const auto offset = center - captureEye.value_or(play.eye());
                yaw = std::atan2(offset.x, offset.z);
                pitch = -std::atan2(offset.y, std::hypot(offset.x, offset.z));
            }
            captureTick.reset();
        }
        if (scripted && play.ready() && play.time() > 0)
            samples.push_back(ms);
        const bool playing = !paused && playerPanel == app::PlayerPanel::closed;
        if (playing && !scripted && !captureScene && !barPointer) {
            const float look = static_cast<float>(std::min(elapsed, .1)) * 2.25F;
            yaw += gamepad.axis(SDL_GAMEPAD_AXIS_RIGHTX) * look;
            const float vertical = gamepad.axis(SDL_GAMEPAD_AXIS_RIGHTY) * look;
            pitch = std::clamp(pitch + (settings.invertY ? -vertical : vertical), -1.45F, 1.45F);
        }
        auto aim = cameraAim();
        if (scripted && route)
            aim = route->aim();
        const auto *keys = SDL_GetKeyboardState(nullptr);
        const float strafe = scripted || barPointer ? 0.F : std::clamp(
            float(keys[SDL_SCANCODE_D]) - float(keys[SDL_SCANCODE_A]) +
                gamepad.axis(SDL_GAMEPAD_AXIS_LEFTX), -1.F, 1.F);
        const float forward = scripted || barPointer ? 0.F : std::clamp(
            float(keys[SDL_SCANCODE_W]) - float(keys[SDL_SCANCODE_S]) -
                gamepad.axis(SDL_GAMEPAD_AXIS_LEFTY), -1.F, 1.F);
        const Vec3 focus{strafe * std::cos(yaw) + forward * std::sin(yaw), 0,
                         forward * std::cos(yaw) - strafe * std::sin(yaw)};
        const bool ascend = keys[SDL_SCANCODE_SPACE] || gamepad.held(SDL_GAMEPAD_BUTTON_SOUTH);
        const bool dive = keys[SDL_SCANCODE_C] || gamepad.held(SDL_GAMEPAD_BUTTON_EAST);
        const bool sprint = keys[SDL_SCANCODE_LSHIFT] || keys[SDL_SCANCODE_RSHIFT] ||
                            gamepad.held(SDL_GAMEPAD_BUTTON_LEFT_STICK);
        if (play.ready() && playing && !captureScene) {
            accumulator += std::min(elapsed, .1) * (options.tour ? 3.0 : 1.0);
            while (accumulator >= kWorldFixedStep) {
                if (scripted && route && !route->finished()) {
                    route->step(play);
                    aim = route->aim();
                } else
                    play.tick({focus, std::exchange(jump, false),
                               sprint, barPointer ? 0.F : float(ascend) - float(dive), aim.y * forward},
                              std::exchange(use, false) ? std::optional<Vec3>{aim} : std::nullopt,
                              std::exchange(useHeld, std::nullopt),
                              std::exchange(useTool, std::nullopt));
                accumulator -= kWorldFixedStep;
            }
        } else
            accumulator = 0;
        if (audio && play.ready()) {
            audio->publish(play.sound_snapshot(aim, !playing), settings.sound);
            while (auto cue = play.sound_facts()->pop()) {
                (void)audio->enqueue(*cue);
                lastSound = *cue;
            }
            if (std::exchange(uiSound, false))
                (void)audio->enqueue({session, play.time(), 0, play.eye(), SoundCue::ui});
        }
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
        DrawList scene, foreground;
        auto ui = app::make_world_ui();
        const auto selectedTool = playing && play.ready() && !play.player_dead() &&
                                  playerUi.actionBar && actionBar.selected_slot() == app::worldTerrainToolSlot
                                      ? play.equipped_terrain_tool() : std::nullopt;
        if (selectedTool && !barPointer) {
            std::optional<Color> carried;
            const auto &materials = play.definition().materials();
            if (selectedTool->carried && materials.valid(*selectedTool->carried))
                carried = materials[*selectedTool->carried].color;
            app::draw_held_shovel(foreground, width, height, carried);
        }
        if (play.camera_underwater())
            ui.rect(0, 0, width, height, {.04F, .20F, .16F, .52F});
        app::draw_figures(scene, play.figures());
        flowingWater.clear();
        play.terrain().append_liquid_vertices(flowingWater);
        play.terrain().append_liquid_flecks(flowingWater, play.time() * double{kWorldFixedStep});
        const auto eye = captureEye.value_or(play.eye());
        std::size_t transitionBytes = 0;
        if (presentation.useExteriorLod && !options.nearOnly) {
            const auto before = Clock::now();
            visuals.distant.update(terrainViews, eye, settings.renderDistance);
            const auto bridges = visuals.distant.detail_bridges(terrainViews);
            scene.vertices.insert(scene.vertices.end(), bridges.begin(), bridges.end());
            transitionBytes = bridges.size_bytes();
            const auto distantMs =
                std::chrono::duration<double, std::milli>(Clock::now() - before).count();
            maxDistantMs = std::max(maxDistantMs, distantMs);
        }
        const auto hover = playing && !barPointer ? play.hover(eye, aim) : std::nullopt;
        const auto calendar = play.calendar();
        const auto worldDate = app::hud_date(calendar);
        if (paused) {
            ui.rect(0, 0, width, height, app::ui_neutral(.02F, .33F));
            app::draw_settings(ui, renderer, title, worldDate, settings, editor, fov,
                               trace.active(), trace.markers());
        } else if (!playing) {
            ui.rect(0, 0, width, height, app::ui_neutral(.02F, .42F));
            if (playerPanel == app::PlayerPanel::map)
                birch::ui::MapPanel{}.draw(ui, {width, height},
                    playerMap.view(play.position(), {std::sin(yaw), 0, std::cos(yaw)}));
            else {
                float atX{}, atY{};
                SDL_GetMouseState(&atX, &atY);
                app::draw_bag(ui, width, height, play, app::drawable_pointer(renderer, atX, atY));
            }
        } else {
            constexpr Color crosshair{.97F, .98F, .94F, 1};
            if (!barPointer) {
                ui.rect(width * .5F - 5, height * .5F, 11, 1, crosshair);
                ui.rect(width * .5F, height * .5F - 5, 1, 11, crosshair);
            }
            if (hover && hover->showPrompt)
                draw_focus(ui, *hover, width, height);
            if (const auto room = play.definition().laboratory_room(play.position()); !room.empty()) {
                auto label = std::string(room);
                if (room == "Central hall")
                    label += "  |  Silver pad resets tests";
                if (const auto icon = app::chamber_icon(room)) {
                    constexpr float x = 14.F, scale = 1.45F, iconWidth = 22.F;
                    const float y = height - 62.F;
                    ui.rect(x - 5.F, y - 5.F, ui.text_width(label, scale) + iconWidth + 10.F,
                            8.F * scale + 10.F, app::panelBackground);
                    app::draw_icon(ui, *icon, x, y - 3.F, 18.F);
                    ui.text(x + iconWidth, y, label, scale, {.95F, .98F, .91F, 1.F});
                } else {
                    panel(ui, 14, height - 62.F, label, 1.45F);
                }
            }
            if (play.water_movement() == WaterMovement::swimming) {
                const std::string controls = "Hold C to dive  |  Space to rise";
                const auto extent = ui.text_width(controls, 1.35F);
                panel(ui, (width - extent) * .5F, height - 35.F, controls, 1.35F);
            }
        }
        if (diagnostics && playing) {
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
        char fpsLabel[32]{};
        if (settings.showFps)
            std::snprintf(fpsLabel, sizeof(fpsLabel), "%.0f FPS", static_cast<double>(fps));
        std::string coordinates;
        if (play.ready())
            coordinates = app::hud_coordinates(play.position()) + "  |  " + worldDate;
        app::draw_status_hud(ui, width, statusTitle, fpsLabel, coordinates);
        if (play.ready() && playing) {
            if (playerUi.actionBar) {
                actionBar.draw(ui, {width, height}, app::world_action_slots(play), actionBarBottom);
                const std::string hint = barPointer ? "Click to select or use a slot" :
                    selectedTool ? "Left-click to lift  |  Right-click to place  |  Scroll to select" :
                                   "Left-click to use  |  Scroll to select  |  Alt for slot clicks";
                const auto extent = ui.text_width(hint, 1.2F);
                panel(ui, (width - extent) * .5F, height - actionBarBottom - 58.F, hint, 1.2F);
            }
            app::draw_player_vitals(ui, width, play, playerUi, selectedTool);
        }
        if (!play.ready())
            app::draw_loading(renderer, title,
                              "Loading spawn columns   " + std::to_string(stats.resident_columns) +
                                  " ready");
        else {
            const float targetWeight = settings.dayNight ? 1.F : 0.F;
            const float blendStep = static_cast<float>(std::min(elapsed, .10) * 1.8);
            cycleWeight += std::clamp(targetWeight - cycleWeight, -blendStep, blendStep);
            cloudVertices.clear();
            const auto distance = static_cast<float>(settings.renderDistance);
            cloudLayer.append(cloudVertices, eye, aim, distance, fov, width / std::max(1.F, height));
            renderer.draw({eye, eye + aim, fov, distance, app::hazeScale[settings.haze],
                           sample_atmosphere(calendar.solarHour, cycleWeight)},
                          scene, ui, flowingWater, cloudVertices, foreground.vertices);
        }
        if (const int target = settings.targets[settings.target])
            std::this_thread::sleep_until(previous + std::chrono::duration<double>(1.0 / target));
        ++frames;
        const bool sceneFramed = captureScene && !pendingLabShot && stats.pending_jobs == 0;
        if ((capturePause || sceneFramed || (options.frames && frames >= options.frames)) &&
            play.ready())
            running = false;
    }
    if (!options.capture.empty())
        renderer.capture(options.capture);
    if (trace.active()) {
        try {
            trace.stop();
            std::cout << "Saved " << path_to_utf8(trace.path()) << '\n';
        } catch (const std::exception &error) {
            if (!returnToPicker)
                throw;
            std::cerr << error.what() << '\n';
        }
    }
    const auto &distantStats = visuals.distant.stats();
    const auto terrainStats = play.terrain().stats();
    const char *lodName = distantLod == DistantLod::fine      ? "fine"
                          : distantLod == DistantLod::stepped ? "stepped"
                                                                       : "alpha";
    std::cout << "World " << title << " driver=" << renderer.driver()
              << " msaa_samples=" << renderer.antialias_samples() << " frames=" << frames
              << " triangles=" << renderer.triangles()
              << " terrain_quality=" << app::terrainQualityKeys[app::quality_index(quality)]
              << " detail_columns=" << terrainStats.resident_columns
              << " detail_radius=" << tuning.radii.prefetch << " workers=" << tuning.workers
              << " detail_cpu_bytes=" << terrainStats.peak_resident_bytes
              << " detail_gpu_bytes=" << terrainStats.peak_gpu_bytes
              << " liquid_cells=" << terrainStats.liquid_cells
              << " liquid_frontier=" << terrainStats.liquid_frontier
              << " liquid_reached_pond=" << terrainStats.liquid_reached_receiver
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
    if (audio)
        audio->publish({}, settings.sound);
    if (returnToPicker)
        return SessionResult::returnToPicker;
    return scripted && pass != Pass::done ? SessionResult::replayIncomplete : SessionResult::closed;
}

int play_world(Options options) {
    const auto paths = world_paths();
    const auto shaders = paths.assets / "engine/shaders";
    const bool scripted = options.replay || options.tour || options.frames ||
                          !options.capture.empty() || !options.trace.empty();
    auto profile = options.profile;
    if (profile.empty() && !scripted) {
        if (paths.development)
            profile = paths.assets / ".birch-profile";
        else if (char *path = SDL_GetPrefPath("Birch", "World")) {
            profile = path_from_utf8(path);
            SDL_free(path);
        } else {
            std::cerr << "Birch preferences: " << SDL_GetError() << '\n';
        }
    }
    app::PreferencesStore preferences(profile.empty() ? profile : profile / "preferences.sqlite3");
    auto &selected = preferences.current;
    if (options.terrainQuality) {
        selected.quality = *options.terrainQuality;
        if (scripted) {
            selected.settings.renderDistance = app::terrainQualityDistance[app::quality_index(selected.quality)];
            selected.settings.haze = app::quality_index(selected.quality);
        }
    }
    if (options.renderDistance) selected.settings.renderDistance = *options.renderDistance;
    if (options.haze) selected.settings.haze = *options.haze;
    if (options.streamWorkers) selected.workerChoice = static_cast<std::size_t>(*options.streamWorkers);
    if (options.audioMono) selected.settings.sound.mono = true;
    Renderer renderer("Birch " BIRCH_VERSION, shaders, selected.settings.window.width,
                      selected.settings.window.height, true, selected.settings.antialiasing);
    // Capture tests draw the same native menus as the interactive entry point.
    if (options.captureMenu == "picker") {
        app::draw_picker(renderer, app::menu_layout(renderer, app::pickerRows, app::realmStep),
                         selected.quality, selected.workerChoice);
        renderer.capture(options.capture);
        return 0;
    }
    app::WorldGamepad gamepad(!scripted);
    const auto content = load_player_content(paths.assets / "engine/assets/world_items.lua");
    std::unique_ptr<AudioMixer> audio;
    std::unique_ptr<AudioDevice> device;
    std::uint64_t audioSession = 0;
    if (!options.audioOff && audio_backend_name() != std::string_view{"disabled"}) {
        audio = std::make_unique<AudioMixer>(shaders.parent_path().parent_path() / "engine/assets");
        device = open_audio_device(*audio);
        if (!device) {
            std::cerr << "Birch audio: playback device unavailable; continuing silently.\n";
            audio.reset();
        } else if (!audio->has_loon()) {
            std::cerr << "Birch audio: loon recording unavailable.\n";
        }
        if (device && options.audioStats) {
            const auto format = device->device_format();
            std::cout << "Audio backend=" << audio_backend_name() << " driver=" << device->driver()
                      << " mixer_hz=" << kAudioRate << " mixer_channels=" << kAudioChannels
                      << " device_hz=" << format.rate << " device_channels=" << format.channels
                      << " device_period_frames=" << format.period << " device_format="
                      << format.sampleType << '\n';
        }
    }
    if (options.audioStats && !device)
        std::cout << "Audio backend=disabled reason="
                  << (options.audioOff ? "flag" : audio_backend_name() == std::string_view{"disabled"}
                                                 ? "build" : "device-unavailable") << '\n';
    auto mode = options.mode.value_or(WorldMode::peaceful);
    bool pick = !options.mode && !options.replay && !options.tour && !options.frames &&
                options.trace.empty() && options.capture.empty();
    for (;;) {
        if (pick) {
            if (renderer.window()) {
                SDL_SetWindowRelativeMouseMode(renderer.window(), false);
                SDL_SetWindowTitle(renderer.window(), "Birch " BIRCH_VERSION);
            }
            const auto choice = app::choose_mode(renderer, preferences, gamepad);
            if (!choice)
                return 0;
            mode = *choice;
        }
        // Session ownership ends before the picker draws another frame.
        const auto result =
            run_world_session(options, renderer, shaders, mode, preferences, gamepad, content, audio.get(), ++audioSession);
        if (audio && options.audioStats)
            print_audio_stats(*audio);
        if (result != SessionResult::returnToPicker)
            return result == SessionResult::replayIncomplete ? 1 : 0;
        options.trace.clear();
        pick = true;
    }
}

} // namespace

int main(int argc, char *argv[]) {
    try {
#ifdef BIRCH_ALPHA_CONSOLE
        if (auto status = birch::app::alpha_console(argc, argv))
            return *status;
        // Preserve live diagnostics when an abrupt termination bypasses stream teardown.
        if (GetFileType(GetStdHandle(STD_OUTPUT_HANDLE)) == FILE_TYPE_PIPE)
            std::cout << std::unitbuf;
#endif
        if (argc == 2 && std::string_view(argv[1]) == "--version") {
            std::cout << "Birch " BIRCH_VERSION " | world playtest\n";
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--help") {
            std::cout
                << "world_playtest [--peaceful | --mini | --xtreme | --mountain-vista | --laboratory] [--replay | "
                   "--sprint-replay | --tour] [--frames N] "
                   "[--terrain-quality standard|high|ultra] [--haze normal|light|clear|off] "
                   "[--detail-radius 2-8] [--stream-workers 2-16] [--upload-mib 1-8] "
                   "[--view-distance METRES] [--distant-lod alpha|fine|stepped] "
                   "[--near-only] [--ridge-view | --vista-overlook] "
                   "[--profile DIRECTORY] [--capture FILE] [--capture-menu picker|pause|distance|confirm] "
                   "[--capture-pond shore|underwater|creek|loon-dive] [--capture-resident NAME] "
                   "[--capture-lab hall|leap|breath|dive|overlap|map|bag|jump-lane|basin|shovel] "
                   "[--audio-off] [--audio-mono] [--audio-stats] [--trace FILE]\n";
            return 0;
        }
        return play_world(parse(argc, argv));
    } catch (const std::exception &error) {
        std::cerr << "World: " << error.what() << '\n';
        return 1;
    }
}
