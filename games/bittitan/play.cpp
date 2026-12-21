#include "play.hpp"
#include "../../app/graphics_lab.hpp"
#include "../shared/identity/account_join.hpp"
#include "../shared/identity/discord_oauth.hpp"
#include "arena.hpp"
#include "basin.hpp"
#include "capture.hpp"
#include "controls.hpp"
#include "record_store.hpp"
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
    static constexpr auto alternateStatus = L"domination-status";
    static constexpr auto alternateRoom = "domination";
    static constexpr auto helper = L"bittitan_accounts.exe";
    static constexpr auto version = BITTITAN_VERSION;
};
#endif
} // namespace

void play(birch::Renderer &renderer, Arena &arena, const std::filesystem::path &assets,
          stock::PreferencesStore &prefs, CourseRecord &record, std::string invite) {
    Game solo(arena);
    solo.load_best(record.best());
    Sound sound(assets, true);
    stock::WorldGamepad controller(true);
    bool wasSliding = false, wasBoosting = false;
    Controls controls;
    controls.pad = &controller;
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
    std::unique_ptr<Arena> rangeArena;
    std::unique_ptr<Game> rangeGame;
    bool inRange{};
#if defined(_WIN32) || defined(__linux__)
    std::unique_ptr<Arena> basin;
    std::unique_ptr<BasinHost> host;
    std::jthread worker;
#ifdef _WIN32
    birch::identity::AccountJoin<BasinAccounts> account;
    std::optional<birch::identity::ServerStatusProbe<BasinAccounts>> probe;
    std::optional<birch::identity::ServerStatusProbe<BasinAccounts>> downtownProbe;
    bool browserOpened{};
#endif
    bool signingIn{};
    std::unique_ptr<BasinClient> client;
    if (!invite.empty())
        menu.request = Request::join;
    auto leave = [&](std::string message) {
        client.reset();
#ifdef _WIN32
        account.stop();
        browserOpened = false;
#endif
        signingIn = false;
        worker = std::jthread{};
        host.reset();
        menu.online = menu.hosting = menu.downtown = false;
        menu.preview = menu.submit = -1;
        controls.clear();
        controls.deployment = -1;
        menu.open(message.empty() ? Screen::pause : Screen::lobby);
        menu.feedback(std::move(message));
        SDL_SetWindowRelativeMouseMode(window, false);
        sound.new_run();
        apply_view_settings(solo, sound, prefs.current);
    };
#else
    (void)invite;
#endif
    birch::DrawList scene, translucent, ui, foreground;
    using Clock = std::chrono::steady_clock;
    auto previous = Clock::now();
    double accumulated = 0, averaged = .016;
    while (controls.running) {
        const auto now = Clock::now();
        const auto elapsed = std::chrono::duration<double>(now - previous).count();
        previous = now;
        averaged = std::lerp(averaged, elapsed, .06);
        const bool wasSelecting = controls.paused();
        Game *activeGame = inRange && rangeGame ? rangeGame.get() : &solo;
#if defined(_WIN32) || defined(__linux__)
        if (client && client->ready())
            activeGame = &client->view;
#endif
        auto &game = *activeGame;
#if defined(_WIN32) || defined(__linux__)
#ifdef _WIN32
        if (menu.page == Screen::lobby && !signingIn && !client) {
            if (!probe)
                probe.emplace();
            menu.server = probe->poll(5, true);
            if (!downtownProbe)
                downtownProbe.emplace();
            menu.downtownServer = downtownProbe->poll(DominationMatch::seats, true, true);
        } else {
            probe.reset();
            downtownProbe.reset();
        }
#endif
        menu.publicBytes = client ? client->publicBytes : 0;
        menu.privateBytes = client ? client->privateBytes : 0;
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
                if (event.type == SDL_EVENT_KEY_DOWN && event.key.scancode == SDL_SCANCODE_ESCAPE)
                    cancel = true;
            }
            if (cancel) {
                leave({});
                continue;
            }
        } else
#endif
            events(controls, game, sound, renderer, prefs, &lab, elapsed);
        if (menu.startRange) {
            menu.startRange = false;
            if (!rangeArena) {
                rangeArena = std::make_unique<Arena>(Arena::Layout::range);
                upload_arena(renderer, *rangeArena);
            }
            if (!rangeGame)
                rangeGame = std::make_unique<Game>(*rangeArena, Chassis::pilot);
            else
                rangeGame->deploy(Chassis::pilot);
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
        if (menu.startTraining && inRange) {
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
        auto request = std::exchange(menu.request, Request::none);
#if defined(_WIN32) || defined(__linux__)
        try {
            if (request == Request::leave) {
                leave({});
                continue;
            }
#ifdef _WIN32
            if (request == Request::discord) {
                std::string error;
                if (!account.start(birch::identity::PartyLogin::discord,
                                   birch::identity::configuredServer, menu.pilotName, error,
                                   menu.downtown))
                    throw std::runtime_error(error);
                signingIn = true;
            }
            if (signingIn) {
                std::string url, ticket, error;
                account.poll(url, ticket, error);
                if (!error.empty())
                    throw std::runtime_error(error);
                if (!url.empty()) {
                    if (!SDL_OpenURL(url.c_str()))
                        throw std::runtime_error("Could not open Discord in your browser.");
                    browserOpened = true;
                }
                if (ticket.empty()) {
                    stock::draw_loading(renderer, menu.downtown ? "Domination" : "Cinder Harbor",
                                        browserOpened
                                            ? "Finish Discord sign-in in your browser. Esc cancels."
                                            : "Contacting server... Esc cancels.");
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
            if (request == Request::copy && host)
                menu.feedback(SDL_SetClipboardText(host->invite().c_str())
                                  ? "Invite copied."
                                  : "Clipboard unavailable.");
            if (request == Request::host || request == Request::join) {
                if (request == Request::host) {
                    host = std::make_unique<BasinHost>(menu.address, 0, menu.launchTime,
                                                       menu.downtown);
                    invite = host->invite();
                    worker = std::jthread([server = host.get()](std::stop_token stop) {
                        try {
                            server->run(stop);
                        } catch (const std::exception &error) {
                            std::cerr << "Basin host: " << error.what() << '\n';
                        }
                    });
                } else if (invite.empty()) {
                    std::unique_ptr<char, decltype(&SDL_free)> text(SDL_GetClipboardText(),
                                                                    SDL_free);
                    if (text && std::string_view(text.get()).size() <= 128)
                        invite = text.get();
                }
                if (!birch::identity::decode_opaque_invite(invite)) {
                    invite.clear();
                    throw std::runtime_error("Copy a Bit Titans invite first.");
                }
                const auto initialLayout =
                    menu.downtown ? Arena::Layout::mountain : Arena::Layout::basin;
                if (!basin || (menu.downtown ? !basin->domination() : basin->domination())) {
                    stock::draw_loading(renderer, menu.downtown ? "Domination" : "Cinder Harbor",
                                        menu.downtown ? "Building Cinder Basin..."
                                                      : "Preparing the landing strip...");
                    // A failed upload must not cache the new collision world alongside
                    // the old city's streets. Commit the pair before admitting the client.
                    auto next = std::make_unique<Arena>(initialLayout);
                    upload_arena(renderer, *next);
                    basin = std::move(next);
                }
                client = std::make_unique<BasinClient>(*basin, std::exchange(invite, {}));
                apply_view_settings(client->view, sound, prefs.current);
                accumulated = 0;
            }
            if (client) {
                const bool initial = !client->ready();
                const bool updated = client->poll();
                const auto sync_domination_map = [&] {
                    if (!menu.downtown || !client->ready())
                        return false;
                    const auto map = client->view.match().map;
                    const auto want = map == DominationMatch::Map::mountain
                                          ? Arena::Layout::mountain
                                          : Arena::Layout::downtown;
                    if (basin && basin->layout() == want)
                        return false;
                    stock::draw_loading(renderer, DominationMatch::map_name(map),
                                        want == Arena::Layout::mountain ? "Building Cinder Basin..."
                                                                        : "Building Downtown...");
                    auto next = std::make_unique<Arena>(want);
                    upload_arena(renderer, *next);
                    client->set_arena(*next);
                    basin = std::move(next);
                    controls.clear();
                    controls.deployment = -1;
                    menu.preview = -1;
                    accumulated = 0;
                    return true;
                };
                if (initial) {
                    if (!client->ready()) {
                        stock::draw_loading(renderer,
                                            menu.downtown ? "Domination" : "Cinder Harbor",
                                            "Connecting...");
                        SDL_Delay(5);
                        continue;
                    }
                    sync_domination_map();
                    menu.online = true;
                    menu.hosting = bool(host) && !menu.downtown;
                    controls.clear();
                    menu.open(menu.downtown ? Screen::loadout : Screen::play);
                    SDL_SetWindowRelativeMouseMode(window, !menu.downtown);
                    sound.new_run();
                    continue;
                }
                if (updated && sync_domination_map())
                    continue;
                if (updated && game.player().wreckTicks) {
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
                game.step(controls.combat_input(game));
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
        auto camera = game.camera(controls.pending_input());
        camera.graphics = lab.resolve();
        scene.vertices.clear();
        translucent.vertices.clear();
        ui.vertices.clear();
        foreground.vertices.clear();
        auto prompts = controls.prompts(pilot.chassis);
        prompts.preview = menu.preview;
        prompts.scoreboard = controls.scoreboard();
        const auto casters =
            menu.start_backdrop()
                ? draw_start_scene(game, camera, scene, translucent, renderer.width(),
                                   renderer.height())
                : draw_game(game, camera, scene, translucent, ui, foreground, renderer.width(),
                            renderer.height(), menu.page == Screen::deploy, prompts);
        if (controls.menu.panel()) {
            ui.vertices.clear();
            controls.menu.draw(ui, renderer, prefs.current);
        } else if (!controls.paused()) {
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
            if (!read.empty())
                stock::draw_status_hud(ui, static_cast<float>(renderer.width()), "Bit Titans", read);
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
