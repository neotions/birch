#include "demo_world_play.hpp"
#include "mountain_vista_airfield_layout.hpp"
#include "mountain_vista_zipline_layout.hpp"
#include "../../engine/src/terrain_column_input.hpp"

#include <chrono>
#include <limits>
#include <map>

namespace birch_demo {
using namespace birch;
namespace {

enum TerrainMaterial : MaterialId {
    air,
    stone,
    earth,
    ground,
    path,
    tilled,
    shoreline,
    water,
    siding,
    trim,
    roof,
    brick,
    window,
    floorboard,
    birchBark,
    birchMark,
    birchLeaf,
    signPost,
    birchwoodSign,
    alderfenSign,
    emberSign,
    pondSign,
    spruceBark,
    spruceNeedles,
    cloudberry,
    woodSorrel,
    bluebell,
    fern,
    rush,
    marshMarigold,
    loosestrife,
    heather,
    fireweed,
    mountainAvens,
    vistaGranite,
    vistaScree,
    vistaTrail,
    glass,
    grassBlades,
    labPanel,
    labFloor,
    labMark,
    labTile,
    labPace,
    labSurge,
    labReset,
    labMossStone,
    vistaSchist,
    vistaLichen,
    materialCount,
};

constexpr int kPlazaGround = 32;
constexpr int kLodgeGround = 70;
constexpr int kFenGround = 22;
constexpr int kRidgeGround = 86;
constexpr CellCoord kSpawn{2064, kPlazaGround, 2070};
constexpr CellCoord kTree{2075, kPlazaGround, 2075};
constexpr CellCoord kCrossroadsPost{2069, kPlazaGround, 2076};
constexpr CellCoord kPondPost{2003, kPlazaGround, 2157};
constexpr CellCoord kPondCenter{2002, 0, 2207};
constexpr int kHeightSpacing = 256;
constexpr int kHeightSide = 65536 / kHeightSpacing + 1;
constexpr std::int64_t kSeed = 31;
constexpr Color kDeepWater{.15F, .26F, .20F, 1.F};
// Keep local authoring coordinates stable as the clip boundary changes. Routes,
// interactions and mesh vertices are translated back to absolute world cells.
constexpr std::int64_t kWorldOffset = kWorldSceneCenter - 2048;

constexpr CellCoord world_cell(CellCoord cell) noexcept {
    return {cell.x + kWorldOffset, cell.y, cell.z + kWorldOffset};
}

template <std::size_t N>
constexpr std::array<CellCoord, N> world_route(std::array<CellCoord, N> cells) noexcept {
    for (auto &cell : cells)
        cell = world_cell(cell);
    return cells;
}

constexpr std::array kBirchwoodRoute{
    kSpawn,
    CellCoord{2048, kPlazaGround, 2069},
    CellCoord{1960, 45, 2046},
    CellCoord{1776, 54, 1976},
    CellCoord{1460, 64, 1866},
    CellCoord{1256, 72, 1808},
    CellCoord{1192, kLodgeGround, 1742},
};
constexpr std::array kAlderfenRoute{
    kSpawn,
    CellCoord{2062, kPlazaGround, 2080},
    CellCoord{1986, 32, 2141},
    CellCoord{1913, 29, 2191},
    CellCoord{1920, 25, 2360},
    CellCoord{1976, 24, 2584},
    CellCoord{2006, 21, 2750},
    CellCoord{2064, kFenGround, 2918},
};
constexpr std::array kEmberRoute{
    kSpawn,
    CellCoord{2080, kPlazaGround, 2070},
    CellCoord{2152, 50, 2070},
    CellCoord{2328, 59, 2010},
    CellCoord{2540, 67, 1872},
    CellCoord{2784, 77, 1792},
    CellCoord{3024, kRidgeGround, 1742},
};
// The southern approach gives the ridge a continuous downhill return to the plaza.
constexpr std::array kCliffRoute{
    kSpawn,
    CellCoord{2080, kPlazaGround, 2070},
    CellCoord{2152, 50, 2070},
    CellCoord{2166, 49, 2098},
    CellCoord{2201, 45, 2142},
    CellCoord{2464, 50, 2254},
    CellCoord{2740, 59, 2192},
    CellCoord{2992, 70, 2040},
    CellCoord{3092, 79, 1876},
    kEmberRoute.back(),
};
// Springs on the low shoulder southeast of Crossroads, and joins the
// northeast shore. The creek stays east of the Alderfen road and pond spur.
constexpr std::array kInletGrade{
    CellCoord{2087, 51, 2091}, CellCoord{2083, 50, 2102}, CellCoord{2078, 49, 2110},
    CellCoord{2071, 47, 2121}, CellCoord{2072, 45, 2130}, CellCoord{2064, 43, 2141},
    CellCoord{2056, 40, 2151}, CellCoord{2048, 37, 2161}, CellCoord{2041, 34, 2170},
    CellCoord{2035, 31, 2178},
};

constexpr std::array kPondRoute{
    kAlderfenRoute[0],
    kAlderfenRoute[1],
    kAlderfenRoute[2],
    CellCoord{1993, kPlazaGround, 2150},
    CellCoord{2000, kPlazaGround, 2162},
};

// A saddle joins the woodland approach to the fen road west of the lake.
constexpr std::array kSaddleRoute{kBirchwoodRoute[3], CellCoord{1720, 49, 2076},
                                  CellCoord{1690, 41, 2210}, CellCoord{1784, 30, 2330},
                                  kAlderfenRoute[4]};

// Follow the northern shoulder past short-range discoveries into a distinct
// high basin. The return splice approaches through the woodland, not bare filler.
constexpr std::array kSpruceRoute{
    kEmberRoute[1],
    CellCoord{2112, 35, 2023},
    CellCoord{2060, 48, 1860},
    CellCoord{1855, 71, 1534},
    CellCoord{1580, 109, 1080},
    CellCoord{1500, 139, 614},
    CellCoord{1460, 161, 270},
    CellCoord{1335, 151, -24},
};
constexpr std::array kSpruceReturn{
    kBirchwoodRoute[4],
    CellCoord{1330, 83, 1510},
    CellCoord{1355, 97, 1250},
    kSpruceRoute[4],
};
constexpr auto kBirchwoodWorldRoute = world_route(kBirchwoodRoute);
constexpr auto kAlderfenWorldRoute = world_route(kAlderfenRoute);
constexpr auto kEmberWorldRoute = world_route(kEmberRoute);
constexpr auto kPondWorldRoute = world_route(kPondRoute);
constexpr auto kCliffWorldRoute = world_route(kCliffRoute);
constexpr auto kSaddleWorldRoute = world_route(kSaddleRoute);
constexpr auto kSpruceWorldRoute = world_route(kSpruceRoute);

constexpr Vec3 cell_corner(CellCoord cell) noexcept {
    return {static_cast<float>(cell.x) * kWorldVoxelSize,
            static_cast<float>(cell.y) * kWorldVoxelSize,
            static_cast<float>(cell.z) * kWorldVoxelSize};
}

constexpr Vec3 absolute_feet_at(CellCoord cell) noexcept {
    return cell_corner(cell) + Vec3{0.5F * kWorldVoxelSize, 0.0F, 0.5F * kWorldVoxelSize};
}

constexpr Vec3 feet_at(CellCoord cell) noexcept {
    return absolute_feet_at(world_cell(cell));
}

struct VoxelBox {
    CellCoord min, max;
    MaterialId id;
    constexpr bool contains_xz(std::int64_t x, std::int64_t z) const noexcept {
        return x >= min.x && x < max.x && z >= min.z && z < max.z;
    }
    constexpr bool contains(CellCoord cell) const noexcept {
        return WorldBounds{min, max}.contains(cell);
    }
    constexpr Aabb bounds() const noexcept {
        return {cell_corner(world_cell(min)), cell_corner(world_cell(max))};
    }
};

#include "cove_house_scene.inl"
constexpr VoxelBox kBirch{{2071, 32, 2071}, {2080, 49, 2080}, birchBark};
constexpr VoxelBox kLodge{{1180, kLodgeGround, 1725}, {1197, kLodgeGround + 13, 1738}, siding};
constexpr VoxelBox kStation{{2047, kFenGround, 2915}, {2060, kFenGround + 13, 2932}, trim};
constexpr VoxelBox kCairn{{3028, kRidgeGround, 1728}, {3042, kRidgeGround + 16, 1744}, stone};

struct SmallStructure {
    VoxelBox box;
    std::string_view name;
    bool openShelter;
};

constexpr std::array kSmallStructures{
    SmallStructure{{{2032, 32, 2050}, {2045, 42, 2061}, siding}, "Crossroads Bakehouse", false},
    SmallStructure{{{2053, 32, 2034}, {2065, 41, 2044}, trim}, "Trail Shelter", true},
    SmallStructure{{{1904, 25, 2356}, {1916, 35, 2368}, trim}, "Fen Bird Hide", true},
    SmallStructure{{{2461, 50, 2260}, {2475, 63, 2272}, stone}, "Ridge Waystation", false},
    SmallStructure{{{1318, 151, -29}, {1332, 163, -17}, trim}, "Spruce Basin Lookout", true},
};

constexpr std::array kLandmarks{
    SceneLandmark{"Birchwood", "Forester's Lodge", feet_at(kBirchwoodRoute.back()),
                  kBirchwoodWorldRoute},
    SceneLandmark{"Alderfen", "Reedwater Station", feet_at(kAlderfenRoute.back()),
                  kAlderfenWorldRoute},
    SceneLandmark{"Ember Ridge", "Cairnwatch", feet_at(kEmberRoute.back()), kEmberWorldRoute},
    SceneLandmark{"Pond", "Birch Pond", feet_at(kPondRoute.back()), kPondWorldRoute},
    SceneLandmark{"Spruce Basin", "Spruce Basin Lookout", feet_at(kSpruceRoute.back()),
                  kSpruceWorldRoute},
    SceneLandmark{"Ember Ridge", "Ember Cliff", feet_at(kCliffRoute.back()), kCliffWorldRoute},
};

constexpr Color kLilyGreen{.38F, .56F, .23F, 1}, kSedgeGreen{.48F, .57F, .28F, 1};
constexpr Color kFrogGreen{.38F, .53F, .19F, 1}, kLoonDark{.08F, .11F, .13F, 1};
constexpr Color kLoonWhite{.86F, .85F, .78F, 1};
constexpr std::array kLilyModel{
    SceneBox{{0, .02F, 0}, {.42F, .035F, .30F}, kLilyGreen},
    SceneBox{{-.04F, .02F, -.16F}, {.29F, .035F, .12F}, kLilyGreen},
    SceneBox{{-.09F, .02F, .17F}, {.19F, .035F, .11F}, kLilyGreen},
};
constexpr std::array kSedgeModel{
    SceneBox{{-.11F, .23F, -.05F}, {.05F, .46F, .06F}, kSedgeGreen},
    SceneBox{{-.04F, .32F, .035F}, {.042F, .64F, .05F}, kSedgeGreen},
    SceneBox{{.035F, .25F, -.06F}, {.045F, .50F, .045F}, kSedgeGreen},
    SceneBox{{.12F, .20F, .05F}, {.05F, .40F, .05F}, kSedgeGreen},
    SceneBox{{-.04F, .56F, .035F}, {.062F, .095F, .069F}, {.59F, .45F, .23F, 1}},
};
constexpr std::array kFrogModel{
    SceneBox{{0, .10F, 0}, {.27F, .18F, .27F}, kFrogGreen},
    SceneBox{{0, .14F, .13F}, {.23F, .13F, .13F}, kFrogGreen},
    SceneBox{{-.14F, .055F, -.08F}, {.095F, .105F, .17F}, kFrogGreen},
    SceneBox{{.14F, .055F, -.08F}, {.095F, .105F, .17F}, kFrogGreen},
    SceneBox{{-.075F, .21F, .15F}, {.044F, .04F, .04F}, {.18F, .17F, .08F, 1}},
    SceneBox{{.075F, .21F, .15F}, {.044F, .04F, .04F}, {.18F, .17F, .08F, 1}},
};
constexpr std::array kLoonModel{
    SceneBox{{0, .17F, 0}, {.36F, .26F, .68F}, kLoonDark},
    SceneBox{{0, .125F, .04F}, {.40F, .075F, .53F}, kLoonWhite},
    SceneBox{{0, .35F, .24F}, {.19F, .21F, .19F}, kLoonDark},
    SceneBox{{0, .43F, .26F}, {.22F, .047F, .18F}, kLoonWhite},
    SceneBox{{0, .49F, .29F}, {.20F, .15F, .22F}, kLoonDark},
    SceneBox{{0, .465F, .45F}, {.07F, .048F, .14F}, {.31F, .35F, .34F, 1}},
};

constexpr Color kPerchOlive{.45F, .49F, .16F, 1.F};
constexpr Color kPerchGold{.78F, .67F, .25F, 1.F};
constexpr Color kPerchBar{.24F, .25F, .095F, 1.F};
constexpr auto kPerchModel = [] {
    std::array<SceneBox, 22> boxes{
        SceneBox{{0, .079F, .02F}, {.083F, .106F, .225F}, kPerchGold},
        SceneBox{{0, .126F, .018F}, {.075F, .041F, .210F}, kPerchOlive},
        SceneBox{{0, .052F, .144F}, {.058F, .069F, .074F}, kPerchGold},
        SceneBox{{0, .071F, -.119F}, {.040F, .042F, .086F}, kPerchOlive},
        SceneBox{{0, .100F, -.174F}, {.022F, .036F, .049F}, kPerchOlive},
        SceneBox{{0, .046F, -.174F}, {.022F, .036F, .050F}, kPerchOlive},
        SceneBox{{0, .150F, .050F}, {.018F, .035F, .062F}, kPerchOlive},
        SceneBox{{0, .144F, -.052F}, {.018F, .026F, .041F}, kPerchOlive},
        SceneBox{{0, .022F, .030F}, {.020F, .032F, .044F}, {.89F, .41F, .12F, 1.F}},
        SceneBox{{0, .026F, -.047F}, {.020F, .030F, .038F}, {.89F, .41F, .12F, 1.F}},
    };
    std::size_t part = 10;
    for (float side : {-1.F, 1.F}) {
        boxes[part++] = SceneBox{{side * .030F, .076F, .151F}, {.008F, .018F, .018F},
                                  {.08F, .10F, .045F, 1.F}};
        for (int band = 0; band < 5; ++band)
            boxes[part++] = SceneBox{{side * .042F, .091F, .098F - .042F * band},
                                     {.006F, .079F, .012F}, kPerchBar};
    }
    return boxes;
}();

constexpr auto cat_model(Color eyes) {
    constexpr Color coat{.048F, .055F, .064F, 1.F};
    constexpr Color face{.068F, .072F, .081F, 1.F};
    constexpr Color pupil{.012F, .014F, .018F, 1.F};
    return std::array{
        SceneBox{{0, .228F, -.035F}, {.236F, .180F, .401F}, coat},
        SceneBox{{0, .239F, .144F}, {.177F, .158F, .174F}, coat},
        SceneBox{{0, .328F, .230F}, {.209F, .166F, .194F}, face},
        SceneBox{{0, .279F, .314F}, {.116F, .061F, .070F}, coat},
        SceneBox{{0, .294F, .351F}, {.039F, .025F, .016F}, pupil},
        SceneBox{{-.071F, .433F, .214F}, {.063F, .078F, .060F}, coat},
        SceneBox{{.071F, .433F, .214F}, {.063F, .078F, .060F}, coat},
        SceneBox{{-.080F, .482F, .217F}, {.038F, .035F, .046F}, face},
        SceneBox{{.080F, .482F, .217F}, {.038F, .035F, .046F}, face},
        SceneBox{{-.057F, .346F, .328F}, {.057F, .048F, .018F}, eyes},
        SceneBox{{.057F, .346F, .328F}, {.057F, .048F, .018F}, eyes},
        SceneBox{{-.057F, .347F, .339F}, {.016F, .036F, .010F}, pupil},
        SceneBox{{.057F, .347F, .339F}, {.016F, .036F, .010F}, pupil},
        SceneBox{{-.073F, .077F, .100F}, {.052F, .154F, .072F}, coat, 1},
        SceneBox{{.073F, .077F, .100F}, {.052F, .154F, .072F}, coat, -1},
        SceneBox{{-.073F, .077F, -.149F}, {.061F, .154F, .075F}, coat, -1},
        SceneBox{{.073F, .077F, -.149F}, {.061F, .154F, .075F}, coat, 1},
        SceneBox{{0, .272F, -.255F}, {.066F, .065F, .113F}, coat},
        SceneBox{{0, .323F, -.326F}, {.061F, .111F, .072F}, coat},
        SceneBox{{0, .402F, -.354F}, {.056F, .090F, .058F}, face},
    };
}
constexpr auto kEchoModel = cat_model({1.F, .45F, .075F, 1.F});
constexpr auto kPixelModel = cat_model({.44F, .88F, .19F, 1.F});
constexpr std::size_t kCoveResidentCount = 2;

constexpr std::array kResidents{
    // Both realms share the Cove plaza. These level routes flank the front walk.
    SceneResident{.name = "Echo",
                  .home = world_cell({2054, kPlazaGround, 2066}),
                  .destination = world_cell({2058, kPlazaGround, 2066}),
                  .radius = .40F,
                  .height = .51F,
                  .model = kEchoModel,
                  .travelTicks = 360,
                  .pauseTicks = 175,
                  .strideTicks = 60},
    SceneResident{.name = "Pixel",
                  .home = world_cell({2071, kPlazaGround, 2066}),
                  .destination = world_cell({2068, kPlazaGround, 2066}),
                  .radius = .40F,
                  .height = .51F,
                  .model = kPixelModel,
                  .travelTicks = 300,
                  .pauseTicks = 240,
                  .strideTicks = 60},
    SceneResident{
        "Lily pad", world_cell({1995, kPondSurface, 2169}), {}, .24F, .045F, kLilyModel, true},
    SceneResident{
        "Lily pad", world_cell({1996, kPondSurface, 2172}), {}, .24F, .045F, kLilyModel, true},
    SceneResident{
        "Lily pad", world_cell({2008, kPondSurface, 2170}), {}, .24F, .045F, kLilyModel, true},
    SceneResident{
        "Lily pad", world_cell({1994, kPondSurface, 2242}), {}, .24F, .045F, kLilyModel, true},
    SceneResident{
        "Sedge", world_cell({1994, kPondSurface, 2163}), {}, .17F, .65F, kSedgeModel, true},
    SceneResident{
        "Sedge", world_cell({2009, kPondSurface, 2163}), {}, .17F, .65F, kSedgeModel, true},
    SceneResident{
        "Sedge", world_cell({2009, kPondSurface, 2252}), {}, .17F, .65F, kSedgeModel, true},
    SceneResident{"Frog", world_cell({1998, kPondSurface, 2163}),
                  world_cell({1998, kPondSurface, 2168}), .21F, .24F, kFrogModel, false, 66, 310,
                  .55F},
    SceneResident{.name = "Yellow perch",
                  .home = world_cell({1995, kPondSurface - 4, 2180}),
                  .destination = world_cell({2011, kPondSurface - 4, 2180}),
                  .radius = .21F,
                  .height = .17F,
                  .model = kPerchModel,
                  .travelTicks = 1120,
                  .hopHeight = .17F},
    SceneResident{.name = "Loon",
                  .home = world_cell({1993, kPondSurface, 2180}),
                  .destination = world_cell({2015, kPondSurface, 2180}),
                  .radius = .54F,
                  .height = .58F,
                  .model = kLoonModel,
                  .travelTicks = 1300,
                  .pauseTicks = 180,
                  .diveDepth = 1.05F,
                  .diveStart = 535,
                  .diveTicks = 360,
                  .loonCall = true},
};

constexpr std::array kObjects{
    kCoveHouse,
    SceneObject{"Birch tree", kBirch.bounds(), world_cell(kTree)},
    SceneObject{"Forester's Lodge", kLodge.bounds()},
    SceneObject{"Reedwater Station", kStation.bounds()},
    SceneObject{"Cairnwatch", kCairn.bounds()},
    SceneObject{kSmallStructures[0].name, kSmallStructures[0].box.bounds()},
    SceneObject{kSmallStructures[1].name, kSmallStructures[1].box.bounds()},
    SceneObject{kSmallStructures[2].name, kSmallStructures[2].box.bounds()},
    SceneObject{kSmallStructures[3].name, kSmallStructures[3].box.bounds()},
    SceneObject{kSmallStructures[4].name, kSmallStructures[4].box.bounds()},
};

constexpr std::array kNpcStarts{
    SceneNpc{"Forester Iona", feet_at({1191, kLodgeGround, 1741}), SceneRole::patrol},
    SceneNpc{"Rowan", feet_at({1193, kLodgeGround, 1743}), SceneRole::wait},
    SceneNpc{"Fen tender Mara", feet_at({2064, kFenGround, 2919}), SceneRole::notice},
    SceneNpc{"Nell", feet_at({2065, kFenGround, 2917}), SceneRole::patrol},
    SceneNpc{"Watchkeeper Ari", feet_at({3023, kRidgeGround, 1741}), SceneRole::wait},
    SceneNpc{"Bram", feet_at({3025, kRidgeGround, 1743}), SceneRole::notice},
    SceneNpc{"Hare", feet_at({2083, 32, 2075}), SceneRole::notice, Animal::hare},
    SceneNpc{"Fox", feet_at({1966, 44, 2061}), SceneRole::patrol, Animal::fox},
    SceneNpc{"Roe deer", feet_at({1192, 70, 1747}), SceneRole::patrol, Animal::deer},
    SceneNpc{"Badger", feet_at({2140, 42, 2091}), SceneRole::wait, Animal::badger},
    SceneNpc{"Goose", feet_at({1993, 32, 2153}), SceneRole::notice, Animal::goose},
    SceneNpc{"Red squirrel", feet_at({1981, 43, 2047}), SceneRole::patrol, Animal::squirrel},
    SceneNpc{"Marmot", feet_at({2447, 51, 2250}), SceneRole::wait, Animal::marmot},
    SceneNpc{"Raven", feet_at({1335, 151, -21}), SceneRole::notice, Animal::raven},
};

constexpr std::array kSignBlades{
    VoxelBox{{2065, 38, 2076}, {2069, 39, 2077}, birchwoodSign},
    VoxelBox{{2069, 37, 2077}, {2070, 38, 2080}, alderfenSign},
    VoxelBox{{2070, 36, 2076}, {2074, 37, 2077}, emberSign},
    VoxelBox{{2003, 37, 2158}, {2004, 38, 2162}, pondSign},
    VoxelBox{{2069, 39, 2073}, {2070, 40, 2076}, alderfenSign},
};

constexpr std::array kSigns{
    SceneSign{{"Birchwood", kSignBlades[0].bounds()}, "Forester's Lodge"},
    SceneSign{{"Alderfen", kSignBlades[1].bounds()}, "Reedwater Station"},
    SceneSign{{"Ember Ridge", kSignBlades[2].bounds()}, "Cairnwatch"},
    SceneSign{{"Pond", kSignBlades[3].bounds()}, "Birch Pond"},
    SceneSign{{"Spruce Basin", kSignBlades[4].bounds()}, "Spruce Basin Lookout"},
};

constexpr auto make_plant_positions() {
    std::array<std::array<Vec3, 6>, 2> plants{};
    for (std::size_t half = 0; half < plants.size(); ++half)
        for (std::size_t plant = 0; plant < plants[half].size(); ++plant)
            plants[half][plant] =
                feet_at({2052 + 5 * static_cast<std::int64_t>(half) +
                             2 * static_cast<std::int64_t>(plant % 2),
                         kPlazaGround, 2073 + 2 * static_cast<std::int64_t>(plant / 2)});
    return plants;
}
constexpr auto kPlantPositions = make_plant_positions();

struct GroundProfile {
    int height;
    int depth;
    MaterialId surface;
    Color tint;
    float wood{}, fen{}, ridge{}, spruce{};
};

constexpr float smooth(float x) noexcept {
    const float t = std::clamp(x, 0.0F, 1.0F);
    return t * t * (3.0F - 2.0F * t);
}

float lattice(std::int64_t x, std::int64_t z, std::int64_t seed) {
    const auto bits = CellHash::mix(
        static_cast<std::uint64_t>(x) ^
        (CellHash::mix(static_cast<std::uint64_t>(z)) + static_cast<std::uint64_t>(seed)));
    return static_cast<float>(bits >> 40U) * (1.0F / 16777215.0F);
}

float value_noise(float x, float z, std::int64_t seed) {
    const auto x0 = static_cast<std::int64_t>(std::floor(x));
    const auto z0 = static_cast<std::int64_t>(std::floor(z));
    const float u = smooth(x - static_cast<float>(x0)), v = smooth(z - static_cast<float>(z0));
    const float north = std::lerp(lattice(x0, z0, seed), lattice(x0 + 1, z0, seed), u);
    const float south = std::lerp(lattice(x0, z0 + 1, seed), lattice(x0 + 1, z0 + 1, seed), u);
    return std::lerp(north, south, v);
}

float gauss(float x, float z, float cx, float cz, float radius) {
    const float dx = (x - cx) / radius, dz = (z - cz) / radius;
    return std::exp(-(dx * dx + dz * dz));
}

struct GradeTarget {
    float distance, height;
};

GradeTarget route_grade(float x, float z) {
    GradeTarget nearest{std::numeric_limits<float>::max(), 0};
    auto consider = [&](std::span<const CellCoord> road) {
        for (std::size_t i = 1; i < road.size(); ++i) {
            const auto a = road[i - 1], b = road[i];
            const float ox = x - static_cast<float>(a.x), oz = z - static_cast<float>(a.z);
            const float dx = static_cast<float>(b.x - a.x), dz = static_cast<float>(b.z - a.z);
            // Outside this expanded segment box the road cannot affect terrain
            // or vegetation. Exclusion keeps distant columns cheap.
            constexpr float shoulder = 30.F;
            if (ox < std::min(0.F, dx) - shoulder || ox > std::max(0.F, dx) + shoulder ||
                oz < std::min(0.F, dz) - shoulder || oz > std::max(0.F, dz) + shoulder)
                continue;
            const float t = std::clamp((ox * dx + oz * dz) / (dx * dx + dz * dz), 0.0F, 1.0F);
            const float rx = ox - t * dx, rz = oz - t * dz;
            const auto distanceSquared = rx * rx + rz * rz;
            if (distanceSquared < nearest.distance) {
                // Keep the successive stair treads square across the road.
                // Projecting height along a diagonal creates chains of inside
                // corners which can catch the capsule between adjacent risers.
                const float uphill =
                    std::clamp(std::abs(dx) >= std::abs(dz) ? ox / dx : oz / dz, 0.0F, 1.0F);
                nearest = {distanceSquared,
                           std::lerp(static_cast<float>(a.y), static_cast<float>(b.y), uphill)};
            }
        }
    };
    for (const auto road :
         {std::span<const CellCoord>{kBirchwoodRoute}, std::span<const CellCoord>{kAlderfenRoute},
          std::span<const CellCoord>{kEmberRoute}, std::span<const CellCoord>{kPondRoute},
          std::span<const CellCoord>{kCliffRoute}, std::span<const CellCoord>{kSaddleRoute},
          std::span<const CellCoord>{kSpruceRoute}, std::span<const CellCoord>{kSpruceReturn}})
        consider(road);
    nearest.distance = std::sqrt(nearest.distance);
    return nearest;
}

GradeTarget pad_grade(float x, float z) {
    struct Pad {
        float minX, maxX, minZ, maxZ, height;
    };
    constexpr Pad pads[] = {
        {2048, 2079, 2048, 2079, kPlazaGround},
        {1178, 1199, 1723, 1745, kLodgeGround},
        {2045, 2067, 2913, 2934, kFenGround},
        {3020, 3044, 1726, 1746, kRidgeGround},
    };
    GradeTarget nearest{std::numeric_limits<float>::max(), 0};
    for (const auto &pad : pads) {
        const float distance =
            std::max({pad.minX - x, x - pad.maxX, pad.minZ - z, z - pad.maxZ, 0.0F});
        if (distance < nearest.distance)
            nearest = {distance, pad.height};
    }
    for (const auto &structure : kSmallStructures) {
        const auto &box = structure.box;
        const float distance = std::max(
            {static_cast<float>(box.min.x - 2) - x, x - static_cast<float>(box.max.x + 2),
             static_cast<float>(box.min.z - 2) - z, z - static_cast<float>(box.max.z + 2), 0.F});
        if (distance < nearest.distance)
            nearest = {distance, static_cast<float>(box.min.y)};
    }
    return nearest;
}

float pond_radius_squared(std::int64_t x, std::int64_t z) noexcept {
    if (x < kPondCenter.x - 85 || x > kPondCenter.x + 85 || z < kPondCenter.z - 69 ||
        z > kPondCenter.z + 69)
        return 4.0F;
    const float dx = static_cast<float>(x - kPondCenter.x) / 53.0F;
    const float dz = static_cast<float>(z - kPondCenter.z) / 43.0F;
    return dx * dx + dz * dz;
}

int pond_depth_from_radius(float radiusSquared) noexcept {
    if (radiusSquared >= 1.F)
        return 0;
    // The broad shelf creates shallow steps at both landings. The basin
    // deepens inside the shelf to give the player room to dive.
    const float inward = 1.F - std::sqrt(radiusSquared);
    return 1 + static_cast<int>(std::round(3.F * smooth(inward / .27F) +
                                           (kPondMaxDepth - 4.F) * smooth((inward - .20F) / .70F)));
}

Color pond_water_color(int depth) noexcept {
    // A warmer rim shows where the shallow shelf ends.
    constexpr Color shallow{.25F, .38F, .30F, 1.F};
    const float deep = smooth((static_cast<float>(depth) - 1.F) / 6.F);
    return {std::lerp(shallow.r, kDeepWater.r, deep), std::lerp(shallow.g, kDeepWater.g, deep),
            std::lerp(shallow.b, kDeepWater.b, deep), 1.F};
}

struct InletFootprint {
    float distance = 100.F;
    float bed{};
    float wetRadius{};
};

InletFootprint inlet_footprint(std::int64_t x, std::int64_t z) noexcept {
    if (x < 2025 || x > 2098 || z < 2081 || z > 2188)
        return {};
    InletFootprint footprint;
    for (std::size_t i = 1; i < kInletGrade.size(); ++i) {
        const auto a = kInletGrade[i - 1], b = kInletGrade[i];
        const float dx = static_cast<float>(b.x - a.x), dz = static_cast<float>(b.z - a.z);
        const float ox = static_cast<float>(x - a.x), oz = static_cast<float>(z - a.z);
        const float t = std::clamp((ox * dx + oz * dz) / (dx * dx + dz * dz), 0.F, 1.F);
        const float distance = std::hypot(ox - t * dx, oz - t * dz);
        if (distance < footprint.distance) {
            const float along = static_cast<float>(i - 1) + t;
            footprint = {distance, std::lerp(static_cast<float>(a.y), static_cast<float>(b.y), t),
                         1.48F + .32F * std::sin(along * 1.8F)};
        }
    }
    return footprint;
}

GroundProfile profile_at(std::int64_t x, std::int64_t z, bool withInlet) {
    const float fx = static_cast<float>(x), fz = static_cast<float>(z);
    const float sourceX = static_cast<float>(x - kSpawn.x) * 0.055F + 56.0F;
    const float sourceZ = static_cast<float>(kSpawn.z - z) * 0.055F + 55.0F;
    const float warpX = (value_noise(sourceX / 20, sourceZ / 20, kSeed + 7) - 0.5F) * 12.0F;
    const float warpZ = (value_noise(sourceX / 20, sourceZ / 20, kSeed + 13) - 0.5F) * 12.0F;
    const float regionX = sourceX + warpX, regionZ = sourceZ + warpZ;
    // Use broad weights beyond the familiar routes instead of normalizing
    // three nearly-zero weights into an accidental plateau at the new edges.
    const float outer = smooth((std::hypot(fx - 2048.F, fz - 2048.F) - 1520.F) / 1700.F);
    const float spruceMask =
        fz < 1180.F ? smooth((1180.F - fz) / 1000.F) * gauss(fx, fz, 1420.F, -630.F, 2150.F) : 0.F;
    const float localWood = gauss(regionX, regionZ, 21, 70, 39);
    const float localFen = gauss(regionX, regionZ, 32, 25, 36);
    const float localRidge = gauss(regionX, regionZ, 84, 70, 39);
    const float wood =
        outer > 0.F ? std::lerp(localWood, .08F + gauss(fx, fz, -700.F, 1650.F, 2400.F), outer)
                    : localWood;
    const float fen = outer > 0.F
                          ? std::lerp(localFen, .06F + gauss(fx, fz, 1980.F, 5050.F, 2300.F), outer)
                          : localFen;
    const float ridge =
        outer > 0.F ? std::lerp(localRidge, .08F + gauss(fx, fz, 5100.F, 1250.F, 2500.F), outer)
                    : localRidge;
    const float spruce = spruceMask * 2.2F;
    const float pondRadius = pond_radius_squared(x, z);
    const auto depth = pond_depth_from_radius(pondRadius);
    const auto trail = route_grade(fx, fz);
    const auto pad = pad_grade(fx, fz);

    // Use the same warped biome weights for color and relief. Long, oblique
    // woodland folds give way to shallow fen swales and sharper rock spines.
    const float sum = wood + fen + ridge + spruce;
    const float terrainX = fx - 1536.F, terrainZ = fz - 1536.F;
    const float weathering = value_noise(terrainX / 31, terrainZ / 31, kSeed + 67) - .5F;
    const float woodland = 35.F +
                           12.F * std::sin((terrainX + .43F * terrainZ) / 48.F + warpX * .16F) +
                           7.F * std::sin((terrainZ - .28F * terrainX) / 81.F) + 5.F * weathering;
    const float wetland = 24.F +
                          3.F * std::sin((terrainZ + .20F * terrainX) / 78.F + warpZ * .12F) +
                          1.5F * std::cos(terrainX / 43.F) + 1.5F * weathering;
    // Concentrate the rock ribs in the eastern divide. Slow bends and
    // varying exposure let crests terminate into saddles and lower foothills.
    const float bend = value_noise(fx / 245.F, fz / 245.F, kSeed + 89);
    const float divide = gauss(fx, fz, 3020, 1650, 650);
    const float northFace = gauss(fx, fz, 3450, 780, 570);
    const float exposure = std::min(1.F, divide + northFace);
    const float spine =
        1.F - std::abs(std::sin((terrainX + .68F * terrainZ) / 34.F + 6.F * bend + warpX * .14F));
    const float crags = 30.F + (6.F + 32.F * exposure) * spine * spine + 12.F * bend +
                        8.F * std::sin((terrainZ - .35F * terrainX) / 58.F) +
                        (4.F + 6.F * exposure) * weathering;
    // The spruce basin is a high bowl, with a rim of blue shoulders and a
    // sheltered center. Low southern wetlands and existing routes retain scale.
    float spruceBowl = 0.F;
    if (spruce > 0.F) {
        const float bowlRadius = std::hypot((fx - 1280.F) / 1.2F, fz + 420.F);
        const float rimPosition = (bowlRadius - 925.F) / 365.F;
        const float rim = std::exp(-(rimPosition * rimPosition));
        spruceBowl = 112.F + 92.F * rim + 9.F * weathering +
                     11.F * std::sin((terrainX - terrainZ * .37F) / 119.F);
    }
    float height = (wood * woodland + fen * wetland + ridge * crags + spruce * spruceBowl) / sum;
    if (outer > 0.F)
        height += outer * (47.F * gauss(fx, fz, 4650.F, 1420.F, 1000.F) +
                           35.F * gauss(fx, fz, -650.F, 1230.F, 760.F) -
                           9.F * gauss(fx, fz, 2240.F, 4710.F, 980.F));
    height += 43.0F * gauss(fx, fz, 1190, 1710, 305);
    height += 47.0F * gauss(fx, fz, 3000, 1740, 325) + 37.0F * gauss(fx, fz, 3240, 1550, 260) +
              21.0F * gauss(fx, fz, 2210, 1858, 80);
    height += 36.0F * gauss(fx, fz, 2107, 2122, 52) + 24.0F * gauss(fx, fz, 2013, 2110, 41) +
              24.0F * gauss(fx, fz, 2089, 1999, 63);
    height += 28.0F * gauss(fx, fz, 2039, 2300, 48) + 18.0F * gauss(fx, fz, 2090, 2247, 42);
    height -= 12.0F * gauss(fx, fz, 2052, 2860, 340) + 5.0F * gauss(fx, fz, 1998, 2260, 95);
    // A western upland and a northeast divide frame the southward fen basin.
    // Their centers and widths are authored in cells, independent of the edge.
    height += 24.F * gauss(fx, fz, 810, 1180, 680) + 29.F * northFace;
    height -= 9.F * gauss(fx, fz, 1870, 3180, 560);
    // Lower the remote edge over a broad band so exposed world-edge faces
    // stay within the normal per-column mesh budget. No route relies on it.
    const auto absolute = world_cell({x, 0, z});
    const auto edge = std::min({absolute.x, absolute.z, kWorldSceneExtent - 1 - absolute.x,
                                kWorldSceneExtent - 1 - absolute.z});
    height = std::lerp(24.F, height, smooth(static_cast<float>(edge) / 640.F));
    height = std::clamp(height, 10.0F, 221.0F);

    // The road center grades independently of relief. Shore and landmark
    // landings stay level, with only the terrain outside the corridor blended.
    if (pondRadius < 2.25F) {
        const float bank = std::max(0.F, std::sqrt(pondRadius) - 1.F);
        // Leave low, broad landings at the path and on the far side of the
        // crossing. The wooded east and west shoulders frame the two exits.
        const float across = fx - static_cast<float>(kPondCenter.x);
        const float shoulder = smooth((std::abs(across) - 9.F) / 37.F);
        const float rise = across > 0.F ? 9.F : 3.F;
        const float shelf = kPondSurface + smooth(bank / .45F) * (3.F + rise * shoulder);
        height = std::lerp(shelf, height, smooth((bank - .20F) / .30F));
    }
    height = std::lerp(height, trail.height, 1.0F - smooth((trail.distance - 5.0F) / 24.0F));
    height = std::lerp(height, pad.height, 1.0F - smooth(pad.distance / 13.0F));
    // The last dry cells at the rim meet the water even where a distant
    // road shoulder overlaps the bank. The influence fades over a few cells.
    if (pondRadius < 1.16F)
        height =
            std::lerp(static_cast<float>(kPondSurface), height, smooth((pondRadius - 1.F) / .16F));
    const auto inlet = withInlet ? inlet_footprint(x, z) : InletFootprint{};
    if (depth == 0 && inlet.distance < 10.F) {
        const float bank = inlet.distance - inlet.wetRadius;
        const float channel = inlet.bed + 2.F * smooth(bank / 1.8F);
        height = std::lerp(channel, height, smooth((bank - 1.8F) / 6.5F));
    }
    const int firstAir = depth == 0 ? static_cast<int>(std::round(height)) : kPondSurface - depth;

    const Vec3 base = (Vec3{0.33F, 0.53F, 0.29F} * wood + Vec3{0.42F, 0.52F, 0.32F} * fen +
                       Vec3{0.55F, 0.45F, 0.32F} * ridge + Vec3{0.26F, 0.47F, 0.43F} * spruce) /
                      sum;
    const auto highland =
        lerp(base, lerp({0.60F, 0.57F, 0.52F}, {0.57F, 0.65F, 0.65F}, spruce / sum),
             smooth((static_cast<float>(firstAir) - 71.0F) / 31.0F) * (1.F - .70F * spruce / sum));
    const float speckle = (lattice(x, z, kSeed + 9) - 0.5F) * 0.035F;
    const Color tint{highland.x + speckle, highland.y + speckle, highland.z + speckle, 1.0F};
    const bool garden = x >= 2051 && x <= 2060 && x != 2056 && z >= 2072 && z <= 2078;
    const bool houseWalk = x >= 2061 && x <= 2065 && z >= 2066 && z <= 2070;
    const MaterialId surface = depth > 0 || pondRadius < 1.12F || inlet.distance < 3.F ? shoreline
                               : garden                              ? tilled
                               : trail.distance <= 2.8F || houseWalk ? path
                                                                     : ground;
    return {firstAir, depth, surface, tint, wood / sum, fen / sum, ridge / sum, spruce / sum};
}

MaterialId crossroads_birch(CellCoord p) {
    if (!kBirch.contains(p))
        return air;
    const auto x = std::abs(p.x - kTree.x), z = std::abs(p.z - kTree.z);
    const auto height = p.y - kTree.y;
    if (x == 0 && z == 0 && height < 14)
        return height == 2 || height == 5 || height == 9 || height == 12 ? birchMark : birchBark;
    if (height < 8)
        return air;
    const auto radius = height <= 11 ? 3 : height <= 14 ? 4 : 2;
    const auto irregular = static_cast<std::int64_t>(CellHash{}(p) & 1U);
    return x * x + z * z <= radius * radius + irregular ? birchLeaf : air;
}

MaterialId lodge(CellCoord p) {
    if (!kLodge.contains(p))
        return air;
    const auto height = p.y - kLodgeGround;
    const auto endDistance = std::abs(p.z - 1731);
    if (height == 12 - endDistance || height == 11 - endDistance)
        return roof;
    const bool insideWalls = p.x > 1180 && p.x < 1196 && p.z > 1725 && p.z < 1737;
    if (!insideWalls)
        return air;
    if (height == 0)
        return floorboard;
    if (p.z == 1736 && p.x >= 1190 && p.x <= 1194 && height < 8)
        return air;
    if (height < 11 - endDistance && (p.x == 1181 || p.x == 1195 || p.z == 1726 || p.z == 1736))
        return height >= 4 && height <= 6 && p.x >= 1183 && p.x <= 1187 ? window : siding;
    return air;
}

MaterialId station(CellCoord p) {
    if (!kStation.contains(p))
        return air;
    const auto height = p.y - kFenGround;
    const auto ridgeDistance = std::abs(p.x - 2053);
    if (height == 12 - ridgeDistance / 2)
        return roof;
    const bool insideWalls = p.x > 2047 && p.x < 2059 && p.z > 2915 && p.z < 2931;
    if (!insideWalls)
        return air;
    if (height == 0)
        return floorboard;
    if (p.x == 2058 && p.z >= 2918 && p.z <= 2921 && height < 8)
        return air;
    if (height < 12 - ridgeDistance / 2 &&
        (p.x == 2048 || p.x == 2058 || p.z == 2916 || p.z == 2930))
        return height >= 4 && height <= 6 && p.z >= 2924 && p.z <= 2928 ? window : trim;
    return air;
}

MaterialId cairnwatch(CellCoord p) {
    if (!kCairn.contains(p))
        return air;
    const auto height = p.y - kRidgeGround;
    const bool doorway = p.x <= 3029 && p.z >= 1738 && p.z <= 1742 && height < 7;
    if (doorway)
        return air;
    const bool wall = p.x <= 3029 || p.x >= 3040 || p.z <= 1729 || p.z >= 1742;
    const bool upper = height >= 13;
    const bool crenel = (p.x + p.z) % 4 < 2;
    if (height == 0 || height == 12 || (wall && (!upper || crenel)))
        return upper ? brick : stone;
    return air;
}

MaterialId small_structure(CellCoord p, const SmallStructure &structure) {
    const auto &box = structure.box;
    const auto x = p.x - box.min.x, y = p.y - box.min.y, z = p.z - box.min.z;
    const auto width = box.max.x - box.min.x, length = box.max.z - box.min.z;
    const auto roofBase = box.max.y - box.min.y - 3;
    if ((y == roofBase + (z > 1 && z < length - 2 ? 1 : 0)) ||
        (z > 2 && z < length - 3 && y == roofBase + 2))
        return roof;
    if (!y)
        return floorboard;
    if (x == 1 || x == width - 2) {
        if (z == 1 || z == length - 2)
            return trim;
        if (!structure.openShelter && y < roofBase)
            return y == 4 && z % 3 != 0 ? window : box.id;
    }
    if (z == 1 || z == length - 2) {
        if (structure.openShelter || y >= roofBase ||
            (z == length - 2 && std::abs(x - width / 2) <= 1 && y < 7))
            return air;
        if (x > 1 && x < width - 2)
            return y == 4 && x % 3 != 0 ? window : box.id;
    }
    return air;
}

struct TreeColumn {
    int ground{}, trunkHeight{}, leavesStart{}, leavesEnd{};
    bool trunk{}, spruce{};
    CellCoord root{};
};

TreeColumn nearby_tree(std::int64_t x, std::int64_t z, const GroundProfile &terrain,
                       bool withInlet) {
    if (terrain.surface != ground || terrain.depth > 0)
        return {};
    constexpr std::int64_t spacing = 20;
    const auto tx = floorDiv(x, spacing), tz = floorDiv(z, spacing);
    const auto seed = lattice(tx, tz, kSeed + 34);
    if (seed < (terrain.spruce > .45F ? .32F : .66F))
        return {};
    const auto cx = tx * spacing + 8 + static_cast<int>(lattice(tx, tz, kSeed + 37) * 5.0F);
    const auto cz = tz * spacing + 8 + static_cast<int>(lattice(tx, tz, kSeed + 42) * 5.0F);
    const auto dx = x - cx, dz = z - cz;
    const auto radiusSquared = dx * dx + dz * dz;
    if (radiusSquared > 16 ||
        route_grade(static_cast<float>(cx), static_cast<float>(cz)).distance < 7.0F ||
        pad_grade(static_cast<float>(cx), static_cast<float>(cz)).distance < 6.0F ||
        pond_radius_squared(cx, cz) < 1.35F)
        return {};
    const auto site = profile_at(cx, cz, withInlet);
    const int base = site.height;
    const CellCoord root = world_cell({cx, base, cz});
    if (site.surface != ground || site.depth > 0 || kBirch.contains_xz(cx, cz) ||
        !kWorldSceneBounds.contains(root))
        return {};
    if (site.spruce > .45F) {
        // Stagger pointed spruce silhouettes rather than recoloring birches.
        const int tier = static_cast<int>(radiusSquared / 4);
        const int stem = 13 + static_cast<int>(seed * 8.F);
        return {base, stem, base + 7 + tier, base + stem + 4 - tier, radiusSquared == 0, true, root};
    }
    if (base > 95)
        return {};
    const int height = 9 + static_cast<int>((seed - 0.66F) * 18.0F);
    const bool trunk = radiusSquared == 0;
    const bool crown = radiusSquared <= 9;
    return {base, height, base + height - (crown ? 4 : 2), base + height + (crown ? 3 : 0),
            trunk, false, root};
}

struct WildPlantColumn {
    MaterialId bloom{air};
    int height{};
    ScenePlant entity{};
};

WildPlantColumn wild_plant(std::int64_t x, std::int64_t z, const GroundProfile &terrain,
                           const TreeColumn &tree) noexcept {
    if (terrain.surface != ground || tree.trunk || tree.leavesEnd > 0)
        return {};
    // At most one wild plant per 16 x 16 cell. Keep the 10 species, not the carpet.
    constexpr std::int64_t spacing = 16;
    const auto tx = floorDiv(x, spacing), tz = floorDiv(z, spacing);
    const auto seed = lattice(tx, tz, kSeed + 100);
    if (seed < .60F)
        return {};
    const auto cx = tx * spacing + 1 + static_cast<int>(lattice(tx, tz, kSeed + 101) * 13.F);
    const auto cz = tz * spacing + 1 + static_cast<int>(lattice(tx, tz, kSeed + 102) * 13.F);
    if (x != cx || z != cz ||
        pad_grade(static_cast<float>(x), static_cast<float>(z)).distance < 5.F)
        return {};
    for (const auto &building : kSmallStructures)
        if (building.box.contains_xz(x, z))
            return {};
    if (kHouse.contains_xz(x, z) || kBirch.contains_xz(x, z) || kLodge.contains_xz(x, z) ||
        kStation.contains_xz(x, z) || kCairn.contains_xz(x, z) ||
        (x == kCrossroadsPost.x && z == kCrossroadsPost.z) ||
        (x == kPondPost.x && z == kPondPost.z))
        return {};
    for (const auto &blade : kSignBlades)
        if (blade.contains_xz(x, z))
            return {};
    constexpr std::array<MaterialId, 10> blooms{woodSorrel,    bluebell,    fern,    rush,
                                                marshMarigold, loosestrife, heather, fireweed,
                                                mountainAvens, cloudberry};
    constexpr std::array<int, 10> heights{1, 2, 1, 2, 1, 2, 1, 2, 1, 1};
    constexpr std::array<std::string_view, 10> names{
        "Wood sorrel", "Bluebell", "Fern", "Rush", "Marsh marigold", "Loosestrife",
        "Heather", "Fireweed", "Mountain avens", "Cloudberry"};
    const auto roll = static_cast<std::size_t>(lattice(tx, tz, kSeed + 103) * 3.F);
    const auto select = terrain.spruce > .45F                                       ? 8 + (roll % 2)
                        : terrain.fen > terrain.wood && terrain.fen > terrain.ridge ? 3 + roll % 3
                        : terrain.ridge > terrain.wood                              ? 6 + roll % 2
                                                                                    : roll % 3;
    return {blooms[select], heights[select], {world_cell({x, terrain.height, z}), names[select]}};
}

constexpr bool is_sign_post(std::int64_t x, std::int64_t z) noexcept {
    return (x == kCrossroadsPost.x && z == kCrossroadsPost.z) ||
           (x == kPondPost.x && z == kPondPost.z);
}

constexpr int kPostTop = kPlazaGround + 8;
constexpr std::array kSceneryBoxes{kHouse, kBirch, kLodge, kStation, kCairn};

// Conservative exclusive top: the shared per-voxel rules still decide which
// cells inside the envelope are actually occupied (windows, roof gaps, etc.).
int column_top(std::int64_t x, std::int64_t z, const GroundProfile &terrain, const TreeColumn &tree,
               const WildPlantColumn &plant) noexcept {
    int top = terrain.depth > 0 ? kPondSurface : terrain.height + plant.height;
    top = std::max(top, std::max(tree.leavesEnd, tree.ground + tree.trunkHeight));
    if (is_sign_post(x, z))
        top = std::max(top, kPostTop);
    for (const auto &box : kSignBlades)
        if (box.contains_xz(x, z))
            top = std::max(top, static_cast<int>(box.max.y));
    for (const auto &box : kSceneryBoxes)
        if (box.contains_xz(x, z))
            top = std::max(top, static_cast<int>(box.max.y));
    for (const auto &structure : kSmallStructures)
        if (structure.box.contains_xz(x, z))
            top = std::max(top, static_cast<int>(structure.box.max.y));
    return top;
}

MaterialId scene_voxel(CellCoord p, const GroundProfile &terrain, const TreeColumn &tree,
                       const WildPlantColumn &plant) {
    if (p.y < terrain.height - 3)
        return stone;
    if (p.y < terrain.height - 1)
        return earth;
    if (p.y < terrain.height)
        return terrain.surface;
    if (terrain.depth > 0 && p.y < kPondSurface)
        return water;
    for (const auto &sign : kSignBlades)
        if (sign.contains(p))
            return sign.id;
    if (is_sign_post(p.x, p.z) && p.y < kPostTop)
        return signPost;
    if (kHouse.contains(p))
        return cove_house(p);
    if (kBirch.contains(p))
        return crossroads_birch(p);
    if (kLodge.contains(p))
        return lodge(p);
    if (kStation.contains(p))
        return station(p);
    if (kCairn.contains(p))
        return cairnwatch(p);
    for (const auto &structure : kSmallStructures)
        if (structure.box.contains(p))
            return small_structure(p, structure);
    if (tree.trunk && p.y >= tree.ground && p.y < tree.ground + tree.trunkHeight)
        return tree.spruce ? spruceBark : p.y % 5 == 0 ? birchMark : birchBark;
    if (p.y >= tree.leavesStart && p.y < tree.leavesEnd)
        return tree.spruce ? spruceNeedles : birchLeaf;
    if (plant.height > 0 && p.y < terrain.height + plant.height)
        return p.y == terrain.height + plant.height - 1 ? plant.bloom : fern;
    return air;
}

#include "mountain_vista_scene.inl"
#include "mountain_vista_wildlife.inl"
#include "laboratory_scene.inl"

constexpr int kHaloSide = detail::ColumnField::side;
GroundProfile amplified_profile(int height) {
    const float t = static_cast<float>(height) / 512;
    return {height, 0, ground, {.23F + .48F * t, .37F + .36F * t, .26F + .51F * t, 1}};
}

MaterialId amplified_voxel(int y, int height) {
    return y >= height ? air : y == height - 1 ? ground : stone;
}

std::uint64_t grass_roll(std::int64_t x, std::int64_t z) {
    return CellHash::mix(static_cast<std::uint64_t>(x) +
                         CellHash::mix(static_cast<std::uint64_t>(z) + 109U));
}

bool grass_site(std::int64_t x, std::int64_t z) {
    const auto tile = grass_roll(floorDiv(x, kGrassPatchWidth), floorDiv(z, kGrassPatchWidth));
    // At most one rooted tuft in each aligned ground patch, with empty patches.
    if ((tile & 3U) != static_cast<std::uint64_t>(floorMod(x, kGrassPatchWidth)) ||
        ((tile >> 2U) & 3U) != static_cast<std::uint64_t>(floorMod(z, kGrassPatchWidth)))
        return false;
    const auto local = world_cell(kSpawn);
    const auto distance = std::hypot(static_cast<float>(x - local.x), static_cast<float>(z - local.z));
    const float density = 144.F * (1.F - smooth((distance - 120.F) / 75.F));
    return static_cast<float>((tile >> 8U) & 255U) < density;
}

void append_grass(SectionMesh &mesh, CellCoord root, Color groundTint) {
    const auto roll = grass_roll(root.x, root.z);
    const int blades = 3 + static_cast<int>((roll >> 12U) & 1U);
    constexpr float subdivision = kWorldVoxelSize / 4.F;
    const auto origin = cell_corner(root);
    for (int blade = 0; blade < blades; ++blade) {
        // An odd stride visits distinct subcells of the voxel's 4×4 footprint.
        const auto subcell = static_cast<unsigned>(roll + blade * 5U) & 15U;
        const auto shape = (roll >> (16 + blade * 9)) & 511U;
        const float height = .066F + .0075F * (shape & 15U);
        const float width = subdivision * (.35F + .045F * ((shape >> 4U) & 3U));
        const float shade = .86F + .045F * ((shape >> 6U) & 7U);
        const auto center = origin + Vec3{((subcell & 3U) + .5F) * subdivision, 0.F,
                                          ((subcell >> 2U) + .5F) * subdivision};
        const Vec3 minimum = center - Vec3{width * .5F, .001F, width * .5F};
        for (unsigned face : {0U, 1U, 2U, 4U, 5U}) {
            const auto index = static_cast<std::uint32_t>(mesh.vertices.size());
            for (const auto corner : detail::kFaceCorners[face]) {
                const float tip = corner.y == 1.F ? 1.11F : .76F;
                const Color color{groundTint.r * shade * tip, groundTint.g * shade * tip,
                                  groundTint.b * .79F * tip, 1.F};
                const auto position = minimum + Vec3{corner.x * width, corner.y * height,
                                                     corner.z * width};
                mesh.vertices.push_back({position - mesh.origin, detail::kFaceNormals[face],
                                         color, grassBlades});
            }
            for (const auto corner : detail::kTriangleCorners)
                mesh.indices.push_back(index + corner);
        }
    }
}

constexpr auto profile_index = detail::ColumnField::xz;
constexpr auto sample_index = detail::ColumnField::index;


// This recipe preserves the original procedural worlds, including the fast
// filled bedrock, per-ray tint, and grass ownership. Its mode never reaches
// the renderer, collision system, or streaming policy.
class DemoScene final : public WorldSceneProvider {
  public:
    explicit DemoScene(WorldMode mode);
    SceneBiome biome() const noexcept override;
    WorldBounds bounds() const noexcept override {
        if (laboratory()) return kLaboratoryBounds;
        return amplified() ? kXtremeBounds : mountain_vista() ? kMountainVistaBounds :
               kWorldSceneBounds;
    }
    const MaterialRegistry &materials() const noexcept override { return materials_; }
    bool amplified() const noexcept { return !heights_.empty(); }
    bool mountain_vista() const noexcept { return mode_ == WorldMode::mountainVista; }
    bool laboratory() const noexcept { return mode_ == WorldMode::laboratory; }
    bool has_test_fixtures() const noexcept override { return laboratory(); }
    bool includes_exterior_shell() const noexcept override { return laboratory(); }
    bool has_garden() const noexcept override { return mode_ == WorldMode::peaceful || mode_ == WorldMode::mini; }
    bool has_inlet() const noexcept { return mode_ == WorldMode::peaceful; }
    std::size_t plant_capacity() const noexcept override {
        return laboratory() || amplified() ? 0U : mountain_vista() ? kVistaPlantCapacity : kMaxPlantsPerColumn;
    }
    MaterialId deep_material() const noexcept override { return stone; }
    Vec3 spawn() const noexcept override;
    int ground_height(std::int64_t x, std::int64_t z) const override;
    DistantSurface navigation_surface(std::int64_t x, std::int64_t z) const override;
    DistantSurface exterior_surface(std::int64_t x, std::int64_t z) const override;
    MaterialId material(CellCoord cell) const override;
    std::optional<CellCoord> plant_owner(CellCoord cell, MaterialId id) const override;
    SceneColumnSample sample_column(std::int64_t x, std::int64_t z,
                                    std::span<MaterialId> cells) const override;
    ScenePackRay pack_ray(std::int64_t x, std::int64_t z, std::span<MaterialId> cells,
                          std::vector<ScenePlant> &roots, bool includeViews) const override;
    int packed_sample_height() const noexcept override {
        return mountain_vista() ? kVistaHighestMesh : static_cast<int>(bounds().max.y);
    }
    std::size_t packed_root_capacity(ColumnCoord column) const noexcept override;
    Color packed_material_tint(MaterialId id, Color tint) const override;
    void filter_packed_plants(std::vector<ScenePlant> &roots,
                              const TerrainDeltaSnapshot &snapshot) const override;
    void decorate_packed_section(SectionMesh &mesh, std::span<const ScenePlant> roots,
                                 const SceneTintAt &tint, std::size_t remaining) const override;

    BuiltColumn compile_column(ColumnCoord column, std::size_t byteLimit,
                                const TerrainDeltaSnapshot &snapshot) const override;
    void set_legacy_interior(SceneInterior);
    const SceneInterior *legacy_interior_at(std::int64_t x, std::int64_t z) const noexcept;
    TerrainPresentation terrain_presentation() const noexcept override;
    std::optional<LiquidSource> liquid_source() const noexcept override;
    SoundCue step_sound(MaterialId id) const noexcept override;
    std::span<const SoundSource> shore_sounds() const noexcept override;
    LiquidSpace liquid_space(CellCoord cell) const noexcept override;
    int pond_depth(std::int64_t x, std::int64_t z) const noexcept override;
    const std::array<std::array<Vec3, 6>, 2> & plant_positions() const noexcept override;
    std::span<const SceneObject> objects() const noexcept override;
    std::span<const SceneSign> signs() const noexcept override;
    std::span<const SceneNpc> npcs() const noexcept override;
    std::span<const SceneResident> residents() const noexcept override;
    std::span<const SceneResident> pond_life() const noexcept override;
    std::span<const CellCoord> saddle_route() const noexcept override;
    std::span<const SceneLandmark> landmarks() const noexcept override;
    std::span<const SceneItemPlacement> item_placements() const noexcept override;
    std::span<const LabStation> laboratory_stations() const noexcept override;
    std::optional<LabLeverPlacement> laboratory_lever() const noexcept override;
    const LabLightingPlacement * laboratory_lighting() const noexcept override;
    std::optional<LabPartitionPlacement> laboratory_partition() const noexcept override;
    std::optional<LabDemonstrator> laboratory_demonstrator() const noexcept override;
    std::optional<SceneTerrainControl> laboratory_terrain_control() const noexcept override;
    std::string_view laboratory_room(Vec3 feet) const noexcept override;
    std::span<const CellCoord> mountain_return() const noexcept override;
  private:
    WorldMode mode_;
    std::vector<std::uint16_t> heights_;
    std::vector<SceneInterior> legacyInteriors_;
    std::vector<SceneLandmark> legacyLandmarks_;
    MaterialRegistry materials_;
};

DemoScene::DemoScene(WorldMode mode) : mode_(mode) {
    if (mode == WorldMode::xtreme) {
        heights_.reserve(kHeightSide * kHeightSide);
        for (int z = 0; z < kHeightSide; ++z)
            for (int x = 0; x < kHeightSide; ++x) {
                // Low perimeter keeps the exposed outer cliff inside the same mesh budget.
                const bool edge = x == 0 || z == 0 || x == kHeightSide - 1 || z == kHeightSide - 1;
                heights_.push_back(
                    edge ? 8 : static_cast<std::uint16_t>(12 + 488 * lattice(x, z, kSeed)));
            }
    }
    const birch::Material authored[] = {
        {"world:stone", {0.42F, 0.39F, 0.35F, 1}},
        {"world:earth", {0.37F, 0.27F, 0.19F, 1}},
        {"world:ground", {0.38F, 0.51F, 0.30F, 1}},
        {"world:path", {0.57F, 0.47F, 0.33F, 1}},
        {"world:tilled-soil", {0.29F, 0.19F, 0.13F, 1}},
        {"world:shore", {0.60F, 0.54F, 0.36F, 1}},
        {"world:pond", kDeepWater, false, true, true},
        {"world:siding", {0.73F, 0.50F, 0.31F, 1}},
        {"world:trim", {0.38F, 0.24F, 0.17F, 1}},
        {"world:roof", {0.42F, 0.22F, 0.17F, 1}},
        {"world:brick", {0.57F, 0.33F, 0.25F, 1}},
        {"world:window", {0.40F, 0.61F, 0.67F, 1}},
        {"world:floorboard", {0.58F, 0.43F, 0.27F, 1}},
        {"world:birch-bark", {0.80F, 0.77F, 0.67F, 1}},
        {"world:birch-mark", {0.32F, 0.28F, 0.24F, 1}},
        {"world:birch-leaf", {0.37F, 0.55F, 0.20F, 1}, false, true},
        {"world:sign-post", {0.44F, 0.29F, 0.16F, 1}},
        {"world:birchwood-blade", {0.56F, 0.68F, 0.39F, 1}},
        {"world:alderfen-blade", {0.39F, 0.65F, 0.61F, 1}},
        {"world:ember-ridge-blade", {0.77F, 0.50F, 0.29F, 1}},
        {"world:pond-blade", {0.32F, 0.54F, 0.69F, 1}},
        {"world:spruce-bark", {.37F, .28F, .22F, 1}},
        {"world:spruce-needles", {.19F, .40F, .35F, 1}, false, true},
        {"world:wild-cloudberry", {.93F, .52F, .20F, 1}, false, true},
        {"world:wild-wood-sorrel", {.49F, .73F, .38F, 1}, false, true},
        {"world:wild-bluebell", {.47F, .51F, .83F, 1}, false, true},
        {"world:wild-fern", {.31F, .59F, .31F, 1}, false, true},
        {"world:wild-rush", {.49F, .62F, .29F, 1}, false, true},
        {"world:wild-marsh-marigold", {.95F, .69F, .23F, 1}, false, true},
        {"world:wild-loosestrife", {.74F, .34F, .57F, 1}, false, true},
        {"world:wild-heather", {.68F, .53F, .67F, 1}, false, true},
        {"world:wild-fireweed", {.80F, .39F, .54F, 1}, false, true},
        {"world:wild-mountain-avens", {.84F, .83F, .63F, 1}, false, true},
        {"world:vista-granite", {.49F, .50F, .52F, 1}},
        {"world:vista-scree", {.60F, .58F, .55F, 1}},
        {"world:vista-trail", {.47F, .40F, .31F, 1}},
        {"world:glass", {.62F, .81F, .84F, .17F}},
        {"world:grass-blades", {.41F, .58F, .25F, 1.F}, false},
        {"world:lab-panel", {.72F, .76F, .77F, 1}},
        {"world:lab-floor", {.57F, .64F, .67F, 1}},
        {"world:lab-mark", {.88F, .67F, .25F, 1}},
        {"world:lab-tile", {.28F, .47F, .56F, 1}},
        {"world:lab-pace", {.57F, .41F, .81F, 1}},
        {"world:lab-surge", {.82F, .34F, .62F, 1}},
        {"world:lab-reset", {.86F, .89F, .89F, 1}},
        {"world:lab-moss-stone", {.29F, .47F, .26F, 1.F}},
    };
    static_assert(std::size(authored) + 1 == vistaSchist);
    for (const auto &material : authored)
        materials_.add(material);
    if (mountain_vista()) {
        // Scoped to Vista so published dictionaries of the other packed worlds stay stable.
        materials_.add({"world:vista-schist", {.39F,.45F,.47F,1.F}});
        materials_.add({"world:vista-lichen", {.46F,.51F,.37F,1.F}});
    }
}

TerrainPresentation DemoScene::terrain_presentation() const noexcept {
    // An interior map and exterior coverage are different products; a game
    // can choose not to draw exterior patches without losing that capability.
    return {has_garden() ? 512 : 1152, mode_ != WorldMode::mini && !laboratory()};
}

int DemoScene::ground_height(std::int64_t x, std::int64_t z) const {
    if (!bounds().contains({x, 0, z}))
        return 0;
    if (laboratory()) {
        if (const auto *interior = legacy_interior_at(x, z))
            return interior->floor;
        return lab_floor(x, z);
    }
    if (amplified()) {
        const auto i =
            static_cast<std::size_t>((z / kHeightSpacing) * kHeightSide + x / kHeightSpacing);
        const float u = smooth(static_cast<float>(x % kHeightSpacing) / kHeightSpacing);
        const float v = smooth(static_cast<float>(z % kHeightSpacing) / kHeightSpacing);
        return static_cast<int>(std::round(std::lerp(
            std::lerp(float(heights_[i]), float(heights_[i + 1]), u),
            std::lerp(float(heights_[i + kHeightSide]), float(heights_[i + kHeightSide + 1]), u),
            v)));
    }
    return mountain_vista() ? vista_profile(x, z).height
                            : profile_at(x - kWorldOffset, z - kWorldOffset, has_inlet()).height;
}

DistantSurface DemoScene::navigation_surface(std::int64_t x, std::int64_t z) const {
    if (laboratory()) {
        // The indoor plan looks through the roof to the actual floor, basin and walls.
        const int floor = ground_height(x, z);
        const auto above = material({x, floor, z});
        if (materials_[above].liquid)
            return {kLabFloor - 1, {.19F, .43F, .54F, 1.F}};
        const auto floorMaterial = material({x, floor - 1, z});
        if (materials_[above].solid)
            return {floor + 1, Color{.25F, .31F, .34F, 1.F}};
        return {floor, materials_[floorMaterial].color};
    }
    const auto terrain = amplified() ? amplified_profile(ground_height(x, z))
                                     : mountain_vista() ? vista_profile(x, z)
                                                        : profile_at(x - kWorldOffset, z - kWorldOffset, has_inlet());
    if (terrain.depth > 0)
        return mountain_vista() ? DistantSurface{terrain.height + terrain.depth, vista_water_color(terrain.depth)}
                                : DistantSurface{kPondSurface, pond_water_color(terrain.depth)};
    return {terrain.height, terrain.surface == ground ? terrain.tint : materials_[terrain.surface].color};
}

DistantSurface DemoScene::exterior_surface(std::int64_t x, std::int64_t z) const {
    if (laboratory()) {
        // This coverage represents the immutable shell, never the movable partition.
        const auto roof = material({x, kLabRoof, z});
        if (roof != air)
            return {kLabRoof + 1, materials_[roof].color};
    }
    return navigation_surface(x, z);
}

std::span<const SceneResident> DemoScene::residents() const noexcept {
    const std::span residents{kResidents};
    switch (mode_) {
    case WorldMode::peaceful:
        return residents;
    case WorldMode::mini:
        return residents.first(kCoveResidentCount);
    case WorldMode::mountainVista: {
        static const auto wildlife = vista_residents();
        return wildlife;
    }
    default:
        return {};
    }
}

std::span<const SceneResident> DemoScene::pond_life() const noexcept {
    return mode_ == WorldMode::peaceful
               ? std::span<const SceneResident>{kResidents}.subspan(kCoveResidentCount)
               : std::span<const SceneResident>{};
}

std::optional<LiquidSource> DemoScene::liquid_source() const noexcept {
    if (!has_inlet())
        return {};
    return LiquidSource{world_cell(kInletGrade.front()), water, {.23F, .36F, .31F, .58F}};
}

SoundCue DemoScene::step_sound(MaterialId material) const noexcept {
    switch (material) {
    case siding:
    case trim:
    case floorboard:
        return SoundCue::wood;
    case path:
    case vistaTrail:
    case earth:
    case tilled:
        return SoundCue::dirt;
    case labPanel:
    case labFloor:
    case labMark:
    case labTile:
    case labPace:
    case labSurge:
    case labReset:
    case vistaScree:
    case vistaGranite:
    case vistaSchist:
    case stone:
    case brick:
        return SoundCue::gravel;
    case shoreline:
    case vistaLichen:
    case ground:
        return SoundCue::grass;
    default:
        return SoundCue::none;
    }
}

std::span<const SoundSource> DemoScene::shore_sounds() const noexcept {
    if (mountain_vista()) {
        static constexpr std::array vistaWater{
            SoundSource{1, absolute_feet_at({2484, 140, 2692}), SoundCue::shore, .33F},
            SoundSource{2, absolute_feet_at({2405, 119, 3063}), SoundCue::shore, .29F},
            SoundSource{3, absolute_feet_at({2254, 107, 3192}), SoundCue::shore, .38F},
            SoundSource{4, absolute_feet_at({2444, 107, 3443}), SoundCue::shore, .41F},
        };
        return vistaWater;
    }
    static constexpr std::array shore{
        SoundSource{1, feet_at({2002, kPondSurface, 2169}), SoundCue::shore, .55F},
        SoundSource{2, feet_at({2049, kPondSurface, 2207}), SoundCue::shore, .55F},
        SoundSource{3, feet_at({2002, kPondSurface, 2246}), SoundCue::shore, .55F},
        SoundSource{4, feet_at({1953, kPondSurface, 2207}), SoundCue::shore, .55F},
    };
    const auto center = world_cell(kPondCenter);
    const auto playable = mode_ == WorldMode::mini ? scene_bounds(true) : bounds();
    return playable.contains(center) && pond_depth(center.x, center.z) > 0
               ? std::span<const SoundSource>{shore} : std::span<const SoundSource>{};
}

LiquidSpace DemoScene::liquid_space(CellCoord cell) const noexcept {
    if (!has_inlet() || !bounds().contains(cell))
        return LiquidSpace::blocked;
    const auto x = cell.x - kWorldOffset, z = cell.z - kWorldOffset;
    const auto channel = inlet_footprint(x, z);
    if (channel.distance > channel.wetRadius)
        return LiquidSpace::blocked;
    const auto depth = pond_depth_from_radius(pond_radius_squared(x, z));
    if (depth > 0) {
        // The pond absorbs the inlet. An air voxel at the lip lets a higher
        // adjacent creek voxel drop into the pond instead of damming at y=32.
        if (cell.y == kPondSurface)
            return LiquidSpace::flowable;
        if (cell.y == kPondSurface - 1)
            return LiquidSpace::receivingWater;
        return LiquidSpace::blocked;
    }
    const auto bed = static_cast<int>(std::round(channel.bed));
    return cell.y == bed || cell.y == bed + 1 ? LiquidSpace::flowable
                                               : LiquidSpace::blocked;
}

int DemoScene::pond_depth(std::int64_t x, std::int64_t z) const noexcept {
    if (mountain_vista())
        return bounds().contains({x,0,z}) ? vista_profile(x,z).depth : 0;
    return !has_garden()
               ? 0
               : pond_depth_from_radius(pond_radius_squared(x - kWorldOffset, z - kWorldOffset));
}

MaterialId DemoScene::material(CellCoord cell) const {
    if (!bounds().contains(cell))
        return air;
    if (laboratory()) {
        if (const auto *interior = legacy_interior_at(cell.x, cell.z);
            interior && interior->bounds.contains(cell)) {
            const auto id = interior->material(cell);
            if (!materials_.valid(id))
                throw std::out_of_range("legacy scene interior provided an unknown material ID");
            return id;
        }
        return lab_voxel(cell);
    }
    if (amplified())
        return amplified_voxel(static_cast<int>(cell.y), ground_height(cell.x, cell.z));
    if (mountain_vista()) {
        const auto terrain = vista_profile(cell.x, cell.z);
        const auto tree = vista_tree(cell.x, cell.z, terrain);
        return vista_voxel(cell, terrain, tree, vista_plant(cell.x, cell.z, terrain, tree));
    }
    cell.x -= kWorldOffset;
    cell.z -= kWorldOffset;
    const auto terrain = profile_at(cell.x, cell.z, has_inlet());
    const auto tree = nearby_tree(cell.x, cell.z, terrain, has_inlet());
    return scene_voxel(cell, terrain, tree, wild_plant(cell.x, cell.z, terrain, tree));
}

std::optional<CellCoord> DemoScene::plant_owner(CellCoord cell, MaterialId id) const {
    // The ray already looked up a resident voxel. Common terrain hits should
    // not re-run vegetation placement on the game thread.
    const bool treeVoxel = id == birchBark || id == birchMark || id == birchLeaf ||
                           id == spruceBark || id == spruceNeedles;
    const bool wildVoxel = id >= cloudberry && id <= mountainAvens;
    if ((!treeVoxel && !wildVoxel) || amplified() || !bounds().contains(cell))
        return {};
    if (wildVoxel)
        return CellCoord{cell.x, ground_height(cell.x, cell.z), cell.z};
    if (mountain_vista())
        return vista_tree(cell.x, cell.z, vista_profile(cell.x, cell.z)).root;
    cell.x -= kWorldOffset;
    cell.z -= kWorldOffset;
    if (kBirch.contains(cell))
        return world_cell(kTree);
    return nearby_tree(cell.x, cell.z, profile_at(cell.x, cell.z, has_inlet()), has_inlet()).root;
}

Vec3 DemoScene::spawn() const noexcept {
    if (laboratory())
        return absolute_feet_at(kLabSpawn);
    if (amplified())
        return absolute_feet_at({32768, ground_height(32768, 32768), 32768});
    return mountain_vista() ? absolute_feet_at(kVistaDeckSpawn) : feet_at(kSpawn);
}

const std::array<std::array<Vec3, 6>, 2> &DemoScene::plant_positions() const noexcept {
    return kPlantPositions;
}

std::span<const SceneObject> DemoScene::objects() const noexcept {
    if (laboratory()) return {};
    if (mountain_vista())
        return kVistaObjects;
    if (amplified())
        return {};
    return kObjects;
}

std::span<const SceneSign> DemoScene::signs() const noexcept {
    if (laboratory()) return kLabSigns;
    if (mountain_vista())
        return kVistaSigns;
    if (amplified())
        return {};
    return kSigns;
}

std::span<const SceneNpc> DemoScene::npcs() const noexcept {
    if (laboratory()) return {};
    if (mountain_vista())
        return kVistaNpcs;
    if (amplified())
        return {};
    return kNpcStarts;
}

std::span<const CellCoord> DemoScene::saddle_route() const noexcept {
    if (!has_garden())
        return {};
    return kSaddleWorldRoute;
}

std::span<const SceneItemPlacement> DemoScene::item_placements() const noexcept {
    return laboratory() ? std::span<const SceneItemPlacement>{kLabItems} : std::span<const SceneItemPlacement>{};
}

std::span<const LabStation> DemoScene::laboratory_stations() const noexcept {
    return laboratory() ? std::span<const LabStation>{kLabPads} : std::span<const LabStation>{};
}

std::optional<LabLeverPlacement> DemoScene::laboratory_lever() const noexcept {
    return laboratory() ? std::optional{kLabLever} : std::nullopt;
}

const LabLightingPlacement *DemoScene::laboratory_lighting() const noexcept {
    return laboratory() ? &kLabLighting : nullptr;
}

std::optional<LabPartitionPlacement> DemoScene::laboratory_partition() const noexcept {
    return laboratory() ? std::optional{kLabPartition} : std::nullopt;
}

std::optional<LabDemonstrator> DemoScene::laboratory_demonstrator() const noexcept {
    return laboratory() ? std::optional{kLabPilot} : std::nullopt;
}

std::optional<SceneTerrainControl> DemoScene::laboratory_terrain_control() const noexcept {
    return laboratory() ? std::optional{kLabTerrainControl} : std::nullopt;
}

namespace {
bool interior_contains(WorldBounds bounds, Vec3 p) noexcept {
    const auto min = cell_corner(bounds.min);
    const auto max = cell_corner(bounds.max);
    return p.x >= min.x && p.y >= min.y && p.z >= min.z &&
           p.x < max.x && p.y < max.y && p.z < max.z;
}
} // namespace

const SceneInterior *DemoScene::legacy_interior_at(std::int64_t x, std::int64_t z) const noexcept {
    for (const auto &interior : legacyInteriors_)
        if (interior.bounds.contains({x, 0, z}))
            return &interior;
    return nullptr;
}

void DemoScene::set_legacy_interior(SceneInterior interior) {
    const auto box = interior.bounds;
    const bool overlaps = std::ranges::any_of(legacyInteriors_, [&](const SceneInterior &existing) {
        const auto &b = existing.bounds;
        return box.min.x < b.max.x && b.min.x < box.max.x &&
               box.min.z < b.max.z && b.min.z < box.max.z;
    });
    if (!laboratory() || overlaps || legacyInteriors_.size() >= 8 || !interior.material ||
        interior.landmark.name.empty() ||
        box.min.y != 0 || box.max.y > kLabRoof + 1 || !bounds().contains(box.min) ||
        box.max.x <= box.min.x || box.max.z <= box.min.z || box.max.y <= box.min.y ||
        !bounds().contains({box.max.x - 1, box.max.y - 1, box.max.z - 1}) ||
        interior.floor <= box.min.y || interior.floor >= box.max.y ||
        !finite(interior.landmark.position) || !interior_contains(box, interior.landmark.position))
        throw std::invalid_argument("Invalid legacy scene interior");
    if (legacyInteriors_.empty())
        legacyLandmarks_.assign(kLabLandmarks.begin(), kLabLandmarks.end());
    legacyLandmarks_.push_back(interior.landmark);
    legacyInteriors_.push_back(std::move(interior));
}

std::string_view DemoScene::laboratory_room(Vec3 feet) const noexcept {
    if (!laboratory())
        return {};
    for (const auto &interior : legacyInteriors_)
        if (interior_contains(interior.bounds, feet))
            return interior.landmark.name;
    const auto x = feet.x / kWorldVoxelSize;
    const auto z = feet.z / kWorldVoxelSize;
    if (environment_footprint(static_cast<std::int64_t>(std::floor(x)),
                              static_cast<std::int64_t>(std::floor(z))))
        return "Environment";
    if (lighting_footprint(static_cast<std::int64_t>(std::floor(x)),
                           static_cast<std::int64_t>(std::floor(z))))
        return "Lighting Chamber";
    if (x <= kLabWestWall)
        return "Movement and basin";
    if (x < kLabEastWall + 1)
        return "Central hall";
    return z < 83 ? "Leap" : z < 155 ? "Breath" : "Overlap";
}

std::span<const SceneLandmark> DemoScene::landmarks() const noexcept {
    if (!legacyInteriors_.empty()) return legacyLandmarks_;
    if (laboratory())
        return kLabLandmarks;
    if (mountain_vista())
        return kVistaLandmarks;
    if (amplified())
        return {};
    return kLandmarks;
}

std::span<const CellCoord> DemoScene::mountain_return() const noexcept {
    return mountain_vista() ? std::span<const CellCoord>{kVistaDescent}
                           : std::span<const CellCoord>{};
}

SceneBiome DemoScene::biome() const noexcept {
    switch (mode_) {
    case WorldMode::mini: return {"birch-demo:mini", "Mini"};
    case WorldMode::xtreme: return {"birch-demo:xtreme", "XTREME Mode"};
    case WorldMode::mountainVista: return {"birch-demo:mountain-vista", "Mountain Vista"};
    case WorldMode::laboratory: return {"birch-demo:laboratory", "The Laboratory"};
    case WorldMode::peaceful: return {"birch-demo:peaceful", "Peaceful Realm"};
    }
    return {};
}

SceneColumnSample DemoScene::sample_column(std::int64_t x, std::int64_t z,
                                          std::span<MaterialId> cells) const {
    // Exact per-ray fallback for tools. Runtime uses the bulk recipe below.
    int top = 0;
    for (std::size_t y = 0; y < cells.size(); ++y) {
        cells[y] = material({x, static_cast<std::int64_t>(y), z});
        if (cells[y] != air) top = static_cast<int>(y + 1);
    }
    return {top};
}

} // namespace

DemoWorldDefinition::DemoWorldDefinition(WorldMode mode)
    : WorldDefinition(std::make_shared<DemoScene>(mode)) {}

void add_demo_interior(WorldDefinition &world, SceneInterior interior) {
    const auto *source = dynamic_cast<const DemoScene *>(world.authored_provider());
    if (!source) throw std::invalid_argument("Interior requires a Birch Demo source");
    // Copy before authoring so a second definition cannot mutate a mounted source.
    auto next = std::make_shared<DemoScene>(*source);
    next->set_legacy_interior(std::move(interior));
    world = WorldDefinition(std::move(next));
}

std::size_t DemoScene::packed_root_capacity(ColumnCoord column) const noexcept {
    const bool grass = has_garden() &&
        std::max(std::abs(column.x - kMiniColumn.x), std::abs(column.z - kMiniColumn.z)) <=
            kGrassColumnRadius;
    return plant_capacity() + (grass ? kMaxGrassTuftsPerColumn : 0U);
}

Color DemoScene::packed_material_tint(MaterialId id, Color tint) const {
    return id == ground || id == water ? tint : materials_[id].color;
}

void DemoScene::filter_packed_plants(std::vector<ScenePlant> &roots,
                                     const TerrainDeltaSnapshot &snapshot) const {
    if (!has_garden() || snapshot.size() == 0) return;
    std::erase_if(roots, [&](const ScenePlant &p) {
        if (p.name != "Grass tuft") return false;
        const auto root = p.root;
        const auto support = snapshot.override_at({root.x, root.y - 1, root.z});
        const auto occupying = snapshot.override_at(root);
        return (support && *support != ground) || (occupying && *occupying != air);
    });
}

void DemoScene::decorate_packed_section(SectionMesh &mesh, std::span<const ScenePlant> roots,
                                        const SceneTintAt &tint, std::size_t remaining) const {
    if (!has_garden()) return;
    const auto decorates = [&](const ScenePlant &p) {
        return p.name == "Grass tuft" && sectionOf({p.root.x, p.root.y - 1, p.root.z}) == mesh.section;
    };
    const auto count = static_cast<std::size_t>(std::count_if(roots.begin(), roots.end(), decorates));
    if (count == 0) return;
    const auto faces = count * 4U * 5U;
    constexpr auto faceBytes = 4U * sizeof(Vertex) + 6U * sizeof(std::uint32_t);
    if (detail::mesh_storage_bytes(mesh) + faces * faceBytes > remaining)
        throw std::length_error("grass mesh exceeds reserved column bytes");
    mesh.vertices.reserve(mesh.vertices.size() + faces * 4U);
    mesh.indices.reserve(mesh.indices.size() + faces * 6U);
    for (const auto &root : roots)
        if (decorates(root)) append_grass(mesh, root.root, tint(root.root, ground));
}

ScenePackRay DemoScene::pack_ray(std::int64_t x, std::int64_t z, std::span<MaterialId> cells,
                                 std::vector<ScenePlant> &roots, bool includeViews) const {
    if (!bounds().contains({x, 0, z})) return {};
    if (laboratory()) {
        // Keep the cartographic floor, waterline and visible roof independent.
        const auto depth = static_cast<float>(kLabFloor - 1 - lab_floor(x, z));
        const Color tint{.17F, .36F, .43F, std::lerp(.44F, .66F, std::clamp(depth / 7.F, 0.F, 1.F))};
        const auto *interior = legacy_interior_at(x, z);
        for (int y = 0; y <= kLabRoof; ++y)
            cells[static_cast<std::size_t>(y)] = interior && y < interior->bounds.max.y
                ? material({x, y, z}) : lab_voxel({x, y, z});
        return {kLabRoof + 1, includeViews ? ground_height(x, z) : 0,
                includeViews ? navigation_surface(x, z) : DistantSurface{},
                includeViews ? exterior_surface(x, z) : DistantSurface{}, tint};
    }

    const bool vista = mountain_vista();
    const auto ax = vista ? x : x - kWorldOffset, az = vista ? z : z - kWorldOffset;
    const auto terrain = amplified() ? amplified_profile(ground_height(x, z))
                                     : vista ? vista_profile(ax, az) : profile_at(ax, az, has_inlet());
    const auto tree = amplified() ? TreeColumn{}
                     : vista ? vista_tree(ax, az, terrain) : nearby_tree(ax, az, terrain, has_inlet());
    const auto plant = amplified() ? WildPlantColumn{}
                      : vista ? vista_plant(ax, az, terrain, tree) : wild_plant(ax, az, terrain, tree);
    const auto column = columnOf({x, 0, z});
    const bool grass = has_garden() && packed_root_capacity(column) > plant_capacity();
    if (has_garden() && world_cell(kTree).x == x && world_cell(kTree).z == z)
        roots.push_back({world_cell(kTree), "Birch tree"});
    if (tree.trunk) roots.push_back({tree.root, tree.spruce ? "Spruce tree" : vista ? "Yellow birch" : "Birch tree"});
    if (plant.height > 0) roots.push_back(plant.entity);
    if (grass && terrain.surface == ground && plant.height == 0 && !tree.trunk && grass_site(x, z) &&
        scene_voxel({ax, terrain.height, az}, terrain, tree, plant) == air)
        roots.push_back({{x, terrain.height, z}, "Grass tuft"});
    auto tint = terrain.tint;
    if (terrain.depth > 0) {
        if (vista)
            tint = vista_water_color(terrain.depth);
        else {
            tint = pond_water_color(terrain.depth);
            tint.a = std::lerp(.34F, .79F, smooth((terrain.depth - 1.F) / 13.F));
        }
    }
    const int top = std::min(static_cast<int>(cells.size()),
        amplified() ? terrain.height : vista ? vista_column_top(ax, az, terrain, tree, plant)
                                            : column_top(ax, az, terrain, tree, plant));
    const int interiorTop = vista ? std::clamp(terrain.height - kVistaRockSkin, 0, top) : 0;
    std::fill_n(cells.begin(), interiorTop, stone);
    for (int y = interiorTop; y < top; ++y)
        cells[static_cast<std::size_t>(y)] = vista ? vista_voxel({ax, y, az}, terrain, tree, plant)
            : amplified() ? amplified_voxel(y, terrain.height) : scene_voxel({ax, y, az}, terrain, tree, plant);
    const auto nav = !includeViews ? DistantSurface{} : terrain.depth > 0
        ? (vista ? DistantSurface{terrain.height + terrain.depth, vista_water_color(terrain.depth)}
                 : DistantSurface{kPondSurface, pond_water_color(terrain.depth)})
        : DistantSurface{terrain.height, terrain.surface == ground ? terrain.tint : materials_[terrain.surface].color};
    return {top, terrain.height, nav, nav, tint};
}


BuiltColumn DemoScene::compile_column(ColumnCoord column, std::size_t byteLimit,
                                       const TerrainDeltaSnapshot &snapshot) const {
    const auto &world = *this;
    const int height = static_cast<int>(bounds().max.y);
    const bool vista = world.mountain_vista();
    const bool growGrass = world.has_garden() &&
        std::max(std::abs(column.x - kMiniColumn.x), std::abs(column.z - kMiniColumn.z)) <=
            kGrassColumnRadius;
    const auto plantCapacity = world.plant_capacity() +
        (growGrass ? kMaxGrassTuftsPerColumn : 0U);
    std::map<SectionCoord, std::vector<CellCoord>> grass;
    const auto fill = [&](detail::ColumnField &field, std::vector<ScenePlant> &roots) {
        const auto base = field.origin;
        auto &samples = field.cells;
        auto &tints = field.tints;
        auto &highest = field.highest;
        auto &stoneTop = field.uniformBelow;
        if (world.has_garden() && columnOf(world_cell(kTree)) == column)
            roots.push_back({world_cell(kTree), "Birch tree"});
        for (int z = 0; z < kHaloSide; ++z)
            for (int x = 0; x < kHaloSide; ++x) {
                const auto worldX = base.x + x - 1, worldZ = base.z + z - 1;
                if (!world.bounds().contains({worldX, 0, worldZ})) {
                    stoneTop = 0; // World-edge air must still expose the cliff face.
                    continue;
                }
                if (world.laboratory()) {
                    const float depth = static_cast<float>(kLabFloor - 1 - lab_floor(worldX, worldZ));
                    tints[profile_index(x, z)] = {.17F, .36F, .43F,
                                                  std::lerp(.44F, .66F, std::clamp(depth / 7.F, 0.F, 1.F))};
                    samples[sample_index(x, -1, z)] = stone;
                    const auto *interior = world.legacy_interior_at(worldX, worldZ);
                    for (int y = 0; y <= kLabRoof; ++y)
                        samples[sample_index(x, y, z)] =
                            interior && y < interior->bounds.max.y
                                ? world.material({worldX, y, worldZ}) : lab_voxel({worldX, y, worldZ});
                    highest = kLabRoof + 1;
                    stoneTop = 0;
                    continue;
                }
                const auto authorX = vista ? worldX : worldX - kWorldOffset;
                const auto authorZ = vista ? worldZ : worldZ - kWorldOffset;
                const auto terrain = world.amplified()
                                         ? amplified_profile(world.ground_height(worldX, worldZ))
                                         : vista ? vista_profile(authorX, authorZ)
                                                 : profile_at(authorX, authorZ, world.has_inlet());
                const auto tree = world.amplified() ? TreeColumn{}
                                : vista ? vista_tree(authorX, authorZ, terrain)
                                        : nearby_tree(authorX, authorZ, terrain, world.has_inlet());
                const auto plant = world.amplified() ? WildPlantColumn{}
                                 : vista ? vista_plant(authorX, authorZ, terrain, tree)
                                         : wild_plant(authorX, authorZ, terrain, tree);
                // Halo voxels may project a neighbor's tree, but never duplicate its entity.
                if (x > 0 && x < kHaloSide - 1 && z > 0 && z < kHaloSide - 1) {
                    if (tree.trunk)
                        roots.push_back({tree.root, tree.spruce ? "Spruce tree" : vista ? "Yellow birch" : "Birch tree"});
                    if (plant.height > 0)
                        roots.push_back(plant.entity);
                    if (growGrass && terrain.surface == ground && plant.height == 0 &&
                        !tree.trunk && grass_site(worldX, worldZ) &&
                        scene_voxel({authorX, terrain.height, authorZ}, terrain, tree, plant) == air) {
                        const CellCoord root{worldX, terrain.height, worldZ};
                        roots.push_back({root, "Grass tuft"});
                        // The supporting section owns the batch, even when the soil's top
                        // is on a vertical section boundary. Blades never enter voxel storage.
                        grass[sectionOf({worldX, terrain.height - 1, worldZ})].push_back(root);
                    }
                }
                auto tint = terrain.tint;
                if (terrain.depth > 0) {
                    if (vista)
                        tint = vista_water_color(terrain.depth);
                    else {
                        tint = pond_water_color(terrain.depth);
                        tint.a = std::lerp(.34F, .79F, smooth((terrain.depth - 1.F) / 13.F));
                    }
                }
                tints[profile_index(x, z)] = tint;
                // The lower face of the world is never exposed to play. The
                // mesher's halo continues bedrock there to omit buried faces.
                samples[sample_index(x, -1, z)] = stone;
                const int top = std::min(
                    height, world.amplified() ? terrain.height
                          : vista ? vista_column_top(authorX, authorZ, terrain, tree, plant)
                                  : column_top(authorX, authorZ, terrain, tree, plant));
                highest = std::max(highest, top);
                stoneTop = std::min(stoneTop, terrain.height - (vista ? kVistaRockSkin : 3));
                if (vista) {
                    // Mountain bedrock can be hundreds of voxels deep. Avoid querying
                    // landmarks and plants for each interior cell.
                    const int interiorTop = std::max(0, terrain.height - kVistaRockSkin);
                    for (int y = 0; y < interiorTop; ++y)
                        samples[sample_index(x, y, z)] = stone;
                    for (int y = interiorTop; y < top; ++y)
                        samples[sample_index(x, y, z)] =
                            vista_voxel({authorX, y, authorZ}, terrain, tree, plant);
                } else {
                    for (int y = 0; y < top; ++y)
                        samples[sample_index(x, y, z)] =
                            world.amplified() ? amplified_voxel(y, terrain.height)
                                              : scene_voxel({authorX, y, authorZ}, terrain, tree, plant);
                }
            }
        // Grass has one rooted entity and one decoration, not a second source
        // of truth. Do not leave floating blades after the supporting voxel is
        // removed. Other authored entity identities do not change on remesh.
        if (snapshot.size() && !grass.empty()) {
            const auto survives = [&](CellCoord root) {
                const auto support = snapshot.override_at({root.x, root.y - 1, root.z});
                const auto occupying = snapshot.override_at(root);
                return (!support || *support == ground) && (!occupying || *occupying == air);
            };
            for (auto &[section, tufts] : grass) {
                (void)section;
                std::erase_if(tufts, [&](CellCoord root) { return !survives(root); });
            }
            std::erase_if(roots, [&](const ScenePlant &p) {
                return p.name == "Grass tuft" && !survives(p.root);
            });
        }
    };
    const auto tint = [&](const detail::ColumnField &field, CellCoord c, MaterialId id) {
        return id == ground || id == water ? field.tint_at(c) : world.materials()[id].color;
    };
    const auto decorate = [&](const detail::ColumnField &field, SectionMesh &mesh, std::size_t remaining) {
        const auto tufts = grass.find(mesh.section);
        if (tufts == grass.end()) return;
        const auto faces = tufts->second.size() * 4U * 5U;
        constexpr auto faceBytes = 4U * sizeof(Vertex) + 6U * sizeof(std::uint32_t);
        if (detail::mesh_storage_bytes(mesh) + faces * faceBytes > remaining)
            throw std::length_error("grass mesh exceeds reserved column bytes");
        mesh.vertices.reserve(mesh.vertices.size() + faces * 4U);
        mesh.indices.reserve(mesh.indices.size() + faces * 6U);
        for (const auto root : tufts->second)
            append_grass(mesh, root, tint(field, root, ground));
    };
    return detail::compile_column(column, height, vista ? kVistaHighestMesh : height, stone,
                                  plantCapacity, world.materials(), snapshot, byteLimit,
                                  fill, tint, decorate);
}


ColumnRuntimeConfig demo_streaming_config(WorldMode mode) {
    ColumnRuntimeConfig config;
    if (mode == WorldMode::laboratory) {
        // The roof, floor and walls put several full surfaces in the same column.
        // The worker must hold both the indexed mesh and its packed draw vertices.
        config.column_bytes = 24U * 1024U * 1024U;
        config.resident_bytes = 192U * 1024U * 1024U;
        config.gpu_bytes = 160U * 1024U * 1024U;
    }
    if (mode == WorldMode::xtreme || mode == WorldMode::mountainVista) {
        // A taller column can expose more faces in the same footprint.
        // Keep the same workers, residency radii and per-frame upload/collider caps.
        config.column_bytes = 24U * 1024U * 1024U;
        config.resident_bytes = 384U * 1024U * 1024U;
        config.gpu_bytes = 256U * 1024U * 1024U;
    }
    return config;
}

} // namespace birch_demo
