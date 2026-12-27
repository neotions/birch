#include "arena.hpp"
#include "birch/ui_components.hpp"
#include "birch/weather.hpp"
#include "pause.hpp"
#include "round_view.hpp"
#include "visuals.hpp"
#include <charconv>

namespace bittitan {
namespace {
using Match = DominationMatch;
using Status = birch::identity::ServerStatus;
using Map = Match::Map;
using birch::DrawList;
using birch::ui::ui_neutral;

struct MapInfo {
    std::string_view terrain, landmarks;
};

MapInfo map_info(Map map) {
    switch (map) {
    case Map::downtown:
        return {"City streets and rooftops", "Subway, Sky-Park Station, Citadel"};
    case Map::mountain:
        return {"Desert, forest and mountain passes", "West Desert, Central Runway, North Summit"};
    case Map::eden:
        return {"A colony on Mars", "Iceworks, Garden, shuttle terminal"};
    case Map::fissure:
        return {"A glacial fjord with a 216 m drop", "Crown, Crosshead, Tide Dock"};
    case Map::olympus:
        return {"Olympus Mons, Mars", "Tank Farm, Launch Cradle, Railhead"};
    case Map::heavenfall:
        return {"Orbital transit station", "Aqueduct, gardens, train wreck"};
    }
    return {};
}

std::string server_status(const Status &server) {
    if (server.version_mismatch())
        return "Update required   " + server.version;
    if (server.state == Status::State::online)
        return std::to_string(server.players) + " / " + std::to_string(server.capacity) + " online";
    return server.state == Status::State::checking ? "Checking..." : "Offline";
}

std::string_view current_location(const Game &game) {
    if (game.mission().olympus())
        return "Olympus";
    if (game.mission().roam())
        return game.mission().eden() ? "New Eden" : "Downtown";
    if (game.firing_range())
        return "Firing Range";
    if (game.gauntlet())
        return "Pilot's Gauntlet";
    return {};
}
} // namespace

#include "spawn_picker.inc"

void PauseMenu::exit_event(const SDL_Event &e, const birch::Renderer &r) {
    const bool click = e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button == SDL_BUTTON_LEFT;
    if (click || e.type == SDL_EVENT_MOUSE_MOTION) {
        const auto layout = stock::menu_layout(r, 2, stock::dialogStep);
        const int hit = stock::menu_hit(layout, r, click ? e.button.x : e.motion.x,
                                        click ? e.button.y : e.motion.y);
        if (hit < 0 || (click && e.button.clicks > 1))
            return;
        exitSelected = hit == 1;
        if (!click)
            return;
    } else {
        if (e.type != SDL_EVENT_KEY_DOWN || e.key.repeat)
            return;
        const auto key = e.key.scancode;
        if (key == SDL_SCANCODE_ESCAPE)
            exitSelected = false;
        else if (key == SDL_SCANCODE_UP || key == SDL_SCANCODE_DOWN || key == SDL_SCANCODE_TAB) {
            exitSelected = !exitSelected;
            return;
        } else if (key != SDL_SCANCODE_RETURN && key != SDL_SCANCODE_KP_ENTER)
            return;
    }

    // Keep the underlying page, selection and draft intact when staying.
    const auto action = pendingExit;
    pendingExit.reset();
    if (!exitSelected)
        return;
    if (action == Exit::leave)
        request = Request::leave;
    else if (action == Exit::title)
        open_start();
    else if (action == Exit::quit)
        quit = true;
}

void PauseMenu::draw_exit(DrawList &ui, const birch::Renderer &r, bool lobby, bool pad) const {
    const auto action = pendingExit == Exit::quit    ? "Quit Bit Titans"
                        : pendingExit == Exit::title ? "Return to title"
                        : hosting                    ? "End session"
                        : lobby                      ? "Leave lobby"
                                                     : "Leave match";
    const auto detail = hosting    ? "This ends the session for everyone."
                        : online   ? "You'll disconnect from this session."
                        : starting ? "You'll return to the desktop."
                                   : "Your current run will end.";
    ui.text_style = DrawList::TextStyle::modern;
    ui.rect(0, 0, float(r.width()), float(r.height()), {.015F, .025F, .04F, .67F});
    const auto layout = stock::menu_layout(r, 2, stock::dialogStep);
    stock::menu_panel(ui, layout, std::string(action) + "?", detail);
    stock::menu_row(ui, layout, 0, "Stay", {}, pad ? "B" : "Esc", {}, !exitSelected);
    stock::menu_row(ui, layout, 1, action, {}, exitSelected ? (pad ? "A" : "Enter") : "", {},
                    exitSelected);
}

void PauseMenu::draw_map_picker(DrawList &ui, const birch::Renderer &r, const Prompts &keys) const {
    using namespace std::literals;
    const MapPickerLayout layout(r, row_count());
    const float s = layout.s, w = layout.width, h = layout.height;
    const int back = layout.count - 1;
    const int selected = lastMapRow;
    const bool random = selected == 0;
    const auto mapAt = [&](int i) {
        if (i == mapRows - 1)
            return Map::heavenfall;
        return i ? startingMaps[i - 1] : Match::rotation.front();
    };
    const auto choice = mapAt(selected);
    const auto mode = choice == Map::heavenfall ? "Team Deathmatch   /   8 vs 8"sv
                                                : "Domination   /   16 vs 16"sv;
    ui.text_style = DrawList::TextStyle::modern;
    ui.rect(0, 0, float(r.width()), float(r.height()), ui_neutral(.08F, 1));
    const auto view = [&](Map map, HarborTime lighting, int y, int height) {
        const auto name = Match::map_name(map);
        const float font = 2 * s;
        ui.text((layout.split + r.width() - ui.text_width(name, font)) * .5F, y + height * .5F,
                std::string(name), font, stock::menuMuted);
        ui.images.push_back(
            {map_image(name, lighting), layout.split, y, r.width() - layout.split, height});
    };
    if (random) {
        const int count = int(Match::rotation.size());
        for (int i = 0; i < count; ++i) {
            const int top = i * r.height() / count, bottom = (i + 1) * r.height() / count;
            view(Match::rotation[i], HarborTime::day, top, bottom - top - (i + 1 < count ? 1 : 0));
        }
    } else
        view(choice, HarborTime::day, 0, r.height());

    const auto box = [&](float x, float y, float width, float height, birch::Color c,
                         float radius = 0) {
        birch::ui::hud_rounded_fill(ui, x * s, y * s, width * s, height * s, radius * s, c);
    };
    const auto text = [&](float x, float y, std::string_view label, float size, birch::Color c,
                          float limit) {
        const float font = s * std::min(size, limit / std::max(1.F, ui.text_width(label, 1)));
        ui.text(x * s, y * s, std::string(label), font, c);
    };
    const auto rule = [&](float y) { box(28, y, w - 56, 1, ui_neutral(.78F, .16F)); };
    text(30, 26, "Select map", 3.05F, stock::menuText, w - 60);
    text(30, 61, mode, 1.62F, stock::menuMuted, w - 60);
    rule(89);
    for (int i = 0; i <= back; ++i) {
        const bool current = i == focus && !actionFocus;
        const float top = layout.rowTop(i), height = layout.rowHeight(i),
                    width = layout.rowWidth(i);
        if (current || i == selected) {
            box(layout.inset, top, width, height,
                current ? ui_neutral(.56F, .38F) : ui_neutral(.48F, .18F), 6);
            if (i == selected)
                box(layout.inset, top + 8, 2, height - 16, stock::menuAccent);
        }
        const auto label = i == back ? "Back"sv : i == 0 ? "Random"sv : Match::map_name(mapAt(i));
        const auto key = i == back          ? (keys.pad ? "B"sv : "Esc"sv)
                         : i == mapRows - 1 ? "8 vs 8"sv
                                            : ""sv;
        const auto keyWidth = ui.text_width(key, 1.46F);
        text(32, top + (height - 14) * .5F, label, 1.83F,
             current || i == selected ? stock::menuText : stock::menuMuted, width - keyWidth - 32);
        text(layout.inset + width - 12 - keyWidth, top + (height - 11) * .5F, key, 1.46F,
             stock::menuMuted, keyWidth);
    }
    const auto info = map_info(choice);
    rule(h - 179);
    text(30, h - 157, random ? "Downtown, New Eden or Olympus"sv : info.terrain, 1.8F,
         stock::menuText, w - 60);
    text(30, h - 129, random ? "The first map is chosen at random."sv : info.landmarks, 1.57F,
         stock::menuMuted, w - 60);
    rule(h - 89);
    const auto action = shared_host_menu() ? "Host game"sv : "Play vs AI"sv;
    const float buttonWidth = w - layout.inset - layout.actionX();
    box(layout.actionX(), layout.actionY(), buttonWidth, layout.actionH,
        actionFocus ? stock::menuAccent : ui_neutral(.88F, 1), 5);
    text(layout.actionX() + (buttonWidth - ui.text_width(action, 1.75F)) * .5F,
         layout.actionY() + 15, action, 1.75F, ui_neutral(.08F, 1), buttonWidth - 12);
}

void PauseMenu::draw_queue(DrawList &ui, const birch::Renderer &r, std::string_view status) const {
    const StartMenu layout(r, wheel);
    const float s = layout.s;
    const bool joining = !status.empty();
    const auto previewIndex = focus < MapQueue::count ? focus : 0;
    layout.background(ui, map_image(Match::map_name(Match::rotation[previewIndex])), 330);
    constexpr auto white = StartMenu::white, dark = StartMenu::dark;
    const auto box = [&](float x, float y, float w, float h, birch::Color color) {
        birch::ui::hud_rounded_fill(ui, layout.x + x * s, layout.y + y * s,
                                    w * s, h * s, 10 * s, color);
    };
    const auto text = [&](float x, float y, std::string_view label, float size, birch::Color color,
                          float width) {
        const auto font = std::min(size, width / std::max(1.F, ui.text_width(label, 1)));
        ui.text(layout.x + x * s, layout.y + y * s, std::string(label), font * s, color);
    };
    text(250, 15, "Multiplayer", 2.45F, white, 240);
    box(244, 47, 154, 3, white);
    text(0, 83, "Domination", 4.4F, white, 365);
    text(0, 144, "MAP FILTERS", 1.9F, white, 240);
    const auto selected = std::ranges::count(queue.enabled, true);
    text(520, 144,
         std::to_string(selected) + " of " + std::to_string(MapQueue::count) + " selected", 1.9F,
         white, 224);
    for (int i = 0; i < MapQueue::count; ++i) {
        const auto b = MapQueue::box(i);
        const bool active = focus == i && !joining, on = queue.enabled[i];
        const auto name = Match::map_name(Match::rotation[i]);
        StartMenu::card(ui, layout.x + b.x * s, layout.y + b.y * s, b.w * s, b.h * s, s, active);
        const auto px = [](float v) { return int(std::round(v)); };
        ui.images.push_back({map_image(name, HarborTime::day), px(layout.x + (b.x + 12) * s),
                             px(layout.y + (b.y + 12) * s), px((b.w - 24) * s), px(202 * s)});
        text(b.x + 15, b.y + 228, name, 2.5F, white, b.w - 30);
        box(b.x + 15, b.y + 264, 13, 13, on ? white : StartMenu::muted);
        if (!on)
            box(b.x + 17, b.y + 266, 9, 9, dark);
        text(b.x + 39, b.y + 263, on ? "Included" : "Excluded", 1.65F, on ? white : StartMenu::muted, 175);
    }
    const auto button = MapQueue::box(MapQueue::play);
    box(0, 504, 746, 99, dark);
    if (joining) {
        const auto elapsed = (SDL_GetTicks() - queue.started) / 1000;
        text(18, 522, status, 2.2F, white, 440);
        text(18, 564, "Elapsed   " + std::to_string(elapsed) + " s", 1.8F, white, 440);
    } else {
        text(18, 522,
             queue.all() ? "16 vs 16   /   Public rotation"
                         : "Map selection saved for this session",
             2.1F, white, 440);
        text(18, 563,
             !message.empty() ? message
             : queue.all()    ? "Select a map to include or exclude it."
                              : "Select all maps to join the current rotation.",
             1.82F, white, 440);
    }
    box(button.x, button.y, button.w, button.h, focus == MapQueue::play ? white : StartMenu::buttonFill);
    text(button.x + 18, button.y + 20,
         joining               ? "Cancel"
         : !queue.all()        ? "Select all maps"
         : accountName.empty() ? "Sign in to queue"
                               : "Join queue",
         2.25F, dark, button.w - 36);
    text(0, 634, joining ? "Esc   Cancel" : "Esc   Back", 1.9F, white, 132);
}

void StartMenu::discord_icon(DrawList &ui, float x, float y, float width) {
    static constexpr float bands[][6] = {
#include "discord_icon.inc"
    };
    const float scale = width / 64;
    for (const auto &[top, bottom, tl, tr, bl, br] : bands) {
        const birch::Vec3 corners[] = {{x + scale * tl, y + scale * top, 0},
                                       {x + scale * tr, y + scale * top, 0},
                                       {x + scale * br, y + scale * bottom, 0},
                                       {x + scale * bl, y + scale * bottom, 0}};
        for (int i : {0, 1, 2, 0, 2, 3})
            ui.vertices.push_back({corners[i], {0, 0, 1}, white});
    }
}

std::optional<ProfileAvatar> ProfileAvatar::decode(std::string_view rgb) {
    if (rgb.size() != side * side * 6)
        return {};
    ProfileAvatar result;
    for (int i = 0; i < side * side; ++i) {
        unsigned pixel{};
        const auto *end = rgb.data() + 6;
        if (std::from_chars(rgb.data(), end, pixel, 16).ptr != end)
            return {};
        rgb.remove_prefix(6);
        constexpr float radius = (side - 1) * .5F;
        const float distance = std::hypot(i % side - radius, i / side - radius);
        result.pixels[i] = {float(pixel >> 16) / 255, float((pixel >> 8) & 255) / 255,
                            float(pixel & 255) / 255, std::clamp(radius - distance, 0.F, 1.F)};
    }
    return result;
}

void ProfileAvatar::draw(DrawList &ui, float x, float y, float diameter) const {
    // Interpolate the thumbnail in the UI pass, leaving the map texture slots untouched.
    const float step = diameter / (side - 1);
    for (int row = 0; row < side - 1; ++row) {
        for (int col = 0; col < side - 1; ++col) {
            for (int offset : {0, 1, side + 1, 0, side + 1, side}) {
                const int i = row * side + col + offset;
                const birch::Vec3 p{x + (i % side) * step, y + (i / side) * step, 0};
                ui.vertices.push_back({p, {0, 0, 1}, pixels[i]});
            }
        }
    }
}

void StartMenu::draw_account(DrawList &ui, Box b, std::string_view label, std::string_view account,
                             const std::optional<ProfileAvatar> &avatar) const {
    constexpr float icon = 26, portrait = 32, gap = 14, padding = 20;
    const bool signedIn = !account.empty();
    const float prefix = icon + gap + (signedIn ? portrait + gap : 0);
    const float available = b.width - 2 * padding - prefix;
    std::string display(signedIn ? account : label);
    // Pilot names are ASCII. Keep wide names readable here and complete on Level.
    constexpr float minSize = 1.7F;
    if (signedIn && ui.text_width(display, minSize) > available) {
        while (display.size() > 1 &&
               ui.text_width(display, minSize) + ui.text_width("...", minSize) > available)
            display.pop_back();
        display += "...";
    }
    const float size = s * std::min(1.94F, available / ui.text_width(display, 1));
    const float center = y + (b.top + b.height * .5F) * s;
    float left = x + (b.left + (b.width - prefix) * .5F) * s - ui.text_width(display, size) * .5F;
    discord_icon(ui, left, center - icon * .375F * s, icon * s);
    left += (icon + gap) * s;
    if (signedIn) {
        const float d = portrait * s;
        if (avatar)
            avatar->draw(ui, left, center - d * .5F, d);
        else {
            birch::ui::hud_rounded_fill(ui, left, center - d * .5F, d, d, d * .5F,
                                        {.32F, .32F, .32F, 1});
            const std::string initial(account.substr(0, 1));
            ui.text(left + (d - ui.text_width(initial, 2 * s)) * .5F, center - 9 * s, initial,
                    2 * s, white);
        }
        left += (portrait + gap) * s;
    }
    ui.text(left, center - 4.6F * size, display, size, white);
}

void PauseMenu::draw_login(DrawList &ui, const birch::Renderer &r) const {
    const StartMenu layout(r, wheel);
    layout.background(ui, wheel.artwork(Match::map_name(featured_map())));
    const float s = layout.s;
    constexpr auto white = StartMenu::white, dark = StartMenu::dark;
    auto text = [&](float x, float y, std::string_view value, float size, birch::Color color) {
        ui.text(layout.x + x * s, layout.y + y * s, std::string(value),
                s * std::min(size, 480.F / std::max(1.F, ui.text_width(value, 1))), color);
    };
    auto box = [&](LobbyLayout::Tile b, birch::Color c) {
        birch::ui::hud_rounded_fill(ui, layout.x + b.x * s, layout.y + b.y * s,
                                    b.w * s, b.h * s, 10 * s, c);
    };
    box({-22, 128, 524, 372}, StartMenu::dark);
    StartMenu::discord_icon(ui, layout.x, layout.y + 160 * s, 36 * s);
    text(48, 157, "Sign in with Discord", 3.65F, white);
    if (joinAfterLogin)
        text(0, 195, *joinAfterLogin ? "Join " + featured_name() : "Join Domination", 1.8F, white);
    text(0, 218, "PILOT NAME", 1.8F, white);
    box({0, 247, 472, 56}, {.18F, .18F, .18F, 1});
    text(16, 262, draft + (enteringAccount ? "_" : ""), 2.5F, white);
    text(0, 322, "New pilots keep this name permanently.", 1.85F, white);
    text(0, 350, "Returning pilots keep their original name.", 1.85F, white);
    text(0, 383, message.empty() ? "3-16 letters, digits, - or _" : message, 1.7F, white);
    box(LobbyLayout::confirmLogin, loginPending ? dark : white);
    text(18, 436, loginPending ? "Waiting for Discord" : "Continue to Discord", 2.1F,
         loginPending ? white : dark);
    box(LobbyLayout::cancelLogin, {.22F, .22F, .22F, 1});
    text(348, 436, "Cancel", 2.1F, white);
}

void PauseMenu::draw_pages(DrawList &ui, const birch::Renderer &r, const Game &game,
                           const Prompts &keys) const {
    using namespace std::literals;
    const int count = row_count();
    const MenuSheet sheet(r, count);
    const auto cancel = keys.pad ? "B"sv : "Esc"sv;
    const auto row = [&](int i, std::string_view label, std::string_view key = {}) {
        sheet.row(ui, i, label, key, i == focus, i == focus && !actionFocus);
    };
    const auto bottom = [&](std::string_view action) {
        const auto hint = page == Screen::pause
                              ? (keys.pad ? "D-pad moves     A selects     B resumes"sv
                                          : "Enter selects     Esc resumes"sv)
                              : (keys.pad ? "D-pad moves     A selects     B goes back"sv
                                          : "Enter selects     Esc goes back"sv);
        sheet.footer(ui, hint, action, actionFocus);
    };
    const auto note = [&](float y, std::string_view text) {
        sheet.text(ui, 22, y, text, 1.57F, stock::menuMuted, 432);
    };
    const auto field = [&](int i, std::string_view label, std::string_view value) {
        const float y = (sheet.body.rowTop(i) - sheet.body.y) / sheet.s;
        sheet.text(ui, 27, y + 17, label, 1.84F, stock::menuText, 145);
        sheet.text(ui, 448, y + 17.5F, value, 1.65F, stock::menuAccent, 267, true);
        sheet.box(ui, 22, y + sheet.body.rowHeight() / sheet.s, 432, 1, {.76F, .80F, .89F, .10F});
    };
    const auto feedback = [&] {
        const auto &text = message.empty() ? editor.message : message;
        if (!text.empty())
            sheet.text(ui, 22, 354, text, 1.52F, stock::menuAccent, 432);
    };

    if (page == Screen::lobby) {
        const StartMenu layout(r, wheel);
        const auto featuredMap = Match::map_name(featured_map());
        const auto scene = focus == featuredRow ? featuredMap
                           : focus == 0         ? "Downtown"sv
                           : focus == 2         ? "Fissure"sv
                           : focus == 3         ? "New Eden"sv
                           : focus == 4         ? "Cinder Basin"sv
                                                : ""sv;
        layout.background(ui, scene.empty() ? wheel.artwork(featuredMap) : map_image(scene));
        const float s = layout.s;
        constexpr auto white = StartMenu::white, muted = StartMenu::muted;
        auto box = [&](LobbyLayout::Tile tile, birch::Color color) {
            birch::ui::hud_rounded_fill(ui, layout.x + tile.x * s, layout.y + tile.y * s,
                                    tile.w * s, tile.h * s, 10 * s, color);
        };
        auto text = [&](float x, float y, std::string_view value, float size, birch::Color color,
                        float width) {
            const float font = std::min(size, width / std::max(1.F, ui.text_width(value, 1))) * s;
            ui.text(layout.x + x * s, layout.y + y * s, std::string(value), font, color);
        };
        text(250, 15, starting ? "Private Match" : "Multiplayer", 2.45F, white, 290);
        box({244, 47, 154, 3}, white);
        const auto heading = [&](float y, std::string_view label) {
            box({0, y, 4, 19}, white);
            text(14, y, label, 1.9F, white, 400);
        };
        if (!starting)
            heading(84, "PUBLIC SERVERS");
        heading(starting ? 138.F : 246.F, starting ? "JOIN OR HOST" : "PRIVATE MATCH");
        heading(starting ? 335.F : 400.F, "PILOT NAME");
        const std::array<std::string, 6> captions{server_status(downtownServer),
                                                  "",
                                                  "Clipboard invite",
                                                  "Choose a map",
                                                  "Network address",
                                                  server_status(featuredServer)};
        const auto curated = featured_name();
        for (int i : LobbyLayout::order) {
            const auto b = LobbyLayout::tile(i, starting);
            if (!b.w)
                continue;
            StartMenu::card(ui, layout.x + b.x * s, layout.y + b.y * s, b.w * s, b.h * s, s,
                            i == focus);
            if (i == 6) {
                text(14, b.y + 11, editingName || editingIp ? "Cancel" : "Back", 2, white, 90);
            } else if (i == 1) {
                text(19, b.y + 21, editingName ? draft + "_" : pilotName, 2.8F, white, 440);
                text(550, b.y + 25, editingName ? "Editing" : "Edit name", 1.9F, white, 150);
            } else {
                auto label = i == featuredRow ? std::string_view(curated)
                             : i == 2         ? "Join game"sv
                                              : lobbyLabels[i];
                text(b.x + 18, b.y + 21, label, 2.8F, white, b.w - 36);
                text(b.x + 18, b.y + 63, i == 4 && editingIp ? address + "_" : captions[i], 1.85F,
                     muted, b.w - 36);
            }
        }
        const bool publicRoom = focus == 0 || focus == featuredRow;
        constexpr std::array hints{"Downtown, New Eden and Olympus",
                                   "Use 1-16 letters, numbers, spaces, - or _.",
                                   "Copy an invite, then select Join game.",
                                   "Host Domination or Heavenfall on this PC.",
                                   "Use this PC's LAN IPv4 address.",
                                   "Domination and Team Deathmatch",
                                   ""};
        constexpr std::array actions{"Join Domination", "Edit name", "Join game", "Choose map",
                                     "Enter address",   "Join 24/7", "Back"};
        box({0, 522, 720, 88}, StartMenu::dark);
        text(18, 538, focus == 6 ? (starting ? "Return to Play" : "Return to pause") : hints[focus],
             1.95F, white, 445);
        const auto profile = account_label();
        const auto helper = publicRoom ? (accountName.empty() ? "Sign in with Discord to join."sv
                                                              : std::string_view(profile))
                                       : (keys.pad ? "A selects     B goes back"sv
                                                   : "Enter selects     Esc goes back"sv);
        text(18, 572, message.empty() ? helper : std::string_view(message), 1.7F,
             message.empty() ? muted : white, 445);
        const auto title = editingName                         ? "Save name"
                           : editingIp                         ? "Continue"
                           : publicRoom && accountName.empty() ? "Sign in to join"
                                                               : actions[focus];
        const auto button = LobbyLayout::action;
        box(button, actionFocus ? white : StartMenu::buttonFill);
        text(button.x + 18, button.y + 17, title, 2.15F, StartMenu::dark, button.w - 36);
        text(139, 633, cancel, 1.7F, muted, 95);
        return;
    }

    if (page == Screen::titan) {
        const bool ready = titanPoints == Match::cost;
        sheet.begin(ui, "Titan",
                    focus == cancelTitan ? "Cancel"sv : TitanClass{vehicles[focus]}.kit().name,
                    std::to_string(titanPoints) + " / " + std::to_string(Match::cost));
        for (int i = 0; i < cancelTitan; ++i)
            row(i, TitanClass{vehicles[i]}.kit().name);
        row(cancelTitan, "Cancel", cancel);
        if (focus != cancelTitan) {
            const auto type = vehicles[focus];
            field(0, "Deployment",
                  type == Chassis::goliath ? "Auto orbit"
                  : is_aircraft(type)      ? "Air launch"
                                           : "Target drop");
            if (!ready || (type == Chassis::goliath && locked))
                note(354, !ready ? "Earn more points to call a Titan." : "Goliath is in service.");
        }
        bottom(focus == cancelTitan ? "Cancel" : "Select Titan");
        return;
    }

    const auto &match = game.match();
    const auto name = online ? match.mode_name() : "Paused"sv;
    const auto action = [&](int i) {
        if (practice_row(i))
            return "Change hero"sv;
        if (grenade_row(i)) {
            constexpr std::array labels{"Grenade   /   Frag"sv, "Grenade   /   Smoke"sv,
                                        "Grenade   /   EMP"sv, "Grenade   /   Sticky"sv};
            return labels[grenadeSlot];
        }
        if (grenade_row(i - 1))
            --i;
        if (!online)
            return solo_rows()[i].label;
        if (i == 2 && downtown)
            return "Edit loadout"sv;
        if (downtown && i == 3)
            return match.opposite_seat(match.local) ? "Switch team"sv : "Switch team (full)"sv;
        if (downtown && i > 3)
            --i;
        if (i == 3 && hosting)
            return "End world for everyone"sv;
        return onlineLabels[!hosting && i == 4 ? 5 : i];
    };
    const auto location = online && downtown ? Match::map_name(match.map) : current_location(game);
    const auto context = !online           ? "Solo"sv
                         : !downtown       ? "Multiplayer"sv
                         : match.station() ? "Multiplayer   /   8 vs 8"sv
                                           : "Multiplayer   /   16 vs 16"sv;
    sheet.begin(ui, name, location.empty() ? "Current run"sv : location, context);
    for (int i = 0; i < count; ++i)
        row(i, action(i), i == 0 ? cancel : i == 1 && !keys.pad ? "K"sv : ""sv);
    if (online && downtown) {
        for (int side = 0; side < 2; ++side) {
            const auto faction = (match.station() || match.map == Match::Map::olympus)
                                     ? (side ? "Mars" : "Earth")
                                     : (side ? "Red team" : "Blue team");
            const bool ours = match.local > 0 && Match::team(match.local) == side;
            field(side, std::string(faction) + (ours ? " (you)" : ""),
                  std::to_string(match.score[side]) + "   /   " +
                      std::to_string(match.score_limit()));
        }
        field(2, "Deployment", frame(game.player().chassis).name);
    } else {
        field(0, "Pilot name", pilotName);
        field(1, "Deployment", frame(game.player().chassis).name);
        field(2, "Kills", std::to_string(game.kills()));
    }
    if (game.firing_range() && !online) {
        const auto &hero = heroes[int(game.hero(0))];
        field(3, hero.name, hero.ability);
        if (practice_row(focus))
            note(307, hero.description);
    } else if (focus == 1)
        field(3, "Key bindings", keys.pad ? "Settings   /   Controls" : "K");
    if (online)
        note(307, "The world keeps running while this menu is open.");
    if (!message.empty() || !editor.message.empty())
        feedback();
    else if (focus == count - 1)
        note(354, "Quit Bit Titans and return to the desktop.");
    else if (online && downtown && focus == 3) {
        const auto destination = (match.station() || match.map == Match::Map::olympus)
                                     ? (Match::team(match.local) ? "Earth" : "Mars")
                                     : (Match::team(match.local) ? "Blue" : "Red");
        note(354, match.opposite_seat(match.local)
                      ? std::string("Redeploy on the ") + destination + " team."
                      : std::string(destination) + " team is full.");
    } else if (online && focus == 3 + int(downtown))
        note(354, hosting ? "End this session for all connected players."
                          : "Disconnect from this session.");
    else if (!online)
        note(354, BIRCH_HUD_VERSION);
    bottom(action(focus));
}

namespace {
// These indices refer to the persisted action order in KeyBindings. Grouping
// actions for display must never change an existing player's saved bindings.
constexpr std::array keyOrder{0,  1,  2,  3,  4,  5,  6,  7,  9,  10, 33, 11, 12, 30, 8,  20, 21, 22,
                              23, 24, 13, 14, 15, 16, 17, 18, 19, 25, 26, 27, 28, 29, 31, 32, 34};
struct BindingPage {
    std::string_view name;
    int first;
};
constexpr std::array bindingPages{
    BindingPage{"Movement", 0},      BindingPage{"Combat", 7},
    BindingPage{"View and targeting", 14}, BindingPage{"Slots 1 to 5", 20},
    BindingPage{"Slots 6 to 10", 25}, BindingPage{"Slots 11 to 15", 30}};
constexpr int groups = int(bindingPages.size());
constexpr int group_rows(int group) {
    return (group + 1 < groups ? bindingPages[group + 1].first : int(keyOrder.size())) -
           bindingPages[group].first;
}
static_assert([] {
    auto order = keyOrder;
    std::ranges::sort(order);
    for (int i = 0; i < int(order.size()); ++i)
        if (order[i] != i)
            return false;
    for (int i = 0; i < groups; ++i)
        if (group_rows(i) < 1 || group_rows(i) > 7)
            return false;
    return true;
}());
} // namespace

void KeyBindings::event(const SDL_Event &e, birch::Renderer &r, std::string &saved) {
    namespace ui = birch::app;
    const auto key =
        e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat ? e.key.scancode : SDL_SCANCODE_UNKNOWN;
    const bool click = e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button == SDL_BUTTON_LEFT;
    const bool enter = key == SDL_SCANCODE_RETURN || key == SDL_SCANCODE_KP_ENTER;
    if (e.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
        cancel();
        return;
    }
    if (listening) {
        const int focus = keyOrder[bindingPages[group].first + row];
        if (key == SDL_SCANCODE_ESCAPE || click) {
            cancel();
            return;
        }
        if (!key)
            return;
        if (conflict) {
            if (!enter) {
                cancel();
                return;
            }
            bindings.bind(focus, conflict, true);
        } else if (!valid(key)) {
            hint = "Reserved key. Try another or press Esc.";
            return;
        } else if (!bindings.bind(focus, key)) {
            conflict = key;
            hint =
                "Swap with " + std::string(bindings.label(*bindings.find(key))) + "? Enter / Esc";
            return;
        }
        store(saved);
        cancel();
        return;
    }
    if (key == SDL_SCANCODE_ESCAPE) {
        active = false;
        return;
    }

    static_assert(keyOrder.size() == size);
    const auto select_page = [&](int index) {
        inRail = true;
        rail = index;
        if (rail < groups && rail != group) {
            group = rail;
            row = 0;
        }
    };
    const bool motion = e.type == SDL_EVENT_MOUSE_MOTION;
    if (click || motion) {
        const auto pixel = ui::drawable_pointer(r, motion ? e.motion.x : e.button.x,
                                                motion ? e.motion.y : e.button.y);
        const MenuSheet sheet(r, groups + 2);
        const int left = sheet.hit(pixel.x, pixel.y), right = sheet.body.hit(pixel.x, pixel.y);
        if (left >= 0)
            select_page(left);
        else if (right >= 0 && right < group_rows(group)) {
            inRail = false;
            row = right;
            rail = group;
        } else
            return;
    } else if (key == SDL_SCANCODE_LEFT || key == SDL_SCANCODE_RIGHT) {
        rail = group;
        inRail = key == SDL_SCANCODE_LEFT;
    } else if (key == SDL_SCANCODE_UP || key == SDL_SCANCODE_DOWN || key == SDL_SCANCODE_TAB) {
        const int delta =
            key == SDL_SCANCODE_UP || (key == SDL_SCANCODE_TAB && (e.key.mod & SDL_KMOD_SHIFT)) ? -1
                                                                                                : 1;
        if (inRail)
            select_page((rail + groups + 2 + delta) % (groups + 2));
        else
            row = (row + group_rows(group) + delta) % group_rows(group);
    }
    if (!click && !enter)
        return;
    if (!inRail) {
        listening = true;
        hint = "Press a key to bind it. Esc cancels.";
    } else if (rail == groups + 1)
        active = false;
    else if (rail == groups) {
        bindings.reset();
        saved.clear();
        hint = "Default bindings restored.";
    } else {
        inRail = false;
        hint.clear();
    }
}

void KeyBindings::draw(birch::DrawList &ui, const birch::Renderer &r) const {
    const MenuSheet sheet(r, groups + 2);
    sheet.begin(ui, "Key bindings", bindingPages[group].name, {});
    for (int i = 0; i < groups; ++i)
        sheet.row(ui, i, bindingPages[i].name, {}, group == i, inRail && rail == i);
    sheet.row(ui, groups, "Restore defaults", {}, false, inRail && rail == groups);
    sheet.row(ui, groups + 1, "Back", "Esc", false, inRail && rail == groups + 1);
    for (int i = 0; i < group_rows(group); ++i) {
        const auto action = keyOrder[bindingPages[group].first + i];
        const bool focused = !inRail && i == row;
        stock::menu_row(ui, sheet.body, i, bindings.label(action), {},
                        focused && listening ? "Press a key"
                                             : SDL_GetScancodeName(bindings.keys()[action]),
                        {}, focused);
    }
    sheet.text(ui, 22, 439,
               hint.empty() ? "Left / Right switch columns    Enter rebinds    Esc goes back"
                            : hint,
               1.35F, stock::menuMuted, 432);
}
} // namespace bittitan
