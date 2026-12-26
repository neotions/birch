#pragma once
#include "../../app/world_menu.hpp"
#include "../shared/identity/party_protocol.hpp"
#include "bindings.hpp"
#include "birch/path.hpp"
#include "game.hpp"
#include "loadout.hpp"
#include "menu_sheet.hpp"
#include "sound.hpp"
#include "start_menu.hpp"
#include <chrono>
#include <fstream>
#include <span>
namespace bittitan {
namespace stock = birch::app;
enum class Screen { play, pause, settings, deploy, lobby, timeOfDay, loadout, titan, spawn };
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
        {SoloAction::resume, "Resume"},
        {SoloAction::settings, "Settings"},
        {SoloAction::gauntlet, "Pilot's Gauntlet"},
        {SoloAction::multiplayer, "Multiplayer"},
        {SoloAction::explore, "City Roam"},
        {SoloAction::domination, "Play vs AI"},
        {SoloAction::range, "Firing Range"},
        {SoloAction::quit, "Quit Bit Titans"},
    }};
    static constexpr std::array<PauseRow, 4> demoRows{{
        {SoloAction::resume, "Resume"},
        {SoloAction::settings, "Settings"},
        {SoloAction::title, "Return to title"},
        {SoloAction::quit, "Quit Bit Titans"},
    }};
    std::span<const PauseRow> solo_rows() const {
        return inOlympus ? std::span<const PauseRow>(demoRows) : pauseRows;
    }
    bool starting{};
    int startFocus{};
    static constexpr std::array<std::string_view, 6> onlineLabels{
        "Resume", "Settings", "Change deployment", "Leave world", "Copy invite", "Quit Bit Titans"};
    static constexpr std::array<std::string_view, 9> lobbyLabels{
        "City Roam",       "Pilot name",    "Join from clipboard",
        "Host on this PC", "Host on LAN",   "Domination",
        "Play vs AI",      "New Eden 24/7", "Back"};
    static constexpr std::array<std::string_view, 3> times{"Day", "Night", "Cycle"};
    static constexpr int hostRows = 2 * int(times.size()) + 2;
    static constexpr std::array startingMaps{
        DominationMatch::Map::downtown, DominationMatch::Map::mountain, DominationMatch::Map::eden,
        DominationMatch::Map::fissure};
    static constexpr int mapRows = int(startingMaps.size()) + 2;
    bool actionFocus{};
    int lastMapRow{};
    void draw_map_picker(birch::DrawList &ui, const birch::Renderer &r, const Prompts &keys) const;
    void draw_pages(birch::DrawList &ui, const birch::Renderer &r, const Game &game,
                    const Prompts &keys) const;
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
        lastMapRow=focus;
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
        editor.pages.lightingPreset = "Ultra (Experimental)";
        editor.pages.contactLabel = "Ultra contact AO";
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
    int spawnChoice{-1};
    bool switchTeam{};
    void spawn_event(const SDL_Event &event, birch::Renderer &r, const Game &game);
    birch::ShadowCasterRange spawn_view(birch::CameraView &camera, birch::DrawList &scene,
                                       birch::DrawList &alpha, birch::DrawList &ui,
                                       birch::DrawList &gun, const birch::Renderer &r,
                                       const Game &game, float subTick = 0) const;
    LoadoutMenu loadout;
    birch::identity::ServerStatus downtownServer, edenServer;
    static constexpr auto vehicles = TitanClass::vehicles;
    int cancelTitan = int(vehicles.size());
    HarborTime launchTime{HarborTime::day};
    bool quit{}, startTraining{}, startRange{}, leaveRange{}, online{}, hosting{}, editingIp{},
        editingName{};
    bool startOlympus{}, inOlympus{};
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
        if (page == Screen::spawn)
            return true;
        return page == Screen::loadout || page == Screen::titan || page == Screen::pause ||
               page == Screen::lobby || page == Screen::settings || page == Screen::timeOfDay;
    }
    int row_count() const {
        if (page == Screen::titan)
            return cancelTitan + 1;
        if (page == Screen::timeOfDay)
            return downtown ? mapRows : hostRows - !shared_host_menu();
        if (page == Screen::lobby)
            return static_cast<int>(lobbyLabels.size());
        if (at_start())
            return static_cast<int>(StartMenu::rows.size());
        return online ? static_cast<int>(onlineLabels.size()) - (hosting ? 0 : 1) + int(downtown)
                      : static_cast<int>(solo_rows().size());
    }
    void open(Screen screen) {
        spawnChoice = -1;
        switchTeam = false;
        if (at_start() && screen != Screen::pause)
            startFocus = focus;
        // An online session can return to the title without ever starting a solo run.
        if (!online && screen == Screen::play)
            starting = false;
        actionFocus = false;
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
        Vec3 pixel{};
        if (click || motion)
            pixel = stock::drawable_pointer(r, motion ? e.motion.x : e.button.x,
                                            motion ? e.motion.y : e.button.y);
        if (click && (editingName || editingIp)) {
            const MenuSheet sheet(r, row_count());
            enter = sheet.action_hit(pixel.x, pixel.y);
            if (sheet.hit(pixel.x, pixel.y) == row_count() - 1)
                k = SDL_SCANCODE_ESCAPE;
        }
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
        if (k == SDL_SCANCODE_UP || k == SDL_SCANCODE_DOWN || k == SDL_SCANCODE_TAB) {
            const bool previous =
                k == SDL_SCANCODE_UP || (k == SDL_SCANCODE_TAB && (e.key.mod & SDL_KMOD_SHIFT));
            focus = (focus + total + (previous ? -1 : 1)) % total;
            actionFocus = false;
            message.clear();
        }
        if (!at_start() && page != Screen::titan &&
            (k == SDL_SCANCODE_LEFT || k == SDL_SCANCODE_RIGHT))
            actionFocus = k == SDL_SCANCODE_RIGHT;
        if (click || motion) {
            const MenuSheet sheet(r, total);
            const bool picker = page == Screen::timeOfDay;
            const MapPickerLayout layout(r, total);
            const bool onAction =
                picker ? layout.action_hit(pixel.x, pixel.y) : sheet.action_hit(pixel.x, pixel.y);
            if (!at_start() && page != Screen::titan && onAction) {
                actionFocus = true;
            } else {
                const int hit = page == Screen::titan ? card_hit(r, pixel, cancelTitan)
                                : at_start()          ? StartMenu(r).hit(pixel.x, pixel.y)
                                : picker              ? layout.hit(pixel.x, pixel.y)
                                                      : sheet.hit(pixel.x, pixel.y);
                if (hit < 0)
                    return;
                if (hit != focus)
                    message.clear();
                actionFocus = false;
                focus = hit;
            }
        }
        if (page == Screen::timeOfDay) {
            if (actionFocus)
                focus = lastMapRow;
            if (focus != total - 1)
                lastMapRow = focus;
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
            if (downtown && focus < mapRows - 1) {
                launchMap.reset();
                if (focus)
                    launchMap = startingMaps[focus - 1];
                request = Request::host;
            } else if (shared_host_menu() && focus == hostRows - 2) {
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
            else if (downtown && focus == 3) {
                if (!match.live() || !match.roster[match.local].ready)
                    feedback("Choose a loadout before switching teams.");
                else if (!match.opposite_seat(match.local))
                    feedback("The other team is full.");
                else
                    switchTeam = true;
            } else if (focus == 3 + int(downtown))
                request = Request::leave;
            else if (focus == 4 + int(downtown) && hosting)
                request = Request::copy;
            else
                quit = true;
        } else {
            const auto action =
                at_start() ? StartMenu::rows[focus].action : solo_rows()[focus].action;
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
            case SoloAction::olympus:
                startOlympus = true;
                open(Screen::play);
                break;
            case SoloAction::title:
                open_start();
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
        if (page == Screen::timeOfDay) {
            draw_map_picker(ui, r, keys);
            return;
        }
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
        draw_pages(ui, r, game, keys);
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
