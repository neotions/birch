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
#include "presets.hpp"
#include <chrono>
#include <fstream>
#include <span>
namespace bittitan {
namespace stock = birch::app;
enum class Screen { play, pause, settings, deploy, lobby, mapPicker, loadout, titan, spawn, classes, career, queue };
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
    static constexpr std::array<PauseRow, 7> pauseRows{{
        {SoloAction::resume, "Resume"},
        {SoloAction::settings, "Settings"},
        {SoloAction::gauntlet, "Pilot's Gauntlet"},
        {SoloAction::multiplayer, "Multiplayer"},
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
    StartMenu::Wheel wheel;
    static constexpr std::array<std::string_view, 6> onlineLabels{
        "Resume", "Settings", "Change deployment", "Leave world", "Copy invite", "Quit Bit Titans"};
    static constexpr std::array<std::string_view, 7> lobbyLabels{
        "Domination", "Pilot name", "Join from clipboard", "Host on this PC", "Host on LAN",
        "24/7",       "Back"};
    static constexpr int featuredRow = 5;
    static constexpr std::array startingMaps{
        DominationMatch::Map::downtown, DominationMatch::Map::mountain, DominationMatch::Map::eden,
        DominationMatch::Map::fissure, DominationMatch::Map::olympus};
    static constexpr int mapRows = int(startingMaps.size()) + 2;
    bool actionFocus{};
    int lastMapRow{};
    void draw_map_picker(birch::DrawList &ui, const birch::Renderer &r, const Prompts &keys) const;
    void draw_pages(birch::DrawList &ui, const birch::Renderer &r, const Game &game,
                    const Prompts &keys) const;
    Screen hostOrigin{Screen::pause};
    int hostRow{};
    bool shared_host_menu() const {
        return hostOrigin == Screen::lobby;
    }
    void choose_map() {
        hostOrigin = page;
        hostRow = focus;
        open(Screen::mapPicker);
        focus = lastMapRow = 0;
    }
    void back_from_map() {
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
    enum class Exit { leave, title, quit };
    std::optional<Exit> pendingExit;
    bool exitSelected{};
    void ask_exit(Exit action) {
        pendingExit = action;
        exitSelected = false;
    }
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
            ask_exit(Exit::quit);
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
    Presets presets;
    int classSlot{};
    int classItem{-1};
    static int class_hit(const birch::Renderer &r, float x, float y);
    void draw_classes(birch::DrawList &ui, const birch::Renderer &r, const Game &game,
                      const Prompts &keys) const;
    int draftSlot{};
    bool renameClass{};
    std::string accountName;
    std::optional<ProfileAvatar> accountAvatar;
    std::string account_label() const {
        return accountName.empty()
                   ? "Guest"
                   : accountName + "   Lv. " + std::to_string(career_level(careerXP));
    }
    std::int64_t careerXP{}, aiUsed{};
    std::array<std::int64_t, pilotSlots> weaponXP{};
    std::string profileRequest;
    bool enteringAccount{}, loginPending{}, cancelLogin{}, aiHost{}, importGuest{};
    void sign_in(birch::Renderer &r) {
#ifdef _WIN32
        if (loginPending || enteringAccount)
            return;
        enteringAccount = true;
        draft = pilotName != "Pilot" && pilotName.find(' ') == std::string::npos ? pilotName : "";
        message.clear();
        if (r.window())
            SDL_StartTextInput(r.window());
#else
        feedback("Discord sign-in requires the Windows build.");
#endif
    }
    struct MapQueue {
        static constexpr int count = int(DominationMatch::rotation.size());
        static constexpr int play = count, back = count + 1;
        std::array<bool, count> enabled{true, true, true};
        Uint64 started{};
        static LobbyLayout::Tile box(int i) {
            if (i == play)
                return {480, 523, 266, 61};
            if (i == back)
                return {0, 620, 132, 40};
            return {254.F * i, 181, 238, 294};
        }
        static int hit(const StartMenu &layout, float x, float y) {
            for (int i = 0; i <= back; ++i)
                if (box(i).contains((x - layout.x) / layout.s, (y - layout.y) / layout.s))
                    return i;
            return -1;
        }
        bool all() const {
            return std::ranges::all_of(enabled, [](bool on) { return on; });
        }
    } queue;
    void draw_queue(birch::DrawList &ui, const birch::Renderer &r,
                    std::string_view status = {}) const;
    std::optional<bool> joinAfterLogin;
    void join_public(birch::Renderer &r, bool curated) {
        const auto &state = curated ? featuredServer : downtownServer;
        message.clear();
        if (state.version_mismatch())
            feedback("Update the full game on itch.io before joining.");
        else if (state.state == birch::identity::ServerStatus::State::online &&
                 state.players >= state.capacity)
            feedback("The server is full. Try again when a slot opens.");
        else if (accountName.empty()) {
            sign_in(r);
            if (enteringAccount)
                joinAfterLogin = curated;
        } else {
            featured = curated;
            downtown = true;
            aiHost = false;
            if (page == Screen::queue)
                queue.started = SDL_GetTicks();
            request = Request::discord;
        }
    }
    void resume_join(birch::Renderer &r) {
        if (!joinAfterLogin || enteringAccount || loginPending)
            return;
        const bool curated = *joinAfterLogin;
        joinAfterLogin.reset();
        if (!accountName.empty())
            join_public(r, curated);
    }
    void draw_login(birch::DrawList &ui, const birch::Renderer &r) const;
    std::array<Preset, 5> guestClasses{};
    int conflict() const {
        for (int i = 0; i < 5; ++i)
            if (presets.conflicts[i])
                return i;
        return -1;
    }
    KeyBindings bindings;
    unsigned publicBytes{}, privateBytes{};
    Screen page{Screen::play};
    void update(birch::Renderer &r, stock::WorldSettings &s, const Game &g, double elapsed) {
        if (at_start())
            wheel.update(elapsed);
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
    bool confirming_exit() const {
        return pendingExit.has_value();
    }
    void ask_leave() {
        ask_exit(Exit::leave);
    }
    void exit_event(const SDL_Event &e, const birch::Renderer &r);
    void draw_exit(birch::DrawList &ui, const birch::Renderer &r, bool lobby, bool pad) const;
    bool downtown{}, featured{}, locked{};
    std::optional<DominationMatch::Map> launchMap;
    int preview{-1}, submit{-1}, titanPoints{};
    int spawnChoice{-1};
    bool switchTeam{};
    void spawn_event(const SDL_Event &event, birch::Renderer &r, const Game &game);
    birch::ShadowCasterRange spawn_view(birch::CameraView &camera, birch::DrawList &scene,
                                       birch::DrawList &alpha, birch::DrawList &ui,
                                       birch::DrawList &gun, const birch::Renderer &r,
                                       const Game &game, float subTick = 0) const;
    int grenadeSlot{Loadout::fragSlot};
    bool rangePractice{}, cyclePractice{};
    bool practice_row(int index) const {
        return rangePractice && !online && page == Screen::pause && !at_start() &&
               index == row_count() - 3;
    }
    bool grenade_row(int index) const {
        return page == Screen::pause && !at_start() && !(online && downtown) &&
               index == row_count() - 2;
    }
    LoadoutMenu loadout;
    birch::identity::ServerStatus downtownServer, featuredServer;
    static constexpr auto vehicles = TitanClass::vehicles;
    int cancelTitan = int(vehicles.size());
    bool quit{}, startTraining{}, startRange{}, leaveRange{}, online{}, hosting{}, editingIp{},
        editingName{};
    bool startOlympus{}, inOlympus{}, startCampaign{};
    DominationMatch::Map featured_map() const {
        for (auto map : startingMaps)
            if (DominationMatch::map_name(map) == featuredServer.map)
                return map;
        return DominationMatch::Map::olympus;
    }
    std::string featured_name() const {
        return std::string(DominationMatch::map_name(featured_map())) + " 24/7";
    }
    std::string pilotName{"Pilot"}, draft;
    std::string address;
    void feedback(std::string text) {
        message = std::move(text);
    }
    const StartMenu::Wheel &start_wheel() const { return wheel; }
    int card_focus() const {
        return focus;
    }
    void open_start() {
        starting = true;
        startFocus = 0;
        wheel = {};
        open(Screen::pause);
    }
    bool at_start() const {
        return starting && !online && page == Screen::pause;
    }
    bool start_backdrop() const {
        return starting && !online && panel();
    }
    bool panel() const {
        return confirming_exit() || (page != Screen::play && page != Screen::deploy);
    }
    int row_count() const {
        if (page == Screen::titan)
            return cancelTitan + 1;
        if (page == Screen::mapPicker)
            return mapRows + int(shared_host_menu());
        if (page == Screen::lobby)
            return static_cast<int>(lobbyLabels.size());
        if (at_start())
            return static_cast<int>(StartMenu::rows.size());
        return online ? static_cast<int>(onlineLabels.size()) + int(hosting)
                      : static_cast<int>(solo_rows().size()) + 1;
    }
    void open(Screen screen) {
        pendingExit.reset();
        classItem = -1;
        spawnChoice = -1;
        switchTeam = false;
        if (at_start() && screen != Screen::pause) {
            startFocus = focus;
            wheel.fade = 1;
        }
        // An online session can return to the title without ever starting a solo run.
        if (!online && screen == Screen::play)
            starting = false;
        actionFocus = false;
        page = screen;
        focus = at_start() ? startFocus : starting && screen == Screen::lobby ? 2 : 0;
        editor = {};
        bindings.active = false;
        message.clear();
    }
    void edit_loadout(const DominationMatch &match) {
        preview = -1;
        loadout = {};
        loadout.draft = submit < 0 ? match.roster[match.local].next : Loadout::unpack(submit);
        classSlot = presets.selected;
        if (!match.roster[match.local].ready && submit < 0 && presets.db)
            loadout.draft = presets.slots[classSlot].kit;
        loadout.className = presets.slots[classSlot].name;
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
        if (confirming_exit()) {
            exit_event(e, r);
            return;
        }
        if (page == Screen::loadout) {
            const auto action = loadout.event(e, r);
            if (action == LoadoutMenu::Action::classes) {
                draftSlot = classSlot;
                open(Screen::classes);
                focus = classSlot;
                return;
            }
            if (action == LoadoutMenu::Action::confirm) {
                auto &slot = presets.slots[classSlot];
                slot.dirty |= slot.kit.packed() != loadout.draft.packed();
                slot.kit = loadout.draft;
                presets.selected = classSlot;
                if (!loadout.titleEdit)
                    submit = loadout.draft.packed();
            }
            if (action != LoadoutMenu::Action::none) {
                open(loadout.titleEdit ? Screen::classes : Screen::play);
                if (loadout.titleEdit)
                    focus = classSlot;
                if (action == LoadoutMenu::Action::confirm && !presets.persist())
                    feedback("Class could not be saved locally");
            }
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
        if (enteringAccount || loginPending) {
            if (click) {
                const auto pt = stock::drawable_pointer(r, e.button.x, e.button.y);
                const StartMenu layout(r, wheel);
                float x = (pt.x - layout.x) / layout.s, y = (pt.y - layout.y) / layout.s;
                enter = LobbyLayout::confirmLogin.contains(x, y);
                if (LobbyLayout::cancelLogin.contains(x, y))
                    k = SDL_SCANCODE_ESCAPE;
            }
            if (k == SDL_SCANCODE_ESCAPE) {
                if (enteringAccount && r.window())
                    SDL_StopTextInput(r.window());
                if (loginPending) {
                    profileRequest.clear();
                    cancelLogin = true;
                }
                enteringAccount = loginPending = false;
                joinAfterLogin.reset();
                message.clear();
                return;
            }
            if (loginPending)
                return;
            if (e.type == SDL_EVENT_TEXT_INPUT && e.text.text)
                for (char c : std::string_view(e.text.text))
                    if (draft.size() < 16 && c != ' ' && birch::identity::player_name_char(c))
                        draft += c;
            if (k == SDL_SCANCODE_BACKSPACE && !draft.empty())
                draft.pop_back();
            if (enter) {
                if (draft.size() < 3 || !birch::identity::valid_player_name(draft)) {
                    message = "Enter a valid name with 3 to 16 characters.";
                    return;
                }
                profileRequest = "LOGIN " + draft;
                message = "Connecting to Discord...";
                enteringAccount = false;
                loginPending = true;
                if (r.window())
                    SDL_StopTextInput(r.window());
            }
            return;
        }
        if (page == Screen::queue) {
            if (click || motion) {
                const auto pt = stock::drawable_pointer(r, motion ? e.motion.x : e.button.x,
                                                        motion ? e.motion.y : e.button.y);
                const int hit = MapQueue::hit(StartMenu(r, wheel), pt.x, pt.y);
                if (hit < 0)
                    return;
                focus = hit;
            }
            if (k == SDL_SCANCODE_ESCAPE || ((click || enter) && focus == MapQueue::back)) {
                open(Screen::pause);
                return;
            }
            if (k == SDL_SCANCODE_LEFT || k == SDL_SCANCODE_RIGHT || k == SDL_SCANCODE_TAB ||
                e.type == SDL_EVENT_MOUSE_WHEEL) {
                const bool prev =
                    k == SDL_SCANCODE_LEFT ||
                    (k == SDL_SCANCODE_TAB && (e.key.mod & SDL_KMOD_SHIFT)) ||
                    (e.type == SDL_EVENT_MOUSE_WHEEL &&
                     (e.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? e.wheel.y < 0 : e.wheel.y > 0));
                const int n = k != SDL_SCANCODE_TAB && focus < MapQueue::count ? MapQueue::count
                                                                               : MapQueue::back + 1;
                focus = (focus + n + (prev ? -1 : 1)) % n;
            }
            if (k == SDL_SCANCODE_UP)
                focus = focus == MapQueue::back ? MapQueue::play : 0;
            if (k == SDL_SCANCODE_DOWN)
                focus = focus < MapQueue::count ? MapQueue::play : MapQueue::back;
            if (enter || click || k == SDL_SCANCODE_SPACE) {
                message.clear();
                if (focus < MapQueue::count) {
                    auto &on = queue.enabled[focus];
                    if (on && std::ranges::count(queue.enabled, true) == 1)
                        feedback("Keep at least one map selected.");
                    else
                        on = !on;
                } else if (focus == MapQueue::play) {
                    if (queue.all())
                        join_public(r, false);
                    else
                        queue.enabled.fill(true);
                }
            }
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
        if (page == Screen::classes || page == Screen::career) {
            bool classes = page == Screen::classes;
            int count = classes ? 7 : 2;
            MenuSheet sheet(r, count);
            if (renameClass) {
                if (click && class_hit(r, pixel.x, pixel.y) == 7)
                    enter = true;
                if (e.type == SDL_EVENT_TEXT_INPUT && e.text.text)
                    for (char c : std::string_view(e.text.text))
                        if (draft.size() < 16 && birch::identity::player_name_char(c))
                            draft += c;
                if (k == SDL_SCANCODE_BACKSPACE && !draft.empty())
                    draft.pop_back();
                if (enter || k == SDL_SCANCODE_ESCAPE) {
                    if (enter && !birch::identity::valid_player_name(draft)) {
                        message = "Choose a valid class name.";
                        return;
                    }
                    message.clear();
                    if (enter) {
                        auto &slot = presets.slots[classSlot];
                        slot.name = draft;
                        slot.dirty = true;
                        if (!presets.persist())
                            feedback("Class could not be saved locally");
                    }
                    if (r.window())
                        SDL_StopTextInput(r.window());
                    renameClass = false;
                    focus = classSlot;
                }
                return;
            }
            if (classes && e.type == SDL_EVENT_MOUSE_WHEEL && e.wheel.y != 0) {
                const bool up = e.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? e.wheel.y < 0
                                                                           : e.wheel.y > 0;
                focus = classSlot = (classSlot + (up ? 4 : 1)) % 5;
                classItem = -1;
                return;
            }
            if (classes && (motion || click || key))
                classItem = -1;
            if (k == SDL_SCANCODE_DOWN || k == SDL_SCANCODE_TAB || k == SDL_SCANCODE_UP)
                focus = (focus + count + (k == SDL_SCANCODE_UP ? -1 : 1)) % count;
            if (click || motion) {
                int hit = classes ? class_hit(r, pixel.x, pixel.y) : sheet.hit(pixel.x, pixel.y);
                if (classes && hit >= 7) {
                    focus = classSlot;
                    classItem = hit - 8;
                } else if (hit >= 0)
                    focus = hit;
                else if (classes || !sheet.action_hit(pixel.x, pixel.y))
                    return;
            }
            if (classes && focus < 5)
                classSlot = focus;
            if (!classes && (importGuest || conflict() >= 0) && (enter || click)) {
                if (importGuest) {
                    if (focus == 0)
                        for (int i = 0; i < 5; ++i) {
                            if (!guestClasses[i].dirty)
                                continue;
                            auto remote = presets.slots[i];
                            presets.slots[i] = guestClasses[i];
                            if (remote.revision)
                                presets.conflicts[i] = remote;
                        }
                    importGuest = false;
                } else {
                    int i = conflict();
                    auto remote = *presets.conflicts[i];
                    if (focus == 0)
                        presets.slots[i].revision = remote.revision;
                    else
                        presets.slots[i] = remote;
                    presets.conflicts[i].reset();
                }
                presets.persist();
                focus = 0;
                return;
            }
            if (k == SDL_SCANCODE_ESCAPE || ((click || enter) && focus == count - 1)) {
                open(online ? Screen::loadout : Screen::pause);
                classSlot = online ? draftSlot : presets.selected;
                return;
            }
            if (!(enter || click))
                return;
            if (!classes) {
                if (!accountName.empty())
                    profileRequest = "LOGOUT";
                else
                    sign_in(r);
                return;
            }
            if (focus == 5) {
                renameClass = true;
                draft.clear();
                if (r.window())
                    SDL_StartTextInput(r.window());
                return;
            }
            loadout = {};
            loadout.titleEdit = !online;
            loadout.tab = loadout.focus = std::max(0, classItem);
            loadout.className = presets.slots[classSlot].name;
            loadout.draft = presets.slots[classSlot].kit;
            open(Screen::loadout);
            return;
        }
        if (click && (editingName || editingIp)) {
            const int hit = LobbyLayout::hit(StartMenu(r, wheel), pixel.x, pixel.y, starting);
            enter = hit == 7;
            if (hit == 6)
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
                    focus = starting ? 2 : 0;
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
                    choose_map();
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
            if (page == Screen::mapPicker)
                back_from_map();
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
                if (selected == Chassis::pilot || (match.ground_only() && is_aircraft(selected)))
                    return;
                focus = int(std::ranges::find(vehicles, selected) - vehicles.begin());
                enter = true;
            }
        }
        if (at_start() && e.type == SDL_EVENT_MOUSE_WHEEL) {
            const float sign = e.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -1.F : 1.F;
            focus = wheel.scroll(sign * e.wheel.x, -sign * e.wheel.y, focus);
            return;
        }
        if (page == Screen::lobby && (key || e.type == SDL_EVENT_MOUSE_WHEEL)) {
            if (e.type == SDL_EVENT_MOUSE_WHEEL) {
                const float sign = e.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -1.F : 1.F;
                if (std::abs(e.wheel.x) > std::abs(e.wheel.y))
                    k = sign * e.wheel.x > 0 ? SDL_SCANCODE_RIGHT : SDL_SCANCODE_LEFT;
                else if (e.wheel.y)
                    k = sign * e.wheel.y > 0 ? SDL_SCANCODE_UP : SDL_SCANCODE_DOWN;
            }
            const int next = LobbyLayout::navigate(focus, k, key && (e.key.mod & SDL_KMOD_SHIFT), starting);
            if (next != focus) {
                actionFocus = false;
                message.clear();
                focus = next;
            }
        } else if (at_start() && key) {
            const int next = StartMenu::navigate(focus, k, (e.key.mod & SDL_KMOD_SHIFT) != 0);
            if (next != focus)
                wheel.select(next);
            focus = next;
        } else if (k == SDL_SCANCODE_UP || k == SDL_SCANCODE_DOWN || k == SDL_SCANCODE_TAB) {
            const bool previous =
                k == SDL_SCANCODE_UP || (k == SDL_SCANCODE_TAB && (e.key.mod & SDL_KMOD_SHIFT));
            focus = (focus + total + (previous ? -1 : 1)) % total;
            actionFocus = false;
            message.clear();
        }
        if (!at_start() && page != Screen::titan && page != Screen::lobby &&
            (k == SDL_SCANCODE_LEFT || k == SDL_SCANCODE_RIGHT))
            actionFocus = k == SDL_SCANCODE_RIGHT;
        if (page == Screen::lobby && (click || motion)) {
            const int hit = LobbyLayout::hit(StartMenu(r, wheel), pixel.x, pixel.y, starting);
            if (hit < 0)
                return;
            actionFocus = hit == 7;
            if (!actionFocus && hit != focus) {
                focus = hit;
                message.clear();
            }
        } else if (click || motion) {
            const MenuSheet sheet(r, total);
            const bool picker = page == Screen::mapPicker;
            const MapPickerLayout layout(r, total);
            const bool onAction =
                picker ? layout.action_hit(pixel.x, pixel.y) : sheet.action_hit(pixel.x, pixel.y);
            if (!at_start() && page != Screen::titan && onAction) {
                actionFocus = true;
            } else {
                const int hit = page == Screen::titan ? card_hit(r, pixel, cancelTitan)
                                : at_start()          ? StartMenu(r, wheel).hit(pixel.x, pixel.y)
                                : picker              ? layout.hit(pixel.x, pixel.y)
                                                      : sheet.hit(pixel.x, pixel.y);
                if (hit < 0)
                    return;
                if (hit != focus)
                    message.clear();
                actionFocus = false;
                focus = hit;
                if (at_start() && !StartMenu::rows[hit].group.empty()) {
                    wheel.preview_item(hit);
                    if (click)
                        wheel.select(hit);
                }
            }
        }
        if (page == Screen::mapPicker) {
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
        if (page == Screen::mapPicker) {
            if (focus < row_count() - 1) {
                launchMap.reset();
                if (focus == mapRows - 1)
                    launchMap = DominationMatch::Map::heavenfall;
                else if (focus)
                    launchMap = startingMaps[focus - 1];
                aiHost=!shared_host_menu();
                request = Request::host;
            }
            back_from_map();
            return;
        }
        if (page == Screen::lobby) {
            message.clear();
            if (focus == 0 || focus == featuredRow) {
                join_public(r, focus == featuredRow);
                return;
            }
            featured = false;
            downtown = true;
            if (focus == 1) {
                editingName = true;
                draft.clear();
                if (r.window())
                    SDL_StartTextInput(r.window());
                message = "Type your pilot name. Enter saves and Esc cancels.";
            } else if (focus == 2)
                request = Request::join;
            else if (focus == 3) {
                address = "127.0.0.1";
                choose_map();
            } else if (focus == 4) {
                address.clear();
                editingIp = true;
                if (r.window())
                    SDL_StartTextInput(r.window());
                message = "Type this PC's LAN IPv4 address and press Enter.";
            } else
                open(Screen::pause);
        } else if (practice_row(focus)) {
            cyclePractice = true;
        } else if (grenade_row(focus)) {
            grenadeSlot = (grenadeSlot + 1) % int(Loadout::ordnanceSlots.size());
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
                ask_leave();
            else if (focus == 4 + int(downtown) && hosting)
                request = Request::copy;
            else
                ask_exit(Exit::quit);
        } else {
            const auto action = at_start()
                                    ? StartMenu::rows[focus].action
                                    : solo_rows()[focus - int(focus == row_count() - 1)].action;
            switch (action) {
            case SoloAction::home:
                focus = wheel.preview;
                wheel.select(focus);
                break;
            case SoloAction::signIn:
                if (accountName.empty())
                    sign_in(r);
                else
                    open(Screen::career);
                break;
            case SoloAction::level:
                open(Screen::career);
                break;
            case SoloAction::classes:
                open(Screen::classes);
                focus = classSlot = presets.selected;
                break;
            case SoloAction::resume:
                open(Screen::play);
                break;
            case SoloAction::settings:
                settings(r);
                break;
            case SoloAction::campaign:
                startOlympus = startCampaign = true;
                open(Screen::play);
                break;
            case SoloAction::gauntlet:
                startTraining = true;
                open(Screen::play);
                break;
            case SoloAction::onlineDomination:
                open(Screen::queue);
                focus = MapQueue::play;
                break;
            case SoloAction::featured:
                join_public(r, true);
                break;
            case SoloAction::multiplayer:
                open(Screen::lobby);
                break;
            case SoloAction::heavenfall:
                aiHost = true;
                featured = false;
                downtown = true;
                address = "127.0.0.1";
                launchMap = DominationMatch::Map::heavenfall;
                request = Request::host;
                break;
            case SoloAction::domination:
                featured = false;
                downtown = true;
                address = "127.0.0.1";
                choose_map();
                break;
            case SoloAction::range:
                startRange = true;
                open(Screen::play);
                break;
            case SoloAction::title:
                ask_exit(Exit::title);
                break;
            case SoloAction::quit:
                if (at_start())
                    quit = true;
                else
                    ask_exit(Exit::quit);
                break;
            }
        }
    }
    void draw(birch::DrawList &ui, birch::Renderer &r, const stock::WorldPreferences &p,
              const Game &game, const Prompts &keys) const {
        if (confirming_exit()) {
            draw_exit(ui, r, in_round_panel(game), keys.pad);
            return;
        }
        if (enteringAccount || loginPending) {
            draw_login(ui, r);
            return;
        }
        if (page == Screen::queue) {
            draw_queue(ui,r);
            return;
        }
        if (at_start()) {
            StartMenu(r, wheel).draw(ui, focus, message, DominationMatch::map_name(featured_map()),
                                     accountName, accountAvatar);
            return;
        }
        ui.text_style = birch::DrawList::TextStyle::nunito;
        if (starting && (page == Screen::classes || page == Screen::loadout)) {
            ui.backdrop = wheel.artwork(DominationMatch::map_name(featured_map()));
            ui.blurRegions.push_back({0, 0, float(r.width()), float(r.height()), 0});
        }
        if (page == Screen::loadout) {
            loadout.draw(ui, r, game, keys, loadout.titleEdit ? &presets.slots[classSlot].kit : nullptr);
            return;
        }
        if (page == Screen::classes) {
            draw_classes(ui, r, game, keys);
            return;
        }
        if (page == Screen::career) {
            ui.rect(0, 0, float(r.width()), float(r.height()), {.02F, .03F, .05F, .65F});
            MenuSheet sheet(r, 2);
            sheet.begin(ui, "Level", account_label(), "");
            int slot = conflict();
            const auto first = importGuest           ? "Import guest classes"
                               : slot >= 0           ? "Keep local"
                               : accountName.empty() ? "Sign In"
                                                     : "Sign Out";
            const auto second = importGuest ? "Skip import"
                                : slot >= 0 ? "Use account"
                                            : "Back";
            sheet.row(ui, 0, first, "", focus == 0, focus == 0);
            sheet.row(ui, 1, second, "", focus == 1, focus == 1);
            auto line = [&](float y, std::string text) {
                sheet.text(ui, 22, y, text, 1.9F, stock::menuText, 418);
            };
            if (importGuest)
                line(92, "Import the classes you edited as a guest?");
            else if (slot >= 0) {
                line(92, "Class " + std::to_string(slot + 1) + " changed on both devices");
                line(148, "Local     " + presets.slots[slot].name);
                line(192, "Account     " + presets.conflicts[slot]->name);
            } else if (accountName.empty())
                line(92, "Sign in to earn player and weapon XP.");
            else {
                int level = career_level(careerXP);
                line(92, "Level " + std::to_string(level) + "   /   55");
                line(140, std::to_string(careerXP) + " lifetime XP");
                float progress = 1;
                if (level < 55) {
                    line(185,
                         std::to_string(threshold(level + 1) - careerXP) + " XP to next level");
                    progress = float(careerXP - threshold(level)) /
                               float(threshold(level + 1) - threshold(level));
                }
                sheet.box(ui, 22, 230, 418, 7, stock::menuMuted);
                sheet.box(ui, 22, 230, 418 * progress, 7, stock::menuAccent);
                line(288, "Play vs AI    " + std::to_string(aiUsed) + " / 3,000 XP");
                line(326, "Resets at midnight UTC");
            }
            sheet.footer(ui, message, focus ? second : first, false);
            return;
        }
        if (page == Screen::mapPicker) {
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
