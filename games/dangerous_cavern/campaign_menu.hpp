#pragma once

#ifdef _WIN32

#include "campaign_lobby.hpp"
#include "title_menu.hpp"
#include "../../app/choice_form_screen.hpp"
#include "../../app/world_host.hpp"

#include <array>
#include <span>
#include <string>
#include <string_view>

namespace dangerous_cavern::campaign {

struct LobbySelection {
    LobbyAction action{LobbyAction::back};
    std::string invite;
};

namespace menu_detail {

struct MenuItem { LobbyAction action; std::string_view label; };

[[nodiscard]] inline bool closes(const SDL_Event &event, SDL_WindowID id) noexcept {
    return event.type == SDL_EVENT_QUIT ||
           (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED && event.window.windowID == id);
}

inline void append_invite(std::string &invite, std::string_view input) {
    for (const auto c : input) {
        if (invite.size() == 128)
            return;
        if (c >= '!' && c <= '~')
            invite.push_back(c);
    }
}

inline void draw_screen(birch::Renderer &renderer, std::string_view gameVersion, std::string_view heading,
                        std::string_view detail, std::span<const MenuItem> items = {}, std::size_t cursor = {},
                        const std::string *invite = nullptr) {
    using namespace birch;
    using namespace birch::ui;
    const TitleLayout layout{static_cast<float>(renderer.width()), static_cast<float>(renderer.height())};
    const auto [width, height, s, x, y] = layout;
    DrawList ui;
    title_art::Backdrop(ui, width, height).paint();
    ui.text_style = DrawList::TextStyle::modern;
    constexpr Color ink{.95F, .94F, .91F, 1.F}, quiet{.71F, .75F, .80F, 1.F}, brass{.91F, .72F, .47F, 1.F};
    ui.rect(x, y - 9.F * s, 39.F * s, 2.F * s, brass);
    ui.text(x, y + 5.F * s, "Dangerous Cavern", 3.4F * s, quiet);
    ui.text(x, y + 48.F * s, std::string(heading), 5.7F * s, ink);
    if (!detail.empty())
        ui.text(x, y + 116.F * s, std::string(detail), 1.55F * s, brass);
    for (std::size_t index = 0; index < items.size(); ++index) {
        const auto r = layout.row(index);
        const auto focus = index == cursor;
        hud_rounded_fill(ui, r.x, r.y, r.width, r.height, 7.F * s, focus ? brass : ui_neutral(.54F, .39F));
        hud_rounded_fill(ui, r.x + s, r.y + s, r.width - 2.F * s, r.height - 2.F * s,
                         6.F * s, ui_neutral(.11F, .86F));
        ui.text(r.x + 22.F * s, r.y + 13.F * s, std::string(items[index].label), 1.96F * s, focus ? ink : quiet);
    }
    if (invite) {
        const auto r = layout.row(0);
        const auto fieldWidth = std::min(620.F * s, width - 2.F * x);
        hud_rounded_fill(ui, r.x, r.y, fieldWidth, r.height, 7.F * s, brass);
        hud_rounded_fill(ui, r.x + s, r.y + s, fieldWidth - 2.F * s, r.height - 2.F * s,
                         6.F * s, ui_neutral(.12F, .92F));
        ui.text(r.x + 14.F * s, r.y + 13.F * s, invite->empty() ? "Local invite URI" : *invite,
                1.55F * s, invite->empty() ? quiet : ink);
        ui.text(x, r.y + 58.F * s, "Ctrl+V Paste    Enter Join    Esc Back", 1.55F * s, quiet);
    }
    ui.text_style = DrawList::TextStyle::personal;
    ui.text(x, height - 29.F * s, std::string(gameVersion), 1.33F * s, quiet);
    renderer.draw({{0, 0, 0}, {0, 0, 1}, 78.F, 48.F}, {}, ui);
}

[[nodiscard]] inline LobbySelection invite_form(birch::Renderer &renderer, std::string_view gameVersion) {
    auto *const window = renderer.window();
    if (!SDL_StartTextInput(window))
        return {};
    const auto id = SDL_GetWindowID(window);
    auto submit = LobbySelection{};
    std::string invite;
    bool choosing = true;
    while (choosing) {
        SDL_Event event;
        while (choosing && SDL_PollEvent(&event)) {
            if (closes(event, id)) {
                submit.action = LobbyAction::closeWindow;
                choosing = false;
            } else if (event.type == SDL_EVENT_TEXT_INPUT && event.text.windowID == id && event.text.text) {
                append_invite(invite, event.text.text);
            } else if (event.type == SDL_EVENT_KEY_DOWN && event.key.windowID == id) {
                const auto key = event.key.scancode;
                if (key == SDL_SCANCODE_ESCAPE) {
                    choosing = false;
                } else if (key == SDL_SCANCODE_BACKSPACE && !invite.empty()) {
                    invite.pop_back();
                } else if (key == SDL_SCANCODE_V && !event.key.repeat && (event.key.mod & SDL_KMOD_CTRL) != 0) {
                    if (auto *clipboard = SDL_GetClipboardText()) {
                        invite.clear();
                        append_invite(invite, clipboard);
                        SDL_free(clipboard);
                    }
                } else if ((key == SDL_SCANCODE_RETURN || key == SDL_SCANCODE_KP_ENTER) && !invite.empty()) {
                    submit = {LobbyAction::joinInvite, std::move(invite)};
                    choosing = false;
                }
            }
        }
        if (choosing) {
            draw_screen(renderer, gameVersion, "Join Invite", "Paste the invite from your local host.", {}, 0, &invite);
            SDL_Delay(16);
        }
    }
    SDL_StopTextInput(window);
    return submit;
}

[[nodiscard]] inline LobbySelection choose_option(birch::Renderer &renderer, birch::app::WorldGamepad &gamepad,
                                                   std::string_view gameVersion, bool ownsHost,
                                                   std::string_view notice) {
    using enum LobbyAction;
    constexpr std::array withoutHost{MenuItem{hostLocal, "Host Local"}, MenuItem{joinInvite, "Join Invite"},
                                     MenuItem{back, "Back"}};
    constexpr std::array withHost{MenuItem{hostLocal, "Host Local"}, MenuItem{joinInvite, "Join Invite"},
                                  MenuItem{copyInvite, "Copy Invite"}, MenuItem{stopHost, "Stop Local Host"},
                                  MenuItem{back, "Back"}};
    const auto items = ownsHost ? std::span<const MenuItem>{withHost} : std::span<const MenuItem>{withoutHost};
    auto *const window = renderer.window();
    const auto id = SDL_GetWindowID(window);
    std::size_t cursor{};
    for (;;) {
        std::optional<LobbyAction> action;
        SDL_Event event;
        while (!action && SDL_PollEvent(&event)) {
            if (closes(event, id))
                return {closeWindow, {}};
            gamepad.translate(event, true);
            if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat &&
                (event.key.windowID == id || event.key.windowID == 0U)) {
                const auto key = event.key.scancode;
                if (key == SDL_SCANCODE_ESCAPE)
                    return {};
                if (key == SDL_SCANCODE_RETURN || key == SDL_SCANCODE_KP_ENTER || key == SDL_SCANCODE_SPACE)
                    action = items[cursor].action;
                const bool backwards = key == SDL_SCANCODE_UP || key == SDL_SCANCODE_LEFT ||
                    (key == SDL_SCANCODE_TAB && (event.key.mod & SDL_KMOD_SHIFT) != 0);
                if (backwards || key == SDL_SCANCODE_DOWN || key == SDL_SCANCODE_RIGHT || key == SDL_SCANCODE_TAB)
                    cursor = (cursor + (backwards ? items.size() - 1 : 1)) % items.size();
            } else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && event.button.windowID == id &&
                       event.button.button == SDL_BUTTON_LEFT) {
                int w{}, h{};
                const TitleLayout layout{static_cast<float>(renderer.width()), static_cast<float>(renderer.height())};
                if (SDL_GetWindowSize(window, &w, &h) && w > 0 && h > 0) {
                    const auto x = event.button.x * layout.width / static_cast<float>(w);
                    const auto y = event.button.y * layout.height / static_cast<float>(h);
                    for (std::size_t index = 0; index < items.size(); ++index)
                        if (layout.row(index).contains(x, y))
                            action = items[index].action;
                }
            }
        }
        if (action) {
            if (*action != joinInvite)
                return {*action, {}};
            auto selection = invite_form(renderer, gameVersion);
            if (selection.action != back)
                return selection;
        }
        draw_screen(renderer, gameVersion, "Co-op", notice, items, cursor);
        SDL_Delay(16);
    }
}

} // namespace menu_detail

} // namespace dangerous_cavern::campaign

#endif
