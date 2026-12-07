// Mountain Vista authoring. Included by world_scene.cpp after the common terrain
// helpers so the detailed column, cell query and distant surface share one profile.
constexpr std::array kVistaAscent{
    CellCoord{1824, 90, 3280},  CellCoord{1824, 103, 3100},
    CellCoord{1744, 128, 2900}, CellCoord{1700, 167, 2680},
    CellCoord{1810, 226, 2490}, CellCoord{2040, 278, 2400},
    CellCoord{2272, 328, 2320}, CellCoord{2490, 380, 2210},
    CellCoord{2550, 428, 1980}, CellCoord{2430, 478, 1770},
    CellCoord{2240, 524, 1690}, CellCoord{2040, 550, 1630},
};
constexpr std::array kVistaDescent{
    kVistaAscent.back(),         CellCoord{1810, 504, 1670},
    CellCoord{1580, 442, 1810},  CellCoord{1410, 385, 2040},
    CellCoord{1350, 327, 2270},  CellCoord{1360, 260, 2510},
    CellCoord{1430, 202, 2740},  CellCoord{1470, 151, 2970},
    CellCoord{1560, 114, 3190},  kVistaAscent.front(),
};

constexpr CellCoord kVistaDeckSpawn{2208, 294, 2720};
constexpr int kVistaRailHeight = 3;
constexpr VoxelBox kVistaDeck{{2187, 293, 2703}, {2229, 294, 2737}, floorboard};
constexpr std::array kVistaDeckTrail{
    CellCoord{2208, 294, 2737}, CellCoord{2208, 294, 2748},
    CellCoord{2290, 273, 2795}, CellCoord{2330, 252, 2868},
    CellCoord{2252, 231, 2897}, CellCoord{2140, 204, 2876},
    CellCoord{2072, 180, 2920}, CellCoord{2150, 153, 3010},
    CellCoord{2190, 126, 3070}, CellCoord{2109, 108, 3115},
    CellCoord{2000, 91, 3165}, CellCoord{1915, 90, 3230}, kVistaAscent.front(),
};

constexpr auto kVistaSaddle = kVistaAscent[8];
constexpr auto kVistaLookout = kVistaAscent.back();
constexpr std::array kVistaLandmarks{
    SceneLandmark{"Granite Highlands", "Granite Saddle", absolute_feet_at(kVistaSaddle),
                  std::span{kVistaAscent}.first<9>()},
    SceneLandmark{"Granite Highlands", "Summit Cairn", absolute_feet_at(kVistaLookout), kVistaAscent},
    SceneLandmark{"Granite Highlands", "Valley Trailhead", absolute_feet_at(kVistaDeckTrail.back()),
                  kVistaDeckTrail},
};

constexpr VoxelBox kVistaCairn{{2042, 550, 1626}, {2047, 556, 1631}, vistaGranite};
constexpr VoxelBox kVistaPost{{1830, 91, 3262}, {1831, 98, 3263}, signPost};
constexpr VoxelBox kVistaBlade{{1830, 97, 3262}, {1835, 98, 3263}, birchwoodSign};
constexpr Aabb vista_bounds(VoxelBox box) noexcept {
    return {cell_corner(box.min), cell_corner(box.max)};
}
constexpr std::array kVistaObjects{
    SceneObject{"Summit Cairn", vista_bounds(kVistaCairn)},
    SceneObject{"Observation Deck", vista_bounds(kVistaDeck)},
};
constexpr std::array kVistaSigns{
    SceneSign{{"Granite Saddle Trail", {vista_bounds(kVistaPost).min, vista_bounds(kVistaBlade).max}},
              "Granite Saddle"},
};
constexpr std::array kVistaNpcs{
    SceneNpc{"Marmot", absolute_feet_at({1810, 226, 2490}), SceneRole::wait, Animal::marmot},
};
constexpr int kVistaRockSkin = 12;
constexpr int kVistaTreeline = 304;
// Every authored plant and landmark fits below the highest allowed terrain.
// The generator need not stage empty air up to the 1024-voxel realm ceiling.
constexpr int kVistaHighestMesh = 640;
static_assert(kVistaTreeline + 28 < kVistaHighestMesh && kVistaCairn.max.y < kVistaHighestMesh &&
              kVistaBlade.max.y < kVistaHighestMesh && kVistaHighestMesh % kSectionSize == 0 &&
              kVistaDeck.max.y + kVistaRailHeight < kVistaHighestMesh);

GradeTarget vista_route_grade(float x, float z) {
    GradeTarget nearest{std::numeric_limits<float>::max(), 0};
    for (auto road : {std::span<const CellCoord>{kVistaAscent},
                      std::span<const CellCoord>{kVistaDescent},
                      std::span<const CellCoord>{kVistaDeckTrail}})
        for (std::size_t i = 1; i < road.size(); ++i) {
            const auto a = road[i - 1], b = road[i];
            const float ox = x - static_cast<float>(a.x), oz = z - static_cast<float>(a.z);
            const float dx = static_cast<float>(b.x - a.x), dz = static_cast<float>(b.z - a.z);
            constexpr float shoulder = 154.F;
            if (ox < std::min(0.F, dx) - shoulder || ox > std::max(0.F, dx) + shoulder ||
                oz < std::min(0.F, dz) - shoulder || oz > std::max(0.F, dz) + shoulder)
                continue;
            const float t = std::clamp((ox * dx + oz * dz) / (dx * dx + dz * dz), 0.F, 1.F);
            const float rx = ox - t * dx, rz = oz - t * dz;
            const float squared = rx * rx + rz * rz;
            if (squared < nearest.distance) {
                // Axis-aligned treads avoid the diagonal corners that catch the controller.
                const float grade = std::abs(dx) >= std::abs(dz) ? ox / dx : oz / dz;
                nearest = {squared, std::lerp(float(a.y), float(b.y), std::clamp(grade, 0.F, 1.F))};
            }
        }
    nearest.distance = std::sqrt(nearest.distance);
    return nearest;
}

GroundProfile vista_profile(std::int64_t cellX, std::int64_t cellZ) {
    const auto x = static_cast<float>(cellX), z = static_cast<float>(cellZ);
    const auto lobe = [&](float cx, float cz, float sx, float sz) {
        const float dx = (x - cx) / sx, dz = (z - cz) / sz;
        return smooth(1.F - (dx * dx + dz * dz));
    };
    // A slanted crest gives these nearby granite spurs a sharp ridge and a soft foot.
    const auto crest = [&](float cx, float cz, float width, float length, float lean) {
        const float dz = z - cz;
        const float along = dz / length;
        const float across = (x - cx - lean * dz) / width;
        const float squared = across * across + along * along;
        if (squared >= 1.F)
            return 0.F;
        const float relief = 1.F - std::sqrt(squared);
        return relief * std::min(3.F * relief, 1.F);
    };
    const float summit = lobe(1990, 1550, 1150, 1260);
    const float eastRidge = lobe(2810, 1690, 760, 1230);
    const float westShoulder = lobe(1310, 2130, 940, 1090);
    const float bowl = lobe(2060, 2240, 510, 410);
    const float saddle = lobe(2540, 1960, 350, 200);
    // Separate ridges across the valley leave low saddles between the silhouettes.
    const float eastSpur = std::max(416.F * lobe(3000, 2780, 445, 680),
                                    467.F * lobe(3170, 2600, 540, 500));
    const float southRange = std::max({425.F * lobe(2690, 3490, 470, 480),
                                       346.F * lobe(2280, 3650, 580, 410),
                                       396.F * lobe(1390, 3470, 495, 470)});
    const float westSpur = std::max(398.F * lobe(1210, 2780, 545, 670),
                                    447.F * lobe(1015, 2570, 540, 550));
    const float deckShoulder = 215.F * lobe(2190, 2630, 445, 525) +
                               16.F * lobe(2150, 2520, 240, 240);
    // Lower ridgelines stand clear of the far silhouettes in the valley view.
    const float valleySpur = std::max(274.F * lobe(2545, 3015, 225, 276),
                                      288.F * lobe(2630, 3090, 192, 220));
    const float spruceRidge = std::max(226.F * lobe(1800, 2920, 190, 310),
                                       244.F * lobe(1750, 2810, 240, 245));
    const float mass = std::max({summit * 536.F, eastRidge * 462.F, westShoulder * 355.F,
                                 eastSpur, southRange, westSpur, deckShoulder, valleySpur,
                                 spruceRidge});
    const float northCrags = std::max(165.F * crest(2070, 2325, 176, 272, -.44F),
                                      122.F * crest(2245, 2245, 128, 242, .29F));
    const float westCrags = std::max(177.F * crest(1805, 2678, 188, 236, .47F),
                                     151.F * crest(1736, 2810, 145, 217, .35F));
    const float valleyCrag = 61.F * crest(2540, 3000, 138, 227, .63F);
    const float bigNoise = value_noise(x / 185.F, z / 185.F, 294) - .5F;
    const float smallNoise = value_noise(x / 42.F, z / 42.F, 357) - .5F;
    const float edge = smooth(std::min({x, z, 4095.F - x, 4095.F - z}) / 250.F);
    const float land = std::lerp(7.F, 79.F + mass + northCrags + westCrags + valleyCrag -
                                             149.F * bowl - 77.F * saddle + 33.F * bigNoise +
                                             (7.F + 9.F * summit) * smallNoise, edge);
    const auto road = vista_route_grade(x, z);
    const bool trail = road.distance <= 3.F && !kVistaDeck.contains_xz(cellX, cellZ);
    // At the saddle the grade joins the broad pass instead of cutting a thin trench
    // between two tall banks. The treads themselves keep the same elevations.
    const float shoulderWidth = 46.F + 91.F * saddle;
    float finished = std::lerp(road.height, land, smooth((road.distance - 6.F) / shoulderWidth));
    // Leave air under the deck and let its downhill doorway meet the graded trail.
    // Fade the cut into the shoulder so the timber piers read against natural ground.
    constexpr float deckBlend = 31.F;
    if (x > float(kVistaDeck.min.x) - deckBlend && x < float(kVistaDeck.max.x) + deckBlend &&
        z > float(kVistaDeck.min.z) - deckBlend && cellZ < kVistaDeck.max.z) {
        const float dx = std::max({float(kVistaDeck.min.x) - x, x - float(kVistaDeck.max.x), 0.F});
        const float dz = std::max(float(kVistaDeck.min.z) - z, 0.F);
        finished = std::lerp(std::min(finished, float(kVistaDeck.min.y - 4)), finished,
                             smooth(std::hypot(dx, dz) / deckBlend));
    }
    // Level the valley trailhead and cairn surroundings without flattening the ridgeline.
    float pad = std::hypot(x - static_cast<float>(kVistaAscent.front().x),
                          z - static_cast<float>(kVistaAscent.front().z));
    if (pad < 26.F)
        finished = std::lerp(float(kVistaAscent.front().y), finished, smooth((pad - 12.F) / 14.F));
    pad = std::hypot(x - static_cast<float>(kVistaLookout.x), z - static_cast<float>(kVistaLookout.z));
    if (pad < 26.F)
        finished = std::lerp(float(kVistaLookout.y), finished, smooth((pad - 12.F) / 14.F));
    const int height = std::clamp(static_cast<int>(std::lround(finished)), 4, kVistaHighestMesh);
    const float alpineShelf = std::max(lobe(2200, 2710, 510, 550), lobe(2570, 3100, 330, 420));
    const auto graniteLine = 301.F + 26.F * alpineShelf;
    const bool scree = height > 272 && height < 468 &&
                       (bowl > .19F || bigNoise > .11F || height < 336 - 85.F * alpineShelf);
    const auto surface = trail ? vistaTrail : scree ? vistaScree :
                         height >= graniteLine ? vistaGranite : ground;
    const float highland = smooth((static_cast<float>(height) - 90.F) / 195.F);
    const float fleck = .05F * bigNoise + .035F * smallNoise;
    return {height, 0, surface,
            {.27F + .21F * highland + fleck, .42F + .065F * highland + fleck,
             .29F + .065F * highland + fleck, 1.F}};
}

TreeColumn vista_tree(std::int64_t x, std::int64_t z, const GroundProfile &terrain) {
    if (terrain.height > kVistaTreeline + 6 || x < 16 || z < 16 || x >= 4080 || z >= 4080)
        return {};
    constexpr std::int64_t spacing = 24;
    const auto tx = floorDiv(x, spacing), tz = floorDiv(z, spacing);
    const float seed = lattice(tx, tz, 733);
    if (seed < .42F)
        return {};
    const auto cx = tx * spacing + 7 + static_cast<int>(lattice(tx, tz, 737) * 10.F);
    const auto cz = tz * spacing + 7 + static_cast<int>(lattice(tx, tz, 739) * 10.F);
    const auto dx = x - cx, dz = z - cz;
    const auto r2 = dx * dx + dz * dz;
    if (r2 > 25 || vista_route_grade(float(cx), float(cz)).distance < 12.F ||
        std::hypot(float(cx - kVistaDeckSpawn.x), float(cz - kVistaDeckSpawn.z)) < 80.F ||
        std::hypot(float(cx - kVistaAscent.front().x), float(cz - kVistaAscent.front().z)) < 16.F)
        return {};
    const auto site = vista_profile(cx, cz);
    if (site.surface != ground || site.height > kVistaTreeline || site.height < 58)
        return {};
    const int height = 14 + static_cast<int>(seed * 10.F);
    // Wider, lower terraces and a thin top keep a distinct conifer silhouette.
    const int tier = r2 <= 1 ? 0 : r2 <= 4 ? 1 : r2 <= 9 ? 2 : r2 <= 16 ? 3 : 4;
    const int base = site.height;
    return {base, height, base + 6, base + height + 5 - 3 * tier,
            r2 == 0, true, CellCoord{cx, base, cz}};
}

WildPlantColumn vista_plant(std::int64_t x, std::int64_t z, const GroundProfile &terrain,
                          const TreeColumn &tree) {
    if (terrain.height < 64 || terrain.height > 428 || tree.trunk || tree.leavesEnd > 0 ||
        kVistaDeck.contains_xz(x, z) || (terrain.surface != ground && terrain.surface != vistaScree))
        return {};
    constexpr std::int64_t spacing = 16;
    const auto tx = floorDiv(x, spacing), tz = floorDiv(z, spacing);
    if (lattice(tx, tz, 751) < .66F ||
        x != tx * spacing + 1 + static_cast<int>(lattice(tx, tz, 757) * 13.F) ||
        z != tz * spacing + 1 + static_cast<int>(lattice(tx, tz, 761) * 13.F))
        return {};
    return terrain.height > 218 ? WildPlantColumn{mountainAvens, 1, {{x, terrain.height, z}, "Mountain avens"}}
                                : WildPlantColumn{heather, 1, {{x, terrain.height, z}, "Heather"}};
}

MaterialId vista_deck_voxel(CellCoord p) {
    if (p.y == kVistaDeck.min.y)
        return (p.z - kVistaDeck.min.z) % 3 == 0 ? siding : floorboard;
    if (p.y < kVistaDeck.min.y) {
        // Two rows of three square piers. Terrain takes precedence below grade.
        const auto x = p.x - kVistaDeck.min.x;
        const auto z = p.z - kVistaDeck.min.z;
        const bool pier = (x == 5 || x == 6 || x == 20 || x == 21 || x == 35 || x == 36) &&
                          (z == 5 || z == 6 || z == 27 || z == 28);
        return pier ? trim : air;
    }
    const bool side = p.x == kVistaDeck.min.x || p.x == kVistaDeck.max.x - 1;
    const bool uphill = p.z == kVistaDeck.min.z;
    const bool downhill = p.z == kVistaDeck.max.z - 1;
    if (!(side || uphill || downhill) ||
        (downhill && std::abs(p.x - kVistaDeckSpawn.x) <= 3))
        return air;
    const auto along = side ? p.z - kVistaDeck.min.z : p.x - kVistaDeck.min.x;
    const bool baluster = along % 4 == 0 || ((uphill || downhill) && side) ||
                          (downhill && std::abs(p.x - kVistaDeckSpawn.x) == 4);
    return p.y == kVistaDeck.max.y + kVistaRailHeight - 1 || baluster ? trim : air;
}

int vista_column_top(std::int64_t x, std::int64_t z, const GroundProfile &terrain,
                    const TreeColumn &tree, const WildPlantColumn &plant) {
    int top = std::max({terrain.height + plant.height, tree.ground + tree.trunkHeight,
                        tree.leavesEnd});
    if (kVistaDeck.contains_xz(x, z))
        top = std::max(top, static_cast<int>(kVistaDeck.max.y) + kVistaRailHeight);
    for (const auto &box : {kVistaPost, kVistaBlade, kVistaCairn})
        if (box.contains_xz(x, z))
            top = std::max(top, static_cast<int>(box.max.y));
    return top;
}

MaterialId vista_voxel(CellCoord p, const GroundProfile &terrain, const TreeColumn &tree,
                       const WildPlantColumn &plant) {
    if (p.y < terrain.height - kVistaRockSkin)
        return stone;
    if (p.y < terrain.height - 1)
        return terrain.height >= 286 ? vistaGranite : p.y >= terrain.height - 3 ? earth : stone;
    if (p.y < terrain.height)
        return terrain.surface;
    if (kVistaDeck.contains_xz(p.x, p.z) && p.y < kVistaDeck.max.y + kVistaRailHeight)
        return vista_deck_voxel(p);
    if (kVistaPost.contains(p))
        return signPost;
    if (kVistaBlade.contains(p))
        return birchwoodSign;
    if (kVistaCairn.contains(p)) {
        const auto inset = (p.y - kVistaCairn.min.y) / 2;
        return p.x >= kVistaCairn.min.x + inset && p.x < kVistaCairn.max.x - inset &&
                       p.z >= kVistaCairn.min.z + inset && p.z < kVistaCairn.max.z - inset
                   ? vistaGranite : air;
    }
    if (tree.trunk && p.y >= tree.ground && p.y < tree.ground + tree.trunkHeight)
        return spruceBark;
    if (p.y >= tree.leavesStart && p.y < tree.leavesEnd)
        return spruceNeedles;
    return p.y < terrain.height + plant.height ? plant.bloom : static_cast<MaterialId>(air);
}
