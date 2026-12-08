// Mountain Vista authoring. Included by world_scene.cpp after the common terrain
// helpers so the detailed column, cell query and distant surface share one profile.
constexpr std::array kVistaAscent{
    CellCoord{1824, 90, 3280},  CellCoord{1824, 103, 3100},
    CellCoord{1744, 128, 2900}, CellCoord{1700, 167, 2680},
    CellCoord{1810, 226, 2490}, CellCoord{1980, 278, 2330},
    CellCoord{2220, 328, 2207}, CellCoord{2490, 380, 2210},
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
    CellCoord{2120, 273, 2795}, CellCoord{2036, 252, 2875},
    CellCoord{1954, 231, 2900}, CellCoord{1881, 204, 3002},
    CellCoord{1967, 180, 3020}, CellCoord{2077, 153, 2990},
    CellCoord{2190, 126, 3070}, CellCoord{2109, 108, 3115},
    CellCoord{2000, 91, 3165}, CellCoord{1915, 90, 3230}, kVistaAscent.front(),
};

// Cabin and graded grass airfield sit on the same shoulder as the old deck.
constexpr VoxelBox kVistaMeadow{{2102,293,2386},{2356,294,2726},ground};
constexpr VoxelBox kVistaRunway{vista_airfield::runwayMin,vista_airfield::runwayMax,vistaTrail};
constexpr VoxelBox kVistaCabin{{2135,293,2602},{2181,319,2639},siding};
constexpr VoxelBox kVistaPorch{{2138,293,2636},{2178,294,2646},floorboard};
constexpr VoxelBox kVistaMeadowSpur{{2215,293,2688},{2226,294,2703},floorboard};
constexpr CellCoord kVistaMeadowGate{2220,294,2703};
constexpr CellCoord kVistaCabinDoor{2158,294,2636};
constexpr CellCoord kVistaRunwayCenter{2254,294,2624};
constexpr std::array kVistaCrossingReturn{
    vista_zipline::exitFeet, CellCoord{2637,257,2628},
    CellCoord{2661,266,2547}, CellCoord{2674,276,2455},
    CellCoord{2600,285,2348}, CellCoord{2463,288,2332},
    CellCoord{2327,294,2393}, CellCoord{2312,294,2492},
};
constexpr VoxelBox kVistaLaunch{{2335,293,2628},{2355,305,2653},trim};
constexpr VoxelBox kVistaLanding{{2596,256,2628},{2620,268,2653},trim};

constexpr auto kVistaSaddle = kVistaAscent[8];
constexpr auto kVistaLookout = kVistaAscent.back();
constexpr std::array kVistaLandmarks{
    SceneLandmark{"Granite Highlands", "Granite Saddle", absolute_feet_at(kVistaSaddle),
                  std::span{kVistaAscent}.first<9>()},
    SceneLandmark{"Granite Highlands", "Summit Cairn", absolute_feet_at(kVistaLookout), kVistaAscent},
    SceneLandmark{"Granite Highlands", "Valley Trailhead", absolute_feet_at(kVistaDeckTrail.back()),
                  kVistaDeckTrail},
    SceneLandmark{"Granite Highlands", "Meadow Cabin", absolute_feet_at(kVistaCabinDoor), {}},
    SceneLandmark{"Granite Highlands", "Meadow Runway", absolute_feet_at(kVistaRunwayCenter), {}},
    SceneLandmark{"Granite Highlands", "Ravine Crossing", absolute_feet_at(vista_zipline::boardingFeet),
                  {}},
    SceneLandmark{"Granite Highlands", "East Cliff Trail", absolute_feet_at(vista_zipline::exitFeet),
                  kVistaCrossingReturn},
};

constexpr VoxelBox kVistaCairn{{2042, 550, 1626}, {2047, 556, 1631}, vistaGranite};
constexpr VoxelBox kVistaPost{{1830, 91, 3262}, {1831, 98, 3263}, signPost};
constexpr VoxelBox kVistaBlade{{1830, 97, 3262}, {1835, 98, 3263}, birchwoodSign};
constexpr Aabb vista_bounds(VoxelBox box) noexcept {
    return {cell_corner(box.min), cell_corner(box.max)};
}
constexpr std::array kVistaObjects{
    SceneObject{"Summit Cairn", vista_bounds(kVistaCairn)},
    SceneObject{"Meadow Cabin", vista_bounds(kVistaCabin)},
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
constexpr int kVistaTreeline = 344;
// The fixed 4096-column recipe is checked against this bound by both pack bake
// and decode. The authored maximum is 63; 76 leaves headroom without exceeding
// the 65,536-entity limit in Ultra's 29x29 retention window.
constexpr std::size_t kVistaPlantCapacity = 76;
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
                      std::span<const CellCoord>{kVistaDeckTrail},
                      std::span<const CellCoord>{kVistaCrossingReturn}})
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

constexpr bool vista_airfield_margin(std::int64_t x, std::int64_t z) noexcept {
    return x >= kVistaRunway.min.x - 7 && x < kVistaRunway.max.x + 7 &&
           z >= kVistaRunway.min.z - 14 && z < kVistaRunway.max.z + 14;
}

constexpr bool vista_crossing_margin(std::int64_t x, std::int64_t z) noexcept {
    return x >= kVistaLaunch.min.x - 6 && x <= kVistaLanding.max.x + 6 &&
           z >= vista_zipline::launchAnchor.z - 13 && z <= vista_zipline::launchAnchor.z + 13;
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
    // Two elongated, linked ridgelines frame a glacial notch, rather than a field
    // of isolated cones. Valley floor and airfield are separate design constraints.
    const float summit = lobe(1950, 1510, 1040, 1050);
    const float eastRidge = lobe(2780, 1580, 760, 1100);
    const float westShoulder = lobe(1250, 2080, 875, 1010);
    const float bowl = lobe(2070, 2180, 480, 420);
    const float saddle = lobe(2540, 1960, 390, 245);
    const float eastCrest = std::max({548.F * crest(3100, 2450, 660, 1030, .36F),
                                     464.F * crest(3310, 2890, 510, 880, .50F),
                                     389.F * lobe(3000, 3410, 620, 650)});
    const float westCrest = std::max({481.F * crest(1270, 2630, 630, 980, -.48F),
                                     539.F * crest(1010, 2290, 670, 1050, -.30F),
                                     361.F * lobe(1490, 3370, 610, 605)});
    const float southRim = std::max({387.F * lobe(1670, 3620, 590, 540),
                                    429.F * lobe(2700, 3590, 580, 520),
                                    327.F * lobe(2280, 3940, 535, 440)});
    const float deckShoulder = 202.F * lobe(2170, 2610, 500, 600);
    const float mass = std::max({summit * 540.F, eastRidge * 461.F, westShoulder * 356.F,
                                 eastCrest, westCrest, southRim, deckShoulder});
    const float subRidges = 79.F * crest(1810, 2710, 151, 560, -.38F) +
                            106.F * crest(2620, 2375, 219, 740, .29F) +
                             68.F * crest(2915, 3100, 156, 490, .39F);
    const float bigNoise = value_noise(x / 122.F, z / 122.F, 294) - .5F;
    const float smallNoise = value_noise(x / 31.F, z / 31.F, 357) - .5F;
    const float rockNoise = value_noise((x + z * .57F) / 53.F, z / 153.F, 372) - .5F;
    const float edge = smooth(std::min({x, z, 4095.F - x, 4095.F - z}) / 250.F);
    const float land = std::lerp(7.F, 81.F + mass + subRidges - 123.F * bowl - 71.F * saddle +
              (26.F + summit * 12.F) * bigNoise + 16.F * smallNoise + 19.F * rockNoise, edge);
    // Fade the runway into a broad south-facing notch. The inner slope is below
    // the strip, and the widening outer walls give players room to turn out.
    const float departure = std::clamp((z - 2735.F) / 590.F, 0.F, 1.F);
    const float notchAxis = 2254.F + 23.F * std::sin((z - 2808.F) / 233.F);
    const float notchWidth = std::lerp(64.F, 351.F, smooth(departure));
    const float notch = smooth((z - 2740.F) / 88.F) *
        (1.F - smooth((std::abs(x - notchAxis) - notchWidth) / 167.F)) *
        (1.F - smooth((z - 3720.F) / 181.F));
    const float notchGrade = std::lerp(294.F, 112.F, smooth(departure)) + 19.F * bigNoise;
    const float notchedLand = std::lerp(land, std::min(land, notchGrade), notch);
    const auto road = vista_route_grade(x, z);
    const bool trail = road.distance <= 3.F && !kVistaDeck.contains_xz(cellX, cellZ);
    // Saddles remain broad enough to read as mountain passes, not road cuts.
    const float shoulderWidth = 46.F + 109.F * saddle;
    // Give diagonal summit switchbacks a traversable shoulder. The narrow
    // color tread remains, but granite steps cannot funnel a sprinting hiker
    // off the line into a two-voxel ledge while the motor blends a turn.
    const float forgivingTread = z < 2320.F ? 27.F : 6.F;
    float finished = std::lerp(road.height, notchedLand,
                               smooth((road.distance - forgivingTread) / shoulderWidth));
    // Grade only the meadow and eastern landing. At the meadow edge the
    // ravine drops over a narrow rock lip, then rises to the receiving shelf.
    if (cellX >= 2030 && cellX <= 2740 && cellZ >= 2340 && cellZ <= 2798) {
        const auto edge_distance = [](float value, float low, float high) {
            return std::max({low-value,value-high,0.F});
        };
        const float meadow = 1.F-smooth(std::max(edge_distance(x,2102.F,2355.F),
                                                edge_distance(z,2386.F,2726.F))/54.F);
        finished = std::lerp(finished,294.F,meadow);
        const float shelf = 1.F-smooth(std::max(edge_distance(x,2595.F,2678.F),
                                               edge_distance(z,2608.F,2671.F))/45.F);
        finished = std::lerp(finished,257.F,shelf);
        const float canyon = std::min(smooth((x-2355.F)/11.F),smooth((2595.F-x)/13.F)) *
                             (1.F-smooth(edge_distance(z,2510.F,2728.F)/70.F));
        const float bottom = 151.F + 13.F * std::sin((z-2618.F)/44.F) + 11.F * bigNoise;
        finished = std::lerp(finished,std::min(finished,bottom),canyon);
        // Preserve the existing trail grades and the walk-back above the cable.
        finished = std::lerp(finished,road.height,1.F-smooth((road.distance-4.F)/14.F));
    }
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
    // Grade the little timber bridge into the lawn; the shoulder remains
    // open beneath the rest of the observation deck.
    if (kVistaMeadowSpur.contains_xz(cellX,cellZ))
        finished = float(kVistaMeadowGate.y);
    if (vista_airfield_margin(cellX,cellZ)) {
        const float dx = std::max({float(kVistaRunway.min.x-cellX),
                                   float(cellX-kVistaRunway.max.x+1),0.F});
        const float dz = std::max({float(kVistaRunway.min.z-cellZ),
                                   float(cellZ-kVistaRunway.max.z+1),0.F});
        finished = std::lerp(294.F,finished,smooth(std::max(dx,dz)/7.F));
    }
    // Level the valley trailhead and cairn surroundings without flattening the ridgeline.
    float pad = std::hypot(x - static_cast<float>(kVistaAscent.front().x),
                          z - static_cast<float>(kVistaAscent.front().z));
    if (pad < 26.F)
        finished = std::lerp(float(kVistaAscent.front().y), finished, smooth((pad - 12.F) / 14.F));
    pad = std::hypot(x - static_cast<float>(kVistaLookout.x), z - static_cast<float>(kVistaLookout.z));
    if (pad < 26.F)
        finished = std::lerp(float(kVistaLookout.y), finished, smooth((pad - 12.F) / 14.F));
    // A kettle tarn sits beneath the southern flight line. One authored level
    // makes a continuous surface; the brook has ascending stone shelves upstream.
    int waterline = 0;
    bool shore = false;
    if (z >= 2980.F && z <= 3770.F && x >= 1930.F && x <= 2615.F) {
        const float ex = (x - 2250.F - 34.F * std::sin((z - 3300.F) / 151.F)) / 224.F;
        const float ez = (z - 3410.F) / 237.F;
        const float lake = std::sqrt(ex * ex + ez * ez) + .23F * bigNoise + .075F * smallNoise;
        if (lake < 1.34F && road.distance >= 8.F) {
            constexpr int level = 107;
            // Keep the shore draped over the local land; carve the bed, not a flat disc.
            const float waterBed = float(level) - 36.F * std::max(0.F, 1.F - lake) +
                                   7.F * std::max(0.F, lake - .92F) / .17F;
            const float bank = (1.F - smooth((lake - .98F) / .36F)) *
                               smooth((road.distance - 8.F) / 14.F);
            finished = std::lerp(finished, waterBed, bank);
            waterline = lake < .99F ? level : 0;
            shore = lake < 1.08F;
        }
    }
    if (z >= 2535.F && z < 3260.F && x > 2340.F && x < 2545.F && road.distance >= 9.F) {
        const float t = std::clamp((z - 2580.F) / 648.F, 0.F, 1.F);
        const float channel = std::lerp(2485.F, 2392.F, t) +
                              24.F * std::sin((z - 2580.F) / 102.F) * std::sin(t * 3.14159F);
        const float width = std::lerp(4.F, 10.F, t);
        const float distance = std::abs(x - channel);
        const int level = 107 + static_cast<int>(std::floor((1.F - t) * 19.F)) * 2;
        const float widthBlend = (1.F - smooth((distance - width) / 14.F)) *
                                 smooth((z - 2535.F) / 35.F);
        if (widthBlend > 0.F) {
            const float bed = static_cast<float>(level) - 3.F + 4.F * smooth(distance / (width + 3.F));
            finished = std::lerp(finished, std::min(finished, bed), widthBlend);
            if (distance < width && z > 2575.F) {
                // A low upstream bank may already be lower than the stream grade.
                // Don't fill the entire gullied slope from an elevated water ribbon.
                finished = std::max(finished, static_cast<float>(level - 6));
                waterline = std::max(waterline, level);
            }
            shore = shore || (distance < width + 5.F && widthBlend > .7F);
        }
    }
    const int height = std::clamp(static_cast<int>(std::lround(finished)), 4, kVistaHighestMesh);
    const int depth = std::max(0, waterline - height);
    const float exposedLine = 341.F + 26.F * bigNoise + 32.F * rockNoise;
    const bool scree = height > 287 && (bowl > .15F || rockNoise > .24F || bigNoise > .28F);
    const bool runway = kVistaRunway.contains_xz(cellX, cellZ);
    const bool striping = runway && (cellZ == kVistaRunway.min.z + 4 ||
        cellZ == kVistaRunway.max.z - 5 ||
        (std::abs(cellX-kVistaRunwayCenter.x) <= 1 && (cellZ-kVistaRunway.min.z)%20 < 8));
    const bool meadow = kVistaMeadow.contains_xz(cellX, cellZ);
    const bool cliffStone = cellX > 2355 && cellX < 2596 &&
                           std::abs(cellZ-vista_zipline::launchAnchor.z) < 108 &&
                           (cellX < 2381 || cellX > 2569);
    const bool station = kVistaLaunch.contains_xz(cellX,cellZ) || kVistaLanding.contains_xz(cellX,cellZ);
    const bool cabinFloor = kVistaCabin.contains_xz(cellX,cellZ) || kVistaPorch.contains_xz(cellX,cellZ) ||
                           kVistaMeadowSpur.contains_xz(cellX,cellZ);
    const auto surface = station || cabinFloor ? floorboard : striping ? vistaScree :
        runway || trail ? vistaTrail : depth > 0 || shore ? shoreline :
        cliffStone ? vistaSchist : meadow ? ground :
        height > 493 ? vistaGranite : height > exposedLine ?
            (scree ? vistaScree : rockNoise > .04F ? vistaSchist : vistaGranite) :
        height > exposedLine - 49.F && (rockNoise > .14F || smallNoise < -.23F) ? vistaLichen :
        scree && height > 313 ? vistaScree : ground;
    const float highland = smooth((static_cast<float>(height) - 115.F) / 193.F);
    const float fleck = .065F * bigNoise + .035F * smallNoise;
    const auto tint = meadow ? Color{.37F+fleck,.55F+fleck,.23F+fleck,1.F}
                             : Color{.35F-.10F*highland+fleck,.49F-.10F*highland+fleck,
                                     .20F+.09F*highland+fleck,1.F};
    // Spruce-fir follows elevation and exposed ridges; the cooler bottomlands
    // carry mixed hardwood stands instead of showing a flat biome boundary.
    const float spruceMix = smooth((height - 140.F + 65.F * bigNoise + 35.F * rockNoise) / 118.F);
    return {height, depth, surface, tint, 0.F, 0.F, 0.F, spruceMix};
}

TreeColumn vista_tree(std::int64_t x, std::int64_t z, const GroundProfile &terrain) {
    if (terrain.height > kVistaTreeline + 16 || x < 16 || z < 16 || x >= 4080 || z >= 4080)
        return {};
    // Each crown fits its 13-cell seed tile, so query and streaming ownership
    // need not scan neighboring tiles. Soil/treeline are evaluated at the root.
    constexpr std::int64_t spacing = 13;
    const auto tx = floorDiv(x, spacing), tz = floorDiv(z, spacing);
    const float seed = lattice(tx, tz, 733);
    if (seed < .13F)
        return {};
    const auto cx = tx * spacing + 5 + static_cast<int>(lattice(tx, tz, 737) * 3.F);
    const auto cz = tz * spacing + 5 + static_cast<int>(lattice(tx, tz, 739) * 3.F);
    const auto dx = x - cx, dz = z - cz;
    const auto r2 = dx * dx + dz * dz;
    if (r2 > 25 || vista_airfield_margin(cx,cz) || vista_crossing_margin(cx,cz) ||
        kVistaMeadow.contains_xz(cx,cz) ||
        (cx >= 2127 && cx < 2189 && cz >= 2594 && cz < 2653) ||
        std::hypot(float(cx - kVistaDeckSpawn.x), float(cz - kVistaDeckSpawn.z)) < 62.F ||
        std::hypot(float(cx - kVistaAscent.front().x), float(cz - kVistaAscent.front().z)) < 14.F)
        return {};
    const auto site = vista_profile(cx, cz);
    if (site.surface != ground || site.depth > 0 || site.height > kVistaTreeline || site.height < 48 ||
        vista_route_grade(float(cx), float(cz)).distance < (cz < 2320 ? 24.F : 8.F))
        return {};
    const float grove = value_noise(float(cx) / 81.F, float(cz) / 81.F, 773);
    const float alpine = smooth((site.height - 263.F) / 81.F);
    if (seed < .22F + .23F * (1.F - grove) + .32F * alpine)
        return {};
    const bool spruce = lattice(tx, tz, 781) < .14F + .83F * site.spruce;
    const auto base = site.height;
    const CellCoord root{cx, base, cz};
    if (spruce) {
        // Keep the beloved Vista spruce terraces, with squat, windswept stems above the canopy belt.
        const int stem = std::max(5, 14 + static_cast<int>(seed * 12.F - alpine * 13.F));
        const int tier = r2 <= 1 ? 0 : r2 <= 4 ? 1 : r2 <= 9 ? 2 : r2 <= 16 ? 3 : 4;
        const int outer = 4 - static_cast<int>(alpine * 2.F);
        if (tier > outer)
            return {};
        return {base, stem, base + std::max(3, stem / 3), base + stem + 5 - 3 * tier,
                r2 == 0, true, root};
    }
    const int stem = 10 + static_cast<int>(seed * 11.F);
    const bool shoulder = r2 <= 8;
    // Rounded branching hardwood crowns, with slightly broken outer foliage.
    if (r2 > 18 && (r2 > 22 || (dx + dz + tx + tz) % 3 == 0))
        return {};
    return {base, stem, base + stem - (shoulder ? 5 : 3), base + stem + (shoulder ? 5 : 2),
            r2 == 0, false, root};
}

WildPlantColumn vista_plant(std::int64_t x, std::int64_t z, const GroundProfile &terrain,
                          const TreeColumn &tree) {
    // A downhill crown can cross a neighboring uphill soil cell. It owns
    // those foliage voxels; no understory entity may share them for picking.
    const bool crownAtRoot = tree.leavesEnd > terrain.height &&
        tree.leavesStart <= terrain.height + 1;
    if (terrain.height < 50 || terrain.height > 452 || terrain.depth > 0 || tree.trunk || crownAtRoot ||
        kVistaDeck.contains_xz(x,z) || kVistaCabin.contains_xz(x,z) ||
        kVistaPorch.contains_xz(x,z) || vista_airfield_margin(x,z) || vista_crossing_margin(x,z) ||
        (terrain.surface != ground && terrain.surface != vistaScree && terrain.surface != vistaLichen))
        return {};
    constexpr std::int64_t spacing = 9;
    const auto tx = floorDiv(x, spacing), tz = floorDiv(z, spacing);
    const float seed = lattice(tx, tz, 751);
    if (seed < .35F ||
        x != tx * spacing + 1 + static_cast<int>(lattice(tx, tz, 757) * 7.F) ||
        z != tz * spacing + 1 + static_cast<int>(lattice(tx, tz, 761) * 7.F))
        return {};
    const CellCoord root{x, terrain.height, z};
    if (terrain.height > 303)
        return seed > .63F ? WildPlantColumn{mountainAvens, 1, {root, "Mountain avens"}}
                           : WildPlantColumn{heather, 1, {root, "Alpine heath"}};
    if (kVistaMeadow.contains_xz(x,z))
        return seed > .71F ? WildPlantColumn{bluebell, 1, {root, "Harebell"}}
                           : WildPlantColumn{woodSorrel, 1, {root, "Wood sorrel"}};
    if (terrain.height < 144 && z > 2980 && x > 1930 && x < 2615)
        return seed > .58F ? WildPlantColumn{rush, 2, {root, "Shore rush"}}
                           : WildPlantColumn{marshMarigold, 1, {root, "Marsh marigold"}};
    if (terrain.spruce > .47F)
        return seed > .55F ? WildPlantColumn{fern, 2, {root, "Wood fern"}}
                           : WildPlantColumn{woodSorrel, 1, {root, "Wood sorrel"}};
    return seed > .78F ? WildPlantColumn{fireweed, 2, {root, "Fireweed"}}
                       : WildPlantColumn{fern, 1, {root, "Wood fern"}};
}

Color vista_water_color(int depth) noexcept {
    const float t = smooth((static_cast<float>(depth) - 1.F) / 23.F);
    return {.15F - .075F * t, .36F - .135F * t, .40F - .12F * t,
            .41F + .34F * t};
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
        (downhill && std::abs(p.x - kVistaDeckSpawn.x) <= 3) ||
        (uphill && std::abs(p.x-kVistaMeadowGate.x) <= 4))
        return air;
    const auto along = side ? p.z - kVistaDeck.min.z : p.x - kVistaDeck.min.x;
    const bool baluster = along % 4 == 0 || ((uphill || downhill) && side) ||
                          (downhill && std::abs(p.x-kVistaDeckSpawn.x) == 4) ||
                          (uphill && std::abs(p.x-kVistaMeadowGate.x) == 5);
    return p.y == kVistaDeck.max.y + kVistaRailHeight - 1 || baluster ? trim : air;
}

MaterialId vista_cabin_voxel(CellCoord p) {
    if (kVistaPorch.contains(p))
        return floorboard;
    if (!kVistaCabin.contains(p))
        return air;
    const auto x = p.x-kVistaCabin.min.x, z = p.z-kVistaCabin.min.z;
    const auto y = p.y-kVistaCabin.min.y;
    const bool shell = x <= 1 || x >= 44 || z <= 1 || z >= 34;
    if (y == 0)
        return floorboard;
    if (x >= 34 && x <= 37 && z >= 9 && z <= 12 && y >= 8)
        return brick;
    const auto roofHeight = 12 + std::min(z,36-z)/2;
    if (y >= roofHeight && y <= roofHeight+1)
        return roof;
    if (y >= roofHeight || !shell) {
        // A low hearth and the sill against the back wall are safely off-axis.
        if (x >= 33 && x <= 40 && z >= 7 && z <= 15 && y <= 2)
            return vistaGranite;
        if (x >= 6 && x <= 18 && z >= 5 && z <= 7 && y <= 2)
            return trim;
        return air;
    }
    if (z >= 34 && x >= 20 && x <= 25 && y <= 7)
        return air;
    if (y >= 4 && y <= 7 && ((x <= 1 && z >= 12 && z <= 23) ||
        (z >= 34 && ((x >= 8 && x <= 16) || (x >= 29 && x <= 37)))))
        return glass;
    const bool beam = y == 1 || y == 10 ||
                      ((x <= 1 || x >= 44) && (z <= 1 || z >= 34));
    return beam || (y % 3 == 0) ? trim : siding;
}

MaterialId vista_station_voxel(CellCoord p, CellCoord anchor, int floor) {
    const auto dx = p.x-anchor.x, dz = p.z-anchor.z;
    if ((dx == -2 || dx == -1) && (std::abs(dz) == 6 || std::abs(dz) == 7) &&
        p.y >= floor && p.y <= anchor.y)
        return trim;
    if (dx >= -2 && dx <= 1 && std::abs(dz) <= 7 && p.y == anchor.y)
        return trim;
    // Side rails read as a safe platform, but never span the cable approach.
    if (dx >= -8 && dx <= 1 && std::abs(dz) == 10 && p.y >= floor && p.y <= floor+2)
        return trim;
    return air;
}

int vista_column_top(std::int64_t x, std::int64_t z, const GroundProfile &terrain,
                    const TreeColumn &tree, const WildPlantColumn &plant) {
    int top = std::max({terrain.height + std::max(plant.height, terrain.depth), tree.ground + tree.trunkHeight,
                        tree.leavesEnd});
    if (kVistaDeck.contains_xz(x, z))
        top = std::max(top, static_cast<int>(kVistaDeck.max.y) + kVistaRailHeight);
    for (const auto &box : {kVistaPost,kVistaBlade,kVistaCairn,kVistaCabin,kVistaPorch,
                            kVistaLaunch,kVistaLanding})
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
    if (const auto cabin = vista_cabin_voxel(p); cabin != air)
        return cabin;
    if (kVistaLaunch.contains(p))
        return vista_station_voxel(p,vista_zipline::launchAnchor,294);
    if (kVistaLanding.contains(p))
        return vista_station_voxel(p,vista_zipline::landingAnchor,257);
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
    if (p.y < terrain.height + terrain.depth)
        return water;
    if (tree.trunk && p.y >= tree.ground && p.y < tree.ground + tree.trunkHeight)
        return tree.spruce ? spruceBark :
            (p.y + p.x + 13 * p.z) % 7 == 0 ? birchMark : birchBark;
    if (p.y >= tree.leavesStart && p.y < tree.leavesEnd)
        return tree.spruce ? spruceNeedles : birchLeaf;
    return p.y < terrain.height + plant.height ? plant.bloom : static_cast<MaterialId>(air);
}
