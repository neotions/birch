#pragma once

#include "birch/math.hpp"
#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace birch {

using MaterialId = std::uint16_t;
using VoxelTextureLayer = std::uint8_t;
inline constexpr VoxelTextureLayer kMaxVoxelTextureLayer = 127;
inline constexpr int kChunkSize = 32;
inline constexpr int kSectionSize = 16;
inline constexpr std::size_t kChunkVolume = 32U * 32U * 32U;

struct Material {
    std::string name;
    Color color;
    bool solid{true};
    bool visible{true};
    bool liquid{false};
    VoxelTextureLayer textureLayer{}; // Visual only. Zero selects the flat material color.
    [[nodiscard]] constexpr bool translucent() const noexcept { return liquid || color.a < 1.F; }
};

// Build before constructing World. World owns a copy and exposes it read-only.
class MaterialRegistry {
  public:
    MaterialRegistry();                // ID 0 is reserved for birch:air.
    MaterialId add(Material material); // Throws on duplicate/invalid definitions.
    const Material &material(MaterialId id) const;
    void set_texture(MaterialId id, VoxelTextureLayer layer);
    const Material &operator[](MaterialId id) const {
        return material(id);
    }
    std::optional<MaterialId> find(std::string_view name) const;
    bool valid(MaterialId id) const noexcept {
        return id < materials_.size();
    }
    std::size_t size() const noexcept {
        return materials_.size();
    }
    static MaterialRegistry defaults();

  private:
    std::vector<Material> materials_;
};

constexpr ChunkCoord chunkOf(CellCoord p) {
    return {floorDiv(p.x, kChunkSize), floorDiv(p.y, kChunkSize), floorDiv(p.z, kChunkSize)};
}
constexpr SectionCoord sectionOf(CellCoord p) {
    return {floorDiv(p.x, kSectionSize), floorDiv(p.y, kSectionSize), floorDiv(p.z, kSectionSize)};
}
constexpr CellCoord localInChunk(CellCoord p) {
    return {floorMod(p.x, kChunkSize), floorMod(p.y, kChunkSize), floorMod(p.z, kChunkSize)};
}

// Uniform chunks allocate no cell array. Mixed chunks contain compact contiguous IDs.
class Chunk {
  public:
    explicit Chunk(MaterialId uniform = 0) : uniform_(uniform) {}
    MaterialId at(int x, int y, int z) const;
    void set(int x, int y, int z, MaterialId material);
    void compact();
    bool uniform() const noexcept {
        return cells_.empty();
    }
    MaterialId uniformMaterial() const noexcept {
        return uniform_;
    }
    std::size_t storageBytes() const noexcept {
        return cells_.size() * sizeof(MaterialId);
    }
    std::uint64_t revision{};

  private:
    static std::size_t index(int x, int y, int z);
    MaterialId uniform_{};
    std::vector<MaterialId> cells_;
};

// Finite supported cell domain, minimum inclusive, maximum exclusive.
// In fully resident authored worlds, absent chunks are known air; optional sparse
// mode reports absent chunks as unloaded. No operation loads neighbors.
struct WorldBounds {
    CellCoord min{-1048576, -1048576, -1048576};
    CellCoord max{1048576, 1048576, 1048576};
    constexpr bool contains(CellCoord p) const noexcept {
        return p.x >= min.x && p.y >= min.y && p.z >= min.z && p.x < max.x && p.y < max.y &&
               p.z < max.z;
    }
};
enum class CellStatus { resident, unloaded, outsideWorld };
struct CellRead {
    CellStatus status{CellStatus::unloaded};
    MaterialId material{};
};
struct Vertex {
    Vec3 position;
    Vec3 normal;
    Color color;
    MaterialId material{};
    std::uint8_t ambientShade{255}; // Visual only; fits existing alignment padding.
};
struct SectionMesh {
    SectionCoord section;
    Vec3 origin;                  // Bounded world-space section origin, meters.
    std::vector<Vertex> vertices; // Section-local positions, meters; CCW outward triangles.
    std::vector<std::uint32_t> indices;
    // Independent solid-boundary triangles prevent visual/collision material mismatch.
    std::vector<Vec3> collisionVertices; // Section-local meters, same origin.
    std::vector<std::uint32_t> collisionIndices;
    std::uint64_t revision{};
    std::size_t faceCount() const noexcept {
        return indices.size() / 6;
    }
};
using MeshMap = std::unordered_map<SectionCoord, SectionMesh, CellHash>;

struct VoxelEdit {
    CellCoord cell;
    MaterialId material{};
    std::optional<MaterialId>
        expected; // Guard against a changed value; checked on committed state.
};
enum class EditError {
    none,
    tooManyCells,
    outsideWorld,
    unknownMaterial,
    guardFailed,
    tooManyChunks,
    tooManySections,
    meshBudget,
    capacity,
    revisionExhausted
};
struct EditResult {
    bool ok{};
    EditError code{EditError::none};
    std::string error;
    std::uint64_t revision{};
    std::size_t changedCells{};
    std::vector<SectionCoord> rebuiltSections;
    explicit operator bool() const noexcept {
        return ok;
    }
};
struct WorldLimits {
    std::size_t maxEditCells{262144};
    std::size_t maxEditChunks{256};
    std::size_t maxRebuiltSections{1024};
    std::size_t maxResidentChunks{4096};
    std::size_t maxTransactionVertices{2000000};
    std::size_t maxResidentVertices{8000000};
    std::size_t maxTransactionCollisionVertices{2000000};
    std::size_t maxResidentCollisionVertices{8000000};
};
struct RayHit {
    CellCoord cell;
    Vec3 point;
    Vec3 normal; // Zero when the origin is already inside a solid cell.
    float distance{};
    MaterialId material{};
};
enum class QueryStatus { complete, missingWorld, invalid };
struct RayQuery {
    QueryStatus status{QueryStatus::complete};
    std::optional<RayHit> hit;
    std::optional<float> firstUnproved{}; // Distance at first missing/outside cell.
    bool outsideWorld{};
};

// Single-owner-thread world. No SDL, Lua, renderer, or physics dependencies.
// Queries never generate/load chunks. All edits validate and build replacement meshes
// before a no-throw commit publishes the new state. Mesh references are invalidated
// by a successful edit; consumers must adopt matching revisions at a tick boundary.
class World {
  public:
    explicit World(MaterialRegistry materials = MaterialRegistry::defaults(),
                   float voxelSize = 1.0F, WorldBounds bounds = {}, WorldLimits limits = {},
                   bool fullyResident = true);
    CellRead read(CellCoord p) const noexcept;
    // Convenience occupancy methods use air for missing/outside cells. Collision users
    // needing a closed loading boundary must inspect read() and fullyResident().
    MaterialId materialAt(CellCoord p) const noexcept;
    bool solid(CellCoord p) const noexcept;
    bool solidAt(Vec3 meters) const noexcept;
    std::optional<CellCoord> cellAt(Vec3 meters) const noexcept;
    // Unguarded edits to unloaded targets explicitly initialize their storage chunk
    // to air before applying the batch; guarded edits require resident old values.
    EditResult edit(std::span<const VoxelEdit> edits);
    EditResult edit(std::initializer_list<VoxelEdit> edits) {
        return edit(std::span<const VoxelEdit>(edits.begin(), edits.size()));
    }
    RayQuery rayQuery(Vec3 origin, Vec3 direction, float maxDistance) const noexcept;
    std::optional<RayHit> raycast(Vec3 origin, Vec3 direction, float maxDistance) const noexcept {
        return rayQuery(origin, direction, maxDistance).hit;
    }
    const MaterialRegistry &materials() const noexcept {
        return materials_;
    }
    const MeshMap &meshes() const noexcept {
        return meshes_;
    }
    const SectionMesh *mesh(SectionCoord section) const noexcept;
    const Chunk *chunk(ChunkCoord key) const noexcept;
    WorldBounds bounds() const noexcept {
        return bounds_;
    }
    bool fullyResident() const noexcept {
        return fullyResident_;
    }
    float voxelSize() const noexcept {
        return voxelSize_;
    }
    std::uint64_t revision() const noexcept {
        return revision_;
    }
    std::size_t chunkCount() const noexcept {
        return chunks_.size();
    }
    std::size_t vertexCount() const noexcept {
        return residentVertices_;
    }
    std::size_t collisionVertexCount() const noexcept {
        return residentCollisionVertices_;
    }

  private:
    using ChunkMap = std::unordered_map<ChunkCoord, std::shared_ptr<const Chunk>, CellHash>;
    MaterialRegistry materials_;
    float voxelSize_;
    WorldBounds bounds_;
    WorldLimits limits_;
    bool fullyResident_;
    ChunkMap chunks_;
    MeshMap meshes_;
    std::uint64_t revision_{};
    std::size_t residentVertices_{};
    std::size_t residentCollisionVertices_{};
};

} // namespace birch
