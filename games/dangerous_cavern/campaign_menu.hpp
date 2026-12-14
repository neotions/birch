#pragma once

#ifdef _WIN32

#include "campaign_entry.hpp"
#include "campaign_lobby.hpp"
#include "title_menu.hpp"
#include "../../app/choice_form_screen.hpp"
#include "../../app/world_host.hpp"

#include <algorithm>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace dangerous_cavern::campaign {

struct LobbySelection {
    LobbyAction action{LobbyAction::back};
    std::string name{};
};

namespace menu_detail {

[[nodiscard]] inline bool closes(const SDL_Event &event, SDL_WindowID id) noexcept {
    return event.type == SDL_EVENT_QUIT ||
           (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED && event.window.windowID == id);
}

// All field and button hit tests use the same drawable coordinates as the title art.
struct EntryLayout {
    using Rect = birch::ui::ChoiceFormRect;
    Rect name, accept, back, server;

    explicit EntryLayout(const TitleLayout &layout) {
        const float s = layout.scale;
        name = layout.row(0);
        name.width = std::min(464.F * s, layout.width - 2.F * layout.left);
        accept = layout.row(EntryForm::accept);
        accept.y += 7.F * s;
        accept.width = (name.width - 8.F * s) * .62F;
        back = {accept.x + accept.width + 8.F * s, accept.y, name.width - accept.width - 8.F * s, accept.height};
        const auto right = name.x + name.width + 18.F * s;
        server = {right, name.y, 324.F * s, accept.y + accept.height - name.y};
        if (right + server.width > layout.width - layout.left) {
            server.x = name.x;
            server.y = accept.y + 88.F * s;
            server.width = name.width;
        }
    }
};

inline void draw_server(birch::DrawList &ui, const EntryLayout::Rect &r, float s, const ServerStatus &server) {
    using namespace birch;
    using namespace birch::ui;
    using State = ServerStatus::State;
    constexpr Color brass{.91F, .72F, .47F, 1.F}, ink{.95F, .94F, .91F, 1.F};
    const bool online = server.state == State::online;
    const bool checking = server.state == State::checking;
    const auto accent = online ? Color{.49F, .86F, .72F, 1.F}
                               : checking ? brass : Color{.96F, .62F, .52F, 1.F};
    const auto left = r.x + 16.F * s;
    const auto width = r.width - 32.F * s;
    hud_rounded_fill(ui, r.x, r.y, r.width, r.height, 7.F * s, ui_neutral(.54F, .39F));
    hud_rounded_fill(ui, r.x + s, r.y + s, r.width - 2.F * s, r.height - 2.F * s,
                     6.F * s, ui_neutral(.11F, .93F));
    ui.text(left, r.y + 12.F * s, "Current server", 1.55F * s, brass);
    auto endpoint = server.endpoint;
    if (endpoint.size() > 44)
        endpoint = endpoint.substr(0, 20) + "..." + endpoint.substr(endpoint.size() - 20);
    if (!endpoint.empty()) {
        const float scale = std::min(1.68F * s, width / std::max(1.F, ui.text_width(endpoint, 1.F)));
        ui.text(left, r.y + 39.F * s, endpoint, scale, ink);
    }
    const auto y = r.y + (endpoint.empty() ? 52.F : 70.F) * s;
    const auto label = online ? "Online" : checking ? "Checking..." :
                       server.state == State::mismatch ? "Wrong client version" :
                       server.state == State::helperMismatch ? "Check game files" : "Offline";
    hud_rounded_fill(ui, left, y + 3.F * s, 8.F * s, 8.F * s, 4.F * s, accent);
    ui.text(left + 15.F * s, y, label, 1.54F * s, accent);
    if (online) {
        // Draw the separator explicitly because the title's atlas is ASCII.
        const float after = left + 15.F * s + ui.text_width(label, 1.54F * s);
        hud_rounded_fill(ui, after + 9.F * s, y + 5.F * s, 4.F * s, 4.F * s, 2.F * s, ink);
        ui.text(after + 22.F * s, y, std::to_string(server.players) + "/" + std::to_string(server.capacity),
                1.54F * s, ink);
        const float step = 96.F * s / static_cast<float>(server.capacity);
        for (std::size_t i = 0; i < server.capacity; ++i) {
            const float x = left + width - step * static_cast<float>(server.capacity - i);
            hud_rounded_fill(ui, x + 3.F * s, y + 4.F * s, step - 3.F * s, 6.F * s, 2.F * s,
                             i < server.players ? accent : ui_neutral(.47F, .55F));
        }
    }
}

inline void draw_entry(birch::DrawList &ui, const TitleLayout &layout, const EntryForm &form,
                       const ServerStatus &server) {
    using namespace birch;
    using namespace birch::ui;
    const EntryLayout fields{layout};
    const auto s = layout.scale;
    draw_server(ui, fields.server, s, server);
    constexpr Color ink{.95F, .94F, .91F, 1.F}, quiet{.71F, .75F, .80F, 1.F}, brass{.91F, .72F, .47F, 1.F};
    const auto frame = [&](const auto &r, bool focused) {
        hud_rounded_fill(ui, r.x, r.y, r.width, r.height, 7.F * s, focused ? brass : ui_neutral(.54F, .39F));
        hud_rounded_fill(ui, r.x + s, r.y + s, r.width - 2.F * s, r.height - 2.F * s,
                         6.F * s, ui_neutral(.12F, .92F));
    };
    const auto &name = fields.name;
    frame(name, form.cursor == 0);
    ui.text(name.x + 14.F * s, name.y + 14.F * s, "Name", 1.55F * s, brass);
    const auto text = form.name.empty() ? std::string{"Type your name"} : form.name;
    const auto nameScale = std::min(1.85F * s, (name.width - 126.F * s) / std::max(1.F, ui.text_width(text, 1.F)));
    const auto x = name.x + 108.F * s;
    if (form.cursor == 0 && form.replaceName)
        ui.rect(x - 3.F * s, name.y + 8.F * s, ui.text_width(text, nameScale) + 6.F * s, 27.F * s,
                {.29F, .43F, .56F, .9F});
    ui.text(x, name.y + 13.F * s, text, nameScale, form.name.empty() ? quiet : ink);
    if (form.cursor == 0 && !form.replaceName)
        ui.rect(x + ui.text_width(form.name, nameScale) + s, name.y + 12.F * s, 1.5F * s, 19.F * s, brass);
    const auto button = [&](const auto &r, const std::string &label, bool focused, bool primary) {
        frame(r, focused);
        const auto size = std::min(1.8F * s, (r.width - 18.F * s) / std::max(1.F, ui.text_width(label, 1.F)));
        ui.text(r.x + (r.width - ui.text_width(label, size)) * .5F, r.y + 13.F * s, label, size,
                primary ? brass : ink);
    };
    button(fields.accept, server.version_mismatch() ? "Version mismatch" : "Join with Discord",
           form.cursor == EntryForm::accept && !server.version_mismatch(), !server.version_mismatch());
    button(fields.back, "Back", form.cursor == EntryForm::back, false);
    const auto hint = form.error.empty() ? std::string_view{"1-16 characters   A-Z, 0-9, spaces, - and _"} : form.error;
    const auto size = std::min(1.53F * s, (layout.width - 2.F * layout.left) / std::max(1.F, ui.text_width(hint, 1.F)));
    ui.text(fields.accept.x, fields.accept.y + 57.F * s, std::string(hint), size,
            form.error.empty() ? quiet : Color{1.F, .65F, .52F, 1.F});
}

inline void draw_screen(birch::Renderer &renderer, std::string_view gameVersion, std::string_view heading,
                        std::string_view detail, const EntryForm *form = nullptr, const ServerStatus &server = {}) {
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
    if (!detail.empty()) {
        const auto size = std::min(1.55F * s, (width - 2.F * x) / std::max(1.F, ui.text_width(detail, 1.F)));
        ui.text(x, y + 116.F * s, std::string(detail), size, brass);
    }
    if (form)
        draw_entry(ui, layout, *form, server);
    ui.text_style = DrawList::TextStyle::personal;
    ui.text(x, height - 29.F * s, std::string(gameVersion), 1.33F * s, quiet);
    renderer.draw({{0, 0, 0}, {0, 0, 1}, 78.F, 48.F}, {}, ui);
}

inline void draw_entry_screen(birch::Renderer &renderer, std::string_view gameVersion, const EntryForm &form,
                              const ServerStatus &server) {
    std::string detail{"Discord opens in your browser. Your character and location are saved here."};
    if (server.version_mismatch()) {
        const bool helper = server.state == ServerStatus::State::helperMismatch;
        detail = "Client " + std::string(gameVersion) + (helper ? "   /   Account helper " : "   /   Server ");
        detail += server.version;
        detail += helper ? "    Update the full game on itch.io." :
                  server.version == "legacy" ? "    Please wait for the server update." :
                  "    Check for updates on itch.io.";
    }
    draw_screen(renderer, gameVersion, "Multiplayer", detail, &form, server);
}

[[nodiscard]] inline LobbySelection entry_form(birch::Renderer &renderer, birch::app::WorldGamepad &gamepad,
                                                std::string_view gameVersion, std::string_view previousName,
                                                std::string_view notice) {
    auto *const window = renderer.window();
    const auto id = SDL_GetWindowID(window);
    EntryForm form{previousName, notice};
    ServerStatusProbe server;
    const bool typing = SDL_StartTextInput(window);
    if (!typing)
        form.error = "Text entry unavailable. Go back and try again.";
    std::optional<LobbySelection> done;
    const auto accept = [&] {
        if (!server.poll(maxAccountParty, true).version_mismatch() && form.submit())
            done = LobbySelection{LobbyAction::joinInvite, std::move(form.name)};
    };
    while (!done) {
        SDL_Event event;
        while (!done && SDL_PollEvent(&event)) {
            if (closes(event, id)) {
                done = LobbySelection{LobbyAction::closeWindow};
                break;
            }
            gamepad.translate(event, true);
            if (event.type == SDL_EVENT_TEXT_INPUT && event.text.windowID == id && event.text.text) {
                form.type(event.text.text);
            } else if (event.type == SDL_EVENT_KEY_DOWN &&
                       (event.key.windowID == id || event.key.windowID == 0U)) {
                const auto key = event.key.scancode;
                const bool ctrl = (event.key.mod & SDL_KMOD_CTRL) != 0;
                if (key == SDL_SCANCODE_BACKSPACE)
                    form.erase();
                else if (event.key.repeat)
                    continue;
                else if (key == SDL_SCANCODE_ESCAPE)
                    done = LobbySelection{};
                else if (ctrl && key == SDL_SCANCODE_V && form.cursor == 0) {
                    if (auto *clipboard = SDL_GetClipboardText()) {
                        form.paste(clipboard);
                        SDL_free(clipboard);
                    }
                } else if (ctrl && key == SDL_SCANCODE_A && form.cursor == 0)
                    form.focus(0);
                else if (key == SDL_SCANCODE_TAB || key == SDL_SCANCODE_UP || key == SDL_SCANCODE_DOWN)
                    form.move(key == SDL_SCANCODE_UP || (key == SDL_SCANCODE_TAB && (event.key.mod & SDL_KMOD_SHIFT)));
                else if (form.cursor >= EntryForm::accept && (key == SDL_SCANCODE_LEFT || key == SDL_SCANCODE_RIGHT))
                    form.move(key == SDL_SCANCODE_LEFT);
                else if (key == SDL_SCANCODE_RETURN || key == SDL_SCANCODE_KP_ENTER ||
                         (key == SDL_SCANCODE_SPACE && form.cursor >= EntryForm::accept)) {
                    if (form.cursor == EntryForm::back)
                        done = LobbySelection{};
                    else
                        accept();
                }
            } else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && event.button.windowID == id &&
                       event.button.button == SDL_BUTTON_LEFT) {
                int w{}, h{};
                if (!SDL_GetWindowSize(window, &w, &h) || w <= 0 || h <= 0)
                    continue;
                const TitleLayout layout{static_cast<float>(renderer.width()), static_cast<float>(renderer.height())};
                const EntryLayout fields{layout};
                const auto x = event.button.x * layout.width / static_cast<float>(w);
                const auto y = event.button.y * layout.height / static_cast<float>(h);
                if (fields.name.contains(x, y))
                    form.focus(0);
                else if (fields.accept.contains(x, y)) {
                    form.focus(EntryForm::accept);
                    accept();
                } else if (fields.back.contains(x, y))
                    done = LobbySelection{};
            }
        }
        if (!done) {
            draw_entry_screen(renderer, gameVersion, form, server.poll(maxAccountParty, true));
            SDL_Delay(16);
        }
    }
    if (typing)
        SDL_StopTextInput(window);
    return std::move(*done);
}

} // namespace menu_detail

} // namespace dangerous_cavern::campaign

#endif
