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
using birch::DrawList;
using birch::ui::ui_neutral;

std::string server_status(const Status &server) {
    if (server.version_mismatch())
        return "Update required   " + server.version;
    if (server.state == Status::State::online)
        return std::to_string(server.players) + " / " + std::to_string(server.capacity) + " online";
    return server.state == Status::State::checking ? "Checking..." : "Offline";
}

std::string_view current_location(const Game &game) {
    if (game.superflat())
        return "Roam";
    if (game.assault_state()) return "Olympus Assault";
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
                        : lobby                      ? "Leave lobby"
                                                     : "Leave match";
    const auto detail = online   ? "You'll disconnect from this session."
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
    text(400, 99, server_status(downtownServer), 2.1F, white, 344);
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
         joining                                           ? "Cancel"
         : !queue.all()                                    ? "Select all maps"
         : downtownServer.version_mismatch()               ? "Update required"
         : downtownServer.state == Status::State::checking ? "Checking server"
         : downtownServer.state == Status::State::offline  ? "Server offline"
         : downtownServer.players >= downtownServer.capacity ? "Room full"
         : accountName.empty()                             ? "Sign in to queue"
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

void PauseMenu::draw_career(DrawList &ui, const birch::Renderer &r) const {
    const StartMenu layout(r, wheel);
    layout.background(ui, wheel.artwork("Olympus"));
    const float s = layout.s;
    const auto x = [&](float px) { return layout.x + px * s; };
    const auto y = [&](float py) { return layout.y + py * s; };
    StartMenu::shade(ui, 0, y(50), layout.w, 565 * s, {.01F, .02F, .04F, .87F});
    constexpr auto white = StartMenu::white, muted = StartMenu::muted;
    constexpr auto accent = birch::app::menuAccent;
    auto label = [&](float left, float top, std::string_view value, float size, birch::Color color,
                     float width, bool right = false) {
        const float font = s * std::min(size, width / std::max(1.F, ui.text_width(value, 1)));
        ui.text(x(left) - (right ? ui.text_width(value, font) : 0), y(top), std::string(value),
                font, color);
    };
    label(244, 16, "LEVEL", 2.F, muted, 200);
    label(0, 119, accountName.empty() ? "Guest" : accountName, 4.8F, white, 574);
    const int slot = conflict();
    if (importGuest)
        label(0, 244, "Import the classes you edited as a guest?", 2.8F, white, 574);
    else if (slot >= 0) {
        label(0, 235, "Class " + std::to_string(slot + 1) + " changed on both devices", 2.8F, white,
              574);
        label(0, 300, "Local     " + presets.slots[slot].name, 2.3F, muted, 574);
        label(0, 344, "Account     " + presets.conflicts[slot]->name, 2.3F, muted, 574);
    } else if (accountName.empty())
        label(0, 244, "Sign in to earn player and weapon XP.", 2.8F, white, 574);
    else {
        const int level = career_level(careerXP);
        label(0, 213, std::to_string(level) + " / 55", 7.6F, white, 340);
        label(574, 217, "LIFETIME XP", 1.8F, muted, 202, true);
        const auto xp = [](std::int64_t amount) {
            auto digits = std::to_string(amount);
            for (auto end = digits.size(); end > 3; end -= 3)
                digits.insert(end - 3, ",");
            return digits + " XP";
        };
        float progress = 1;
        std::string target;
        if (level < 55) {
            const auto start = threshold(level);
            const auto next = threshold(level + 1);
            progress = static_cast<float>(careerXP - start) / static_cast<float>(next - start);
            target = xp(next - careerXP) + " to next level";
        }
        label(574, 248, xp(careerXP), 3.2F, white, 226, true);
        label(0, 351, target, 2.45F, white, 450);
        label(574, 351, std::to_string(static_cast<int>(progress * 100)) + "%", 2.45F, accent, 110,
              true);
        ui.rect(x(0), y(398), 574 * s, 12 * s, {.8F, .85F, .95F, .32F});
        ui.rect(x(0), y(398), 574 * s * progress, 12 * s, accent);
    }
    const std::string_view actions[] = {importGuest           ? "Import guest classes"
                                        : slot >= 0           ? "Keep local"
                                        : accountName.empty() ? "Sign In"
                                                              : "Rename pilot",
                                        importGuest           ? "Skip import"
                                        : slot >= 0           ? "Use account"
                                        : accountName.empty() ? "Back"
                                                              : "Sign out",
                                        "Back"};
    for (int i = 0; i < career_rows(); ++i) {
        const auto b = AccountLayout::career(i);
        StartMenu::card(ui, x(b.x), y(b.y), b.w * s, b.h * s, s, focus == i);
        label(b.x + 18, b.y + 21, actions[i], 2.1F, white, b.w - 36);
    }
    label(0, 632, message, 1.9F, white, 960);
}

void PauseMenu::draw_login(DrawList &ui, const birch::Renderer &r) const {
    const StartMenu layout(r, wheel);
    layout.background(ui, wheel.artwork("Olympus"));
    const float s = layout.s;
    constexpr auto white = StartMenu::white, dark = StartMenu::dark;
    auto text = [&](float x, float y, std::string_view value, float size, birch::Color color) {
        ui.text(layout.x + x * s, layout.y + y * s, std::string(value),
                s * std::min(size, 480.F / std::max(1.F, ui.text_width(value, 1))), color);
    };
    auto box = [&](AccountLayout::Tile b, birch::Color c) {
        birch::ui::hud_rounded_fill(ui, layout.x + b.x * s, layout.y + b.y * s,
                                    b.w * s, b.h * s, 10 * s, c);
    };
    box({-22, 128, 524, 372}, StartMenu::dark);
    StartMenu::discord_icon(ui, layout.x, layout.y + 160 * s, 36 * s);
    const bool rename = profileStep == ProfileStep::rename;
    text(48, 157, rename ? "Rename pilot" : editing_pilot() ? "Create your pilot"
                                                            : "Sign in with Discord",
         3.45F, white);
    if (joinAfterLogin)
        text(0, 201, *joinAfterLogin ? "Join Olympus Assault" : "Join Domination", 1.8F, white);
    if (editing_pilot()) {
        text(0, 235, "PILOT NAME", 1.8F, white);
        box({0, 263, 472, 56}, {.18F, .18F, .18F, 1});
        text(16, 278, draft + (submittingName ? "" : "_"), 2.5F, white);
        text(0, 337, "3-16 letters, digits, - or _", 1.8F, white);
        if (!submittingName) {
            box(AccountLayout::confirmLogin, white);
            text(18, 436, rename ? "Save name" : "Create pilot", 2.1F, dark);
        }
    } else {
        text(0, 265, "Continue in your browser.", 2.5F, white);
        text(0, 313, "Your pilot and classes will load here.", 1.9F, white);
    }
    text(0, 377, message, 1.8F, white);
    if (!submittingName) {
        box(AccountLayout::cancelLogin, {.22F, .22F, .22F, 1});
        text(348, 436, "Cancel", 2.1F, white);
    }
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

    if (page == Screen::titan) {
        const auto vehicles = titan_cards(game.match());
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
    const bool inMatch = match_menu() || match.demolition();
    const auto name = onlineAssault ? "Olympus Assault"sv
                      : (online || inMatch) ? match.mode_name() : "Paused"sv;
    const auto action = [&](int i) {
        if (online && onlineAssault)
            return assaultLabels[i];
        if (practice_row(i))
            return "Change hero"sv;
        if (grenade_row(i)) {
            if (game.assault_state() || match.demolition())
                return "Edit loadout"sv;
            constexpr std::array labels{"Grenade   /   Frag"sv, "Grenade   /   Smoke"sv,
                                        "Grenade   /   EMP"sv, "Grenade   /   Sticky"sv};
            return labels[grenadeSlot];
        }
        if (grenade_row(i - 1))
            --i;
        if (!online && !soloMatch)
            return solo_rows()[i].label;
        if (i == 2 && inMatch)
            return "Edit loadout"sv;
        if (team_switch_row() && i == 3)
            return match.opposite_seat(match.local) ? "Switch team"sv : "Switch team (full)"sv;
        if (team_switch_row() && i > 3)
            --i;
        if (soloMatch && i == 3)
            return "Return to title"sv;
        return onlineLabels[i];
    };
    const auto location = onlineAssault ? "Olympus"sv
                          : inMatch     ? Match::map_name(match.map)
                                        : current_location(game);
    const auto context = match.demolition() ? "Solo   /   6 vs 6"sv
                         : soloMatch         ? "Solo   /   4 vs 4"sv
                         : !online         ? "Solo"sv
                         : onlineAssault   ? "Multiplayer   /   6 vs 6"sv
                         : !downtown       ? "Multiplayer"sv
                         : match.station() ? "Multiplayer   /   8 vs 8"sv
                                           : "Multiplayer   /   16 vs 16"sv;
    sheet.begin(ui, name, location.empty() ? "Current run"sv : location, context);
    for (int i = 0; i < count; ++i)
        row(i, action(i), i == 0 ? cancel : i == 1 && !keys.pad ? "K"sv : ""sv);
    if (inMatch && !onlineAssault) {
        for (int side = 0; side < 2; ++side) {
            const auto faction = match.ground_only() ? (side ? "Mars" : "Earth")
                                                     : (side ? "Red team" : "Blue team");
            const bool ours = match.local > 0 && Match::team(match.local) == side;
            field(side, std::string(faction) + (ours ? " (you)" : ""),
                  std::to_string(match.score[side]) + "   /   " +
                      std::to_string(match.score_limit()));
        }
        field(2, "Deployment", frame(game.player().chassis).name);
    } else {
        field(0, "Pilot name", accountName.empty() ? "Guest" : accountName);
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
    else if (team_switch_row() && focus == 3) {
        const auto destination =
            (match.station() || match.map == Match::Map::olympus || match.mini_deathmatch())
                ? (Match::team(match.local) ? "Earth" : "Mars")
                : (Match::team(match.local) ? "Blue" : "Red");
        note(354, match.opposite_seat(match.local)
                      ? std::string("Redeploy on the ") + destination + " team."
                      : std::string(destination) + " team is full.");
    } else if (online && focus == 3 + int(team_switch_row()))
        note(354, "Disconnect from this session.");
    else if (soloMatch && focus == 3 + int(team_switch_row()))
        note(354, "End this match and return to the title screen.");
    else if (!online)
        note(354, BIRCH_HUD_VERSION);
    bottom(action(focus));
}

namespace {
// These indices refer to the persisted action order in KeyBindings. Grouping
// actions for display must never change an existing player's saved bindings.
constexpr std::array keyOrder{0,  1,  2,  3,  4,  5,  6,  7,  9,  10, 33, 11, 12, 30, 8,  20, 21, 22,
                              23, 24, 13, 14, 15, 16, 17, 18, 19, 25, 26, 27, 28, 29, 31, 32, 34, 35};
struct BindingPage {
    std::string_view name;
    int first;
};
constexpr std::array bindingPages{
    BindingPage{"Movement", 0},      BindingPage{"Combat", 7},
    BindingPage{"View and targeting", 14}, BindingPage{"Slots 1 to 5", 20},
    BindingPage{"Slots 6 to 10", 25}, BindingPage{"Slots 11 to 16", 30}};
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
