#include "character_save.hpp"
#include "disciplines.hpp"
#include "dungeon_world.hpp"
#include "launch.hpp"
#include "opening_study.hpp"
#include "session_runtime.hpp"
#include "../shared/identity/discord_oauth.hpp"
#include "soundtrack.hpp"
#include "title_menu.hpp"
#include "voxel_textures.hpp"
#ifdef _WIN32
#include "campaign_menu.hpp"
#include "campaign_presentation.hpp"
#include "campaign_bootstrap.hpp"
#endif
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
#include <iostream>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace {
using namespace birch;

#ifdef _WIN32
// Returns false when a native window-close request exits the game.
bool play_campaign_menu(const app::HostOptions &options, Renderer &renderer, const app::WorldPaths &paths,
                        app::PreferencesStore &preferences, app::WorldGamepad &gamepad,
                        const PlayerContent &content, AudioMixer *audio, std::uint64_t &audioSession,
                        dangerous_cavern::campaign::Lobby &lobby, dangerous_cavern::Soundtrack *soundtrack) {
    using namespace dangerous_cavern;
    using namespace dangerous_cavern::campaign;
    constexpr std::string_view version = BIRCH_CAVERN_VERSION;
    const auto id = SDL_GetWindowID(renderer.window());
    std::string notice;
    const auto copy_invite = [&] {
        return SDL_SetClipboardText(lobby.local_invite().data());
    };
    for (;;) {
        const auto selection = menu_detail::choose_option(renderer, gamepad, version, lobby.owns_host(), notice);
        notice.clear();
        if (selection.action == LobbyAction::closeWindow)
            return false;
        if (selection.action == LobbyAction::back)
            return true;
        if (selection.action == LobbyAction::copyInvite) {
            notice = copy_invite() ? "Invite copied." : "Could not copy the invite. Try again.";
            continue;
        }
        if (selection.action == LobbyAction::stopHost) {
            lobby.stop_host();
            notice = "Local host stopped.";
            continue;
        }
        if (!lobby.begin(selection.action, selection.invite)) {
            notice = lobby.error();
            continue;
        }

        bool copied = selection.action == LobbyAction::hostLocal && lobby.owns_host() && copy_invite();
        const auto wait_for = [&](LobbyPhase ready) {
            while (lobby.phase() != ready && lobby.phase() != LobbyPhase::failed && lobby.phase() != LobbyPhase::idle) {
                SDL_Event event;
                while (SDL_PollEvent(&event)) {
                    if (menu_detail::closes(event, id))
                        return false;
                    gamepad.translate(event, true);
                    if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat &&
                        (event.key.windowID == id || event.key.windowID == 0U) &&
                        event.key.scancode == SDL_SCANCODE_ESCAPE) {
                        lobby.cancel();
                        return true;
                    }
                }
                lobby.poll();
                if (lobby.take_invite_published())
                    copied = copy_invite();
                if (lobby.phase() == ready || lobby.phase() == LobbyPhase::failed)
                    break;
                const auto heading = lobby.phase() == LobbyPhase::startingHost ? "Starting local host"
                    : lobby.phase() == LobbyPhase::entering ? "Entering Birch Brook" : "Connecting";
                menu_detail::draw_screen(renderer, version, heading, "Press Esc to cancel.");
                SDL_Delay(16);
            }
            return true;
        };
        if (!wait_for(LobbyPhase::chooseClass)) {
            lobby.cancel();
            return false;
        }
        if (lobby.phase() != LobbyPhase::chooseClass) {
            notice = lobby.error();
            continue;
        }

        bool windowClosed{};
        const auto choice = app::choose_form(
            renderer, gamepad,
            {"Choose your class", copied ? "Invite copied. Paste it in Co-op → Join Invite in the other window."
                                         : "Choose your starting weapon and ability. Gear is never class-locked.",
             disciplineChoices, "Enter Birch Brook", "Cancel"},
            {}, [&] { lobby.poll(); return lobby.phase() == LobbyPhase::chooseClass; }, &windowClosed);
        if (!choice || !lobby.choose(static_cast<Discipline>(choice->value))) {
            notice = lobby.error();
            if (!copied && selection.action == LobbyAction::hostLocal && lobby.owns_host() && notice.empty())
                notice = "Use Copy Invite to share your local session.";
            lobby.cancel();
            if (windowClosed)
                return false;
            continue;
        }
        if (!wait_for(LobbyPhase::playing)) {
            lobby.cancel();
            return false;
        }
        if (lobby.phase() != LobbyPhase::playing) {
            notice = lobby.error();
            continue;
        }

        const auto result = run_campaign_client(options, renderer, paths, preferences, gamepad, lobby.client(),
                                                 content, audio, audioSession,
                                                 selection.action == LobbyAction::hostLocal ? lobby.local_invite()
                                                                                           : std::string_view{},
                                                 soundtrack);
        lobby.cancel();
        if (result.closeWindow)
            return false;
        notice = result.error;
    }
}
#endif

int play_cavern(app::HostOptions options, std::string_view cavernPreview) {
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
    auto titleMode = TitleChoice::play;
    if (!openingWalk && !options.frames && options.capture.empty()) {
        SDL_SetWindowTitle(renderer.window(), "Dangerous Cavern");
#ifdef _WIN32
        campaign::Lobby campaignLobby;
#endif
        for (;;) {
            const auto mode = choose_title(renderer, gamepad, BIRCH_CAVERN_VERSION);
            if (!mode || *mode == TitleChoice::exit)
                return 0;
#ifdef _WIN32
            if (*mode == TitleChoice::coop) {
                if (!play_campaign_menu(options, renderer, paths, preferences, gamepad, cavernContent,
                                        audio.get(), audioSession, campaignLobby,
                                        soundtrack ? &*soundtrack : nullptr))
                    return 0;
                continue;
            }
#endif
            titleMode = *mode;
            break;
        }
    }
    const bool testMode = titleMode == TitleChoice::dungeonTest;
    const auto characterProfile = character_profile(titleMode, profile);

    CavernInstanceConfig overworldCfg;
    overworldCfg.starterItems = game.starterItems;
    overworldCfg.spawnYaw = game.spawnYaw;
    overworldCfg.spawnPitch = game.spawnPitch;
    overworldCfg.awardCombatExperience = true;
    overworldCfg.dungeonTest = testMode;
    overworldCfg.captureDamage = cavernPreview == "damage-feedback";
    overworldCfg.soundtrack = soundtrack ? &*soundtrack : nullptr;

    if (!characterProfile.empty()) {
        character.emplace(characterProfile / "character.sqlite3");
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
        if (!characterProfile.empty()) {
            savedDiscipline.emplace(characterProfile / "discipline.sqlite3");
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
#ifdef _WIN32
        if (argc >= 2 && std::string_view(argv[1]) == "--verify-coop-bootstrap")
            return dangerous_cavern::campaign::verify_bootstrap(argc, argv);
#endif
        for (int i = 1; i < argc; ++i) {
            const std::string_view option = argv[i];
            if (option == "--coop-host" || option == "--coop-join" ||
                option == "--coop-play" || option == "--player-name") {
                std::cerr << "Use Co-op in the game menu. For a separate host, run dangerous_cavern_host.exe.\n";
                return 2;
            }
        }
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
        if (argc == 2 && std::string_view(argv[1]) == "--help") {
            std::cout << "dangerous_cavern [--profile DIRECTORY] [--audio-off] "
                         "[--capture-menu title --capture FILE] "
                         "[--frames N --capture FILE --cavern-preview town|brook|woods|woods-night|valley|mouth|interior|ridge|dungeon]\n";
#ifdef _WIN32
            std::cout << "Open Co-op in the title menu to host or join a local campaign.\n";
#endif
            return 0;
        }
        std::string_view cavernPreview;
        auto options = birch::app::parse_host_options(
            argc, argv, false, [&](int &i, int count, char *args[]) -> bool {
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
        return play_cavern(std::move(options), cavernPreview);
    } catch (const std::exception &error) {
        std::cerr << "World: " << error.what() << '\n';
        return 1;
    }
}
