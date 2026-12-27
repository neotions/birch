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
    static constexpr auto helper = L"bittitan_accounts.exe";
    static constexpr auto version = BITTITAN_VERSION;
};
struct FeaturedAccounts : BasinAccounts {
    static constexpr auto alternateStatus = L"featured-status";
    static std::string_view read_alternate_map(std::string_view &status) {
        const auto split = status.rfind(' ');
        if (split == status.npos)
            return {};
        const auto name = status.substr(split + 1);
        using Map = DominationMatch::Map;
        const auto map = name == "olympus"    ? Map::olympus
                         : name == "eden"     ? Map::eden
                         : name == "downtown" ? Map::downtown
                         : name == "basin"    ? Map::mountain
                         : name == "fissure"  ? Map::fissure
                                              : Map::heavenfall;
        if (map == Map::heavenfall)
            return {};
        status.remove_suffix(status.size() - split);
        return DominationMatch::map_name(map);
    }
    static constexpr auto alternateRoom = "eden";
};
#endif
} // namespace

void play(birch::Renderer &renderer, Arena &arena, const std::filesystem::path &assets,
          stock::PreferencesStore &prefs, CourseRecord &record, std::string invite,
          bool olympusDemo) {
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
    std::unique_ptr<Arena> olympusArena;
    std::unique_ptr<Game> olympusGame;
    std::filesystem::path classPath;
    if (auto *dir = SDL_GetPrefPath("Birch", "BitTitan")) {
        classPath = birch::path_from_utf8(dir) / "classes.sqlite";
        SDL_free(dir);
    }
    ClassDatabase classDb(classPath);
    menu.presets.db = classDb.db;
    if (!menu.presets.restore())
        menu.feedback("Class storage unavailable");
    menu.startOlympus = olympusDemo;
    std::unique_ptr<Arena> rangeArena;
    std::unique_ptr<Game> rangeGame;
    bool inRange{};
#if defined(_WIN32) || defined(__linux__)
    std::unique_ptr<Arena> basin;
    std::unique_ptr<BasinHost> host;
    std::string_view destination;
    std::jthread worker;
#ifdef _WIN32
    birch::identity::AccountJoin<BasinAccounts> account;
    ProfileClient<BasinAccounts> profile(classDb.db);
    birch::identity::AccountJoin<FeaturedAccounts> featuredAccount;
    std::optional<birch::identity::ServerStatusProbe<FeaturedAccounts>> featuredProbe;
    std::optional<birch::identity::ServerStatusProbe<BasinAccounts>> downtownProbe;
    bool browserOpened{};
#endif
    bool signingIn{};
    std::unique_ptr<BasinClient> client;
    std::future<std::unique_ptr<Arena>> upcoming;
    unsigned preparedRound{};
    DominationMatch::Map preparedMap{};
    const auto layout_for = [](DominationMatch::Map map) {
        return map == DominationMatch::Map::olympus      ? Arena::Layout::olympusMatch
               : map == DominationMatch::Map::heavenfall ? Arena::Layout::heavenfall
               : map == DominationMatch::Map::fissure    ? Arena::Layout::fissure
               : map == DominationMatch::Map::eden       ? Arena::Layout::eden
               : map == DominationMatch::Map::mountain   ? Arena::Layout::mountain
                                                         : Arena::Layout::downtown;
    };
    if (!invite.empty())
        menu.request = Request::join;
    auto leave = [&](std::string message) {
        client.reset();
        upcoming = {};
        controls.showRoster = controls.replay = false;
        controls.roundFocus = 0;
        invite.clear();
#ifdef _WIN32
        account.stop();
        featuredAccount.stop();
        browserOpened = false;
#endif
        signingIn = false;
        worker = std::jthread{};
#ifdef _WIN32
        profile.leave();
#endif
        host.reset();
        menu.online = menu.hosting = menu.featured = menu.downtown = false;
        menu.preview = menu.submit = -1;
        controls.clear();
        controls.deployment = -1;
        if (!inRange && !solo.gauntlet())
            menu.open_start();
        menu.open(message.empty() || menu.at_start() ? Screen::pause : Screen::lobby);
        menu.feedback(std::move(message));
        SDL_SetWindowRelativeMouseMode(window, false);
        sound.new_run();
        apply_view_settings(inRange ? *rangeGame : solo, sound, prefs.current);
    };
#else
    (void)invite;
#endif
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
        Game *activeGame = inRange && rangeGame ? rangeGame.get() : &solo;
        if (menu.inOlympus)
            activeGame = olympusGame.get();
#if defined(_WIN32) || defined(__linux__)
        if (client && client->ready())
            activeGame = &client->view;
#endif
        auto &game = *activeGame;
#if defined(_WIN32) || defined(__linux__)
#ifdef _WIN32
        profile.poll(menu);
        if (menu.page == Screen::lobby && !signingIn && !client) {
            if (!downtownProbe)
                downtownProbe.emplace();
            menu.downtownServer = downtownProbe->poll(DominationMatch::seats, true, true);
        } else {
            downtownProbe.reset();
        }
        if ((menu.at_start() || menu.page == Screen::lobby) && !signingIn && !client) {
            if (!featuredProbe)
                featuredProbe.emplace();
            menu.featuredServer = featuredProbe->poll(DominationMatch::seats, true, true);
        } else {
            featuredProbe.reset();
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
            // Modal while joining. A second Host action must never replace
            // the server still owned by the current worker.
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
        if (menu.inOlympus && menu.at_start()) {
            menu.inOlympus = false;
            olympusGame.reset();
            olympusArena.reset();
            sound.new_run();
            controls.clear();
            accumulated = 0;
            continue;
        }
        if (menu.startTraining || menu.startRange || menu.startOlympus) {
            const auto back = [&](std::string message) {
                menu.startTraining = menu.startRange = menu.startOlympus = menu.startCampaign = false;
                if (!inRange && !solo.gauntlet())
                    menu.open_start();
                else
                    menu.open(Screen::pause);
                menu.feedback(std::move(message));
                SDL_SetWindowRelativeMouseMode(window, false);
                accumulated = 0;
            };
            try {
                if (menu.startOlympus)
                    olympusArena =
                        loading.finish(loading.prepare_map(Arena::Layout::olympus), "Olympus");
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
        if (menu.startOlympus) {
            menu.startOlympus = false;
            olympusGame = std::make_unique<Game>(*olympusArena, Chassis::pilot);
            if (std::exchange(menu.startCampaign, false))
                olympusGame->start_second_shift();
            apply_view_settings(*olympusGame, sound, prefs.current);
            menu.inOlympus = true;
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
        if (menu.leaveRange) {
            menu.leaveRange = false;
            if (inRange) {
                inRange = false;
                apply_view_settings(solo, sound, prefs.current);
                accumulated = 0;
                continue;
            }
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
        if (game.domination()) {
            menu.locked = !game.match().goliath_available();
            const auto &seat = game.match().roster[game.match().local];
            menu.titanPoints = seat.meter;
        }
        if (!controls.running)
            break;
        menu.resume_join(renderer);
        auto request = std::exchange(menu.request, Request::none);
#if defined(_WIN32) || defined(__linux__)
        try {
            if (request == Request::leave) {
                leave({});
                continue;
            }
            if (request == Request::host) {
                const auto map = BasinHost::opening_map(true, menu.launchMap);
                destination = DominationMatch::map_name(map);
                host = loading.await(loading.prepare([address = menu.address, map] {
                    return std::make_unique<BasinHost>(address, 0, HarborTime::day, true, map);
                }),
                                     destination, "Starting the local host");
                // Check the host layout before the worker starts, even with a cached arena.
                const auto layout = layout_for(host->world().match().map);
                if (!basin || basin->layout() != layout)
                    basin = loading.finish(loading.prepare_map(layout), destination);
            } else if (request == Request::discord || request == Request::join) {
                // Read the LAN room hint before preparing the map.
                if (request == Request::join && invite.empty()) {
                    std::unique_ptr<char, decltype(&SDL_free)> text(SDL_GetClipboardText(),
                                                                    SDL_free);
                    if (text && std::string_view(text.get()).size() <= 128)
                        invite = text.get();
                }
                const bool stationInvite = request == Request::join && invite.starts_with("HF-");
                menu.downtown = true;
                if (stationInvite)
                    invite.erase(0, 3);
                destination = stationInvite   ? "Heavenfall"
                              : menu.featured ? menu.featured_name()
                                              : "Domination";
                // Build the expected map before spending a short-lived account ticket.
                const auto layout = stationInvite   ? Arena::Layout::heavenfall
                                    : menu.featured ? layout_for(menu.featured_map())
                                                    : Arena::Layout::downtown;
                if (!basin || basin->layout() != layout)
                    basin = loading.finish(loading.prepare_map(layout), destination);
            }
#ifdef _WIN32
            if (request == Request::discord) {
                std::string error;
                if (menu.featured ? !featuredAccount.start(birch::identity::PartyLogin::discord,
                                                           birch::identity::configuredServer,
                                                           menu.pilotName, error, true)
                                  : !account.start(birch::identity::PartyLogin::discord,
                                                   birch::identity::configuredServer,
                                                   menu.pilotName, error, menu.downtown))
                    throw std::runtime_error(error);
                signingIn = true;
            }
            if (signingIn) {
                std::string url, ticket, error;
                if (menu.featured)
                    featuredAccount.poll(url, ticket, error);
                else
                    account.poll(url, ticket, error);
                if (!error.empty())
                    throw std::runtime_error(error);
                if (!url.empty()) {
                    if (!SDL_OpenURL(url.c_str()))
                        throw std::runtime_error("Could not open Discord in your browser.");
                    browserOpened = true;
                }
                if (ticket.empty()) {
                    joinStatus(browserOpened ? "Finish Discord sign-in in your browser"
                                             : "Contacting the account server");
                    SDL_Delay(8);
                    continue;
                }
                signingIn = false;
                invite = std::move(ticket);
                request = Request::join;
            }
#else
            if (request == Request::discord)
                throw std::runtime_error("Discord play requires the Windows build.");
#endif
            if (request == Request::copy && host) {
                const auto code = (game.mission().heavenfall() ? "HF-" : "") + host->invite();
                menu.feedback(SDL_SetClipboardText(code.c_str()) ? "Invite copied."
                                                                 : "Clipboard unavailable.");
            }
            if (request == Request::host || request == Request::join) {
                if (request == Request::host) {
                    invite = host->invite();
#ifdef _WIN32
                    if (menu.aiHost)
                        profile.attach(*host, menu);
#endif
                    worker = std::jthread([server = host.get()](std::stop_token stop) {
                        try {
                            server->run(stop);
                        } catch (const std::exception &error) {
                            std::cerr << "Basin host: " << error.what() << '\n';
                        }
                    });
                }
                if (!birch::identity::decode_opaque_invite(invite)) {
                    invite.clear();
                    throw std::runtime_error("Copy a Bit Titans invite first.");
                }
                client = std::make_unique<BasinClient>(*basin, std::exchange(invite, {}));
                apply_view_settings(client->view, sound, prefs.current);
                accumulated = 0;
            }
            if (client) {
                const bool initial = !client->ready();
                const auto prior = client->view.match().stage;
                const int priorSeat = client->view.match().local;
                const bool updated = client->poll();
                if (updated)
                    lastSnapshot = now;
                // An admission can straddle rotation. Discard the staged map and
                // re-evaluate the newest map without spending another sign-in ticket.
                while (client->ready() && basin->layout() != layout_for(client->view.match().map)) {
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
                    menu.online = true;
                    menu.hosting = bool(host);
                    controls.clear();
                    if (menu.downtown && !in_round_panel(client->view) &&
                        !client->view.match().roster[client->view.match().local].ready)
                        menu.edit_loadout(client->view.match());
                    else
                        menu.open(Screen::play);
                    SDL_SetWindowRelativeMouseMode(window, !menu.downtown);
                    sound.new_run();
                    continue;
                }
                if (updated && menu.downtown) {
                    const auto &m = game.match();
                    if (m.results() && !m.featured && !m.station() && !upcoming.valid()) {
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
                if (menu.downtown) {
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
                accumulated += std::min(.15, elapsed);
                while (accumulated >= stepSeconds) {
                    auto intent = controls.network_input(game);
                    client->send(intent, std::exchange(controls.deployment, -1));
                    accumulated -= stepSeconds;
                }
            }
        } catch (const Loading::Cancelled &) {
            leave({});
            continue;
        } catch (const std::exception &error) {
            invite.clear();
            leave(error.what());
            continue;
        }
#else
        if (request != Request::none)
            menu.feedback("Multiplayer requires Windows or Linux.");
#endif
        if (!menu.online) {
            if (controls.paused() || wasSelecting)
                accumulated = 0;
            else
                accumulated += std::min(.15, elapsed);
            while (accumulated >= stepSeconds) {
                const bool active = game.phase() == Phase::active;
                const bool shot = game.campaign_shot();
                game.step(controls.combat_input(game));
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
        prompts.preview = menu.preview;
        prompts.calling = menu.page == Screen::titan;
        prompts.cardFocus = prompts.calling ? menu.card_focus() : -1;
        prompts.callLocked = menu.locked;
        prompts.callReady = menu.titanPoints >= DominationMatch::cost;
        prompts.scoreboard = controls.scoreboard();
        // The split map browser covers the full drawable. Skip the title
        // Titan and the paused world while browsing the uploaded captures.
        if (menu.page == Screen::mapPicker) {
            menu.draw(ui, renderer, prefs.current, game, prompts);
            renderer.draw({{0, 0, 0}, {0, 0, 1}, 78, 48}, {}, ui);
            SDL_Delay(5);
            continue;
        }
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
                                prompts);
        }
        if (!spawning && !lab.overrides_profile())
            apply_lighting(camera, game, prefs.current.settings);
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
                 fps, renderer.graphics_status());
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
