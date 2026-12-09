#pragma once

#include "birch/weather.hpp"

#include <cstdint>
#include <string>
#include <string_view>

namespace birch::app {

// The calendar can jump independently of physics ticks, animations and cooldowns.
class WorldConsole {
  public:
    bool open{};

    void type(std::string_view chars) {
        for (const auto ch : chars)
            if (line_.size() < capacity && ch >= ' ' && ch <= '~' && ch != '`' && ch != '~')
                line_ += ch;
    }
    void backspace() { if (!line_.empty()) line_.pop_back(); }
    void clear_input() { line_.clear(); }
    [[nodiscard]] const std::string &line() const noexcept { return line_; }
    [[nodiscard]] std::string_view feedback() const noexcept { return feedback_; }

    void submit(WorldClock &clock, std::uint64_t ticks, bool fixedTime) {
        const auto first = line_.find_first_not_of(' ');
        if (first == std::string::npos)
            return;
        const auto last = line_.find_last_not_of(' ');
        const auto command = std::string_view{line_}.substr(first, last - first + 1);
        const bool day = command == "time set day";
        if (!day && command != "time set night") {
            feedback_ = "Unknown command. Use: time set day or time set night";
        } else if (fixedTime) {
            feedback_ = "Time is locked in this world.";
        } else if (clock.set_hour(ticks, day ? 8U : 22U)) {
            feedback_ = day ? "Time set to 08:00." : "Time set to 22:00.";
        }
        line_.clear();
    }

  private:
    static constexpr std::size_t capacity = 40;
    std::string line_;
    std::string_view feedback_;
};

} // namespace birch::app
