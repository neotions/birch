#pragma once
#include <array>
#include <string>

namespace bittitan {
// Display names only. Key codes and device handling stay with the client.
struct Prompts {
    std::array<std::string, 10> picks{"1", "2", "3", "4", "5", "6", "7", "8", "9", "0"};
    std::array<std::string, 16> slots{"1", "2", "3", "4", "5", "6", "7", "8",
                                      "9", "0", "-", "=", "[", "]", "\\", ";"};
    std::string night{"N"}, freeLook{"Alt"}, track{"F"}, cycleTarget{"Q"};
    std::string grenade{"G"}, smoke{"H"};
    int grenadeSlot{};
    std::string thermal{"2"}, boom{"C"}, gunCycle{"X"}, optic{"X"}, orbit{"C"}, flare{"5"};
    bool pad{};
    std::string fire{"LMB"}, aim{"RMB"}, reload{"R"}, grapple{"E"}, boost{"C"}, camera{"V"},
        retry{"G"}, run{"Shift"}, deploy{"Tab"}, left{"A"}, right{"D"}, rise{"Space"}, dive{"Ctrl"};
    float bob{1.F};
    bool details{true};
    bool scoreboard{};
    int preview{-1}, cardFocus{-1};
    bool calling{}, callLocked{}, callReady{true};
};
} // namespace bittitan
