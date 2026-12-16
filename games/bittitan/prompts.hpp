#pragma once
#include <array>
#include <string>

namespace bittitan {
// Display names only. Key codes and device handling stay with the client.
struct Prompts {
    std::array<std::string, 6> slots{"1", "2", "3", "4", "5", "6"};
    std::string fire{"LMB"}, aim{"RMB"}, reload{"R"}, grapple{"E"}, boost{"C"}, camera{"V"},
        retry{"G"}, run{"Shift"}, deploy{"Tab"}, left{"A"}, right{"D"}, rise{"Space"}, dive{"Ctrl"};
    float bob{1.F};
    bool details{true};
};
} // namespace bittitan
