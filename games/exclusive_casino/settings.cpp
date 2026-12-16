#include "settings.hpp"
#include "birch/path.hpp"
#include <chrono>
#include <format>
#include <iostream>

namespace casino {
namespace {
bool bindable(SDL_Scancode k) {
    return (k >= SDL_SCANCODE_A && k <= SDL_SCANCODE_Z) || k == SDL_SCANCODE_SPACE ||
           k == SDL_SCANCODE_LCTRL || k == SDL_SCANCODE_LSHIFT || k == SDL_SCANCODE_LALT;
}
std::string game_time(unsigned tick) {
    const unsigned seconds = tick / 120;
    return std::format("Visit  {:02}:{:02}:{:02}", seconds / 3600, seconds / 60 % 60, seconds % 60);
}
} // namespace
app::WorldPreferences defaults() {
    app::WorldPreferences prefs;
    auto &s = prefs.settings;
    s.showCoordinates = s.showGameTime = s.showFps = s.dayNight = false;
    s.window = {1440, 900};
    s.haze = 3;
    prefs.fov = 64;
    return prefs;
}
std::filesystem::path preference_path() {
    char *path = SDL_GetPrefPath("Birch", "Exclusive Casino");
    if (!path) {
        std::cerr << "Cannot open preferences directory. " << SDL_GetError() << '\n';
        return {};
    }
    auto dir = birch::path_from_utf8(path);
    SDL_free(path);
    return dir / "preferences.sqlite";
}

Menu::Menu(app::PreferencesStore &prefs) : store(prefs), options(store.current.settings) {
    std::string_view data = store.current.keyBindings;
    Keys::Map map{};
    for (auto &key : map) {
        auto split = data.find(',');
        if (split == data.npos)
            return;
        int value = app::WorldSettings::number(data.substr(0, split));
        if (value <= 0 || value >= SDL_SCANCODE_COUNT ||
            !bindable(static_cast<SDL_Scancode>(value)))
            return;
        key = static_cast<SDL_Scancode>(value);
        data.remove_prefix(split + 1);
    }
    if (data.empty())
        keys.restore(map);
}
void Menu::bind(const birch::Renderer &renderer, const SDL_Event &event) {
    int n = static_cast<int>(keys.keys().size());
    if (event.type == SDL_EVENT_MOUSE_MOTION)
        mouse = true;
    if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && event.button.button == SDL_BUTTON_LEFT) {
        mouse = true;
        int hit = app::menu_hit(app::menu_layout(renderer, n + 1, 39), renderer, event.button.x,
                                event.button.y);
        if (hit < 0)
            return;
        row = hit;
        bindings = row < n;
        listening = bindings;
        message.clear();
        return;
    }
    if (event.type != SDL_EVENT_KEY_DOWN || event.key.repeat)
        return;
    mouse = false;
    auto key = event.key.scancode;
    message.clear();
    if (key == SDL_SCANCODE_ESCAPE) {
        if (listening)
            listening = false;
        else
            bindings = false;
    } else if (listening) {
        if (!bindable(key)) {
            message = "Use A-Z, Space, left Shift, left Ctrl or left Alt.";
            return;
        }
        keys.bind(row, key, true);
        listening = false;
        store.current.keyBindings.clear();
        for (auto k : keys.keys())
            store.current.keyBindings += std::to_string(static_cast<int>(k)) + ",";
    } else if (key == SDL_SCANCODE_UP)
        row = (row + n) % (n + 1);
    else if (key == SDL_SCANCODE_DOWN || key == SDL_SCANCODE_TAB)
        row = (row + 1) % (n + 1);
    else if (key == SDL_SCANCODE_RETURN || key == SDL_SCANCODE_KP_ENTER) {
        bindings = row < n;
        listening = bindings;
    } else if (key == SDL_SCANCODE_DELETE) {
        keys.reset();
        store.current.keyBindings.clear();
    }
}
void Menu::draw_bindings(const birch::Renderer &renderer, birch::DrawList &ui) const {
    const auto n = static_cast<int>(keys.keys().size());
    const auto layout = app::menu_layout(renderer, n + 1, 39);
    app::menu_panel(ui, layout, "Controls",
                    "1 / 2 / 3   Choose     Left / Right   Bet     F11   Fullscreen");
    const int hover = mouse && !listening ? app::menu_hover(layout, renderer) : -1;
    int selected = hover < 0 ? row : hover;
    for (int i = 0; i < n; ++i) {
        std::string_view label =
            listening && i == row ? "Press a key" : SDL_GetScancodeName(keys.keys()[i]);
        app::menu_row(ui, layout, i, keys.label(i), {}, label, {}, selected == i);
    }
    app::menu_row(ui, layout, n, "Back", "Esc", {}, {}, selected == n);
    const auto hint = listening ? "Used keys swap places. Esc cancels."
                                : "Enter to rebind    Del resets keys    Esc goes back";
    app::menu_text(ui, layout, 22, app::MenuLayout::header + layout.rows * layout.step + 7,
                   message.empty() ? hint : message, 1.42F, app::menuMuted);
}
void Menu::toggle_trace() {
    if (trace.is_open()) {
        trace.close();
        editor.message = trace ? "Trace saved beside preferences.sqlite" : "Could not save trace";
        return;
    }
    auto path = preference_path();
    if (path.empty()) {
        editor.message = "Cannot open trace directory";
        return;
    }
    auto id = std::chrono::system_clock::now().time_since_epoch().count();
    trace.open(path.parent_path() / ("casino-" + std::to_string(id) + ".csv"));
    if (!trace) {
        editor.message = "Cannot open trace file";
        return;
    }
    markers = 0;
    trace << "tick,ms,x_m,y_m,z_m,fov,marker\n";
}
void Menu::frame(unsigned tick, Vec3 pos, float ms) {
    ++frames;
    elapsed += ms;
    if (elapsed >= 500) {
        fps = static_cast<int>(frames * 1000.F / elapsed + .5F);
        frames = 0;
        elapsed = 0;
    }
    if (trace.is_open())
        trace << tick << ',' << ms << ',' << pos.x << ',' << pos.y << ',' << pos.z << ','
              << store.current.fov << ',' << markers << '\n';
}
void Menu::hud(Input &input, unsigned tick, Vec3 p) const {
    input.details = options.showHeldDetails;
    auto name = [&](SDL_Scancode k) { return std::string(SDL_GetScancodeName(keys.physical(k))); };
    input.interact = name(SDL_SCANCODE_E);
    input.sprint = name(SDL_SCANCODE_LSHIFT);
    input.movement =
        name(SDL_SCANCODE_W) + name(SDL_SCANCODE_A) + name(SDL_SCANCODE_S) + name(SDL_SCANCODE_D);
    input.stats.clear();
    if (options.showFps)
        input.stats += std::to_string(fps) + " FPS   ";
    if (options.showCoordinates)
        input.stats += std::format("XYZ  {:.1f}  {:.1f}  {:.1f}    ", p.x, p.y, p.z);
    if (options.showGameTime)
        input.stats += game_time(tick);
    if (input.muted)
        input.stats += "   MUTED";
}
Action Menu::handle(birch::Renderer &renderer, const SDL_Event &event) {
    if (event.type == SDL_EVENT_MOUSE_MOTION && !editor.dropdown.open()) {
        if (bindings)
            mouse = true;
        else
            editor.mouseNavigation = true;
        return Action::none;
    }
    if (event.type != SDL_EVENT_KEY_DOWN && event.type != SDL_EVENT_MOUSE_BUTTON_DOWN &&
        event.type != SDL_EVENT_MOUSE_WHEEL && event.type != SDL_EVENT_MOUSE_MOTION &&
        event.type != SDL_EVENT_TEXT_INPUT)
        return Action::none;
    auto before = store.current;
    if (bindings) {
        bind(renderer, event);
        if (before.keyBindings != store.current.keyBindings)
            store.persist_changes(before);
        return Action::none;
    }
    auto &fov = store.current.fov;
    const auto response = app::pause_input(editor, renderer, options, fov, event);
    if (response.returnToPicker)
        return Action::second;
    const auto code = response.action;
    auto found = std::ranges::find(app::settingKeys, code);
    if (found != app::settingKeys.end() &&
        app::choices(static_cast<int>(found - app::settingKeys.begin())) > 0) {
        editor.open_choice(static_cast<int>(found - app::settingKeys.begin()), renderer, options,
                           fov);
        return Action::none;
    }
    auto cycle = [](float &v) { v = v >= 1 ? 0.F : std::min(1.F, v + .25F); };
    switch (code) {
    case SDL_SCANCODE_ESCAPE:
        editor.pages.close_page();
        editor.pages.home = 0;
        return Action::back;
    case SDL_SCANCODE_F8:
        editor.returnChoice = 0;
        break;
    case SDL_SCANCODE_K:
        bindings = true;
        row = 0;
        message.clear();
        break;
    case SDL_SCANCODE_1:
        options.showFps = !options.showFps;
        break;
    case SDL_SCANCODE_8:
        cycle(options.sound.master);
        break;
    case SDL_SCANCODE_9:
        cycle(options.sound.effects);
        break;
    case SDL_SCANCODE_0:
        cycle(options.sound.ambience);
        break;
    case SDL_SCANCODE_F11:
        options.sound.mono = !options.sound.mono;
        break;
    case SDL_SCANCODE_I:
        options.invertY = !options.invertY;
        break;
    case SDL_SCANCODE_C:
        options.showCoordinates = !options.showCoordinates;
        break;
    case SDL_SCANCODE_T:
        options.showGameTime = !options.showGameTime;
        break;
    case SDL_SCANCODE_H:
        options.cavernWarriorLeftHanded = !options.cavernWarriorLeftHanded;
        break;
    case SDL_SCANCODE_V:
        options.showHeldDetails = !options.showHeldDetails;
        break;
    case SDL_SCANCODE_F6:
        toggle_trace();
        break;
    case SDL_SCANCODE_F7:
        if (trace.is_open())
            ++markers;
        else
            editor.message = "Start a trace before adding a marker.";
        break;
    case SDL_SCANCODE_DELETE:
        store.reset();
        keys.reset();
        if (renderer.window())
            SDL_SetWindowSize(renderer.window(), options.window.width, options.window.height);
        break;
    default:
        break;
    }
    if (before.settings.antialiasing != options.antialiasing) {
        try {
            renderer.set_antialiasing(options.antialiasing);
        } catch (const std::exception &err) {
            options.antialiasing = before.settings.antialiasing;
            editor.message = "Could not switch anti-aliasing";
            std::cerr << err.what() << '\n';
        }
    }
    if (event.type != SDL_EVENT_MOUSE_MOTION)
        store.persist_changes(before);
    if (!store.error().empty())
        editor.message = store.error();
    return Action::none;
}
void Menu::draw(birch::Renderer &renderer, birch::DrawList &ui, unsigned tick) {
    if (editor.trial && !editor.trial->remaining(SDL_GetTicks()))
        editor.finish_trial(renderer.window(), options, false);
    ui.text_style = birch::DrawList::TextStyle::modern;
    ui.rect(0, 0, static_cast<float>(renderer.width()), static_cast<float>(renderer.height()),
            {.01F, .01F, .055F, .58F});
    app::draw_status_hud(ui, static_cast<float>(renderer.width()), BIRCH_HUD_VERSION);
    if (bindings) {
        draw_bindings(renderer, ui);
        return;
    }
    app::draw_settings(ui, renderer, "Exclusive Casino", game_time(tick), options, editor,
                       store.current.fov, trace.is_open(), markers);
    // Keep the shared page layout and replace the world-specific rows with
    // their floor equivalents, using the same focus and hit test IDs.
    const auto &nav = editor.pages;
    if (!nav.settings || editor.returnChoice || editor.dropdown.open())
        return;
    auto menu =
        nav.layout(static_cast<float>(renderer.width()), static_cast<float>(renderer.height()));
    int hover = editor.mouseNavigation ? app::menu_hover(menu, renderer) : -1;
    int focus = hover >= 0 ? hover : nav.inPage ? nav.selected[nav.page] : -1;
    auto rowFor = [&](int id, std::string_view title, std::string_view key,
                      std::string_view value) {
        int i = nav.row_of(id);
        if (i >= 0)
            app::menu_row(ui, menu, i, title, key, value, {}, i == focus);
    };
    rowFor(app::controlsRow, "Key bindings", "K", {});
    rowFor(app::cavernHandednessRow, "Floor interaction", "H",
           options.cavernWarriorLeftHanded ? "Right click" : "Left click");
    rowFor(app::heldDetailsRow, "Interaction hints", "V", options.showHeldDetails ? "On" : "Off");
}
} // namespace casino
