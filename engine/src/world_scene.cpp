#include "birch/world_scene.hpp"
#include "section_mesh.hpp"

#include <chrono>
#include <limits>

namespace birch {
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

constexpr VoxelBox kHouse{{2054, 32, 2050}, {2073, 51, 2067}, siding};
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

constexpr std::array kObjects{
    SceneObject{"Cove house", kHouse.bounds()},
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
    return radiusSquared < 1.0F
               ? std::clamp(static_cast<int>(std::ceil(20.0F * (1.0F - radiusSquared))), 1, 20)
               : 0;
}

GroundProfile profile_at(std::int64_t x, std::int64_t z) {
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
        // A low west landing faces the pond spur; the opposite bank rises
        // in a wooded shoulder. The ellipse itself keeps a level waterline.
        const float east = smooth((fx - static_cast<float>(kPondCenter.x) + 24.F) / 48.F);
        const float shelf = kPondSurface + smooth(bank / .36F) * (3.F + 9.F * east);
        height = std::lerp(shelf, height, smooth((bank - .20F) / .30F));
    }
    height = std::lerp(height, trail.height, 1.0F - smooth((trail.distance - 5.0F) / 24.0F));
    height = std::lerp(height, pad.height, 1.0F - smooth(pad.distance / 13.0F));
    // The last dry cells at the rim meet the water even where a distant
    // road shoulder overlaps the bank. The influence fades over a few cells.
    if (pondRadius < 1.16F)
        height =
            std::lerp(static_cast<float>(kPondSurface), height, smooth((pondRadius - 1.F) / .16F));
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
    const MaterialId surface = depth > 0 || pondRadius < 1.12F       ? shoreline
                               : garden                              ? tilled
                               : trail.distance <= 2.8F || houseWalk ? path
                                                                     : ground;
    return {firstAir, depth, surface, tint, wood / sum, fen / sum, ridge / sum, spruce / sum};
}

MaterialId cove_house(CellCoord p) {
    if (!kHouse.contains(p))
        return air;
    const auto ridgeDistance = std::abs(p.x - 2063);
    const bool front = p.z == 2065, back = p.z == 2051;
    const bool side = p.x == 2055 || p.x == 2071;
    const bool insideWalls = p.x >= 2055 && p.x <= 2071 && p.z >= 2051 && p.z <= 2065;
    if (p.x >= 2067 && p.x <= 2069 && p.z >= 2054 && p.z <= 2056 && p.y >= 44)
        return brick;
    const auto roofHeight = 49 - ridgeDistance;
    if (p.y == roofHeight || p.y == roofHeight - 1)
        return roof;
    if (!insideWalls)
        return air;
    if (p.y == kPlazaGround)
        return floorboard;
    if (p.y < roofHeight && ((p.y <= 40 && side) || front || back)) {
        if (front && ridgeDistance <= 1 && p.y <= 39)
            return air;
        const bool sideWindow =
            side && ((p.z >= 2054 && p.z <= 2057) || (p.z >= 2059 && p.z <= 2062));
        const bool endWindow = (front || back) && ridgeDistance >= 4 && ridgeDistance <= 7;
        if ((sideWindow || endWindow) && p.y >= 35 && p.y <= 39) {
            const bool divider = side ? p.z == 2055 || p.z == 2060 : ridgeDistance == 5;
            return p.y == 35 || p.y == 39 || divider ? trim : window;
        }
        if (p.y == 33 || p.x == 2055 || p.x == 2071 || (front && ridgeDistance == 2))
            return trim;
        return siding;
    }
    return air;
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

TreeColumn nearby_tree(std::int64_t x, std::int64_t z, const GroundProfile &terrain) {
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
    const auto site = profile_at(cx, cz);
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

constexpr int kHaloSide = kColumnWidth + 2;
GroundProfile amplified_profile(int height) {
    const float t = static_cast<float>(height) / 512;
    return {height, 0, ground, {.23F + .48F * t, .37F + .36F * t, .26F + .51F * t, 1}};
}

MaterialId amplified_voxel(int y, int height) {
    return y >= height ? air : y == height - 1 ? ground : stone;
}

constexpr std::size_t kHaloArea = kHaloSide * kHaloSide;

std::size_t profile_index(int x, int z) noexcept {
    return static_cast<std::size_t>(x + z * kHaloSide);
}

std::size_t sample_index(int x, int y, int z) noexcept {
    return profile_index(x, z) + static_cast<std::size_t>(y + 1) * kHaloArea;
}

} // namespace

WorldDefinition::WorldDefinition(WorldMode mode) : mode_(mode) {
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
        {"world:pond", {0.21F, 0.46F, 0.55F, 1}, false, true},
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
    };
    static_assert(std::size(authored) + 1 == materialCount);
    for (const auto &material : authored)
        materials_.add(material);
}

int WorldDefinition::ground_height(std::int64_t x, std::int64_t z) const {
    if (!bounds().contains({x, 0, z}))
        return 0;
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
                            : profile_at(x - kWorldOffset, z - kWorldOffset).height;
}

DistantSurface WorldDefinition::distant_surface(std::int64_t x, std::int64_t z) const {
    const auto terrain = amplified() ? amplified_profile(ground_height(x, z))
                                     : mountain_vista() ? vista_profile(x, z)
                                                        : profile_at(x - kWorldOffset, z - kWorldOffset);
    if (terrain.depth > 0)
        return {kPondSurface, materials_[water].color};
    return {terrain.height, terrain.surface == ground ? terrain.tint : materials_[terrain.surface].color};
}

int WorldDefinition::pond_depth(std::int64_t x, std::int64_t z) const noexcept {
    return !has_garden()
               ? 0
               : pond_depth_from_radius(pond_radius_squared(x - kWorldOffset, z - kWorldOffset));
}

MaterialId WorldDefinition::material(CellCoord cell) const {
    if (!bounds().contains(cell))
        return air;
    if (amplified())
        return amplified_voxel(static_cast<int>(cell.y), ground_height(cell.x, cell.z));
    if (mountain_vista()) {
        const auto terrain = vista_profile(cell.x, cell.z);
        const auto tree = vista_tree(cell.x, cell.z, terrain);
        return vista_voxel(cell, terrain, tree, vista_plant(cell.x, cell.z, terrain, tree));
    }
    cell.x -= kWorldOffset;
    cell.z -= kWorldOffset;
    const auto terrain = profile_at(cell.x, cell.z);
    const auto tree = nearby_tree(cell.x, cell.z, terrain);
    return scene_voxel(cell, terrain, tree, wild_plant(cell.x, cell.z, terrain, tree));
}

std::optional<CellCoord> WorldDefinition::plant_owner(CellCoord cell, MaterialId id) const {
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
    return nearby_tree(cell.x, cell.z, profile_at(cell.x, cell.z)).root;
}

Vec3 WorldDefinition::spawn() const noexcept {
    if (amplified())
        return absolute_feet_at({32768, ground_height(32768, 32768), 32768});
    return mountain_vista() ? absolute_feet_at(kVistaAscent.front()) : feet_at(kSpawn);
}

const std::array<std::array<Vec3, 6>, 2> &WorldDefinition::plant_positions() const noexcept {
    return kPlantPositions;
}

std::span<const SceneObject> WorldDefinition::objects() const noexcept {
    if (mountain_vista())
        return kVistaObjects;
    if (amplified())
        return {};
    return kObjects;
}

std::span<const SceneSign> WorldDefinition::signs() const noexcept {
    if (mountain_vista())
        return kVistaSigns;
    if (amplified())
        return {};
    return kSigns;
}

std::span<const SceneNpc> WorldDefinition::npcs() const noexcept {
    if (mountain_vista())
        return kVistaNpcs;
    if (amplified())
        return {};
    return kNpcStarts;
}

std::span<const CellCoord> WorldDefinition::saddle_route() const noexcept {
    if (!has_garden())
        return {};
    return kSaddleWorldRoute;
}

std::span<const SceneLandmark> WorldDefinition::landmarks() const noexcept {
    if (mountain_vista())
        return kVistaLandmarks;
    if (amplified())
        return {};
    return kLandmarks;
}

std::span<const CellCoord> WorldDefinition::mountain_return() const noexcept {
    return mountain_vista() ? std::span<const CellCoord>{kVistaDescent}
                           : std::span<const CellCoord>{};
}

std::size_t BuiltColumn::storage_bytes() const noexcept {
    auto bytes = sizeof(BuiltColumn) + chunks.capacity() * sizeof(Chunk) +
                 sections.capacity() * sizeof(SectionMesh) + plants.capacity() * sizeof(ScenePlant);
    for (const auto &chunk : chunks)
        bytes += chunk.storageBytes();
    for (const auto &mesh : sections)
        bytes += detail::mesh_storage_bytes(mesh);
    return bytes;
}

MaterialId BuiltColumn::material_at(CellCoord cell) const noexcept {
    if (cell.y < 0 || cell.y / kChunkSize >= static_cast<std::int64_t>(chunks.size() / 4) ||
        columnOf(cell) != column)
        return air;
    const auto local = localInChunk(cell);
    const auto index = static_cast<std::size_t>(cell.y / kChunkSize);
    const auto horizontal = floorMod(cell.z, kColumnWidth) / kChunkSize * 2 +
                            floorMod(cell.x, kColumnWidth) / kChunkSize;
    return chunks[index * 4 + static_cast<std::size_t>(horizontal)].at(
        static_cast<int>(local.x), static_cast<int>(local.y), static_cast<int>(local.z));
}

BuiltColumn build_column(const WorldDefinition &world, ColumnCoord column, std::size_t byteLimit) {
    if (column.x < 0 || column.z < 0 || column.x >= world.bounds().max.x / kColumnWidth ||
        column.z >= world.bounds().max.z / kColumnWidth)
        throw std::out_of_range("column lies outside Birch World");
    const int height = static_cast<int>(world.bounds().max.y);
    const bool vista = world.mountain_vista();
    const int sampleHeight = vista ? kVistaHighestMesh : height;
    const auto verticalChunks = static_cast<std::size_t>(height / kChunkSize);
    const auto sectionCount = static_cast<std::size_t>(sampleHeight / kSectionSize) * 16;
    const auto plantCapacity = world.amplified() ? 0U : kMaxPlantsPerColumn;
    const auto storageCeiling =
        sizeof(BuiltColumn) + sectionCount * sizeof(SectionMesh) +
        plantCapacity * sizeof(ScenePlant) +
        4 * verticalChunks * (sizeof(Chunk) + kChunkVolume * sizeof(MaterialId));
    if (byteLimit < storageCeiling)
        throw std::length_error("column slot cannot cover bounded voxel storage");
    const auto started = std::chrono::steady_clock::now();
    BuiltColumn result;
    result.column = column;
    result.chunks.resize(verticalChunks * 4);
    result.sections.reserve(sectionCount);
    result.plants.reserve(plantCapacity);
    if (world.has_garden() && columnOf(world_cell(kTree)) == column)
        result.plants.push_back({world_cell(kTree), "Birch tree"});
    const CellCoord base{column.x * kColumnWidth, 0, column.z * kColumnWidth};
    std::array<Color, kHaloArea> tints{};
    std::vector<MaterialId> samples(kHaloArea * static_cast<std::size_t>(sampleHeight + 2), air);
    int highest = 0;
    int stoneTop = height;
    for (int z = 0; z < kHaloSide; ++z)
        for (int x = 0; x < kHaloSide; ++x) {
            const auto worldX = base.x + x - 1, worldZ = base.z + z - 1;
            if (!world.bounds().contains({worldX, 0, worldZ})) {
                stoneTop = 0; // World-edge air must still expose the cliff face.
                continue;
            }
            const auto authorX = vista ? worldX : worldX - kWorldOffset;
            const auto authorZ = vista ? worldZ : worldZ - kWorldOffset;
            const auto terrain = world.amplified()
                                     ? amplified_profile(world.ground_height(worldX, worldZ))
                                     : vista ? vista_profile(authorX, authorZ)
                                             : profile_at(authorX, authorZ);
            const auto tree = world.amplified() ? TreeColumn{}
                            : vista ? vista_tree(authorX, authorZ, terrain)
                                    : nearby_tree(authorX, authorZ, terrain);
            const auto plant = world.amplified() ? WildPlantColumn{}
                             : vista ? vista_plant(authorX, authorZ, terrain, tree)
                                     : wild_plant(authorX, authorZ, terrain, tree);
            // Halo voxels may project a neighbor's tree, but never duplicate its entity.
            if (x > 0 && x < kHaloSide - 1 && z > 0 && z < kHaloSide - 1) {
                if (tree.trunk)
                    result.plants.push_back({tree.root, tree.spruce ? "Spruce tree" : "Birch tree"});
                if (plant.height > 0)
                    result.plants.push_back(plant.entity);
            }
            tints[profile_index(x, z)] = terrain.tint;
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
    for (std::size_t cy = 0; cy < verticalChunks; ++cy)
        for (int cz = 0; cz < 2; ++cz)
            for (int cx = 0; cx < 2; ++cx) {
                const int ox = cx * kChunkSize + 1, oz = cz * kChunkSize + 1;
                const auto firstY = static_cast<int>(cy) * kChunkSize;
                const auto chunkIndex = cy * 4 + static_cast<std::size_t>(cz * 2 + cx);
                // Uniform air and deep bedrock do not need a dense copy pass.
                // The sampled envelope and halo depth are conservative bounds.
                if (firstY >= highest)
                    continue;
                if (firstY + kChunkSize <= stoneTop) {
                    result.chunks[chunkIndex] = Chunk(stone);
                    continue;
                }
                Chunk chunk(samples[sample_index(ox, firstY, oz)]);
                for (int z = 0; z < kChunkSize; ++z)
                    for (int y = 0; y < kChunkSize; ++y)
                        for (int x = 0; x < kChunkSize; ++x)
                            chunk.set(x, y, z, samples[sample_index(x + ox, y + firstY, z + oz)]);
                chunk.compact();
                result.chunks[chunkIndex] = std::move(chunk);
            }
    const auto meshing = std::chrono::steady_clock::now();
    const auto sample = [&](CellCoord cell) {
        return samples[sample_index(static_cast<int>(cell.x - base.x) + 1, static_cast<int>(cell.y),
                                    static_cast<int>(cell.z - base.z) + 1)];
    };
    const auto tint = [&](CellCoord cell, MaterialId id) {
        if (id == ground)
            return tints[profile_index(static_cast<int>(cell.x - base.x) + 1,
                                       static_cast<int>(cell.z - base.z) + 1)];
        return world.materials()[id].color;
    };
    std::size_t bytes = result.storage_bytes();
    for (int sy = 0; sy < sampleHeight / kSectionSize; ++sy) {
        // Empty slabs own no faces. Buried slabs only qualify if the entire
        // horizontal halo and the first row above them are still solid stone.
        if (sy * kSectionSize >= highest || (sy + 1) * kSectionSize < stoneTop)
            continue;
        for (int sz = 0; sz < kColumnWidth / kSectionSize; ++sz)
            for (int sx = 0; sx < kColumnWidth / kSectionSize; ++sx) {
                SectionMesh mesh;
                const SectionCoord section{base.x / kSectionSize + sx, sy,
                                           base.z / kSectionSize + sz};
                constexpr auto maxVertices = std::numeric_limits<std::size_t>::max();
                if (detail::mesh_section(
                        mesh, section, 1, kWorldVoxelSize, world.materials(), sample, tint,
                        {maxVertices, maxVertices, byteLimit - bytes}) != detail::MeshFailure::none)
                    throw std::length_error("column mesh exceeds reserved result bytes");
                bytes += detail::mesh_storage_bytes(mesh);
                if (bytes > byteLimit)
                    throw std::length_error("column allocations exceed reserved result bytes");
                if (!mesh.vertices.empty() || !mesh.collisionVertices.empty())
                    result.sections.push_back(std::move(mesh));
            }
    }
    using Milliseconds = std::chrono::duration<double, std::milli>;
    result.sample_ms = Milliseconds(meshing - started).count();
    result.mesh_ms = Milliseconds(std::chrono::steady_clock::now() - meshing).count();
    return result;
}

} // namespace birch
