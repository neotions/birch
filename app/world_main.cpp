#include "world_host.hpp"
#include "playtest_diagnostics.hpp"
#include "../games/birch_demo/audio/hazardous_audio.hpp"
#include "../games/birch_demo/voxel_textures.hpp"
#include "../games/birch_demo/world_packs.hpp"
#include "world_menu.hpp"
#include "birch/path.hpp"
#include "birch/script.hpp"
#ifdef BIRCH_ALPHA_CONSOLE
#include "alpha_console.hpp"
#endif

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#include <array>
#include <iostream>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>

namespace {
using namespace birch;
using namespace birch_demo;

int play_world(app::HostOptions options) {
    const auto paths = app::resolve_world_paths();
    const auto shaders = paths.assets / "engine/shaders";
    const bool scripted = options.replay || options.tour || options.frames ||
                          !options.capture.empty() || !options.trace.empty() || !options.hitRecording.empty() ||
                          !options.hazardRecording.empty() || !options.dangerRecording.empty() ||
                          !options.gullrockRecording.empty() || options.hazardBenchmark;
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
    app::WorldPreferences defaults;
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
    const bool offscreenTour = options.hazardTextureTour || !options.dangerRecording.empty() ||
                               !options.gullrockRecording.empty();
    if (offscreenTour || options.frames || options.vistaFlightBenchmark || options.captureMenu == "title")
        SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "offscreen");
    Renderer renderer("Birch " BIRCH_VERSION, shaders,
                      !options.dangerRecording.empty() ? 1280 : offscreenTour ? 960 : selected.settings.window.width,
                      !options.dangerRecording.empty() ? 720 : offscreenTour ? 600 : selected.settings.window.height,
                      true, selected.settings.antialiasing);
    renderer.set_voxel_texture_files(birch_demo::voxel_texture_files(paths.assets));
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
    const bool offlineAudio = !options.hazardRecording.empty() || !options.dangerRecording.empty() ||
                              !options.gullrockRecording.empty();
    if (!options.audioOff && (offlineAudio || audio_backend_name() != std::string_view{"disabled"})) {
        const std::array actionSounds{
            AudioActionAsset{SoundCue::gameAction1, paths.assets / "games/birch_demo/audio/wand-release.wav"}};
        audio = std::make_unique<AudioMixer>(paths.assets / "engine/assets", birch_demo::demo_audio_loops(),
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

    auto mode = options.mode.value_or(WorldMode::peaceful);
    auto scene = options.gullrock    ? DemoSelection::gullrock
                 : options.rainwatch ? DemoSelection::rainwatch
                 : options.dangerous ? DemoSelection::dangerous
                 : options.hazardous ? DemoSelection::hazardous
                                     : DemoSelection::legacy;
    bool pick = scene == DemoSelection::legacy && !options.mode && !options.replay &&
                !options.tour && !options.frames && options.trace.empty() &&
                options.capture.empty();
    for (;;) {
        if (pick) {
            if (renderer.window()) {
                SDL_SetWindowRelativeMouseMode(renderer.window(), false);
                SDL_SetWindowTitle(renderer.window(), "Birch " BIRCH_VERSION);
            }
            const auto choice = app::choose_mode(renderer, preferences, gamepad);
            if (!choice)
                return 0;
            scene = choice->scene;
            mode = choice->legacyMode.value_or(WorldMode::peaceful);
        }
        // Session ownership ends before the picker draws another frame.
        const bool hazardous = scene == DemoSelection::hazardous;
        options.rainwatch = scene == DemoSelection::rainwatch;
        options.gullrock = scene == DemoSelection::gullrock;
        const auto hazardContent = hazardous
            ? std::optional{load_player_content(paths.assets / "games/birch_demo/hazardous_content.lua")}
            : std::nullopt;
        auto mount = load_demo_world_pack(paths.packs, mode, scene, options.hazardDensity);
        auto run = app::run_world_session(
            options, renderer, shaders, paths.assets, mode, preferences, gamepad,
            hazardContent ? *hazardContent : content, audio.get(), ++audioSession, std::move(mount),
            hazardous, scene == DemoSelection::dangerous);
        run.resume();
        const auto result = run.result();
        if (audio && options.audioStats)
            app::print_audio_stats(*audio);
        if (result != app::SessionResult::returnToPicker)
            return result == app::SessionResult::replayIncomplete ? 1 : 0;
        options.trace.clear();
        pick = true;
    }
}

} // namespace

int main(int argc, char *argv[]) {
    try {
#ifdef BIRCH_ALPHA_CONSOLE
        if (auto status = birch::app::diagnostics::launch(argc, argv, {"birch", BIRCH_VERSION, "default"}))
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
                << "world_playtest [--peaceful | --mini | --xtreme | --mountain-vista | "
                   "--laboratory | --hazardous | --dangerous | "
                   "--gullrock-light | --rainwatch-bend] [--replay | "
                   "--sprint-replay | --tour] [--frames N] [--weather-second 0-480] "
                   "[--terrain-quality standard|high|ultra] [--haze normal|light|clear|off] "
                   "[--detail-radius 2-8] [--stream-workers 2-16] [--upload-mib 1-8] "
                   "[--view-distance METRES] [--distant-lod alpha|fine|stepped|relief] "
                   "[--vista-flight-benchmark] "
                   "[--near-only] [--ridge-view | --vista-overlook] "
                   "[--profile DIRECTORY] [--capture FILE] [--capture-menu "
                   "picker|pause|distance|confirm] "
                   "[--capture-pond "
                   "shore|underwater|creek|creek-later|creek-night|creek-console|creek-console-"
                   "night|loon-dive] [--capture-resident NAME] "
                   "[--capture-lab hall|leap|breath|dive|overlap|map|bag|jump-lane|basin|shovel] "
                   "[--audio-off] [--audio-mono] [--audio-stats] [--trace FILE] "
                   "[--record-hit-lane DIRECTORY] [--record-hazardous-textures DIRECTORY] "
                   "[--record-dangerous DIRECTORY] [--record-gullrock DIRECTORY]\n";
            return 0;
        }
        birch::app::diagnostics::event("load-world");
        return play_world(birch::app::parse_host_options(argc, argv));
    } catch (const std::exception &error) {
        birch::app::diagnostics::exception(error);
        std::cerr << "World: " << error.what() << '\n';
        return 1;
    }
}
