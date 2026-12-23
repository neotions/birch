#include "birch/world_scene.hpp"
#include "terrain_column_input.hpp"

namespace birch {
namespace {
constexpr MaterialId air{};
constexpr int kHaloSide = detail::ColumnField::side;
constexpr auto sample_index = detail::ColumnField::index;
} // namespace

TerrainPresentation WorldSceneProvider::terrain_presentation() const noexcept {
    const auto range = bounds();
    return {std::max(range.max.x - range.min.x, range.max.z - range.min.z), true};
}

WorldDefinition::WorldDefinition(std::shared_ptr<const WorldSceneProvider> provider)
    : provider_(std::move(provider)) {
    if (!provider_)
        throw std::invalid_argument("native scene provider is required");
    // Streaming owns whole horizontal columns and 32-cell vertical chunks.
    // Keep the mount inside the same coordinate domain as the sparse World.
    constexpr WorldBounds domain{};
    const auto range = bounds();
    if (range.min.y != 0 || range.max.y <= 0 || range.max.y % kChunkSize ||
        range.min.x >= range.max.x || range.min.z >= range.max.z ||
        range.min.x % kColumnWidth || range.max.x % kColumnWidth ||
        range.min.z % kColumnWidth || range.max.z % kColumnWidth ||
        range.min.x < domain.min.x || range.max.x > domain.max.x ||
        range.min.z < domain.min.z || range.max.z > domain.max.z || range.max.y > domain.max.y)
        throw std::invalid_argument("native scene bounds must select whole columns and chunks");
    const auto identity = provider_->biome();
    if (identity.id.empty() || identity.name.empty() || provider_->terrain_presentation().mapCells <= 0)
        throw std::invalid_argument("native scene requires a biome identity and positive map size");
    const auto bottom = provider_->deep_material();
    if (!materials().valid(bottom) || (bottom != MaterialId{} && !materials()[bottom].solid))
        throw std::invalid_argument("native scene deep material must be air or a valid solid");
    const auto origin = spawn();
    const auto on_axis = [](float worldPosition, std::int64_t minCell, std::int64_t maxCell) {
        const auto cell = static_cast<double>(worldPosition) / kWorldVoxelSize;
        return cell >= static_cast<double>(minCell) && cell < static_cast<double>(maxCell);
    };
    if (!on_axis(origin.x, range.min.x, range.max.x) ||
        !on_axis(origin.y, range.min.y, range.max.y) ||
        !on_axis(origin.z, range.min.z, range.max.z))
        throw std::invalid_argument("native scene spawn must be inside the world bounds");
    if (const auto hour = fixed_solar_hour(); hour && !(*hour >= 0.F && *hour < 24.F))
        throw std::invalid_argument("native scene fixed solar hour must be in [0, 24)");
    if (!atmosphere_lighting().valid())
        throw std::invalid_argument("native scene atmosphere gains must be finite and in [0, 4]");
    if (const auto weather = weather_profile(); weather && !weather->valid())
        throw std::invalid_argument("invalid weather profile");
}

const std::array<std::array<Vec3, 6>, 2> &WorldSceneProvider::plant_positions() const noexcept {
    static constexpr std::array<std::array<Vec3, 6>, 2> empty{};
    return empty;
}

int WorldDefinition::ground_height(std::int64_t x, std::int64_t z) const {
    return bounds().contains({x, 0, z}) ? provider_->ground_height(x, z) : 0;
}

DistantSurface WorldDefinition::navigation_surface(std::int64_t x, std::int64_t z) const {
    return bounds().contains({x, 0, z}) ? provider_->navigation_surface(x, z) : DistantSurface{};
}

DistantSurface WorldDefinition::exterior_surface(std::int64_t x, std::int64_t z) const {
    return bounds().contains({x, 0, z}) ? provider_->exterior_surface(x, z) : DistantSurface{};
}

MaterialId WorldDefinition::material(CellCoord cell) const {
    if (!bounds().contains(cell)) return air;
    const auto id = provider_->material(cell);
    if (!materials().valid(id)) throw std::out_of_range("Scene provided an unknown material ID");
    return id;
}

std::optional<CellCoord> WorldDefinition::plant_owner(CellCoord cell, MaterialId id) const {
    return bounds().contains(cell) && materials().valid(id) && id != air
        ? provider_->plant_owner(cell, id) : std::nullopt;
}

std::size_t BuiltColumn::storage_bytes() const noexcept {
    auto bytes = sizeof(BuiltColumn) + chunks.capacity() * sizeof(Chunk) +
                 rainStops.capacity() * sizeof(std::int32_t) +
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

void append_grass_tuft(SectionMesh &mesh, CellCoord root, Color groundTint, MaterialId grassBlades, std::uint64_t roll) {
    const int blades = 3 + static_cast<int>((roll >> 12U) & 1U);
    constexpr float subdivision = kWorldVoxelSize / 4.F;
    const auto origin = Vec3{static_cast<float>(root.x), static_cast<float>(root.y), static_cast<float>(root.z)} * kWorldVoxelSize;
    for (int blade = 0; blade < blades; ++blade) {
        // An odd stride visits distinct subcells of the voxel's 4×4 footprint.
        const auto subcell = static_cast<unsigned>(roll + blade * 5U) & 15U;
        const auto shape = (roll >> (16 + blade * 9)) & 511U;
        const float height = .066F + .0075F * static_cast<float>(shape & 15U);
        const float width = subdivision * (.35F + .045F * static_cast<float>((shape >> 4U) & 3U));
        const float shade = .86F + .045F * static_cast<float>((shape >> 6U) & 7U);
        const auto center = origin + Vec3{(static_cast<float>(subcell & 3U) + .5F) * subdivision, 0.F,
                                          (static_cast<float>(subcell >> 2U) + .5F) * subdivision};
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

BuiltColumn WorldSceneProvider::compile_column(ColumnCoord column, std::size_t byteLimit,
                                                const TerrainDeltaSnapshot &snapshot) const {
    const auto range = bounds();
    const int height = static_cast<int>(range.max.y);
    const auto &palette = materials();
    const auto deep = deep_material();
    const auto maxPlants = plant_capacity();
    std::span<const ScenePlant> liveRoots;
    const auto fill = [&](detail::ColumnField &field, std::vector<ScenePlant> &roots) {
        // A single row-sized scratch is shared by every ray in this job;
        // no heap churn as the provider writes contiguous vertical samples.
        std::vector<MaterialId> ray(static_cast<std::size_t>(field.height));
        for (int z = 0; z < kHaloSide; ++z)
            for (int x = 0; x < kHaloSide; ++x) {
                const auto worldX = field.origin.x + x - 1, worldZ = field.origin.z + z - 1;
                if (!range.contains({worldX, 0, worldZ})) {
                    field.uniformBelow = 0; // Expose the side of the world at its edge.
                    continue;
                }
                std::fill(ray.begin(), ray.end(), air);
                const auto sample = this->sample_column(worldX, worldZ, ray);
                if (sample.top < 0 || sample.top > field.height)
                    throw std::logic_error("native scene sample exceeds its vertical column");
                field.highest = std::max(field.highest, sample.top);
                field.uniformBelow = std::min(field.uniformBelow, sample.top);
                field.cells[sample_index(x, -1, z)] = deep;
                for (int y = 0; y < sample.top; ++y) {
                    const auto id = ray[static_cast<std::size_t>(y)];
                    if (!palette.valid(id))
                        throw std::out_of_range("native scene provided an unknown material ID");
                    field.cells[sample_index(x, y, z)] = id;
                    if (id != deep)
                        field.uniformBelow = std::min(field.uniformBelow, y);
                }
                if (sample.plant && x > 0 && x < kHaloSide - 1 && z > 0 && z < kHaloSide - 1) {
                    const auto &plant = *sample.plant;
                    if (plant.root.x != worldX || plant.root.z != worldZ ||
                        !range.contains(plant.root) || plant.name.empty())
                        throw std::logic_error("native scene plant is not rooted on its sample ray");
                    if (roots.size() == maxPlants)
                        throw std::length_error("native scene column exceeds its plant entity budget");
                    roots.push_back(plant);
                }
            }
        filter_packed_plants(roots, snapshot);
        liveRoots = roots;
    };
    const auto tint = [&](const detail::ColumnField &, CellCoord, MaterialId id) {
        return palette[id].color;
    };
    const auto decorate = [&](const detail::ColumnField &f, SectionMesh &mesh, std::size_t budget) {
        if (!liveRoots.empty())
            decorate_packed_section(mesh, liveRoots, [&](CellCoord c, MaterialId id){return tint(f,c,id);}, budget);
    };
    return detail::compile_column(column, height, height, deep, maxPlants, palette, snapshot,
                                  byteLimit, fill, tint, decorate, water_motion() ? this : nullptr,
                                  weather_profile().has_value());
}

BuiltColumn build_column(const WorldDefinition &world, ColumnCoord column, std::size_t byteLimit,
                         const TerrainDeltaSnapshot &snapshot) {
    const auto range = world.bounds();
    if (column.x < range.min.x / kColumnWidth || column.z < range.min.z / kColumnWidth ||
        column.x >= range.max.x / kColumnWidth || column.z >= range.max.z / kColumnWidth)
        throw std::out_of_range("column lies outside Birch World");
    return world.authored_provider()->compile_column(column, byteLimit, snapshot);
}

BuiltColumn build_column(const WorldDefinition &world, ColumnCoord column, std::size_t byteLimit) {
    return build_column(world, column, byteLimit, TerrainDeltaSnapshot{});
}

} // namespace birch
