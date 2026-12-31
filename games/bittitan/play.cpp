#include "play.hpp"
#include "../../app/graphics_lab.hpp"
#include "../shared/identity/account_join.hpp"
#include "../shared/identity/discord_oauth.hpp"
#include "arena.hpp"
#include "basin.hpp"
#include "capture.hpp"
#include "controls.hpp"
#include "lighting.hpp"
#include "loading.hpp"
#include "record_store.hpp"
#include "profile_client.hpp"
#include "visuals.hpp"
#include <chrono>
#include <iostream>
#include <thread>
#include <utility>
#ifdef _WIN32
#include <windows.h>
#endif

namespace bittitan {
namespace {
#ifdef _WIN32
// Set both window icons explicitly so the running game shows the same
// transparent Titan as the executable, even when launched from a shortcut.
void set_window_icon(SDL_Window *window) {
    auto hwnd = static_cast<HWND>(SDL_GetPointerProperty(
        SDL_GetWindowProperties(window), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr));
    if (!hwnd)
        return;
    const auto dpi = GetDpiForWindow(hwnd);
    for (int size : {ICON_SMALL, ICON_BIG}) {
        const int edge = GetSystemMetricsForDpi(size == ICON_SMALL ? SM_CXSMICON : SM_CXICON, dpi);
        if (auto icon = LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1), IMAGE_ICON,
                                   edge, edge, LR_SHARED))
            SendMessageW(hwnd, WM_SETICON, size, reinterpret_cast<LPARAM>(icon));
    }
}

struct BasinAccounts {
    static std::string_view read_map(std::string_view &status) {
        for (auto suffix : {std::string_view{" eden"}, std::string_view{" downtown"}})
            if (status.ends_with(suffix)) {
                status.remove_suffix(suffix.size());
                return suffix == " eden" ? "New Eden" : "Downtown";
            }
        status = {};
        return {};
    }
    static constexpr auto alternateStatus = L"domination-status";
    static constexpr auto alternateRoom = "domination";
    static constexpr auto gameId = L"bittitan";
    static constexpr auto helper = L"bittitan_accounts.exe";
    static constexpr auto version = BITTITAN_VERSION;
};
struct AssaultAccounts : BasinAccounts {
    static constexpr auto alternateStatus = L"assault-status";
    static constexpr auto alternateRoom = "assault";
};
#endif
} // namespace

void play(birch::Renderer &renderer, Arena &arena, const std::filesystem::path &assets,
          stock::PreferencesStore &prefs, CourseRecord &record, bool olympusDemo, bool firstLight) {
    std::unique_ptr<Arena> courseArena;
    Game solo(arena);
    solo.load_best(record.best());
    Sound sound(assets, true);
    stock::WorldGamepad controller(true);
    bool wasSliding = false, wasBoosting = false;
    Controls controls;
    controls.pad = &controller;
    Loading loading(renderer, controls);
    controls.menu.bindings.restore(prefs.current.keyBindings);
    controls.menu.bindings.refresh(prefs.current.settings);
    apply_view_settings(solo, sound, prefs.current);
    birch::app::GraphicsLab lab{"Bit Titans"};
    auto *window = renderer.window();
    if (!window)
        throw std::runtime_error("Interactive play requires a window");
#ifdef _WIN32
    set_window_icon(window);
#endif
    SDL_SetWindowMinimumSize(window, 800, 550);
    controls.menu.open_start();
    sound.step(solo, true);
    using Request = PauseMenu::Request;
    auto &menu = controls.menu;
    stock::GraphicsRuntime graphics(renderer, prefs);
    std::unique_ptr<Arena> standaloneArena;
    std::unique_ptr<Game> standaloneGame;
    std::filesystem::path classPath;
    if (auto *dir = SDL_GetPrefPath("Birch", "BitTitan")) {
        classPath = birch::path_from_utf8(dir) / "classes.sqlite";
        SDL_free(dir);
    }
    ClassDatabase classDb(classPath);
    menu.presets.db = classDb.db;
    // A previous installation may have used the same numeric account ID.
    // The helper checks its saved credential and fingerprint before offline restore.
    if (!menu.presets.select_owner("guest"))
        menu.feedback("Class storage unavailable");
    menu.startOlympus = olympusDemo || firstLight;
    menu.startCampaign = firstLight;
    double sealedSeconds = 0;
    std::unique_ptr<Arena> rangeArena;
    std::unique_ptr<Game> rangeGame;
    bool inRange{};
#if defined(_WIN32) || defined(__linux__)
    std::unique_ptr<Arena> basin;
    std::string destination;
#ifdef _WIN32
    birch::identity::AccountJoin<BasinAccounts> account;
    birch::identity::AccountProcess<BasinAccounts> profileProcess;
    ProfileClient profile(profileProcess);
    birch::identity::AccountJoin<AssaultAccounts> assaultAccount;
    std::optional<birch::identity::ServerStatusProbe<BasinAccounts>> downtownProbe;
    std::optional<birch::identity::ServerStatusProbe<AssaultAccounts>> assaultProbe;
#endif
    bool signingIn{};
    std::unique_ptr<BasinHost> localHost;
    std::unique_ptr<BasinClient> client;
    std::future<std::unique_ptr<Arena>> upcoming;
    unsigned preparedRound{};
    DominationMatch::Map preparedMap{};
    const auto layout_for = [](DominationMatch::Map map) {
        return map == DominationMatch::Map::uplink       ? Arena::Layout::uplink
               : map == DominationMatch::Map::olympus    ? Arena::Layout::olympusMatch
               : map == DominationMatch::Map::heavenfall ? Arena::Layout::heavenfall
               : map == DominationMatch::Map::fissure    ? Arena::Layout::fissure
               : map == DominationMatch::Map::eden       ? Arena::Layout::eden
               : map == DominationMatch::Map::mountain   ? Arena::Layout::mountain
                                                         : Arena::Layout::downtown;
    };
    auto leave = [&](std::string message) {
        const bool wasSession = menu.online || localHost;
        client.reset();
        localHost.reset();
        upcoming = {};
        controls.showRoster = controls.replay = false;
        controls.roundFocus = 0;
#ifdef _WIN32
        account.stop();
        assaultAccount.stop();
        profile.refresh();
#endif
        signingIn = false;
        menu.online = menu.soloMatch = menu.onlineAssault = menu.downtown = false;
        menu.preview = menu.submit = -1;
        controls.clear();
        controls.deployment = -1;
        if (wasSession)
            menu.open_start();
        menu.feedback(std::move(message));
        SDL_SetWindowRelativeMouseMode(window, false);
        sound.new_run();
        apply_view_settings(inRange ? *rangeGame : solo, sound, prefs.current);
    };
#endif
    CombatLighting combatLighting;
    birch::DrawList scene, translucent, ui, foreground;
    using Clock = std::chrono::steady_clock;
    auto previous = Clock::now();
    auto lastSnapshot = previous;
    double accumulated = 0, averaged = .016;
    while (controls.running) {
        const auto now = Clock::now();
        const auto elapsed = std::chrono::duration<double>(now - previous).count();
        previous = now;
        averaged = std::lerp(averaged, elapsed, .06);
        const bool wasSelecting = controls.paused();
        const auto advisor = graphics.update(renderer, prefs.current.settings, !wasSelecting);
        menu.set_advisor(advisor);
        Game *activeGame = inRange && rangeGame ? rangeGame.get() : &solo;
        if (menu.inStandalone)
            activeGame = standaloneGame.get();
#if defined(_WIN32) || defined(__linux__)
        if (client && client->ready())
            activeGame = &client->view;
#endif
        auto &game = *activeGame;
#if defined(_WIN32) || defined(__linux__)
#ifdef _WIN32
        if (menu.at_start() && !signingIn && !client) {
            if (!assaultProbe)
                assaultProbe.emplace();
            menu.assaultServer = assaultProbe->poll(assault::MatchState::pilots, true, true);
        } else
            assaultProbe.reset();
        if (menu.page == Screen::queue && !signingIn && !client) {
            if (!downtownProbe)
                downtownProbe.emplace();
            menu.downtownServer = downtownProbe->poll(DominationMatch::seats, true, true);
        } else {
            downtownProbe.reset();
        }

#endif
        menu.publicBytes = client ? client->publicBytes : 0;
        menu.privateBytes = client ? client->privateBytes : 0;
        const auto joinStatus = [&](std::string_view status) {
            if (menu.page != Screen::queue) {
                loading.show(destination, status);
                return;
            }
            birch::DrawList panel;
            menu.draw_queue(panel, renderer, status);
            renderer.draw({{0, 0, 0}, {0, 0, 1}, 78, 48}, {}, panel);
        };
        if (signingIn || (client && !client->ready())) {
            // Joining is modal. Escape and the controller Back action both cancel.
            SDL_Event event;
            bool cancel = false;
            while (SDL_PollEvent(&event)) {
                if (lab.event(event) && event.type != SDL_EVENT_WINDOW_FOCUS_LOST)
                    continue;
                if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED)
                    controls.running = false;
                if (menu.page == Screen::queue && event.type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
                    event.button.button == SDL_BUTTON_LEFT) {
                    const auto pt =
                        stock::drawable_pointer(renderer, event.button.x, event.button.y);
                    const auto hit = PauseMenu::MapQueue::hit(
                        StartMenu(renderer, menu.start_wheel()), pt.x, pt.y);
                    cancel |= hit == PauseMenu::MapQueue::play || hit == PauseMenu::MapQueue::back;
                }
                if ((event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat &&
                     event.key.scancode == SDL_SCANCODE_ESCAPE) ||
                    (event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN &&
                     event.gbutton.button == SDL_GAMEPAD_BUTTON_EAST))
                    cancel = true;
            }
            if (cancel) {
                leave({});
                continue;
            }
        } else
#endif
            events(controls, game, sound, renderer, prefs, &lab, elapsed);
#ifdef _WIN32
        // Let Cancel invalidate the old attempt before reading its reply.
        // No further SDL event can change the destination before resume_join.
        if (!signingIn && !client && menu.request == Request::none)
            profile.poll(menu, window);
#endif
        if (wasSelecting && !controls.paused() && game.in_first_light())
            game.resume_report();
        if (game.in_first_light() && game.phase() == Phase::victory) {
            if (!controls.paused())
                sealedSeconds += elapsed;
            if (sealedSeconds >= 1.5) {
                menu.open_start();
                SDL_SetWindowRelativeMouseMode(window, false);
            }
        } else {
            sealedSeconds = 0;
        }
        if ((inRange || menu.inStandalone) && menu.at_start()) {
            inRange = false;
            menu.inStandalone = false;
            menu.submit = -1;
            standaloneGame.reset();
            standaloneArena.reset();
            sound.new_run();
            controls.clear();
            accumulated = 0;
            continue;
        }
        const bool startStandalone =
            menu.startAssault || menu.startOlympus || menu.startRoam || menu.startDemolition;
        if (menu.startTraining || menu.startRange || startStandalone || menu.startMini) {
            const auto back = [&](std::string message) {
                menu.startTraining = menu.startRange = menu.startAssault = menu.startOlympus = false;
                menu.startRoam = menu.startMini = menu.startCampaign = menu.startDemolition = false;
                if (!inRange && !solo.gauntlet())
                    menu.open_start();
                else
                    menu.open(Screen::pause);
                menu.feedback(std::move(message));
                SDL_SetWindowRelativeMouseMode(window, false);
                accumulated = 0;
            };
            try {
#if defined(_WIN32) || defined(__linux__)
                if (menu.startMini) {
                    inRange = false;
                    menu.inStandalone = false;
                    standaloneGame.reset();
                    standaloneArena.reset();
                    basin = loading.finish(loading.prepare_map(Arena::Layout::uplink), "Uplink");
                    auto hostTask = loading.prepare([] {
                        return std::make_unique<BasinHost>(
                            "127.0.0.1", 0, HarborTime::cycle, true, DominationMatch::Map::uplink);
                    });
                    auto host = loading.await(std::move(hostTask), "Uplink", "Starting local match");
                    auto player = std::make_unique<BasinClient>(*basin, host->invite());
                    apply_view_settings(player->view, sound, prefs.current);
                    destination = "Uplink";
                    localHost = std::move(host);
                    client = std::move(player);
                    menu.startMini = false;
                    previous = Clock::now();
                    accumulated = 0;
                    continue;
                }
#else
                if (menu.startMini)
                    throw std::runtime_error("Uplink requires Windows or Linux.");
#endif
                if (startStandalone) {
                    const auto layout = menu.startDemolition ? Arena::Layout::breakers
                                        : menu.startCampaign ? Arena::Layout::firstLight
                                        : menu.startAssault  ? Arena::Layout::assault
                                        : menu.startRoam     ? Arena::Layout::superflat
                                                             : Arena::Layout::olympus;
                    const auto name = menu.startDemolition ? "Breakers"
                                      : menu.startCampaign ? "Heavenfall"
                                      : menu.startAssault  ? "Olympus Assault"
                                      : menu.startRoam     ? "Roam"
                                                           : "Olympus";
                    standaloneArena = loading.finish(loading.prepare_map(layout), name);
                }
                if (menu.startRange && !rangeArena)
                    rangeArena =
                        loading.finish(loading.prepare_map(Arena::Layout::range), "Firing Range");
                if (menu.startTraining && !courseArena) {
                    courseArena = loading.finish(loading.prepare_map(Arena::Layout::training),
                                                 "Pilot's Gauntlet");
                    solo.set_arena(*courseArena);
                }
            } catch (const Loading::Cancelled &) {
                back({});
                continue;
            } catch (const std::exception &error) {
                back(error.what());
                continue;
            }
            previous = Clock::now();
        }
        if (startStandalone) {
            menu.startAssault = menu.startOlympus = menu.startRoam = menu.startDemolition = false;
            controls.deployment = menu.preview = menu.submit = -1;
            standaloneGame = std::make_unique<Game>(*standaloneArena, Chassis::pilot,
                                                     menu.presets.slots[menu.presets.selected].kit);
            menu.startCampaign = false;
            apply_view_settings(*standaloneGame, sound, prefs.current);
            menu.inStandalone = true;
            menu.open(Screen::play);
            SDL_SetWindowRelativeMouseMode(window, true);
            sound.new_run();
            controls.clear();
            accumulated = 0;
            continue;
        }
        if (menu.startRange) {
            menu.startRange = false;
            if (!rangeGame)
                rangeGame = std::make_unique<Game>(*rangeArena, Chassis::pilot);
            else
                rangeGame->restart(Chassis::pilot);
            rangeGame->practice_hero(menu.presets.slots[menu.presets.selected].kit.hero);
            apply_view_settings(*rangeGame, sound, prefs.current);
            inRange = true;
            sound.new_run();
            controls.clear();
            accumulated = 0;
            continue;
        }
        if (menu.startTraining) {
            menu.startTraining = false;
            inRange = false;
            solo.start_gauntlet();
            apply_view_settings(solo, sound, prefs.current);
            sound.new_run();
            controls.clear();
            accumulated = 0;
            continue;
        }
        menu.update(renderer, prefs.current.settings, game, elapsed);
        if (game.team_match()) {
            menu.locked = !game.match().goliath_available();
            const auto &seat = game.match().roster[game.match().local];
            menu.titanPoints = seat.meter;
        }
        if (!controls.running)
            break;
        menu.resume_join();
        auto request = std::exchange(menu.request, Request::none);
#if defined(_WIN32) || defined(__linux__)
        try {
            if (request == Request::leave) {
                leave({});
                continue;
            }
            if (request == Request::discord) {
                destination = menu.onlineAssault ? "Olympus Assault" : "Domination";
                // Finish building the map before asking for a short-lived room ticket.
                const auto layout =
                    menu.onlineAssault ? Arena::Layout::assaultView : Arena::Layout::downtown;
                if (!basin || basin->layout() != layout)
                    basin = loading.finish(loading.prepare_map(layout), destination);
            }
#ifdef _WIN32
            if (request == Request::discord) {
                std::string error;
                if (menu.onlineAssault
                        ? !assaultAccount.start(birch::identity::PartyLogin::discord,
                                                birch::identity::configuredServer, menu.accountName,
                                                error, true, menu.presets.owner)
                        : !account.start(birch::identity::PartyLogin::discord,
                                         birch::identity::configuredServer, menu.accountName, error,
                                         menu.downtown, menu.presets.owner))
                    throw std::runtime_error(error);
                signingIn = true;
            }
            if (signingIn) {
                std::string url, ticket, error;
                if (menu.onlineAssault)
                    assaultAccount.poll(url, ticket, error);
                else
                    account.poll(url, ticket, error);
                if (error == "account-changed") {
                    leave("Your saved account changed. Check your profile and try again.");
                    profile.expire(menu);
                    continue;
                }
                if (error == "session-expired") {
                    const bool assaultRoom = menu.onlineAssault;
                    leave({});
                    profile.expire(menu);
                    menu.join_public(assaultRoom);
                    continue;
                }
                if (!error.empty())
                    throw std::runtime_error(error);
                if (!url.empty())
                    throw std::runtime_error("Update the account helper before joining.");
                if (ticket.empty()) {
                    joinStatus("Contacting the account server");
                    SDL_Delay(8);
                    continue;
                }
                signingIn = false;
                // AccountJoin accepts only a ticket pointing at the helper's local relay.
                client = std::make_unique<BasinClient>(*basin, std::move(ticket));
                apply_view_settings(client->view, sound, prefs.current);
                accumulated = 0;
            }
#else
            if (request == Request::discord)
                throw std::runtime_error("Discord play requires the Windows build.");
#endif
            if (client) {
                if (localHost && !client->ready())
                    for (int n = 0; n < 4; ++n)
                        localHost->pump();
                const bool initial = !client->ready();
                const auto prior = client->view.match().stage;
                const int priorSeat = client->view.match().local;
                bool updated = client->poll();
                if (updated)
                    lastSnapshot = now;
                // An admission can straddle rotation. Discard the staged map and
                // re-evaluate the newest map without spending another sign-in ticket.
                while (client->ready() && !menu.onlineAssault &&
                       basin->layout() != layout_for(client->view.match().map)) {
                    const auto map = client->view.match().map;
                    const auto round = client->view.match().round;
                    if (!upcoming.valid() || preparedMap != map || preparedRound != round)
                        upcoming = loading.prepare_map(layout_for(map));
                    struct MapChanged {};
                    try {
                        auto next = loading.finish(
                            std::move(upcoming), DominationMatch::map_name(map), [&] {
                                client->poll();
                                const auto &current = client->view.match();
                                if (current.round != round || current.map != map)
                                    throw MapChanged{};
                            });
                        client->set_arena(*next);
                        basin = std::move(next);
                    } catch (const MapChanged &) {
                        continue;
                    }
                    controls.clear();
                    controls.deployment = -1;
                    menu.preview = -1;
                    accumulated = 0;
                }
                if (initial) {
                    if (!client->ready()) {
                        joinStatus("Connecting to the host");
                        SDL_Delay(5);
                        continue;
                    }
                    menu.online = !localHost;
                    if (menu.onlineAssault)
                        menu.submit = menu.presets.slots[menu.presets.selected].kit.packed();
                    menu.soloMatch = bool(localHost);
                    controls.clear();
                    if ((menu.downtown || menu.soloMatch) && !in_round_panel(client->view) &&
                        !client->view.match().roster[client->view.match().local].ready)
                        menu.edit_loadout(client->view.match());
                    else
                        menu.open(Screen::play);
                    SDL_SetWindowRelativeMouseMode(window, !(menu.downtown || menu.soloMatch));
                    sound.new_run();
                    continue;
                }
                const bool matchSession = menu.downtown || menu.soloMatch;
                if (localHost) {
                    const bool frozen = controls.paused() && game.match().live();
                    if (frozen || wasSelecting)
                        accumulated = 0;
                    else
                        accumulated += std::min(.15, elapsed);
                    while (accumulated >= stepSeconds) {
                        auto intent = controls.match_input(game);
                        client->send(intent, std::exchange(controls.deployment, -1));
                        localHost->pump();
                        localHost->pump();
                        if (client->poll()) {
                            updated = true;
                            lastSnapshot = now;
                        }
                        accumulated -= stepSeconds;
                    }
                }
                if (updated && matchSession) {
                    const auto &m = game.match();
                    if (m.results() && !m.featured && !m.station() && !m.mini_deathmatch() &&
                        !upcoming.valid()) {
                        preparedMap = m.upcoming_map();
                        preparedRound = m.round + 1;
                        upcoming = loading.prepare_map(layout_for(preparedMap));
                    }
                    if (prior != m.stage) {
                        controls.clear();
                        controls.replay = controls.showRoster = false;
                        controls.roundFocus = 0;
                        controls.deployment = menu.preview = -1;
                        if (m.results() || (m.opening() && m.roster[m.local].ready))
                            menu.open(Screen::play);
                        if (m.live() && !m.roster[m.local].ready && menu.page == Screen::play)
                            menu.edit_loadout(m);
                    }
                }
                if (matchSession) {
                    controls.sync_spawn(game, priorSeat);
                    SDL_SetWindowRelativeMouseMode(window,
                                                   game.match().live() && !controls.paused());
                }
                if (updated && game.player().wreckTicks && !game.match().choosing_spawn()) {
                    controls.clear();
                    controls.deployment = -1;
                    if (menu.page == Screen::deploy) {
                        menu.open(Screen::play);
                        SDL_SetWindowRelativeMouseMode(window, true);
                    }
                }
                if (updated)
                    sound.step(game, controls.paused());
                if (!localHost) {
                    accumulated += std::min(.15, elapsed);
                    while (accumulated >= stepSeconds) {
                        auto intent = controls.match_input(game);
                        client->send(intent, std::exchange(controls.deployment, -1));
                        accumulated -= stepSeconds;
                    }
                }
            }
        } catch (const Loading::Cancelled &) {
            leave({});
            continue;
        } catch (const std::exception &error) {
            leave(error.what());
            continue;
        }
#else
        if (request != Request::none)
            menu.feedback("Multiplayer requires Windows or Linux.");
#endif
        if (!menu.online && !menu.soloMatch) {
            if (controls.paused() || wasSelecting)
                accumulated = 0;
            else
                accumulated += std::min(.15, elapsed);
            while (accumulated >= stepSeconds) {
                const bool active = game.phase() == Phase::active;
                const bool shot = game.campaign_shot();
                const auto prior = game.match().stage;
                const auto intent = game.team_match() ? controls.match_input(game)
                                                      : controls.combat_input(game);
                game.step(intent, std::exchange(controls.deployment, -1));
                if (game.match().demolition() && prior != game.match().stage) {
                    controls.clear();
                    controls.replay = controls.showRoster = false;
                    controls.roundFocus = 0;
                    SDL_SetWindowRelativeMouseMode(window, game.match().live());
                    if (game.match().live())
                        sound.new_run();
                }
                if (game.team_match() && (!game.player().armor || game.phase() != Phase::active ||
                                          game.match().bombs.intermission || game.match().results()))
                    menu.preview = -1;
                if (shot != game.campaign_shot())
                    controls.clear();
                if (active && game.gauntlet() && game.phase() == Phase::victory) {
                    if (!record.submit(game.score().adjusted()))
                        std::cerr << "Gauntlet record could not be saved\n";
                    game.load_best(record.best());
                }
                sound.step(game);
                accumulated -= stepSeconds;
            }
        }
        const auto &pilot = game.player();
        const bool feedback =
            !controls.paused() && pilot.armor > 0 && pilot.chassis == Chassis::pilot;
        if (feedback && !wasSliding && pilot.traversal.sliding &&
            controller.held(SDL_GAMEPAD_BUTTON_EAST))
            controller.rumble(14500, 6300, 65);
        if (feedback && !wasBoosting && pilot.jetTicks && controller.held(SDL_GAMEPAD_BUTTON_SOUTH))
            controller.rumble(8000, 12500, 55);
        wasSliding = pilot.traversal.sliding;
        wasBoosting = pilot.jetTicks != 0;
        auto camera = game.camera(
            game.campaign_shot() || (game.domination() && !game.match().live()) ? Input{} : controls.pending_input());
        const bool flyover = game.domination() && opening_camera(game.match(), camera);
        camera.graphics = lab.resolve();
        scene.vertices.clear();
        translucent.vertices.clear();
        ui.clear_geometry();
        ui.backdrop = 0;
        foreground.vertices.clear();
        auto prompts = controls.prompts(pilot.chassis);
        prompts.grenadeSlot = menu.grenadeSlot;
        prompts.preview = menu.preview;
        prompts.calling = menu.page == Screen::titan;
        prompts.cardFocus = prompts.calling ? menu.card_focus() : -1;
        prompts.callLocked = menu.locked;
        prompts.callReady = menu.titanPoints >= DominationMatch::cost;
        prompts.scoreboard = controls.scoreboard();
        if (in_round_panel(game)) {
            RoundPanel(game.match(), renderer)
                .draw(ui, renderer, controls.roundFocus, controls.showRoster);
            if (controls.paused()) {
                if (menu.page != Screen::loadout && !menu.confirming_exit())
                    ui.rect(0, 0, float(renderer.width()), float(renderer.height()),
                            {.015F, .033F, .05F, .85F});
                menu.draw(ui, renderer, prefs.current, game, prompts);
            }
            renderer.draw({{0, 0, 0}, {0, 0, 1}, 78, 48}, {}, ui);
            SDL_Delay(5);
            continue;
        }
        const bool spawning = menu.page == Screen::spawn;
        birch::ShadowCasterRange casters{};
        if (spawning) {
            const auto age = std::chrono::duration<double>(now - lastSnapshot).count();
            casters = menu.spawn_view(camera, scene, translucent, ui, foreground, renderer, game,
                                      float(age / stepSeconds));
        } else if (menu.start_backdrop()) {
            casters = draw_start_scene(game, camera, scene, translucent, renderer.width(),
                                       renderer.height());
        } else {
            casters = draw_game(game, camera, scene, translucent, ui, foreground, renderer.width(),
                                renderer.height(), menu.page == Screen::deploy || prompts.calling,
                                prompts, &combatLighting);
        }
        if (!spawning && !lab.overrides_profile() && !pilot.targeting &&
            !(pilot.chassis == Chassis::goliath && (pilot.thermalTicks || pilot.nightVision))) {
            apply_lighting(camera, game, prefs.current.settings);
            stock::apply_graphics(camera, prefs.current.settings, advisor, camera.precipitation);
        }
        if (game.campaign_shot()) {
            ui.clear_geometry();
            foreground.vertices.clear();
        }
        if (game.domination() && game.match().opening()) {
            ui.clear_geometry();
            if (flyover)
                foreground.vertices.clear();
            draw_countdown(ui, game.match(), renderer.width(), renderer.height());
        }
        if (controls.menu.panel() && !prompts.calling && !spawning) {
            ui.clear_geometry();
            controls.menu.draw(ui, renderer, prefs.current, game, prompts);
        } else if (!controls.paused() && (!game.domination() || game.match().live())) {
            controls.frames.add(static_cast<float>(elapsed * 1000));
            controls.speed.add(length(pilot.velocity));
            if (controls.diagnostics) {
                const auto style = ui.text_style;
                ui.text_style = birch::DrawList::TextStyle::personal;
                const stock::DebugPanel panel{ui, 12, 45, 302};
                panel.box(game.basin() ? 208.F : 166.F);
                panel.frames(controls.frames, elapsed * 1000);
                char label[120]{};
                std::snprintf(label, sizeof(label), "SPEED   %.1f m/s    /    0-100 m/s",
                              double(length(pilot.velocity)));
                panel.line(74, label, stock::debugMint);
                panel.graph(92, controls.speed, 100.F, stock::debugMint);
                std::snprintf(label, sizeof(label), "XYZ   %.1f  %.1f  %.1f     View %.0f m",
                              double(pilot.feet.x), double(pilot.feet.y), double(pilot.feet.z),
                              double(game.drawDistance));
                panel.line(140, label);
                if (game.basin()) {
                    const AirPopulation air(game);
                    std::snprintf(label, sizeof(label), "AIR   %d Hornets   %d Locusts",
                                  air.hornets, air.locusts);
                    panel.line(160, label, stock::debugMint);
                    std::snprintf(label, sizeof(label), "NET   %u public   %u private   / 4096 B",
                                  menu.publicBytes, menu.privateBytes);
                    panel.line(180, label);
                }
                ui.text_style = style;
            }
            auto &currentSettings = prefs.current.settings;
            std::string read = stock::status_readouts(
                currentSettings.showFps
                    ? std::to_string(std::lround(1. / std::max(averaged, .001))) + " FPS"
                    : "",
                currentSettings.showCoordinates
                    ? "XYZ " + std::to_string(std::lround(game.player().feet.x)) + " " +
                          std::to_string(std::lround(game.player().feet.y)) + " " +
                          std::to_string(std::lround(game.player().feet.z))
                    : "",
                currentSettings.showGameTime ? std::to_string(game.tick() / 60) + " s" : "");
            if (game.domination())
                draw_match_status(ui, float(renderer.width()), float(renderer.height()), read);
            else if (!read.empty())
                stock::draw_status_hud(ui, static_cast<float>(renderer.width()),
                                       "Bit Titans v" BITTITAN_VERSION, read);
        }
        const auto fps = static_cast<float>(1. / std::max(averaged, .001));
        lab.draw(ui, static_cast<float>(renderer.width()), static_cast<float>(renderer.height()),
                 fps, renderer.graphics_status(), advisor.timing.gpuMs);
        present(renderer, game, camera, scene, translucent, ui, foreground, false, casters);
        if (const int cap = stock::WorldSettings::targets[prefs.current.settings.target]) {
            const double rest =
                1. / cap - std::chrono::duration<double>(Clock::now() - now).count();
            if (rest > 0)
                SDL_DelayNS(static_cast<Uint64>(rest * 1.e9));
        }
    }
}
} // namespace bittitan
