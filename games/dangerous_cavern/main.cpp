#include "character_save.hpp"
#include "brook_grass.hpp"
#include "landmark_audio.hpp"
#include "disciplines.hpp"
#include "encounter_audio.hpp"
#include "knockwater_navigation.hpp"
#include "launch.hpp"
#include "session_runtime.hpp"
#include "solo_landing.hpp"
#include "solo_place.hpp"
#include "soundtrack.hpp"
#include "arrival.hpp"
#include "dungeon_test_menu.hpp"
#include "field_bag.hpp"
#include "voxel_textures.hpp"
#ifdef _WIN32
#include <windows.h>
#include <SDL3/SDL_properties.h>
#include "campaign_menu.hpp"
#include "feedback_menu.hpp"
#include "discord_presence.hpp"
#include "campaign_presentation.hpp"
#include "campaign_bootstrap.hpp"
#endif
#include "../birch_demo/audio/hazardous_audio.hpp"
#include "../../app/choice_form_screen.hpp"
#include "../../app/instance_loading.hpp"
#include "../../app/world_host.hpp"
#include "../../app/world_menu.hpp"
#include "../../app/stream_menu.hpp"
#ifdef BIRCH_ALPHA_CONSOLE
#include "../../app/alpha_console.hpp"
#include "report_delivery.hpp"
#endif

#include "birch/path.hpp"
#include "birch/terrain_capacity.hpp"
#include "birch/script.hpp"

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <charconv>
#include <chrono>
#ifdef _WIN32
#ifndef NOMINMAX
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
                        dangerous_cavern::Soundtrack *soundtrack,
                        const std::filesystem::path &profile, dangerous_cavern::ActivitySink *activity) {
    using namespace dangerous_cavern;
    using namespace dangerous_cavern::campaign;
    constexpr std::string_view version = BIRCH_CAVERN_VERSION;
    const auto id = SDL_GetWindowID(renderer.window());
    Lobby lobby;
    PlayerNamePreference playerName(profile);
    std::string currentName{playerName.name()};
    std::string notice;
    for (;;) {
        if (activity) activity->observe({});
        const auto selection = menu_detail::entry_form(renderer, gamepad, version, currentName, notice);
        notice.clear();
        if (selection.action == LobbyAction::closeWindow)
            return false;
        if (selection.action == LobbyAction::back)
            return true;
        currentName = selection.name;
        if (!lobby.begin(selection.action, configuredServer, currentName, PartyLogin::discord)) {
            notice = lobby.error();
            continue;
        }

        const auto wait_for_lobby = [&] {
            while (lobby.waiting()) {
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
                lobby.poll([](const char *url) { return SDL_OpenURL(url); });
                if (!lobby.waiting())
                    break;
                const auto heading = lobby.phase() == LobbyPhase::waitingDiscord ? "Discord sign-in"
                    : lobby.phase() == LobbyPhase::entering ? "Entering Birch Brook" : "Connecting";
                const auto detail = lobby.phase() == LobbyPhase::waitingDiscord
                    ? "Finish signing in through your browser, then return here. Press Esc to cancel."
                    : "Press Esc to cancel.";
                menu_detail::draw_screen(renderer, version, heading, detail);
                SDL_Delay(16);
            }
            return true;
        };
        if (!wait_for_lobby()) {
            lobby.cancel();
            return false;
        }
        if (lobby.phase() != LobbyPhase::chooseClass && lobby.phase() != LobbyPhase::playing) {
            notice = lobby.error();
            continue;
        }
        playerName.remember(selection.name);

        if (lobby.phase() == LobbyPhase::chooseClass) {
            bool windowClosed{};
            const auto choice = picker::choose(renderer, gamepad, content.health, 1, preferences.current.keyBindings,
                windowClosed, [&] { lobby.poll(); return lobby.phase() == LobbyPhase::chooseClass; });
            if (!choice || !lobby.choose(static_cast<Discipline>(choice->value))) {
                notice = lobby.error();
                lobby.cancel();
                if (windowClosed)
                    return false;
                continue;
            }
            if (!wait_for_lobby()) {
                lobby.cancel();
                return false;
            }
        }
        if (lobby.phase() != LobbyPhase::playing) {
            notice = lobby.error();
            continue;
        }

        app::diagnostics::location("multiplayer", "loading", "none");
        const auto result = run_campaign_client(options, renderer, paths, preferences, gamepad, lobby.client(),
                                                 content, audio, audioSession, soundtrack, activity);
        lobby.cancel();
        if (result.closeWindow)
            return false;
        notice = result.error;
        if (!notice.empty()) {
            app::diagnostics::event("connection-ended");
            notice += "  Choose Join to reconnect.";
        }
    }
}
#endif

bool is_cave_preview(std::string_view name) {
    constexpr std::array names{"dungeon","swallow","flutes","fishery","old-knock","red-drop","cathedral","cathedral-pool","whalefall",
        "hanging-wood","iron-rail","warm-iron","matter","tarn","upfall","level-up","damage-feedback","bow-aim","bullseye","zipline","descent-overlook","descent-gallery",
        "descent-basin","descent-boss","cistern","quarry","upper-works","opening-entry","opening-overlook",
        "opening-bank","opening-walk","ned-north","ned-south","fishery-shelf","fishery-walk",
        "flux-bomb","flux-burst","ember-burst","ember-idle","ember-light","scimitar"};
    return std::ranges::find(names,name) != names.end();
}

int play_cavern(app::HostOptions options, std::string_view cavernPreview,
                std::optional<app::WorldSettings::Size> previewSize, std::optional<std::uint32_t> dimensionSeed) {
    const auto paths = app::resolve_world_paths();
    const auto shaders = paths.assets / "engine/shaders";
    const bool scripted = options.replay || options.tour || options.frames ||
                          !options.capture.empty() || !options.trace.empty() || !options.hitRecording.empty() ||
                          !options.hazardRecording.empty() || !options.dangerRecording.empty() ||
                          options.hazardBenchmark;
    auto profile = options.profile;
    const bool openingWalk = cavernPreview == "opening-walk";
    if (options.mode || options.hazardous || options.dangerous || options.weather_world() ||
        options.replay || options.tour || options.hazardBenchmark || options.vistaFlightBenchmark ||
        !options.hitRecording.empty() || !options.hazardRecording.empty() || !options.dangerRecording.empty() ||
        !options.captureLab.empty() || !options.capturePond.empty() || !options.captureResident.empty())
        throw std::invalid_argument("Dangerous Cavern does not mount Birch Demo worlds or capture routes");
    if (!cavernPreview.empty() && !options.frames && !openingWalk)
        throw std::invalid_argument("Cavern preview requires an offscreen --frames run");
    bool menuCapture = options.captureMenu == "title" || options.captureMenu == "pause" ||
                       options.captureMenu == "graphics" || options.captureMenu == "motion" ||
                       options.captureMenu == "streaming" ||
                       options.captureMenu == "pause-online" ||
                       options.captureMenu == "controls" || options.captureMenu == "sensitivity" ||
                       options.captureMenu == "class" || options.captureMenu == "dungeon-test" ||
                       options.captureMenu == "strange-set" || options.captureMenu == "credits" || options.captureMenu == "stats" ||
                       options.captureMenu == "bag" || options.captureMenu == "bag-delete" ||
                       options.captureMenu == "bag-potion" || options.captureMenu == "journal" ||
                       options.captureMenu == "shop" || options.captureMenu == "loading" ||
                       options.captureMenu == "loading-brook" || options.captureMenu == "loading-dimension";
#ifdef _WIN32
    menuCapture = menuCapture || options.captureMenu == "feedback" || options.captureMenu == "mismatch" || options.captureMenu == "join" || options.captureMenu == "party";
#endif
    if (!options.captureMenu.empty() &&
        (!menuCapture || options.capture.empty() || options.frames || !cavernPreview.empty()))
        throw std::invalid_argument("--capture-menu requires a valid menu and --capture FILE without a world preview");
    if (previewSize && (cavernPreview.empty() || !options.frames || options.cleanStill))
        throw std::invalid_argument("--preview-size requires an offscreen cavern preview with the HUD enabled");

    if (!cavernPreview.empty())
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
    if (previewSize) selected.settings.window = *previewSize;
    options.stream.apply(selected.terrain);
    if (options.renderDistance) selected.settings.renderDistance = *options.renderDistance;
    if (options.haze) selected.settings.haze = *options.haze;
    if (options.audioMono) selected.settings.sound.mono = true;
    if (paths.development)
        app::load_development_hud_font(paths.assets);

    const bool offscreenTour = options.hazardTextureTour || !options.dangerRecording.empty();
    if (offscreenTour || options.frames || options.vistaFlightBenchmark || menuCapture)
        SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "offscreen");
    Renderer renderer("Dangerous Cavern " BIRCH_CAVERN_VERSION, shaders,
                      options.cleanStill ? 2560 : !options.dangerRecording.empty() ? 1280 : offscreenTour ? 960 : selected.settings.window.width,
                      options.cleanStill ? 1440 : !options.dangerRecording.empty() ? 720 : offscreenTour ? 600 : selected.settings.window.height,
                      true, selected.settings.antialiasing);
#ifdef _WIN32
    if (auto hwnd = static_cast<HWND>(SDL_GetPointerProperty(SDL_GetWindowProperties(renderer.window()),
            SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr))) {
        for (const int size : {ICON_SMALL, ICON_BIG}) {
            const auto edge = GetSystemMetrics(size == ICON_SMALL ? SM_CXSMICON : SM_CXICON);
            if (auto icon = LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1), IMAGE_ICON,
                                       edge, edge, LR_SHARED))
                SendMessageW(hwnd, WM_SETICON, size, reinterpret_cast<LPARAM>(icon));
        }
    }
#endif
    renderer.set_voxel_texture_files(dangerous_cavern::voxel_texture_files(paths.assets), dangerous_cavern::meadowStipple,.29F);
    const auto art=paths.assets/"games/dangerous_cavern/art";
    if(!renderer.set_backdrop(1,art/"swallow.png"))
        std::cerr<<"Dangerous Cavern menu art unavailable\n";
    if (!renderer.set_backdrop(2, art / "dc-strange-shore.png")) {
        std::cerr << "Strange Dimension loading art unavailable\n";
        (void)renderer.set_backdrop(2, art / "swallow.png");
    }
    if (menuCapture) {
        using namespace dangerous_cavern;
        if (options.captureMenu == "loading" || options.captureMenu == "loading-brook" ||
            options.captureMenu == "loading-dimension") {
            const auto labels = options.captureMenu == "loading-dimension" ? realmLabels :
                                options.captureMenu == "loading" ? caveLabels : brookLabels;
            campaign_arrival(labels.destination)(renderer, labels.caption, "Loading nearby terrain");
        } else if (options.captureMenu == "controls") {
            auto ui = app::make_world_ui();
            Controls controls(selected.keyBindings);
            controls.open_menu();
            controls.draw(ui, {static_cast<float>(renderer.width()), static_cast<float>(renderer.height())}, false);
            renderer.draw({{0,0,0}, {0,0,1}, 78.F, 48.F}, {}, ui);
        } else if (options.captureMenu == "dungeon-test" || options.captureMenu == "strange-set" ||
                   options.captureMenu == "credits") {
            DrawList ui;
            const auto w=float(renderer.width()),h=float(renderer.height());
            if (options.captureMenu == "credits") upfall::credits(ui,w,h);
            else {
                dungeon_test::Options kit;
                if (options.captureMenu == "strange-set") {
                    kit.portal = true;
                    kit.select_strange_only();
                }
                dungeon_test::draw(ui,{w,h},kit,dungeon_test::start,0.F);
            }
            renderer.draw({{0,0,0},{0,0,1},78.F,48.F},{},ui);
        } else if (options.captureMenu == "class") {
            DrawList ui;
            const auto w=float(renderer.width()),h=float(renderer.height());
            const auto content = load_player_content(paths.assets / "engine/assets/world_items.lua");
            picker::draw(ui,{w,h},1,{},content.health,1,Controls(selected.keyBindings),0.F);
            renderer.draw({{0,0,0},{0,0,1},78.F,48.F},{},ui);
        } else if (options.captureMenu=="bag" || options.captureMenu=="bag-delete" ||
                   options.captureMenu=="bag-potion" || options.captureMenu=="stats" ||
                   options.captureMenu=="journal" || options.captureMenu=="shop") {
            FieldBag panel;
            Provisions p;
            p.saved.coins=12;
            p.highWater=1;
            p.saved.unlocks |= Rewards::strangeMatter | Rewards::touchedRail;
            p.saved.skills.grant(Skill::fishing,170);
            p.saved.skills.grant(Skill::cooking,92);
            p.saved.skills.grant(Skill::cutting,63);
            p.saved.skills.land(0,32);
            p.saved.skills.land(1,21);
            p.saved.feastUntil=reward_time()+1600;
            p.saved.returnUntil=reward_time()+783;
            FieldStats stats;
            stats.xp=1499.F;
            stats.health=123;
            stats.maximum=140;
            stats.resource=AbilityResource{78,100};
            stats.heldSlot=2;
            stats.boostSeconds=0.F;
            std::vector<std::string> items;
            for (const auto &spec:birch_demo::dangerousItemSpecs) items.emplace_back(spec.id);
            items.emplace_back(birch_demo::dangerousItemSpecs[1].id);
            items.emplace_back(dungeonWeaponVariants[1].id);
            brook::Stock stock{2,1,0,5,0,0,1,0};
            const auto sync=[&] {panel.sync(p,knockwater::ExpeditionView{},false,false,items,[](BagIntent,unsigned){},
                ClassEquipmentBagView{Discipline::magic,true,"E"},stock,stats);};
            sync();
            panel.open(options.captureMenu=="journal");
            if (options.captureMenu=="bag") panel.input({},SDL_SCANCODE_LEFT,{});
            if (options.captureMenu=="bag-delete" || options.captureMenu=="bag-potion") {
                // Select healing potions after the scimitar and wand.
                panel.input({},SDL_SCANCODE_RIGHT,{});
                panel.input({},SDL_SCANCODE_RIGHT,{});
                if (options.captureMenu=="bag-delete") panel.input({},SDL_SCANCODE_DELETE,{});
            }
            if (options.captureMenu=="journal") panel.track_accepted(FieldBag::Quest::highWater);
            if (options.captureMenu=="stats") panel.input({},SDL_SCANCODE_TAB,{});
            if (options.captureMenu=="shop") {p.stall=1; ++p.browseSerial; sync();}
            auto ui=app::make_world_ui();
            panel.draw(ui,float(renderer.width()),float(renderer.height()));
            renderer.draw({{0,0,0},{0,0,1},78.F,48.F},{},ui);
        } else if (options.captureMenu == "title") {
            dangerous_cavern::draw_title(
                renderer, {static_cast<float>(renderer.width()), static_cast<float>(renderer.height())},
                0, BIRCH_CAVERN_VERSION);
#ifdef _WIN32
        } else if (options.captureMenu == "feedback") {
            campaign::Feedback form;
            form.choose(campaign::Feedback::bug);
            form.edit("I could hear the waterwheel turning, but the wheel stopped moving when I came back from Knockwater.");
            campaign::menu_detail::draw_feedback(renderer, form, campaign::ServerStatus::State::online);
        } else if (options.captureMenu == "join" || options.captureMenu == "party" || options.captureMenu == "mismatch") {
            using namespace dangerous_cavern::campaign::menu_detail;
            using dangerous_cavern::campaign::ServerStatus;
            // Synthetic capture fixtures never launch a helper or contact a server.
            ServerStatus server{ServerStatus::State::offline};
            EntryForm form;
            if (options.captureMenu == "party") {
                form.type("Brook Keeper");
                form.focus(EntryForm::accept);
                server = {ServerStatus::State::online, "dangerous-cavern.squadserver.net:38120", 2, 5};
            }
            if (options.captureMenu == "mismatch") {
                form.type("Brook Keeper");
                server = {ServerStatus::State::mismatch, "dangerous-cavern.squadserver.net:38120", 0, 0, "0.4.6.2"};
            }
            draw_entry_screen(renderer, BIRCH_CAVERN_VERSION, form, server);
#endif
        } else {
            auto ui = app::make_world_ui();
            app::SettingEditor editor;
            editor.group_settings(renderer, options.captureMenu == "pause-online", true);
            editor.pages.offerStreaming = true;
            if (options.captureMenu == "graphics") editor.pages.reveal(app::antialiasingRow);
            if (options.captureMenu == "motion") editor.pages.reveal(app::walkingBobRow);
            if (options.captureMenu == "sensitivity")
                editor.open_choice(app::mouseSensitivityRow, renderer, selected.settings, selected.fov);
            if (options.captureMenu == "streaming") {
                app::StreamMenu streaming;
                streaming.open(selected.terrain);
                streaming.draw(ui, renderer);
            } else {
                app::draw_settings(ui, renderer, "Dangerous Cavern", {}, selected.settings, editor,
                                   selected.fov, false, 0, true, true);
            }
            renderer.draw({{0, 0, 0}, {0, 0, 1}, 78.F, 48.F}, {}, ui);
        }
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
        const auto actionSounds = dangerous_cavern::wand_audio_assets(wandAudio);
        const auto encounterSounds = dangerous_cavern::encounter_audio_assets(wandAudio);
        auto loops=birch_demo::valley_audio_loops();
        AudioLoopAsset wheel{dangerous_cavern::wheelLoop,22.F,std::vector<float>(8U*kAudioRate)};
        for (std::size_t i=0;i<wheel.pcm.size();++i) {
            const float t=static_cast<float>(i)/static_cast<float>(kAudioRate);
            const float u=t-std::floor(t);
            const float creak=std::sin(3.141593F*u);
            wheel.pcm[i]=.33F*std::sin(389.F*u)*std::exp(-20.F*u)
                +.055F*creak*creak*std::sin(1240.F*t+18.F*std::sin(6.283185F*u));
        }
        loops.push_back(std::move(wheel));
        loops.push_back(dangerous_cavern::brook::winter_bell());
        audio = std::make_unique<AudioMixer>(paths.assets / "engine/assets", loops,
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
    game.loading=dangerous_cavern::arrival;
    game.minimapSpanScale = minimapSpanScale;
    game.vitalsAboveActionBar = true;
    game.roundedBars = true;
    if (cavernPreview == "nell" || cavernPreview == "nell-offer" || cavernPreview == "nell-accept" ||
        cavernPreview == "nell-journal") {
        game.shot = app::StandaloneSession::Shot{trail::counter + Vec3{-2.F,.05F,0},1.5707963F,.19F,10,100,30};
    } else if (cavernPreview.starts_with("loot")) {
        game.shot = app::StandaloneSession::Shot{trail::caches[0].at + Vec3{0,.05F,1.65F},3.14159265F,.61F,10,100,30};
    } else if (cavernPreview == "trail-walk") {
        // Start in (24,19) to warm both retained rings before the uphill turn
        // at (26,21). The walk must also reach the mouth within the host's 30 s limit.
        const auto trail = trail_waypoints().last(11);
        const auto forward = trail[1] - trail[0];
        const auto feet = trail[0] + forward * .4F + Vec3{0, .35F, 0};
        game.shot = app::StandaloneSession::Shot{feet, std::atan2(forward.x, forward.z), .04F,
                                                  {}, 0, {}, trail.subspan(1)};
    } else if (const auto shot = cavern.preview(cavernPreview == "brook-rain" ? "brook" :
                                                cavernPreview == "snowcap-storm" ? "snowcap" :
                                                cavernPreview == "gullrock-storm" ? "gullrock" : cavernPreview))
        game.shot = app::StandaloneSession::Shot{shot->feet, shot->yaw, shot->pitch, shot->solarHour};
    if (cavernPreview == "brook-rain" || cavernPreview == "snowcap-storm" ||
        cavernPreview == "gullrock-storm")
        game.shot->weatherOffset = 120 * kWorldTicksPerSecond;
    game.groundSlide = groundSlide;

    auto cavernContent = content;
    cavernContent.experience = experienceRange;
    std::optional<CharacterSave> character;
    dungeon_test::Options testOptions;
    auto titleMode = TitleChoice::play;
    std::optional<Discipline> chosenClass;
    std::optional<DisciplineSlot> savedDiscipline;
#ifdef _WIN32
    std::optional<campaign::DiscordPresence> presence;
    campaign::Feedback feedback;
#endif
    if (!openingWalk && !options.frames && options.capture.empty()) {
        SDL_SetWindowTitle(renderer.window(), "Dangerous Cavern");
        bool sharing = false;
#ifdef _WIN32
        presence.emplace(profile);
#endif
        for (;;) {
#ifdef _WIN32
            presence->observe({});
            sharing = presence->enabled();
#endif
            const auto mode = choose_title(renderer, gamepad, BIRCH_CAVERN_VERSION, sharing);
            if (!mode || *mode == TitleChoice::exit)
                return 0;
#ifdef _WIN32
            if (*mode == TitleChoice::presence) {
                presence->toggle();
                continue;
            }
            if (*mode == TitleChoice::feedback) {
                if (!campaign::menu_detail::feedback_menu(renderer, gamepad, feedback)) return 0;
                continue;
            }
            if (*mode == TitleChoice::coop) {
                if (!play_campaign_menu(options, renderer, paths, preferences, gamepad, cavernContent,
                                        audio.get(), audioSession, soundtrack ? &*soundtrack : nullptr, profile,
                                        sharing ? &*presence : nullptr))
                    return 0;
                continue;
            }
#endif
            titleMode = *mode;
            const auto path = character_profile(titleMode, profile);
            savedDiscipline.reset();
            if (!path.empty()) {
                savedDiscipline.emplace(path / "discipline.sqlite3");
                chosenClass = savedDiscipline->choice();
                if (!chosenClass && savedDiscipline->read.status != SaveSlotStatus::missing)
                    throw std::runtime_error("Dangerous Cavern: the starting discipline could not be read. It was not changed.");
            }
            if (!chosenClass) {
                bool closed{};
                const auto choice = picker::choose(renderer,gamepad,cavernContent.health,
                    titleMode==TitleChoice::dungeonTest ? classEquipmentLevel : 1U, selected.keyBindings, closed);
                if (closed) return 0;
                if (!choice) continue;
                chosenClass = static_cast<Discipline>(choice->value);
            }
            if (titleMode == TitleChoice::dungeonTest) {
                bool closed{};
                if (!dungeon_test::choose(renderer,gamepad,testOptions,closed)) {
                    if (closed) return 0;
                    chosenClass.reset();
                    continue;
                }
            }
            cavernContent.experience = title_experience(titleMode);
            break;
        }
    }
    // Run the actual cold start for regression captures, without staging a camera shot.
    if (cavernPreview == "dungeon-test-upfall") {
        titleMode = TitleChoice::dungeonTest;
        testOptions.portal = true;
        chosenClass = Discipline::magic;
        cavernContent.experience = title_experience(titleMode);
    }
    const bool testMode = titleMode == TitleChoice::dungeonTest;
    const auto characterProfile = character_profile(titleMode, profile);

    CavernInstanceConfig overworldCfg;
#ifdef _WIN32
    if (presence && presence->enabled()) {
        overworldCfg.activity = &*presence;
    }
#endif
    overworldCfg.starterItems = game.starterItems;
    overworldCfg.spawnYaw = game.spawnYaw;
    overworldCfg.spawnPitch = game.spawnPitch;
    overworldCfg.awardCombatExperience = true;
    overworldCfg.dungeonTest = testMode;
    overworldCfg.testOptions = testOptions;
    if (cavernPreview == "arrival-wheel") overworldCfg.arrivalPreview = 1.25F;
    if (cavernPreview == "arrival-hill") overworldCfg.arrivalPreview = 2.8F;
    if (cavernPreview == "arrival-dock") overworldCfg.arrivalPreview = 4.1F;
    game.previewSequence = overworldCfg.arrivalPreview.has_value();
    overworldCfg.captureLevel = cavernPreview == "level-up";
    overworldCfg.captureDamage = cavernPreview == "damage-feedback";
    if (cavernPreview == "nell-offer") overworldCfg.nellReplies = 1;
    if (cavernPreview == "loot-coins") overworldCfg.lootPreviewKey = SDL_SCANCODE_F;
    overworldCfg.captureDelete = cavernPreview == "loot-delete";
    overworldCfg.captureLootBag = cavernPreview == "loot-bag" || overworldCfg.captureDelete;
    if (cavernPreview == "loot-all" || overworldCfg.captureLootBag) overworldCfg.lootPreviewKey = SDL_SCANCODE_R;
    overworldCfg.captureJournal = cavernPreview == "nell-journal";
    if (cavernPreview == "nell-accept" || overworldCfg.captureJournal) overworldCfg.nellReplies = 2;
    overworldCfg.soundtrack = soundtrack ? &*soundtrack : nullptr;

    if (!characterProfile.empty()) {
        character.emplace(characterProfile / "character.sqlite3");
        cavernContent.experience = character->experience();
        const auto status = character->status();
        if (status != SaveSlotStatus::ok && status != SaveSlotStatus::missing)
            throw std::runtime_error("Dangerous Cavern: the character save could not be loaded. "
                                     "It was not changed. Use a different --profile to start separately.");
        if (!options.frames && options.capture.empty()) {
            overworldCfg.save = std::make_shared<knockwater::ExpeditionSave>(characterProfile / "knockwater.sqlite3");
            overworldCfg.purse = std::make_shared<RewardsSave>(characterProfile / "provisions.sqlite3");
            overworldCfg.expedition->supplies[1].saved = overworldCfg.purse->initial(overworldCfg.save->saved());
            if (overworldCfg.save->saved()) {
                auto &progress = *overworldCfg.expedition;
                progress.view.cleared = progress.view.complete = true;
                progress.players[1].eligible = true;
            }
            game.saveExperience = [&](float xp) {
                if (character->save(xp) == SaveSlotStatus::ok)
                    return true;
                std::cerr << "Dangerous Cavern: could not update the character save; the previous save was kept.\n";
                return false;
            };
        }
    }
    std::optional<SoloPlaceSave> location;
    LastPlace resume;
    if (!scripted && cavernPreview.empty() && titleMode == TitleChoice::play && !characterProfile.empty()) {
        location.emplace(characterProfile / "location.sqlite3");
        if (!location->readable()) {
            std::cerr << "Dangerous Cavern: could not read the last position. Keeping the previous file.\n";
            location.reset();
        } else {
            const auto &view = overworldCfg.expedition->view;
            resume = reachable_place(location->place(), view.openings, view.cleared, view.complete,
                overworldCfg.expedition->supplies.at(1).saved.unlocks & Rewards::strangeMatter);
        }
    }
    overworldCfg.discipline = chosenClass;
    if (overworldCfg.captureLootBag) overworldCfg.discipline = Discipline::magic;
    if (chosenClass && savedDiscipline && !savedDiscipline->confirm(*chosenClass))
        throw std::runtime_error("Dangerous Cavern: could not save your class.");
    // Both instance shells need the same health range so travel preserves wounds.
    cavernContent.health = discipline_health(cavernContent.health, overworldCfg.discipline.value_or(Discipline::magic));

    auto cave = game;
    game.distantLod = DistantLod::relief;
    game.distantStructures = distant_structures();
    game.drawWeather = brook::WindGrass{};
    game.weatherAudio = brook::landmark_audio;
    cave.shot.reset();
    cave.title = caveLabels.caption;
    cave.navigation = knockwater::navigation();
    cave.prefetchReserveBytes = knockwater::prefetchReserveBytes;
    cave.spawnYaw = knockwater::spawnYaw;
    cave.spawnPitch = 0.F;
    cave.lighting = knockwater::lighting;
    cave.encounters = {};
    cave.atmosphere = {};

    CavernInstanceConfig caveCfg = overworldCfg;
    caveCfg.dungeon = true;
    caveCfg.spawnYaw = cave.spawnYaw;
    caveCfg.spawnPitch = cave.spawnPitch;

    std::array travel{
        app::TravelSession{0, brookLabels.destination, false, {}, false},
        app::TravelSession{1, caveLabels.destination, false, {}, testMode},
        app::TravelSession{2, realmLabels.destination, false, {}, false}
    };
    if (testMode && testOptions.portal) {
        const auto feet=orbs::ledge();
        travel[1].resume=app::TravelPose{feet,orbs::portal_yaw(feet),orbs::portalPitch};
    }
    if (location) {
        auto &party = *overworldCfg.expedition;
        travel[0].observe = [&](app::TravelPose pose) {
            location->observe_brook(pose.feet, pose.yaw, pose.pitch);
        };
        travel[1].observe = [&](app::TravelPose pose) {
            location->observe_cave(pose.feet, pose.yaw, pose.pitch,
                                   overworldCfg.expedition->players.at(1).checkpoint);
        };
        if (resume.area) {
            travel[resume.area - 1].resume = app::TravelPose{resume.feet, resume.yaw, resume.pitch};
            if (resume.area == 2) {
                party.players[1].checkpoint = resume.checkpoint;
                travel[1].fallback = app::TravelPose{knockwater::checkpoints.at(resume.checkpoint),
                                                     knockwater::spawnYaw, 0.F};
                travel[0].resume = app::TravelPose{resume.returnFeet, resume.returnYaw, resume.returnPitch};
            }
        }
    }
    // Each run owns its actors, edits and clock. Only the player travels.
    // Keep the source suspended until the destination can actually receive it.
    std::array<std::optional<app::WorldSessionTask<app::SessionResult>>, 3> runs;
    const bool interactive = !options.frames && options.capture.empty();
    const auto preview = cavernPreview;
    const bool dungeonPreview = !preview.empty() && is_cave_preview(preview);
    if ((!interactive || openingWalk) && dungeonPreview) {
        namespace kw = knockwater;
        caveCfg.captureBullseye = preview == "bullseye";
        caveCfg.captureAim = preview == "bow-aim" || caveCfg.captureBullseye;
        caveCfg.discipline = caveCfg.captureAim ? Discipline::ranged : Discipline::magic;
        caveCfg.dungeonTest = true;
        // Exercise the same starting character in recorded cave shots as
        // the menu. The level-up capture deliberately starts below level 2.
        if (!caveCfg.captureLevel)
            cavernContent.experience = title_experience(TitleChoice::dungeonTest);
        travel[1].seedTestKit = true;
        const auto shot = [&](Vec3 feet, Vec3 look) {
            const auto d = look - (feet + Vec3{0,1.65F,0});
            cave.shot = app::StandaloneSession::Shot{feet+Vec3{0,.05F,0},
                std::atan2(d.x,d.z), -std::atan2(d.y,std::hypot(d.x,d.z)), {},
                (preview == "red-drop" || preview == "cathedral") ? 1330U :
                preview == "cathedral-pool" ? 180U : preview == "damage-feedback" ? 0U : 65U};
        };
        auto &state = *caveCfg.expedition;
        if (preview == "ember-light" || preview == "ember-idle" || preview == "scimitar") {
            const auto feet = kw::spawn + Vec3{14.F,0.F,0.F};
            shot(feet, kw::route[1]);
            caveCfg.previewWeapon = preview == "scimitar" ? DungeonWeapon::scimitar : DungeonWeapon::emberWand;
            caveCfg.captureWandlight = preview == "ember-light";
            caveCfg.captureDirection = normalized(kw::route[1] - (feet+Vec3{0,1.65F,0}));
            cave.shot->minimumTicks = 96U;
        } else if (preview == "flux-bomb" || preview == "flux-burst" || preview == "ember-burst") {
            const Vec3 feet{435,140,104}, target{430,140,105.2F};
            shot(feet,target+Vec3{0,.6F,0});
            caveCfg.captureEmber = preview == "ember-burst";
            if (!caveCfg.captureEmber)
                caveCfg.fluxPreview = preview == "flux-bomb" ? CavernInstanceConfig::FluxPreview::tap
                                                            : CavernInstanceConfig::FluxPreview::hold;
            caveCfg.captureDirection = normalized(target - (feet+Vec3{0,1.65F,0}));
            cave.shot->minimumTicks = caveCfg.captureEmber ? 204U : preview == "flux-bomb" ? 47U : 42U + fluxChargeTicks;
        } else if (preview == "fishery-walk") {
            static constexpr std::array approach{kw::route[16], kw::fishery, Vec3{418,140,99.7F},
                                                  Vec3{418,140,91.F}};
            shot(kw::route[15], kw::route[16]);
            cave.shot->walk = approach;
        } else if (preview == "ned-north" || preview == "ned-south" || preview == "fishery-shelf") {
            if (preview == "fishery-shelf")
                shot({417.5F,140,101.9F},{416,140.95F,102});
            else
                shot({418,140,preview == "ned-north" ? 96.3F : 99.7F},{418,140.95F,98});
            cave.shot->interactAt = 30;
        } else if (preview == "flutes" || preview == "descent-gallery") shot({245,147,76},{252,153,82});
        else if (preview == "level-up" || preview == "fishery" || preview == "opening-bank") shot({435,140,104},{422,142,97});
        else if (preview == "old-knock") {
            state.view.fishery = 2;
            shot({438,140,78},kw::oldKnock+Vec3{0,1,0});
        } else if (preview == "cathedral-pool") shot({409,94,195},{405,101,179});
        else if (preview == "cathedral" || preview == "red-drop" || preview == "zipline" || preview == "upper-works")
            shot({387,99,195},{405,112,179});
        else if (preview == "whalefall" || preview == "quarry" || preview == "descent-basin")
            shot(kw::route[32],kw::route[33]);
        else if (preview == "warm-iron") {
            shot(flecks::rails[0].feet+Vec3{0,0,-2.25F}, flecks::rails[0].feet+Vec3{0,1,0});
            cave.previewSequence = true;
            cave.shot->interactAt = 30;
            cave.shot->minimumTicks = 480;
        } else if (preview == "iron-rail" || preview == "matter") {
            state.supplies[1].saved.unlocks |= Rewards::touchedRail;
            if (preview == "matter") shot(orbs::ledge(), kw::portal+Vec3{2.49F,3.1F,0});
            else shot(flecks::rails[0].feet+Vec3{0,0,-2.25F}, flecks::rails[0].feet+Vec3{0,1.45F,0});
        }
        else if (preview == "hanging-wood" || preview == "cistern") shot({103,70,295},{120,74,291});
        else if (preview == "tarn" || preview == "descent-boss") {
            state.view.phase = 1;
            state.view.attempt = 1;
            state.players[1].entered = true;
            shot({389,36,253},{400,37,245});
        } else if (preview == "upfall") {
            state.view.cleared = state.view.complete = true;
            state.players[1].eligible = true;
            shot(kw::approach[3],kw::portal+Vec3{0,3.8F,0});
        } else if (caveCfg.captureAim) {
            shot({435,140,104},{422,141,97});
            cave.shot->holdPrimary = caveCfg.captureBullseye;
            cave.shot->minimumTicks = 100U;
        } else if (preview == "damage-feedback")
            shot(kw::camps[0]+Vec3{-2,0,0},kw::camps[0]);
        else if (preview == "descent-overlook" || preview == "opening-overlook")
            shot(kw::route[3],kw::route[4]);
        else shot(kw::spawn,kw::route[1]);
    }

    game.createAdapter = [overworldCfg]() -> std::unique_ptr<app::StandaloneGameAdapter> {
        return std::make_unique<CavernSessionRuntime>(overworldCfg);
    };
    cave.createAdapter = [caveCfg]() -> std::unique_ptr<app::StandaloneGameAdapter> {
        return std::make_unique<CavernSessionRuntime>(caveCfg);
    };

    auto realm = cave;
    realm.title = realmLabels.caption;
    realm.navigation = {};
    realm.prefetchReserveBytes = 0;
    realm.lighting = dimension::lighting;
    realm.spawnYaw = 0.F;
    realm.spawnPitch = dimension::pitch;
    auto realmCfg = caveCfg;
    realmCfg.realm = true;
    realmCfg.spawnYaw = realm.spawnYaw;
    realmCfg.spawnPitch = realm.spawnPitch;
    const bool passagePreview = preview == "strange-passage";
    const auto roomKind = [](std::string_view name) -> std::optional<dimension::Passage::Kind> {
        if (name == "strange-pool") return dimension::Passage::Kind::pool;
        if (name == "strange-grove") return dimension::Passage::Kind::grove;
        if (name == "strange-spires") return dimension::Passage::Kind::spires;
        return {};
    }(preview);
    const bool realmPreview = preview == "strange-dimension" || passagePreview || roomKind;
    const auto seed = dimensionSeed.value_or(realmPreview ? 0U :
        static_cast<std::uint32_t>(std::chrono::steady_clock::now().time_since_epoch().count()));
    if (realmPreview) {
        realmCfg.discipline = Discipline::magic;
        realmCfg.dungeonTest = true;
        cavernContent.experience = title_experience(TitleChoice::dungeonTest);
        Vec3 start = passagePreview ? Vec3{42.5F, 8.F, (dimension::Passage::start + .5F) / 3.F}
                                    : dimension::landing;
        if (roomKind) {
            const dimension::Passage plan(seed);
            for (const auto &room : plan.rooms)
                if (room.kind == *roomKind)
                    start = {(room.x + .5F) / 3.F, 8.F, (room.z - dimension::Passage::Room::half + 5.5F) / 3.F};
        }
        realm.shot = app::StandaloneSession::Shot{start, 0.F, dimension::pitch, {}};
        travel[2].seedTestKit = true;
    }
    realm.createAdapter = [realmCfg]() -> std::unique_ptr<app::StandaloneGameAdapter> {
        return std::make_unique<CavernSessionRuntime>(realmCfg);
    };
    std::size_t active = realmPreview ? 2U : testMode || dungeonPreview || resume.area == 2 ? 1U : 0U;
    const auto mountSession = [&](std::size_t slot) {
        if (slot == 2) std::cout << "Strange Dimension seed " << seed << '\n';
        auto spec = slot == 2 ? app::WorldMount{dimension::world(seed), dimension::extent}
                  : slot == 1 ? app::WorldMount{knockwater::load_pack(paths.packs / knockwater::packName),
                                              knockwater::bounds}
                              : app::WorldMount{dangerous_cavern::load(paths.packs / dangerous_cavern::packName),
                                              dangerous_cavern::playable_bounds()};
        runs[slot].emplace(app::run_world_session(
            options, renderer, shaders, paths.assets, birch_demo::WorldMode::peaceful,
            preferences, gamepad, cavernContent, audio.get(), ++audioSession,
            std::move(spec), false, false, slot == 2 ? &realm : slot ? &cave : &game, &travel[slot]));
    };
    const auto select = [&](std::size_t slot) { renderer.set_terrain_layer(travel[slot].layer); };
    travel[active].seedPlayKit = active == 0 || resume.area == 2;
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
        const auto orb = std::exchange(*overworldCfg.destination, std::nullopt);
        const auto crossing = std::exchange(*overworldCfg.crossing, upfall::Crossing::none);
        const auto [next, landing] = SoloTrip::from(active, orb, crossing);
        const bool passage = !orb && crossing == upfall::Crossing::none;
        if (audio)
            audio->publish({}, selected.settings.sound);
        select(next);
        dangerous_cavern::arrival(renderer, travel[next].destination,
            passage || next == 2 ? "Preparing the passage" : next ? "The Upfall" : "Returning home");
        const bool cold = !runs[next];
        try {
            if (cold) {
                // Only the initial test session grants its kit.
                travel[next].seedTestKit = false;
                if (next == 0 && testMode && passage) {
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
            if (!prepare_solo_landing(*destination, landing, [] {
                    SDL_PumpEvents();
                    SDL_Delay(1);
                }))
                throw std::runtime_error("Travel landing blocked or unavailable");
            if (active == next || source->transfer_player_to(*destination) == PlayerTransferResult::success) {
                if (active != next) {
                    overworldCfg.damageBoost->rebase(source->time(), destination->time());
                    travel[next].arrivalSlot = std::exchange(travel[active].arrivalSlot, std::nullopt);
                }
                travel[active].failure = {};
                active = next;
                if (passage && next == 1)
                    travel[next].arrivalFacing = app::TravelSession::Facing{cave.spawnYaw, cave.spawnPitch};
                if (!passage) {
                    const auto feet = destination->position();
                    const auto yaw = next == 2 ? realm.spawnYaw : next ? orbs::portal_yaw(feet) : game.spawnYaw;
                    const auto pitch = next == 2 ? realm.spawnPitch : next ? orbs::portalPitch : game.spawnPitch;
                    travel[next].arrivalFacing = app::TravelSession::Facing{yaw, pitch};
                    auto &bag = overworldCfg.expedition->supplies.at(1);
                    if (orb) orbs::arrived(*orb, bag, reward_time());
                    else if (next == 2) {
                        if (!testMode) bag.saved.unlocks |= Rewards::crossedUpfall;
                        bag.tell("Strange Dimension  /  Step into the light behind you to return.");
                        const auto bank=orbs::ledge();
                        if (travel[1].observe) travel[1].observe({bank,orbs::portal_yaw(bank),orbs::portalPitch});
                    }
                    if (travel[next].observe) travel[next].observe({feet, yaw, pitch});
                    if (overworldCfg.purse)
                        overworldCfg.expedition->purseError = !overworldCfg.purse->poll(bag.saved);
                }
                continue;
            }
            std::cerr << "Birch: instance transfer refused for " << travel[next].destination << '\n';
        } catch (const std::exception &e) {
            std::cerr << "Birch: could not prepare instance: " << e.what() << '\n';
        }
        if (orb) overworldCfg.expedition->supplies.at(1).tell("The way is blocked. Your item is still ready.");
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
    if (overworldCfg.purse && !overworldCfg.purse->flush(overworldCfg.expedition->supplies.at(1).saved)) {
        std::cerr << "Dangerous Cavern: could not update your purse. The previous save was preserved.\n";
        result=app::SessionResult::saveFailed;
    }
    if (overworldCfg.save && !overworldCfg.save->finish(overworldCfg.expedition->view.cleared)) {
        std::cerr << "Knockwater Cave victory could not be saved. The previous save was preserved.\n";
        result = app::SessionResult::saveFailed;
    }
    if (location && result == app::SessionResult::closed && !location->finish()) {
        std::cerr << "Dangerous Cavern: could not update the last position. The previous save was preserved.\n";
        result = app::SessionResult::saveFailed;
    }
    if (audio && options.audioStats)
        app::print_audio_stats(*audio);
    if (preview.starts_with("loot")) {
        const auto &bag = overworldCfg.expedition->supplies.at(1);
        const bool all = preview == "loot-all" || overworldCfg.captureLootBag, opened = preview == "loot";
        const unsigned expected = all ? 0U : loot_bit(LootItem::healing) | loot_bit(LootItem::clue) |
                                               (opened ? loot_bit(LootItem::coins) : 0U);
        if (!bag.loot.serial || bag.loot.remaining != expected || bag.saved.coins != (opened ? 0U : 2U) ||
            bool(bag.emptyCaches & 1U) != all || bool(bag.claimed & 1U) != all)
            throw std::runtime_error("Forester's strongbox did not match the requested selection");
        std::cout << "Chest selection confirmed " << preview << '\n';
    }
    if (preview == "warm-iron") {
        const auto &bag = caveCfg.expedition->supplies.at(1);
        if (bag.talk != Talk::rail || !bag.railSerial || !(bag.saved.unlocks & Rewards::touchedRail))
            throw std::runtime_error("Hanging Wood preview missed the iron rail");
        std::cout << "Rail interaction confirmed " << preview << '\n';
    }
    if (preview == "nell" || preview == "nell-offer" || preview == "nell-accept" || preview == "nell-journal") {
        const auto &bag = overworldCfg.expedition->supplies.at(1);
        const bool accepted = preview == "nell-accept" || preview == "nell-journal";
        if (!bag.talkSerial || (accepted ? bag.highWater != 1 || bag.talk != Talk::none :
            bag.highWater || bag.talk != Talk::nell))
            throw std::runtime_error("High Water advanced at the wrong point or Nell was out of reach");
        std::cout << "High Water decision confirmed " << preview << '\n';
    }
    if (preview == "ned-north" || preview == "ned-south" || preview == "fishery-shelf") {
        const auto &state = *caveCfg.expedition;
        const auto &bag = state.supplies.at(1);
        const bool ok = preview == "fishery-shelf" ? state.players.at(1).potion :
            bag.talk == Talk::ned && bag.talkSerial != 0 && !bag.fisheryAccepted &&
            !bag.saved.feastUntil && !state.view.fishery;
        if (!ok) throw std::runtime_error("Fishery interaction did not resolve");
        std::cout << "Fishery interaction confirmed " << preview << '\n';
    }
    if (result == app::SessionResult::saveFailed) app::diagnostics::event("save-failed");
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
                std::cerr << "Choose Multiplayer in the game menu to sign in with Discord.\n";
                return 2;
            }
        }
#ifdef BIRCH_ALPHA_CONSOLE
        if (auto status = birch::app::diagnostics::launch(argc, argv,
                {"dangerous-cavern", BIRCH_CAVERN_VERSION, dangerous_cavern::diagnosticPacks,
                 dangerous_cavern::report_sender()}))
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
            std::cout << "Dangerous Cavern " BIRCH_CAVERN_VERSION;
#ifdef _WIN32
            std::error_code error;
            if (std::filesystem::is_regular_file(dangerous_cavern::campaign::AccountJoin::helper_path(), error))
                std::cout << " | multiplayer=discord";
            else
                std::cout << " | multiplayer=unavailable";
#else
            std::cout << " | multiplayer=unavailable";
#endif
            std::cout << "\n";
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--help") {
            std::cout << "dangerous_cavern [--profile DIRECTORY] [--audio-off] [--view-distance METRES] " << birch::app::streamHelp <<
                         "[--frames N --cavern-preview nell|nell-offer|nell-accept|nell-journal|ned-north|ned-south|warm-iron|loot|loot-coins|loot-all|loot-bag|loot-delete [--preview-size WIDTHxHEIGHT] --capture FILE] "
                         "[--capture-menu title|class|dungeon-test|strange-set|credits|bag|bag-potion|bag-delete|stats|journal|shop|feedback|loading|loading-brook|loading-dimension|pause|pause-online|graphics|streaming|motion|controls|sensitivity|join|party|mismatch --capture FILE] "
                         "[--distant-lod alpha|fine|stepped|relief] [--frames N --capture FILE [--still] [--still-hour H] [--still-camera X Y Z TX TY TZ FOV] --cavern-preview town|arrival-wheel|arrival-hill|arrival-dock|landing|landing-night|landing-bridge|landing-pixel|brook|brook-rain|woods|marsh|flume|bell|tarn-ice|gullrock-approach|gullrock|gullrock-storm|snowcap|snowcap-storm|rogues-den|woods-night|valley|trail-walk|mouth|interior|ridge|swallow|flutes|fishery|bow-aim|bullseye|level-up|old-knock|cathedral|cathedral-pool|cabin|grotto|mill|prospect|whalefall|hanging-wood|iron-rail|matter|flux-bomb|flux-burst|tarn|upfall|dungeon-test-upfall|strange-dimension|strange-passage|strange-pool|strange-grove|strange-spires] [--dimension-seed N]\n";
#ifdef _WIN32
            std::cout << "Choose Multiplayer and sign in with Discord to join the configured server.\n";
#endif
            return 0;
        }
        std::string_view cavernPreview;
        std::optional<std::uint32_t> dimensionSeed;
        std::optional<birch::app::WorldSettings::Size> previewSize;
        auto options = birch::app::parse_host_options(
            argc, argv, false, [&](int &i, int count, char *args[]) -> bool {
                if (std::string_view(args[i]) == "--dimension-seed") {
                    if (++i >= count) throw std::invalid_argument("Missing Strange Dimension seed");
                    const std::string_view input{args[i]};
                    std::uint32_t value{};
                    const auto last = input.data() + input.size();
                    const auto parsed = std::from_chars(input.data(), last, value);
                    if (parsed.ec != std::errc{} || parsed.ptr != last)
                        throw std::invalid_argument("Expected a 32-bit unsigned Strange Dimension seed");
                    dimensionSeed = value;
                    return true;
                }
                if (std::string_view(args[i]) == "--preview-size" && i + 1 < count) {
                    previewSize = birch::app::WorldSettings::parseSize(args[++i]);
                    if (!previewSize) throw std::invalid_argument("Invalid preview size");
                    return true;
                }
                if (std::string_view(args[i]) == "--cavern-preview" && i + 1 < count) {
                    cavernPreview = args[++i];
                    if (cavernPreview != "arrival-wheel" && cavernPreview != "arrival-hill" &&
                        cavernPreview != "arrival-dock" && cavernPreview != "mouth" && cavernPreview != "bank" && cavernPreview != "bend" && cavernPreview != "woods" &&
                        cavernPreview != "interior" && cavernPreview != "town" &&
                        cavernPreview != "gullrock-storm" && cavernPreview != "snowcap-storm" &&
                        cavernPreview != "flume" && cavernPreview != "bell" && cavernPreview != "tarn-ice" &&
                        cavernPreview != "marsh" && cavernPreview != "gullrock-approach" && cavernPreview != "gullrock" &&
                        cavernPreview != "snowcap" && cavernPreview != "rogues-den" &&
                        cavernPreview != "ridge" && cavernPreview != "brook" && cavernPreview != "brook-night" &&
                        cavernPreview != "brook-rain" &&
                        cavernPreview != "landing" && cavernPreview != "landing-night" && cavernPreview != "landing-bridge" && cavernPreview != "landing-pixel" && cavernPreview != "valley" && cavernPreview != "woods-night" && cavernPreview != "trail-walk" &&
                        cavernPreview != "nell" && cavernPreview != "nell-offer" && cavernPreview != "nell-accept" &&
                        cavernPreview != "nell-journal" && cavernPreview != "loot" &&
                        cavernPreview != "loot-coins" && cavernPreview != "loot-all" &&
                        cavernPreview != "loot-bag" && cavernPreview != "loot-delete" &&
                        cavernPreview != "cabin" && cavernPreview != "grotto" && cavernPreview != "mill" &&
                        cavernPreview != "prospect" && cavernPreview != "strange-dimension" &&
                        cavernPreview != "strange-passage" && cavernPreview != "strange-pool" &&
                        cavernPreview != "strange-grove" && cavernPreview != "strange-spires" &&
                        cavernPreview != "dungeon-test-upfall" && !is_cave_preview(cavernPreview))
                        throw std::invalid_argument("Unknown Dangerous Cavern preview");
                    return true;
                }
                return false;
            });
        birch::app::diagnostics::event("load-game");
        for (;;) {
            try {
                return play_cavern(options, cavernPreview, previewSize, dimensionSeed);
            } catch (const birch::TerrainCapacityError &error) {
                // Scripted tests must still report failure. Interactive play
                // gets a clean renderer and can reopen the last saved game.
                if (options.frames || !options.capture.empty() || !cavernPreview.empty()) throw;
                std::cerr << "Terrain: " << error.what() << '\n';
                birch::app::diagnostics::exception(error);
                SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_WARNING, "Dangerous Cavern",
                    "There wasn't enough memory to load nearby terrain safely. "
                    "Returning to the title screen. Unsaved progress may be lost.", nullptr);
            }
        }
    } catch (const std::exception &error) {
        birch::app::diagnostics::exception(error);
        std::cerr << "World: " << error.what() << '\n';
        return 1;
    }
}
