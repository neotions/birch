#pragma once
#include "../../app/world_menu.hpp"
#include "game.hpp"
#include "sound.hpp"
namespace bittitan {
namespace stock = birch::app;
enum class Screen { play, pause, settings, deploy, lobby };
inline stock::WorldPreferences defaults() {
    stock::WorldPreferences p;
    p.settings.window = {1280, 720};
    p.fov = 73;
    p.settings.renderDistance = 520;
    p.settings.showFps = p.settings.showCoordinates = p.settings.showGameTime =
        p.settings.dayNight = false;
    p.settings.sound = {.master = .75F, .effects = .67F, .ambience = .35F};
    return p;
}
class PauseMenu {
    static constexpr int monitor = 20;
    static constexpr std::array rows{0,  2,  monitor, 3,  4,  5, 8,  9,  15,
                                     14, 10, 11,      12, 13, 1, 16, 17, 19};
    static constexpr std::array<std::string_view, 18> labels{"Back",
                                                             "Resolution",
                                                             "Display mode",
                                                             "Frame cap",
                                                             "Render distance",
                                                             "Field of view",
                                                             "Haze",
                                                             "Day/night cycle",
                                                             "Anti-aliasing",
                                                             "Invert vertical look",
                                                             "Master volume",
                                                             "Effects volume",
                                                             "Ambience",
                                                             "Audio output",
                                                             "Show FPS",
                                                             "Show coordinates",
                                                             "Show mission time",
                                                             "Reset preferences"};
    static constexpr std::array<std::string_view, 6> pauseLabels{"Resume current run",
                                                                 "Settings",
                                                                 "Sunspire assault",
                                                                 "Pilot\x27s Gauntlet",
                                                                 "Multiplayer   /   Cinder Basin",
                                                                 "Quit BitTitan"};
    static constexpr std::array<std::string_view, 6> onlineLabels{
        "Resume", "Settings", "Change deployment", "Leave world", "Copy invite", "Quit BitTitan"};
    static constexpr std::array<std::string_view, 4> lobbyLabels{
        "Join from clipboard", "Host on this PC", "Host on LAN", "Back"};
    static constexpr int count = static_cast<int>(rows.size());
    int focus{};
    stock::SettingEditor editor;
    std::string message;
    static bool desktop(SDL_Window *w) {
        return w && (SDL_GetWindowFlags(w) & SDL_WINDOW_FULLSCREEN) != 0;
    }
    static std::string percent(float v) {
        return std::to_string(std::lround(v * 100.F)) + "%";
    }
    std::string value(int id, const stock::WorldPreferences &p, const birch::Renderer &r) const {
        const auto &s = p.settings;
        switch (id) {
        case 2:
            return stock::size_label(s.window.width, s.window.height);
        case monitor:
            return desktop(r.window()) ? "Current monitor (borderless)" : "Windowed";
        case 3:
            return stock::rate_label(s.targets[s.target]);
        case 4:
            return std::to_string(s.renderDistance) + " m";
        case 5:
            return std::to_string(std::lround(p.fov)) + " deg";
        case 8:
            return std::string(stock::hazeNames[s.haze]);
        case 9:
            return s.dayNight ? "On" : "Off";
        case 15:
            return std::to_string(r.antialias_samples()) + "x active";
        case 14:
            return s.invertY ? "On" : "Off";
        case 10:
            return percent(s.sound.master);
        case 11:
            return percent(s.sound.effects);
        case 12:
            return percent(s.sound.ambience);
        case 13:
            return s.sound.mono ? "Mono" : "Stereo";
        case 1:
            return s.showFps ? "On" : "Off";
        case 16:
            return s.showCoordinates ? "On" : "Off";
        case 17:
            return s.showGameTime ? "On" : "Off";
        default:
            return {};
        }
    }
    void change(int id, birch::Renderer &r, stock::PreferencesStore &prefs) {
        auto &p = prefs.current;
        auto &s = p.settings;
        auto cycle = [](float &v) { v = v >= .999F ? 0.F : std::min(1.F, v + .25F); };
        if (stock::choices(id)) {
            editor.open_choice(id, r, s, p.fov);
            return;
        }
        switch (id) {
        case 0:
            open(Screen::pause);
            break;
        case monitor: {
            auto *w = r.window();
            if (!w) {
                message = "Display mode needs a desktop window";
                break;
            }
            if (!desktop(w) && !SDL_SetWindowFullscreenMode(w, nullptr)) {
                message = SDL_GetError();
                break;
            }
            if (!SDL_SetWindowFullscreen(w, !desktop(w)))
                message = SDL_GetError();
            break;
        }
        case 1:
            s.showFps = !s.showFps;
            break;
        case 9:
            s.dayNight = !s.dayNight;
            break;
        case 10:
            cycle(s.sound.master);
            break;
        case 11:
            cycle(s.sound.effects);
            break;
        case 12:
            cycle(s.sound.ambience);
            break;
        case 13:
            s.sound.mono = !s.sound.mono;
            break;
        case 14:
            s.invertY = !s.invertY;
            break;
        case 16:
            s.showCoordinates = !s.showCoordinates;
            break;
        case 17:
            s.showGameTime = !s.showGameTime;
            break;
        case 19:
            prefs.reset();
            if (r.window()) {
                SDL_SetWindowFullscreen(r.window(), false);
                SDL_SetWindowSize(r.window(), s.window.width, s.window.height);
            }
            break;
        }
    }

  public:
    Screen page{Screen::play};
    enum class Request { none, host, join, leave, copy };
    Request request{};
    bool quit{}, startTraining{}, online{}, hosting{}, editingIp{};
    std::string address;
    void feedback(std::string text) {
        message = std::move(text);
    }
    bool panel() const {
        return page == Screen::pause || page == Screen::lobby || page == Screen::settings;
    }
    int row_count() const {
        if (page == Screen::settings)
            return count;
        if (page == Screen::lobby)
            return static_cast<int>(lobbyLabels.size());
        return static_cast<int>(pauseLabels.size()) - (online && !hosting ? 1 : 0);
    }
    void open(Screen screen) {
        page = screen;
        focus = 0;
        editor = {};
        message.clear();
    }
    void event(const SDL_Event &e, birch::Renderer &r, stock::PreferencesStore &prefs) {
        bool key = e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat;
        bool click = e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button == SDL_BUTTON_LEFT;
        bool motion = e.type == SDL_EVENT_MOUSE_MOTION;
        auto k = key ? e.key.scancode : SDL_SCANCODE_UNKNOWN;
        bool enter = k == SDL_SCANCODE_RETURN || k == SDL_SCANCODE_KP_ENTER;
        auto &s = prefs.current.settings;
        auto &fov = prefs.current.fov;
        auto menu = stock::menu_layout(r, row_count(), page == Screen::settings ? 32.F : 45.F);
        Vec3 pixel{};
        if (click || motion)
            pixel = stock::drawable_pointer(r, motion ? e.motion.x : e.button.x,
                                            motion ? e.motion.y : e.button.y);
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
                    request = Request::host;
                message.clear();
            }
            return;
        }
        if (editor.field != stock::EditField::none) {
            if (e.type == SDL_EVENT_TEXT_INPUT && e.text.text && editor.input.size() < 20)
                editor.input += e.text.text;
            if (k == SDL_SCANCODE_ESCAPE)
                editor.finish(r.window());
            else if (k == SDL_SCANCODE_BACKSPACE && !editor.input.empty())
                editor.input.pop_back();
            else if (enter)
                editor.apply(r.window(), s, fov);
            return;
        }
        if (editor.dropdown.open()) {
            const int options = stock::choices(editor.dropdown.row);
            if (k == SDL_SCANCODE_ESCAPE) {
                editor.dropdown.cancel();
                return;
            }
            if (k == SDL_SCANCODE_HOME || k == SDL_SCANCODE_END)
                editor.dropdown.item = k == SDL_SCANCODE_HOME ? 0 : options - 1;
            if (k == SDL_SCANCODE_DOWN || k == SDL_SCANCODE_UP)
                editor.dropdown.move(k == SDL_SCANCODE_DOWN ? 1 : -1, options);
            if (click || motion) {
                int item = stock::DropdownLayout(menu, focus, options).hit(pixel.x, pixel.y);
                if (item >= 0)
                    editor.dropdown.item = item;
                else {
                    if (click)
                        editor.dropdown.cancel();
                    return;
                }
            }
            if (enter || click) {
                if (editor.dropdown.row == 2 && desktop(r.window()) &&
                    !SDL_SetWindowFullscreen(r.window(), false)) {
                    message = SDL_GetError();
                    return;
                }
                editor.pick(r.window(), s, fov);
            }
            return;
        }
        if (k == SDL_SCANCODE_ESCAPE) {
            open(page == Screen::pause ? Screen::play : Screen::pause);
            return;
        }
        const int total = row_count();
        if (k == SDL_SCANCODE_UP || k == SDL_SCANCODE_DOWN || k == SDL_SCANCODE_TAB)
            focus =
                (focus + total +
                 ((k == SDL_SCANCODE_UP || (k == SDL_SCANCODE_TAB && (e.key.mod & SDL_KMOD_SHIFT)))
                      ? -1
                      : 1)) %
                total;
        if (click || motion) {
            int hit = menu.hit(pixel.x, pixel.y);
            if (hit < 0)
                return;
            focus = hit;
        }
        if (!click && !enter)
            return;
        if (page == Screen::lobby) {
            if (focus == 0)
                request = Request::join;
            else if (focus == 1) {
                address = "127.0.0.1";
                request = Request::host;
            } else if (focus == 2) {
                address.clear();
                editingIp = true;
                if (r.window())
                    SDL_StartTextInput(r.window());
                message = "Type this PC's LAN IPv4 address and press Enter.";
            } else
                open(Screen::pause);
        } else if (page == Screen::settings)
            change(rows[focus], r, prefs);
        else if (focus == 0)
            open(Screen::play);
        else if (focus == 1)
            open(Screen::settings);
        else if (focus == 2)
            open(Screen::deploy);
        else if (online) {
            if (focus == 3)
                request = Request::leave;
            else if (focus == 4 && hosting)
                request = Request::copy;
            else
                quit = true;
        } else if (focus == 4)
            open(Screen::lobby);
        else if (focus == 3) {
            startTraining = true;
            open(Screen::play);
        } else
            quit = true;
    }
    void draw(birch::DrawList &ui, birch::Renderer &r, const stock::WorldPreferences &p) const {
        ui.text_style = birch::DrawList::TextStyle::nunito;
        const bool settings = page == Screen::settings;
        auto menu = stock::menu_layout(r, row_count(), settings ? 32.F : 45.F);
        ui.rect(0, 0, static_cast<float>(r.width()), static_cast<float>(r.height()),
                {.04F, .06F, .08F, .63F});
        const bool lobby = page == Screen::lobby;
        stock::menu_panel(ui, menu,
                          settings          ? "Settings"
                          : lobby || online ? "Cinder Basin"
                                            : "BitTitan",
                          settings ? "BitTitan"
                          : lobby  ? "Multiplayer   /   1-5 players   /   1.37 km square"
                          : online ? "Multiplayer   /   The world keeps running"
                                   : BIRCH_HUD_VERSION);
        for (int i = 0; i < menu.rows; ++i) {
            auto label = settings ? labels[i]
                         : lobby  ? lobbyLabels[i]
                         : online ? onlineLabels[!hosting && i == 4 ? 5 : i]
                                  : pauseLabels[i];
            if (online && hosting && !settings && i == 3)
                label = "End world for everyone";
            std::string v = settings ? value(rows[i], p, r) : "";
            if (lobby && editingIp && i == 2)
                v = address + "_";
            if (settings && focus == i && editor.field != stock::EditField::none)
                v = editor.input + "_";
            stock::menu_row(ui, menu, i, label, {}, v, {}, focus == i, false,
                            settings && stock::choices(rows[i]) > 0);
        }
        const std::string_view feedback = !message.empty() ? message : editor.message;
        if (!feedback.empty())
            stock::menu_text(ui, menu, 18, menu.header + menu.rows * menu.step + 4, feedback, 1.28F,
                             stock::menuMuted);
        if (editor.dropdown.open()) {
            const auto id = editor.dropdown.row, n = stock::choices(id);
            stock::DropdownLayout d(menu, focus, n);
            stock::menu_sheet(ui, d.x, d.y, d.width, d.height(), d.scale, true);
            for (int i = 0; i < n; ++i) {
                if (i == editor.dropdown.item)
                    ui.rect(d.x, d.rowTop(i), d.width, d.step, {.23F, .30F, .33F, .94F});
                ui.text(d.x + 8 * d.scale, d.rowTop(i) + 5 * d.scale, stock::choice_label(id, i),
                        1.62F * d.scale, stock::menuText);
            }
        }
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
