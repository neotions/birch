#include "character_save.hpp"
#include "disciplines.hpp"
#include "dungeon_world.hpp"
#include "launch.hpp"
#include "opening_study.hpp"
#include "session_runtime.hpp"
#include "coop_client.hpp"
#include "coop_session.hpp"
#include "../shared/identity/discord_oauth.hpp"
#include "soundtrack.hpp"
#include "title_menu.hpp"
#include "voxel_textures.hpp"
#include "../birch_demo/audio/hazardous_audio.hpp"
#include "../../app/choice_form_screen.hpp"
#include "../../app/instance_loading.hpp"
#include "../../app/world_host.hpp"
#ifdef BIRCH_ALPHA_CONSOLE
#include "../../app/alpha_console.hpp"
#endif

#include "birch/path.hpp"
#include "birch/script.hpp"

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#include <array>
#include <cmath>
#include <chrono>
#include <iostream>
#include <thread>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace {
using namespace birch;

int play_cavern(app::HostOptions options, std::string_view cavernPreview,
                std::string_view coopPlayInvite = {}, std::string_view coopPlayerName = "Adventurer",
                std::filesystem::path selfExe = {}) {
    const auto paths = app::resolve_world_paths();
    const auto shaders = paths.assets / "engine/shaders";
    const bool scripted = options.replay || options.tour || options.frames ||
                          !options.capture.empty() || !options.trace.empty() || !options.hitRecording.empty() ||
                          !options.hazardRecording.empty() || !options.dangerRecording.empty() ||
                          options.hazardBenchmark;
    auto profile = options.profile;
    const bool openingWalk = cavernPreview == "opening-walk";
    if (options.mode || options.hazardous || options.dangerous || options.tideglass ||
        options.replay || options.tour || options.hazardBenchmark || options.vistaFlightBenchmark ||
        !options.hitRecording.empty() || !options.hazardRecording.empty() || !options.dangerRecording.empty() ||
        !options.captureLab.empty() || !options.capturePond.empty() || !options.captureResident.empty())
        throw std::invalid_argument("Dangerous Cavern does not mount Birch Demo worlds or capture routes");
    if (!cavernPreview.empty() && !options.frames && !openingWalk)
        throw std::invalid_argument("Cavern preview requires an offscreen --frames run");
    if (!options.captureMenu.empty() &&
        (options.captureMenu != "title" || options.capture.empty() || options.frames ||
         !cavernPreview.empty()))
        throw std::invalid_argument("--capture-menu title requires --capture FILE without a world preview");

    if (openingWalk)
        profile.clear();
    if (profile.empty() && !scripted && !openingWalk) {
        if (paths.development)
            profile = paths.assets / "build" / "dangerous-cavern-profile";
        else if (char *path = SDL_GetPrefPath("Birch", "Dangerous Cavern")) {
            profile = path_from_utf8(path);
            SDL_free(path);
        } else {
            std::cerr << "Birch preferences: " << SDL_GetError() << '\n';
        }
    }
    app::WorldPreferences defaults;
    defaults.settings.renderDistance = 1200; // Complete 960 m valley from an off-center spawn.
    defaults.settings.haze = 1;              // Keep the far ridge silhouettes distinct.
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
    renderer.set_voxel_texture_files(dangerous_cavern::voxel_texture_files(paths.assets));
    if (options.captureMenu == "title") {
        dangerous_cavern::draw_title(
            renderer, {static_cast<float>(renderer.width()), static_cast<float>(renderer.height())},
            0, BIRCH_CAVERN_VERSION);
        renderer.capture(options.capture);
        return 0;
    }

    app::WorldGamepad gamepad(!scripted);
    const auto content = load_player_content(paths.assets / "engine/assets/world_items.lua");
    std::unique_ptr<AudioMixer> audio;
    std::unique_ptr<AudioDevice> device;
    std::uint64_t audioSession = 0;
    if (!options.audioOff && audio_backend_name() != std::string_view{"disabled"}) {
        const auto wandAudio = paths.assets / "games/dangerous_cavern/audio";
        const std::array actionSounds{
            AudioActionAsset{SoundCue::gameAction1, wandAudio / "wand-flux.wav"},
            AudioActionAsset{SoundCue::gameAction2, wandAudio / "wand-ice.wav"},
            AudioActionAsset{SoundCue::gameAction3, wandAudio / "wand-fire.wav"}};
        const auto encounterSounds = dangerous_cavern::encounter_audio_assets(wandAudio);
        audio = std::make_unique<AudioMixer>(paths.assets / "engine/assets", birch_demo::hazardous_audio_loops(),
                                             paths.assets / "games/birch_demo/audio/hit-confirm.wav",
                                             actionSounds,
                                             paths.assets / "games/birch_demo/audio/hit-critical.wav",
                                             encounterSounds);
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

    using namespace dangerous_cavern;
    const Session cavern;
    std::optional<Soundtrack> soundtrack;
    if (audio && !options.frames && options.capture.empty())
        soundtrack.emplace(paths.assets / "games/dangerous_cavern/audio", options.audioStats);

    app::StandaloneSession game{"Dangerous Cavern", BIRCH_CAVERN_VERSION,
        starter_item_positions(), starterYaw, starterPitch,
        cave_lighting, {},
        atmosphere_lighting,
        [night = Session::NightActors{}](WorldPlay &play, birch_demo::DangerousEncounters &encounters,
                                         const WorldCalendar &time, bool cycleEnabled) mutable {
            night.sync(play, encounters, time, cycleEnabled);
        },
        progression, award_combat_experience};
    if (const auto shot = cavern.preview(cavernPreview))
        game.shot = app::StandaloneSession::Shot{shot->feet, shot->yaw, shot->pitch, shot->solarHour};
    game.groundSlide = groundSlide;

    auto cavernContent = content;
    cavernContent.experience = experienceRange;
    std::optional<CharacterSave> character;
    bool testMode = false;
#ifdef _WIN32
    if (!coopPlayInvite.empty()) {
        SDL_SetWindowTitle(renderer.window(), "Dangerous Cavern Co-op");
        CoopClientLaunch launch;
        launch.inviteUri = std::string(coopPlayInvite);
        launch.displayName = std::string(coopPlayerName);
        launch.gameVersion = BIRCH_CAVERN_VERSION;
        launch.maxFrames = options.frames;
        launch.capturePath = options.capture;
        const auto res = run_coop_client(renderer, launch, paths.packs);
        if (!res.returnError.empty()) {
            std::cerr << "Dangerous Cavern Co-op: " << res.returnError << "\n";
            return 1;
        }
        return 0;
    }
#endif
    if (!openingWalk && !options.frames && options.capture.empty()) {
        SDL_SetWindowTitle(renderer.window(), "Dangerous Cavern");
#ifdef _WIN32
        LocalCoopHostProcess localHost;
        std::string localHostInvite;
#endif
        for (;;) {
            const auto mode = choose_title(renderer, gamepad, BIRCH_CAVERN_VERSION);
            if (!mode || *mode == TitleChoice::exit)
                return 0;
#ifdef _WIN32
            if (*mode == TitleChoice::coop) {
                std::string coopError;
                for (;;) {
                    const auto sub = choose_coop_menu(renderer, gamepad, BIRCH_CAVERN_VERSION, coopError);
                    coopError.clear();
                    if (sub.action == CoopMenuResult::Action::cancel)
                        break;
                    CoopClientLaunch launch;
                    launch.gameVersion = BIRCH_CAVERN_VERSION;
                    if (sub.action == CoopMenuResult::Action::hostLocal) {
                        if (!localHost.running()) {
                            draw_coop_status_screen(renderer, "Starting local host...",
                                                    "Preparing Birch Brook and Wren's Shelf...", "Please wait",
                                                    BIRCH_CAVERN_VERSION);
                            if (!localHost.start(selfExe, localHostInvite, coopError))
                                continue;
                            SDL_SetClipboardText(localHostInvite.c_str());
                            std::cout << "Local Co-op Invite: " << localHostInvite << std::endl;
                        }
                        launch.inviteUri = localHostInvite;
                        launch.displayName = "Host";
                        launch.ownsLocalHost = true;
                    } else {
                        launch.inviteUri = sub.inviteUri;
                        launch.displayName = "Guest";
                        launch.ownsLocalHost = localHost.running() && (sub.inviteUri == localHostInvite);
                    }
                    const auto exit = run_coop_client(renderer, launch, paths.packs);
                    if (exit.stopLocalHost) {
                        localHost.stop();
                        localHostInvite.clear();
                    }
                    if (!exit.returnError.empty())
                        coopError = exit.returnError;
                }
                continue;
            }
#endif
            testMode = *mode == TitleChoice::dungeonTest;
            break;
        }
    }

    CavernInstanceConfig overworldCfg;
    overworldCfg.starterItems = game.starterItems;
    overworldCfg.spawnYaw = game.spawnYaw;
    overworldCfg.spawnPitch = game.spawnPitch;
    overworldCfg.awardCombatExperience = true;
    overworldCfg.dungeonTest = testMode;
    overworldCfg.captureDamage = cavernPreview == "damage-feedback";
    overworldCfg.soundtrack = soundtrack ? &*soundtrack : nullptr;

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
        std::optional<DisciplineSlot> savedDiscipline;
        if (!profile.empty() && !testMode) {
            savedDiscipline.emplace(profile / "discipline.sqlite3");
            overworldCfg.discipline = savedDiscipline->choice();
            if (!overworldCfg.discipline && savedDiscipline->read.status != SaveSlotStatus::missing)
                throw std::runtime_error("Dangerous Cavern: the starting discipline could not be read. It was not changed.");
        }
        const auto previous = overworldCfg.discipline
            ? std::optional{static_cast<std::size_t>(*overworldCfg.discipline) - 1U}
            : std::nullopt;
        const auto choice = app::choose_form(
            renderer, gamepad,
            {"Choose your class", "Choose your starting weapon and ability. Gear is never class-locked.",
             disciplineChoices, testMode ? "Enter the cavern" : "Enter Birch Brook", "Cancel"},
            previous);
        if (!choice)
            return 0;
        overworldCfg.discipline = static_cast<Discipline>(choice->value);
        if (savedDiscipline && !savedDiscipline->confirm(*overworldCfg.discipline))
            throw std::runtime_error("Dangerous Cavern: could not save your class.");
    }

    // Both instance shells need the same health range so travel preserves wounds.
    cavernContent.health = discipline_health(cavernContent.health, overworldCfg.discipline.value_or(Discipline::magic));

    auto cave = game;
    cave.shot.reset();
    cave.spawnYaw = dungeon::spawnYaw;
    cave.spawnPitch = 0.F;
    cave.lighting = dungeon::lighting;
    cave.encounters = {};
    cave.atmosphere = {};

    CavernInstanceConfig caveCfg = overworldCfg;
    caveCfg.dungeon = true;
    caveCfg.spawnYaw = cave.spawnYaw;
    caveCfg.spawnPitch = cave.spawnPitch;

    std::array travel{
        app::TravelSession{0, "Birch Brook", false, {}, false},
        app::TravelSession{1, "Dangerous Cavern", false, {}, testMode}
    };
    // Each run owns its actors, edits and clock. Only the player travels.
    // Keep the source suspended until the destination can actually receive it.
    std::array<std::optional<app::WorldSessionTask<app::SessionResult>>, 2> runs;
    const bool interactive = !options.frames && options.capture.empty();
    const auto preview = cavernPreview;
    const bool openingPreview = openingWalk || preview == "opening-entry" ||
                                preview == "opening-overlook" || preview == "opening-bank";
    const bool dungeonPreview = openingPreview || preview == "descent-overlook" ||
                                preview == "descent-gallery" || preview == "descent-basin" ||
                                preview == "descent-boss" || preview == "dungeon" ||
                                preview == "cistern" || preview == "quarry" ||
                                preview == "upper-works" || preview == "zipline" ||
                                preview == "damage-feedback";
    caveCfg.cavernDescent = !openingPreview && (preview.empty() || preview == "dungeon" || preview.starts_with("descent-"));
    if (caveCfg.cavernDescent) {
        cave.spawnYaw = 1.51F;
        caveCfg.spawnYaw = 1.51F;
        cave.lighting = opening::descent_lighting;
    }
    if ((!interactive || openingWalk) && dungeonPreview) {
        caveCfg.discipline = Discipline::magic;
        caveCfg.dungeonTest = true;
        travel[1].seedTestKit = !openingPreview;
        if (openingPreview) {
            caveCfg.openingStudy = true;
            caveCfg.dungeonTest = false;
            cave.lighting = opening::lighting;
            cave.spawnYaw = 1.51F;
            caveCfg.spawnYaw = 1.51F;
            if (preview == "opening-entry") cave.shot = app::StandaloneSession::Shot{opening::spawn, 1.51F, .02F, {}};
            if (preview == "opening-overlook") cave.shot = app::StandaloneSession::Shot{opening::overlook, 1.56F, .20F, {}};
            if (preview == "opening-bank") cave.shot = app::StandaloneSession::Shot{opening::bank, -1.68F, -.16F, {}};
        }
        if (preview == "descent-overlook") cave.shot = app::StandaloneSession::Shot{opening::overlook, 1.56F, .20F, {}};
        if (preview == "descent-gallery") cave.shot = app::StandaloneSession::Shot{dungeon::at(106, 51, 139), 0.22F, -.03F, {}};
        if (preview == "descent-basin") cave.shot = app::StandaloneSession::Shot{dungeon::at(140, 30, 106), 1.00F, -.08F, {}};
        if (preview == "descent-boss") cave.shot = app::StandaloneSession::Shot{dungeon::at(171, 22, 67), 1.58F, -.02F, {}};
        if (preview == "cistern") cave.shot = app::StandaloneSession::Shot{dungeon::at(132, 29, 170), -.46F, -.06F, {}};
        if (preview == "quarry") cave.shot = app::StandaloneSession::Shot{dungeon::at(203, 53, 155), -1.78F, 0.F, {}};
        if (preview == "upper-works") cave.shot = app::StandaloneSession::Shot{dungeon::at(213, 82, 59), -1.55F, 0.F, {}};
        if (preview == "damage-feedback") cave.shot = app::StandaloneSession::Shot{dungeon::at(181, 53, 158), 3.14159265F, .04F, {}};
        if (preview == "zipline") cave.shot = app::StandaloneSession::Shot{dungeon::at(70, 91, 140), 1.22F, -.33F, {}};
    }

    game.createAdapter = [overworldCfg]() -> std::unique_ptr<app::StandaloneGameAdapter> {
        return std::make_unique<CavernSessionRuntime>(overworldCfg);
    };
    cave.createAdapter = [caveCfg]() -> std::unique_ptr<app::StandaloneGameAdapter> {
        return std::make_unique<CavernSessionRuntime>(caveCfg);
    };

    std::size_t active = testMode || dungeonPreview ? 1U : 0U;
    const auto mountSession = [&](std::size_t slot) {
        auto spec = slot && (openingPreview || caveCfg.cavernDescent)
                        ? app::WorldMount{WorldDefinition{opening::scene(caveCfg.cavernDescent)}, opening::bounds}
                    : slot ? app::WorldMount{dungeon::load_pack(paths.packs / dungeon::packName), dungeon::bounds}
                           : app::WorldMount{dangerous_cavern::load(paths.packs / dangerous_cavern::packName),
                                             dangerous_cavern::playable_bounds()};
        runs[slot].emplace(app::run_world_session(
            options, renderer, shaders, paths.assets, birch_demo::WorldMode::peaceful,
            preferences, gamepad, cavernContent, audio.get(), ++audioSession,
            std::move(spec), false, false, false, slot ? &cave : &game, &travel[slot]));
    };
    const auto select = [&](std::size_t slot) { renderer.set_terrain_layer(travel[slot].layer); };
    travel[0].seedPlayKit = active == 0;
    select(active);
    mountSession(active);
    app::SessionResult result{};
    for (;;) {
        select(active);
        auto &current = *runs[active];
        current.resume();
        if (current.done()) {
            result = current.result();
            break;
        }
        if (current.yielded().stop != app::SessionStop::travel)
            continue;
        const auto next = 1U - active;
        if (audio)
            audio->publish({}, selected.settings.sound);
        select(next);
        app::draw_instance_loading(renderer, travel[next].destination);
        const bool cold = !runs[next];
        try {
            if (cold) {
                // Only the initial test session grants its kit.
                travel[next].seedTestKit = false;
                if (next == 0 && testMode) {
                    const auto route = cave_waypoints();
                    const auto feet = route[route.size() - 2];
                    const auto toward = route.back() - feet;
                    game.shot = app::StandaloneSession::Shot{feet, std::atan2(toward.x, toward.z), 0.F, {}};
                }
                mountSession(next);
                runs[next]->resume();
                if (runs[next]->done()) {
                    result = runs[next]->result();
                    break;
                }
            }
            auto *source = current.yielded().world;
            auto *destination = runs[next]->yielded().world;
            if (source->transfer_player_to(*destination) == PlayerTransferResult::success) {
                travel[active].failure = {};
                travel[next].arrivalSlot = std::exchange(travel[active].arrivalSlot, std::nullopt);
                active = next;
                continue;
            }
            std::cerr << "Birch: instance transfer refused for " << travel[next].destination << '\n';
        } catch (const std::exception &e) {
            std::cerr << "Birch: could not prepare instance: " << e.what() << '\n';
        }
        if (cold)
            runs[next].reset();
        travel[active].failure = "Could not enter destination";
    }
    // Tear down each suspended terrain sink against its own renderer layer.
    for (std::size_t n = 0; n < runs.size(); ++n) {
        select(n);
        runs[n].reset();
    }
    renderer.set_terrain_layer(0);
    if (audio && options.audioStats)
        app::print_audio_stats(*audio);
    return result == app::SessionResult::replayIncomplete || result == app::SessionResult::saveFailed ? 1 : 0;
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
            std::cout << "Dangerous Cavern " BIRCH_CAVERN_VERSION " | Birch " BIRCH_VERSION "\n";
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--identity-status") {
            birch::identity::DiscordOAuthProvider discord;
            birch::identity::GuestIdentityProvider guest("Adventurer");
            std::cout << "Dangerous Cavern " BIRCH_CAVERN_VERSION " | identity="
                      << (discord.configured() ? "discord+guest" : "guest") << "\n";
            return 0;
        }
#ifdef _WIN32
        if (argc >= 3 && std::string_view(argv[1]) == "--coop-host") {
            const auto reqPort = static_cast<std::uint16_t>(std::stoi(argv[2]));
            const int maxTicks = argc >= 4 ? std::stoi(argv[3]) : 360;
            auto cfg = birch_demo::demo_streaming_config(birch_demo::WorldMode::mountainVista);
            cfg.radii = {2, 3, 4};
            const auto packs = app::resolve_world_paths().packs;
            birch::WorldPlay brook(dangerous_cavern::load(packs / dangerous_cavern::packName), nullptr, cfg);
            birch::WorldPlay wrens(dangerous_cavern::dungeon::load_pack(packs / dangerous_cavern::dungeon::packName), nullptr, cfg);
            const auto waitReady = [](birch::WorldPlay &w) {
                const auto dl = std::chrono::steady_clock::now() + std::chrono::seconds(15);
                while (!w.ready() && std::chrono::steady_clock::now() < dl) {
                    w.pump();
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
                }
            };
            waitReady(brook);
            waitReady(wrens);
            const auto path = dangerous_cavern::starter_exit_waypoints();
            const dangerous_cavern::CavernCoopSession::PartySpawns spawns{path[2], path[3]};
            dangerous_cavern::CavernCoopSession coop(brook, &wrens, 7, 60.F, {}, spawns);
            const auto inv = coop.issue_party_invite(4, 720000);
            birch::net::SessionLoopbackServer server(
                coop.scheduler(),
                [&](std::uint64_t tok, const std::string &name) { return coop.join_party(tok, name); },
                [&](birch::net::SessionId sid) { return coop.build_wire_snapshot(sid); },
                [&](birch::net::SessionId sid, std::uint32_t seq, std::span<const std::byte> payload) {
                    coop.apply_actor_input(sid, seq, payload);
                });
            if (!server.listen(reqPort)) {
                std::cerr << "Dangerous Cavern --coop-host: failed to bind port " << reqPort << "\n";
                return 3;
            }
            const auto ref = birch::identity::encode_opaque_invite({"127.0.0.1", server.port(), inv.token});
            std::cout << "Dangerous Cavern " BIRCH_CAVERN_VERSION " coop-host listening=127.0.0.1:"
                      << server.port() << " invite=" << ref << std::endl;
            // Monotonic 120 Hz fixed-tick host loop (maxTicks == 0 runs until terminated).
            constexpr auto kTickPeriod = std::chrono::microseconds(8333);
            auto nextTick = std::chrono::steady_clock::now();
            for (int t = 0; maxTicks == 0 || t < maxTicks; ++t) {
                const bool broadcastPose = (t % 6) == 0; // 20 Hz pose broadcast
                server.pump_and_step([&](birch::GrowthTick) { coop.step_worlds(); }, true, broadcastPose);
                nextTick += kTickPeriod;
                const auto now = std::chrono::steady_clock::now();
                if (now + std::chrono::milliseconds(1) < nextTick)
                    std::this_thread::sleep_until(nextTick);
                else if (now > nextTick + kTickPeriod * 4)
                    nextTick = now; // Bound catch-up after host pause.
                if (t > 0 && (t % 600) == 0) {
                    const auto m = coop.scheduler().metrics();
                    std::cout << "[Localhost Co-op Host] tick=" << t
                              << " peers=" << server.connected_peer_count()
                              << " p95_tick_us=" << m.p95TickMicros
                              << " p99_tick_us=" << m.p99TickMicros
                              << " oldest_q_age=" << m.oldestQueueAgeTicks
                              << " p95_confirm_us=" << m.p95ConfirmMicros
                              << " bytes_in=" << server.total_bytes_in()
                              << " bytes_out=" << server.total_bytes_out() << std::endl;
                }
            }
            const auto m = coop.scheduler().metrics();
            std::cout << "[Localhost Co-op Host Summary] ticks=" << m.ticksProcessed
                      << " p95_tick_us=" << m.p95TickMicros
                      << " p99_tick_us=" << m.p99TickMicros
                      << " oldest_q_age=" << m.oldestQueueAgeTicks
                      << " p95_confirm_us=" << m.p95ConfirmMicros
                      << " p99_confirm_us=" << m.p99ConfirmMicros
                      << " bytes_in=" << server.total_bytes_in()
                      << " bytes_out=" << server.total_bytes_out() << std::endl;
            return 0;
        }
        if (argc == 3 && std::string_view(argv[1]) == "--coop-join") {
            const auto ref = birch::identity::decode_opaque_invite(argv[2]);
            if (!ref) {
                std::cerr << "Dangerous Cavern --coop-join: invalid invite URI\n";
                return 2;
            }
            birch::identity::GuestIdentityProvider guest("Adventurer");
            birch::net::SessionLoopbackClient client;
            if (!client.connect_to(ref->host, ref->port)) {
                std::cerr << "Dangerous Cavern --coop-join: connect failed\n";
                return 3;
            }
            const auto grant = client.join(ref->inviteToken, guest.current_identity()->displayName);
            if (!grant) {
                std::cerr << "Dangerous Cavern --coop-join: admission rejected\n";
                return 4;
            }
            std::cout << "Dangerous Cavern " BIRCH_CAVERN_VERSION " coop-joined session="
                      << grant->session.value << " actor=" << grant->actorId
                      << " rev=" << grant->snapshotRevision << "\n";
            return 0;
        }
#endif
        if (argc == 2 && std::string_view(argv[1]) == "--help") {
            std::cout << "dangerous_cavern [--profile DIRECTORY] [--audio-off] "
                         "[--capture-menu title --capture FILE] "
                         "[--frames N --capture FILE --cavern-preview town|brook|woods|woods-night|valley|mouth|interior|ridge|dungeon]\n";
            return 0;
        }
        std::string_view cavernPreview;
        std::string_view coopPlayInvite;
        std::string_view coopPlayerName = "Adventurer";
        auto options = birch::app::parse_host_options(
            argc, argv, false, [&](int &i, int count, char *args[]) -> bool {
                if (std::string_view(args[i]) == "--coop-play" && i + 1 < count) {
                    coopPlayInvite = args[++i];
                    return true;
                }
                if (std::string_view(args[i]) == "--player-name" && i + 1 < count) {
                    coopPlayerName = args[++i];
                    return true;
                }
                if (std::string_view(args[i]) == "--cavern-preview" && i + 1 < count) {
                    cavernPreview = args[++i];
                    if (cavernPreview != "mouth" && cavernPreview != "woods" &&
                        cavernPreview != "interior" && cavernPreview != "town" &&
                        cavernPreview != "ridge" && cavernPreview != "brook" &&
                        cavernPreview != "valley" && cavernPreview != "woods-night" &&
                        cavernPreview != "dungeon" && cavernPreview != "zipline" &&
                        cavernPreview != "descent-overlook" && cavernPreview != "descent-gallery" &&
                        cavernPreview != "descent-basin" && cavernPreview != "descent-boss" &&
                        cavernPreview != "cistern" && cavernPreview != "quarry" &&
                        cavernPreview != "upper-works" && cavernPreview != "damage-feedback" &&
                        cavernPreview != "opening-entry" && cavernPreview != "opening-overlook" &&
                        cavernPreview != "opening-bank" && cavernPreview != "opening-walk")
                        throw std::invalid_argument("Unknown Dangerous Cavern preview");
                    return true;
                }
                return false;
            });
        return play_cavern(std::move(options), cavernPreview, coopPlayInvite, coopPlayerName,
                           argc > 0 && argv[0] ? std::filesystem::path(argv[0]) : std::filesystem::path{});
    } catch (const std::exception &error) {
        std::cerr << "World: " << error.what() << '\n';
        return 1;
    }
}
