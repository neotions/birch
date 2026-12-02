#include "birch/world.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <new>
#include <stdexcept>
#include <unordered_set>

namespace birch {
namespace {
constexpr std::int64_t kCoordinateLimit = 1048576;
constexpr std::array<CellCoord, 6> kDirections{
    {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}}};
// Viewed from outside: counter-clockwise corner order, independent face normals.
constexpr Vec3 kCorners[6][4] = {
    {{1, 0, 0}, {1, 1, 0}, {1, 1, 1}, {1, 0, 1}}, {{0, 0, 1}, {0, 1, 1}, {0, 1, 0}, {0, 0, 0}},
    {{0, 1, 1}, {1, 1, 1}, {1, 1, 0}, {0, 1, 0}}, {{0, 0, 0}, {1, 0, 0}, {1, 0, 1}, {0, 0, 1}},
    {{1, 0, 1}, {1, 1, 1}, {0, 1, 1}, {0, 0, 1}}, {{0, 0, 0}, {0, 1, 0}, {1, 1, 0}, {1, 0, 0}}};
constexpr Vec3 kNormals[6] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
bool validColor(Color c) {
    return std::isfinite(c.r) && std::isfinite(c.g) && std::isfinite(c.b) && std::isfinite(c.a) &&
           c.r >= 0 && c.r <= 1 && c.g >= 0 && c.g <= 1 && c.b >= 0 && c.b <= 1 && c.a >= 0 &&
           c.a <= 1;
}
} // namespace

MaterialRegistry::MaterialRegistry() {
    materials_.push_back({"birch:air", {0, 0, 0, 0}, false, false});
}
MaterialId MaterialRegistry::add(Material material) {
    if (material.name.empty() || material.name.size() > 128 || !validColor(material.color))
        throw std::invalid_argument("invalid material name or color");
    if (find(material.name))
        throw std::invalid_argument("duplicate material name: " + material.name);
    if (materials_.size() > std::numeric_limits<MaterialId>::max())
        throw std::length_error("material registry full");
    const auto id = static_cast<MaterialId>(materials_.size());
    materials_.push_back(std::move(material));
    return id;
}
const Material &MaterialRegistry::material(MaterialId id) const {
    if (!valid(id))
        throw std::out_of_range("unknown material ID");
    return materials_[id];
}
std::optional<MaterialId> MaterialRegistry::find(std::string_view name) const {
    for (std::size_t i = 0; i < materials_.size(); ++i)
        if (materials_[i].name == name)
            return static_cast<MaterialId>(i);
    return std::nullopt;
}
MaterialRegistry MaterialRegistry::defaults() {
    MaterialRegistry r;
    r.add({"birch:stone", {0.30F, 0.35F, 0.39F, 1}, true, true});
    r.add({"birch:grass", {0.35F, 0.58F, 0.39F, 1}, true, true});
    r.add({"birch:clay", {0.76F, 0.45F, 0.29F, 1}, true, true});
    r.add({"birch:chalk", {0.82F, 0.81F, 0.70F, 1}, true, true});
    r.add({"birch:leaf", {0.24F, 0.48F, 0.28F, 1}, true, true});
    return r;
}
std::size_t Chunk::index(int x, int y, int z) {
    if (x < 0 || y < 0 || z < 0 || x >= kChunkSize || y >= kChunkSize || z >= kChunkSize)
        throw std::out_of_range("chunk local coordinate outside [0,32)");
    return static_cast<std::size_t>(x + kChunkSize * (y + kChunkSize * z));
}
MaterialId Chunk::at(int x, int y, int z) const {
    const auto i = index(x, y, z);
    return cells_.empty() ? uniform_ : cells_[i];
}
void Chunk::set(int x, int y, int z, MaterialId material) {
    const auto i = index(x, y, z);
    if (cells_.empty()) {
        if (uniform_ == material)
            return;
        cells_.assign(kChunkVolume, uniform_);
    }
    cells_[i] = material;
}
void Chunk::compact() {
    if (!cells_.empty() &&
        std::all_of(cells_.begin(), cells_.end(), [this](auto v) { return v == cells_[0]; })) {
        uniform_ = cells_[0];
        std::vector<MaterialId>().swap(cells_);
    }
}

World::World(MaterialRegistry materials, float voxelSize, WorldBounds bounds, WorldLimits limits,
             bool fullyResident)
    : materials_(std::move(materials)), voxelSize_(voxelSize), bounds_(bounds), limits_(limits),
      fullyResident_(fullyResident) {
    if (!std::isfinite(voxelSize) || voxelSize < 0.001F || voxelSize > 1024.0F)
        throw std::invalid_argument("voxel size must be finite in [0.001,1024] meters");
    if (bounds.min.x >= bounds.max.x || bounds.min.y >= bounds.max.y ||
        bounds.min.z >= bounds.max.z || bounds.min.x < -kCoordinateLimit ||
        bounds.min.y < -kCoordinateLimit || bounds.min.z < -kCoordinateLimit ||
        bounds.max.x > kCoordinateLimit || bounds.max.y > kCoordinateLimit ||
        bounds.max.z > kCoordinateLimit)
        throw std::invalid_argument("world bounds invalid or outside supported cell range");
    if (!limits_.maxEditCells || !limits_.maxEditChunks || !limits_.maxRebuiltSections ||
        !limits_.maxResidentChunks)
        throw std::invalid_argument("world capacity limits must be positive");
}
CellRead World::read(CellCoord p) const noexcept {
    if (!bounds_.contains(p))
        return {CellStatus::outsideWorld, 0};
    const auto it = chunks_.find(chunkOf(p));
    if (it == chunks_.end())
        return {fullyResident_ ? CellStatus::resident : CellStatus::unloaded, 0};
    const auto l = localInChunk(p);
    return {CellStatus::resident,
            it->second->at(static_cast<int>(l.x), static_cast<int>(l.y), static_cast<int>(l.z))};
}
MaterialId World::materialAt(CellCoord p) const noexcept {
    return read(p).material;
}
bool World::solid(CellCoord p) const noexcept {
    return materials_[materialAt(p)].solid;
}
std::optional<CellCoord> World::cellAt(Vec3 meters) const noexcept {
    if (!finite(meters))
        return std::nullopt;
    const double x = std::floor(static_cast<double>(meters.x) / voxelSize_);
    const double y = std::floor(static_cast<double>(meters.y) / voxelSize_);
    const double z = std::floor(static_cast<double>(meters.z) / voxelSize_);
    if (x < static_cast<double>(bounds_.min.x) || y < static_cast<double>(bounds_.min.y) ||
        z < static_cast<double>(bounds_.min.z) || x >= static_cast<double>(bounds_.max.x) ||
        y >= static_cast<double>(bounds_.max.y) || z >= static_cast<double>(bounds_.max.z))
        return std::nullopt;
    return CellCoord{static_cast<std::int64_t>(x), static_cast<std::int64_t>(y),
                     static_cast<std::int64_t>(z)};
}
bool World::solidAt(Vec3 meters) const noexcept {
    const auto cell = cellAt(meters);
    return cell && solid(*cell);
}
const SectionMesh *World::mesh(SectionCoord s) const noexcept {
    const auto it = meshes_.find(s);
    return it == meshes_.end() ? nullptr : &it->second;
}
const Chunk *World::chunk(ChunkCoord s) const noexcept {
    const auto it = chunks_.find(s);
    return it == chunks_.end() ? nullptr : it->second.get();
}

EditResult World::edit(std::span<const VoxelEdit> edits) {
    auto fail = [this](EditError code, std::string error) {
        return EditResult{false, code, std::move(error), revision_, 0, {}};
    };
    if (edits.size() > limits_.maxEditCells)
        return fail(EditError::tooManyCells, "edit exceeds bounded cell budget");
    if (revision_ == std::numeric_limits<std::uint64_t>::max())
        return fail(EditError::revisionExhausted, "world revision exhausted");
    try {
        // Duplicate cells are ordered last-write-wins; all guards refer to the prior committed
        // state.
        std::unordered_map<CellCoord, MaterialId, CellHash> changes;
        changes.reserve(edits.size());
        for (const auto &edit : edits) {
            if (!bounds_.contains(edit.cell))
                return fail(EditError::outsideWorld, "edit cell outside supported world bounds");
            if (!materials_.valid(edit.material))
                return fail(EditError::unknownMaterial, "edit references unknown material");
            const auto committed = read(edit.cell);
            if (edit.expected &&
                (committed.status != CellStatus::resident || *edit.expected != committed.material))
                return fail(EditError::guardFailed,
                            "edit expected material does not match resident committed state");
            changes[edit.cell] = edit.material;
        }
        std::erase_if(changes, [this](const auto &e) {
            const auto prior = read(e.first);
            return prior.status == CellStatus::resident && prior.material == e.second;
        });
        if (changes.empty())
            return {true, EditError::none, {}, revision_, 0, {}};
        std::unordered_map<ChunkCoord, std::shared_ptr<Chunk>, CellHash> replacements;
        std::unordered_set<SectionCoord, CellHash> affected;
        for (const auto &[cell, material] : changes) {
            const auto key = chunkOf(cell);
            auto [it, inserted] = replacements.try_emplace(key);
            if (inserted) {
                if (replacements.size() > limits_.maxEditChunks)
                    return fail(EditError::tooManyChunks,
                                "edit exceeds bounded storage chunk budget");
                const auto old = chunks_.find(key);
                it->second = old == chunks_.end() ? std::make_shared<Chunk>()
                                                  : std::make_shared<Chunk>(*old->second);
            }
            const auto local = localInChunk(cell);
            it->second->set(static_cast<int>(local.x), static_cast<int>(local.y),
                            static_cast<int>(local.z), material);
            affected.insert(sectionOf(cell));
            // Exposed faces have a one-cell, six-neighbor dependency footprint.
            for (const auto d : kDirections) {
                const CellCoord n{cell.x + d.x, cell.y + d.y, cell.z + d.z};
                if (bounds_.contains(n))
                    affected.insert(sectionOf(n));
            }
            if (affected.size() > limits_.maxRebuiltSections)
                return fail(EditError::tooManySections,
                            "edit exceeds bounded render section budget");
        }
        ChunkMap nextChunks =
            chunks_; // Bounded shallow pointer-map copy, no clone of unchanged storage.
        for (auto &[key, chunk] : replacements) {
            chunk->compact();
            chunk->revision = revision_ + 1;
            // Sparse authored worlds need not retain a uniform-air chunk allocation.
            if (fullyResident_ && chunk->uniform() && chunk->uniformMaterial() == 0)
                nextChunks.erase(key);
            else
                nextChunks[key] = chunk;
        }
        if (nextChunks.size() > limits_.maxResidentChunks)
            return fail(EditError::tooManyChunks, "world resident chunk budget exhausted");
        auto candidateMaterial = [&](CellCoord cell) -> MaterialId {
            if (!bounds_.contains(cell))
                return 0;
            const auto it = nextChunks.find(chunkOf(cell));
            if (it == nextChunks.end())
                return 0;
            const auto l = localInChunk(cell);
            return it->second->at(static_cast<int>(l.x), static_cast<int>(l.y),
                                  static_cast<int>(l.z));
        };
        MeshMap nextMeshes;
        nextMeshes.reserve(meshes_.size() + affected.size());
        std::size_t verticesBuilt = 0, verticesTotal = residentVertices_;
        std::size_t collisionBuilt = 0, collisionTotal = residentCollisionVertices_;
        std::vector<SectionCoord> rebuilt(affected.begin(), affected.end());
        std::sort(rebuilt.begin(), rebuilt.end());
        // Resident budget applies to the complete candidate, not replacement order.
        for (const auto section : rebuilt) {
            if (const auto old = meshes_.find(section); old != meshes_.end()) {
                verticesTotal -= old->second.vertices.size();
                collisionTotal -= old->second.collisionVertices.size();
            }
        }
        for (const auto section : rebuilt) {
            const CellCoord base{section.x * kSectionSize, section.y * kSectionSize,
                                 section.z * kSectionSize};
            SectionMesh mesh;
            mesh.section = section;
            mesh.origin = {static_cast<float>(base.x) * voxelSize_,
                           static_cast<float>(base.y) * voxelSize_,
                           static_cast<float>(base.z) * voxelSize_};
            mesh.revision = revision_ + 1;
            for (int z = 0; z < kSectionSize; ++z)
                for (int y = 0; y < kSectionSize; ++y)
                    for (int x = 0; x < kSectionSize; ++x) {
                        const CellCoord cell{base.x + x, base.y + y, base.z + z};
                        const auto id = candidateMaterial(cell);
                        const auto &material = materials_[id];
                        if (!material.visible && !material.solid)
                            continue;
                        for (std::size_t face = 0; face < 6; ++face) {
                            const auto d = kDirections[face];
                            const auto &neighbor = materials_[candidateMaterial(
                                {cell.x + d.x, cell.y + d.y, cell.z + d.z})];
                            // Visual occlusion and collision solidity have separate dependency
                            // rules.
                            const bool drawFace = material.visible && !neighbor.visible;
                            const bool collideFace = material.solid && !neighbor.solid;
                            if (!drawFace && !collideFace)
                                continue;
                            if (drawFace && (verticesBuilt + 4 > limits_.maxTransactionVertices ||
                                             verticesTotal + 4 > limits_.maxResidentVertices))
                                return fail(EditError::meshBudget,
                                            "edit exceeds bounded visual mesh vertex budget");
                            if (collideFace &&
                                (collisionBuilt + 4 > limits_.maxTransactionCollisionVertices ||
                                 collisionTotal + 4 > limits_.maxResidentCollisionVertices))
                                return fail(EditError::meshBudget,
                                            "edit exceeds bounded collision mesh vertex budget");
                            const auto first = static_cast<std::uint32_t>(mesh.vertices.size());
                            const auto collisionFirst =
                                static_cast<std::uint32_t>(mesh.collisionVertices.size());
                            for (const auto corner : kCorners[face]) {
                                const Vec3 local = Vec3{static_cast<float>(x) + corner.x,
                                                        static_cast<float>(y) + corner.y,
                                                        static_cast<float>(z) + corner.z} *
                                                   voxelSize_;
                                if (drawFace)
                                    mesh.vertices.push_back(
                                        {local, kNormals[face], material.color, id});
                                if (collideFace)
                                    mesh.collisionVertices.push_back(local);
                            }
                            for (const std::uint32_t offset : {0U, 1U, 2U, 0U, 2U, 3U}) {
                                if (drawFace)
                                    mesh.indices.push_back(first + offset);
                                if (collideFace)
                                    mesh.collisionIndices.push_back(collisionFirst + offset);
                            }
                            if (drawFace) {
                                verticesBuilt += 4;
                                verticesTotal += 4;
                            }
                            if (collideFace) {
                                collisionBuilt += 4;
                                collisionTotal += 4;
                            }
                        }
                    }
            if (!mesh.vertices.empty() || !mesh.collisionVertices.empty())
                nextMeshes.emplace(section, std::move(mesh));
        }
        // Allocate every map node before the commit. Unchanged vectors move without allocating.
        for (const auto &[section, old] : meshes_) {
            (void)old;
            if (!affected.contains(section))
                nextMeshes.try_emplace(section);
        }
        EditResult result{true,          EditError::none, {},
                          revision_ + 1, changes.size(),  std::move(rebuilt)};
        for (auto &[section, old] : meshes_)
            if (!affected.contains(section))
                nextMeshes.find(section)->second = std::move(old);
        chunks_.swap(nextChunks);
        meshes_.swap(nextMeshes);
        residentVertices_ = verticesTotal;
        residentCollisionVertices_ = collisionTotal;
        ++revision_;
        return result;
    } catch (const std::bad_alloc &) {
        return fail(EditError::capacity, "allocation failed; committed world unchanged");
    }
}

RayQuery World::rayQuery(Vec3 origin, Vec3 direction, float maxDistance) const noexcept {
    if (!finite(origin) || !finite(direction) || !std::isfinite(maxDistance) || maxDistance < 0 ||
        maxDistance > 8192.0F)
        return {QueryStatus::invalid, {}};
    const auto initial = cellAt(origin);
    const Vec3 dir = normalized(direction);
    if (!initial || lengthSquared(dir) < 0.5F)
        return {QueryStatus::invalid, {}};
    // Work is bounded independently of voxel size or a near-zero component.
    if (static_cast<double>(maxDistance) / voxelSize_ > 32768.0)
        return {QueryStatus::invalid, {}};
    CellCoord cell = *initial;
    const double o[3] = {origin.x, origin.y, origin.z};
    const double d[3] = {dir.x, dir.y, dir.z};
    std::int64_t coordinates[3] = {cell.x, cell.y, cell.z};
    int step[3]{};
    double next[3]{}, delta[3]{};
    for (int a = 0; a < 3; ++a) {
        if (d[a] == 0) {
            next[a] = delta[a] = std::numeric_limits<double>::infinity();
            continue;
        }
        step[a] = d[a] > 0 ? 1 : -1;
        const double boundary =
            static_cast<double>(coordinates[a] + (step[a] > 0 ? 1 : 0)) * voxelSize_;
        next[a] = std::max(0.0, (boundary - o[a]) / d[a]);
        delta[a] = static_cast<double>(voxelSize_) / std::abs(d[a]);
    }
    double distance = 0;
    Vec3 normal{};
    // DDA uses half-open cells; simultaneous face crossings advance all tied axes.
    for (std::size_t iteration = 0; iteration < 100000; ++iteration) {
        const auto sample = read(cell);
        if (sample.status != CellStatus::resident)
            return {QueryStatus::missingWorld, {}};
        if (materials_[sample.material].solid) {
            const float t = static_cast<float>(distance);
            return {QueryStatus::complete,
                    RayHit{cell, origin + dir * t, normal, t, sample.material}};
        }
        const double t = std::min({next[0], next[1], next[2]});
        if (t > maxDistance)
            return {};
        normal = {};
        bool first = true;
        for (int a = 0; a < 3; ++a)
            if (next[a] <= t + 1.0e-10) {
                coordinates[a] += step[a];
                next[a] += delta[a];
                if (first) {
                    if (a == 0)
                        normal.x = static_cast<float>(-step[a]);
                    if (a == 1)
                        normal.y = static_cast<float>(-step[a]);
                    if (a == 2)
                        normal.z = static_cast<float>(-step[a]);
                    first = false;
                }
            }
        cell = {coordinates[0], coordinates[1], coordinates[2]};
        distance = t;
    }
    return {QueryStatus::invalid, {}};
}

} // namespace birch
