#pragma once

#include "disciplines.hpp"
#include "provisions.hpp"

#include <algorithm>
#include <string>

namespace dangerous_cavern {

// Presentation only. No player-supplied strings, coordinates or account identifiers.
struct CavernActivity {
    Discipline discipline{};
    unsigned level{}, areaPlayers{}; // zero in solo, otherwise connected in the same area
    Work work{};
    bool cave{}, hart{}, realm{};
    friend bool operator==(const CavernActivity &, const CavernActivity &) = default;

    [[nodiscard]] std::string details() const {
        if (!level)
            return "At the main menu";
        if (realm)
            return "Exploring Strange Dimension";
        if (cave)
            return hart ? "Facing the Hollow Hart" : "Exploring Knockwater Cave";
        switch (work) {
        case Work::idle:
            return "Exploring Birch Brook";
        case Work::cutting:
        case Work::split:
            return "Woodcutting in Birch Brook";
        case Work::pan:
            return "Cooking in Birch Brook";
        default:
            return "Fishing in Birch Brook";
        }
    }
    [[nodiscard]] std::string state() const {
        if (!level)
            return "Choosing an adventure";
        const auto id = static_cast<unsigned>(discipline);
        const auto label =
            id && id <= disciplineChoices.size() ? disciplineChoices[id - 1].label : "Adventurer";
        return (areaPlayers ? "Co-op  /  " : "Solo  /  ") + std::string(label) + "  /  Level " +
               std::to_string(level);
    }
};

struct ActivitySink {
    virtual ~ActivitySink() = default;
    virtual void observe(CavernActivity view) = 0;
};
} // namespace dangerous_cavern
