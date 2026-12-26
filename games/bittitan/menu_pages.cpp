#include "arena.hpp"
#include "birch/ui_components.hpp"
#include "birch/weather.hpp"
#include "pause.hpp"
#include "round_view.hpp"
#include "visuals.hpp"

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

// Leave a text fallback beneath each opaque image in case an installed PNG
// is unavailable. Inset images are drawn last, so all captions sit outside.
void map_preview(DrawList &ui, const MenuSheet &sheet, std::string_view map, float x = 22,
                 float width = 432, HarborTime time = HarborTime::day) {
    constexpr float y = 74, h = 239;
    sheet.box(ui, x - 1, y - 1, width + 2, h + 2, ui_neutral(.72F, .25F));
    sheet.box(ui, x, y, width, h, ui_neutral(.12F, 1));
    sheet.text(ui, x + 16, y + 112, map, 1.84F, stock::menuMuted, width - 32);
    const auto slot = map_image(map, time);
    if (!slot)
        return;
    const auto pixel = [](float n) { return int(std::round(n)); };
    ui.images.push_back({slot, pixel(sheet.body.x + x * sheet.s), pixel(sheet.body.y + y * sheet.s),
                         pixel(width * sheet.s), pixel(h * sheet.s)});
}

void map_pair(DrawList &ui, const MenuSheet &sheet) {
    static_assert(Match::rotation.size() == 2);
    for (size_t i = 0; i < Match::rotation.size(); ++i) {
        const float x = 22 + 220 * float(i);
        const auto name = Match::map_name(Match::rotation[i]);
        map_preview(ui, sheet, name, x, 212);
        sheet.text(ui, x, 326, name, 1.85F, stock::menuText, 212);
    }
}

std::string_view current_location(const Game &game) {
    if (game.mission().olympus())
        return "Olympus Demo";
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

void PauseMenu::draw_map_picker(DrawList &ui, const birch::Renderer &r, const Prompts &keys) const {
    using namespace std::literals;
    const MapPickerLayout layout(r, row_count());
    const float s = layout.s, w = layout.width, h = layout.height;
    const int back = layout.count - 1;
    const int selected = lastMapRow;
    const bool random = downtown && selected == 0;
    const bool station = shared_host_menu() && selected == hostRows - 2;
    const auto mapAt = [&](int i) {
        if (downtown)
            return i ? startingMaps[i - 1] : Match::rotation.front();
        return i == hostRows - 2 ? Map::heavenfall : i < 3 ? Map::downtown : Map::eden;
    };
    const auto choice = mapAt(selected);
    const auto time = downtown || station ? HarborTime::day : static_cast<HarborTime>(selected % 3);
    const bool cycle = time == HarborTime::cycle;
    const auto mode = downtown             ? "Domination   /   12 vs 12"sv
                      : station            ? "Team Deathmatch   /   8 vs 8"sv
                      : shared_host_menu() ? "Host a game   /   City Roam"sv
                                           : "City Roam"sv;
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
    if (random || cycle) {
        const int half = r.height() / 2;
        view(random ? Match::rotation.front() : choice, HarborTime::day, 0, half - 1);
        view(random ? Match::rotation.back() : choice, cycle ? HarborTime::night : HarborTime::day,
             half + 1, r.height() - half - 1);
    } else
        view(choice, time, 0, r.height());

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
        const auto label = i == back            ? "Back"sv
                           : downtown && i == 0 ? "Random"sv
                                                : Match::map_name(mapAt(i));
        const auto key = i == back           ? (keys.pad ? "B"sv : "Esc"sv)
                         : downtown          ? ""sv
                         : i == hostRows - 2 ? "8 vs 8"sv
                                             : times[i % 3];
        const auto keyWidth = ui.text_width(key, 1.46F);
        text(32, top + (height - 14) * .5F, label, 1.83F,
             current || i == selected ? stock::menuText : stock::menuMuted, width - keyWidth - 32);
        text(layout.inset + width - 12 - keyWidth, top + (height - 11) * .5F, key, 1.46F,
             stock::menuMuted, keyWidth);
    }
    const auto info = map_info(choice);
    rule(h - 179);
    text(30, h - 157, random ? "Downtown or New Eden"sv : info.terrain, 1.8F, stock::menuText,
         w - 60);
    text(30, h - 129,
         random  ? "The first map is chosen at random."sv
         : cycle ? "Day and night cycle every 14 minutes."sv
                 : info.landmarks,
         1.57F, stock::menuMuted, w - 60);
    rule(h - 89);
    const auto action = downtown             ? "Play vs AI"sv
                        : shared_host_menu() ? "Host game"sv
                                             : "Start City Roam"sv;
    const float buttonWidth = w - layout.inset - layout.actionX();
    box(layout.actionX(), layout.actionY(), buttonWidth, layout.actionH,
        actionFocus ? stock::menuAccent : ui_neutral(.88F, 1), 5);
    text(layout.actionX() + (buttonWidth - ui.text_width(action, 1.75F)) * .5F,
         layout.actionY() + 15, action, 1.75F, ui_neutral(.08F, 1), buttonWidth - 12);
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
        const bool discord = focus == 0 || focus == 5 || focus == 7;
        const auto &state = focus == 0 ? server : focus == 7 ? edenServer : downtownServer;
        const auto type = discord      ? "Discord"sv
                          : focus == 4 ? "LAN"sv
                          : focus == 6 ? "12 vs 12"sv
                                       : ""sv;
        sheet.begin(ui, "Multiplayer", lobbyLabels[focus], type);
        for (int i = 0; i < count; ++i) {
            const auto key = i == 0 || i == 5 || i == 7 ? "Discord"sv
                             : i == count - 1           ? cancel
                                                        : ""sv;
            row(i, lobbyLabels[i], key);
        }
        if (discord) {
            field(0, "Server", server_status(state));
            field(1, "Mode",
                  focus == 0   ? "City Roam"
                  : focus == 7 ? "Domination and Team Deathmatch"
                               : "Domination");
            field(2, "Map",
                  !state.map.empty() ? std::string_view(state.map)
                  : focus == 7       ? "New Eden"sv
                                     : "Downtown or New Eden"sv);
            field(3, focus == 0 ? "Pilot name" : "First sign-in", pilotName);
            if (!state.endpoint.empty())
                field(4, "Address", state.endpoint);
            if (message.empty())
                note(354, focus == 0 ? "Sign in through Discord to join this server."
                                     : "First sign-in claims your pilot name permanently.");
        } else if (focus == 1 || focus == 4) {
            const bool name = focus == 1;
            const auto value = name ? (editingName ? draft + "_" : pilotName)
                                    : (editingIp ? address + "_" : address);
            sheet.text(ui, 22, 91, name ? "Pilot name" : "LAN IPv4 address", 1.74F, stock::menuText,
                       170);
            sheet.box(ui, 198, 73, 256, 46, birch::ui::panelBorder, 4);
            sheet.box(ui, 199, 74, 254, 44, birch::ui::panelInset, 4);
            sheet.text(ui, 212, 89, value, 1.74F, stock::menuText, 228);
            note(148, name ? "Competitive names use 3-16 letters, digits, - or _. No spaces."
                           : "Players on your network can join using your invite.");
        } else if (focus == 6) {
            map_pair(ui, sheet);
            if (message.empty())
                note(357, "Choose a starting map and play Domination against bots.");
        } else if (focus == 3) {
            field(0, "Host", "This PC");
            field(1, "City Roam", "Downtown or New Eden");
            field(2, "Team Deathmatch", "Heavenfall");
        } else if (focus == 2) {
            note(83, "Join a private game using an invite from your clipboard.");
            field(1, "Pilot name", pilotName);
        } else
            note(83, starting ? "Return to the title screen." : "Return to the pause menu.");
        feedback();
        constexpr std::array actions{"Join City Roam", "Edit name",     "Join game",
                                     "Choose map",     "Enter address", "Join Domination",
                                     "Choose map",     "Join New Eden", "Back"};
        bottom(editingName ? "Save name" : editingIp ? "Continue" : actions[focus]);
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
    const auto name = online ? (downtown ? match.mode_name() : "City Roam"sv) : "Paused"sv;
    const auto action = [&](int i) {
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
                                           : "Multiplayer   /   12 vs 12"sv;
    sheet.begin(ui, name, location.empty() ? "Current run"sv : location, context);
    for (int i = 0; i < count; ++i)
        row(i, action(i), i == 0 ? cancel : i == 1 && !keys.pad ? "K"sv : ""sv);
    if (online && downtown) {
        for (int side = 0; side < 2; ++side) {
            const auto faction =
                match.station() ? (side ? "Mars" : "Earth") : (side ? "Red team" : "Blue team");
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
    if (focus == 1)
        field(3, "Key bindings", keys.pad ? "Settings   /   Controls" : "K");
    if (online)
        note(307, "The world keeps running while this menu is open.");
    if (!message.empty() || !editor.message.empty())
        feedback();
    else if (focus == count - 1)
        note(354, "Quit Bit Titans and return to the desktop.");
    else if (online && downtown && focus == 3) {
        const auto destination = match.station() ? (Match::team(match.local) ? "Earth" : "Mars")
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
