#pragma once

#include "dungeon_world.hpp"

namespace dangerous_cavern::descent {
using dungeon::at;
using dungeon::terrain::Box;
using birch::CellCoord;
using birch::Vec3;

inline constexpr std::array rooms{
    dungeon::Room{"Wren's Shelf",at(61,73,105),at(58,73,113),dungeon::terrain::box({49,72,95,73,84,119})},
    dungeon::Room{"Rain Gallery",at(105,51,148),at(113,51,154),dungeon::terrain::box({91,50,139,120,64,160})},
    dungeon::Room{"Sluice Basin",at(145,30,104),at(153,30,109),dungeon::terrain::box({132,29,92,158,43,118})},
};
inline constexpr std::array routes{
    at(58,73,109),at(64,73,109),at(65,73,108),at(72,69,121),at(87,62,130),
    at(106,51,138),at(106,51,148),at(110,51,151),at(106,51,138),
    at(126,41,137),at(139,34,123),at(139,30,105),at(145,30,103),
    at(145,30,94),at(147,30,89),at(151,28,82),at(155,26,76),
    at(159,23,69),at(162,22,67),at(170,22,67),at(177,22,66)
};
inline constexpr auto wheel=at(136,30,98);
inline constexpr auto exit=at(24,73,83);
inline constexpr auto exitThreshold = exit + Vec3{0,1.25F,0};
inline constexpr auto bossReturn=at(178,22,62);
inline constexpr auto seal=at(163,22,67);
inline constexpr Box gate{164,22,63,165,30,72};
inline constexpr Box boss{165,22,54,190,39,81};
inline std::vector<birch::VoxelEdit> open_seal_edits(const birch::WorldDefinition &definition) {
    std::vector<birch::VoxelEdit> edits;
    for (int y=gate.y0;y<gate.y1;++y)
        for (int z=gate.z0;z<gate.z1;++z)
            for (int x=gate.x0;x<gate.x1;++x) {
                const CellCoord cell{x,y,z};
                edits.push_back({cell,0,definition.material(cell)});
            }
    return edits;
}
// The visible lower fall is held at its stone lip, not removed from the map.
inline constexpr auto waterGate=[] {
    std::array<CellCoord,12> cells{};
    std::size_t i=0;
    for (int x=98;x<101;++x) for (int z=94;z<98;++z) cells[i++]={x,42,z};
    return cells;
}();

inline constexpr Vec3 zipStart=at(113,51,143), zipEnd=at(138,36,128);
inline constexpr Vec3 zipBoard=zipStart+Vec3{0,.62F,0}, zipLand=zipEnd+Vec3{0,.14F,0};
inline constexpr Vec3 zipDock=zipEnd+Vec3{0,.68F,0};
inline constexpr std::array ecologyBeds{
    CellCoord{54,73,100}, CellCoord{56,73,111}, CellCoord{68,73,103}, CellCoord{68,73,112},
    CellCoord{97,51,146}, CellCoord{115,51,145}, CellCoord{101,51,155}, CellCoord{116,51,151},
    CellCoord{136,30,101}, CellCoord{142,30,113}, CellCoord{150,30,97}, CellCoord{155,30,104},
};

// This is layered onto the approved opening. The rooms are pockets of the
// same fault, not isolated boxes; the south gallery occupies a different level
// to the pool even where their horizontal extent nearly overlaps.
template<class Fill,class Ellipse>
void shape_column(int x,int z,float rough,Fill fill,Ellipse ellipse,
                  birch::MaterialId shale,birch::MaterialId wet,birch::MaterialId path,
                  birch::MaterialId moss,birch::MaterialId calcite,birch::MaterialId bronze) {
    const auto pocket=[&](float cx,float cz,float rx,float rz,int y,int h,birch::MaterialId floor) {
        const float e=ellipse(cx,cz,rx,rz)+rough*.47F;
        if (e>=1.F) return;
        const int height=h-static_cast<int>(e*static_cast<float>(h-8));
        fill(y-7,y-1,shale);
        fill(y-1,y,e>.72F?moss:floor);
        fill(y,y+height,0);
    };
    // Audience side of the opening shelf remains rough. This cavity widens
    // inward, so flooring the encounter does not flatten the approved drop.
    if (z<=115) pocket(61,105,15,12,73,16,path);
    pocket(106,148,16,13,51,23,wet);
    pocket(145,104,15,15,30,20,wet);
    if (x>=101&&x<112&&z>=136&&z<148) {
        fill(45,50,shale);fill(50,51,path);fill(51,63,0);
    }
    if (x>=133&&x<148&&z>=95&&z<111) {
        fill(24,29,shale);fill(29,30,wet);fill(30,42,0);
    }
    // Gallery furniture is deliberately outside the through routes. The
    // dry seats give cover, but leave a full width around each side.
    if ((x>=95&&x<97&&z>=149&&z<152)||(x>=113&&x<115&&z>=146&&z<149))
        fill(51,55,calcite);
    if (x>=149&&x<152&&z>=109&&z<111) fill(30,32,bronze);
    // Zipline goes down the exposed edge, parallel to but above the walk.
    const float t=std::clamp(static_cast<float>(x-113)/25.F,0.F,1.F);
    const float zipZ=143.F-15.F*t;
    if(x>=112&&x<=138 && std::abs(static_cast<float>(z)-zipZ)<=4.25F) {
        const int y=static_cast<int>(std::floor(51.F-15.F*t));
        fill(y,y+10,0);
        if(x<=113||x==138) fill(y-2,y,shale);
    }
    if (x>=136&&x<141&&z>=126&&z<130) {
        fill(34,36,shale);fill(36,44,0);
    }
    // Turning descent behind the sluice. Each corridor segment meets on a
    // common landing and changes at most one voxel per horizontal cell.
    constexpr std::array stairs{
        dungeon::terrain::Stair{{141,0,83,153,0,97},28,30,false},
        dungeon::terrain::Stair{{147,0,74,159,0,85},25,28,false},
        dungeon::terrain::Stair{{151,0,66,163,0,76},22,25,false},
    };
    for (const auto &stair:stairs) if (stair.run.covers(x,z)) {
        const int y=stair.floor(x,z);
        fill(y-5,y-1,shale); fill(y-1,y,path);fill(y,y+10,0);
    }
    if (x>=157&&x<165&&z>=63&&z<72) {
        fill(17,21,shale);fill(21,22,path);fill(22,30,0);
    }
    if (x==164&&z>=61&&z<74) {
        fill(19,36,shale);
        if (z>=gate.z0&&z<gate.z1) fill(gate.y0,gate.y1,bronze);
    }
    if (x>=165&&x<174&&z>=63&&z<72) {
        fill(16,21,shale);fill(21,22,calcite);fill(22,31,0);
    }
    if(x>=165) pocket(176,67,13,15,22,21,calcite);
    // A back-wall dais frames the dormant portal. No foe or loot is placed here.
    if(x>=182&&x<186&&z>=62&&z<72) fill(22,23,bronze);
    if(x>=185&&x<187&&z>=63&&z<71) {
        if(z==63||z==70)fill(23,31,bronze);
        else fill(30,32,bronze);
    }
}
}
