#pragma once

#include "party_protocol.hpp"
#include "birch/save_slot.hpp"

#include <algorithm>
#include <filesystem>
#include <string>
#include <string_view>

namespace dangerous_cavern::campaign {

// Only the last display name is remembered here. The solo character has
// a different save and the server owns multiplayer progress.
class PlayerNamePreference {
  public:
    explicit PlayerNamePreference(const std::filesystem::path &profile)
        : slot_(profile.empty() ? profile : profile / "coop-name.sqlite3") {
        const auto read = slot_.read(version);
        if (read.snapshot && valid_player_name(read.snapshot->payload))
            name_ = read.snapshot->payload;
    }

    [[nodiscard]] std::string_view name() const noexcept { return name_; }

    void remember(std::string_view value) {
        if (!valid_player_name(value))
            return;
        name_ = value;
        const auto read = slot_.read(version);
        if (read.status == birch::SaveSlotStatus::missing ||
            (read.snapshot && read.snapshot->payload != name_))
            (void)slot_.replace(read, {version, name_});
    }

  private:
    static constexpr std::uint32_t version = 1;
    birch::SaveSlot slot_;
    std::string name_;
};

namespace menu_detail {

// Multiplayer always targets the configured server. The player's editable
// display name is separate from the verified account that owns their save.
struct EntryForm {
    explicit EntryForm(std::string_view previous = {}, std::string_view notice = {})
        : name(valid_player_name(previous) ? previous : std::string_view{}),
          replaceName(!name.empty()), error(notice) {}

    std::string name;
    bool replaceName;
    std::size_t cursor{};
    std::string_view error;

    static constexpr std::size_t accept = 1, back = 2;
    void focus(std::size_t index) {
        cursor = index;
        replaceName = cursor == 0 && !name.empty();
        error = {};
    }
    void move(bool previous) {
        focus((cursor + (previous ? back : 1U)) % (back + 1U));
    }
    void type(std::string_view text) {
        if (cursor != 0)
            return;
        if (text.empty() || !std::ranges::all_of(text, player_name_char)) {
            error = "Use letters, numbers, spaces, - or _.";
            return;
        }
        if ((replaceName ? 0U : name.size()) + text.size() > maxPlayerNameLength) {
            error = "Names can have up to 16 characters.";
            return;
        }
        if (replaceName)
            name.clear();
        replaceName = false;
        name.append(text);
        error = {};
    }
    void erase() {
        if (cursor != 0 || name.empty())
            return;
        if (replaceName)
            name.clear();
        else
            name.pop_back();
        replaceName = false;
        error = {};
    }
    void paste(std::string_view line) {
        if (cursor != 0)
            return;
        if (!valid_player_name(line)) {
            error = "Paste a player name with 1 to 16 characters.";
            return;
        }
        name.assign(line);
        replaceName = false;
        error = {};
    }
    [[nodiscard]] bool submit() {
        if (cursor == back)
            return false;
        if (!valid_player_name(name)) {
            focus(0);
            error = name.empty() ? "Enter your player name." : "Include a letter or number. Use single spaces between words.";
            return false;
        }
        if (cursor == accept)
            return true;
        // Enter in the text field focuses the button. Signing in takes an
        // explicit click or confirmation on Join with Discord.
        focus(accept);
        return false;
    }
};

} // namespace menu_detail
} // namespace dangerous_cavern::campaign
