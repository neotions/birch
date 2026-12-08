// Authored in cells and sampled by the same detailed column and Jolt mesher.
constexpr int kLabFloor = 12;
#include "laboratory_shovel_fixture.inl"
constexpr int kLabRoof = 34;
constexpr CellCoord kLabSpawn{126, kLabFloor, 22};
constexpr WorldBounds kLabShell{{8, 0, 8}, {248, kLabRoof + 1, 224}};
constexpr int kLabWestWall = 110, kLabEastWall = 144;
constexpr int kEnvironmentWest = 76, kEnvironmentNorth = 88, kEnvironmentSouth = 125;
constexpr int kPartitionX = 96, kPartitionNorth = 96, kPartitionSouth = 108;
constexpr LabPartitionPlacement kLabPartition{
    {cell_corner({kPartitionX, kLabFloor, kPartitionNorth}),
     cell_corner({kPartitionX + 1, 23, kPartitionSouth})},
    cell_corner({kPartitionX, kLabFloor, kPartitionNorth}) + Vec3{0, 2.15F, 0},
    {Vec3{32.9F, 4.95F, 35.86F}, Vec3{31.47F, 4.95F, 35.86F}}};
constexpr int kLightWest = 78, kLightNorth = 133, kLightSouth = 158;
constexpr bool lighting_footprint(std::int64_t x, std::int64_t z) {
    return x >= kLightWest && x < kLabWestWall && z >= kLightNorth && z < kLightSouth;
}
constexpr LabLightingPlacement kLabLighting{
    LightingVolume{{{26.F, 3.99F, 44.33F}, {36.67F, 11.35F, 52.67F}}, .07F,
      {PointLight{{31.8F, 6.5F, 46.05F}, 7.4F, {1.85F, .89F, .39F}},
       PointLight{{31.8F, 6.5F, 50.9F}, 7.4F, {.47F, 1.00F, 1.85F}}}},
    {Vec3{34.6F, 5.01F, 46.72F}, Vec3{34.6F, 5.01F, 49.15F}},
    {36.02F, 4.04F, 47.94F},
};
constexpr float kLabLeverWall = kLabEastWall * kWorldVoxelSize - .04F;
constexpr LabLeverPlacement kLabLever{{kLabLeverWall, 5.F, 8.80F}, {kLabLeverWall, 5.F, 9.72F}};
static_assert(kLabShell.max.x <= kLaboratoryBounds.max.x &&
              kLabShell.max.z <= kLaboratoryBounds.max.z);
constexpr std::array kLabGaps{std::pair{38, 42}, std::pair{49, 55}, std::pair{63, 71}};
constexpr SceneTerrainControl kLabTerrainControl{
    "Terrain seam control", absolute_feet_at({69, kLabFloor, 26}),
    {{63, kLabFloor, 22}, {65, kLabFloor + 3, 29}}, "world:lab-mark"};
constexpr std::array kLabLandmarks{
    SceneLandmark{"Laboratory", "Jump lane", absolute_feet_at({39, kLabFloor, 34}), {}},
    SceneLandmark{"Laboratory", "Basin entrance", absolute_feet_at({89, kLabFloor, 33}), {}},
    SceneLandmark{"Laboratory", "Central hall", absolute_feet_at(kLabSpawn), {}},
    SceneLandmark{"Laboratory", "Leap", absolute_feet_at({152, kLabFloor, 43}), {}},
    SceneLandmark{"Laboratory", "Breath", absolute_feet_at({152, kLabFloor, 113}), {}},
    SceneLandmark{"Laboratory", "Overlap", absolute_feet_at({152, kLabFloor, 184}), {}},
    SceneLandmark{"Laboratory", "Reset", absolute_feet_at({126, kLabFloor, 93}), {}},
    SceneLandmark{"Laboratory", "Environment", absolute_feet_at({104, kLabFloor, 103}), {}},
    SceneLandmark{"Laboratory", "Terrain seam", kLabTerrainControl.controlFeet, {}},
    SceneLandmark{"Laboratory", "Hit Lane", {34.65F, 4.03F, 35.96F}, {}},
    SceneLandmark{"Laboratory", "Combat Room", {36.05F, 4.03F, 39.2F}, {}},
    SceneLandmark{"Laboratory", "Lighting Chamber", kLabLighting.viewer, {}},
    kLabShovelMark,
};

constexpr std::array kLabItems{
    SceneItemPlacement{"birchberry", {24.F, 4.13F, 10.F}},
    SceneItemPlacement{"cloudberry", {25.2F, 4.13F, 10.F}},
    kLabShovelPickup,
};

constexpr std::array kLabPads{
    LabStation{absolute_feet_at({182, kLabFloor, 37}), "lab_leap"},
    LabStation{absolute_feet_at({212, kLabFloor, 36}), "lab_leap"},
    LabStation{absolute_feet_at({163, kLabFloor, 111}), "lab_breath"},
    LabStation{absolute_feet_at({164, kLabFloor, 182}), "lab_pace"},
    LabStation{absolute_feet_at({173, kLabFloor, 182}), "lab_surge"},
    LabStation{absolute_feet_at({126, kLabFloor, 93}), {}},
};
constexpr std::array kLabPadColors{labMark, labMark, labTile, labPace, labSurge, labReset};
constexpr LabDemonstrator kLabPilot{
    absolute_feet_at({212, kLabFloor, 28}), 49.1F * kWorldVoxelSize, 71.F * kWorldVoxelSize};

constexpr Aabb lab_plate(int x, int z) {
    return {{x * kWorldVoxelSize, 16.F * kWorldVoxelSize, z * kWorldVoxelSize},
            {(x + 1) * kWorldVoxelSize, 20.F * kWorldVoxelSize, (z + 6) * kWorldVoxelSize}};
}
constexpr Aabb lab_pad_plate(Vec3 center) {
    return {center - Vec3{.50F, kWorldVoxelSize, .50F}, center + Vec3{.50F, 0, .50F}};
}

constexpr std::array kLabSigns{
    SceneSign{{"Movement and basin", lab_plate(kLabWestWall, 40)}, "Original jump lane and shallow basin"},
    SceneSign{{"Environment", lab_plate(kLabWestWall, 109)}, "Raise or lower the partition from either side"},
    SceneSign{{"Leap", lab_plate(kLabEastWall, 49)}, "Gold pad boosts jump height. Compare the gap."},
    SceneSign{{"Breath", lab_plate(kLabEastWall, 119)}, "Blue pad increases air capacity. Bypass it for a baseline."},
    SceneSign{{"Overlap", lab_plate(kLabEastWall, 190)}, "Cross purple Stride, then pink Surge."},
    SceneSign{{"Leap", lab_pad_plate(kLabPads[0].position)}, "Step on to boost jump height"},
    SceneSign{{"Air Reserve", lab_pad_plate(kLabPads[2].position)}, "Step on before diving"},
    SceneSign{{"Stride", lab_pad_plate(kLabPads[3].position)}, "Longer speed boost"},
    SceneSign{{"Surge", lab_pad_plate(kLabPads[4].position)}, "Stronger speed boost"},
    SceneSign{{"Reset", lab_pad_plate(kLabPads[5].position)}, "Clears buffs and restores health and air"},
    SceneSign{{"Lighting Chamber", lab_plate(kLabWestWall, 149)}, "Warm and cool point lights"},
    kLabCaveSign,
};

constexpr bool environment_footprint(std::int64_t x, std::int64_t z) {
    return x >= kEnvironmentWest && x < kLabWestWall && z >= kEnvironmentNorth && z < kEnvironmentSouth;
}

bool lab_inside(CellCoord p) {
    return kLabShell.contains(p) &&
           (p.x >= kLabWestWall || p.z < 88 || environment_footprint(p.x, p.z) || lighting_footprint(p.x, p.z));
}

bool breath_basin(std::int64_t x, std::int64_t z) {
    return x >= 175 && x < 232 && z >= 101 && z < 142;
}

bool leap_gap(std::int64_t x, std::int64_t z) {
    return x >= 171 && x < 226 && z >= 50 && z < 63;
}

bool leap_landing(std::int64_t x, std::int64_t z) {
    return x >= 171 && x < 226 && z >= 63 && z < 72;
}

bool lab_basin(std::int64_t x, std::int64_t z) {
    return (x >= 72 && x < 107 && z >= 34 && z < 74) || breath_basin(x, z);
}

int lab_floor(std::int64_t x, std::int64_t z) {
    if (breath_basin(x, z))
        return std::max(3, kLabFloor - static_cast<int>(std::min(x - 174, 232 - x)) / 2);
    if (lab_basin(x, z))
        return std::max(4, kLabFloor - static_cast<int>(std::min(z - 33, 74 - z)) / 2);
    if (leap_gap(x, z))
        return 8;
    if (leap_landing(x, z))
        return z < 67 ? kLabFloor + 5 : kLabFloor + (71 - static_cast<int>(z));
    if (x >= 24 && x < 53)
        for (const auto &[start, end] : kLabGaps)
            if (z >= start && z < end)
                return 9;
    return kLabFloor;
}

MaterialId lab_voxel(CellCoord p) {
    const auto [x, y, z] = p;
    if (!lab_inside(p))
        return y < kLabFloor ? static_cast<MaterialId>(stone) : static_cast<MaterialId>(air);
    if (const auto authored = lab_shovel_fixture_voxel(p))
        return *authored;
    if (y == kLabRoof)
        return (x % 16 == 3) ? labMark : labPanel;
    const bool environment = environment_footprint(x, z);
    const bool outer = x == kLabShell.min.x || x == kLabShell.max.x - 1 ||
                       z == kLabShell.min.z || z == kLabShell.max.z - 1 ||
                       (x < kLabWestWall && z == 87);
    const bool environmentDoor = z >= 99 && z < 109 && y < 23;
    const bool lightingDoor = z >= 141 && z < 149 && y < 23;
    const bool west = x == kLabWestWall && !environmentDoor && !lightingDoor && !(z >= 19 && z < 40 && y < 23);
    if (lighting_footprint(x, z)) {
        if (x == kLightWest || z == kLightNorth || z == kLightSouth - 1)
            return y == 18 ? labTile : labPanel;
        if (y == kLabFloor - 1)
            return x == 106 ? labMark : labFloor;
        const bool sample = (z >= 137 && z < 141) || (z >= 144 && z < 148) || (z >= 151 && z < 155);
        // Three identical stepped samples reveal tint, falloff and surface orientation.
        if (sample && x >= 87 && x < 92 && y >= kLabFloor && y < kLabFloor + 4)
            return y == kLabFloor ? labTile : labPanel;
        if (sample && x >= 92 && x < 94 && y == kLabFloor)
            return labPanel;
    }
    const bool environmentWall = environment && (x == kEnvironmentWest || z == kEnvironmentSouth - 1 ||
        (x == kPartitionX && !(z >= kPartitionNorth && z < kPartitionSouth && y < 23)));
    const bool leapDoor = z >= 35 && z < 49;
    const bool breathDoor = z >= 105 && z < 119;
    const bool overlapDoor = z >= 176 && z < 190;
    const bool east = x == kLabEastWall && !((leapDoor || breathDoor || overlapDoor) && y < 23);
    if (outer || west || east || environmentWall || (x > kLabEastWall && (z == 83 || z == 155))) {
        if (east && y >= 16 && y < 20) {
            if (z >= 49 && z < 55) return labMark;
            if (z >= 119 && z < 125) return labTile;
            if (z >= 190 && z < 196) return labPace;
        }
        return y == 17 || y == 18 ? labMark : labPanel;
    }
    // A tiled backstop for the three practice dummies; circulation stays
    // open on both sides of the short wall.
    if (x == 97 && z >= 111 && z <= 123 && y >= kLabFloor && y < 21)
        return y == 20 ? labMark : labPanel;
    const auto floor = lab_floor(x, z);
    if (y < floor - 1)
        return stone;
    if (y < floor) {
        for (std::size_t i = 0; i < kLabPads.size(); ++i) {
            const auto center = kLabPads[i].position / kWorldVoxelSize;
            if (std::abs(x - static_cast<int>(center.x)) <= 1 &&
                std::abs(z - static_cast<int>(center.z)) <= 1)
                return kLabPadColors[i];
        }
        if (leap_landing(x, z) || (x >= 171 && x < 226 && z == 49))
            return labMark;
        if (x > kLabWestWall && x < kLabEastWall && (x == 117 || x == 135))
            return labTile;
        if (x >= 155 && x <= 231 && (z == 198 || z == 207) && (x % 10 < 6))
            return labPace;
        if (lab_basin(x, z))
            return labTile;
        if ((x == 24 || x == 52) && z >= 29 && z < 78)
            return labMark;
        if (x > 24 && x < 52)
            for (const auto &[start, end] : kLabGaps)
                if (z == start - 1 || z == end)
                    return labMark;
        if ((z == 27 || z == 28) && x >= 56 && x <= 89)
            return labTile;
        if ((x == 88 || x == 89) && z > 28 && z < 34)
            return labTile;
        return (x / 4 + z / 4) % 2 == 0 ? labFloor : labPanel;
    }
    if (lab_basin(x, z) && y < kLabFloor - 1)
        return water;
    // Raised safety curbs on the long sides, with both stair ends open.
    if ((x == 71 || x == 107) && z >= 34 && z < 74 && y == kLabFloor)
        return labMark;
    // Repeated support ribs and equipment benches give the shell a scale.
    if ((x == 9 || x == 246) && z % 15 == 6)
        return y <= 30 ? static_cast<MaterialId>(labTile) : static_cast<MaterialId>(air);
    if (((x >= 13 && x < 19) || (x >= 111 && x < 116)) && z >= 15 && z < 29 &&
        y < kLabFloor + 3)
        return y == kLabFloor + 2 ? labMark : labTile;
    return air;
}
