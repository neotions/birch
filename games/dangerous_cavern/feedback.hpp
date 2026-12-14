#pragma once

#include <algorithm>
#include <string>
#include <string_view>

namespace dangerous_cavern::campaign {

struct Feedback {
    enum Field : unsigned { suggestion, bug, message, send, back, count };
    static constexpr std::size_t limit = 800;
    Field category{suggestion}, focus{message};
    std::string draft;
    std::size_t caret{};
    bool selected{}, pending{}, delivered{};
    std::string_view notice;

    void choose(Field value) {
        if (pending)
            return;
        if (value == bug || value == suggestion)
            category = value;
        focus = message;
        notice = {};
        delivered = false;
    }
    void edit(std::string_view input) {
        if (pending || focus != message)
            return;
        delivered = false;
        if (input.size() > limit - (selected ? 0 : draft.size())) {
            notice = "Keep your message to 800 characters or fewer.";
            return;
        }
        // The native font atlas only displays printable ASCII. Do not send
        // anything the author couldn't review in the field.
        std::string text(input);
        for (auto &c : text) {
            if (c == '\n' || c == '\r' || c == '\t')
                c = ' ';
            if (c < ' ' || c > '~') {
                notice = "Use basic English letters, numbers and punctuation.";
                return;
            }
        }
        if (selected) {
            draft.clear();
            caret = 0;
            selected = false;
        }
        draft.insert(caret, text);
        caret += text.size();
        notice = {};
    }
    void erase(bool forward) {
        if (pending || focus != message)
            return;
        if (selected)
            edit({});
        else if (forward && caret < draft.size())
            draft.erase(caret, 1);
        else if (!forward && caret)
            draft.erase(--caret, 1);
        notice = {};
    }
    [[nodiscard]] bool valid() const {
        return draft.find_first_not_of(' ') != std::string::npos && draft.size() <= limit;
    }
    [[nodiscard]] std::string submit() {
        if (pending || !valid())
            return {};
        pending = true;
        delivered = false;
        notice = "Sending...";
        return std::string(category == bug ? "bug\n" : "suggestion\n") + draft + "\n";
    }
    void finish(std::string_view result) {
        if (!pending)
            return;
        pending = false;
        focus = message;
        if (result == "SENT") {
            draft.clear();
            caret = 0;
            selected = false;
            delivered = true;
            notice = "Received. Thank you for helping shape the game!";
        } else if (result == "LIMIT")
            notice = "Too many messages. Try again in a minute.";
        else if (result == "INVALID")
            notice = "Check your message and try again.";
        else if (result == "OFFLINE")
            notice = "Server offline. Your draft is still here.";
        else
            notice = "Delivery unconfirmed. Your draft is still here.";
    }
};

} // namespace dangerous_cavern::campaign
