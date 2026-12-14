#pragma once

#include "birch/world_scene.hpp"

#include <array>
#include <vector>

namespace dangerous_cavern::knockwater {
using birch::CellCoord;
using birch::Vec3;

inline constexpr birch::WorldBounds bounds{{0, 0, 0}, {1536, 576, 1152}};

// Metres at sole height. The dry traverse includes the released trunk. The
// connecting passages and side routes belong to the same packed volume.
inline constexpr std::array route{
    // The Swallow (0–6)
    Vec3{36, 166, 108}, Vec3{66, 164, 107}, Vec3{83, 161, 85}, Vec3{115, 158, 85},
    Vec3{135, 158, 114}, Vec3{163, 155, 131}, Vec3{184, 152, 128},
    // The Flutes and Fishery (7–17)
    Vec3{203, 152, 121}, Vec3{226, 149, 85}, Vec3{247, 147, 76}, Vec3{271, 147, 76},
    Vec3{288, 144, 102}, Vec3{317, 144, 121}, Vec3{355, 144, 121}, Vec3{362, 142, 99},
    Vec3{382, 140, 80}, Vec3{401, 140, 102}, Vec3{418, 140, 105},
    // Sunken Cathedral (18–28). The cage cuts the east loop and rejoins at 23.
    Vec3{442, 140, 105}, Vec3{454, 135, 131}, Vec3{451, 135, 170}, Vec3{431, 129, 181},
    Vec3{413, 124, 158}, Vec3{410, 124, 140}, Vec3{381, 118, 134}, Vec3{370, 108, 172},
    Vec3{387, 99, 195}, Vec3{406, 94, 192}, Vec3{406, 94, 220},
    // Whalefall (29–37)
    Vec3{394, 94, 220}, Vec3{370, 94, 240}, Vec3{324, 90, 240}, Vec3{306, 89, 210},
    Vec3{268, 89, 210}, Vec3{233, 84, 185}, Vec3{189, 81, 185}, Vec3{157, 81, 212},
    Vec3{127, 79, 212},
    // Hanging Wood (38–47)
    Vec3{104, 79, 220}, Vec3{78, 75, 246}, Vec3{67, 73, 266}, Vec3{99, 70, 295}, Vec3{143, 70, 295},
    Vec3{165, 64, 266}, Vec3{186, 60, 245}, Vec3{215, 60, 245}, Vec3{242, 56, 263},
    Vec3{267, 56, 263},
    // The Tarn (48–52)
    Vec3{297, 53, 263}, Vec3{333, 48, 283}, Vec3{364, 44, 273}, Vec3{364, 39, 245},
    Vec3{381, 36, 245}};
inline constexpr Vec3 spawn = route.front();
inline constexpr float spawnYaw = 1.60F;
inline constexpr Vec3 exit{34, 166, 106};
inline constexpr Vec3 fishery = route[17];
inline constexpr Vec3 oldKnock{448, 140, 73};
inline constexpr std::array knockBanks{Vec3{438, 140, 73}, Vec3{458, 140, 73}};
inline constexpr Vec3 skipTop{443, 140, 108};
inline constexpr Vec3 skipBottom{411, 124, 138};
inline constexpr Vec3 logJam{406, 94, 175};
inline constexpr std::array farBank{Vec3{398, 94, 192}, Vec3{398, 94, 175}, logJam};
// Whole voxels. One guarded transaction places or removes the spanning trunk.
inline constexpr CellCoord spanStart{1217, 281, 599};
inline constexpr int spanWidth = 3, spanLength = 40;
inline constexpr std::array cacheSites{Vec3{228, 145, 139}, Vec3{379, 118, 124},
                                       Vec3{267, 85, 235}, Vec3{119, 74, 319}};
inline constexpr Vec3 chute{443, 140, 104};
inline constexpr Vec3 timber{336, 144, 120};
inline constexpr Vec3 plate{137, 80, 211};
inline constexpr Vec3 roots{254, 56, 263};
inline constexpr Vec3 hart{400, 36, 245};
inline constexpr Vec3 gate{434, 36, 245};
inline constexpr Vec3 portal{477, 24, 245};
inline constexpr Vec3 entranceShortcut{36, 166, 110};
inline constexpr Vec3 portalShortcut{473, 24, 249};
inline constexpr Vec3 overlook{269, 56, 265};
inline constexpr Vec3 huntStart = route[51], huntLanding = route[52];
inline constexpr std::array checkpoints{spawn, route[6], fishery, route[28], route[37], route[47]};
inline constexpr std::array camps{route[2],  route[4],  route[8],  route[10], route[13],
                                  route[19], route[22], route[27], route[30], route[33],
                                  route[35], route[40], route[44], route[46]};
inline constexpr std::array fins{Vec3{390, 36, 243}, Vec3{410, 36, 247}};
inline constexpr Vec3 cover(std::size_t i, int sign) noexcept {
    constexpr std::array zSign{1, -1, 1, -1, 1, -1, 1, -1, 1, -1, 1, 1, 1, -1};
    const auto offset = i == 11 ? Vec3{6, 0, 1} : Vec3{4, 0, 4.F * zSign[i]};
    return camps[i] + offset * static_cast<float>(sign);
}
inline constexpr std::array circuit{hart,
                                    Vec3{393, 36, 252},
                                    Vec3{387, 36, 254},
                                    Vec3{382, 36, 251},
                                    Vec3{381, 36, 245},
                                    Vec3{382, 36, 239},
                                    Vec3{387, 36, 236},
                                    Vec3{393, 36, 238},
                                    hart,
                                    Vec3{407, 36, 252},
                                    Vec3{413, 36, 254},
                                    Vec3{418, 36, 251},
                                    Vec3{419, 36, 245},
                                    Vec3{418, 36, 239},
                                    Vec3{413, 36, 236},
                                    Vec3{407, 36, 238}};
inline constexpr std::array approach{Vec3{424, 36, 245}, gate, Vec3{440, 36, 245},
                                     Vec3{468, 24, 245}, Vec3{471, 24, 249},
                                     Vec3{477, 24, 249}, portal};
inline constexpr std::array crossings{timber, logJam, plate, roots, gate};

// 0 timber, 1 dropped trunk, 2 skull plate, 3 root wall, 4 portal.
[[nodiscard]] std::vector<birch::VoxelEdit> edits(const birch::WorldDefinition &definition,
                                                  unsigned index, bool open);

} // namespace dangerous_cavern::knockwater
