// Included by world_scene.cpp beside the authored biome and decoration data.
// Only this producer knows what a Vista rock skin or Lab roof is; the common
// column compiler owns compaction, halo edits, mesh and collision.
BuiltColumn build_column(const WorldDefinition &world, ColumnCoord column, std::size_t byteLimit,
                         const TerrainDeltaSnapshot &snapshot) {
    if (column.x < 0 || column.z < 0 || column.x >= world.bounds().max.x / kColumnWidth ||
        column.z >= world.bounds().max.z / kColumnWidth)
        throw std::out_of_range("column lies outside Birch World");
    const int height = static_cast<int>(world.bounds().max.y);
    const bool vista = world.mountain_vista();
    const bool growGrass = world.has_garden() &&
        std::max(std::abs(column.x - kMiniColumn.x), std::abs(column.z - kMiniColumn.z)) <=
            kGrassColumnRadius;
    const auto plantCapacity = world.amplified() ? 0U : kMaxPlantsPerColumn +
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
                    for (int y = 0; y <= kLabRoof; ++y)
                        samples[sample_index(x, y, z)] = lab_voxel({worldX, y, worldZ});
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
                        roots.push_back({tree.root, tree.spruce ? "Spruce tree" : "Birch tree"});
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
                    tint = pond_water_color(terrain.depth);
                    tint.a = std::lerp(.34F, .79F, smooth((terrain.depth - 1.F) / 13.F));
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

BuiltColumn build_column(const WorldDefinition &world, ColumnCoord column, std::size_t byteLimit) {
    return build_column(world, column, byteLimit, TerrainDeltaSnapshot{});
}
