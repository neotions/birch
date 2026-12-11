#include "../games/birch_demo/world_catalog.hpp"
#include "../games/birch_demo/world_packs.hpp"
#include "birch/path.hpp"
#include "../games/birch_demo/hazard_rules.hpp"
#include "../games/birch_demo/berry_objective.hpp"
#include "../games/birch_demo/lab_burst.hpp"
#include "../games/birch_demo/lab_objective.hpp"
#include "../games/birch_demo/voxel_textures.hpp"
#include "../games/birch_demo/hazard_walkthrough.hpp"
#include "../games/birch_demo/hazard_texture_tour.hpp"
#include "../games/birch_demo/dangerous_walkthrough.hpp"
#ifdef BIRCH_CAVERN_VERSION
#include "../games/dangerous_cavern/launch.hpp"
#include "../games/dangerous_cavern/training_ground.hpp"
#include "../games/dangerous_cavern/dungeon_interactions.hpp"
#include "../games/dangerous_cavern/dungeon_items.hpp"
#include "../games/dangerous_cavern/character_save.hpp"
#include "../games/dangerous_cavern/held_item_stats.hpp"
#include "../games/dangerous_cavern/starter_house.hpp"
#include "../games/dangerous_cavern/disciplines.hpp"
#include "../games/dangerous_cavern/flux_ward_visual.hpp"
#include "../games/dangerous_cavern/shield_visual.hpp"
#include "../games/dangerous_cavern/voxel_textures.hpp"
#include "choice_form_screen.hpp"
#include "cavern_dungeon_visual.hpp"
#endif
#include "../games/birch_demo/hazard_soundscape.hpp"
#include "walkthrough_audio.hpp"
#include "../games/birch_demo/audio/hazardous_audio.hpp"
#ifdef BIRCH_ALPHA_CONSOLE
#include "alpha_console.hpp"
#endif
#include "birch/script.hpp"
#include "birch/render.hpp"
#include "birch/world_play.hpp"
#include "world_figures.hpp"
#include "world_session_task.hpp"
#include "instance_loading.hpp"
#include <random>
#include "animated_demo_visuals.hpp"
#include "lab_night_shade_visual.hpp"
#include "dangerous_item_visual.hpp"
#include <functional>
#include "mountain_vista_zipline_visual.hpp"
#include "mountain_vista_plane_input.hpp"
#include "mountain_vista_plane_visual.hpp"
#include "../games/birch_demo/tideglass_atoll_play.hpp"
#include "tideglass_atoll_visual.hpp"
#include "projectile_visual.hpp"
#ifdef BIRCH_CAVERN_VERSION
#include "../games/dangerous_cavern/wand_impact_visual.hpp"
#include "../games/dangerous_cavern/entity_hud.hpp"
#include "../games/dangerous_cavern/wood_troll.hpp"
#include "../games/dangerous_cavern/dungeon_air.hpp"
#include "../games/dangerous_cavern/opening_study_visual.hpp"
#include "cavern_descent_visual.hpp"
#include "../games/dangerous_cavern/incoming_hit.hpp"
#include "../games/dangerous_cavern/encounter_audio.hpp"
#include "../games/dangerous_cavern/title_menu.hpp"
#include "../games/dangerous_cavern/soundtrack.hpp"
#endif
#include "birch/distant_terrain.hpp"
#include "world_console.hpp"
#include "world_hud.hpp"
#include "held_click.hpp"
#include "world_menu.hpp"
#include "player_panels.hpp"
#include "held_lab_combat_visual.hpp"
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
using namespace birch_demo;
using app::WorldRoute;
using Clock = std::chrono::steady_clock;

app::TraceThreadSample trace_thread_sample() noexcept {
    app::TraceThreadSample sample;
#ifdef _WIN32
    LARGE_INTEGER qpc{}, hz{};
    if (QueryPerformanceCounter(&qpc) && QueryPerformanceFrequency(&hz)) {
        sample.qpc = static_cast<std::uint64_t>(qpc.QuadPart);
        sample.qpc_hz = static_cast<std::uint64_t>(hz.QuadPart);
    }
    const auto thread = GetCurrentThread();
    ULONG64 cycles{};
    if (QueryThreadCycleTime(thread, &cycles))
        sample.cycles = cycles;
    FILETIME created{}, exited{}, kernel{}, user{};
    if (GetThreadTimes(thread, &created, &exited, &kernel, &user)) {
        const auto ticks = [](FILETIME f) {
            return (static_cast<std::uint64_t>(f.dwHighDateTime) << 32U) | f.dwLowDateTime;
        };
        sample.cpu_100ns = ticks(kernel) + ticks(user);
    }
    sample.pid = GetCurrentProcessId();
    sample.tid = GetCurrentThreadId();
#endif
    return sample;
}

struct Options {
    std::optional<WorldMode> mode;
    bool replay{}, sprintReplay{}, tour{}, diagnostics{}, hazardous{}, dangerous{}, tideglass{}, hazardBenchmark{};
    bool audioOff{}, audioMono{}, audioStats{}, hazardTextureTour{}, streamingWindow{};
    std::string_view captureMenu, capturePond, captureResident, captureLab, tideglassShot;
#ifdef BIRCH_CAVERN_VERSION
    std::string_view cavernPreview;
#endif
    std::optional<int> renderDistance, detailRadius, streamWorkers, uploadMiB;
    std::optional<DistantLod> distantLod;
    birch_demo::RainforestDensity hazardDensity = birch_demo::RainforestDensity::dense;
    std::optional<app::TerrainQuality> terrainQuality;
    std::optional<std::size_t> haze;
    bool nearOnly{}, ridgeView{}, vistaOverlook{}, vistaFlightBenchmark{};
    int frames{};
    std::filesystem::path capture, trace, profile, hitRecording, hazardRecording, dangerRecording;
};

Options parse(int argc, char *argv[]) {
    Options options;
    for (int i = 1; i < argc; ++i) {
        const std::string_view option = argv[i];
#ifdef BIRCH_CAVERN_VERSION
        if (option == "--cavern-preview" && i + 1 < argc) {
            options.cavernPreview = argv[++i];
            if (options.cavernPreview != "mouth" && options.cavernPreview != "woods" &&
                options.cavernPreview != "interior" && options.cavernPreview != "town" &&
                options.cavernPreview != "ridge" && options.cavernPreview != "brook" &&
                options.cavernPreview != "valley" && options.cavernPreview != "woods-night" &&
                options.cavernPreview != "dungeon" && options.cavernPreview != "zipline" &&
                options.cavernPreview != "descent-overlook" && options.cavernPreview != "descent-gallery" && options.cavernPreview != "descent-basin" && options.cavernPreview != "descent-boss" && options.cavernPreview != "cistern" && options.cavernPreview != "quarry" && options.cavernPreview != "upper-works" && options.cavernPreview != "damage-feedback" && options.cavernPreview != "opening-entry" && options.cavernPreview != "opening-overlook" && options.cavernPreview != "opening-bank" && options.cavernPreview != "opening-walk")
                throw std::invalid_argument("Unknown Dangerous Cavern preview");
            continue;
        }
#endif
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
        } else if (option == "--record-hit-lane" && i + 1 < argc) {
            options.hitRecording = path_from_utf8(argv[++i]);
        } else if (option == "--tour")
            options.tour = true;
        else if (option == "--diagnostics")
            options.diagnostics = true;
        else if (option == "--streaming-window") {
            options.diagnostics = true;
            options.streamingWindow = true;
        } else if (option == "--audio-off")
            options.audioOff = true;
        else if (option == "--audio-mono")
            options.audioMono = true;
        else if (option == "--audio-stats")
            options.audioStats = true;
        else if (option == "--ridge-view")
            options.ridgeView = true;
        else if (option == "--vista-flight-benchmark")
            options.vistaFlightBenchmark = true;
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
        } else if (option == "--dangerous")
            options.dangerous = true;
        else if (option == "--hazardous")
            options.hazardous = true;
        else if (option == "--hazard-benchmark") {
            options.hazardous = options.hazardBenchmark = true;
            options.audioOff = true;
        } else if (option == "--hazard-density" && i + 1 < argc) {
            const std::string_view value = argv[++i];
            if (value == "12") options.hazardDensity = birch_demo::RainforestDensity::light;
            else if (value == "24") options.hazardDensity = birch_demo::RainforestDensity::medium;
            else if (value == "36") options.hazardDensity = birch_demo::RainforestDensity::dense;
            else throw std::invalid_argument("--hazard-density requires 12, 24, or 36");
        } else if ((option == "--record-hazardous" || option == "--record-hazardous-textures") && i + 1 < argc) {
            options.hazardous = true;
            options.hazardTextureTour = option == "--record-hazardous-textures";
            options.hazardRecording = path_from_utf8(argv[++i]);
        } else if (option == "--record-dangerous" && i + 1 < argc) {
            options.dangerous = true;
            options.dangerRecording = path_from_utf8(argv[++i]);
        } else if (option == "--tideglass-atoll") {
            options.tideglass = true;
        } else if (option == "--tideglass-shot" && i + 1 < argc) {
            options.tideglass = true;
            options.tideglassShot = argv[++i];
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
    if (options.tideglass && (options.hazardous || options.dangerous || options.mode || options.replay ||
                              options.tour || !options.captureMenu.empty() || !options.capturePond.empty() ||
                              !options.captureLab.empty() || !options.captureResident.empty() ||
                              !options.hitRecording.empty()))
        throw std::invalid_argument("Tideglass Atoll uses its own world and route");
    if (!options.tideglassShot.empty() && options.tideglassShot != "overlook" &&
        options.tideglassShot != "grotto" && options.tideglassShot != "glider")
        throw std::invalid_argument("--tideglass-shot requires overlook, grotto, or glider");
    if (options.dangerous && (options.hazardous || options.mode || options.replay || options.tour ||
                              !options.captureMenu.empty() || !options.capturePond.empty() ||
                              !options.captureLab.empty() || !options.captureResident.empty() ||
                              !options.hitRecording.empty()))
        throw std::invalid_argument("Dangerous Realm uses its own world and route");
    if (!options.dangerRecording.empty() && (options.frames || !options.capture.empty()))
        throw std::invalid_argument("--record-dangerous needs its own recording run");
    if (options.hazardous && (options.mode || options.replay || options.tour ||
                             !options.captureMenu.empty() || !options.capturePond.empty() ||
                             !options.captureLab.empty() || !options.captureResident.empty() ||
                             !options.hitRecording.empty()))
        throw std::invalid_argument("Hazardous Realm uses its own game-authored mount and route");
    if (options.mode == WorldMode::mountainVista && options.replay)
        throw std::invalid_argument("Use --tour for Mountain Vista; garden replays require Peaceful or Mini.");
    if ((options.mode == WorldMode::xtreme || options.mode == WorldMode::laboratory) &&
        (options.tour || options.replay))
        throw std::invalid_argument("The authored replays require Peaceful Realm or Mini.");
    if (options.tour && (options.mode == WorldMode::mini || options.replay))
        throw std::invalid_argument("--tour opens the full World by itself");
#ifdef BIRCH_CAVERN_VERSION
    if (!options.captureMenu.empty() &&
        (options.captureMenu != "title" || options.capture.empty() || options.frames ||
         !options.cavernPreview.empty()))
        throw std::invalid_argument("--capture-menu title requires --capture FILE without a world preview");
#else
    if (!options.captureMenu.empty() &&
        (options.capture.empty() || options.replay || options.tour || options.frames ||
         (options.captureMenu != "picker" && options.captureMenu != "pause" &&
          options.captureMenu != "distance" && options.captureMenu != "confirm")))
        throw std::invalid_argument(
            "--capture-menu requires picker, pause, distance or confirm, plus --capture FILE");
#endif
    if (!options.capturePond.empty() &&
        (options.capture.empty() || !options.captureMenu.empty() || options.replay ||
         options.tour || options.frames || (options.mode && options.mode != WorldMode::peaceful) ||
         (options.capturePond != "shore" && options.capturePond != "underwater" &&
          options.capturePond != "creek" && options.capturePond != "creek-later" &&
           options.capturePond != "creek-night" && options.capturePond != "creek-console" &&
           options.capturePond != "creek-console-night" &&
           options.capturePond != "loon-dive")))
        throw std::invalid_argument(
            "--capture-pond requires shore, underwater, creek, creek-later, creek-night, creek-console, creek-console-night, or loon-dive, plus --capture FILE");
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
    if (options.vistaFlightBenchmark &&
        (options.mode != WorldMode::mountainVista || options.trace.empty() || options.replay ||
         options.tour || options.frames || options.vistaOverlook || !options.capture.empty()))
        throw std::invalid_argument("--vista-flight-benchmark needs --mountain-vista and --trace only");
    if (options.vistaOverlook &&
        (!options.frames || options.replay || options.tour || options.mode != WorldMode::mountainVista))
        throw std::invalid_argument("--vista-overlook requires --mountain-vista and --frames");
    if (options.ridgeView &&
        (!options.frames || options.replay || options.tour ||
         (options.mode && options.mode != WorldMode::peaceful)))
        throw std::invalid_argument("--ridge-view requires Peaceful and --frames");
    if (!options.hitRecording.empty()) {
        if ((options.mode && options.mode != WorldMode::laboratory) || options.replay || options.tour ||
            options.frames || !options.capture.empty() || !options.trace.empty())
            throw std::invalid_argument("--record-hit-lane cannot combine with another scripted mode");
        options.mode = WorldMode::laboratory;
        options.audioOff = true;
    }
    return options;
}

struct WorldPaths { std::filesystem::path assets, packs; bool development{}; };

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
        return {source, directory / "world-packs", true};
    }
    return {directory, directory / "world-packs", false};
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

void draw_focus(DrawList &ui, const WorldAim &aim, float width, float height, bool gamepadInput) {
    if (aim.pickup != PickupAvailability::none) {
        ui::ActionPrompt{}.draw(ui, {width,height}, aim.name, "Pick up", gamepadInput ? "X" : "F",
                                aim.pickup == PickupAvailability::hands_full ? "Hands full" : "");
        return;
    }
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

// Project the streaming policy's X/Z boundary as a debug overlay. The
// altitude is illustrative, and terrain cannot obscure the wire.
void draw_streaming_window(DrawList &ui, ColumnWindow window, Vec3 eye, Vec3 aim,
                           float fov, float width, float height, int prefetchRadius) {
    constexpr float columnMetres = kColumnWidth * kWorldVoxelSize;
    const float x0 = static_cast<float>(window.min.x) * columnMetres;
    const float x1 = static_cast<float>(window.max.x) * columnMetres;
    const float z0 = static_cast<float>(window.min.z) * columnMetres;
    const float z1 = static_cast<float>(window.max.z) * columnMetres;
    const auto right = normalized(cross(Vec3{0.F, 1.F, 0.F}, aim));
    if (right == Vec3{} || height <= 0.F || width <= 0.F) return;
    const auto up = cross(aim, right);
    const auto focal = .5F * height / std::tan(fov * .00872664626F);
    const auto radius = (static_cast<float>(prefetchRadius) + .5F) * columnMetres;
    const float y = eye.y + radius * .28F;
    const auto view = [&](Vec3 p) {
        const auto d = p - eye;
        return Vec3{dot(right, d), dot(up, d), dot(aim, d)};
    };
    const auto screen = [&](Vec3 v) {
        return Vec3{.5F * width + focal * v.x / v.z,
                    .5F * height - focal * v.y / v.z, 0};
    };
    const auto segment = [&](Vec3 a, Vec3 b, float stroke, Color ink) {
        a = view(a);
        b = view(b);
        constexpr float nearDepth = .25F;
        if (a.z < nearDepth && b.z < nearDepth) return;
        if (a.z < nearDepth) a = lerp(a, b, (nearDepth - a.z) / (b.z - a.z));
        if (b.z < nearDepth) b = lerp(b, a, (nearDepth - b.z) / (a.z - b.z));
        a = screen(a);
        b = screen(b);
        const auto delta = b - a;
        float first = 0.F, last = 1.F;
        const auto clip = [&](float slope, float distance) {
            if (slope == 0.F) return distance >= 0.F;
            const auto t = distance / slope;
            if (slope < 0.F) first = std::max(first, t);
            else last = std::min(last, t);
            return first <= last;
        };
        if (!clip(-delta.x, a.x) || !clip(delta.x, width - a.x) ||
            !clip(-delta.y, a.y) || !clip(delta.y, height - a.y)) return;
        const auto p = a + delta * first, q = a + delta * last;
        const auto offset = normalized(Vec3{-delta.y, delta.x, 0}) * stroke;
        for (const auto point : {p - offset, q - offset, q + offset,
                                 p - offset, q + offset, p + offset})
            ui.vertices.push_back({point, {}, ink});
    };
    constexpr Color edge{.25F, .90F, 1.F, .88F}, tick{.70F, .97F, 1.F, .95F};
    for (const float x : {x0, x1}) segment({x,y,z0}, {x,y,z1}, 1.15F, edge);
    for (const float z : {z0, z1}) segment({x0,y,z}, {x1,y,z}, 1.15F, edge);
    for (float x = x0; x <= x1; x += columnMetres)
        for (const float z : {z0, z1}) segment({x,y-3.F,z}, {x,y+3.F,z}, .8F, tick);
    for (float z = z0 + columnMetres; z < z1; z += columnMetres)
        for (const float x : {x0, x1}) segment({x,y-3.F,z}, {x,y+3.F,z}, .8F, tick);
}

class FrameHistory {
  public:
    void add(float ms) {
        graph_[next_] = ms;
        next_ = (next_ + 1) % graph_.size();
    }
    void draw(DrawList &ui, float x, float y, float width) const {
        constexpr float height = 38.F, scale = .7F;
        ui.rect(x, y + height - 16.7F * scale, width, 1, {.56F, .59F, .64F, .6F});
        const auto stride = width / static_cast<float>(graph_.size());
        for (std::size_t i = 0; i < graph_.size(); ++i) {
            const auto ms = graph_[(next_ + i) % graph_.size()];
            const auto h = std::min(ms * scale, height);
            if (h > 0)
                ui.rect(x + static_cast<float>(i) * stride, y + height - h, stride * .65F, h,
                        ms <= 16.7F ? Color{.55F, .79F, .98F, .95F} : Color{.99F, .65F, .38F, 1});
        }
    }

  private:
    std::array<float, 120> graph_{};
    std::size_t next_{};
};

void draw_diagnostic(DrawList &ui, const Renderer &renderer, const WorldPlay &play,
                     const ColumnRuntimeStats &stats, const FrameHistory &history,
                     const app::TraceFrameTiming &last, float ms,
                     const ColumnRuntimeConfig &tuning, int drawDistance, std::size_t farPatches,
                     bool windowVisible, bool recording, bool mounted, const std::string &display) {
    constexpr float left = 12.F, top = 45.F, gap = 8.F, pad = 12.F;
    constexpr Color body{.87F, .90F, .94F, 1.F}, accent{.65F, .86F, 1.F, 1.F};
    const auto w = static_cast<float>(renderer.width());
    const auto h = static_cast<float>(renderer.height());
    const bool columns = w >= 760.F || h < 620.F;
    const float cardW = std::max(80.F, std::min(330.F, columns ? (w - 2 * left - gap) * .5F : w - 2 * left));
    const float right = columns ? left + cardW + gap : left;
    const float letter = std::min(1.24F, cardW / 252.F);
    const auto card = [&](float x, float y, float height, std::string_view title) {
        app::hud_card(ui, x, y, cardW, height);
        ui.text(x + pad, y + 10.F, std::string(title), 1.36F * letter, accent);
    };
    const auto line = [&](float x, float y, const std::string &value) {
        if (value.empty()) return;
        const auto natural = ui.text_width(value, letter);
        const auto scale = natural > cardW - 2 * pad ? letter * (cardW - 2 * pad) / natural : letter;
        ui.text(x + pad, y, value, scale, body);
    };
    char msg[420]{};
    card(left, top, 102.F, "FRAME  /  LAST COMPLETED");
    std::snprintf(msg, sizeof(msg), "Loop %.1f ms   |   Work %.1f ms", double(ms), last.frame_work_ms);
    line(left, top + 30, msg);
    std::snprintf(msg, sizeof(msg), "Terrain pump %.2f   |   LOD %.2f ms", last.pump_ms, last.distant_lod_ms);
    line(left, top + 47, msg);
    history.draw(ui, left + pad, top + 57, cardW - 2 * pad);

    const auto streamY = top + 102.F + gap;
    card(left, streamY, 126.F, "TERRAIN STREAMING");
    std::snprintf(msg, sizeof(msg), "%zu resident   |   %zu / %zu jobs",
                  stats.resident_columns, stats.pending_jobs, tuning.pending_columns);
    line(left, streamY + 30, msg);
    std::snprintf(msg, sizeof(msg), "CPU %.0f MiB   |   GPU %.0f MiB",
                  app::hud_mib(stats.resident_bytes), app::hud_mib(stats.gpu_bytes));
    line(left, streamY + 47, msg);
    std::snprintf(msg, sizeof(msg), "%zu loaded   |   %zu retired   |   %zu stalls",
                  stats.loaded_columns, stats.retired_columns, stats.collision_stalls);
    line(left, streamY + 64, msg);
    std::snprintf(msg, sizeof(msg), "%d columns radius   |   %zu workers", tuning.radii.prefetch, tuning.workers);
    line(left, streamY + 81, msg);
    line(left, streamY + 101, windowVisible ? "F4  Sky window: ON" : "F4  Sky window: OFF");

    const auto renderY = columns ? top : streamY + 126.F + gap;
    card(right, renderY, 120.F, "RENDERER  /  CPU TIMINGS");
    std::snprintf(msg, sizeof(msg), "%s   |   %dx MSAA   |   %d m", renderer.driver(),
                  renderer.antialias_samples(), drawDistance);
    line(right, renderY + 30, msg);
    std::snprintf(msg, sizeof(msg), "Draw %.2f   |   Swap wait %.2f ms",
                  last.draw_ms, last.render.swapchain_wait_ms);
    line(right, renderY + 47, msg);
    std::snprintf(msg, sizeof(msg), "Upload %.2f   |   Submit %.2f ms",
                  last.render.terrain_upload_ms, last.render.submit_ms);
    line(right, renderY + 64, msg);
    std::snprintf(msg, sizeof(msg), "%zu distant patches   |   F6 trace: %s",
                  farPatches, recording ? "REC" : "OFF");
    line(right, renderY + 81, msg);

    line(right, renderY + 98, display.empty() ? "" : "Display  " + display);
    const auto worldY = renderY + 120.F + gap;
    const auto lever = app::hud_lever_state(play);
    const auto lane = app::hud_hit_lane(play);
    const bool garden = play.definition().has_garden();
    const auto worldH = 90.F + (lever.empty() ? 0.F : 16.F) + (lane.empty() ? 0.F : 30.F)
                        + (garden ? 54.F : 0.F);
    card(right, worldY, worldH, "WORLD  /  SIMULATION");
    std::snprintf(msg, sizeof(msg), "Tick %llu   |   Terrain revision %llu",
                  static_cast<unsigned long long>(play.time()),
                  static_cast<unsigned long long>(play.terrain().terrain_revision()));
    line(right, worldY + 30, msg);
    line(right, worldY + 47, mounted ? "Mounted" : (play.grounded() ? "Grounded" : "Airborne"));
    line(right, worldY + 64, app::hud_gameplay_event(play));
    float row = worldY + 81;
    if (!lever.empty()) { line(right, row, lever); row += 16.F; }
    if (!lane.empty()) { line(right, row, lane); row += 30.F; }
    if (garden) {
        line(right, row, app::hud_garden(play));
        line(right, row + 34.F, app::hud_growth_rule());
    }
}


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
    auto config = birch_demo::demo_streaming_config(mode);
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
    // Vista is the foliage stress world. These are ceilings, not reservations;
    // size them for the retained area, not just the first neighborhood.
    constexpr std::array<std::size_t, 3> vistaGpuMiB{768, 1792, 3840};
    config.gpu_bytes = (mode == WorldMode::mountainVista ? vistaGpuMiB[preset] : gpuMiB[preset]) * MiB;
    config.upload_bytes = uploadMiB[preset] * MiB;
    return config;
}

enum class SessionResult { closed, returnToPicker, replayIncomplete, saveFailed };

struct TravelSession {
    std::uint32_t layer;
    std::string_view destination;
    bool travelRequested{};
    std::string_view failure;
    bool seedTestKit{};
    std::optional<std::size_t> arrivalSlot{};
    bool seedPlayKit{};
};

struct StandaloneSession {
    struct Shot { Vec3 feet; float yaw, pitch; std::optional<unsigned> solarHour; };
    std::string_view title, version;
    birch_demo::DangerousItems::Placements starterItems;
    float spawnYaw, spawnPitch;
    std::function<std::optional<LightingVolume>(Vec3, std::optional<PointLight>)> lighting;
    std::optional<Shot> shot;
    std::function<AtmosphereLighting(float)> atmosphere;
    std::function<void(WorldPlay &, birch_demo::DangerousEncounters &, const WorldCalendar &, bool)> encounters;
    std::function<birch::ui::ExperienceBarView(float)> experience;
    std::function<void(WorldPlay &, const birch_demo::DangerousEncounters &,
                       const EntityHitConfirmed &, GameplayRules::Commands &)> combatExperience;
    std::function<bool(float)> saveExperience{};
    std::optional<SlideConfig> groundSlide{};
#ifdef BIRCH_CAVERN_VERSION
    std::optional<dangerous_cavern::Discipline> discipline{};
    std::shared_ptr<dangerous_cavern::ShieldRollStream> shieldRolls{
        std::make_shared<dangerous_cavern::ShieldRollStream>()};
    bool dungeon{};
    bool dungeonTest{};
    bool openingStudy{};
    bool cavernDescent{};
    dangerous_cavern::Soundtrack *soundtrack{};
#endif
};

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


app::WorldSessionTask<SessionResult> run_world_session(const Options &options, Renderer &renderer,
                                const std::filesystem::path &shaders, const std::filesystem::path &assets,
                                WorldMode mode,
                                app::PreferencesStore &preferences, app::WorldGamepad &gamepad,
                                const PlayerContent &content, AudioMixer *audio, std::uint64_t session,
                                WorldMount mount, bool hazardous, bool dangerous, bool tideglass = false,
                                const StandaloneSession *standalone = nullptr, TravelSession *travel = nullptr) {
    const bool capturePause = !options.captureMenu.empty();
    const bool capturePond = !options.capturePond.empty();
    const bool captureResident = !options.captureResident.empty();
    const bool captureLab = !options.captureLab.empty();
    const bool captureScene = capturePond || captureResident || captureLab;
    bool pendingLabShot = captureLab;
    const bool recordHazard = !options.hazardRecording.empty();
    const bool runHazardRoute = recordHazard || options.hazardBenchmark;
    const bool recordDanger = !options.dangerRecording.empty();
    const bool scripted = options.replay || options.tour || !options.hitRecording.empty() || runHazardRoute || recordDanger;
    const bool demoAuthored = hazardous;
    const std::string title(standalone ? standalone->title : tideglass ? "Tideglass Atoll" :
                            dangerous ? "Dangerous Realm" :
                            hazardous ? "Hazardous Realm" : app::mode_name(mode));
    const auto statusTitle = standalone
        ? title + " " + std::string(standalone->version)
        : app::status_title(title, BIRCH_HUD_VERSION);
    if (auto *window = renderer.window()) {
        const auto caption = standalone ? statusTitle : "Birch " BIRCH_VERSION " - " + title;
        SDL_SetWindowTitle(window, caption.c_str());
    }
    if (travel)
        app::draw_instance_loading(renderer, travel->destination);
    else
        app::draw_loading(renderer, title, "Preparing terrain");
    const auto distantLod = options.distantLod.value_or(DistantLod::fine);
    TerrainVisuals visuals(renderer, distantLod);
    const auto quality = preferences.current.quality;
    const auto workerChoice = preferences.current.workerChoice;
    auto tuning = terrain_config(mode, quality);
    constexpr std::size_t MiB = 1024U * 1024U;
    if (demoAuthored)
        tuning.column_bytes = birch_demo::kHazardousColumnWorkerBytes;
    // Cave columns hold both the indexed mesh and the expanded draw stream
    // during staging. Budget for both without changing the other worlds.
    if (dangerous || standalone)
        tuning.column_bytes = 48U * MiB;
    if (options.detailRadius) {
        tuning.radii.prefetch = *options.detailRadius;
        tuning.radii.retain = *options.detailRadius + 1;
        if (*options.detailRadius > 2) {
            tuning.resident_bytes = 2048 * MiB;
            const auto overrideGpuBytes = std::size_t{1536} * MiB;
            tuning.gpu_bytes = mode == WorldMode::mountainVista
                ? std::max(tuning.gpu_bytes, overrideGpuBytes) : overrideGpuBytes;
        }
    }
    if (workerChoice) {
        tuning.workers = workerChoice;
        tuning.pending_columns = 2 * tuning.workers;
    }
    if (options.uploadMiB)
        tuning.upload_bytes = static_cast<std::size_t>(*options.uploadMiB) * MiB;
    tuning.spawn_visual_radius = tuning.radii.prefetch;
    // The standalone game opts in with its own tuning. Other Birch Demo
    // worlds and mounts keep their original inputs and collision shape.
    const auto slide = standalone ? standalone->groundSlide : std::nullopt;
    WorldPlay play(std::move(mount.definition), &visuals, tuning, content, mount.playableWindow, slide);
#ifdef BIRCH_CAVERN_VERSION
    if (standalone) (void)dangerous_cavern::sync_level_health(play,content.health);
#endif
    std::optional<birch_demo::VistaZipline> vistaZipline;
    if (!hazardous && !dangerous && !tideglass && mode == WorldMode::mountainVista)
        vistaZipline.emplace(play);
    std::optional<birch_demo::VistaPlane> vistaPlane;
    app::VistaPlanePresentation planeArt;
    app::VistaPlanePilot planePilot;
    birch_demo::VistaPlane::Input flightInput;
    if (vistaZipline)
        vistaPlane.emplace(play);
    std::optional<birch_demo::TideglassAtollPlay> tideglassPlay;
    app::TideglassGliderPresentation gliderArt;
    if (tideglass)
        tideglassPlay.emplace(play);
    std::optional<birch_demo::DangerousEncounters> encounters;
    std::optional<birch_demo::DangerousItems> dangerousItems;
    if (standalone)
        encounters.emplace(play, std::span<const Vec3>{});
    else if (dangerous)
        encounters.emplace(play);
#ifdef BIRCH_CAVERN_VERSION
    std::optional<dangerous_cavern::DungeonEncounters> dungeonEncounters;
    std::optional<dangerous_cavern::TrainingGround> daytimeTraining;
    std::optional<dangerous_cavern::WoodTroll> woodTroll;
    std::vector<HitBox> overworldTargets;
    dangerous_cavern::IncomingHit incomingHit;
    const bool captureDamage=options.cavernPreview=="damage-feedback";
    bool damageCaptured=false;
    std::optional<GrowthTick> lastHurtSound;
    if (standalone)
        play.on_hit_confirmed([&](const EntityRegistry &entities,const EntityHitConfirmed &hit,
                                  GameplayRules::Commands &) {
            const auto now=play.time();
            if (incomingHit.record(entities,hit,play.player_handle(),now) &&
                (!lastHurtSound || now-*lastHurtSound>=12U)) {
                lastHurtSound=now;
                dangerous_cavern::play_encounter_sound(play,play.eye(),dangerous_cavern::EncounterSound::hurt);
            }
        });
    if (standalone && !standalone->dungeon) {
        daytimeTraining.emplace();
        woodTroll.emplace();
    }
#endif
    if (standalone && standalone->combatExperience)
        play.on_hit_confirmed([&](const EntityRegistry &, const EntityHitConfirmed &hit,
                                  GameplayRules::Commands &out) {
#ifdef BIRCH_CAVERN_VERSION
            const bool training=daytimeTraining && daytimeTraining->owns(hit.target);
            const bool troll=woodTroll && woodTroll->owns(hit.target);
            const bool eligible=training || troll || (dungeonEncounters ? !dungeonEncounters->name(hit.target).empty() :
                                                                        !encounters->name(hit.target).empty());
            dangerous_cavern::queue_combat_experience(play,eligible,hit,out);
            if (training && dangerous_cavern::player_attack_damage(play,hit))
                out.emplace_back([&daytimeTraining,target=hit.target](EntityRegistry &) {
                    daytimeTraining->alert(target);
                });
            if (troll && dangerous_cavern::player_attack_damage(play,hit))
                out.emplace_back([&woodTroll,target=hit.target](EntityRegistry &) {
                    woodTroll->alert(target);
                });
#else
            standalone->combatExperience(play,*encounters,hit,out);
#endif
        });
    const auto itemTargets = [&] {
#ifdef BIRCH_CAVERN_VERSION
        if (dungeonEncounters) return dungeonEncounters->hit_boxes(play);
        const auto training=daytimeTraining ? daytimeTraining->hit_box(play) : std::nullopt;
        const auto troll=woodTroll ? woodTroll->hit_box(play) : std::nullopt;
        if (training || troll) {
            const auto others=encounters->hit_boxes(play);
            overworldTargets.assign(others.begin(),others.end());
            if (training) overworldTargets.push_back(*training);
            if (troll) overworldTargets.push_back(*troll);
            return std::span<const HitBox>{overworldTargets};
        }
#endif
        return encounters->hit_boxes(play);
    };
    const auto encounterName = [&](EntityHandle handle) {
#ifdef BIRCH_CAVERN_VERSION
        if (dungeonEncounters) return dungeonEncounters->name(handle);
        if (daytimeTraining && daytimeTraining->owns(handle)) return daytimeTraining->name;
        if (woodTroll && woodTroll->owns(handle)) return dangerous_cavern::WoodTroll::name;
#endif
        return encounters->name(handle);
    };
    const auto encounterLight = [&](Vec3 eye, float alpha) {
#ifdef BIRCH_CAVERN_VERSION
        if (dungeonEncounters) return dungeonEncounters->cast_light(play,eye,alpha);
#endif
        return encounters->cast_light(play,eye,alpha);
    };
    DangerousItems::ModifyAttack modifyAttack;
#ifdef BIRCH_CAVERN_VERSION
    std::optional<dangerous_cavern::DisciplineActions> disciplineActions;
    AnimationPlayback powerStrikeBlade{24.0}, shieldLift{18.0};
    dangerous_cavern::WandImpacts wandImpacts;
    std::optional<dangerous_cavern::StarterShield> starterShield;
    if (standalone)
        starterShield.emplace(play,!standalone->dungeon && !standalone->dungeonTest,
            standalone->discipline == dangerous_cavern::Discipline::melee ?
                std::optional{dangerous_cavern::discipline_spec(dangerous_cavern::Discipline::melee).resource} :
                std::nullopt,standalone->shieldRolls);
    if (standalone && standalone->discipline) {
        disciplineActions.emplace(play, *standalone->discipline);
        modifyAttack = [&](DangerousItem kind) {
            return dangerous_cavern::scale_weapon_attack(play,kind,disciplineActions->next_attack(kind));
        };
    }
#endif
#ifdef BIRCH_CAVERN_VERSION
    std::optional<dangerous_cavern::DungeonInteractions> dungeonRuntime;
    std::optional<dangerous_cavern::descent::DescentInteractions> descentRuntime;
    if (standalone) {
        using namespace dangerous_cavern;
        dangerousItems.emplace(play, standalone->starterItems, itemTargets, std::move(modifyAttack),
                               true, dungeonWeaponVariants, false,
                               [&wandImpacts](const PointHit &hit, Vec3 dir, Color color, GrowthTick tick) {
                                   wandImpacts.observe(hit, dir, color, tick);
                               },disciplineActions ? disciplineActions->wand_mana_cost() : std::nullopt);
        if (!standalone->dungeon && !standalone->dungeonTest)
            place_starter_supplies(play, standalone->starterItems);
        const auto avoided=[&disciplineActions] {
            if (disciplineActions)
                disciplineActions->on_attack_avoided();
        };
        encounters->set_attack_avoided(avoided);
        encounters->set_attack_tell([](WorldPlay &world,Vec3 position,bool caster) {
            dangerous_cavern::play_encounter_sound(world,position,caster
                ?dangerous_cavern::EncounterSound::shade:dangerous_cavern::EncounterSound::heavy);
        });
        if (daytimeTraining)
            daytimeTraining->set_attack_avoided(avoided);
        if (woodTroll)
            woodTroll->set_attack_avoided(avoided);
        encounters->set_action_inhibited(frozen);
        if (standalone->dungeonTest && disciplineActions)
            install_dev_ability_items(play, *disciplineActions);
        if (standalone->dungeon && !standalone->openingStudy) {
            // Legacy pack is retained for historical capture routes.
            const auto seed = (std::uint64_t{std::random_device{}()} << 32U) ^ std::random_device{}();
            if (standalone->cavernDescent) {
                dungeonEncounters.emplace(play,*encounters,descent::encounterLayout,avoided);
                encounters->set_action_inhibited([&dungeonEncounters](const WorldPlay &world, EntityHandle id) {
                    return dangerous_cavern::frozen(world,id) ||
                           (dungeonEncounters && dungeonEncounters->outside_guard_room(world,id));
                });
                descentRuntime.emplace(play,*dungeonEncounters,seed,[travel]{ travel->travelRequested=true; });
            } else {
                dungeonEncounters.emplace(play,*encounters,avoided);
                dungeonRuntime.emplace(play,*dungeonEncounters,seed,[travel]{ travel->travelRequested=true; });
            }
        } else if (travel && !standalone->openingStudy) {
            const auto door = cave_waypoints().back() + Vec3{0.F,1.23F,0.F};
            const Vec3 half{.32F,.31F,.32F};
            if (!play.add_interaction_prop({"Enter the cavern", {door-half,door+half},
                {.35F,.29F,.20F,1.F},{}}, [&play,travel](EntityHandle actor) {
                    if (actor == play.player_handle()) travel->travelRequested=true;
                }))
                throw std::logic_error("Missing Dangerous Cavern entrance");
        }
    } else
#endif
    if (encounters)
        dangerousItems.emplace(play, play.definition().spawn() + Vec3{0.F, .48F, 1.85F}, itemTargets);
    std::optional<birch_demo::lab_night_shade::Exhibit> nightShade;
    if (!demoAuthored && mode == WorldMode::laboratory)
        nightShade.emplace(play, load_gaze_behavior(assets / "games/birch_demo/night_shade_behavior.lua"));
    if (!demoAuthored && mode == WorldMode::laboratory && !birch_demo::lab_burst::install(play))
        throw std::logic_error("Invalid Laboratory explosion chamber");
    if (demoAuthored &&
        !birch_demo::place_flashlight(play, birch_demo::hazardous_flashlight_pickup(play.definition().spawn())))
        throw std::logic_error("Invalid Hazardous Realm flashlight pickup");
    if (!demoAuthored && mode == WorldMode::laboratory &&
        !birch_demo::place_flashlight(play, birch_demo::labFlashlightPickup, birch_demo::labFlashlightId))
        throw std::logic_error("Invalid Laboratory flashlight pickup");
    std::optional<birch_demo::BerryObjective> berryObjective;
    if (demoAuthored)
        berryObjective.emplace(play);
    else if (mode == WorldMode::laboratory)
        (void)birch_demo::LabObjective(play); // Registers a session-owned command handler.
    const auto fixedSolarHour = play.definition().fixed_solar_hour();
    birch_demo::HazardRules hazardRules;
    birch_demo::HazardWalkthrough hazardWalk;
    birch_demo::HazardTextureTour textureTour;
    unsigned hazardFrames = 0, dangerFrames = 0;
    birch_demo::DangerousWalkthrough dangerWalk{recordDanger && SDL_getenv("BIRCH_CAPTURE_PAGE_QA") != nullptr};
    std::optional<birch_demo::HazardSoundscape> hazardSound;
    if (demoAuthored)
        hazardSound.emplace(play.definition());
    const auto &recordingPath = recordDanger ? options.dangerRecording : options.hazardRecording;
    if ((recordHazard || recordDanger) && !std::filesystem::create_directory(recordingPath))
        throw std::invalid_argument("Walkthrough needs a new directory");
    std::optional<app::WalkthroughAudio> walkthroughAudio;
    if ((recordHazard || recordDanger) && audio)
        walkthroughAudio.emplace(recordingPath / "walkthrough.wav");
    const TerrainViews terrainViews{play.definition()};
    const auto presentation = play.definition().terrain_presentation();
    const auto sampleMap = [&](app::WorldMap &map) {
        const auto bounds = mode == WorldMode::mini ? scene_bounds(true) : terrainViews.bounds();
        map.refresh_background(terrainViews, bounds, play.position(), presentation.mapCells,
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
    app::WorldConsole console;
    WorldClock worldClock;
    const auto syncStandAlone = [&] {
        if (standalone && standalone->encounters && play.ready())
            standalone->encounters(play, *encounters, worldClock.calendar(play.time()), settings.dayNight);
#ifdef BIRCH_CAVERN_VERSION
        if (daytimeTraining && play.ready())
            daytimeTraining->synchronize(play,worldClock.calendar(play.time()),settings.dayNight);
        if (woodTroll && play.ready())
            woodTroll->synchronize(play,worldClock.calendar(play.time()),settings.dayNight);
#endif
    };
    bool running = true, paused = capturePause, diagnostics = options.diagnostics, jump = false,
         use = false, slidePressed = false, returnToPicker = false;
    std::optional<ItemUseRequest> useHeld;
    std::optional<AbilityRequest> useAbility;
#ifdef BIRCH_CAVERN_VERSION
    std::optional<ItemUseRequest> devItem;
#endif
    app::HeldPrimaryClick heldClick;
#ifdef BIRCH_CAVERN_VERSION
    AnimationPlayback rangerAim{24.0};
#endif
    std::optional<ItemUseRequest> releaseHeld;
    const auto cancelHeld = [&] {
        heldClick.clear();
        releaseHeld.reset();
        if (useHeld && useHeld->phase == ItemInputPhase::press)
            useHeld.reset();
        play.cancel_item_release();
    };
    std::optional<TerrainToolRequest> useTool;
    birch::ui::ActionBar actionBar;
    const auto primaryMouse = [&]() -> Uint8 {
#ifdef BIRCH_CAVERN_VERSION
        if (settings.cavernWarriorLeftHanded && disciplineActions && dangerousItems &&
            disciplineActions->discipline() == dangerous_cavern::Discipline::melee &&
            dangerousItems->slot_kind(actionBar.selected_slot()) == DangerousItem::sword)
            return SDL_BUTTON_RIGHT;
#endif
        return SDL_BUTTON_LEFT;
    };
    const auto selectArrivalItem = [&] {
        if (travel && travel->arrivalSlot) {
            actionBar.move_selection(static_cast<int>(*travel->arrivalSlot) -
                                     static_cast<int>(actionBar.selected_slot()));
            travel->arrivalSlot.reset();
        }
    };
    const auto worldSlots = [&] {
        auto slots = app::world_action_slots(play);
        if (dangerousItems) {
            for (std::size_t slot = 0; slot < slots.size(); ++slot) {
                const auto kind = dangerousItems->slot_kind(slot);
                if (kind && dangerousItems->request_for_slot(play, slot)) {
                    slots[slot].name = dangerousItems->slot_name(slot);
                    // Selecting a held item must not drink it or spend an attack.
                    slots[slot].action.reset();
                }
            }
        }
        if (tideglassPlay && tideglassPlay->owns_torch(play)) {
            slots[birch_demo::kTideglassTorchSlot].name = birch_demo::kSunstoneTorchName;
            slots[birch_demo::kTideglassTorchSlot].action.reset();
        }
        return slots;
    };
    const auto activateAction = [&](birch::ui::ActivateAction action, Vec3 aim) {
        useHeld = app::item_request(action);
        useHeld->aim = aim;
    };
    constexpr float actionBarBottom = 48.F;
    bool barPointer = false;
    const auto playerUi = app::world_ui_visibility(mode);
    auto playerPanel = app::PlayerPanel::closed;
    app::WorldMap playerMap;
    const auto closeConsole = [&] {
        console.open = false;
        console.clear_input();
        if (renderer.window())
            SDL_StopTextInput(renderer.window());
    };
    if (!scripted && !options.frames && !capturePause && !captureScene)
        SDL_SetWindowRelativeMouseMode(renderer.window(), true);
    float yaw = dangerous ? 0.F : .45F, pitch = dangerous ? .065F : .10F, fps = 60;
    const auto cameraAim = [&] {
        const auto cosPitch = std::cos(pitch);
        return Vec3{std::sin(yaw) * cosPitch, -std::sin(pitch), std::cos(yaw) * cosPitch};
    };
    if (mode == WorldMode::laboratory || dangerous) {
        yaw = pitch = 0.F;
    }
    if (standalone) {
        yaw = standalone->spawnYaw;
        pitch = standalone->spawnPitch;
        if (const auto &shot = standalone->shot) {
            play.teleport(shot->feet);
            yaw = shot->yaw;
            pitch = shot->pitch;
            if (shot->solarHour)
                (void)worldClock.set_hour(play.time(), *shot->solarHour);
        }
    }
    if (tideglass) {
        // Face northeast from Harbor Pier across the turquoise lagoon toward the Sea Arch & Lighthouse.
        yaw = 2.42F;
        pitch = -0.08F;
        if (options.tideglassShot == "overlook") {
            play.teleport(Vec3{78.F, 26.2F, 186.F} * kWorldVoxelSize);
            const Vec3 target = birch_demo::kTideglassBeacons[0].world_position() + Vec3{4.F, 2.F, -5.F};
            const Vec3 view = target - play.eye();
            yaw = std::atan2(view.x, view.z);
            pitch = -std::atan2(view.y, std::hypot(view.x, view.z));
        } else if (options.tideglassShot == "grotto") {
            play.teleport(Vec3{67.F, 25.2F, 76.F} * kWorldVoxelSize);
            const Vec3 target = Vec3{static_cast<float>(birch_demo::kTideglassRuneCell.x) + .5F,
                                     static_cast<float>(birch_demo::kTideglassRuneCell.y) + 3.2F,
                                     static_cast<float>(birch_demo::kTideglassRuneCell.z) + .8F} * kWorldVoxelSize;
            const Vec3 view = target - play.eye();
            yaw = std::atan2(view.x, view.z);
            pitch = -std::atan2(view.y, std::hypot(view.x, view.z));
        } else if (options.tideglassShot == "glider") {
            play.teleport(Vec3{179.5F, 55.2F, 84.5F} * kWorldVoxelSize);
            const Vec3 target = tideglassPlay->glider().pose().position - Vec3{1.5F, 0.2F, -1.5F};
            const Vec3 view = target - play.eye();
            yaw = std::atan2(view.x, view.z);
            pitch = -std::atan2(view.y, std::hypot(view.x, view.z));
        }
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
        } else if (options.capturePond.starts_with("creek")) {
            feet = play.definition().spawn();
            const auto spring = app::road_feet(play.definition().liquid_source()->cell);
            captureEye = spring + Vec3{-2.6F, 4.5F, 4.F};
            const auto view = spring + Vec3{-6.F, -2.F, 12.F} - *captureEye;
            yaw = std::atan2(view.x, view.z);
            pitch = -std::atan2(view.y, std::hypot(view.x, view.z));
            // Matched cameras expose the moving flecks rather than camera motion.
            captureTick = (options.capturePond == "creek-night" || options.capturePond == "creek-console")
                ? 14 * kWorldTicksPerHour
                : options.capturePond == "creek-later" ? 1884 : 1800;
        } else if (options.capturePond == "loon-dive") {
            captureTick = 615;
        }
        play.teleport(feet);
    } else if (captureResident) {
        captureTick = 0;
    }
    if (!options.hitRecording.empty()) {
        if (!std::filesystem::create_directory(options.hitRecording))
            throw std::invalid_argument("--record-hit-lane needs a new output directory");
        play.teleport(kLaboratoryHitLane.viewer);
        const Vec3 view{-1.F, -.10F, -.28F};
        yaw = std::atan2(view.x, view.z);
        pitch = -std::atan2(view.y, std::hypot(view.x, view.z));
    }
    unsigned hitFrames = 0;
    double accumulator = 0;
    birch_demo::AnimationPresentation animations;
    app::CombatNumbers combatNumbers;
    DrawList flashlightScratch, behindTransparentTerrain;
    CloudLayer cloudLayer;
    std::vector<DrawVertex> cloudVertices;
    float cycleWeight = fixedSolarHour || settings.dayNight ? 1.F : 0.F;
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
    bool showStreamingWindow = options.streamingWindow;
    app::TraceFrameTiming lastTiming{};
    double previousPaceMs{};
    bool lastInputGamepad{};
    int vistaFlightState{};
    std::uint64_t vistaTakeoffTick{};
    unsigned vistaAirborneTicks{};
    const auto traceMs = [](Clock::time_point start) {
        return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
    };
    bool firstTravelReady = true;
    while (running) {
        const auto traceFrameStart = (trace.active() || diagnostics) ? Clock::now() : Clock::time_point{};
        auto phaseStart = traceFrameStart;
        app::TraceFrameTiming frameTiming{};
        const auto beforeSettings = preferences.current;
        bool settingsInput = false;
        bool traceMarker = false;
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            ++frameTiming.events;
            if (event.type == SDL_EVENT_QUIT)
                running = false;
            if (scripted || captureLab || options.vistaFlightBenchmark)
                continue;
            if (event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN ||
                (event.type == SDL_EVENT_GAMEPAD_AXIS_MOTION && std::abs(int(event.gaxis.value)) > 14000))
                lastInputGamepad = true;
            else if (event.type == SDL_EVENT_KEY_DOWN || event.type == SDL_EVENT_MOUSE_BUTTON_DOWN ||
                     (event.type == SDL_EVENT_MOUSE_MOTION &&
                      std::abs(event.motion.xrel) + std::abs(event.motion.yrel) > 4.F))
                lastInputGamepad = false;
            gamepad.translate(event, console.open || paused || playerPanel != app::PlayerPanel::closed);
            const bool keyDown = event.type == SDL_EVENT_KEY_DOWN;
            const bool toggleConsole = keyDown && !event.key.repeat &&
                                       event.key.scancode == SDL_SCANCODE_GRAVE;
            if (console.open && event.type != SDL_EVENT_WINDOW_FOCUS_LOST) {
                if (toggleConsole || (keyDown && !event.key.repeat &&
                                      event.key.scancode == SDL_SCANCODE_ESCAPE)) {
                    closeConsole();
                    SDL_SetWindowRelativeMouseMode(renderer.window(), true);
                } else if (keyDown && (event.key.scancode == SDL_SCANCODE_RETURN ||
                                       event.key.scancode == SDL_SCANCODE_KP_ENTER)) {
                    if (!event.key.repeat)
                        console.submit(worldClock, play.time(), fixedSolarHour.has_value());
                } else if (keyDown && event.key.scancode == SDL_SCANCODE_BACKSPACE) {
                    console.backspace();
                } else if (event.type == SDL_EVENT_TEXT_INPUT) {
                    console.type(event.text.text);
                }
                continue;
            }
            if (toggleConsole && !paused && playerPanel == app::PlayerPanel::closed && play.ready()) {
                cancelHeld();
                barPointer = false;
                jump = use = false;
                useHeld.reset();
                useAbility.reset();
                useTool.reset();
                if (SDL_StartTextInput(renderer.window())) {
                    console.open = true;
                    SDL_SetWindowRelativeMouseMode(renderer.window(), false);
                }
                continue;
            }
            settingsInput |= event.type == SDL_EVENT_KEY_DOWN ||
                             event.type == SDL_EVENT_MOUSE_BUTTON_DOWN;
            if (event.type == SDL_EVENT_MOUSE_BUTTON_UP && event.button.button == primaryMouse()) {
                if (auto released = heldClick.release(cameraAim()))
                    releaseHeld = released;
            }
            if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST && !options.frames) {
                if (console.open)
                    closeConsole();
                cancelHeld();
                paused = true;
                playerPanel = app::PlayerPanel::closed;
                barPointer = false;
                jump = use = false;
                useHeld.reset();
                useAbility.reset();
                useTool.reset();
                SDL_SetWindowRelativeMouseMode(renderer.window(), false);
            }
            if (!paused && play.ready()) {
                if (playerPanel == app::PlayerPanel::closed && (playerUi.actionBar || playerUi.map || playerUi.bag) &&
                    (event.type == SDL_EVENT_KEY_DOWN || event.type == SDL_EVENT_KEY_UP) &&
                    event.key.scancode == SDL_SCANCODE_LALT && !event.key.repeat) {
                    cancelHeld();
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
                    actionBar.move_selection(wheel < 0.F ? 1 : wheel > 0.F ? -1 : 0, {}, worldSlots());
                    cancelHeld();
                    continue;
                }
                auto panelKey = SDL_SCANCODE_UNKNOWN;
                if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat)
                    panelKey = event.key.scancode;
#ifdef BIRCH_CAVERN_VERSION
                if (playerPanel == app::PlayerPanel::bag && panelKey == SDL_SCANCODE_G && starterShield &&
                    starterShield->owned(play)) {
                    (void)starterShield->toggle(play);
                    continue;
                }
#endif
                const auto next = app::player_panel_action(playerPanel, panelKey, app::bag_input_view(play), playerUi);
                auto nextPanel = next.panel;
                auto item = next.action ? std::optional{app::item_request(*next.action)} : std::nullopt;
                if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
                    if (((vistaPlane && vistaPlane->riding(play)) ||
                         (tideglassPlay && tideglassPlay->glider().riding(play))) &&
                        event.button.button == SDL_BUTTON_RIGHT)
                        continue;
                    const birch::ui::Viewport viewport{static_cast<float>(renderer.width()),
                                                         static_cast<float>(renderer.height())};
                    const auto pixel = app::drawable_pointer(renderer, event.button.x, event.button.y);
                    const bool focused = (SDL_GetWindowFlags(renderer.window()) & SDL_WINDOW_INPUT_FOCUS) != 0;
                    const bool captured = SDL_GetWindowRelativeMouseMode(renderer.window());
                    if (tideglassPlay && !paused && playerPanel == app::PlayerPanel::closed &&
                        event.button.button == SDL_BUTTON_LEFT && !barPointer && focused && captured &&
                        actionBar.selected_slot() == birch_demo::kTideglassTorchSlot &&
                        tideglassPlay->owns_torch(play)) {
                        if (auto request = tideglassPlay->primary_use(play, play.eye(), cameraAim())) {
                            request->aim = cameraAim();
                            useHeld = request;
                        }
                        continue;
                    }
#ifdef BIRCH_CAVERN_VERSION
                    if (standalone && dangerousItems && !paused && playerPanel == app::PlayerPanel::closed &&
                        !barPointer && focused && captured &&
                        (event.button.button == SDL_BUTTON_LEFT || event.button.button == SDL_BUTTON_RIGHT) &&
                        event.button.button != primaryMouse()) {
                        const auto slot = actionBar.selected_slot();
                        const auto kind = dangerousItems->slot_kind(slot);
                        if (auto request = dangerousItems->request_for_slot(play,slot); request && kind) {
                            const bool warrior = disciplineActions &&
                                disciplineActions->discipline() == dangerous_cavern::Discipline::melee;
                            if (*kind == DangerousItem::sword && starterShield && starterShield->equipped(play)) {
                                useHeld = starterShield->request(play);
                                continue;
                            }
                            if (*kind == DangerousItem::sword && warrior)
                                continue; // Warrior has only the shield on this button.
                            if (*kind == DangerousItem::wand || *kind == DangerousItem::sword) {
                                request->action = WorldItemAction::secondary;
                                request->aim = cameraAim();
                                useHeld = request;
                                continue;
                            }
                            if (*kind == DangerousItem::bow)
                                continue; // Aim is view-only; never starts or releases a cast.
                        }
                    }
#endif
                    if (dangerousItems && !paused && playerPanel == app::PlayerPanel::closed &&
                        event.button.button == (barPointer ? SDL_BUTTON_LEFT : primaryMouse())) {
                        if (barPointer) {
                            if (auto activated = actionBar.click(viewport, worldSlots(), pixel, actionBarBottom,
                                                                 {focused,false})) {
                                activateAction(*activated, cameraAim());
                                continue;
                            }
                        } else if (focused && captured) {
                            if (auto request = dangerousItems->request_for_slot(play, actionBar.selected_slot())) {
                                request->aim = cameraAim();
                                if (play.world_item_releases_primary(request->item))
                                    request->phase = ItemInputPhase::press;
                                useHeld = request;
                                heldClick.press(play, *request);
                                continue;
                            }
                        }
                    }
                    const auto click = app::player_click_action(event,
                        {playerPanel, paused, barPointer, playerUi, viewport, pixel, actionBarBottom,
                         focused, captured, cameraAim()},
                        actionBar, play);
                    nextPanel = click.panel;
                    item = click.item;
                    if (nextPanel == playerPanel) {
                        if (item) {
                            useHeld = item;
                            if (!barPointer && focused && captured && event.button.button == SDL_BUTTON_LEFT) {
                                if (item->action == WorldItemAction::primary && play.world_item_releases_primary(item->item))
                                    useHeld->phase = ItemInputPhase::press;
                                heldClick.press(play, *item);
                            }
                        }
                        use = use || click.contextualUse;
                        if (click.tool && !useTool)
                            useTool = click.tool;
                        continue;
                    }
                }
                if (nextPanel != playerPanel) {
                    cancelHeld();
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
#ifdef BIRCH_CAVERN_VERSION
                    if (standalone && standalone->dungeonTest && !event.key.repeat &&
                        (event.key.mod & SDL_KMOD_SHIFT) &&
                        event.key.scancode >= SDL_SCANCODE_1 && event.key.scancode <= SDL_SCANCODE_3) {
                        const auto index = static_cast<std::size_t>(event.key.scancode - SDL_SCANCODE_1);
                        devItem = play.world_item_request(dangerous_cavern::devAbilityIds[index]);
                        continue;
                    }
#endif
                    const auto previousSlot = actionBar.selected_slot();
                    const auto command = app::world_action_for_key(actionBar, worldSlots(),
                        event.key.scancode, {true, event.key.repeat}, playerUi);
                    if (previousSlot != actionBar.selected_slot())
                        cancelHeld();
                    if (command)
                        activateAction(*command, cameraAim());
                }
            }
            if (event.type == SDL_EVENT_MOUSE_MOTION && !paused && !barPointer &&
                playerPanel == app::PlayerPanel::closed) {
                if (vistaPlane && vistaPlane->riding(play)) {
                    const bool orbit = (event.motion.state & SDL_BUTTON_RMASK) != 0;
                    planePilot.mouse(event.motion.xrel,event.motion.yrel,vistaPlane->pose().heading,
                                     orbit,settings.invertY);
                    if (orbit)
                        planeArt.orbit_mouse(event.motion.xrel,event.motion.yrel,settings.invertY);
                } else if (tideglassPlay && tideglassPlay->glider().riding(play)) {
                    const bool orbit = (event.motion.state & SDL_BUTTON_RMASK) != 0;
                    planePilot.mouse(event.motion.xrel, event.motion.yrel,
                                     tideglassPlay->glider().pose().heading, orbit, settings.invertY);
                    if (orbit)
                        gliderArt.orbit_mouse(event.motion.xrel, event.motion.yrel, settings.invertY);
                } else {
                    yaw += event.motion.xrel * .0024F;
                    pitch = std::clamp(pitch + event.motion.yrel * (settings.invertY ? -.0024F : .0024F), -1.45F, 1.45F);
                }
            }
            const auto menuInput = paused ? app::pause_input(editor, renderer, settings, fov, event, standalone != nullptr)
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
                    cancelHeld();
                    paused = !paused;
                    barPointer = false;
                    jump = use = false;
                    useHeld.reset();
                    useAbility.reset();
                    useTool.reset();
                    SDL_SetWindowRelativeMouseMode(renderer.window(), !paused);
                    break;
                case SDL_SCANCODE_1:
                    if (paused)
                        settings.showFps = !settings.showFps;
                    break;
                case SDL_SCANCODE_C:
                    if (paused)
                        settings.showCoordinates = !settings.showCoordinates;
                    break;
                case SDL_SCANCODE_H:
                    if (paused && standalone)
                        settings.cavernWarriorLeftHanded = !settings.cavernWarriorLeftHanded;
                    break;
                case SDL_SCANCODE_T:
                    if (paused)
                        settings.showGameTime = !settings.showGameTime;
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
                case SDL_SCANCODE_LCTRL:
                case SDL_SCANCODE_RCTRL:
                    slidePressed = slide && !paused && !barPointer &&
                                   playerPanel == app::PlayerPanel::closed;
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
                case SDL_SCANCODE_F4:
                    if (diagnostics && !event.key.repeat)
                        showStreamingWindow = !showStreamingWindow;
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
#ifdef BIRCH_CAVERN_VERSION
                    if (standalone && !paused && play.player_dead()) {
                        if (play.request_player_respawn(play.definition().spawn())) {
                            yaw=standalone->spawnYaw;
                            pitch=standalone->spawnPitch;
                        }
                        break;
                    }
                    if (disciplineActions) {
                        if (!paused && play.ready() && !play.player_dead() && !barPointer &&
                            (SDL_GetWindowFlags(renderer.window()) & SDL_WINDOW_INPUT_FOCUS) != 0)
                            useAbility = disciplineActions->request();
                        break;
                    }
#endif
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
        const bool traceFrame = trace.active();
        const bool measureFrame = traceFrame || diagnostics;
        renderer.begin_frame_timing(measureFrame);
        // One shared boundary for adjacent top-level phases. They telescope
        // to frame_work_ms instead of leaving unlabelled intervals.
        const auto finishPhase = [&](double &out) {
            if (!measureFrame) return;
            const auto end = Clock::now();
            if (phaseStart != Clock::time_point{})
                out += std::chrono::duration<double, std::milli>(end - phaseStart).count();
            phaseStart = end;
        };
        finishPhase(frameTiming.events_ms);
        const auto workStart = traceFrameStart == Clock::time_point{} ? phaseStart : traceFrameStart;
        const auto startTick = play.time();
        const auto pumpTerrain = [&] {
            const auto start = measureFrame ? Clock::now() : Clock::time_point{};
            play.pump();
            if (measureFrame) {
                ++frameTiming.pumps;
                frameTiming.pump_ms += traceMs(start);
            }
        };
        pumpTerrain();
        finishPhase(frameTiming.first_pump_ms);
        if (travel && play.ready() && firstTravelReady) {
            firstTravelReady = false;
#ifdef BIRCH_CAVERN_VERSION
            if (travel->seedTestKit) {
                using namespace dangerous_cavern;
                const auto grant = [&play](std::string_view id) {
                    const auto handle = play.grant_world_item(id);
                    if (!handle) throw std::logic_error("Dungeon Test inventory could not be initialized");
                    return *handle;
                };
                for (const auto &spec : birch_demo::dangerousItemSpecs) (void)grant(spec.id);
                for (const auto id : dungeonWeaponIds) (void)grant(id);
                for (const auto id : devAbilityIds) (void)grant(id);
                (void)play.set_equipped_world_item(EquipmentSlot::off_hand,grant(StarterShield::id));
                travel->arrivalSlot = birch_demo::firstDangerousItemSlot +
                    static_cast<std::size_t>(starter_weapon(standalone->discipline.value_or(Discipline::magic)));
            } else if (standalone && standalone->openingStudy) {
                const auto torch=birch_demo::DangerousItem::torch;
                if (!play.grant_world_item(birch_demo::dangerous_item_spec(torch).id))
                    throw std::logic_error("Opening preview torch could not be granted");
                travel->arrivalSlot=birch_demo::firstDangerousItemSlot+static_cast<std::size_t>(torch);
            } else if (travel->seedPlayKit) {
                travel->arrivalSlot = dangerous_cavern::grant_starter_weapon(
                    play, standalone->discipline.value_or(dangerous_cavern::Discipline::magic));
            }
#endif
            co_yield app::SessionYield{app::SessionStop::ready, &play};
            selectArrivalItem();
            previous=Clock::now();
        }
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
            pumpTerrain();
            if (options.capturePond.starts_with("creek-console")) {
                console.open = true;
                console.type(options.capturePond == "creek-console-night" ? "time set night" : "time set day");
                console.submit(worldClock, play.time(), fixedSolarHour.has_value());
            }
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
        syncStandAlone(); // Also reconcile immediately after a console clock edit.
        const bool playing = !console.open && !paused && playerPanel == app::PlayerPanel::closed;
        if (!playing || barPointer || play.player_dead())
            slidePressed = false;
        if (!playing)
            useAbility.reset();
#ifdef BIRCH_CAVERN_VERSION
        if (disciplineActions)
            disciplineActions->reset_on_death();
#endif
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
        const bool pilotInputActive = playing && !scripted && !barPointer &&
            (SDL_GetWindowFlags(renderer.window()) & SDL_WINDOW_INPUT_FOCUS) != 0;
        const bool ascend = keys[SDL_SCANCODE_SPACE] || gamepad.held(SDL_GAMEPAD_BUTTON_SOUTH);
        const bool dive = keys[SDL_SCANCODE_C] || gamepad.held(SDL_GAMEPAD_BUTTON_EAST);
        const bool sprint = keys[SDL_SCANCODE_LSHIFT] || keys[SDL_SCANCODE_RSHIFT] ||
                            gamepad.held(SDL_GAMEPAD_BUTTON_LEFT_STICK);
        const auto beforeDangerFrame = play.time();
        finishPhase(frameTiming.setup_ms);
        if (options.vistaFlightBenchmark && play.ready()) {
            // Use the same seat, motor, stream observer, world tick, camera and
            // renderer as live flight. Only setup and input are scripted.
            const auto parked = vistaPlane->pose();
            if (vistaFlightState == 0) {
                play.teleport(parked.position + parked.right * 1.70F - Vec3{0.F, .72F, 0.F});
                vistaFlightState = 1;
            } else if (vistaFlightState == 1 && play.terrain().stats().pending_jobs == 0) {
                const auto boardingAim = normalized(parked.position + Vec3{0.F, .46F, 0.F} - play.eye());
                if (!vistaPlane->interact(play, play.eye(), boardingAim) || !vistaPlane->riding(play))
                    throw std::runtime_error("Vista trace benchmark could not board the plane");
                vistaFlightState = 2;
                vistaTakeoffTick = play.time();
                traceMarker = true;
            }
            if (vistaFlightState == 2) {
                accumulator += std::min(elapsed, .1);
                while (accumulator >= kWorldFixedStep && play.time() - vistaTakeoffTick < 1080) {
                    const auto ticks = play.time() - vistaTakeoffTick;
                    flightInput = planePilot.controls(vistaPlane->pose().heading, true, 0.F);
                    if (ticks > 520)
                        flightInput.pitch = .22F;
                    auto scope = Clock::now();
                    vistaPlane->step(play, flightInput);
                    frameTiming.mount_step_ms += traceMs(scope);
                    scope = Clock::now();
                    play.tick({});
                    frameTiming.world_tick_ms += traceMs(scope);
                    if (!vistaPlane->pose().grounded && ++vistaAirborneTicks == 1)
                        traceMarker = true;
                    accumulator -= kWorldFixedStep;
                }
                if (play.time() - vistaTakeoffTick >= 1080) {
                    if (vistaAirborneTicks < 400)
                        throw std::runtime_error("Vista trace benchmark did not sustain flight");
                    traceMarker = true;
                    running = false;
                }
            }
        } else if (recordDanger) {
            if (play.ready() && (play.time() > 0 || play.terrain().stats().pending_jobs == 0)) {
                for (unsigned i = 0; i < birch_demo::DangerousWalkthrough::ticksPerFrame &&
                                     play.ready() && !dangerWalk.done(); ++i) {
                    dangerWalk.step(play, *encounters);
                    if (play.ready()) {
                        combatNumbers.observe(play);
                        encounters->step(play);
                    }
                }
                aim = dangerWalk.aim();
                if (dangerWalk.visible_wand() && actionBar.selected_slot() != birch_demo::firstDangerousItemSlot)
                    actionBar.move_selection(static_cast<int>(birch_demo::firstDangerousItemSlot) -
                                             static_cast<int>(actionBar.selected_slot()));
            }
        } else if (runHazardRoute) {
            if (play.ready() && (play.time() > 0 || play.terrain().stats().pending_jobs == 0)) {
                if (options.hazardTextureTour) {
                    for (unsigned i = 0; i < 5 && !textureTour.done(); ++i)
                        textureTour.step(play, hazardRules);
                    aim = textureTour.aim();
                    if (textureTour.camera())
                        captureEye = textureTour.camera();
                    if (birch_demo::flashlight_use(play) && actionBar.selected_slot() != app::labFlashlightSlot)
                        actionBar.move_selection(static_cast<int>(app::labFlashlightSlot) -
                                                 static_cast<int>(actionBar.selected_slot()));
                } else {
                    for (unsigned i = 0; i < 5 && !hazardWalk.done(); ++i)
                        hazardWalk.step(play,hazardRules);
                    aim = hazardWalk.aim();
                }
            }
        } else if (play.ready() && !options.hitRecording.empty() &&
            (hitFrames != 0 || play.terrain().stats().pending_jobs == 0)) {
            const auto press = [&](Vec3 position, std::string_view label) {
                const auto aimAt = position - play.eye();
                const auto found = play.hover(play.eye(), aimAt);
                if (!found || found->name != label)
                    throw std::runtime_error("Hit recording could not use " + std::string(label));
                play.tick({}, aimAt);
            };
            // 24 captured frames per second, five authoritative ticks per frame.
            for (unsigned i = 0; i < 5; ++i) {
                const auto tick = play.time();
                if (tick == 48 || tick == 225)
                    press(kLaboratoryHitLane.buttons[0], "Instant pulse");
                else if (tick == 135)
                    press(play.definition().laboratory_partition()->switches[0] + Vec3{0, .3F, 0},
                          "Partition control");
                else if (tick == 367)
                    press(kLaboratoryHitLane.buttons[1], "Traveling marker");
                else
                    play.tick({});
                combatNumbers.observe(play);
            }
        } else if (play.ready() && playing && !captureScene && options.hitRecording.empty()) {
            const auto equipped = tideglassPlay
                ? (playerUi.actionBar && actionBar.selected_slot() == birch_demo::kTideglassTorchSlot
                       ? tideglassPlay->torch_request(play)
                       : std::nullopt)
                : dangerousItems
                ? dangerousItems->request_for_slot(play, actionBar.selected_slot())
                : playerUi.actionBar && actionBar.selected_slot() == app::labFlashlightSlot
                    ? birch_demo::flashlight_use(play) : std::nullopt;
            (void)play.set_equipped_world_item(equipped ? std::optional{equipped->item} : std::nullopt);
            const bool capturedHold = !barPointer && SDL_GetWindowRelativeMouseMode(renderer.window()) &&
                                      (SDL_GetMouseState(nullptr, nullptr) & SDL_BUTTON_MASK(primaryMouse())) != 0;
            if (!capturedHold && !releaseHeld)
                cancelHeld();
            accumulator += std::min(elapsed, .1) * (options.tour ? 3.0 : 1.0);
            while (accumulator >= kWorldFixedStep) {
                if (scripted && route && !route->finished()) {
                    route->step(play);
                    aim = route->aim();
                } else {
                    auto itemRequest = std::exchange(useHeld, std::nullopt);
                    if (!itemRequest && releaseHeld)
                        itemRequest = std::exchange(releaseHeld, std::nullopt);
                    if (!itemRequest && capturedHold)
                        itemRequest = heldClick.repeat(play, aim);
#ifdef BIRCH_CAVERN_VERSION
                    if (devItem && play.owns_world_item(devItem->item)) {
                        const auto held = play.equipped_world_item();
                        (void)play.set_equipped_world_item(devItem->item);
                        play.tick({}, {}, std::exchange(devItem, std::nullopt));
                        (void)play.set_equipped_world_item(held);
                        accumulator -= kWorldFixedStep;
                        continue;
                    }
                    if (dungeonRuntime)
                        dungeonRuntime->step();
                    if (descentRuntime) descentRuntime->step();
#endif
                    if (dangerousItems)
                        dangerousItems->set_sword_aim(aim);
                    if (vistaZipline)
                        vistaZipline->step(play);
                    if (tideglassPlay) {
                        if (use && tideglassPlay->interact(play, play.eye(), aim)) {
                            use = false;
                            jump = false;
                        }
                        flightInput = {};
                        if (!tideglassPlay->glider().riding(play)) {
                            planePilot.reset();
                        } else if (pilotInputActive) {
                            flightInput = planePilot.controls(
                                tideglassPlay->glider().pose().heading, keys[SDL_SCANCODE_W],
                                float(keys[SDL_SCANCODE_D]) - float(keys[SDL_SCANCODE_A]));
                        }
                        const auto mountStart = measureFrame ? Clock::now() : Clock::time_point{};
                        tideglassPlay->glider().step(play, flightInput);
                        if (measureFrame) frameTiming.mount_step_ms += traceMs(mountStart);
                    }
                    if (vistaPlane) {
                        if (use && vistaPlane->interact(play,play.eye(),aim)) {
                            use = false;
                            jump = false;
                        }
                        flightInput = {};
                        if (!vistaPlane->riding(play)) {
                            planePilot.reset();
                        } else if (pilotInputActive) {
                            // Compute heading error at each simulation tick so catch-up ticks do not
                            // keep turning after the aircraft reaches the target from a mouse event.
                            flightInput = planePilot.controls(vistaPlane->pose().heading,keys[SDL_SCANCODE_W],
                                float(keys[SDL_SCANCODE_D])-float(keys[SDL_SCANCODE_A]));
                        }
                        const auto mountStart = measureFrame ? Clock::now() : Clock::time_point{};
                        vistaPlane->step(play,flightInput);
                        if (measureFrame) frameTiming.mount_step_ms += traceMs(mountStart);
                    }
#ifdef BIRCH_CAVERN_VERSION
                    if (itemRequest && itemRequest->action==WorldItemAction::primary && disciplineActions &&
                        !disciplineActions->allows_primary(DangerousItem::wand)) {
                        const auto id=play.world_item_id(itemRequest->item);
                        const bool wand=id==dangerous_item_spec(DangerousItem::wand).id ||
                            std::ranges::any_of(dangerous_cavern::dungeonWeaponVariants,[&](const auto &variant) {
                                return variant.base==DangerousItem::wand && variant.id==id;
                            });
                        if (wand)
                            itemRequest.reset();
                    }
#endif
                    const auto tickScope = measureFrame ? Clock::now() : Clock::time_point{};
                    play.tick({focus, std::exchange(jump, false),
                               sprint, barPointer ? 0.F : float(ascend) - float(dive), aim.y * forward,
                               std::exchange(slidePressed, false)},
                              std::exchange(use, false) ? std::optional<Vec3>{aim} : std::nullopt,
                              itemRequest,
                              std::exchange(useTool, std::nullopt),
                              [&] {
                                  if (standalone && dangerousItems)
                                      if (const auto kind = dangerousItems->slot_kind(actionBar.selected_slot()); kind &&
                                          (*kind == DangerousItem::wand || *kind == DangerousItem::sword ||
                                           *kind == DangerousItem::bow))
                                          return WorldInteractionFallback::none;
                                  return WorldInteractionFallback::equipped_secondary;
                              }(),
                              std::exchange(useAbility, std::nullopt));
#ifdef BIRCH_CAVERN_VERSION
                    if (dungeonEncounters) dungeonEncounters->step(play,dangerous_cavern::frozen);
                    if (daytimeTraining) daytimeTraining->step(play);
                    if (woodTroll) woodTroll->step(play);
                    if (standalone) (void)dangerous_cavern::sync_level_health(play,content.health);
#endif
                    if (measureFrame) frameTiming.world_tick_ms += traceMs(tickScope);
                }
#ifdef BIRCH_CAVERN_VERSION
                if (disciplineActions)
                    disciplineActions->recover_points();
#endif
                combatNumbers.observe(play);
                syncStandAlone();
#ifdef BIRCH_CAVERN_VERSION
                if (!dungeonEncounters)
#endif
                if (encounters)
                    encounters->step(play);
                if (tideglassPlay)
                    tideglassPlay->step(play);
                if (demoAuthored) {
                    hazardRules.update(play);
                    if (berryObjective)
                        berryObjective->update(play);
                }
                accumulator -= kWorldFixedStep;
                if (travel && travel->travelRequested)
                    break;
            }
        } else {
            cancelHeld();
            accumulator = 0;
        }
        finishPhase(frameTiming.simulation_ms);
        if (travel && std::exchange(travel->travelRequested, false)) {
            cancelHeld();
            use = jump = slidePressed = false;
            useHeld.reset();
            useAbility.reset();
            accumulator = 0;
            travel->arrivalSlot=actionBar.selected_slot();
            co_yield app::SessionYield{app::SessionStop::travel, &play};
            selectArrivalItem();
            // A suspended instance does not accrue catch-up simulation ticks.
            previous=Clock::now();
            if (auto *window=renderer.window()) {
                const auto caption=std::string(travel->destination)+" | "+statusTitle;
                SDL_SetWindowTitle(window,caption.c_str());
            }
            continue;
        }
        if (audio && play.ready()) {
            auto sound = play.sound_snapshot(aim, !playing);
            if (hazardSound)
                hazardSound->append(sound);
            if (dangerous)
                birch_demo::append_dangerous_ambience(sound);
            audio->publish(sound, settings.sound);
            while (auto cue = play.sound_facts()->pop()) {
                (void)audio->enqueue(*cue);
                lastSound = *cue;
            }
            if (std::exchange(uiSound, false))
                (void)audio->enqueue({session, play.time(), 0, play.eye(), SoundCue::ui});
        }
#ifdef BIRCH_CAVERN_VERSION
        if (standalone && standalone->soundtrack && play.ready())
            standalone->soundtrack->update(play.position(), standalone->dungeon, settings.sound, elapsed);
#endif
        finishPhase(frameTiming.audio_ms);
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

        finishPhase(frameTiming.bookkeeping_ms);
        const auto width = static_cast<float>(renderer.width());
        const auto height = static_cast<float>(renderer.height());
        DrawList scene, foreground;
        auto ui = app::make_world_ui();
        const auto selectedTool = playing && play.ready() && !play.player_dead() &&
                                  playerUi.actionBar && actionBar.selected_slot() == app::worldTerrainToolSlot
                                      ? play.equipped_terrain_tool() : std::nullopt;
        const auto selectedCombat = playing && play.ready() && !play.player_dead() && playerUi.actionBar
            ? app::selected_lab_combat(play, actionBar.selected_slot()) : std::nullopt;
        // The animation clock is independent of simulation ticks, but pauses with the world.
        const bool fixedCapture = runHazardRoute || recordDanger || !options.hitRecording.empty();
        const auto animationSeconds = paused ? 0.0 : (fixedCapture ? 1.0 / 24.0 : elapsed);
        float viewFov = fov;
#ifdef BIRCH_CAVERN_VERSION
        const bool aimBow = playing && !paused && !barPointer && !console.open && !play.player_dead() &&
            playerPanel == app::PlayerPanel::closed && disciplineActions && dangerousItems &&
            disciplineActions->discipline() == dangerous_cavern::Discipline::ranged &&
            dangerousItems->slot_kind(actionBar.selected_slot()) == DangerousItem::bow &&
            dangerousItems->request_for_slot(play,actionBar.selected_slot()).has_value() &&
            SDL_GetWindowRelativeMouseMode(renderer.window()) &&
            (SDL_GetMouseState(nullptr,nullptr) & SDL_BUTTON_RMASK) != 0;
        if (paused)
            rangerAim.reset();
        rangerAim.retarget(aimBow);
        rangerAim.advance(animationSeconds);
        viewFov = std::lerp(fov,fov*.68F,rangerAim.phase());
#endif
        animations.update(play, animationSeconds);
        if (nightShade)
            nightShade->advance(play, animationSeconds);
        if (dangerousItems)
            dangerousItems->update(play, animationSeconds);
        const auto dangerHeld = dangerousItems ? dangerousItems->held(play, actionBar.selected_slot(),
            static_cast<float>(accumulator / kWorldFixedStep)) : std::nullopt;
        float swordGlow = 0.F;
#ifdef BIRCH_CAVERN_VERSION
        if (disciplineActions) {
            powerStrikeBlade.retarget(disciplineActions->sword_damage_scale() > 1.F);
            powerStrikeBlade.advance(animationSeconds);
            swordGlow = powerStrikeBlade.phase();
        }
#endif
        if (dangerHeld && playing && !barPointer)
            app::draw_held_dangerous_item(foreground, flashlightScratch, width, height, fov, *dangerHeld,
                                          swordGlow, standalone != nullptr);
#ifdef BIRCH_CAVERN_VERSION
        if (starterShield) {
            shieldLift.retarget(starterShield->raised(play));
            shieldLift.advance(animationSeconds);
            if (dangerHeld && dangerHeld->kind == DangerousItem::sword &&
                starterShield->equipped(play) && playing && !barPointer)
                dangerous_cavern::draw_held_shield(foreground,width,height,shieldLift.phase());
        }
#endif
        if (tideglassPlay && tideglassPlay->owns_torch(play) &&
            play.equipped_world_item() == tideglassPlay->torch_handle() && playing && !barPointer &&
            !tideglassPlay->glider().riding(play))
            app::draw_held_sunstone_torch(foreground, width, height, tideglassPlay->torch_lit(play),
                                          gliderArt.clock());
        const auto flashlight = animations.flashlight();
        if (flashlight && playing && !barPointer)
            app::draw_held_flashlight(foreground, flashlightScratch, width, height, fov, *flashlight);
        if (selectedCombat && !barPointer)
            app::draw_held_lab_combat(foreground, width, height, *selectedCombat);
        if (selectedTool && !barPointer) {
            std::optional<Color> carried;
            const auto &materials = play.definition().materials();
            if (selectedTool->carried && materials.valid(*selectedTool->carried))
                carried = materials[*selectedTool->carried].color;
            app::draw_held_shovel(foreground, width, height, carried);
        }
        if (play.camera_underwater())
            ui.rect(0, 0, width, height, {.04F, .20F, .16F, .52F});
        const auto lever = play.lever_link();
        finishPhase(frameTiming.scene_ms);
        const auto figures = play.figures();
        frameTiming.figures = figures.size();
        app::draw_figures(scene, figures, [&](DrawList &target, const WorldFigure &figure) {
            if (dangerousItems && app::draw_dangerous_item_pickup(target, figure))
                return true;
#ifdef BIRCH_CAVERN_VERSION
            if (standalone && app::draw_cavern_threshold(target,figure))
                return true;
            if (dungeonRuntime && (figure.name=="Sluice wheel" ||
                                   figure.name=="Zipline grip" || figure.name=="Exit lift"))
                return true; // These props are drawn as physical mechanisms.
            if (descentRuntime && app::draw_descent_prop(target,figure,*descentRuntime)) return true;
            if (dungeonRuntime && app::draw_dungeon_chest(target,figure,*dungeonRuntime))
                return true;
            if (standalone && (dangerous_cavern::draw_starter_mentor(target, figure) ||
                               dangerous_cavern::draw_shield_pickup(target,figure)))
                return true;
#endif
            return lever && app::draw_animated_lab_fixture(target, figure, *lever, animations);
        });
        finishPhase(frameTiming.entities_ms);
        if (vistaZipline)
            app::draw_vista_zipline(scene,*vistaZipline);
        flowingWater.clear();
        play.terrain().append_liquid_vertices(flowingWater, play.time() * double{kWorldFixedStep});
        play.terrain().append_liquid_flecks(flowingWater, play.time() * double{kWorldFixedStep});
        auto eye = captureEye.value_or(play.eye());
#ifdef BIRCH_CAVERN_VERSION
        if (dungeonRuntime) app::draw_dungeon_fixtures(scene,*dungeonRuntime,eye);
#endif
        behindTransparentTerrain.vertices.clear();
        const auto worldRenderAlpha = static_cast<float>(std::clamp(accumulator / kWorldFixedStep, 0.0, 1.0));
        const bool planeRiding = (vistaPlane && vistaPlane->riding(play)) ||
                                 (tideglassPlay && tideglassPlay->glider().riding(play));
        if (tideglassPlay) {
            const auto pose = tideglassPlay->glider().sample(worldRenderAlpha);
            const bool gliderRiding = tideglassPlay->glider().riding(play);
            const bool orbit = playing && !barPointer && (SDL_GetMouseState(nullptr, nullptr) & SDL_BUTTON_RMASK) != 0;
            gliderArt.update(gliderRiding, orbit, paused ? 0.0 : elapsed, flightInput.roll, flightInput.pitch);
            gliderArt.draw(scene, behindTransparentTerrain, pose);
            app::draw_tideglass_beacons(scene, behindTransparentTerrain, tideglassPlay->beacons_lit(),
                                        gliderArt.clock());
            if (gliderRiding && !captureEye) {
                const auto shot = gliderArt.camera(play, pose);
                eye = shot.eye;
                aim = shot.aim;
                if (playing && !barPointer)
                    app::draw_vista_flight_hud(ui, width, height, pose);
            }
        }
        if (vistaPlane) {
            const auto pose = vistaPlane->sample(worldRenderAlpha);
            const bool orbit = playing && !barPointer && (SDL_GetMouseState(nullptr,nullptr) & SDL_BUTTON_RMASK) != 0;
            planeArt.update(planeRiding,orbit,pose.throttle,paused ? 0.0 : elapsed,
                            flightInput.roll,flightInput.pitch);
            planeArt.draw(scene,behindTransparentTerrain,pose);
            if (planeRiding && !captureEye) {
                const auto shot = planeArt.camera(play,pose);
                eye = shot.eye;
                aim = shot.aim;
                if (playing && !barPointer)
                    app::draw_vista_flight_hud(ui,width,height,pose);
            }
        }
        if (nightShade)
            app::draw_lab_night_shade(behindTransparentTerrain, play, *nightShade, eye);
        if (encounters) {
#ifdef BIRCH_CAVERN_VERSION
            auto opaque = dungeonEncounters ? dungeonEncounters->sample(play,worldRenderAlpha) :
                                              encounters->sample(play,worldRenderAlpha);
            if (daytimeTraining) daytimeTraining->sample(play,worldRenderAlpha,opaque);
            if (woodTroll) woodTroll->sample(play,worldRenderAlpha,opaque);
#else
            auto opaque = encounters->sample(play,worldRenderAlpha);
#endif
            std::vector<birch_demo::DangerousPart> translucent;
            for (const auto &part : opaque)
                if (part.color.a < 1.F)
                    translucent.push_back(part);
            std::erase_if(opaque, [](const auto &part) { return part.color.a < 1.F; });
            app::draw_animated_voxel_parts(scene, opaque, eye, false);
            app::draw_animated_voxel_parts(behindTransparentTerrain, translucent, eye, true);
#ifdef BIRCH_CAVERN_VERSION
            if (dungeonEncounters)
                dungeonEncounters->draw_attack_fx(behindTransparentTerrain,play,worldRenderAlpha);
#endif
        }
        app::ProjectileVisualFrame projectileFrame{eye};
        for (const auto &projectile : play.game_projectiles()) {
            const bool arrow = dangerousItems && projectile.visualTag == birch_demo::dangerous_item_detail::arrowVisual;
            projectileFrame.draw(scene, behindTransparentTerrain, projectile, arrow);
        }
#ifdef BIRCH_CAVERN_VERSION
        if (dungeonRuntime && playing)
            dangerous_cavern::draw_dungeon_air(behindTransparentTerrain,eye,
                (static_cast<float>(play.time())+worldRenderAlpha)*kWorldFixedStep,dungeonRuntime->drain_phase());
        if (descentRuntime && playing)
            app::draw_descent_landmarks(scene,behindTransparentTerrain,eye,
                (static_cast<float>(play.time())+worldRenderAlpha)*kWorldFixedStep,*descentRuntime);
        if (standalone && (standalone->openingStudy||standalone->cavernDescent) && playing)
            dangerous_cavern::opening::draw_landmarks(scene,behindTransparentTerrain,eye,
                (static_cast<float>(play.time())+worldRenderAlpha)*kWorldFixedStep,play.terrain(),
                play.definition().liquid_source()->material);
        if (standalone && playing) {
            const auto impactLight = wandImpacts.draw(scene, behindTransparentTerrain, eye,
                                                     play.time(), worldRenderAlpha);
            if (impactLight && !projectileFrame.light)
                projectileFrame.light = impactLight;
        }
        if (disciplineActions && encounters && playing) {
            const auto wardLight = dangerous_cavern::draw_flux_ward(behindTransparentTerrain, play.position(),
                disciplineActions->ward_pulse(worldRenderAlpha));
            if (!projectileFrame.light)
                projectileFrame.light = wardLight;
        }
#endif
        const auto beam = play.world_spotlight(eye, aim,
            dangerHeld ? dangerHeld->light(eye, aim)
                       : flashlight ? std::optional{flashlight->world(eye, aim)} : std::nullopt);
        finishPhase(frameTiming.scene_ms);
        std::size_t transitionBytes = 0;
        if (presentation.useExteriorLod && !options.nearOnly) {
            const auto before = Clock::now();
            visuals.distant.update(terrainViews, eye, settings.renderDistance);
            const auto bridgeStart = measureFrame ? Clock::now() : Clock::time_point{};
            if (measureFrame) frameTiming.distant_patch_ms = traceMs(before);
            const auto bridges = visuals.distant.detail_bridges(terrainViews);
            if (measureFrame) frameTiming.distant_bridge_ms = traceMs(bridgeStart);
            scene.vertices.insert(scene.vertices.end(), bridges.begin(), bridges.end());
            transitionBytes = bridges.size_bytes();
            const auto distantMs =
                std::chrono::duration<double, std::milli>(Clock::now() - before).count();
            maxDistantMs = std::max(maxDistantMs, distantMs);

        }
        finishPhase(frameTiming.distant_lod_ms);
        const auto hover = playing && !barPointer ? play.hover(eye, aim) : std::nullopt;
        finishPhase(frameTiming.hover_ms);
        auto calendar = worldClock.calendar(play.time());
        if (fixedSolarHour) {
            calendar.solarHour = *fixedSolarHour;
            const auto minutes = static_cast<unsigned>(calendar.solarHour * 60.F);
            calendar.hour = minutes / 60;
            calendar.minute = minutes % 60;
        }
        const auto worldDate = app::hud_date(calendar) + (fixedSolarHour ? "  |  Fixed time" : "");
        // Both HUD maps borrow one projection of the authoritative Objective API.
        // Markers never contaminate the cartography cache or mutate objectives.
        std::array<app::WorldMapObjective, ObjectiveStore::capacity> objectiveMarkers{};
        std::size_t markerCount{};
        const ObjectiveSnapshot *tracked = nullptr;
        for (const auto &objective : play.objectives().snapshot()) {
            if (objective.state == ObjectiveState::active && (!tracked || tracked->state != ObjectiveState::active))
                tracked = &objective;
            else if (!tracked && objective.state == ObjectiveState::completed)
                tracked = &objective;
            if (objective.state == ObjectiveState::active && objective.marker)
                objectiveMarkers[markerCount++] = {objective.marker->position, objective.marker->caption};
        }
        const std::span<const app::WorldMapObjective> mapObjectives{objectiveMarkers.data(), markerCount};
        const Vec3 mapFacing{std::sin(yaw), 0, std::cos(yaw)};
        const bool showMinimap = play.ready() && !paused && playing && playerUi.map && !diagnostics;
        if (play.ready() && !paused && (showMinimap || playerPanel == app::PlayerPanel::map)) {
            const auto mapStart = measureFrame ? Clock::now() : Clock::time_point{};
            sampleMap(playerMap);
            if (measureFrame) frameTiming.map_ms = traceMs(mapStart);
        }
#ifdef BIRCH_CAVERN_VERSION
        if (standalone && play.ready() && playing && !paused) {
            incomingHit.draw(ui,width,height,eye,aim,play.time());
            damageCaptured=captureDamage&&incomingHit.opacity(play.time())>.65F;
        }
#endif
        if (paused) {
            ui.rect(0, 0, width, height, app::ui_neutral(.02F, .33F));
            app::draw_settings(ui, renderer, title, worldDate, settings, editor, fov,
                               trace.active(), trace.markers(), standalone != nullptr);
        } else if (playerPanel != app::PlayerPanel::closed) {
            ui.rect(0, 0, width, height, app::ui_neutral(.02F, .42F));
            if (playerPanel == app::PlayerPanel::map) {
                if (playerMap.region().cells > 0) {
                    birch::ui::MapPanel{}.draw(ui, {width, height},
                        playerMap.view(play.position(), mapFacing, mapObjectives));
                } else {
                    const float x = width * .5F - 82.F, y = height * .5F - 16.F;
                    birch::ui::hud_card(ui, x, y, 164.F, 32.F);
                    ui.text(x + 13.F, y + 9.F, "Loading map...", 1.35F, birch::ui::ui_neutral(.90F, 1.F));
                }
            } else {
                float atX{}, atY{};
                SDL_GetMouseState(&atX, &atY);
                app::draw_bag(ui, width, height, play, app::drawable_pointer(renderer, atX, atY), lastInputGamepad);
#ifdef BIRCH_CAVERN_VERSION
                if (standalone && standalone->dungeonTest) {
                    const auto oldStyle=ui.text_style;
                    ui.text_style=DrawList::TextStyle::modern;
                    constexpr std::array slots{"Shift+1  Flaming Arrow Kit","Shift+2  Flux Ward Kit",
                                              "Shift+3  Keen Strike Kit"};
                    const auto x=std::max(14.F,width*.5F-150.F), y=std::max(100.F,height*.5F+164.F);
                    app::hud_card(ui,x,y,std::min(300.F,width-28.F),78.F);
                    for (std::size_t i=0;i<slots.size();++i)
                        ui.text(x+13.F,y+9.F+21.F*static_cast<float>(i),slots[i],1.4F,{.91F,.92F,.94F,1.F});
                    ui.text_style=oldStyle;
                }
                if (starterShield && starterShield->owned(play)) {
                    const float bx = std::max(14.F,width*.5F-205.F), by = height*.5F+126.F;
                    const auto oldStyle = ui.text_style;
                    ui.text_style = DrawList::TextStyle::modern;
                    app::hud_card(ui,bx,by,std::min(410.F,width-28.F),31.F);
                    ui.text(bx+12.F,by+7.F,starterShield->equipped(play)
                        ? "Off hand: Wooden Shield   (G) Unequip"
                        : "Off hand: Empty   (G) Equip Wooden Shield",1.42F,{.91F,.92F,.94F,1.F});
                    ui.text_style = oldStyle;
                }
#endif
            }
        } else if (!console.open) {
            constexpr Color crosshair{.97F, .98F, .94F, 1};
            const birch::ui::HitMarker hitMarker;
            const float hitAlpha = hitMarker.opacity(play.time(), play.last_player_hit_tick());
            if (!barPointer && hitAlpha > 0.F) {
                hitMarker.draw(ui, {width, height}, hitAlpha, play.last_player_hit_proc() == HitProc::critical);
            } else if (!barPointer) {
                ui.rect(width * .5F - 5, height * .5F, 11, 1, crosshair);
                ui.rect(width * .5F, height * .5F - 5, 1, 11, crosshair);
            }
            if (play.ready() && !barPointer && !diagnostics && !play.player_dead()) {
                const birch::ui::Viewport viewport{width, height};
                const CameraView camera{eye, eye + aim, viewFov, static_cast<float>(settings.renderDistance)};
                const auto subTick = static_cast<float>(accumulator / kWorldFixedStep);
                if (encounters)
                    app::draw_enemy_health_bars(ui,viewport,camera,play,itemTargets(),encounterName,
                        [&](EntityHandle entity,std::span<birch::ui::TimedStatusView> output)
                            -> std::span<const birch::ui::TimedStatusView> {
                            (void)entity;
                            (void)output;
#ifdef BIRCH_CAVERN_VERSION
                            if (standalone)
                                return dangerous_cavern::enemy_statuses(play,entity,output);
#endif
                            return {};
                        },standalone != nullptr);
                combatNumbers.draw(ui, viewport, camera, play, subTick);
                if (const auto cast = play.item_cast()) {
                    if (cast->awaiting_release && play.time() >= cast->completes) {
                        birch::ui::CastBar{}.draw(ui, viewport, 1.F, "Release");
                    } else {
                        const auto progress = birch::ui::CastBar::progress(
                            play.time(), subTick, cast->started, cast->completes);
                        const float duration = static_cast<float>(cast->completes - cast->started) * kWorldFixedStep;
                        birch::ui::CastBar{}.draw(ui, viewport, progress, cast->label,
                            duration * (1.F - progress.value_or(1.F)));
                    }
                }
            }
            if (hover && hover->showPrompt)
                draw_focus(ui, *hover, width, height, lastInputGamepad);
            if (play.water_movement() == WaterMovement::swimming) {
                const std::string controls = "Hold C to dive  |  Space to rise";
                const auto extent = ui.text_width(controls, 1.35F);
                panel(ui, (width - extent) * .5F, height - 35.F, controls, 1.35F);
            }
        }
        if (diagnostics && playing && play.ready()) {
            if (showStreamingWindow) {
                if (const auto window = play.terrain().prefetch_window())
                    draw_streaming_window(ui, *window, eye, aim, viewFov, width, height, tuning.radii.prefetch);
            }
            const auto face = ui.text_style;
            ui.text_style = DrawList::TextStyle::personal;
            draw_diagnostic(ui, renderer, play, stats, history, lastTiming, ms, tuning,
                            settings.renderDistance, visuals.distant.patch_count(),
                            showStreamingWindow, trace.active(), planeRiding, primaryDisplay);
            ui.text_style = face;
        }
#ifdef BIRCH_CAVERN_VERSION
        if (standalone && play.ready() && play.player_dead() && !paused)
            panel(ui,width*.5F-74.F,height*.36F,"R to return to spawn",1.65F);
#endif
        if (travel && !travel->failure.empty() && play.ready())
            panel(ui, width*.5F-135.F, height-130.F, std::string(travel->failure), 1.5F);
        if (trace.active())
            panel(ui, 14, height - 30, "REC  F7 marker " + std::to_string(trace.markers()), 1.5F);
        else if (!traceStatus.empty())
            panel(ui, 14, height - 30, traceStatus, 1.5F);
        if (!options.hitRecording.empty() && play.ready()) {
            const auto time = play.time();
            const std::string caption = time < 135 ? "1  |  Partition closed: pulse is blocked"
                                         : time < 367 ? "2  |  Partition raised: instant plate hit"
                                                      : "3  |  Traveling marker: moving plate";
            panel(ui, 14.F, 58.F, caption, 2.1F);
            panel(ui, 14.F, 93.F, app::hud_hit_lane(play), 1.4F);
        }
        char fpsLabel[32]{};
        if (settings.showFps && !options.hazardTextureTour && !recordDanger)
            std::snprintf(fpsLabel, sizeof(fpsLabel), "%.0f FPS", static_cast<double>(fps));
        std::string coordinates;
        if (play.ready() && settings.showCoordinates)
            coordinates = app::hud_coordinates(options.hazardTextureTour && textureTour.camera()
                ? *textureTour.camera() - kWorldEyeOffset : play.position());
        // The clock is a player readout, not a weather effect or simulation toggle.
        const auto clockLabel = play.ready() && settings.showGameTime ? std::string_view{worldDate} : std::string_view{};
        const auto debugTitle = standalone && diagnostics ? statusTitle + " | " BIRCH_HUD_VERSION : statusTitle;
        app::draw_status_hud(ui, width, debugTitle, fpsLabel, coordinates, clockLabel);
        if (tideglassPlay && play.ready() && playing && !paused)
            app::draw_tideglass_beacon_hud(ui, width, *tideglassPlay);
        if (play.ready() && playing && playerUi.actionBar) {
            const birch::ui::Viewport viewport{width,height};
            actionBar.draw(ui, viewport, worldSlots(), actionBarBottom);
#ifdef BIRCH_CAVERN_VERSION
            if (disciplineActions && !diagnostics && !play.player_dead()) {
                std::optional<Vec3> pointer;
                if (barPointer) {
                    float x{}, y{};
                    SDL_GetMouseState(&x,&y);
                    pointer = app::drawable_pointer(renderer,x,y);
                }
                const auto discipline = disciplineActions->discipline();
                const auto icon = discipline == dangerous_cavern::Discipline::magic ? birch::ui::UiIcon::shield :
                    discipline == dangerous_cavern::Discipline::ranged ? birch::ui::UiIcon::flame : birch::ui::UiIcon::sword;
                const auto resource = disciplineActions->resource();
                birch::ui::AbilityBadge{}.draw(ui,viewport,
                    birch::ui::AbilityBadge::beside_action_bar(viewport,actionBar,actionBarBottom),
                    {icon,"(R)",disciplineActions->ability_name(),disciplineActions->ability_detail(),
                     disciplineActions->armed(),disciplineActions->cooldown_fraction(),
                     !resource || resource->current < disciplineActions->spec().cost},pointer);
            }
#endif
            if (standalone && standalone->experience)
                if (const auto xp = play.entities().attribute(play.player_handle(), Attribute::experience, play.time()))
                    birch::ui::ExperienceBar{}.draw_below(ui, viewport, actionBar, actionBarBottom,
                        standalone->experience(*xp));
        }
        if (play.ready() && !paused && (!diagnostics || !playing || barPointer)) {
            std::optional<Vec3> pointer;
            if (barPointer || !playing) {
                float px{}, py{};
                SDL_GetMouseState(&px, &py);
                pointer = app::drawable_pointer(renderer, px, py);
            }
            const auto hudTool = !play.player_dead() && playerUi.actionBar &&
                               actionBar.selected_slot() == app::worldTerrainToolSlot
                               ? play.equipped_terrain_tool() : std::nullopt;
            std::array<birch::ui::TimedStatusView,3> activeStatuses{};
            std::optional<app::ResourceMeter> resourceMeter;
#ifdef BIRCH_CAVERN_VERSION
            if (disciplineActions) {
                activeStatuses = disciplineActions->timers();
                if (const auto resource = disciplineActions->resource())
                    resourceMeter = app::ResourceMeter{disciplineActions->spec().resourceName, *resource,
                                                        disciplineActions->spec().resourceInk};
            }
#endif
            app::draw_player_vitals(ui, width, play, playerUi, hudTool, playerPanel, pointer,
                                  flashlight.has_value() && !barPointer, activeStatuses, resourceMeter);
        }
        std::optional<float> minimapBottom;
        if (showMinimap)
            minimapBottom = playerMap.draw_minimap(ui, {width, height}, play.position(), mapFacing,
                mapObjectives);
#ifdef BIRCH_CAVERN_VERSION
        if (standalone && dangerousItems && play.ready() && playing && !paused && !diagnostics &&
            !console.open && !barPointer && playerPanel == app::PlayerPanel::closed && playerUi.actionBar) {
            const auto swordDamageScale = disciplineActions ? disciplineActions->sword_damage_scale() : 1.F;
            if (const auto heldStats = dangerous_cavern::held_item_stats(play, *dangerousItems,
                                                    actionBar.selected_slot(), swordDamageScale))
                birch::ui::HeldItemPanel{}.draw(ui, {width, height},
                    {14.F, minimapBottom ? *minimapBottom + 8.F : 80.F, 166.F, height - 98.F},
                    heldStats->name, heldStats->view());
        }
#endif
        if (play.ready() && playing && !diagnostics && tracked) {
            const std::string titleLine = tracked->state == ObjectiveState::completed
                ? "Complete: " + tracked->title : tracked->title;
            const auto offset = [&](const std::string &line) { return (width - ui.text_width(line, 1.20F)) * .5F; };
            panel(ui, offset(titleLine), 42.F, titleLine, 1.20F);
            if (tracked->state == ObjectiveState::active && tracked->marker) {
                const auto &caption = tracked->marker->caption;
                panel(ui, offset(caption), 62.F, caption, 1.20F);
            }
        }
        if (console.open) {
            const float x = 16.F, y = 103.F;
            const float w = std::min(535.F, width - 32.F);
            const auto oldStyle = ui.text_style;
            ui.text_style = DrawList::TextStyle::modern;
            ui.rect(x, y, w, 106.F, {.07F, .075F, .085F, .94F});
            ui.rect(x + 12.F, y + 36.F, w - 24.F, 31.F, {.12F, .13F, .145F, 1.F});
            ui.text(x + 14.F, y + 12.F, "CONSOLE", 1.55F, {.94F, .95F, .97F, 1.F});
            ui.text(x + 20.F, y + 44.F, "> " + console.line() + "_", 1.65F, {.94F, .95F, .97F, 1.F});
            ui.text(x + 14.F, y + 79.F,
                    console.feedback().empty() ? "time set day / time set night     |     Esc to close"
                                               : std::string{console.feedback()},
                    1.35F, {.77F, .80F, .86F, 1.F});
            ui.text_style = oldStyle;
        }
        finishPhase(frameTiming.hud_ms);
        if (!play.ready()) {
            if (travel)
                app::draw_instance_loading(renderer,travel->destination);
            else
                app::draw_loading(renderer, title, "Loading spawn columns   " +
                                  std::to_string(stats.resident_columns) + " ready");
        } else {
            const float targetWeight = fixedSolarHour || settings.dayNight ? 1.F : 0.F;
            const float blendStep = static_cast<float>(std::min(elapsed, .10) * 1.8);
            cycleWeight += std::clamp(targetWeight - cycleWeight, -blendStep, blendStep);
            cloudVertices.clear();
            const auto distance = static_cast<float>(settings.renderDistance);
            bool showClouds=true;
#ifdef BIRCH_CAVERN_VERSION
            showClouds=!standalone || !standalone->dungeon;
#endif
            if (showClouds)
                cloudLayer.append(cloudVertices, eye, aim, distance, viewFov, width / std::max(1.F, height));
            const auto atmosphere = sample_atmosphere(calendar.solarHour, cycleWeight,
                standalone && standalone->atmosphere ? standalone->atmosphere(calendar.solarHour)
                                                     : play.definition().atmosphere_lighting());
            renderer.draw({eye, eye + aim, viewFov, distance, app::hazeScale[settings.haze],
                           atmosphere,
                           standalone
                               ? standalone->lighting(eye, encounterLight(eye,worldRenderAlpha))
                               : tideglassPlay
                               ? std::optional{birch_demo::tideglass_lighting(eye, tideglassPlay->beacons_lit())}
                               : dangerous ? std::optional{birch_demo::dangerous_lighting(
                                     eye, encounters->cast_light(play, eye, worldRenderAlpha))}
                                           : play.lighting_volume(),
                           beam, projectileFrame.light},
                          scene, ui, flowingWater, cloudVertices, foreground.vertices,
                          behindTransparentTerrain.vertices);
        }
        finishPhase(frameTiming.draw_ms);
        if (recordDanger && play.ready() && play.time() > beforeDangerFrame) {
            char filename[32]{};
            std::snprintf(filename, sizeof(filename), "frame-%04u.bmp", dangerFrames++);
            renderer.capture(recordingPath / filename);
            if (walkthroughAudio)
                walkthroughAudio->frame(*audio);
            if (dangerWalk.done()) {
                if (walkthroughAudio)
                    walkthroughAudio->finish();
                std::cout << "Dangerous Realm recording: " << dangerFrames
                          << " frames, " << dangerWalk.observed_hits() << " confirmed hits\n";
                pass = Pass::done;
                running = false;
            }
        }
        if (recordHazard && play.ready() && play.time() > 0) {
            char filename[32]{};
            std::snprintf(filename, sizeof(filename), "frame-%04u.bmp", hazardFrames++);
            renderer.capture(options.hazardRecording / filename);
            if (walkthroughAudio)
                walkthroughAudio->frame(*audio);
            if (options.hazardTextureTour ? textureTour.done() : hazardWalk.done()) {
                if (walkthroughAudio)
                    walkthroughAudio->finish();
                if (options.hazardTextureTour)
                    std::cout << "Texture recording: " << hazardFrames << " frames; all three sightlines "
                              << (textureTour.verified() ? "verified" : "not verified") << '\n';
                pass = Pass::done;
                running = false;
            }
        }
        if (options.hazardBenchmark && hazardWalk.done()) {
            std::ranges::sort(samples);
            const auto percentile = [&](std::size_t p) {
                return samples.empty() ? 0.F : samples[(samples.size()-1)*p/100];
            };
            std::size_t residentRoots = 0;
            for (auto column : play.terrain().resident_columns())
                residentRoots += play.wild_plants(column).size();
            std::cout << "Hazard benchmark roots_cap=" << static_cast<unsigned>(options.hazardDensity)
                      << " active_roots_at_finish=" << residentRoots
                      << " p50_ms=" << percentile(50) << " p95_ms=" << percentile(95)
                      << " p99_ms=" << percentile(99) << " n_frames=" << samples.size()
                      << " collision_stalls=" << stats.collision_stalls << '\n';
            pass = Pass::done;
            running = false;
        }
        if (play.ready() && !options.hitRecording.empty() && play.time() > 0) {
            char filename[32]{};
            std::snprintf(filename, sizeof(filename), "frame-%04u.bmp", hitFrames++);
            renderer.capture(options.hitRecording / filename);
            if (hitFrames == 134) {
                const auto finalHit = play.lab_hit_snapshot();
                if (!finalHit || finalHit->action != 3 || !finalHit->traveling ||
                    finalHit->result.status != HitStatus::target)
                    throw std::runtime_error("Hit recording did not end in a confirmed marker hit");
                pass = Pass::done;
                running = false;
            }
        }
        if (measureFrame) {
            frameTiming.render = renderer.frame_timing();
            frameTiming.previous_pace_ms = previousPaceMs;
            frameTiming.ticks = static_cast<unsigned>(play.time() - startTick);
            frameTiming.scene_vertices = scene.vertices.size() + flowingWater.size() +
                foreground.vertices.size() + cloudVertices.size() + behindTransparentTerrain.vertices.size();
            frameTiming.hud_vertices = ui.vertices.size();
            frameTiming.width = renderer.width();
            frameTiming.height = renderer.height();
            frameTiming.msaa = renderer.antialias_samples();
            frameTiming.fps_cap = settings.targets[settings.target];
            frameTiming.camera = eye;
            frameTiming.paused = paused;
            frameTiming.focused = renderer.window() &&
                (SDL_GetWindowFlags(renderer.window()) & SDL_WINDOW_INPUT_FOCUS) != 0;
            frameTiming.diagnostics = diagnostics;
            frameTiming.sky_window = diagnostics && playing && showStreamingWindow;
            frameTiming.mounted = play.mounted_on().has_value();
            if (vistaPlane && planeRiding) {
                const auto pose = vistaPlane->pose();
                frameTiming.aircraft_speed = pose.speed;
                frameTiming.aircraft_throttle = pose.throttle;
                frameTiming.aircraft_blocked = pose.blocked != VistaPlane::Blocked::none;
            }
            if (traceFrame) {
                frameTiming.queue = play.terrain().queue_snapshot();
                frameTiming.thread = trace_thread_sample();
                frameTiming.mode_override = tideglass ? "tideglass_atoll"
                    : dangerous ? "dangerous_realm"
                    : hazardous ? "hazardous_realm"
                    : mode == WorldMode::laboratory ? "laboratory" : "";
            }
            finishPhase(frameTiming.tail_ms);
            frameTiming.frame_work_ms = std::chrono::duration<double, std::milli>(phaseStart - workStart).count();
            lastTiming = frameTiming;
        }
        if (traceFrame) {
            try {
                trace.frame(traceMarker, mode == WorldMode::mini, frames, ms, fov, aim, play, stats,
                            hover, {settings.renderDistance, tuning.radii.prefetch, tuning.workers,
                                    visuals.distant.patch_count(), visuals.distant.stats().resident_bytes,
                                    transitionBytes}, frameTiming);
            } catch (const std::exception &error) {
                if (!options.trace.empty())
                    throw;
                traceStatus = error.what();
                std::cerr << traceStatus << '\n';
            }
        }
        previousPaceMs = 0.0;
        if (const int target = settings.targets[settings.target]) {
            const auto pace = traceFrame ? Clock::now() : Clock::time_point{};
            std::this_thread::sleep_until(previous + std::chrono::duration<double>(1.0 / target));
            if (traceFrame) previousPaceMs = traceMs(pace);
        }
        ++frames;
#ifdef BIRCH_CAVERN_VERSION
        if (damageCaptured) {
            std::cout << "Cavern incoming damage captured: " << incomingHit.damage()
                      << " HP, player now " << play.health() << std::endl;
            running=false;
        }
#endif
        const bool sceneFramed = captureScene && !pendingLabShot && stats.pending_jobs == 0;
        if ((capturePause || sceneFramed || (options.frames && frames >= options.frames)) &&
            play.ready())
            running = false;
    }
#ifdef BIRCH_CAVERN_VERSION
    if (captureDamage&&!damageCaptured)
        throw std::runtime_error("Damage-feedback preview did not observe a confirmed enemy hit");
#endif
    if (console.open)
        closeConsole();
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
    if (returnToPicker && !standalone)
        co_return SessionResult::returnToPicker;
    // Commit only after a normal gameplay exit. Loading and preview sessions
    // never replace the player's slot.
    if (standalone && standalone->saveExperience && play.time() > 0) {
        const auto xp = play.entities().attribute(play.player_handle(), Attribute::experience, play.time());
        if (!xp || !standalone->saveExperience(*xp))
            co_return SessionResult::saveFailed;
    }
    co_return scripted && pass != Pass::done ? SessionResult::replayIncomplete : SessionResult::closed;
}

int play_world(Options options) {
    const auto paths = world_paths();
    const auto shaders = paths.assets / "engine/shaders";
    const bool scripted = options.replay || options.tour || options.frames ||
                          !options.capture.empty() || !options.trace.empty() || !options.hitRecording.empty() ||
                          !options.hazardRecording.empty() || !options.dangerRecording.empty() || options.hazardBenchmark;
    auto profile = options.profile;
#ifdef BIRCH_CAVERN_VERSION
    const bool openingWalk=options.cavernPreview=="opening-walk";
#else
    constexpr bool openingWalk=false;
#endif
#ifdef BIRCH_CAVERN_VERSION
    if (options.mode || options.hazardous || options.dangerous || options.tideglass ||
        options.replay || options.tour || options.hazardBenchmark || options.vistaFlightBenchmark ||
        !options.hitRecording.empty() || !options.hazardRecording.empty() || !options.dangerRecording.empty() ||
        !options.captureLab.empty() || !options.capturePond.empty() || !options.captureResident.empty())
        throw std::invalid_argument("Dangerous Cavern does not mount Birch Demo worlds or capture routes");
    if (!options.cavernPreview.empty() && !options.frames && !openingWalk)
        throw std::invalid_argument("Cavern preview requires an offscreen --frames run");
#endif
    if (openingWalk) profile.clear();
    if (profile.empty() && !scripted && !openingWalk) {
#ifdef BIRCH_CAVERN_VERSION
        if (paths.development)
            profile = paths.assets / "build" / "dangerous-cavern-profile";
        else if (char *path = SDL_GetPrefPath("Birch", "Dangerous Cavern")) {
#else
        if (paths.development)
            profile = paths.assets / ".birch-profile";
        else if (char *path = SDL_GetPrefPath("Birch", "World")) {
#endif
            profile = path_from_utf8(path);
            SDL_free(path);
        } else {
            std::cerr << "Birch preferences: " << SDL_GetError() << '\n';
        }
    }
    app::WorldPreferences defaults;
#ifdef BIRCH_CAVERN_VERSION
    defaults.settings.renderDistance = 1200; // Complete 960 m valley from an off-center spawn.
    defaults.settings.haze = 1;              // Keep the far ridge silhouettes distinct.
#endif
    app::PreferencesStore preferences(profile.empty() ? profile : profile / "preferences.sqlite3", defaults);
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
    if (paths.development)
        app::load_development_hud_font(paths.assets);
    const bool offscreenTour = options.hazardTextureTour || !options.dangerRecording.empty();
    if (offscreenTour || options.frames || options.vistaFlightBenchmark || options.captureMenu == "title")
        SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "offscreen");
    Renderer renderer("Birch " BIRCH_VERSION, shaders,
                      !options.dangerRecording.empty() ? 1280 : offscreenTour ? 960 : selected.settings.window.width,
                      !options.dangerRecording.empty() ? 720 : offscreenTour ? 600 : selected.settings.window.height,
                      true, selected.settings.antialiasing);
#ifdef BIRCH_CAVERN_VERSION
    renderer.set_voxel_texture_files(dangerous_cavern::voxel_texture_files(paths.assets));
#else
    renderer.set_voxel_texture_files(birch_demo::voxel_texture_files(paths.assets));
#endif
    // Capture tests draw the same native menus as the interactive entry point.
#ifdef BIRCH_CAVERN_VERSION
    if (options.captureMenu == "title") {
        dangerous_cavern::draw_title(renderer,
            {static_cast<float>(renderer.width()),static_cast<float>(renderer.height())}, 0, BIRCH_CAVERN_VERSION);
        renderer.capture(options.capture);
        return 0;
    }
#endif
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
    const bool offlineAudio = !options.hazardRecording.empty() || !options.dangerRecording.empty();
    if (!options.audioOff && (offlineAudio || audio_backend_name() != std::string_view{"disabled"})) {
#ifdef BIRCH_CAVERN_VERSION
        const auto wandAudio = paths.assets / "games/dangerous_cavern/audio";
        const std::array actionSounds{
            AudioActionAsset{SoundCue::gameAction1, wandAudio / "wand-flux.wav"},
            AudioActionAsset{SoundCue::gameAction2, wandAudio / "wand-ice.wav"},
            AudioActionAsset{SoundCue::gameAction3, wandAudio / "wand-fire.wav"},
            AudioActionAsset{SoundCue::gameAction4, wandAudio / "enemy-giant.wav",22.F},
            AudioActionAsset{SoundCue::gameAction5, wandAudio / "enemy-burrower.wav",22.F},
            AudioActionAsset{SoundCue::gameAction6, wandAudio / "enemy-spore.wav",22.F},
            AudioActionAsset{SoundCue::gameAction7, wandAudio / "enemy-shade.wav",22.F},
            AudioActionAsset{SoundCue::gameAction8, wandAudio / "enemy-lightning.wav",22.F},
            AudioActionAsset{SoundCue::gameAction9, wandAudio / "player-hurt.wav"}};
#else
        const std::array actionSounds{
            AudioActionAsset{SoundCue::gameAction1, paths.assets / "games/birch_demo/audio/wand-release.wav"}};
#endif
        audio = std::make_unique<AudioMixer>(paths.assets / "engine/assets", birch_demo::hazardous_audio_loops(),
                                             paths.assets / "games/birch_demo/audio/hit-confirm.wav",
                                             actionSounds,
                                             paths.assets / "games/birch_demo/audio/hit-critical.wav");
        if (!offlineAudio)
            device = open_audio_device(*audio);
        if (!device && !offlineAudio) {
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
#ifdef BIRCH_CAVERN_VERSION
    const dangerous_cavern::Session cavern;
    std::optional<dangerous_cavern::Soundtrack> soundtrack;
    if (audio && !options.frames && options.capture.empty())
        soundtrack.emplace(paths.assets / "games/dangerous_cavern/audio", options.audioStats);
    StandaloneSession game{"Dangerous Cavern", BIRCH_CAVERN_VERSION,
        dangerous_cavern::starter_item_positions(), dangerous_cavern::starterYaw, dangerous_cavern::starterPitch,
        dangerous_cavern::cave_lighting, {},
        dangerous_cavern::atmosphere_lighting,
        [night = dangerous_cavern::Session::NightActors{}](WorldPlay &play,
            birch_demo::DangerousEncounters &encounters, const WorldCalendar &time, bool cycleEnabled) mutable {
            night.sync(play, encounters, time, cycleEnabled);
        }, dangerous_cavern::progression, dangerous_cavern::award_combat_experience};
    if (const auto shot = cavern.preview(options.cavernPreview))
        game.shot = StandaloneSession::Shot{shot->feet, shot->yaw, shot->pitch, shot->solarHour};
    game.groundSlide = dangerous_cavern::groundSlide;
    auto cavernContent = content;
    cavernContent.experience = dangerous_cavern::experienceRange;
    std::optional<dangerous_cavern::CharacterSave> character;
    bool testMode=false;
    if (!openingWalk && !options.frames && options.capture.empty()) {
        SDL_SetWindowTitle(renderer.window(), "Dangerous Cavern");
        const auto mode = dangerous_cavern::choose_title(renderer,gamepad,BIRCH_CAVERN_VERSION);
        if (!mode || *mode == dangerous_cavern::TitleChoice::exit) return 0;
        testMode = *mode == dangerous_cavern::TitleChoice::dungeonTest;
    }
    game.dungeonTest=testMode;
    game.soundtrack = soundtrack ? &*soundtrack : nullptr;
    if (!profile.empty() && !testMode) {
        character.emplace(profile / "character.sqlite3");
        cavernContent.experience = character->experience();
        const auto status = character->status();
        if (status != SaveSlotStatus::ok && status != SaveSlotStatus::missing)
            throw std::runtime_error("Dangerous Cavern: the character save could not be loaded. "
                                     "It was not changed. Use a different --profile to start separately.");
        if (!options.frames && options.capture.empty()) {
            game.saveExperience = [&](float xp) {
                if (character->save(xp) == SaveSlotStatus::ok)
                    return true;
                std::cerr << "Dangerous Cavern: could not update the character save; the previous save was kept.\n";
                return false;
            };
        }
    }
    // Render-only callers do not open a form or save progress.
    if (!openingWalk && !options.frames && options.capture.empty()) {
        std::optional<dangerous_cavern::DisciplineSlot> savedDiscipline;
        if (!profile.empty() && !testMode) {
            savedDiscipline.emplace(profile / "discipline.sqlite3");
            game.discipline = savedDiscipline->choice();
            if (!game.discipline && savedDiscipline->read.status != SaveSlotStatus::missing)
                throw std::runtime_error("Dangerous Cavern: the starting discipline could not be read. It was not changed.");
        }
        const auto previous = game.discipline ? std::optional{static_cast<std::size_t>(*game.discipline) - 1U}
                                              : std::nullopt;
        const auto choice = app::choose_form(renderer, gamepad,
            {"Choose your class", "Choose your starting weapon and ability. Gear is never class-locked.",
             dangerous_cavern::disciplineChoices, testMode ? "Enter the cavern" : "Enter Birch Brook", "Cancel"},
            previous);
        if (!choice)
            return 0;
        game.discipline = static_cast<dangerous_cavern::Discipline>(choice->value);
        if (savedDiscipline && !savedDiscipline->confirm(*game.discipline))
            throw std::runtime_error("Dangerous Cavern: could not save your class.");
    }
    using namespace dangerous_cavern;
    // Both instance shells need the same health range so travel preserves wounds.
    cavernContent.health = discipline_health(cavernContent.health, game.discipline.value_or(Discipline::magic));
    auto cave = game;
    cave.dungeon=true;
    cave.shot.reset();
    cave.spawnYaw=dungeon::spawnYaw;
    cave.spawnPitch=0.F;
    cave.lighting=dungeon::lighting;
    cave.encounters={};
    cave.atmosphere={};
    std::array travel{
        TravelSession{0,"Birch Brook",false,{},false},
        TravelSession{1,"Dangerous Cavern",false,{},testMode}
    };
    // Each run owns its actors, edits and clock. Only the player travels.
    // Keep the source suspended until the destination can actually receive it.
    std::array<std::optional<app::WorldSessionTask<SessionResult>>,2> runs;
    const bool interactive=!options.frames && options.capture.empty();
    const auto preview=options.cavernPreview;
    const bool openingPreview=openingWalk||preview=="opening-entry"||preview=="opening-overlook"||preview=="opening-bank";
    const bool dungeonPreview=openingPreview||preview=="descent-overlook"||preview=="descent-gallery"||preview=="descent-basin"||preview=="descent-boss"||preview=="dungeon"||preview=="cistern"||preview=="quarry"||preview=="upper-works"||preview=="zipline"||preview=="damage-feedback";
    cave.cavernDescent=!openingPreview&&(preview.empty()||preview=="dungeon"||preview.starts_with("descent-"));
    if(cave.cavernDescent) {cave.spawnYaw=1.51F;cave.lighting=opening::descent_lighting;}
    if ((!interactive || openingWalk) && dungeonPreview) {
        cave.discipline=Discipline::magic;
        cave.dungeonTest=true;
        travel[1].seedTestKit=!openingPreview;
        if (openingPreview) {
            cave.openingStudy=true;
            cave.dungeonTest=false;
            cave.lighting=opening::lighting;
            cave.spawnYaw=1.51F;
            if (preview=="opening-entry") cave.shot=StandaloneSession::Shot{opening::spawn,1.51F,.02F,{}};
            if (preview=="opening-overlook") cave.shot=StandaloneSession::Shot{opening::overlook,1.56F,.20F,{}};
            if (preview=="opening-bank") cave.shot=StandaloneSession::Shot{opening::bank,-1.68F,-.16F,{}};
        }
        if (preview=="descent-overlook") cave.shot=StandaloneSession::Shot{opening::overlook,1.56F,.20F,{}};
        if (preview=="descent-gallery") cave.shot=StandaloneSession::Shot{dungeon::at(106,51,139),0.22F,-.03F,{}};
        if (preview=="descent-basin") cave.shot=StandaloneSession::Shot{dungeon::at(140,30,106),1.00F,-.08F,{}};
        if (preview=="descent-boss") cave.shot=StandaloneSession::Shot{dungeon::at(171,22,67),1.58F,-.02F,{}};
        if (preview=="cistern") cave.shot=StandaloneSession::Shot{dungeon::at(132,29,170),-.46F,-.06F,{}};
        if (preview=="quarry") cave.shot=StandaloneSession::Shot{dungeon::at(203,53,155),-1.78F,0.F,{}};
        if (preview=="upper-works") cave.shot=StandaloneSession::Shot{dungeon::at(213,82,59),-1.55F,0.F,{}};
        if (preview=="damage-feedback") cave.shot=StandaloneSession::Shot{dungeon::at(181,53,158),3.14159265F,.04F,{}};
        if (preview=="zipline") cave.shot=StandaloneSession::Shot{dungeon::at(70,91,140),1.22F,-.33F,{}};
    }
    std::size_t active=testMode || dungeonPreview ? 1U : 0U;
    const auto mountSession = [&](std::size_t slot) {
        auto spec=slot && (openingPreview||cave.cavernDescent) ? WorldMount{WorldDefinition{opening::scene(cave.cavernDescent)},opening::bounds} :
            slot ? WorldMount{dungeon::load_pack(paths.packs / dungeon::packName),dungeon::bounds} :
            WorldMount{dangerous_cavern::load(paths.packs / dangerous_cavern::packName),
                       dangerous_cavern::playable_bounds()};
        runs[slot].emplace(run_world_session(options, renderer, shaders, paths.assets, WorldMode::peaceful,
            preferences, gamepad, cavernContent, audio.get(), ++audioSession,
            std::move(spec), false, false, false, slot ? &cave : &game, &travel[slot]));
    };
    const auto select = [&](std::size_t slot) { renderer.set_terrain_layer(travel[slot].layer); };
    travel[0].seedPlayKit = active == 0;
    select(active);
    mountSession(active);
    SessionResult result{};
    for (;;) {
        select(active);
        auto &current=*runs[active];
        current.resume();
        if (current.done()) { result=current.result(); break; }
        if (current.yielded().stop!=app::SessionStop::travel)
            continue;
        const auto next=1U-active;
        if (audio) audio->publish({},selected.settings.sound);
        select(next);
        app::draw_instance_loading(renderer,travel[next].destination);
        const bool cold=!runs[next];
        try {
            if (cold) {
                // Only the initial test session grants its kit.
                travel[next].seedTestKit=false;
                if (next==0 && testMode) {
                    const auto route=cave_waypoints();
                    const auto feet=route[route.size()-2];
                    const auto toward=route.back()-feet;
                    game.shot=StandaloneSession::Shot{feet,std::atan2(toward.x,toward.z),0.F,{}};
                }
                mountSession(next);
                runs[next]->resume();
                if (runs[next]->done()) { result=runs[next]->result(); break; }
            }
            auto *source=current.yielded().world;
            auto *destination=runs[next]->yielded().world;
            if (source->transfer_player_to(*destination)==PlayerTransferResult::success) {
                travel[active].failure={};
                travel[next].arrivalSlot=std::exchange(travel[active].arrivalSlot,std::nullopt);
                active=next;
                continue;
            }
            std::cerr << "Birch: instance transfer refused for " << travel[next].destination << '\n';
        } catch (const std::exception &e) {
            std::cerr << "Birch: could not prepare instance: " << e.what() << '\n';
        }
        if (cold) runs[next].reset();
        travel[active].failure="Could not enter destination";
    }
    // Tear down each suspended terrain sink against its own renderer layer.
    for (std::size_t n=0;n<runs.size();++n) {
        select(n);
        runs[n].reset();
    }
    renderer.set_terrain_layer(0);
    if (audio && options.audioStats)
        print_audio_stats(*audio);
    return result == SessionResult::replayIncomplete || result == SessionResult::saveFailed ? 1 : 0;
#else
    auto mode = options.mode.value_or(WorldMode::peaceful);
    auto hazardous = options.hazardous;
    auto dangerous = options.dangerous;
    auto tideglass = options.tideglass;
    bool pick = !hazardous && !dangerous && !tideglass && !options.mode && !options.replay && !options.tour && !options.frames &&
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
            tideglass = choice->tideglass;
            dangerous = choice->dangerous;
            hazardous = !dangerous && !tideglass && !choice->legacyMode;
            mode = choice->legacyMode.value_or(WorldMode::peaceful);
        }
        // Session ownership ends before the picker draws another frame.
        const auto hazardContent = hazardous
            ? std::optional{load_player_content(paths.assets / "games/birch_demo/hazardous_content.lua")}
            : std::nullopt;
        auto mount = load_demo_world_pack(paths.packs, mode, hazardous, dangerous, options.hazardDensity, tideglass);
        auto run = run_world_session(options, renderer, shaders, paths.assets, mode, preferences, gamepad,
            hazardContent ? *hazardContent : content, audio.get(), ++audioSession,
            std::move(mount), hazardous, dangerous, tideglass);
        run.resume();
        const auto result = run.result();
        if (audio && options.audioStats)
            print_audio_stats(*audio);
        if (result != SessionResult::returnToPicker)
            return result == SessionResult::replayIncomplete ? 1 : 0;
        options.trace.clear();
        pick = true;
    }
#endif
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
#ifdef BIRCH_CAVERN_VERSION
            std::cout << "Dangerous Cavern " BIRCH_CAVERN_VERSION " | Birch " BIRCH_VERSION "\n";
#else
            std::cout << "Birch " BIRCH_VERSION " | world playtest\n";
#endif
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--help") {
#ifdef BIRCH_CAVERN_VERSION
            std::cout << "dangerous_cavern [--profile DIRECTORY] [--audio-off] "
                         "[--capture-menu title --capture FILE] "
                         "[--frames N --capture FILE --cavern-preview town|brook|woods|woods-night|valley|mouth|interior|ridge|dungeon]\n";
#else
            std::cout
                << "world_playtest [--peaceful | --mini | --xtreme | --mountain-vista | --laboratory | --hazardous | --dangerous] [--replay | "
                   "--sprint-replay | --tour] [--frames N] "
                   "[--terrain-quality standard|high|ultra] [--haze normal|light|clear|off] "
                   "[--detail-radius 2-8] [--stream-workers 2-16] [--upload-mib 1-8] "
                   "[--view-distance METRES] [--distant-lod alpha|fine|stepped] [--vista-flight-benchmark] "
                   "[--near-only] [--ridge-view | --vista-overlook] "
                   "[--profile DIRECTORY] [--capture FILE] [--capture-menu picker|pause|distance|confirm] "
                   "[--capture-pond shore|underwater|creek|creek-later|creek-night|creek-console|creek-console-night|loon-dive] [--capture-resident NAME] "
                   "[--capture-lab hall|leap|breath|dive|overlap|map|bag|jump-lane|basin|shovel] "
                   "[--audio-off] [--audio-mono] [--audio-stats] [--trace FILE] "
                   "[--record-hit-lane DIRECTORY] [--record-hazardous-textures DIRECTORY] [--record-dangerous DIRECTORY]\n";
#endif
            return 0;
        }
        return play_world(parse(argc, argv));
    } catch (const std::exception &error) {
        std::cerr << "World: " << error.what() << '\n';
        return 1;
    }
}
