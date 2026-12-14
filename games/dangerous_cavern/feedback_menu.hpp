#pragma once
#ifdef _WIN32
#include "campaign_menu.hpp"
#include "feedback.hpp"

namespace dangerous_cavern::campaign::menu_detail {

struct FeedbackLayout {
    using Rect = birch::ui::ChoiceFormRect;
    float width, height, s, x, y;
    std::array<Rect, Feedback::count> fields;
    explicit FeedbackLayout(const birch::Renderer &r)
        : width(static_cast<float>(r.width())), height(static_cast<float>(r.height())),
          s(std::min({width / 760.F, height / 540.F, 1.5F})), x((width - 612 * s) / 2),
          y((height - 426 * s) / 2), fields{Rect{x, y + 64 * s, 301 * s, 40 * s},
                                            Rect{x + 311 * s, y + 64 * s, 301 * s, 40 * s},
                                            Rect{x, y + 116 * s, 612 * s, 178 * s},
                                            Rect{x + 410 * s, y + 383 * s, 202 * s, 43 * s},
                                            Rect{x, y + 383 * s, 120 * s, 43 * s}} {}
};

inline void draw_feedback(birch::Renderer &renderer, const Feedback &form,
                          ServerStatus::State status) {
    using namespace birch;
    using namespace birch::ui;
    using State = ServerStatus::State;
    const auto [width, height, s, x, y, fields] = FeedbackLayout(renderer);
    const bool online = status == State::online;
    const bool canSend = online && form.valid() && !form.pending;
    constexpr Color ink{.96F, .94F, .89F, 1}, quiet{.73F, .77F, .8F, 1}, brass{.95F, .76F, .49F, 1},
        mint{.62F, .88F, .7F, 1}, muted{.53F, .56F, .6F, 1};
    DrawList ui;
    ui.text_style = DrawList::TextStyle::modern;
    ui.backdrop = 1;
    ui.rect(0, 0, width, height, {.015F, .023F, .04F, .42F});
    hud_rounded_fill(ui, x - 32 * s, y - 28 * s, 676 * s, 482 * s, 14 * s,
                     {.045F, .058F, .073F, .96F});
    ui.text(x, y, "Feedback", 4.15F * s, ink);
    const std::string connection = online                      ? "Server online"
                                   : status == State::checking ? "Checking server"
                                                               : "Server offline";
    ui.text(x + 612 * s - ui.text_width(connection, 1.63F * s), y + 15 * s, connection, 1.63F * s,
            online ? mint : quiet);
    const auto frame = [&](Feedback::Field field, const std::string &label, bool selected,
                           Color color) {
        const auto &r = fields[field];
        const bool focus = form.focus == field;
        hud_rounded_fill(ui, r.x, r.y, r.width, r.height, 7 * s,
                         focus ? brass : ui_neutral(.47F, .56F));
        hud_rounded_fill(ui, r.x + s, r.y + s, r.width - 2 * s, r.height - 2 * s, 6 * s,
                         selected ? Color{.27F, .225F, .17F, 1} : ui_neutral(.09F, .99F));
        if (!label.empty())
            ui.text(r.x + (r.width - ui.text_width(label, 1.83F * s)) * .5F, r.y + 12 * s, label,
                    1.83F * s, color);
    };
    frame(Feedback::suggestion, "Suggestion", form.category == Feedback::suggestion,
          form.category == Feedback::suggestion ? brass : quiet);
    frame(Feedback::bug, "Bug report", form.category == Feedback::bug,
          form.category == Feedback::bug ? brass : quiet);
    frame(Feedback::message, "", false, ink);
    const auto &box = fields[Feedback::message];
    const float font = 1.85F * s;
    if (form.draft.empty()) {
        ui.text(x + 16 * s, box.y + 14 * s,
                form.category == Feedback::bug
                    ? "What happened? Where were you, and what did you try?"
                    : "What would you like to change or add?",
                font, muted);
    }

    // Wrap long words too. Only the seven lines around the insertion point are visible.
    std::vector<std::size_t> lines{0};
    float advance = 0;
    const std::string_view text = form.draft;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const float glyph = ui.text_width(text.substr(i, 1), font);
        if (advance + glyph > box.width - 32 * s) {
            const auto space = text.rfind(' ', i - 1);
            const auto start = space != text.npos && space > lines.back() ? space + 1 : i;
            lines.push_back(start);
            advance = ui.text_width(text.substr(start, i - start), font);
        }
        advance += glyph;
    }
    const auto line = static_cast<std::size_t>(
        std::upper_bound(lines.begin(), lines.end(), form.caret) - lines.begin() - 1);
    const auto first = line > 6 ? line - 6 : 0;
    for (auto i = first; i < lines.size() && i < first + 7; ++i) {
        const auto end = i + 1 < lines.size() ? lines[i + 1] : text.size();
        const auto part = text.substr(lines[i], end - lines[i]);
        const float top = box.y + (14.F + 22.F * static_cast<float>(i - first)) * s;
        if (form.selected)
            ui.rect(x + 16 * s, top - s, ui.text_width(part, font), 21 * s, {.21F, .36F, .49F, 1});
        ui.text(x + 16 * s, top, std::string(part), font, ink);
        if (i == line && form.focus == Feedback::message && !form.selected && !form.pending)
            ui.rect(x + 14 * s + ui.text_width(text.substr(lines[i], form.caret - lines[i]), font),
                    top, 1.6F * s, 18 * s, brass);
    }
    const auto count = std::to_string(text.size()) + " / 800";
    ui.text(x + 612 * s - ui.text_width(count, 1.5F * s), y + 306 * s, count, 1.5F * s, quiet);
    ui.text(x, y + 306 * s, "Sends your message and game version. Leave out personal details.",
            1.54F * s, quiet);
    const std::string notice =
        form.notice.empty()
            ? (online ? "Ctrl + Enter to send" : "You can send when the server is online.")
            : std::string(form.notice);
    ui.text(x, y + 341 * s, notice, 1.7F * s, form.delivered ? mint : brass);
    frame(Feedback::back, "Back", false, quiet);
    frame(Feedback::send, form.pending ? "Sending..." : "Send", canSend, canSend ? brass : muted);
    renderer.draw({{0, 0, 0}, {0, 0, 1}, 78.F, 48.F}, {}, ui);
}

inline bool feedback_menu(birch::Renderer &renderer, birch::app::WorldGamepad &gamepad,
                          Feedback &form) {
    using State = ServerStatus::State;
    auto *window = renderer.window();
    const auto id = SDL_GetWindowID(window);
    AccountProcess helper;
    ServerStatusProbe probe;
    using Clock = std::chrono::steady_clock;
    Clock::time_point deadline{};
    bool done = false, keepPlaying = true;
    const bool typing = SDL_StartTextInput(window);
    if (!typing)
        form.notice = "Keyboard input unavailable. Try pasting with Ctrl + V.";
    while (!done) {
        const auto state = probe.poll(maxAccountParty).state;
        if (form.pending) {
            std::string error;
            if (auto reply = helper.read_line(error))
                form.finish(*reply);
            else if (!error.empty() || Clock::now() >= deadline)
                form.finish("UNAVAILABLE");
            if (!form.pending)
                helper.stop();
        }
        const auto activate = [&](Feedback::Field field) {
            if (field == Feedback::back) {
                done = true;
                return;
            }
            if (form.pending)
                return;
            if (field != Feedback::send) {
                form.choose(field);
                return;
            }
            if (state != State::online) {
                form.notice = "Wait for the server to come online.";
                return;
            }
            const auto request = form.submit();
            if (request.empty()) {
                form.notice = "Write a message first.";
                form.focus = Feedback::message;
                return;
            }
            deadline = Clock::now() + std::chrono::seconds(9);
            if (!helper.launch(AccountProcess::Command::feedback) ||
                !helper.write_request(request)) {
                helper.stop();
                form.finish("UNAVAILABLE");
            } else
                helper.finish_input();
        };
        SDL_Event e;
        while (!done && SDL_PollEvent(&e)) {
            if (closes(e, id)) {
                done = true;
                keepPlaying = false;
                break;
            }
            gamepad.translate(e, true);
            if (e.type == SDL_EVENT_TEXT_INPUT && e.text.windowID == id && e.text.text)
                form.edit(e.text.text);
            if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.windowID == id &&
                e.button.button == SDL_BUTTON_LEFT) {
                int w{}, h{};
                if (!SDL_GetWindowSize(window, &w, &h) || w <= 0 || h <= 0)
                    continue;
                const FeedbackLayout layout(renderer);
                for (unsigned i = 0; i < Feedback::count; ++i) {
                    if (layout.fields[i].contains(e.button.x * layout.width / static_cast<float>(w),
                                                  e.button.y * layout.height /
                                                      static_cast<float>(h))) {
                        activate(static_cast<Feedback::Field>(i));
                        break;
                    }
                }
            }
            if (e.type != SDL_EVENT_KEY_DOWN || (e.key.windowID != id && e.key.windowID != 0))
                continue;
            const auto key = e.key.scancode;
            const bool ctrl = (e.key.mod & SDL_KMOD_CTRL) != 0;
            if (key == SDL_SCANCODE_ESCAPE) {
                done = true;
                break;
            }
            if (form.pending)
                continue;
            if (key == SDL_SCANCODE_BACKSPACE || key == SDL_SCANCODE_DELETE)
                form.erase(key == SDL_SCANCODE_DELETE);
            else if (form.focus == Feedback::message &&
                     (key == SDL_SCANCODE_LEFT || key == SDL_SCANCODE_RIGHT ||
                      key == SDL_SCANCODE_HOME || key == SDL_SCANCODE_END)) {
                form.selected = false;
                if (key == SDL_SCANCODE_HOME)
                    form.caret = 0;
                if (key == SDL_SCANCODE_END)
                    form.caret = form.draft.size();
                if (key == SDL_SCANCODE_LEFT && form.caret)
                    --form.caret;
                if (key == SDL_SCANCODE_RIGHT && form.caret < form.draft.size())
                    ++form.caret;
            } else if (e.key.repeat)
                continue;
            else if (ctrl && key == SDL_SCANCODE_A && form.focus == Feedback::message)
                form.selected = true;
            else if (ctrl && key == SDL_SCANCODE_V && form.focus == Feedback::message) {
                if (auto *clip = SDL_GetClipboardText()) {
                    form.edit(clip);
                    SDL_free(clip);
                }
            } else if (key == SDL_SCANCODE_TAB || key == SDL_SCANCODE_UP ||
                       key == SDL_SCANCODE_DOWN || key == SDL_SCANCODE_LEFT ||
                       key == SDL_SCANCODE_RIGHT) {
                const bool prev = key == SDL_SCANCODE_UP || key == SDL_SCANCODE_LEFT ||
                                  (key == SDL_SCANCODE_TAB && (e.key.mod & SDL_KMOD_SHIFT));
                form.focus = static_cast<Feedback::Field>(
                    (form.focus + (prev ? Feedback::count - 1 : 1)) % Feedback::count);
                form.selected = false;
            } else if (key == SDL_SCANCODE_RETURN || key == SDL_SCANCODE_KP_ENTER) {
                if (ctrl)
                    activate(Feedback::send);
                else if (form.focus == Feedback::message)
                    form.focus = Feedback::send;
                else
                    activate(form.focus);
            }
        }
        if (!done) {
            draw_feedback(renderer, form, state);
            SDL_Delay(16);
        }
    }
    if (typing)
        SDL_StopTextInput(window);
    if (form.pending)
        form.finish("UNAVAILABLE");
    return keepPlaying;
}
} // namespace dangerous_cavern::campaign::menu_detail
#endif
