// The starter house uses the same authored voxels in Mini and Peaceful Realm.
constexpr VoxelBox kHouse{{2054, 32, 2050}, {2073, 51, 2067}, siding};
constexpr SceneObject kCoveHouse{"Cove house", kHouse.bounds()};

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
            return p.y == 35 || p.y == 39 || divider ? trim : glass;
        }
        if (p.y == 33 || p.x == 2055 || p.x == 2071 || (front && ridgeDistance == 2))
            return trim;
        return siding;
    }
    return air;
}
