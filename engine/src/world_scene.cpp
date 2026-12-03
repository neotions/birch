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

constexpr Vec3 cell_corner(CellCoord cell) noexcept {
    return {static_cast<float>(cell.x) * kWorldVoxelSize,
            static_cast<float>(cell.y) * kWorldVoxelSize,
            static_cast<float>(cell.z) * kWorldVoxelSize};
}

constexpr Vec3 feet_at(CellCoord cell) noexcept {
    return cell_corner(cell) + Vec3{0.5F * kWorldVoxelSize, 0.0F, 0.5F * kWorldVoxelSize};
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
        return {cell_corner(min), cell_corner(max)};
    }
};

constexpr VoxelBox kHouse{{2054, 32, 2050}, {2073, 51, 2067}, siding};
constexpr VoxelBox kBirch{{2071, 32, 2071}, {2080, 49, 2080}, birchBark};
constexpr VoxelBox kLodge{{1180, kLodgeGround, 1725}, {1197, kLodgeGround + 13, 1738}, siding};
constexpr VoxelBox kStation{{2047, kFenGround, 2915}, {2060, kFenGround + 13, 2932}, trim};
constexpr VoxelBox kCairn{{3028, kRidgeGround, 1728}, {3042, kRidgeGround + 16, 1744}, stone};

constexpr std::array kLandmarks{
    SceneLandmark{"Birchwood", "Forester's Lodge", feet_at(kBirchwoodRoute.back()),
                  kBirchwoodRoute},
    SceneLandmark{"Alderfen", "Reedwater Station", feet_at(kAlderfenRoute.back()), kAlderfenRoute},
    SceneLandmark{"Ember Ridge", "Cairnwatch", feet_at(kEmberRoute.back()), kEmberRoute},
    SceneLandmark{"Pond", "Birch Pond", feet_at(kPondRoute.back()), kPondRoute},
    SceneLandmark{"Ember Ridge", "Ember Cliff", feet_at(kCliffRoute.back()), kCliffRoute},
};

constexpr std::array kObjects{
    SceneObject{"Cove house", kHouse.bounds()},
    SceneObject{"Birch tree", kBirch.bounds()},
    SceneObject{"Forester's Lodge", kLodge.bounds()},
    SceneObject{"Reedwater Station", kStation.bounds()},
    SceneObject{"Cairnwatch", kCairn.bounds()},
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
};

constexpr std::array kSignBlades{
    VoxelBox{{2065, 38, 2076}, {2069, 39, 2077}, birchwoodSign},
    VoxelBox{{2069, 37, 2077}, {2070, 38, 2080}, alderfenSign},
    VoxelBox{{2070, 36, 2076}, {2074, 37, 2077}, emberSign},
    VoxelBox{{2003, 37, 2158}, {2004, 38, 2162}, pondSign},
};

constexpr std::array kSigns{
    SceneSign{{"Birchwood", kSignBlades[0].bounds()}, "Forester's Lodge"},
    SceneSign{{"Alderfen", kSignBlades[1].bounds()}, "Reedwater Station"},
    SceneSign{{"Ember Ridge", kSignBlades[2].bounds()}, "Cairnwatch"},
    SceneSign{{"Pond", kSignBlades[3].bounds()}, "Birch Pond"},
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
    for (const auto &landmark : kLandmarks)
        consider(landmark.waypoints);
    consider(kSaddleRoute);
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
    const float wood = gauss(regionX, regionZ, 21, 70, 39);
    const float fen = gauss(regionX, regionZ, 32, 25, 36);
    const float ridge = gauss(regionX, regionZ, 84, 70, 39);
    const float pondRadius = pond_radius_squared(x, z);
    const auto depth = pond_depth_from_radius(pondRadius);
    const auto trail = route_grade(fx, fz);
    const auto pad = pad_grade(fx, fz);

    // Use the same warped biome weights for color and relief. Long, oblique
    // woodland folds give way to shallow fen swales and sharper rock spines.
    const float sum = wood + fen + ridge;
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
    float height = (wood * woodland + fen * wetland + ridge * crags) / sum;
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
    height = std::clamp(height, 10.0F, 113.0F);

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
                       Vec3{0.55F, 0.45F, 0.32F} * ridge) /
                      sum;
    const auto highland =
        lerp(base, {0.60F, 0.57F, 0.52F}, smooth((static_cast<float>(firstAir) - 71.0F) / 31.0F));
    const float speckle = (lattice(x, z, kSeed + 9) - 0.5F) * 0.035F;
    const Color tint{highland.x + speckle, highland.y + speckle, highland.z + speckle, 1.0F};
    const bool garden = x >= 2051 && x <= 2060 && x != 2056 && z >= 2072 && z <= 2078;
    const bool houseWalk = x >= 2061 && x <= 2065 && z >= 2066 && z <= 2070;
    const MaterialId surface = depth > 0 || pondRadius < 1.12F       ? shoreline
                               : garden                              ? tilled
                               : trail.distance <= 2.8F || houseWalk ? path
                                                                     : ground;
    return {firstAir, depth, surface, tint};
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

struct TreeColumn {
    int ground{}, trunkHeight{}, leavesStart{}, leavesEnd{};
    bool trunk{};
};

TreeColumn nearby_tree(std::int64_t x, std::int64_t z, const GroundProfile &terrain) {
    if (terrain.surface != ground || terrain.depth > 0)
        return {};
    constexpr std::int64_t spacing = 20;
    const auto tx = x / spacing, tz = z / spacing;
    const auto seed = lattice(tx, tz, kSeed + 34);
    if (seed < 0.66F)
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
    const int base = profile_at(cx, cz).height;
    if (base > 95)
        return {};
    const int height = 9 + static_cast<int>((seed - 0.66F) * 18.0F);
    const bool trunk = radiusSquared == 0;
    const bool crown = radiusSquared <= 9;
    return {base, height, base + height - (crown ? 4 : 2), base + height + (crown ? 3 : 0), trunk};
}

constexpr bool is_sign_post(std::int64_t x, std::int64_t z) noexcept {
    return (x == kCrossroadsPost.x && z == kCrossroadsPost.z) ||
           (x == kPondPost.x && z == kPondPost.z);
}

constexpr int kPostTop = kPlazaGround + 8;
constexpr std::array kSceneryBoxes{kHouse, kBirch, kLodge, kStation, kCairn};

// Conservative exclusive top: the shared per-voxel rules still decide which
// cells inside the envelope are actually occupied (windows, roof gaps, etc.).
int column_top(std::int64_t x, std::int64_t z, const GroundProfile &terrain,
               const TreeColumn &tree) noexcept {
    int top = terrain.depth > 0 ? kPondSurface : terrain.height;
    top = std::max(top, std::max(tree.leavesEnd, tree.ground + tree.trunkHeight));
    if (is_sign_post(x, z))
        top = std::max(top, kPostTop);
    for (const auto &box : kSignBlades)
        if (box.contains_xz(x, z))
            top = std::max(top, static_cast<int>(box.max.y));
    for (const auto &box : kSceneryBoxes)
        if (box.contains_xz(x, z))
            top = std::max(top, static_cast<int>(box.max.y));
    return top;
}

MaterialId scene_voxel(CellCoord p, const GroundProfile &terrain, const TreeColumn &tree) {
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
    if (tree.trunk && p.y >= tree.ground && p.y < tree.ground + tree.trunkHeight)
        return p.y % 5 == 0 ? birchMark : birchBark;
    if (p.y >= tree.leavesStart && p.y < tree.leavesEnd)
        return birchLeaf;
    return air;
}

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

WorldDefinition::WorldDefinition(WorldMode mode) {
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
    return profile_at(x, z).height;
}

int WorldDefinition::pond_depth(std::int64_t x, std::int64_t z) const noexcept {
    return amplified() ? 0 : pond_depth_from_radius(pond_radius_squared(x, z));
}

MaterialId WorldDefinition::material(CellCoord cell) const {
    if (!bounds().contains(cell))
        return air;
    if (amplified())
        return amplified_voxel(static_cast<int>(cell.y), ground_height(cell.x, cell.z));
    const auto terrain = profile_at(cell.x, cell.z);
    return scene_voxel(cell, terrain, nearby_tree(cell.x, cell.z, terrain));
}

Vec3 WorldDefinition::spawn() const noexcept {
    if (amplified())
        return feet_at({32768, ground_height(32768, 32768), 32768});
    return feet_at(kSpawn);
}

const std::array<std::array<Vec3, 6>, 2> &WorldDefinition::plant_positions() const noexcept {
    return kPlantPositions;
}

std::span<const SceneObject> WorldDefinition::objects() const noexcept {
    if (amplified())
        return {};
    return kObjects;
}

std::span<const SceneSign> WorldDefinition::signs() const noexcept {
    if (amplified())
        return {};
    return kSigns;
}

std::span<const SceneNpc> WorldDefinition::npcs() const noexcept {
    if (amplified())
        return {};
    return kNpcStarts;
}

std::span<const CellCoord> WorldDefinition::saddle_route() const noexcept {
    if (amplified())
        return {};
    return kSaddleRoute;
}

std::span<const SceneLandmark> WorldDefinition::landmarks() const noexcept {
    if (amplified())
        return {};
    return kLandmarks;
}

std::size_t BuiltColumn::storage_bytes() const noexcept {
    auto bytes = sizeof(BuiltColumn) + chunks.capacity() * sizeof(Chunk) +
                 sections.capacity() * sizeof(SectionMesh);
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
    const auto verticalChunks = static_cast<std::size_t>(height / kChunkSize);
    const auto sectionCount = static_cast<std::size_t>(height / kSectionSize) * 16;
    const auto storageCeiling =
        sizeof(BuiltColumn) + sectionCount * sizeof(SectionMesh) +
        4 * verticalChunks * (sizeof(Chunk) + kChunkVolume * sizeof(MaterialId));
    if (byteLimit < storageCeiling)
        throw std::length_error("column slot cannot cover bounded voxel storage");
    const auto started = std::chrono::steady_clock::now();
    BuiltColumn result;
    result.column = column;
    result.chunks.resize(verticalChunks * 4);
    result.sections.reserve(sectionCount);
    const CellCoord base{column.x * kColumnWidth, 0, column.z * kColumnWidth};
    std::array<Color, kHaloArea> tints{};
    std::vector<MaterialId> samples(kHaloArea * static_cast<std::size_t>(height + 2), air);
    int highest = 0;
    int stoneTop = height;
    for (int z = 0; z < kHaloSide; ++z)
        for (int x = 0; x < kHaloSide; ++x) {
            const auto worldX = base.x + x - 1, worldZ = base.z + z - 1;
            if (!world.bounds().contains({worldX, 0, worldZ})) {
                stoneTop = 0; // World-edge air must still expose the cliff face.
                continue;
            }
            const auto terrain = world.amplified()
                                     ? amplified_profile(world.ground_height(worldX, worldZ))
                                     : profile_at(worldX, worldZ);
            const auto tree =
                world.amplified() ? TreeColumn{} : nearby_tree(worldX, worldZ, terrain);
            tints[profile_index(x, z)] = terrain.tint;
            // The lower face of the world is never exposed to play. The
            // mesher's halo continues bedrock there to omit buried faces.
            samples[sample_index(x, -1, z)] = stone;
            const int top =
                std::min(height, world.amplified() ? terrain.height
                                                   : column_top(worldX, worldZ, terrain, tree));
            highest = std::max(highest, top);
            stoneTop = std::min(stoneTop, terrain.height - 3);
            for (int y = 0; y < top; ++y)
                samples[sample_index(x, y, z)] =
                    world.amplified() ? amplified_voxel(y, terrain.height)
                                      : scene_voxel({worldX, y, worldZ}, terrain, tree);
        }
    for (std::size_t cy = 0; cy < verticalChunks; ++cy)
        for (int cz = 0; cz < 2; ++cz)
            for (int cx = 0; cx < 2; ++cx) {
                const int ox = cx * kChunkSize + 1, oz = cz * kChunkSize + 1;
                const auto firstY = static_cast<int>(cy) * kChunkSize;
                // Choose the first material as the uniform seed to avoid ever
                // allocating dense storage for pure bedrock or air.
                Chunk chunk(samples[sample_index(ox, firstY, oz)]);
                for (int z = 0; z < kChunkSize; ++z)
                    for (int y = 0; y < kChunkSize; ++y)
                        for (int x = 0; x < kChunkSize; ++x)
                            chunk.set(x, y, z, samples[sample_index(x + ox, y + firstY, z + oz)]);
                chunk.compact();
                result.chunks[cy * 4 + static_cast<std::size_t>(cz * 2 + cx)] = std::move(chunk);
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
    for (int sy = 0; sy < height / kSectionSize; ++sy) {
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
