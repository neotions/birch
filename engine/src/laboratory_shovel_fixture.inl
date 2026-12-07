// Authored Laboratory geology and sign; the terrain/compiler and item APIs
// only see ordinary cells and item placements, not cave-specific behavior.
constexpr WorldBounds kLabSoilTray{{58, kLabFloor, 31}, {70, kLabFloor + 1, 35}};
constexpr SceneItemPlacement kLabShovelPickup{
    "shovel", absolute_feet_at({68, kLabFloor, 36}) + Vec3{0, .05F, 0}};
constexpr SceneLandmark kLabShovelMark{"Laboratory", "Lush Cave", kLabShovelPickup.position, {}};

constexpr WorldBounds kLabCaveShell{{62, kLabFloor - 1, 42}, {72, kLabFloor + 10, 62}};
constexpr WorldBounds kLabCavePlaque{{70, 16, 40}, {72, 19, 41}};
constexpr CellCoord kLabCaveBlocker{68, kLabFloor + 5, 42};
constexpr std::int64_t kLabCaveCeiling = kLabFloor + 6;
constexpr SceneSign kLabCaveSign{
    {"Lush Cave", {cell_corner(kLabCavePlaque.min), cell_corner(kLabCavePlaque.max)}},
    "F: pick up Shovel | 2: hold | Left-click the hanging dirt | Right-click to place"};

constexpr std::optional<MaterialId> lab_shovel_fixture_voxel(CellCoord cell) {
    if (kLabSoilTray.contains(cell) || cell == kLabCaveBlocker)
        return earth;
    const auto [x, y, z] = cell;
    if (kLabCavePlaque.contains(cell))
        return y == kLabCavePlaque.min.y || y == kLabCavePlaque.max.y - 1 ? labMark : vistaTrail;
    if (x == 71 && z == 40 && y >= kLabFloor && y < kLabCavePlaque.min.y)
        return signPost;
    if (!kLabCaveShell.contains(cell))
        return {};

    // A continuous floor, 3-cell width and 6-cell headroom. Only the center
    // dirt voxel above reduces standing clearance, and the wider grotto has
    // a solid back wall instead of a second way in.
    const bool tunnel = x >= 67 && x < 70 && z < 50 && y >= kLabFloor && y < kLabCaveCeiling;
    const bool grotto = x > 62 && x < 71 && z >= 50 && z < 61 &&
                        y >= kLabFloor && y < kLabCaveCeiling + 1;
    if (tunnel || grotto)
        return air;

    // Stepped exterior and patches of moss-bearing rock, not decorative
    // plant geometry. Two sandstone-colored pilasters mark the warmer mouth.
    const auto crest = kLabCaveCeiling + 1 + (x > 63 && x < 70) + ((z / 3 + x) % 2 == 0);
    if (y > crest)
        return air;
    if (z == 42 && ((x == 66 || x == 70) && y >= 13 && y <= 17))
        return y == 16 ? labMark : vistaTrail;
    if (y == kLabFloor - 1)
        return (x + z) % 4 == 0 ? labMossStone : vistaGranite;
    if ((2 * x + z / 2 + y / 2) % 7 < 4)
        return labMossStone;
    return (x + 2 * z + y) % 11 == 0 ? labTile : vistaGranite;
}
