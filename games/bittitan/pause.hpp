#pragma once
#include "../../app/world_menu.hpp"
#include "../shared/identity/party_protocol.hpp"
#include "bindings.hpp"
#include "birch/path.hpp"
#include "game.hpp"
#include "loadout.hpp"
#include "sound.hpp"
#include "start_menu.hpp"
#include <chrono>
#include <fstream>
namespace bittitan {
namespace stock = birch::app;
enum class Screen { play, pause, settings, deploy, lobby, timeOfDay, loadout, titan };
inline stock::WorldPreferences defaults() {
    stock::WorldPreferences p;
    p.settings.window = {1280, 720};
    p.fov = 73;
    p.settings.renderDistance = 1024;
    p.settings.showFps = p.settings.showCoordinates = p.settings.showGameTime =
        p.settings.dayNight = false;
    p.settings.sound = {.master = .75F, .effects = .67F, .ambience = .35F};
    return p;
}
struct AirPopulation {
    int hornets{}, locusts{};
    explicit AirPopulation(const Game &game) {
        for (const auto &drone : game.drones()) {
            if (drone.health <= 0)
                continue;
            if (drone.hornet())
                ++hornets;
            else if (drone.locust())
                ++locusts;
        }
    }
};

class PauseMenu {
    struct PauseRow {
        SoloAction action;
        std::string_view label;
    };
    static constexpr std::array<PauseRow, 8> pauseRows{{
        {SoloAction::resume, "Resume current run"},
        {SoloAction::settings, "Settings"},
        {SoloAction::gauntlet, "Pilot's Gauntlet"},
        {SoloAction::multiplayer, "Multiplayer"},
        {SoloAction::explore, "City Roam"},
        {SoloAction::domination, "Domination   /   Play vs AI"},
        {SoloAction::range, "Firing Range"},
        {SoloAction::quit, "Quit Bit Titans"},
    }};
    bool starting{};
    int startFocus{};
    static constexpr std::array<std::string_view, 6> onlineLabels{
        "Resume", "Settings", "Change deployment", "Leave world", "Copy invite", "Quit Bit Titans"};
    static constexpr std::array<std::string_view, 9> lobbyLabels{"City Roam   /   Discord",
                                                                 "Pilot name",
                                                                 "Join from clipboard",
                                                                 "Host on this PC",
                                                                 "Host on LAN",
                                                                 "Domination   /   Discord",
                                                                 "Domination   /   Play vs AI",
                                                                 "New Eden 24/7   /   Discord",
                                                                 "Back"};
    static constexpr std::array<std::string_view, 8> timeLabels{
        "Downtown   /   Day",
        "Downtown   /   Night",
        "Downtown   /   Cycle",
        "New Eden   /   Day",
        "New Eden   /   Night",
        "New Eden   /   Cycle",
        "Heavenfall   /   8v8 Team Deathmatch",
        "Back"};
    static constexpr std::array<std::string_view, 5> mapLabels{"Random", "Downtown", "Cinder Basin",
                                                               "New Eden", "Back"};
    Screen hostOrigin{Screen::pause};
    int hostRow{};
    bool shared_host_menu() const {
        return hostOrigin == Screen::lobby && !downtown;
    }
    void choose_time() {
        hostOrigin = page;
        hostRow = focus;
        open(Screen::timeOfDay);
        focus = downtown ? 0
                         : static_cast<int>(launchTime) +
                               (launchMap == DominationMatch::Map::eden ? 3 : 0);
    }
    void back_from_time() {
        open(hostOrigin);
        focus = hostRow;
    }
    std::ofstream trace;
    unsigned markers{};
    void trace_action(bool mark) {
        if (mark) {
            if (trace.is_open()) {
                ++markers;
                editor.message = "Marked frame " + std::to_string(markers);
            } else
                editor.message = "Start recording a trace first.";
        } else if (trace.is_open()) {
            trace.close();
            editor.message = "Saved trace under Birch/BitTitan/traces.";
        } else {
            char *path = SDL_GetPrefPath("Birch", "BitTitan");
            if (!path) {
                editor.message = "Cannot open the preferences folder.";
                return;
            }
            auto dir = birch::path_from_utf8(path) / "traces";
            SDL_free(path);
            std::error_code ec;
            std::filesystem::create_directories(dir, ec);
            if (!ec)
                trace.open(dir / ("flight-" +
                                  std::to_string(
                                      std::chrono::system_clock::now().time_since_epoch().count()) +
                                  ".csv"));
            if (!trace.is_open()) {
                editor.message = "Cannot open trace file.";
                return;
            }
            markers = 0;
            trace << "elapsed_ms,simulation_tick,frame_ms,x_m,y_m,z_m,speed_mps,fov,online,paused,"
                     "marker,chassis,slot,air_hornets,air_locusts,orbit,orbit_blocked,tracking,lock_"
                     "ticks,"
                     "warning,night,thermal_ticks,flare_charges,public_bytes,private_bytes\n";
            editor.message = "Recording. F7 marks a frame.";
        }
    }

    int focus{};
    stock::SettingEditor editor;
    std::string message;
    static bool desktop(SDL_Window *w) {
        return w && (SDL_GetWindowFlags(w) & SDL_WINDOW_FULLSCREEN) != 0;
    }
    void settings_event(const SDL_Event &e, birch::Renderer &r, stock::PreferencesStore &prefs) {
        auto &p = prefs.current;
        auto &s = p.settings;
        if (bindings.active) {
            bindings.event(e, r, p.keyBindings);
            return;
        }
        auto input = stock::pause_input(editor, r, s, p.fov, e, true, true);
        if (input.returnToPicker) {
            quit = true;
            return;
        }
        if (!editor.pages.settings) {
            open(Screen::pause);
            return;
        }
        auto code = input.action;
        if (!input.consumed && e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat)
            code = e.key.scancode;
        const auto found = std::ranges::find(stock::settingKeys, code);
        if (found != stock::settingKeys.end()) {
            const int id = static_cast<int>(found - stock::settingKeys.begin());
            if (stock::choices(id)) {
                if (id == 2 && desktop(r.window()) && !SDL_SetWindowFullscreen(r.window(), false)) {
                    editor.message = SDL_GetError();
                    return;
                }
                editor.open_choice(id, r, s, p.fov);
                return;
            }
        }
        const auto volume = [](float &v) { v = v >= .999F ? 0.F : std::min(1.F, v + .25F); };
        switch (code) {
        case SDL_SCANCODE_1:
            s.showFps = !s.showFps;
            break;
        case SDL_SCANCODE_7:
            if (!online)
                s.dayNight = !s.dayNight;
            break;
        case SDL_SCANCODE_8:
            volume(s.sound.master);
            break;
        case SDL_SCANCODE_9:
            volume(s.sound.effects);
            break;
        case SDL_SCANCODE_0:
            volume(s.sound.ambience);
            break;
        case SDL_SCANCODE_F11:
            s.sound.mono = !s.sound.mono;
            break;
        case SDL_SCANCODE_I:
            s.invertY = !s.invertY;
            break;
        case SDL_SCANCODE_C:
            s.showCoordinates = !s.showCoordinates;
            break;
        case SDL_SCANCODE_T:
            s.showGameTime = !s.showGameTime;
            break;
        case SDL_SCANCODE_H:
            s.cavernWarriorLeftHanded = !s.cavernWarriorLeftHanded;
            break;
        case SDL_SCANCODE_V:
            s.showHeldDetails = !s.showHeldDetails;
            break;
        case SDL_SCANCODE_K:
            bindings.open();
            break;
        case SDL_SCANCODE_F6:
        case SDL_SCANCODE_F7:
            trace_action(code == SDL_SCANCODE_F7);
            break;
        case SDL_SCANCODE_F8:
            editor.returnChoice = 0;
            break;
        case SDL_SCANCODE_F10: {
            auto *w = r.window();
            if (!w)
                editor.message = "Display mode needs a desktop window";
            else if ((!desktop(w) && !SDL_SetWindowFullscreenMode(w, nullptr)) ||
                     !SDL_SetWindowFullscreen(w, !desktop(w)))
                editor.message = SDL_GetError();
            break;
        }
        case SDL_SCANCODE_DELETE:
            prefs.reset();
            bindings.restore({});
            if (r.window()) {
                SDL_SetWindowFullscreen(r.window(), false);
                SDL_SetWindowSize(r.window(), s.window.width, s.window.height);
            }
            break;
        default:
            break;
        }
    }
    void settings(birch::Renderer &r) {
        open(Screen::settings);
        editor.group_settings(r, online, true);
        editor.pages.offerWindowMode = true;
        editor.pages.settings = true;
    }

  public:
    KeyBindings bindings;
    unsigned publicBytes{}, privateBytes{};
    Screen page{Screen::play};
    void update(birch::Renderer &r, stock::WorldSettings &s, const Game &g, double elapsed) {
        if (editor.trial && editor.trial->remaining(SDL_GetTicks()) == 0)
            editor.finish_trial(r.window(), s, false);
        if (trace.is_open()) {
            const auto &p = g.player();
            const AirPopulation air(g);
            trace << SDL_GetTicks() << ',' << g.tick() << ',' << elapsed * 1000. << ',' << p.feet.x
                  << ',' << p.feet.y << ',' << p.feet.z << ',' << length(p.velocity) << ','
                  << g.camera().fov_deg << ',' << online << ',' << (page != Screen::play) << ','
                  << markers << ',' << frame(p.chassis).name << ',' << p.selected + 1 << ','
                  << air.hornets << ',' << air.locusts << ',' << p.orbit << ',' << p.orbitBlocked
                  << ',' << p.tracking << ',' << p.lockTicks << ',' << p.warning << ','
                  << p.nightVision << ',' << p.thermalTicks << ','
                  << (p.chassis == Chassis::goliath ? p.flare_charges()
                                                    : int(p.chassis == Chassis::aircraft && !p.flareDebt))
                  << ',' << publicBytes
                  << ',' << privateBytes << '\n';
        }
    }
    void trace_key(SDL_Scancode k) {
        trace_action(k == SDL_SCANCODE_F7);
    }

    enum class Request { none, host, join, discord, leave, copy };
    Request request{};
    bool downtown{}, edenPlaylist{}, locked{};
    std::optional<DominationMatch::Map> launchMap;
    int preview{-1}, submit{-1}, titanPoints{};
    LoadoutMenu loadout;
    birch::identity::ServerStatus downtownServer, edenServer;
    static constexpr auto vehicles = TitanClass::vehicles;
    int cancelTitan = int(vehicles.size());
    HarborTime launchTime{HarborTime::day};
    bool quit{}, startTraining{}, startRange{}, leaveRange{}, online{}, hosting{}, editingIp{},
        editingName{};
    birch::identity::ServerStatus server;
    std::string pilotName{"Pilot"}, draft;
    std::string address;
    void feedback(std::string text) {
        message = std::move(text);
    }
    int card_focus() const {
        return focus;
    }
    void open_start() {
        starting = true;
        startFocus = 0;
        open(Screen::pause);
    }
    bool at_start() const {
        return starting && !online && page == Screen::pause;
    }
    bool start_backdrop() const {
        return starting && !online && panel();
    }
    bool panel() const {
        return page == Screen::loadout || page == Screen::titan || page == Screen::pause ||
               page == Screen::lobby || page == Screen::settings || page == Screen::timeOfDay;
    }
    int row_count() const {
        if (page == Screen::titan)
            return cancelTitan + 1;
        if (page == Screen::timeOfDay)
            return downtown ? int(mapLabels.size()) : int(timeLabels.size()) - !shared_host_menu();
        if (page == Screen::lobby)
            return static_cast<int>(lobbyLabels.size());
        if (at_start())
            return static_cast<int>(StartMenu::rows.size());
        return online ? static_cast<int>(onlineLabels.size()) - (hosting ? 0 : 1)
                      : static_cast<int>(pauseRows.size());
    }
    void open(Screen screen) {
        if (at_start() && screen != Screen::pause)
            startFocus = focus;
        // An online session can return to the title without ever starting a solo run.
        if (!online && screen == Screen::play)
            starting = false;
        page = screen;
        focus = at_start() ? startFocus : 0;
        editor = {};
        bindings.active = false;
        message.clear();
    }
    void edit_loadout(const DominationMatch &match) {
        preview = -1;
        loadout = {};
        loadout.draft = submit < 0 ? match.roster[match.local].next : Loadout::unpack(submit);
        open(Screen::loadout);
    }
    static int card_hit(const birch::Renderer &r, Vec3 pixel, int n) {
        float scale = std::min(float(r.width()) / 1080.F, float(r.height()) / 640.F);
        float y = (float(r.height()) / scale - 290.F) * .5F;
        float dx = pixel.x / scale - 27, dy = pixel.y / scale - y;
        float step = (float(r.width()) / scale - 54 + 8) / n;
        return dx >= 0 && dx < step * n && std::fmod(dx, step) < step - 8 && dy >= 0 && dy < 282
                   ? int(dx / step)
                   : -1;
    }
    void event(const SDL_Event &e, birch::Renderer &r, stock::PreferencesStore &prefs,
               const DominationMatch &match) {
        if (page == Screen::loadout) {
            const auto action = loadout.event(e, r);
            if (action == LoadoutMenu::Action::confirm)
                submit = loadout.draft.packed();
            if (action != LoadoutMenu::Action::none)
                open(Screen::play);
            return;
        }
        bool key = e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat;
        bool click = e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button == SDL_BUTTON_LEFT;
        bool motion = e.type == SDL_EVENT_MOUSE_MOTION;
        auto k = key ? e.key.scancode : SDL_SCANCODE_UNKNOWN;
        bool enter = k == SDL_SCANCODE_RETURN || k == SDL_SCANCODE_KP_ENTER;
        if (page == Screen::settings) {
            settings_event(e, r, prefs);
            return;
        }
        if (page == Screen::pause && k == SDL_SCANCODE_K) {
            settings(r);
            editor.pages.reveal(stock::controlsRow);
            bindings.open();
            return;
        }
        auto menu = stock::menu_layout(r, row_count(), 45.F);
        Vec3 pixel{};
        if (click || motion)
            pixel = stock::drawable_pointer(r, motion ? e.motion.x : e.button.x,
                                            motion ? e.motion.y : e.button.y);
        if (editingName) {
            if (e.type == SDL_EVENT_TEXT_INPUT && e.text.text)
                for (char c : std::string_view(e.text.text))
                    if (birch::identity::player_name_char(c) &&
                        draft.size() < birch::identity::maxPlayerNameLength)
                        draft += c;
            if (k == SDL_SCANCODE_BACKSPACE && !draft.empty())
                draft.pop_back();
            if (k == SDL_SCANCODE_ESCAPE || enter) {
                if (enter && !birch::identity::valid_player_name(draft)) {
                    message = "Use 1-16 letters, numbers, single spaces, - or _.";
                    return;
                }
                if (enter) {
                    pilotName = draft;
                    focus = 0;
                }
                if (r.window())
                    SDL_StopTextInput(r.window());
                editingName = false;
                message.clear();
            }
            return;
        }
        if (editingIp) {
            if (e.type == SDL_EVENT_TEXT_INPUT && e.text.text)
                for (char c : std::string_view(e.text.text))
                    if (((c >= '0' && c <= '9') || c == '.') && address.size() < 15)
                        address += c;
            if (k == SDL_SCANCODE_BACKSPACE && !address.empty())
                address.pop_back();
            if (k == SDL_SCANCODE_ESCAPE || enter) {
                if (r.window())
                    SDL_StopTextInput(r.window());
                editingIp = false;
                if (enter && !address.empty())
                    choose_time();
                message.clear();
            }
            return;
        }
        if (k == SDL_SCANCODE_ESCAPE) {
            if (at_start())
                return;
            if (page == Screen::titan) {
                open(Screen::play);
                return;
            }
            if (page == Screen::timeOfDay)
                back_from_time();
            else
                open(page == Screen::pause ? Screen::play : Screen::pause);
            return;
        }
        const int total = row_count();
        if (page == Screen::titan) {
            if (k == SDL_SCANCODE_LEFT)
                k = SDL_SCANCODE_UP;
            if (k == SDL_SCANCODE_RIGHT)
                k = SDL_SCANCODE_DOWN;
            if (k >= SDL_SCANCODE_1 && k <= SDL_SCANCODE_9) {
                auto selected = Chassis(k - SDL_SCANCODE_1);
                if (selected == Chassis::pilot || (match.station() && is_aircraft(selected)))
                    return;
                focus = int(std::ranges::find(vehicles, selected) - vehicles.begin());
                enter = true;
            }
        }
        if (k == SDL_SCANCODE_UP || k == SDL_SCANCODE_DOWN || k == SDL_SCANCODE_TAB)
            focus =
                (focus + total +
                 ((k == SDL_SCANCODE_UP || (k == SDL_SCANCODE_TAB && (e.key.mod & SDL_KMOD_SHIFT)))
                      ? -1
                      : 1)) %
                total;
        if (click || motion) {
            int hit = page == Screen::titan ? card_hit(r, pixel, cancelTitan)
                      : at_start()          ? StartMenu(r).hit(pixel.x, pixel.y)
                                            : menu.hit(pixel.x, pixel.y);
            if (hit < 0)
                return;
            focus = hit;
        }
        if (page == Screen::titan) {
            if (enter || click) {
                if (focus != cancelTitan && (titanPoints < DominationMatch::cost ||
                                             (vehicles[focus] == Chassis::goliath && locked)))
                    return;
                preview = focus == cancelTitan ? -1 : int(vehicles[focus]);
                open(Screen::play);
            }
            return;
        }
        if (!click && !enter)
            return;
        if (page == Screen::timeOfDay) {
            if (downtown && focus < int(mapLabels.size()) - 1) {
                launchMap.reset();
                if (focus)
                    launchMap = static_cast<DominationMatch::Map>(focus - 1);
                request = Request::host;
            } else if (shared_host_menu() && focus == int(timeLabels.size()) - 2) {
                launchMap = DominationMatch::Map::heavenfall;
                downtown = true;
                request = Request::host;
            } else if (!downtown && focus < row_count() - 1) {
                launchMap =
                    focus >= 3 ? DominationMatch::Map::eden : DominationMatch::Map::downtown;
                launchTime = static_cast<HarborTime>(focus % 3);
                request = Request::host;
            }
            back_from_time();
            return;
        }
        if (page == Screen::lobby) {
            message.clear();
            edenPlaylist = focus == 7;
            downtown = focus == 5 || focus == 6 || edenPlaylist;
            if (focus == 6) {
                address = "127.0.0.1";
                choose_time();
            } else if (focus == 0 || focus == 5 || edenPlaylist) {
                const auto &state = edenPlaylist ? edenServer : downtown ? downtownServer : server;
                if (state.version_mismatch())
                    message = "Update the full game on itch.io before joining.";
                else if (state.state == birch::identity::ServerStatus::State::online &&
                         state.players == state.capacity)
                    message = "The server is full. Try again when a slot opens.";
                else
                    request = Request::discord;
            } else if (focus == 1) {
                editingName = true;
                draft.clear();
                if (r.window())
                    SDL_StartTextInput(r.window());
                message = "Type your pilot name. Enter saves and Esc cancels.";
            } else if (focus == 2)
                request = Request::join;
            else if (focus == 3) {
                address = "127.0.0.1";
                choose_time();
            } else if (focus == 4) {
                address.clear();
                editingIp = true;
                if (r.window())
                    SDL_StartTextInput(r.window());
                message = "Type this PC's LAN IPv4 address and press Enter.";
            } else
                open(Screen::pause);
        } else if (online) {
            if (focus == 0)
                open(Screen::play);
            else if (focus == 1)
                settings(r);
            else if (focus == 2 && downtown)
                edit_loadout(match);
            else if (focus == 2)
                open(Screen::deploy);
            else if (focus == 3)
                request = Request::leave;
            else if (focus == 4 && hosting)
                request = Request::copy;
            else
                quit = true;
        } else {
            const auto action =
                at_start() ? StartMenu::rows[focus].action : pauseRows[focus].action;
            switch (action) {
            case SoloAction::resume:
                open(Screen::play);
                break;
            case SoloAction::settings:
                settings(r);
                break;
            case SoloAction::gauntlet:
                startTraining = true;
                open(Screen::play);
                break;
            case SoloAction::onlineDomination:
                open(Screen::lobby);
                focus = 5;
                break;
            case SoloAction::multiplayer:
                open(Screen::lobby);
                break;
            case SoloAction::explore:
                edenPlaylist = downtown = false;
                address = "127.0.0.1";
                choose_time();
                break;
            case SoloAction::heavenfall:
                edenPlaylist = false;
                downtown = true;
                address = "127.0.0.1";
                launchMap = DominationMatch::Map::heavenfall;
                request = Request::host;
                break;
            case SoloAction::domination:
                edenPlaylist = false;
                downtown = true;
                address = "127.0.0.1";
                choose_time();
                break;
            case SoloAction::range:
                startRange = true;
                open(Screen::play);
                break;
            case SoloAction::quit:
                quit = true;
                break;
            }
        }
    }
    void draw(birch::DrawList &ui, birch::Renderer &r, const stock::WorldPreferences &p,
              const Game &game, const Prompts &keys) const {
        if (at_start()) {
            StartMenu(r).draw(ui, focus, message);
            return;
        }
        ui.text_style = birch::DrawList::TextStyle::nunito;
        if (page == Screen::loadout) {
            loadout.draw(ui, r, game, keys);
            return;
        }
        auto menu = stock::menu_layout(r, row_count(), 45.F);
        ui.rect(0, 0, static_cast<float>(r.width()), static_cast<float>(r.height()),
                {.04F, .06F, .08F, .63F});
        if (page == Screen::settings) {
            if (bindings.active)
                bindings.draw(ui, r);
            else
                stock::draw_settings(ui, r, "Bit Titans", {}, p.settings, editor, p.fov,
                                     trace.is_open(), markers, true, true, "Mouse buttons");
            return;
        }
        if (page == Screen::timeOfDay) {
            stock::menu_panel(ui, menu,
                              downtown             ? "Domination"
                              : shared_host_menu() ? "Host a game"
                                                   : "City Roam",
                              downtown             ? "Choose the first map"
                              : shared_host_menu() ? "City Roam or Team Deathmatch"
                                                   : "Choose a map and time of day");
            for (int i = 0; i < menu.rows; ++i) {
                const auto label = downtown             ? mapLabels[i]
                                   : i == menu.rows - 1 ? timeLabels.back()
                                                        : timeLabels[i];
                stock::menu_row(ui, menu, i, label, {}, !downtown && i % 3 == 2 ? "14 minutes" : "",
                                {}, focus == i);
            }
            return;
        }
        if (page == Screen::titan) {
            const bool ready = titanPoints == DominationMatch::cost;
            stock::menu_panel(ui, menu, ready ? "Titan ready" : "Titan",
                              std::to_string(titanPoints) + " / 20" +
                                  (ready ? "    /    Choose your deployment" : ""));
            for (int i = 0; i < cancelTitan; ++i)
                stock::menu_row(ui, menu, i, TitanClass{vehicles[i]}.kit().name, {},
                                !ready ? ""
                                : vehicles[i] == Chassis::goliath
                                    ? (locked ? "In service" : "Auto orbit")
                                : vehicles[i] == Chassis::aircraft ? "Air launch"
                                                                   : "Target drop",
                                {}, focus == i);
            stock::menu_row(ui, menu, cancelTitan, "Cancel", {}, "", {}, focus == cancelTitan);
            return;
        }
        const bool lobby = page == Screen::lobby;
        stock::menu_panel(ui, menu,
                          lobby    ? "Multiplayer"
                          : online ? (game.match().station() ? "Heavenfall"
                                      : edenPlaylist         ? "New Eden 24/7"
                                      : downtown             ? "Domination"
                                                             : "City Roam")
                                   : "Bit Titans",
                          lobby    ? "City Roam   /   5 players     -     Domination   /   12 vs 12"
                          : online ? "Multiplayer   /   The world keeps running"
                                   : BIRCH_HUD_VERSION);
        for (int i = 0; i < menu.rows; ++i) {
            auto label = lobby    ? lobbyLabels[i]
                         : online ? onlineLabels[!hosting && i == 4 ? 5 : i]
                                  : pauseRows[i].label;
            if (online && downtown && i == 2)
                label = "Edit loadout";
            if (online && hosting && i == 3)
                label = "End world for everyone";
            std::string v;
            if (!lobby && i == 1)
                v = "K   Key bindings";
            if (lobby && i == 0) {
                using State = birch::identity::ServerStatus::State;
                if (server.version_mismatch())
                    v = "Update required   " + server.version;
                else if (server.state == State::online)
                    v = server.map + "   " + std::to_string(server.players) + " / " + std::to_string(server.capacity) +
                        " online";
                else
                    v = server.state == State::checking ? "Checking..." : "Offline";
            }
            if (lobby && (i == 5 || i == 7)) {
                const auto &state = i == 7 ? edenServer : downtownServer;
                using State = birch::identity::ServerStatus::State;
                v = state.state == State::online
                        ? std::to_string(state.players) + " / " +
                              std::to_string(DominationMatch::seats) + " online"
                    : state.version_mismatch()   ? "Update required"
                    : state.state == State::checking ? "Checking..."
                                                     : "Offline";
            }
            if (lobby && i == 1)
                v = editingName ? draft + "_" : pilotName;
            if (lobby && editingIp && i == 4)
                v = address + "_";
            stock::menu_row(ui, menu, i, label, {}, v, {}, focus == i);
        }
        const std::string_view feedback = !message.empty() ? message
                                          : lobby          ? server.endpoint
                                                           : editor.message;
        if (!feedback.empty())
            stock::menu_text(ui, menu, 18, menu.header + menu.rows * menu.step + 4, feedback,
                             std::min(1.28F, (menu.width() - 36 * menu.scale) /
                                                 std::max(1.F, ui.text_width(std::string(feedback),
                                                                             menu.scale))),
                             stock::menuMuted);
    }
};
inline void apply_view_settings(Game &game, Sound &sound, const stock::WorldPreferences &p) {
    game.viewFov = p.fov;
    game.drawDistance = static_cast<float>(p.settings.renderDistance);
    game.haze = stock::hazeScale[p.settings.haze];
    game.cycleDay = p.settings.dayNight;
    sound.levels = p.settings.sound;
}
} // namespace bittitan
