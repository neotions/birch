#include "birch/entities.hpp"
#include "birch/world.hpp"
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <string>
#include <vector>

namespace {
int checks = 0;
void check(bool condition, const std::string &message) {
    ++checks;
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}
std::size_t faces(const birch::World &world) {
    std::size_t n = 0;
    for (const auto &[key, mesh] : world.meshes()) {
        (void)key;
        n += mesh.faceCount();
    }
    return n;
}
} // namespace
int main() {
    using namespace birch;
    for (const std::int64_t n :
         {-65, -64, -33, -32, -31, -17, -16, -1, 0, 1, 15, 16, 31, 32, 33, 64}) {
        check(floorDiv(n, 32) * 32 + floorMod(n, 32) == n, "negative division round trip");
        check(floorMod(n, 32) >= 0 && floorMod(n, 32) < 32, "positive local coordinate");
    }
    check(floorDiv(std::numeric_limits<std::int64_t>::min(), 32) ==
              std::numeric_limits<std::int64_t>::min() / 32,
          "INT64_MIN division");
    check(chunkOf({-1, -32, -33}) == CellCoord{-1, -1, -2}, "chunk corner addressing");
    check(localInChunk({-1, -32, -33}) == CellCoord{31, 0, 31}, "chunk local corner addressing");
    Chunk chunk(3);
    check(chunk.uniform() && chunk.storageBytes() == 0, "uniform allocation");
    chunk.set(31, 0, 31, 2);
    check(!chunk.uniform() && chunk.storageBytes() == 65536, "dense allocation");
    check(chunk.at(31, 0, 31) == 2 && chunk.at(0, 0, 0) == 3, "dense cells preserve uniform value");
    chunk.set(31, 0, 31, 3);
    chunk.compact();
    check(chunk.uniform(), "dense returns to uniform");
    World world;
    check(world.read({0, 0, 0}).status == CellStatus::resident, "authored sparse absent known air");
    check(world.read({1048576, 0, 0}).status == CellStatus::outsideWorld, "outside bounds status");
    World sparse(MaterialRegistry::defaults(), 1, {}, {}, false);
    check(sparse.read({0, 0, 0}).status == CellStatus::unloaded, "sparse absent unloaded");
    check(sparse.rayQuery({0, 0, 0}, {1, 0, 0}, 1).status == QueryStatus::missingWorld,
          "missing query reports incomplete");
    check(!sparse.edit({{{0, 0, 0}, 1, MaterialId{0}}}), "guard cannot treat unloaded as air");
    check(sparse.edit({{{0, 0, 0}, 0, {}}}).ok &&
              sparse.read({0, 0, 0}).status == CellStatus::resident,
          "explicit sparse air edit initializes resident chunk");
    auto edit = world.edit({{{31, 0, 0}, 1, {}}});
    check(edit.ok && edit.changedCells == 1 && world.revision() == 1, "initial transaction");
    check(faces(world) == 6, "one cube six faces");
    const auto oldRevision = world.mesh({1, 0, 0})->revision;
    edit = world.edit({{{32, 0, 0}, 1, {}}});
    check(edit.ok && faces(world) == 10, "faces hidden across storage boundary");
    check(world.mesh({1, 0, 0})->revision > oldRevision, "neighbor section invalidated");
    check(std::find(edit.rebuiltSections.begin(), edit.rebuiltSections.end(), CellCoord{1, 0, 0}) !=
              edit.rebuiltSections.end(),
          "neighbor included in committed result");
    for (const auto &[key, mesh] : world.meshes()) {
        (void)key;
        for (std::size_t i = 0; i < mesh.indices.size(); i += 3) {
            const auto &a = mesh.vertices[mesh.indices[i]];
            const auto &b = mesh.vertices[mesh.indices[i + 1]];
            const auto &c = mesh.vertices[mesh.indices[i + 2]];
            check(dot(cross(b.position - a.position, c.position - a.position), a.normal) > 0,
                  "triangle outward winding");
        }
    }
    // Section-local multiples of one third round differently across this seam
    // without canonical absolute corners. Both sides must reconstruct one point.
    constexpr float third = 1.0F / 3.0F;
    World fractional(MaterialRegistry::defaults(), third);
    check(fractional.edit({{{111, 0, 0}, 1, {}}, {{112, 0, 0}, 1, {}}}).ok,
          "fractional seam fixture");
    for (const int sx : {6, 7}) {
        const auto *mesh = fractional.mesh({sx, 0, 0});
        check(mesh != nullptr, "both adjacent meshes exist");
        const auto target = Vec3{112.0F * third, third, third};
        check(std::any_of(mesh->vertices.begin(), mesh->vertices.end(),
                          [&](const Vertex &v) {
                              return v.normal == Vec3{0, 1, 0} &&
                                     v.position + mesh->origin == target;
                          }),
              "shared visual corner reconstructs the exact canonical coordinate");
    }
    const auto revision = world.revision();
    edit = world.edit({{{31, 0, 0}, 0, MaterialId{2}}, {{32, 0, 0}, 0, {}}});
    check(!edit.ok && edit.code == EditError::guardFailed && world.revision() == revision &&
              faces(world) == 10,
          "guard rejects whole batch");
    edit = world.edit({{{31, 0, 0}, 0, {}}, {{32, 0, 0}, 65535, {}}});
    check(!edit.ok && world.solid({31, 0, 0}), "invalid material rejects whole batch");
    edit = world.edit({{{-1, -1, -1}, 1, {}}, {{-1, -1, -1}, 2, {}}});
    check(edit.ok && edit.changedCells == 1 && world.materialAt({-1, -1, -1}) == 2,
          "duplicates ordered last write");
    check(world.solidAt({-0.5F, -0.5F, -0.5F}), "negative world position lookup");
    auto ray = world.raycast({29.5F, 0.5F, 0.5F}, {1, 0, 0}, 10);
    check(ray && ray->cell == CellCoord{31, 0, 0} && std::abs(ray->distance - 1.5F) < 1e-5F &&
              ray->normal == Vec3{-1, 0, 0},
          "bounded DDA hit");
    ray = world.raycast({35, 0.5F, 0.5F}, {-3, 0, 0}, 10);
    check(ray && ray->cell == CellCoord{32, 0, 0} && std::abs(ray->distance - 2) < 1e-5F,
          "DDA normalizes direction");
    check(!world.cellAt({std::numeric_limits<float>::quiet_NaN(), 0, 0}), "NaN positions rejected");
    check(world.rayQuery({0, 0, 0}, {0, 0, 0}, 10).status == QueryStatus::invalid,
          "zero ray rejected");
    check(world.rayQuery({0, 0, 0}, {1, 0, 0}, 9000).status == QueryStatus::invalid,
          "unbounded ray rejected");
    edit = world.edit({{{31, 0, 0}, 0, {}}, {{32, 0, 0}, 0, {}}, {{-1, -1, -1}, 0, {}}});
    check(edit.ok && world.meshes().empty() && world.chunkCount() == 0,
          "empty collision/render sections removed");
    WorldLimits limits;
    limits.maxEditCells = 1;
    World bounded(MaterialRegistry::defaults(), 1, {}, limits);
    check(!bounded.edit({{{0, 0, 0}, 1, {}}, {{1, 0, 0}, 1, {}}}), "edit count bound");
    limits.maxEditCells = 100;
    limits.maxTransactionVertices = 4;
    World budget(MaterialRegistry::defaults(), 1, {}, limits);
    check(!budget.edit({{{0, 0, 0}, 1, {}}}) && budget.revision() == 0 && budget.chunkCount() == 0,
          "mesh budget failure leaves old truth");
    // A cube across all eight negative storage neighbors still exposes only its exterior.
    World corner;
    std::vector<VoxelEdit> cornerEdits;
    for (int z = -33; z <= -32; ++z)
        for (int y = -33; y <= -32; ++y)
            for (int x = -33; x <= -32; ++x)
                cornerEdits.push_back({{x, y, z}, 1, {}});
    check(corner.edit(cornerEdits).ok && faces(corner) == 24,
          "eight chunk corner neighbors hide interior faces");
    check(corner.chunkCount() == 8, "corner cube spans eight sparse chunks");
    WorldLimits exactBudget;
    exactBudget.maxResidentVertices = 24;
    World transfer(MaterialRegistry::defaults(), 1, {}, exactBudget);
    check(transfer.edit({{{0, 0, 0}, 1, {}}}).ok, "fill exact mesh budget");
    check(transfer.edit({{{0, 0, 0}, 0, {}}, {{32, 0, 0}, 1, {}}}).ok &&
              transfer.vertexCount() == 24,
          "candidate budget independent of rebuild order");
    WorldLimits sectionLimit;
    sectionLimit.maxRebuiltSections = 1;
    World sectionBounded(MaterialRegistry::defaults(), 1, {}, sectionLimit);
    check(!sectionBounded.edit({{{15, 15, 15}, 1, {}}}) && sectionBounded.revision() == 0,
          "cross-section rebuild budget atomic rejection");
    const auto noOpRevision = corner.revision();
    check(corner.edit({{{-32, -32, -32}, 1, {}}}).ok && corner.revision() == noOpRevision,
          "no-op leaves revisions stable");
    bool rejectedScale = false;
    try {
        World invalid(MaterialRegistry::defaults(), std::numeric_limits<float>::infinity());
    } catch (const std::invalid_argument &) {
        rejectedScale = true;
    }
    check(rejectedScale, "nonfinite voxel scale rejected");
    MaterialRegistry mixedMaterials;
    const auto solidVisible = mixedMaterials.add({"test:stone", {}, true, true});
    const auto decoration = mixedMaterials.add({"test:decoration", {}, false, true});
    const auto invisibleWall = mixedMaterials.add({"test:invisible_wall", {}, true, false});
    World mixed(mixedMaterials);
    check(mixed.edit({{{0, 0, 0}, solidVisible, {}}, {{1, 0, 0}, decoration, {}}}).ok,
          "mixed material edit");
    check(faces(mixed) == 10 && mixed.collisionVertexCount() == 24,
          "non-solid visual neighbor cannot hide collision face");
    check(mixed.edit({{{0, 0, 0}, invisibleWall, {}}, {{1, 0, 0}, 0, {}}}).ok,
          "invisible collider edit");
    check(faces(mixed) == 0 && mixed.collisionVertexCount() == 24 && mixed.solid({0, 0, 0}),
          "invisible solid has collision-only mesh");
    EntityRegistry registry(8);
    auto a = registry.spawn({{-0.1F, 0, 0}, 1});
    auto b = registry.spawn({{0.1F, 0, 0}, 1});
    auto nearby = registry.nearby({0, 0, 0}, 1, 1);
    check(nearby.complete && nearby.entities.size() == 2,
          "nearby crosses negative bucket edge without duplicates");
    check(!registry.nearby({0, 0, 0}, 1, 1, 1).complete, "nearby result cap explicit");
    SphereTrigger trigger({0, 0, 0}, 1, 1, 0.2F);
    auto events = trigger.update(registry);
    check(events.entered.size() == 2, "trigger enters");
    registry.setPosition(a, {1.1F, 0, 0});
    events = trigger.update(registry);
    check(events.exited.empty(), "hysteresis keeps member");
    registry.destroy(b);
    events = trigger.update(registry);
    check(events.exited.size() == 1 && events.exited[0] == b, "despawn exits next phase");
    const auto replacement = registry.spawn({{100, 0, 0}, 1});
    check(replacement.index == b.index && replacement.generation != b.generation &&
              !registry.alive(b),
          "stale generation rejected");
    check(!registry.setPosition(b, {0, 0, 0}), "stale movement rejected");
    registry.setPosition(a, {2, 0, 0});
    events = trigger.update(registry);
    check(events.exited.size() == 1, "trigger exits");
    check(!registry.nearby({0, 0, 0}, std::numeric_limits<float>::infinity()).valid,
          "nonfinite query rejected");
    std::cout << "world tests passed (" << checks << " checks)\n";
}
