#include "world_host.hpp"
#include "../games/birch_demo/audio/hazardous_audio.hpp"
#include "../games/birch_demo/berry_objective.hpp"
#include "../games/birch_demo/dangerous_walkthrough.hpp"
#include "../games/birch_demo/gullrock_sky.hpp"
#include "../games/birch_demo/gullrock_visual.hpp"
#include "../games/birch_demo/gullrock_weather.hpp"
#include "../games/birch_demo/hazard_rules.hpp"
#include "../games/birch_demo/hazard_soundscape.hpp"
#include "../games/birch_demo/hazard_texture_tour.hpp"
#include "../games/birch_demo/hazard_walkthrough.hpp"
#include "../games/birch_demo/lab_burst.hpp"
#include "../games/birch_demo/lab_objective.hpp"
#include "../games/birch_demo/rainwatch_visual.hpp"
#include "../games/birch_demo/voxel_textures.hpp"
#include "../games/birch_demo/world_catalog.hpp"
#include "../games/birch_demo/world_packs.hpp"
#include "birch/path.hpp"
#include "graphics_lab.hpp"
#include "gullrock_hud.hpp"
#include "walkthrough_audio.hpp"
#ifdef BIRCH_ALPHA_CONSOLE
#include "alpha_console.hpp"
#endif
#include "birch/script.hpp"
#include "birch/render.hpp"
#include "birch/world_play.hpp"
#include "world_figures.hpp"
#include "terrain_visuals.hpp"
#include "terrain_budget.hpp"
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
#include "projectile_visual.hpp"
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

using Options = app::HostOptions;
using SessionResult = app::SessionResult;
using TravelSession = app::TravelSession;
using StandaloneSession = app::StandaloneSession;
using WorldMount = app::WorldMount;
using WorldPaths = app::WorldPaths;

Options parse_impl(int argc, char *argv[], bool validateDemoCaptureMenu,
                   const app::ExtraOptionParser &extraOption) {
    Options options;
    for (int i = 1; i < argc; ++i) {
        const std::string_view option = argv[i];
        if (extraOption && extraOption(i, argc, argv))
            continue;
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
        else if (option == "--still") options.cleanStill=true;
        else if (option == "--still-hour" && i+1<argc) {
            const auto h=std::stoi(argv[++i]);
            if(h<0 || h>23) throw std::invalid_argument("Invalid capture hour");
            options.stillHour=static_cast<unsigned>(h);
        } else if (option=="--still-camera" && i+7<argc) {
            const auto point=[&](){return Vec3{std::stof(argv[++i]),std::stof(argv[++i]),std::stof(argv[++i])};};
            const auto eye=point(),target=point();
            const float angle=std::stof(argv[++i]);
            if(!finite(eye) || !finite(target) || lengthSquared(eye-target)<.01F || !(angle>=30 && angle<=105))
                throw std::invalid_argument("Invalid capture camera");
            options.stillCamera=CameraPose{eye,normalized(target-eye)};
            options.stillFov=angle;
        } else if (option == "--near-only")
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
            else if (mode == "relief")
                options.distantLod = DistantLod::relief;
            else
                throw std::invalid_argument("--distant-lod requires alpha, fine, stepped, or relief");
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
        } else if (option == "--rainwatch-bend") {
            options.rainwatch = true;
        } else if (option == "--gullrock-light") {
            options.gullrock = true;
        } else if (option == "--record-gullrock" && i + 1 < argc) {
            options.gullrock = true;
            options.gullrockRecording = path_from_utf8(argv[++i]);
            if (options.gullrockRecording.empty())
                throw std::invalid_argument("--record-gullrock expects a new directory");
        } else if (option == "--weather-second" && i + 1 < argc) {
            const std::string_view value = argv[++i];
            auto &second = options.weatherSecond.emplace();
            const auto [end, error] =
                std::from_chars(value.data(), value.data() + value.size(), second);
            if (error != std::errc{} || end != value.data() + value.size() || second > 480)
                throw std::invalid_argument("--weather-second expects 0 to 480");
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
    if (options.weatherSecond && (!options.weather_world() || !options.frames))
        throw std::invalid_argument("--weather-second requires a weather world and --frames");
    if (!options.gullrockRecording.empty() && (options.frames || !options.capture.empty()))
        throw std::invalid_argument("--record-gullrock needs its own recording run");
    if (options.weather_world() &&
        ((options.rainwatch && options.gullrock) || options.hazardous || options.dangerous || options.mode ||
         options.replay || options.tour || !options.captureMenu.empty() ||
         !options.capturePond.empty() || !options.captureLab.empty() ||
         !options.captureResident.empty() || !options.hitRecording.empty() ||
         !options.dangerRecording.empty() || !options.hazardRecording.empty() || options.stillHour))
        throw std::invalid_argument("Select one weather world with its own solar angle and route");
    if (options.dangerous && (options.hazardous || options.mode || options.replay || options.tour ||
                              !options.captureMenu.empty() || !options.capturePond.empty() ||
                              !options.captureLab.empty() || !options.captureResident.empty() ||
                              !options.hitRecording.empty()))
        throw std::invalid_argument("Dangerous Realm uses its own world and route");
    if ((options.cleanStill || options.stillCamera || options.stillHour) && (!options.frames || options.capture.empty()))
        throw std::invalid_argument("Stills require --frames and --capture");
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
    if (validateDemoCaptureMenu && !options.captureMenu.empty() &&
        (options.capture.empty() || options.replay || options.tour || options.frames ||
         (options.captureMenu != "picker" && options.captureMenu != "pause" &&
          options.captureMenu != "distance" && options.captureMenu != "confirm")))
        throw std::invalid_argument(
            "--capture-menu requires picker, pause, distance or confirm, plus --capture FILE");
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
        (!options.frames || options.replay || options.tour || options.hazardous ||
         options.dangerous || options.weather_world() ||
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

using app::TerrainVisuals;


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

void draw_focus(DrawList &ui, const WorldAim &aim, float width, float height, std::string_view label,
                bool keyedProps) {
    if (aim.pickup != PickupAvailability::none) {
        ui::ActionPrompt{}.draw(ui, {width,height}, aim.name, "Pick up", label,
                                aim.pickup == PickupAvailability::hands_full ? "Hands full" : "");
        return;
    }
    if (keyedProps && aim.interactable) {
        ui::ActionPrompt{}.draw(ui, {width,height}, aim.name,
                                aim.detail.empty() ? "Interact" : aim.detail, label);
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

void print_audio_stats_impl(const AudioMixer &mix) {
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


// Per-mount state. If the game cancels a transfer and retries, its original
// request is still intact. Keep the spawn motor live as the last safe fallback.
struct ColdArrival {
    std::optional<app::TravelPose> target{}, fallback{};
    std::optional<Clock::time_point> deadline{};

    [[nodiscard]] bool ready(WorldPlay &play, WorldBounds bounds, float &yaw, float &pitch) {
        const auto pose = *target;
        const auto feet = pose.feet;
        // Guard conversion to terrain cells even for a malformed game save.
        const auto inRange = [](float n) { return std::abs(n) <= 100000.F; };
        const auto cell = [](float n) {
            return static_cast<std::int64_t>(std::floor(n / kWorldVoxelSize));
        };
        bool moved = false;
        if (inRange(feet.x) && inRange(feet.y) && inRange(feet.z) &&
            std::isfinite(pose.yaw) && std::isfinite(pose.pitch)) {
            const CellCoord at{cell(feet.x), cell(feet.y), cell(feet.z)};
            if (bounds.contains(at)) {
                if (!deadline) {
                    play.stream_actor_positions(std::span{&feet, 1});
                    deadline = Clock::now() + std::chrono::seconds(12);
                }
                if (play.terrain().ready_around(at))
                    moved = play.relocate_actor(play.player_handle(), feet);
                else if (Clock::now() < *deadline)
                    return false;
            }
        }
        play.stream_actor_positions({});
        deadline.reset();
        target.reset();
        if (moved) {
            yaw = pose.yaw;
            pitch = pose.pitch;
        } else if (fallback && fallback->feet != feet) {
            target = std::exchange(fallback, std::nullopt);
            return false;
        }
        return true;
    }
};

app::WorldSessionTask<SessionResult> run_world_session(const Options &options, Renderer &renderer,
                                const std::filesystem::path &shaders, const std::filesystem::path &assets,
                                WorldMode mode,
                                app::PreferencesStore &preferences, app::WorldGamepad &gamepad,
                                const PlayerContent &content, AudioMixer *audio, std::uint64_t session,
                                WorldMount mount, bool hazardous, bool dangerous,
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
    const bool recordIsland = !options.gullrockRecording.empty();
    const bool scripted = options.replay || options.tour || !options.hitRecording.empty() ||
                          runHazardRoute || recordDanger || recordIsland;
    const bool demoAuthored = hazardous;
    const std::string title(standalone          ? standalone->title
                            : options.gullrock  ? "Gullrock Light"
                            : options.rainwatch ? "Rainwatch Bend"
                            : dangerous         ? "Dangerous Realm"
                            : hazardous         ? "Hazardous Realm"
                                                : app::mode_name(mode));
    const auto statusTitle = standalone
        ? title + " " + std::string(standalone->version)
        : app::status_title(title, BIRCH_HUD_VERSION);
    if (auto *window = renderer.window()) {
        const auto caption = standalone ? statusTitle : "Birch " BIRCH_VERSION " - " + title;
        SDL_SetWindowTitle(window, caption.c_str());
    }
    if (standalone && standalone->loading)
        standalone->loading(renderer,travel?travel->destination:title,"Preparing terrain");
    else if (travel)
        app::draw_instance_loading(renderer, travel->destination);
    else
        app::draw_loading(renderer, title, "Preparing terrain");
    const auto distantLod = options.distantLod.value_or(standalone ? standalone->distantLod : DistantLod::fine);
    TerrainVisuals visuals(renderer, distantLod, standalone && distantLod == DistantLod::relief
        ? standalone->distantStructures : std::span<const DistantStructure>{});
    const auto quality = preferences.current.quality;
    const auto workerChoice = preferences.current.workerChoice;
    auto tuning = terrain_config(mode, quality);
    constexpr std::size_t MiB = 1024U * 1024U;
    if (demoAuthored)
        tuning.column_bytes = birch_demo::kHazardousColumnWorkerBytes;
    if (options.weather_world())
        tuning.column_bytes = 24U * MiB;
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
    if (standalone && standalone->prefetchReserveBytes) {
        tuning.prefetch_reserve_bytes = standalone->prefetchReserveBytes;
        tuning.spawn_visual_radius = std::min(tuning.radii.prefetch, 3);
    }
    const auto videoMemory = local_video_memory();
    if (!options.detailRadius && mode != WorldMode::mini && mode != WorldMode::laboratory)
        tuning.gpu_bytes = app::terrain_gpu_budget(tuning, videoMemory, Renderer::terrain_allocation_bytes(1));
    // The standalone game opts in with its own tuning. Other Birch Demo
    // worlds and mounts keep their original inputs and collision shape.
    const auto slide = standalone ? standalone->groundSlide : std::nullopt;
    std::unique_ptr<app::StandaloneGameAdapter> adapter =
        standalone && standalone->createAdapter ? standalone->createAdapter() : nullptr;
    auto *replica = adapter ? adapter->replica() : nullptr;
    app::ReplicaFrame replicaFrame;
    std::optional<std::size_t> replicaSlot;
    std::optional<GrowthTick> playedReplicaHit, playedReplicaHurt;
    bool remoteWorldChanged = false;
    struct AdapterTeardown {
        app::StandaloneGameAdapter *adapter{};
        ~AdapterTeardown() {
            if (adapter)
                adapter->on_world_teardown();
        }
    };
    const auto mountBounds = mount.playableWindow.value_or(mount.definition.bounds());
    ColdArrival arrival;
    if (travel && !replica)
        arrival = {travel->resume, travel->fallback};
    WorldPlay play(std::move(mount.definition), &visuals, tuning, content, mount.playableWindow, slide,
                   arrival.target ? 1U : 0U);
    AdapterTeardown adapterTeardown{adapter.get()};
    std::optional<birch_demo::VistaZipline> vistaZipline;
    if (!hazardous && !dangerous && mode == WorldMode::mountainVista)
        vistaZipline.emplace(play);
    std::optional<birch_demo::VistaPlane> vistaPlane;
    app::VistaPlanePresentation planeArt;
    app::VistaPlanePilot planePilot;
    birch_demo::VistaPlane::Input flightInput;
    if (vistaZipline)
        vistaPlane.emplace(play);
    std::optional<birch_demo::DangerousEncounters> encounters;
    std::optional<birch_demo::DangerousItems> dangerousItems;
    if (standalone)
        encounters.emplace(play, std::span<const Vec3>{});
    else if (dangerous)
        encounters.emplace(play);
    if (standalone && !adapter && standalone->combatExperience)
        play.on_hit_confirmed([&](const EntityRegistry &, const EntityHitConfirmed &hit,
                                  GameplayRules::Commands &out) {
            standalone->combatExperience(play, *encounters, hit, out);
        });
    const auto itemTargets = [&]() -> std::span<const HitBox> {
        if (adapter)
            return adapter->hit_boxes(play, *encounters);
        return encounters->hit_boxes(play);
    };
    const auto encounterName = [&](EntityHandle handle) -> std::string_view {
        if (adapter)
            return adapter->encounter_name(handle, *encounters);
        return encounters->name(handle);
    };
    const auto encounterLight = [&](Vec3 eye, float alpha) -> std::optional<PointLight> {
        if (adapter)
            return adapter->encounter_light(play, *encounters, eye, alpha);
        return encounters->cast_light(play, eye, alpha);
    };
    if (adapter) {
        adapter->on_world_created(play, content, *encounters, dangerousItems, itemTargets, travel);
    } else if (encounters)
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
    unsigned hazardFrames = 0, recordedFrames = 0;
    birch_demo::DangerousWalkthrough dangerWalk{recordDanger && SDL_getenv("BIRCH_CAPTURE_PAGE_QA") != nullptr};
    std::optional<birch_demo::HazardSoundscape> hazardSound;
    if (demoAuthored)
        hazardSound.emplace(play.definition());
    const auto &recordingPath = recordIsland ? options.gullrockRecording
                                : recordDanger ? options.dangerRecording
                                               : options.hazardRecording;
    if (!recordingPath.empty() && !std::filesystem::create_directory(recordingPath))
        throw std::invalid_argument("Walkthrough needs a new directory");
    std::optional<app::WalkthroughAudio> walkthroughAudio;
    if (!recordingPath.empty() && audio)
        walkthroughAudio.emplace(recordingPath / "walkthrough.wav");
    const TerrainViews terrainViews{play.definition()};
    const auto presentation = play.definition().terrain_presentation();
    const auto sampleMap = [&](app::WorldMap &map, Vec3 feet) {
        const auto bounds = mode == WorldMode::mini ? scene_bounds(true) : terrainViews.bounds();
        const auto [source, revision] = standalone && standalone->navigation
            ? standalone->navigation(feet) : std::pair<TerrainViews, std::uint64_t>{terrainViews, 0};
        map.refresh_background(source, bounds, feet, presentation.mapCells,
                               play.definition().landmarks(), revision);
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
    auto *controlsPage = adapter ? adapter->bindings(preferences.current.keyBindings) : nullptr;
    const auto physical = [&](SDL_Scancode code) { return controlsPage ? controlsPage->key(code) : code; };
    const auto keyName = [&](SDL_Scancode code) { return SDL_GetScancodeName(physical(code)); };
    const auto panelKeys = [&](bool controller) -> app::PanelKeys {
        if (!controlsPage)
            return {};
        return controller ? app::PanelKeys{"Back", gamepad.button_label(SDL_GAMEPAD_BUTTON_NORTH, "Y")}
                          : app::PanelKeys{keyName(SDL_SCANCODE_M), keyName(SDL_SCANCODE_B)};
    };
    auto drawnPanelKeys = panelKeys(false);
    auto &settings = preferences.current.settings;
    auto &fov = preferences.current.fov;
    app::SettingEditor editor;
    if (standalone && controlsPage)
        editor.group_settings(renderer, replica != nullptr, !fixedSolarHour.has_value());
    app::WorldConsole console;
    WorldClock worldClock;
    const auto syncStandAlone = [&] {
        if (standalone && standalone->encounters && play.ready())
            standalone->encounters(play, *encounters, worldClock.calendar(play.time()), settings.dayNight);
        if (adapter && play.ready())
            adapter->sync_encounters(play, worldClock.calendar(play.time()), settings.dayNight);
    };
    bool running = true, paused = capturePause, diagnostics = options.diagnostics, jump = false,
         use = false, slidePressed = false, returnToPicker = false;
    std::optional<ItemUseRequest> useHeld;
    std::optional<AbilityRequest> useAbility;
    app::HeldPrimaryClick heldClick;
    std::optional<ItemUseRequest> releaseHeld;
    std::optional<CameraPose> sequencePose;
    const auto clearPrimary = [&] {
        heldClick.clear();
        releaseHeld.reset();
        if (useHeld && useHeld->phase == ItemInputPhase::press)
            useHeld.reset();
        play.cancel_item_release();
    };
    const auto cancelHeld = [&] {
        if (adapter) adapter->cancel_gameplay_input();
        if (adapter && !replica) adapter->stow_tool();
        clearPrimary();
    };
    std::optional<TerrainToolRequest> useTool;
    birch::ui::ActionBar actionBar;
    const auto primaryMouse = [&]() -> Uint8 {
        if (adapter)
            return adapter->primary_mouse_button(settings, dangerousItems ? &*dangerousItems : nullptr,
                                                 actionBar.selected_slot());
        return SDL_BUTTON_LEFT;
    };
    float yaw = dangerous ? 0.F : .45F, pitch = dangerous ? .065F : .10F, fps = 60;
    const auto selectArrivalItem = [&] {
        if (travel && travel->arrivalFacing) {
            yaw = travel->arrivalFacing->yaw;
            pitch = travel->arrivalFacing->pitch;
            travel->arrivalFacing.reset();
        }
        if (travel && travel->arrivalSlot) {
            actionBar.move_selection(static_cast<int>(*travel->arrivalSlot) -
                                     static_cast<int>(actionBar.selected_slot()));
            travel->arrivalSlot.reset();
        }
    };
    const auto worldSlots = [&] {
        auto slots = app::world_action_slots(play);
        if (replica) {
            replica->describe_slots(slots);
            return slots;
        }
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
        return slots;
    };
    const auto activateAction = [&](birch::ui::ActivateAction action, Vec3 aim) {
        useHeld = app::item_request(action);
        useHeld->aim = aim;
    };
    constexpr float actionBarBottom = 48.F;
    bool barPointer = false;
    const bool roundedBars = standalone && standalone->roundedBars;
    const auto playerUi = options.weather_world() ? app::PlayerUiVisibility{false, false, false}
                                                  : app::world_ui_visibility(mode);
    auto playerPanel = app::PlayerPanel::closed;
    app::ModalInput modalInput;
    auto *const sessionWindow = renderer.window();
    const auto windowId = sessionWindow ? SDL_GetWindowID(sessionWindow) : 0U;
    app::WorldMap playerMap;
    const auto closeConsole = [&] {
        console.open = false;
        console.clear_input();
        if (renderer.window())
            SDL_StopTextInput(renderer.window());
    };
    if (!replica && !scripted && !options.frames && !capturePause && !captureScene)
        SDL_SetWindowRelativeMouseMode(renderer.window(), true);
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
            if (options.stillHour) (void)worldClock.set_hour(play.time(), *options.stillHour);
            else if (shot->solarHour)
                (void)worldClock.set_hour(play.time(), *shot->solarHour);
        }
    }
    const auto resetWeatherView = [&] {
        if (options.weather_world()) {
            yaw = options.gullrock ? birch_demo::gullrock::yaw : -1.57079633F;
            pitch = options.gullrock ? birch_demo::gullrock::pitch : .11F;
        }
    };
    resetWeatherView();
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
        if (play.definition().landmarks().size() < 3 ||
            play.definition().landmarks()[2].waypoints.size() < 2)
            throw std::invalid_argument("--ridge-view requires the Peaceful ridge trail");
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
    if (options.weatherSecond)
        captureTick = *options.weatherSecond * kWorldTicksPerSecond;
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
    DrawList flashlightScratch, behindTransparentTerrain, scene, foreground;
    auto ui = app::make_world_ui();
    CloudLayer cloudLayer;
    birch_demo::gullrock::WeatherClock weatherClock;
    if (recordIsland)
        weatherClock.toggle(0);
    const auto solarTick = [&](GrowthTick playTick) {
        return options.gullrock ? weatherClock.solar_tick(playTick) : playTick;
    };
    const auto weatherProfile = play.definition().weather_profile();
    const auto weatherSetting = options.gullrock ? birch_demo::rainwatch::Setting::coast
                              : standalone ? birch_demo::rainwatch::Setting::valley
                                           : birch_demo::rainwatch::Setting::oxbow;
    const auto weatherOffset = standalone && standalone->shot ? standalone->shot->weatherOffset : 0U;
    app::GraphicsLab graphicsLab{standalone ? "DangerousCavern" : "World",
                                 standalone ? standalone->gameGraphics : GraphicsProfile{},
                                 standalone && standalone->zoneGraphics ? standalone->zoneGraphics
                                                                        : mount.graphics,
                                 options.gullrock};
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
    bool presentedWorld = false;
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
    auto shotInteraction = standalone && standalone->shot ? standalone->shot->interactAt : std::nullopt;
    auto shotWalk = standalone && standalone->shot ? standalone->shot->walk : std::span<const Vec3>{};
    while (running) {
        if (replica) {
            const auto oldPhase = replicaFrame.phase;
            replicaFrame = replica->poll(play);
            if (replicaFrame.phase == app::ReplicaPhase::worldChanged ||
                replicaFrame.phase == app::ReplicaPhase::unavailable) {
                remoteWorldChanged = replicaFrame.phase == app::ReplicaPhase::worldChanged;
                returnToPicker = !remoteWorldChanged;
                break;
            }
            if (replicaFrame.resetLook) {
                yaw = replicaFrame.yaw;
                pitch = replicaFrame.pitch;
            }
            if (replicaFrame.selectedSlot && replicaSlot != replicaFrame.selectedSlot) {
                actionBar.move_selection(static_cast<int>(*replicaFrame.selectedSlot) -
                                         static_cast<int>(actionBar.selected_slot()));
                replicaSlot = replicaFrame.selectedSlot;
            }
            if (oldPhase != replicaFrame.phase) {
                const bool capture = replicaFrame.phase == app::ReplicaPhase::active && !paused && !barPointer &&
                    playerPanel == app::PlayerPanel::closed && SDL_GetKeyboardFocus() == sessionWindow;
                SDL_SetWindowRelativeMouseMode(sessionWindow, capture);
                if (!capture)
                    replica->controls(false);
            }
        }
        auto *gameBag=adapter && play.ready() && !arrival.target ? adapter->inventory(play) : nullptr;
        auto *modal = adapter ? adapter->modal() : nullptr;
        const bool canPresent = play.ready() && !arrival.target && !paused && !console.open &&
            (!replica || replicaFrame.phase == app::ReplicaPhase::active);
        if (modal && modal->active() && (!canPresent || (playerPanel != app::PlayerPanel::closed &&
                                                       playerPanel != app::PlayerPanel::modal)))
            modal->dismiss();
        if (playerPanel == app::PlayerPanel::modal && (!modal || !modal->active())) {
            playerPanel = app::PlayerPanel::closed;
            SDL_SetWindowRelativeMouseMode(sessionWindow, canPresent && SDL_GetKeyboardFocus() == sessionWindow);
        } else if (playerPanel == app::PlayerPanel::closed && modal && modal->active()) {
            cancelHeld();
            modalInput.presented(false);
            playerPanel = app::PlayerPanel::modal;
            jump = use = barPointer = slidePressed = false;
            useHeld.reset();
            releaseHeld.reset();
            useTool.reset();
            useAbility.reset();
            SDL_SetWindowRelativeMouseMode(sessionWindow, false);
        }
        if (gameBag) {
            (void)actionBar.set_order(gameBag->order);
            // Consume a close request between input batches. The click or pad
            // press that committed the bag action belongs only to the panel.
            if (gameBag->requestClose) {
                gameBag->requestClose = gameBag->requestOpen = false;
                if (playerPanel == app::PlayerPanel::bag) {
                    cancelHeld();
                    playerPanel = app::PlayerPanel::closed;
                    barPointer = jump = use = false;
                    useHeld.reset();
                    useTool.reset();
                    useAbility.reset();
                    SDL_SetWindowRelativeMouseMode(sessionWindow, !paused && !console.open &&
                        SDL_GetKeyboardFocus() == sessionWindow &&
                        (!replica || replicaFrame.phase == app::ReplicaPhase::active));
                }
            } else if (!paused && !console.open && gameBag->requestOpen) {
                gameBag->requestOpen=false;
                cancelHeld();
                playerPanel=app::PlayerPanel::bag;
                barPointer=jump=use=false;
                useHeld.reset();
                SDL_SetWindowRelativeMouseMode(sessionWindow,false);
            }
        }
        const auto replicaControls = [&] {
            return replica && replicaFrame.phase == app::ReplicaPhase::active && play.ready() &&
                   !paused && !barPointer && !console.open && playerPanel == app::PlayerPanel::closed &&
                   SDL_GetKeyboardFocus() == sessionWindow && SDL_GetWindowRelativeMouseMode(sessionWindow);
        };
        if (replica)
            replica->controls(replicaControls());
        const auto notifyReplicaSlot = [&](std::size_t previousSlot) {
            if (replica && replicaFrame.phase == app::ReplicaPhase::active &&
                SDL_GetKeyboardFocus() == sessionWindow && previousSlot != actionBar.selected_slot())
                replica->act(app::ReplicaAction::selectSlot, yaw, pitch, actionBar.selected_slot());
        };
        const auto traceFrameStart = (trace.active() || diagnostics) ? Clock::now() : Clock::time_point{};
        auto phaseStart = traceFrameStart;
        app::TraceFrameTiming frameTiming{};
        const auto beforeSettings = preferences.current;
        if (editor.trial && !editor.trial->remaining(SDL_GetTicks()))
            editor.finish_trial(renderer.window(), settings, false);
        bool settingsInput = false;
        bool traceMarker = false;
        bool inspectPressed = false;
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            ++frameTiming.events;
            if (event.type == SDL_EVENT_QUIT ||
                (replica && event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED && event.window.windowID == windowId))
                running = false;
            if (replica && !running)
                break;
            if (scripted || captureLab || options.vistaFlightBenchmark || arrival.target)
                continue;
            if ((!paused && !console.open && playerPanel == app::PlayerPanel::closed) ||
                event.type == SDL_EVENT_KEY_UP || event.type == SDL_EVENT_WINDOW_FOCUS_LOST)
                if (graphicsLab.event(event))
                    continue;
            if (event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN ||
                (event.type == SDL_EVENT_GAMEPAD_AXIS_MOTION && std::abs(int(event.gaxis.value)) > 14000))
                lastInputGamepad = true;
            else if (event.type == SDL_EVENT_KEY_DOWN || event.type == SDL_EVENT_MOUSE_BUTTON_DOWN ||
                     (event.type == SDL_EVENT_MOUSE_MOTION &&
                      std::abs(event.motion.xrel) + std::abs(event.motion.yrel) > 4.F))
                lastInputGamepad = false;
            if (!paused && !console.open && gameBag && playerPanel==app::PlayerPanel::bag &&
                event.type==SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
                SDL_Scancode key=SDL_SCANCODE_UNKNOWN;
                if (event.gbutton.button==SDL_GAMEPAD_BUTTON_WEST) key=SDL_SCANCODE_X;
                if (event.gbutton.button==SDL_GAMEPAD_BUTTON_DPAD_LEFT) key=SDL_SCANCODE_LEFT;
                if (event.gbutton.button==SDL_GAMEPAD_BUTTON_DPAD_RIGHT) key=SDL_SCANCODE_RIGHT;
                if (event.gbutton.button==SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) key=SDL_SCANCODE_TAB;
                if (event.gbutton.button==SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) key=SDL_SCANCODE_J;
                if (event.gbutton.button==SDL_GAMEPAD_BUTTON_RIGHT_STICK) key=SDL_SCANCODE_DELETE;
                if (key!=SDL_SCANCODE_UNKNOWN) {gameBag->input(event,key,{});continue;}
            }
            if (controlsPage && !paused && !console.open &&
                (event.type == SDL_EVENT_KEY_DOWN || event.type == SDL_EVENT_KEY_UP))
                event.key.scancode = controlsPage->translate(event.key.scancode);
            // Gamepad buttons become semantic default codes. They bypass the
            // physical keyboard map so rebinding F cannot move the pad action.
            const bool gamepadButton = event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN;
            gamepad.translate(event, console.open || paused || playerPanel != app::PlayerPanel::closed,
                              paused && editor.pages.enabled);
            if (adapter && (event.type == SDL_EVENT_GAMEPAD_REMOVED ||
                            event.type == SDL_EVENT_WINDOW_FOCUS_LOST))
                adapter->cancel_gameplay_input();
            if (playerPanel == app::PlayerPanel::modal && modal) {
                if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
                    modal->dismiss();
                } else if (event.type == SDL_EVENT_KEY_DOWN || event.type == SDL_EVENT_KEY_UP ||
                           event.type == SDL_EVENT_MOUSE_BUTTON_DOWN || event.type == SDL_EVENT_MOUSE_BUTTON_UP ||
                           event.type == SDL_EVENT_MOUSE_WHEEL || event.type == SDL_EVENT_MOUSE_MOTION ||
                           event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN || event.type == SDL_EVENT_GAMEPAD_BUTTON_UP) {
                    if (modal->active() && SDL_GetKeyboardFocus() == sessionWindow) {
                        if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat && modalInput.take())
                            modal->input(event.key.scancode, {});
                        if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && event.button.button == SDL_BUTTON_LEFT &&
                            modalInput.take())
                            modal->input(SDL_SCANCODE_UNKNOWN,
                                app::drawable_pointer(renderer, event.button.x, event.button.y));
                    }
                    continue;
                }
            }
            const bool padEdge = event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN ||
                                 event.type == SDL_EVENT_GAMEPAD_BUTTON_UP;
            if (adapter && !paused && !sequencePose && !console.open && !barPointer &&
                playerPanel == app::PlayerPanel::closed && play.ready() &&
                SDL_GetWindowRelativeMouseMode(renderer.window()) && SDL_GetKeyboardFocus() == sessionWindow &&
                (!replica || replicaControls()) && (!padEdge || gamepad.owns(event.gbutton.which)) &&
                adapter->on_gameplay_event(play, event, yaw, pitch))
                continue;
            if (paused && controlsPage && controlsPage->menu_open() && !console.open) {
                std::optional<Vec3> click;
                if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && event.button.button == SDL_BUTTON_LEFT)
                    click = app::drawable_pointer(renderer, event.button.x, event.button.y);
                controlsPage->menu(event, preferences.current.keyBindings,
                    {static_cast<float>(renderer.width()), static_cast<float>(renderer.height())},
                    click, gamepadButton);
                settingsInput |= preferences.current.keyBindings != beforeSettings.keyBindings;
                if (event.type != SDL_EVENT_WINDOW_FOCUS_LOST)
                    continue;
            }
            const bool keyDown = event.type == SDL_EVENT_KEY_DOWN;
            if (replica && (keyDown || event.type == SDL_EVENT_KEY_UP) && !event.key.repeat &&
                !sequencePose && !replicaFrame.dead && replicaControls() &&
                event.key.windowID == windowId) {
                const auto code = event.key.scancode;
                const int forwardEdge = (code == SDL_SCANCODE_W) - (code == SDL_SCANCODE_S);
                const int rightEdge = (code == SDL_SCANCODE_D) - (code == SDL_SCANCODE_A);
                if (forwardEdge || rightEdge) {
                    const auto now = Clock::now();
                    const auto ns = SDL_GetTicksNS();
                    const auto stamp = event.key.timestamp;
                    const auto age =
                        stamp && stamp <= ns ? std::min<Uint64>(ns - stamp, 100'000'000) : 0;
                    replica->movement_edge(forwardEdge, rightEdge, keyDown,
                                           now - std::chrono::duration_cast<Clock::duration>(
                                                     std::chrono::nanoseconds(age)));
                }
            }
            if(sequencePose && !paused && (keyDown || event.type==SDL_EVENT_MOUSE_BUTTON_DOWN ||
                event.type==SDL_EVENT_MOUSE_BUTTON_UP || event.type==SDL_EVENT_MOUSE_MOTION)) {
                if(keyDown && !event.key.repeat && (event.key.scancode==SDL_SCANCODE_ESCAPE ||
                   event.key.scancode==SDL_SCANCODE_SPACE || event.key.scancode==app::kWorldInteractKey))
                    adapter->skip_camera();
                continue;
            }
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
                        console.submit(worldClock, solarTick(play.time()), fixedSolarHour.has_value());
                } else if (keyDown && event.key.scancode == SDL_SCANCODE_BACKSPACE) {
                    console.backspace();
                } else if (event.type == SDL_EVENT_TEXT_INPUT) {
                    console.type(event.text.text);
                }
                continue;
            }
            if (!replica && toggleConsole && !paused && playerPanel == app::PlayerPanel::closed && play.ready()) {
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
            if (trace.active() && (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN || event.type == SDL_EVENT_MOUSE_BUTTON_UP) &&
                event.button.windowID == windowId && event.button.button == primaryMouse()) {
                if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
                    ++frameTiming.primary_down;
                    frameTiming.last_primary_down_ms = trace.elapsed_ms(Clock::now());
                } else {
                    ++frameTiming.primary_up;
                }
            }
            if (event.type == SDL_EVENT_MOUSE_BUTTON_UP && event.button.button == primaryMouse()) {
                if (replica && replicaControls() && !replicaFrame.dead)
                    replica->act(app::ReplicaAction::release, yaw, pitch);
                else if (adapter && !replica && adapter->tool_input(play,cameraAim(),false,false)) continue;
                else if (auto released = heldClick.release(cameraAim()))
                    releaseHeld = released;
            }
            if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST && !options.frames &&
                (!replica || event.window.windowID == windowId)) {
                editor.finish_trial(renderer.window(), settings, false);
                if (console.open)
                    closeConsole();
                cancelHeld();
                if (replica)
                    replica->controls(false);
                else {
                    paused = true;
                    playerPanel = app::PlayerPanel::closed;
                }
                barPointer = false;
                jump = use = false;
                useHeld.reset();
                useAbility.reset();
                useTool.reset();
                SDL_SetWindowRelativeMouseMode(renderer.window(), false);
            }
            if (replica && event.type == SDL_EVENT_WINDOW_FOCUS_GAINED && event.window.windowID == windowId &&
                !paused && playerPanel == app::PlayerPanel::closed && replicaFrame.phase == app::ReplicaPhase::active)
                SDL_SetWindowRelativeMouseMode(sessionWindow, true);
            if (!paused && play.ready()) {
                if (playerPanel == app::PlayerPanel::closed && (playerUi.actionBar || playerUi.map || playerUi.bag) &&
                    (event.type == SDL_EVENT_KEY_DOWN || event.type == SDL_EVENT_KEY_UP) &&
                    event.key.scancode == SDL_SCANCODE_LALT && !event.key.repeat) {
                    cancelHeld();
                    barPointer = event.type == SDL_EVENT_KEY_DOWN;
                    jump = use = false;
                    if (barPointer)
                        useTool.reset();
                    if (replica && barPointer)
                        replica->controls(false);
                    SDL_SetWindowRelativeMouseMode(renderer.window(), !barPointer &&
                        (!replica || replicaFrame.phase == app::ReplicaPhase::active));
                    continue;
                }
                if (playerPanel == app::PlayerPanel::closed && playerUi.actionBar &&
                    event.type == SDL_EVENT_MOUSE_WHEEL) {
                    const float wheel = event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -event.wheel.y : event.wheel.y;
                    const auto previousSlot = actionBar.selected_slot();
                    actionBar.move_selection(wheel < 0.F ? 1 : wheel > 0.F ? -1 : 0, {}, worldSlots());
                    cancelHeld();
                    notifyReplicaSlot(previousSlot);
                    continue;
                }
                auto panelKey = SDL_SCANCODE_UNKNOWN;
                if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat)
                    panelKey = event.key.scancode;
                if (adapter && (!replica || SDL_GetKeyboardFocus() == sessionWindow) &&
                    adapter->on_panel_key(play, playerPanel, panelKey))
                    continue;
                if (gameBag && playerPanel==app::PlayerPanel::closed &&
                    (panelKey==SDL_SCANCODE_J || panelKey==SDL_SCANCODE_B)) {
                    gameBag->open(panelKey==SDL_SCANCODE_J);
                    panelKey=SDL_SCANCODE_B;
                } else if (gameBag && playerPanel==app::PlayerPanel::bag &&
                           panelKey!=SDL_SCANCODE_ESCAPE && panelKey!=SDL_SCANCODE_B && panelKey!=SDL_SCANCODE_M) {
                    if (SDL_GetKeyboardFocus()==sessionWindow) {
                        const auto at=event.type==SDL_EVENT_MOUSE_BUTTON_DOWN || event.type==SDL_EVENT_MOUSE_BUTTON_UP
                            ? app::drawable_pointer(renderer,event.button.x,event.button.y) : Vec3{};
                        gameBag->input(event,panelKey,at);
                        if (gameBag->equip) {
                            const auto before=actionBar.selected_slot();
                            actionBar.move_selection(static_cast<int>(*gameBag->equip)-static_cast<int>(before));
                            notifyReplicaSlot(before);
                            gameBag->equip.reset();
                        }
                    }
                    continue;
                }
                const auto next = app::player_panel_action(playerPanel, panelKey, app::bag_input_view(play), playerUi);
                auto nextPanel = next.panel;
                auto item = next.action ? std::optional{app::item_request(*next.action)} : std::nullopt;
                if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
                    if (vistaPlane && vistaPlane->riding(play) &&
                        event.button.button == SDL_BUTTON_RIGHT)
                        continue;
                    const birch::ui::Viewport viewport{static_cast<float>(renderer.width()),
                                                         static_cast<float>(renderer.height())};
                    const auto pixel = app::drawable_pointer(renderer, event.button.x, event.button.y);
                    const bool focused = (SDL_GetWindowFlags(renderer.window()) & SDL_WINDOW_INPUT_FOCUS) != 0;
                    const bool captured = SDL_GetWindowRelativeMouseMode(renderer.window());
                    if (adapter && !paused && focused && captured && !barPointer &&
                        playerPanel == app::PlayerPanel::closed &&
                        event.button.windowID == windowId &&
                        event.button.button == SDL_BUTTON_MIDDLE &&
                        (!replica || replicaControls())) {
                        inspectPressed = true;
                        continue;
                    }
                    if (replica && playerPanel == app::PlayerPanel::closed) {
                        if (barPointer && event.button.button == SDL_BUTTON_LEFT) {
                            const auto previousSlot = actionBar.selected_slot();
                            (void)actionBar.click(viewport, worldSlots(), pixel, actionBarBottom, {focused,false});
                            if (previousSlot != actionBar.selected_slot()) {
                                notifyReplicaSlot(previousSlot);
                                continue;
                            }
                        } else if (replicaControls() && !replicaFrame.dead &&
                                   (event.button.button == SDL_BUTTON_LEFT || event.button.button == SDL_BUTTON_RIGHT)) {
                            const auto intent = event.button.button == primaryMouse()
                                ? app::ReplicaAction::primary : app::ReplicaAction::secondary;
                            replica->act(intent, yaw, pitch);
                            continue;
                        }
                    }
                    if (!replica && adapter && !paused && playerPanel==app::PlayerPanel::closed &&
                        !barPointer && focused && captured &&
                        (event.button.button==SDL_BUTTON_LEFT || event.button.button==SDL_BUTTON_RIGHT) &&
                        adapter->tool_input(play,cameraAim(),true,event.button.button!=primaryMouse())) continue;
                    if (adapter && dangerousItems && !paused && playerPanel == app::PlayerPanel::closed &&
                        !barPointer && focused && captured &&
                        (event.button.button == SDL_BUTTON_LEFT || event.button.button == SDL_BUTTON_RIGHT) &&
                        event.button.button != primaryMouse() &&
                        adapter->on_secondary_mouse_down(play, *dangerousItems, actionBar.selected_slot(),
                                                         cameraAim(), useHeld))
                        continue;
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
                         focused, captured, cameraAim(), drawnPanelKeys},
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
                    if (replica && !showGame)
                        replica->controls(false);
                    SDL_SetWindowRelativeMouseMode(renderer.window(), showGame &&
                        (!replica || replicaFrame.phase == app::ReplicaPhase::active));
                    if (playerPanel == app::PlayerPanel::map)
                        sampleMap(playerMap, replica ? replicaFrame.feet : play.position());
                    uiSound = audio != nullptr;
                    continue;
                }
                if (playerPanel != app::PlayerPanel::closed)
                    continue;
                if (event.type == SDL_EVENT_KEY_DOWN) {
                    if (adapter && adapter->on_gameplay_key_down(play, event))
                        continue;
                    const auto previousSlot = actionBar.selected_slot();
                    const auto command = app::world_action_for_key(actionBar, worldSlots(),
                        event.key.scancode, {true, event.key.repeat}, playerUi);
                    if (previousSlot != actionBar.selected_slot())
                        cancelHeld();
                    notifyReplicaSlot(previousSlot);
                    if (command)
                        activateAction(*command, cameraAim());
                }
            }
            if (event.type == SDL_EVENT_MOUSE_MOTION && !paused && !barPointer &&
                playerPanel == app::PlayerPanel::closed && (!replica || replicaControls())) {
                if (vistaPlane && vistaPlane->riding(play)) {
                    const bool orbit = (event.motion.state & SDL_BUTTON_RMASK) != 0;
                    planePilot.mouse(event.motion.xrel,event.motion.yrel,vistaPlane->pose().heading,
                                     orbit,settings.invertY);
                    if (orbit)
                        planeArt.orbit_mouse(event.motion.xrel,event.motion.yrel,settings.invertY);
                } else {
                    if (trace.active()) {
                        frameTiming.look_dx += event.motion.xrel;
                        frameTiming.look_dy += event.motion.yrel;
                    }
                    const float look = settings.mouseLookRate();
                    yaw += event.motion.xrel * look;
                    pitch = std::clamp(pitch + event.motion.yrel * (settings.invertY ? -look : look), -1.45F, 1.45F);
                }
            }
            if (replica && paused && keyDown && !event.key.repeat &&
                replica->on_replica_pause_key(event.key.scancode, event.key.mod))
                continue;
            const auto menuInput = paused
                ? app::pause_input(editor, renderer, settings, fov, event, standalone != nullptr, controlsPage != nullptr)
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
                case SDL_SCANCODE_K:
                    if (paused && controlsPage)
                        controlsPage->open_menu();
                    break;
                case SDL_SCANCODE_ESCAPE:
                    cancelHeld();
                    paused = !paused;
                    if (editor.pages.enabled) {
                        editor.pages.close_page();
                        editor.pages.home = 0;
                    }
                    barPointer = false;
                    jump = use = false;
                    useHeld.reset();
                    useAbility.reset();
                    useTool.reset();
                    if (replica && paused)
                        replica->controls(false);
                    SDL_SetWindowRelativeMouseMode(renderer.window(), !paused &&
                        (!replica || replicaFrame.phase == app::ReplicaPhase::active));
                    break;
                case SDL_SCANCODE_1:
                    if (paused)
                        settings.showFps = !settings.showFps;
                    break;
                case SDL_SCANCODE_C:
                    if (paused)
                        settings.showCoordinates = !settings.showCoordinates;
                    break;
                case SDL_SCANCODE_V:
                    if (paused && standalone) settings.showHeldDetails=!settings.showHeldDetails;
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
                        print_audio_stats_impl(*audio);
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
                case SDL_SCANCODE_L:
                    if (paused)
                        editor.open_choice(app::mouseSensitivityRow, renderer, settings, fov);
                    break;
                case SDL_SCANCODE_G:
                    if (paused)
                        editor.open_choice(app::stickSensitivityRow, renderer, settings, fov);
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
                            if (controlsPage)
                                controlsPage->reset();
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
                case SDL_SCANCODE_RCTRL:
                    if (physical(SDL_SCANCODE_LCTRL) != SDL_SCANCODE_LCTRL)
                        break;
                    [[fallthrough]];
                case SDL_SCANCODE_LCTRL:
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
                case SDL_SCANCODE_F5:
                    if (options.gullrock && !paused && play.ready()) {
                        weatherClock.toggle(play.time());
                        uiSound = true;
                    }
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
                    if (replica) {
                        if (replicaControls())
                            replica->act(app::ReplicaAction::ability, yaw, pitch);
                        break;
                    }
                    if (adapter && adapter->on_r_key(play, paused, barPointer,
                            (SDL_GetWindowFlags(renderer.window()) & SDL_WINDOW_INPUT_FOCUS) != 0,
                            yaw, pitch, useAbility))
                        break;
                    play.return_to_spawn();
                    resetWeatherView();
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
        if (!replica)
            pumpTerrain();
        finishPhase(frameTiming.first_pump_ms);
        if (travel && play.ready() && firstTravelReady) {
            if (arrival.target && !arrival.ready(play, mountBounds, yaw, pitch)) {
                if (standalone && standalone->loading)
                    standalone->loading(renderer, travel->destination, "Restoring position");
                else
                    app::draw_instance_loading(renderer, travel->destination);
                SDL_Delay(1);
                continue;
            }
            firstTravelReady = false;
            if (adapter)
                adapter->on_first_travel_ready(play, *travel);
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
                sampleMap(playerMap, replica ? replicaFrame.feet : play.position());
            pendingLabShot = false;
        }
        if (captureTick && play.ready()) {
            while ((options.gullrock ? weatherClock.at(play.time()) : play.time()) < *captureTick)
                play.tick({});
            pumpTerrain();
            if (options.capturePond.starts_with("creek-console")) {
                console.open = true;
                console.type(options.capturePond == "creek-console-night" ? "time set night" : "time set day");
                console.submit(worldClock, solarTick(play.time()), fixedSolarHour.has_value());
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
        const bool modalOpen = !paused && playerPanel == app::PlayerPanel::modal && modal;
        const bool primaryHeld = modalInput.gameplay_hold(
            (SDL_GetMouseState(nullptr, nullptr) & SDL_BUTTON_MASK(primaryMouse())) != 0, modalOpen);
        if (!playing || barPointer || play.player_dead())
            slidePressed = false;
        if (!playing)
            useAbility.reset();
        if (adapter)
            adapter->on_frame_before_sim(play);
        if (adapter && !scripted && !captureScene &&
            (!options.frames || (standalone && standalone->previewSequence)))
            sequencePose=adapter->camera_pose(play,paused?0.F:static_cast<float>(std::min(.1,elapsed)));
        if(sequencePose) {
            adapter->cancel_gameplay_input();
            use=jump=slidePressed=false;useAbility.reset();useHeld.reset();releaseHeld.reset();
        }
        if (playing && !sequencePose && !scripted && !captureScene && !barPointer && (!replica || replicaControls())) {
            const float look = static_cast<float>(std::min(elapsed, .1)) * settings.stickLookRate();
            yaw += gamepad.axis(SDL_GAMEPAD_AXIS_RIGHTX) * look;
            const float vertical = gamepad.axis(SDL_GAMEPAD_AXIS_RIGHTY) * look;
            pitch = std::clamp(pitch + (settings.invertY ? -vertical : vertical), -1.45F, 1.45F);
        }
        auto aim = cameraAim();
        if (scripted && route)
            aim = route->aim();
        const auto *keys = SDL_GetKeyboardState(nullptr);
        const auto axis = [&](SDL_Scancode plus, SDL_Scancode minus, float stick) {
            if (scripted || sequencePose || barPointer || modalOpen)
                return app::StandaloneReplica::Axis{};
            return app::StandaloneReplica::Axis{keys[physical(plus)], keys[physical(minus)], stick};
        };
        const auto summed = [](app::StandaloneReplica::Axis a) {
            return std::clamp(float(a.positive) - float(a.negative) + a.stick, -1.F, 1.F);
        };
        const auto sideways =
            axis(SDL_SCANCODE_D, SDL_SCANCODE_A, gamepad.axis(SDL_GAMEPAD_AXIS_LEFTX));
        const auto ahead =
            axis(SDL_SCANCODE_W, SDL_SCANCODE_S, -gamepad.axis(SDL_GAMEPAD_AXIS_LEFTY));
        const float strafe = summed(sideways), forward = summed(ahead);
        Vec3 focus{strafe * std::cos(yaw) + forward * std::sin(yaw), 0,
                         forward * std::cos(yaw) - strafe * std::sin(yaw)};
        if (!shotWalk.empty() && play.ready() && play.time() >= 30) {
            auto delta = shotWalk.front() - play.position();
            delta.y = 0.F;
            if (lengthSquared(delta) <= .25F) {
                shotWalk = shotWalk.subspan(1);
                if (shotWalk.empty()) std::cout << "Preview walk complete\n";
            } else {
                focus = normalized(delta);
                yaw = std::atan2(delta.x, delta.z);
                aim = cameraAim();
            }
        }
        const bool pilotInputActive = playing && !scripted && !barPointer &&
            (SDL_GetWindowFlags(renderer.window()) & SDL_WINDOW_INPUT_FOCUS) != 0;
        const bool ascend = keys[physical(SDL_SCANCODE_SPACE)] || gamepad.held(SDL_GAMEPAD_BUTTON_SOUTH);
        const bool dive = keys[physical(SDL_SCANCODE_C)] || gamepad.held(SDL_GAMEPAD_BUTTON_EAST);
        const bool sprint = keys[physical(SDL_SCANCODE_LSHIFT)] ||
                            (physical(SDL_SCANCODE_LSHIFT) == SDL_SCANCODE_LSHIFT && keys[SDL_SCANCODE_RSHIFT]) ||
                            gamepad.held(SDL_GAMEPAD_BUTTON_LEFT_STICK);
        const auto beforeRecordedFrame = play.time();
        finishPhase(frameTiming.setup_ms);
        if (replica) {
            const bool active = replicaControls();
            replica->controls(active);
            const bool canMove = active && !replicaFrame.dead;
            if (canMove) {
                replica->move(yaw, pitch, ahead, sideways,
                              sequencePose ? 0.F : float(ascend) - float(dive), sprint,
                              !sequencePose && primaryHeld);
                if (jump) replica->act(app::ReplicaAction::jump, yaw, pitch);
                if (slidePressed) replica->act(app::ReplicaAction::slide, yaw, pitch);
                if (use) {
                    adapter->on_interaction_input();
                    if (!modal || !replicaFrame.focus || modal->inspect(play, *replicaFrame.focus, true).empty())
                        replica->act(app::ReplicaAction::interact, yaw, pitch);
                }
            }
            jump = slidePressed = use = false;
            useHeld.reset();
            useAbility.reset();
            if (const auto predicted = replica->predict(play, elapsed))
                replicaFrame.eye = *predicted;
        } else if (options.vistaFlightBenchmark && play.ready()) {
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
        } else if (recordIsland) {
            // Match the offline mixer at 24 fps. Only the weather clock runs fast.
            if (play.ready() && (play.time() || play.terrain().stats().pending_jobs == 0))
                for (unsigned i = 0; i < kWorldTicksPerSecond / 24; ++i)
                    play.tick({});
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
        } else if (play.ready() && (playing || modalOpen) && !captureScene && options.hitRecording.empty()) {
            const auto equipped = dangerousItems
                ? dangerousItems->request_for_slot(play, actionBar.selected_slot())
                : playerUi.actionBar && actionBar.selected_slot() == app::labFlashlightSlot
                    ? birch_demo::flashlight_use(play) : std::nullopt;
            (void)play.set_equipped_world_item(equipped ? std::optional{equipped->item} : std::nullopt);
            const bool capturedHold = primaryHeld && !barPointer && SDL_GetWindowRelativeMouseMode(renderer.window());
            // A missed mouse release only invalidates primary input. Independent
            // actions may still be held or waiting for the next simulation tick.
            if (!capturedHold && !releaseHeld && !(standalone && standalone->shot && standalone->shot->holdPrimary))
                clearPrimary();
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
                    if (adapter && adapter->run_dev_item_tick(play)) {
                        accumulator -= kWorldFixedStep;
                        continue;
                    }
                    if (dangerousItems)
                        dangerousItems->set_sword_aim(aim);
                    if (vistaZipline)
                        vistaZipline->step(play);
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
                            flightInput = planePilot.controls(vistaPlane->pose().heading,keys[physical(SDL_SCANCODE_W)],
                                float(keys[physical(SDL_SCANCODE_D)])-float(keys[physical(SDL_SCANCODE_A)]));
                        }
                        const auto mountStart = measureFrame ? Clock::now() : Clock::time_point{};
                        vistaPlane->step(play,flightInput);
                        if (measureFrame) frameTiming.mount_step_ms += traceMs(mountStart);
                    }
                    if (shotInteraction && play.ready() && play.time() >= *shotInteraction) {
                        use = true;
                        shotInteraction.reset();
                    }
                    if (adapter) {
                        if (use) adapter->on_interaction_input();
                        if (use && modal && !play.player_dead()) {
                            if (const auto target = play.hover(play.eye(), aim);
                                target && !modal->inspect(play, *target, true).empty())
                                use = false;
                        }
                        adapter->on_pre_world_tick(play, itemRequest);
                    }
                    const auto tickScope = measureFrame ? Clock::now() : Clock::time_point{};
                    play.tick({focus, std::exchange(jump, false),
                               sprint && !modalOpen, barPointer || modalOpen ? 0.F : float(ascend) - float(dive), aim.y * forward,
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
                    if (adapter)
                        adapter->on_post_world_tick(play, content);
                    if (measureFrame) frameTiming.world_tick_ms += traceMs(tickScope);
                }
                if (adapter)
                    adapter->on_post_tick_recover();
                combatNumbers.observe(play);
                syncStandAlone();
                if ((!adapter || adapter->step_overworld_encounters()) && encounters)
                    encounters->step(play);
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
        if (travel && travel->observe && !replica && play.ready() && play.time() && !play.player_dead())
            travel->observe({play.position(), yaw, pitch});
        if (travel && std::exchange(travel->travelRequested, false)) {
            cancelHeld();
            if (adapter) adapter->on_world_departure(play);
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
        const auto presentationTick = replica ? replicaFrame.tick : play.time();
        const auto weatherTick = options.gullrock ? weatherClock.at(play.time())
                                                  : presentationTick + weatherOffset;
        const auto frameWeather = weatherProfile
            ? std::optional{sample_weather(*weatherProfile, weatherTick)} : std::nullopt;
        if (audio && play.ready()) {
            auto sound = play.sound_snapshot(aim, !playing);
            if (replica) {
                sound.tick = replicaFrame.tick;
                sound.listener = replicaFrame.eye;
                const auto emit = [&](const auto tick, auto &played, SoundCue cue, GameSoundId gameCue = 0) {
                    if (tick && (!played || *tick > *played) && *tick <= sound.tick) {
                        played = tick;
                        if (sound.tick - *tick <= kWorldTicksPerSecond / 3)
                            (void)audio->enqueue({.session=session, .tick=*tick, .position=replicaFrame.eye,
                                                  .cue=cue, .gameCue=gameCue});
                    }
                };
                emit(replicaFrame.latestHit, playedReplicaHit,
                     replicaFrame.criticalHit ? SoundCue::hitCritical : SoundCue::hitConfirm);
                if (replicaFrame.hurtCue)
                    emit(replicaFrame.latestHurt, playedReplicaHurt, SoundCue::none, replicaFrame.hurtCue);
            }
            if (hazardSound)
                hazardSound->append(sound);
            if (dangerous)
                birch_demo::append_dangerous_ambience(sound);
            if (frameWeather)
                birch_demo::rainwatch::ambience(sound, *frameWeather, play.terrain(), weatherSetting);
            if (frameWeather && standalone && standalone->weatherAudio)
                standalone->weatherAudio(sound, *frameWeather, play.terrain());
            audio->publish(sound, settings.sound);
            while (auto cue = play.sound_facts()->pop()) {
                (void)audio->enqueue(*cue);
                lastSound = *cue;
            }
            if (std::exchange(uiSound, false))
                (void)audio->enqueue({session, play.time(), 0, play.eye(), SoundCue::ui});
        }
        if (adapter)
            adapter->on_audio_update(play, settings.sound, elapsed, replica ? replicaFrame.solarHour :
                fixedSolarHour ? *fixedSolarHour : settings.dayNight ? worldClock.calendar(play.time()).solarHour : 12.F);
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
        // Retain the vertex allocations for this mount. Building a dense
        // forest of resident models from zero capacity each frame otherwise
        // copies several megabytes before submitting a single triangle.
        scene.vertices.clear();
        foreground.vertices.clear();
        ui.vertices.clear();
        scene.text_style = foreground.text_style = DrawList::TextStyle::legacy;
        ui.text_style = app::make_world_ui().text_style;
        const auto selectedTool = playing && play.ready() && !play.player_dead() &&
                                  playerUi.actionBar && actionBar.selected_slot() == app::worldTerrainToolSlot
                                      ? play.equipped_terrain_tool() : std::nullopt;
        const auto selectedCombat = playing && play.ready() && !play.player_dead() && playerUi.actionBar
            ? app::selected_lab_combat(play, actionBar.selected_slot()) : std::nullopt;
        // The animation clock is independent of simulation ticks, but pauses with the world.
        const bool fixedCapture = runHazardRoute || recordDanger || recordIsland || !options.hitRecording.empty();
        const auto animationSeconds = paused ? 0.0 : (fixedCapture ? 1.0 / 24.0 : elapsed);
        float viewFov = adapter
            ? adapter->update_aim_fov(play, dangerousItems ? &*dangerousItems : nullptr,
                                      actionBar.selected_slot(), playing, paused, barPointer,
                                      console.open, playerPanel,
                                      SDL_GetWindowRelativeMouseMode(renderer.window()),
                                      (SDL_GetMouseState(nullptr, nullptr) & SDL_BUTTON_RMASK) != 0,
                                      animationSeconds, fov, settings.walkingBob)
            : fov;
        animations.update(play, animationSeconds);
        if (nightShade)
            nightShade->advance(play, animationSeconds);
        if (dangerousItems)
            dangerousItems->update(play, animationSeconds);
        const auto dangerHeld = sequencePose || (adapter && adapter->temporary_tool()) ? std::nullopt : replica ? replica->held() :
            dangerousItems ? dangerousItems->held(play, actionBar.selected_slot(),
            static_cast<float>(accumulator / kWorldFixedStep)) : std::nullopt;
        const float swordGlow = adapter ? adapter->update_sword_glow(play, animationSeconds) : 0.F;
        if (dangerHeld && playing && !barPointer)
            app::draw_held_dangerous_item(foreground, flashlightScratch, width, height, fov, *dangerHeld,
                                          swordGlow, standalone != nullptr, adapter ? adapter->arrow_glow() : std::nullopt);
        if (adapter)
            adapter->draw_offhand_held(foreground, play, dangerHeld, width, height,
                                       playing, barPointer, animationSeconds);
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
            if (adapter && adapter->draw_figure_override(target, figure))
                return true;
            return lever && app::draw_animated_lab_fixture(target, figure, *lever, animations);
        });
        finishPhase(frameTiming.entities_ms);
        if (vistaZipline)
            app::draw_vista_zipline(scene,*vistaZipline);
        flowingWater.clear();
        play.terrain().append_liquid_vertices(flowingWater, presentationTick * double{kWorldFixedStep});
        play.terrain().append_liquid_flecks(flowingWater, presentationTick * double{kWorldFixedStep});
        auto eye = replica ? replicaFrame.eye : captureEye.value_or(play.eye());
        if (adapter && !captureEye && !sequencePose && !options.stillCamera)
            eye.y += adapter->walking_camera_offset(play);
        if(sequencePose) {eye=sequencePose->eye;aim=sequencePose->forward;}
        if(options.stillCamera) {
            eye=options.stillCamera->eye;
            aim=options.stillCamera->forward;
            viewFov=*options.stillFov;
        }
        if (adapter)
            adapter->draw_world_fixtures(scene, eye);

        behindTransparentTerrain.vertices.clear();
        const auto worldRenderAlpha = static_cast<float>(std::clamp(accumulator / kWorldFixedStep, 0.0, 1.0));
        const bool planeRiding = vistaPlane && vistaPlane->riding(play);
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
            auto opaque = adapter ? adapter->sample_encounters(play, *encounters, worldRenderAlpha)
                                  : encounters->sample(play, worldRenderAlpha);
            std::vector<birch_demo::DangerousPart> translucent;
            for (const auto &part : opaque)
                if (part.color.a < 1.F)
                    translucent.push_back(part);
            std::erase_if(opaque, [](const auto &part) { return part.color.a < 1.F; });
            app::draw_animated_voxel_parts(scene, opaque, eye, false);
            app::draw_animated_voxel_parts(behindTransparentTerrain, translucent, eye, true);
            if (adapter)
                adapter->draw_encounter_fx(behindTransparentTerrain, play, worldRenderAlpha);
        }
        app::ProjectileVisualFrame projectileFrame{eye};
        for (const auto &projectile : play.game_projectiles()) {
            if (adapter && adapter->draw_game_projectile(scene, projectile,
                                                         double(play.time()) + worldRenderAlpha))
                continue;
            const bool arrow = dangerousItems && projectile.visualTag == birch_demo::dangerous_item_detail::arrowVisual;
            projectileFrame.draw(scene, behindTransparentTerrain, projectile, arrow);
        }
        if (adapter)
            adapter->draw_post_projectiles(scene, behindTransparentTerrain, play, eye,
                                           worldRenderAlpha, playing, projectileFrame.light);
        const auto beam = replica ? replicaFrame.heldSpot : play.world_spotlight(eye, aim,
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
        auto hover = playing && !barPointer ?
            (replica ? replicaFrame.focus : play.hover(eye, aim)) : std::nullopt;
        if (modal && hover) {
            if (const auto prompt = modal->inspect(play, *hover, false); !prompt.empty()) {
                hover->interactable = true;
                hover->detail = prompt;
            }
        }
        if (adapter && playing)
            adapter->on_focus(eye, hover ? hover->name : std::string_view{});
        finishPhase(frameTiming.hover_ms);
        auto calendar = worldClock.calendar(solarTick(presentationTick));
        if (fixedSolarHour || replica) {
            calendar.solarHour = replica ? replicaFrame.solarHour : *fixedSolarHour;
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
        const auto mapFeet = replica ? replicaFrame.feet : play.position();
        const bool showMinimap = play.ready() && !paused && playing && playerUi.map && !diagnostics;
        if (play.ready() && !paused && (showMinimap || playerPanel == app::PlayerPanel::map)) {
            const auto mapStart = measureFrame ? Clock::now() : Clock::time_point{};
            sampleMap(playerMap, mapFeet);
            if (measureFrame) frameTiming.map_ms = traceMs(mapStart);
        }
        if (adapter)
            adapter->draw_hud_pre_panels(ui, play, width, height, eye, aim, playing, paused);
        if (paused) {
            ui.rect(0, 0, width, height, app::ui_neutral(.02F, .33F));
            if (controlsPage && controlsPage->menu_open())
                controlsPage->draw(ui, {width,height}, primaryMouse() == SDL_BUTTON_RIGHT);
            else
                app::draw_settings(ui, renderer, title, worldDate, settings, editor, fov,
                                   trace.active(), trace.markers(), standalone != nullptr, controlsPage != nullptr);
        } else if (modalOpen || (gameBag && playerPanel == app::PlayerPanel::bag)) {
            // Game-owned panels replace the HUD after its final pass.
        } else if (playerPanel != app::PlayerPanel::closed) {
            ui.rect(0, 0, width, height, app::ui_neutral(.02F, .42F));
            if (playerPanel == app::PlayerPanel::map) {
                if (playerMap.region().cells > 0) {
                    birch::ui::MapPanel{}.draw(ui, {width, height},
                        playerMap.view(mapFeet, mapFacing, mapObjectives));
                } else {
                    const float x = width * .5F - 82.F, y = height * .5F - 16.F;
                    birch::ui::hud_card(ui, x, y, 164.F, 32.F);
                    ui.text(x + 13.F, y + 9.F, "Loading map...", 1.35F, birch::ui::ui_neutral(.90F, 1.F));
                }
            } else {
                float atX{}, atY{};
                SDL_GetMouseState(&atX, &atY);
                const auto pointer = app::drawable_pointer(renderer, atX, atY);
                if (replica)
                    replica->draw_bag(ui, width, height, pointer);
                else
                    app::draw_bag(ui, width, height, play, pointer, lastInputGamepad);
                if (adapter)
                    adapter->draw_bag_overlays(ui, play, width, height);
            }
        } else if (!console.open) {
            Color crosshair{.97F, .98F, .94F, 1};
            if (adapter && playing && play.ready() && !barPointer && !diagnostics) {
                const auto enemies = !replica && encounters ? itemTargets() : std::span<const HitBox>{};
                if (const auto tint = adapter->draw_aim_feedback(scene, behindTransparentTerrain, play, eye, aim,
                                                                enemies, dangerHeld))
                    crosshair = *tint;
            }
            const birch::ui::HitMarker hitMarker;
            const float hitAlpha = hitMarker.opacity(presentationTick,
                replica ? replicaFrame.latestHit : play.last_player_hit_tick());
            if (!barPointer && hitAlpha > 0.F) {
                hitMarker.draw(ui, {width, height}, hitAlpha,
                    replica ? replicaFrame.criticalHit : play.last_player_hit_proc() == HitProc::critical);
            } else if (!barPointer) {
                ui.rect(width * .5F - 5, height * .5F, 11, 1, crosshair);
                ui.rect(width * .5F, height * .5F - 5, 1, 11, crosshair);
            }
            if (!replica && play.ready() && !barPointer && !diagnostics && !play.player_dead()) {
                const birch::ui::Viewport viewport{width, height};
                const CameraView camera{eye, eye + aim, viewFov, static_cast<float>(settings.renderDistance)};
                const auto subTick = static_cast<float>(accumulator / kWorldFixedStep);
                if (encounters)
                    app::draw_enemy_health_bars(ui,viewport,camera,play,itemTargets(),encounterName,
                        [&](EntityHandle entity,std::span<birch::ui::TimedStatusView> output)
                            -> std::span<const birch::ui::TimedStatusView> {
                            if (adapter)
                                return adapter->enemy_statuses(play, entity, output);
                            return {};
                        },standalone != nullptr);
                combatNumbers.draw(ui, viewport, camera, play, subTick);
                if (const auto cast = play.item_cast()) {
                    const birch::ui::CastBar castBar{.rounded = roundedBars};
                    if (cast->awaiting_release && play.time() >= cast->completes) {
                        castBar.draw(ui, viewport, 1.F, "Release");
                    } else {
                        const auto progress = birch::ui::CastBar::progress(
                            play.time(), subTick, cast->started, cast->completes);
                        const float duration = static_cast<float>(cast->completes - cast->started) * kWorldFixedStep;
                        castBar.draw(ui, viewport, progress, cast->label,
                            duration * (1.F - progress.value_or(1.F)));
                    }
                }
            }
            if (hover && hover->showPrompt) {
                const std::string_view interactKey = lastInputGamepad
                    ? gamepad.button_label(SDL_GAMEPAD_BUTTON_WEST, "X")
                    : keyName(app::kWorldInteractKey);
                draw_focus(ui, *hover, width, height, interactKey, controlsPage != nullptr);
            }
            if (play.water_movement() == WaterMovement::swimming) {
                const std::string_view diveKey = lastInputGamepad
                    ? gamepad.button_label(SDL_GAMEPAD_BUTTON_EAST, "B") : keyName(SDL_SCANCODE_C);
                const std::string_view riseKey = lastInputGamepad
                    ? gamepad.button_label(SDL_GAMEPAD_BUTTON_SOUTH, "A") : keyName(SDL_SCANCODE_SPACE);
                const std::string controls = "Hold " + std::string(diveKey) + " to dive  |  " +
                                             std::string(riseKey) + " to rise";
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
        if (adapter)
            adapter->draw_death_overlay(ui, play, width, height, paused);
        const auto vitalsRow = standalone && standalone->vitalsAboveActionBar && playerUi.actionBar && playing
            ? app::vitals_above_action_bar({width, height}, actionBar, actionBarBottom) : std::nullopt;
        if (travel && !travel->failure.empty() && play.ready())
            panel(ui, width*.5F-135.F, vitalsRow ? vitalsRow->top - 39.F : height-130.F,
                  std::string(travel->failure), 1.5F);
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
        app::draw_status_hud(ui, width, debugTitle, fpsLabel, coordinates, clockLabel, roundedBars);
        if (options.gullrock && frameWeather && play.ready() && playing && !diagnostics) {
            const auto wind = frameWeather->wind_at(eye);
            const float exposure = birch_demo::rainwatch::wind_exposure(play.terrain(), eye, wind);
            app::draw_gullrock_hud(ui, width, height, *frameWeather, weatherClock.speed(),
                                   length(wind) * exposure);
        }
        if (play.ready() && playing && playerUi.actionBar) {
            const birch::ui::Viewport viewport{width,height};
            actionBar.draw(ui, viewport, worldSlots(), actionBarBottom);
        if (gameBag && playerPanel==app::PlayerPanel::closed && !paused) gameBag->hud(ui,width,height);
            if (adapter) {
                std::optional<Vec3> pointer;
                if (barPointer) {
                    float x{}, y{};
                    SDL_GetMouseState(&x, &y);
                    pointer = app::drawable_pointer(renderer, x, y);
                }
                adapter->draw_ability_badge(ui, viewport, actionBar, actionBarBottom, play,
                                            diagnostics, barPointer, pointer);
            }
            if (standalone && standalone->experience)
                if (const auto xp = replica ? std::optional{replicaFrame.experience}
                                            : play.entities().attribute(play.player_handle(), Attribute::experience,
                                                                        play.time()))
                    birch::ui::ExperienceBar{.rounded = roundedBars}.draw_below(
                        ui, viewport, actionBar, actionBarBottom, standalone->experience(*xp));
        }
        if (play.ready() && !paused && (!diagnostics || !playing || barPointer) &&
            (!options.gullrock || play.health() < play.maximum_health() || app::show_breath_card(play))) {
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
            if (adapter)
                adapter->populate_player_vitals(activeStatuses, resourceMeter);
            drawnPanelKeys = panelKeys(lastInputGamepad);
            app::draw_player_vitals(ui, width, play, playerUi, hudTool, playerPanel, pointer,
                                  flashlight.has_value() && !barPointer, activeStatuses, resourceMeter,
                                  replica ? &replicaFrame.vitals : nullptr, drawnPanelKeys, vitalsRow, roundedBars);
        }
        std::optional<float> minimapBottom;
        if (showMinimap)
            minimapBottom = playerMap.draw_minimap(ui, {width, height}, mapFeet, mapFacing,
                mapObjectives, standalone ? standalone->minimapSpanScale : 1.F);
        if (adapter) {
            const bool visible =
                settings.showHeldDetails && play.ready() && playing && !diagnostics &&
                !barPointer && playerUi.actionBar && !modalOpen && !sequencePose &&
                (!replica ||
                 (replicaFrame.phase == app::ReplicaPhase::active && !replicaFrame.dead));
            const auto targets =
                visible && !replica && encounters ? itemTargets() : std::span<const HitBox>{};
            adapter->draw_held_item_panel(ui, play, dangerousItems ? &*dangerousItems : nullptr,
                                          actionBar.selected_slot(), width, height, minimapBottom,
                                          eye, aim, targets, inspectPressed && visible, visible);
        }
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
        modalInput.presented(modalOpen && !sequencePose && modal->active());
        if (!paused && !sequencePose && gameBag && playerPanel == app::PlayerPanel::bag) {
            foreground.vertices.clear();
            ui.vertices.clear();
            gameBag->gamepadHints = lastInputGamepad;
            gameBag->draw(ui, width, height);
        } else if (modalOpen && !sequencePose) {
            foreground.vertices.clear();
            ui.vertices.clear();
            float mx{}, my{};
            SDL_GetMouseState(&mx, &my);
            modal->draw(ui, {width,height}, app::drawable_pointer(renderer,mx,my),
                lastInputGamepad ? gamepad.button_label(SDL_GAMEPAD_BUTTON_SOUTH, "A") : std::string_view{},
                lastInputGamepad ? gamepad.button_label(SDL_GAMEPAD_BUTTON_EAST, "B") : std::string_view{});
        }
        if(sequencePose) {
            foreground.vertices.clear();
            ui.vertices.clear();
            ui.rect(0,0,width,height*.066F,{0,0,0,1});
            ui.rect(0,height*.934F,width,height*.066F,{0,0,0,1});
            if (adapter) adapter->draw_camera_overlay(ui,width,height);
            const auto skip = std::string(lastInputGamepad ? gamepad.button_label(SDL_GAMEPAD_BUTTON_SOUTH, "A")
                                                           : keyName(SDL_SCANCODE_SPACE)) + "    Skip";
            ui.text(width - ui.text_width(skip,1.28F) - 26.F,height*.953F,skip,1.28F,{.87F,.83F,.73F,1});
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
        if (replica && replicaFrame.phase == app::ReplicaPhase::reconnecting && !paused) {
            ui.rect(0, 0, width, height, app::ui_neutral(.02F, .42F));
            const std::string status = "Reconnecting to co-op host…";
            panel(ui, (width - ui.text_width(status, 1.6F)) * .5F, height * .44F, status, 1.6F);
        }
        if (!play.ready()) {
            if (standalone && standalone->loading)
                standalone->loading(renderer,travel?travel->destination:title,
                    replica && replicaFrame.phase==app::ReplicaPhase::loading ? "Joining the party" :
                    "Preparing ground   /   "+std::to_string(stats.resident_columns)+" columns ready");
            else if (travel)
                app::draw_instance_loading(renderer,travel->destination);
            else
                app::draw_loading(renderer, title, "Loading spawn columns   " +
                                  std::to_string(stats.resident_columns) + " ready");
        } else {
            const float targetWeight = replica || fixedSolarHour || settings.dayNight ? 1.F : 0.F;
            const float blendStep = static_cast<float>(std::min(elapsed, .10) * 1.8);
            cycleWeight += std::clamp(targetWeight - cycleWeight, -blendStep, blendStep);
            cloudVertices.clear();
            const auto distance = static_cast<float>(settings.renderDistance);
            const bool showClouds = !adapter || adapter->show_clouds();
            const auto &weather = frameWeather;
            if (showClouds)
                cloudLayer.append(cloudVertices, eye, aim, distance, viewFov,
                                  width / std::max(1.F, height), weather ? &*weather : nullptr);
            auto atmosphere = sample_atmosphere(calendar.solarHour, cycleWeight,
                                                standalone && standalone->atmosphere
                                                    ? standalone->atmosphere(calendar.solarHour)
                                                    : play.definition().atmosphere_lighting());
            const float night = (1.F - atmosphere.ambient[3]) * cycleWeight;
            if (weather) {
                if (options.gullrock) {
                    birch_demo::gullrock::append(scene.vertices, flowingWater, *weather, eye, aim,
                                               static_cast<double>(play.time()) / kWorldTicksPerSecond,
                                               night);
                    birch_demo::gullrock::storm_sky(atmosphere, flowingWater, *weather, eye, night);
                } else if (standalone) {
                    if (standalone->drawWeather && play.ready())
                        standalone->drawWeather(scene, play, *weather, eye, aim, flowingWater, night);
                    // The overcast palette is authored in daylight. Keep night skies dark.
                    auto local = *weather;
                    const float sky = std::lerp(.025F, 1.F, atmosphere.ambient[3]);
                    local.profile.horizon = local.profile.horizon * sky;
                    local.profile.zenith = local.profile.zenith * sky;
                    atmosphere = local.shade(atmosphere);
                } else {
                    atmosphere = weather->shade(atmosphere);
                }
                const auto dropTime = static_cast<float>(presentationTick % (240 * kWorldTicksPerSecond)) /
                                      static_cast<float>(kWorldTicksPerSecond);
                birch_demo::rainwatch::append(flowingWater, play.terrain(), *weather, eye, aim,
                                              weatherSetting, dropTime);
            }
            if (traceFrame) {
                const auto sample = Clock::now();
                frameTiming.pose_sample_ms = trace.elapsed_ms(sample);
                frameTiming.input_forward = forward;
                frameTiming.input_right = strafe;
                if (replica) {
                    frameTiming.replica = replica->trace_sample();
                    if (frameTiming.replica.receivedCount) {
                        frameTiming.snapshot_poll_ms = trace.elapsed_ms(frameTiming.replica.received);
                        frameTiming.snapshot_age_ms = std::chrono::duration<double, std::milli>(
                            sample - frameTiming.replica.received).count();
                    }
                }
                if (dangerHeld && playing && !barPointer) {
                    frameTiming.held_kind = static_cast<int>(dangerHeld->kind);
                    frameTiming.hand_position = dangerHeld->hand.position;
                    frameTiming.hand_angles = dangerHeld->hand.angles;
                }
            }
            const auto waterMotion=play.definition().water_motion();
            auto lights = standalone
                               ? standalone->lighting(eye, encounterLight(eye,worldRenderAlpha))
                               : dangerous ? std::optional{birch_demo::dangerous_lighting(
                                     eye, encounters->cast_light(play, eye, worldRenderAlpha))}
                                           : options.gullrock ? birch_demo::gullrock::lighting(night)
                                                              : play.lighting_volume();
            // Authored underground volumes have solid occluders between
            // galleries. Sample just short of the source (often on a wall).
            if (lights && lights->hazeDensity>0.F) {
                for (auto &lamp:lights->lights) {
                    if (lamp.radius<=0.F) continue;
                    const auto to=lamp.position-eye;
                    const auto d=length(to);
                    if (d<.55F || d>32.F) continue;
                    const auto ray=play.terrain().solid_ray(eye,to/d,d-.45F);
                    if (ray.hit || ray.status!=QueryStatus::complete) lamp.color=lamp.color*.06F;
                }
            }
            const float surfaceTime=(static_cast<float>(presentationTick % (kWorldTicksPerSecond*3600U))+
                                     worldRenderAlpha)/static_cast<float>(kWorldTicksPerSecond);
            if (playing)
                graphicsLab.draw(ui, width, height, fps, renderer.graphics_status());
            if (options.cleanStill || recordIsland) {
                ui.vertices.clear();
                foreground.vertices.clear();
            }
            renderer.draw({eye, eye + aim, viewFov, distance, app::hazeScale[settings.haze],
                           atmosphere, lights, beam, projectileFrame.light, waterMotion,
                           surfaceTime, graphicsLab.resolve()},
                          scene, ui, flowingWater, cloudVertices, foreground.vertices,
                          behindTransparentTerrain.vertices);
        }
        finishPhase(frameTiming.draw_ms);
        if ((recordDanger || recordIsland) && play.ready() && play.time() > beforeRecordedFrame) {
            char filename[32]{};
            std::snprintf(filename, sizeof(filename), "frame-%04u.bmp", recordedFrames++);
            renderer.capture(recordingPath / filename);
            if (walkthroughAudio)
                walkthroughAudio->frame(*audio);
            const bool complete = recordIsland
                                      ? weatherClock.at(play.time()) >=
                                            birch_demo::gullrockWeather.periodSeconds * kWorldTicksPerSecond
                                      : dangerWalk.done();
            if (complete) {
                if (walkthroughAudio)
                    walkthroughAudio->finish();
                std::cout << title << " recording: " << recordedFrames << " frames";
                if (recordDanger)
                    std::cout << ", " << dangerWalk.observed_hits() << " confirmed hits";
                std::cout << '\n';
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
                frameTiming.mode_override = options.gullrock                ? "gullrock_light"
                                            : options.rainwatch               ? "rainwatch_bend"
                                            : dangerous                     ? "dangerous_realm"
                                            : hazardous                     ? "hazardous_realm"
                                            : mode == WorldMode::laboratory ? "laboratory"
                                                                            : "";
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
        if (adapter && adapter->should_stop_for_capture(play))
            running = false;
        const bool sceneFramed = captureScene && !pendingLabShot && stats.pending_jobs == 0;
        if (!shotWalk.empty() && play.time() > 3600)
            throw std::runtime_error("Preview walk stalled");
        const bool shotReady =
            (presentedWorld || !graphicsLab.visible()) && shotWalk.empty() &&
            (!standalone || !standalone->shot || play.time() >= standalone->shot->minimumTicks);
        presentedWorld = play.ready();
        if ((capturePause || sceneFramed || (options.frames && frames >= options.frames && shotReady)) &&
            play.ready())
            running = false;
    }
    editor.finish_trial(renderer.window(), settings, false);
    if (adapter)
        adapter->validate_capture_on_exit();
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
    const char *lodName = distantLod == DistantLod::relief  ? "relief"
                        : distantLod == DistantLod::fine    ? "fine"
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
              << " terrain_limit_bytes=" << tuning.gpu_bytes
              << " local_budget_bytes=" << (videoMemory ? videoMemory->budget_bytes : 0)
              << " local_usage_at_mount=" << (videoMemory ? videoMemory->usage_bytes : 0)
              << " pressure_evictions=" << terrainStats.pressure_evictions
              << " pressure_deferrals=" << terrainStats.pressure_deferrals
              << " liquid_cells=" << terrainStats.liquid_cells
              << " liquid_frontier=" << terrainStats.liquid_frontier
              << " liquid_reached_pond=" << terrainStats.liquid_reached_receiver
              << " distant_lod=" << lodName << " distant_patches=" << visuals.distant.patch_count()
              << " distant_refined_patches=" << distantStats.refined_patches
              << " distant_raised_columns=" << distantStats.raised_columns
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
    if (replica)
        replica->controls(false);
    if (remoteWorldChanged)
        co_return SessionResult::remoteWorldChanged;
    if (returnToPicker && (!standalone || replica))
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
} // namespace

namespace birch::app {

WorldPaths resolve_world_paths() { return world_paths(); }

HostOptions parse_host_options(int argc, char *argv[], bool validateDemoCaptureMenu,
                               const ExtraOptionParser &extraOption) {
    return parse_impl(argc, argv, validateDemoCaptureMenu, extraOption);
}

void print_audio_stats(const AudioMixer &mix) { print_audio_stats_impl(mix); }

WorldSessionTask<SessionResult> run_world_session(
    const HostOptions &options, Renderer &renderer,
    const std::filesystem::path &shaders, const std::filesystem::path &assets,
    WorldMode mode, PreferencesStore &preferences, WorldGamepad &gamepad,
    const PlayerContent &content, AudioMixer *audio, std::uint64_t session,
    WorldMount mount, bool hazardous, bool dangerous,
    const StandaloneSession *standalone, TravelSession *travel) {
    return ::run_world_session(options, renderer, shaders, assets, mode, preferences, gamepad,
                               content, audio, session, std::move(mount), hazardous, dangerous,
                               standalone, travel);
}

} // namespace birch::app

