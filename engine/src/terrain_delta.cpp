#include "birch/terrain_delta.hpp"

#include <algorithm>
#include <limits>
#include <map>
#include <set>

namespace birch {
namespace {
using Page = std::vector<TerrainOverride>;

constexpr bool supported_column(ColumnCoord c) noexcept {
    // Offsets of +/-1 from these quotients also fit in int64. Never multiply
    // arbitrary caller-supplied column indices by the column width.
    constexpr auto lo = floorDiv(std::numeric_limits<std::int64_t>::min(), kColumnWidth);
    constexpr auto hi = floorDiv(std::numeric_limits<std::int64_t>::max(), kColumnWidth);
    return c.x >= lo && c.x <= hi && c.z >= lo && c.z <= hi;
}

// For pages in the surrounding 3x3, clip neighbors to just their touching face
// or corner. This also handles negative cells at -1/0 without signed remainder.
bool touches(ColumnCoord build, ColumnCoord owner, CellCoord p) noexcept {
    const auto axis = [](std::int64_t buildAxis, std::int64_t ownerAxis, std::int64_t cell) {
        if (ownerAxis == buildAxis) return true;
        const auto local = floorMod(cell, kColumnWidth);
        return ownerAxis < buildAxis ? local == kColumnWidth - 1 : local == 0;
    };
    return axis(build.x, owner.x, p.x) && axis(build.z, owner.z, p.z);
}

auto by_cell(const TerrainOverride &entry, CellCoord cell) { return entry.cell < cell; }

bool same_edge(const Page *first, const Page *second, ColumnCoord build, ColumnCoord owner) noexcept {
    if (first == second) return true;
    const std::span<const TerrainOverride> a = first ? std::span<const TerrainOverride>{*first}
                                                     : std::span<const TerrainOverride>{};
    const std::span<const TerrainOverride> b = second ? std::span<const TerrainOverride>{*second}
                                                      : std::span<const TerrainOverride>{};
    std::size_t i = 0, j = 0;
    for (;;) {
        while (i < a.size() && !touches(build, owner, a[i].cell)) ++i;
        while (j < b.size() && !touches(build, owner, b[j].cell)) ++j;
        if (i == a.size() || j == b.size()) return i == a.size() && j == b.size();
        if (a[i++] != b[j++]) return false;
    }
}
} // namespace

struct TerrainDeltaSnapshot::Directory {
    std::map<ColumnCoord, std::shared_ptr<const Page>> pages;
    std::size_t cells{};

    const Page *find(ColumnCoord c) const noexcept {
        const auto it = pages.find(c);
        return it == pages.end() ? nullptr : it->second.get();
    }
};

std::size_t TerrainDeltaSnapshot::size() const noexcept {
    return directory_ ? directory_->cells : 0;
}

std::optional<MaterialId> TerrainDeltaSnapshot::override_at(CellCoord cell) const noexcept {
    const auto *page = directory_ ? directory_->find(columnOf(cell)) : nullptr;
    if (!page) return std::nullopt;
    const auto it = std::lower_bound(page->begin(), page->end(), cell, by_cell);
    return it != page->end() && it->cell == cell ? std::optional<MaterialId>{it->material}
                                                 : std::nullopt;
}

std::vector<TerrainOverride> TerrainDeltaSnapshot::halo_overrides(ColumnCoord build) const {
    std::vector<TerrainOverride> result;
    if (!directory_ || !supported_column(build)) return result;
    for (auto z = build.z - 1; z <= build.z + 1; ++z) {
        for (auto x = build.x - 1; x <= build.x + 1; ++x) {
            const ColumnCoord owner{x, z};
            if (const auto *page = directory_->find(owner))
                for (const auto &entry : *page)
                    if (touches(build, owner, entry.cell))
                        result.push_back(entry);
        }
    }
    return result;
}

bool TerrainDeltaSnapshot::same_build_inputs(ColumnCoord build,
                                           const TerrainDeltaSnapshot &other) const noexcept {
    if (directory_ == other.directory_ || !supported_column(build)) return true;
    for (auto z = build.z - 1; z <= build.z + 1; ++z) {
        for (auto x = build.x - 1; x <= build.x + 1; ++x) {
            const ColumnCoord owner{x, z};
            const auto *ours = directory_ ? directory_->find(owner) : nullptr;
            const auto *theirs = other.directory_ ? other.directory_->find(owner) : nullptr;
            if (!same_edge(ours, theirs, build, owner)) return false;
        }
    }
    return true;
}

TerrainDeltaStage stage_terrain_edits(
    const TerrainDeltaSnapshot &prior, WorldBounds bounds, const MaterialRegistry &materials,
    std::span<const VoxelEdit> edits, const TerrainBaseRead &read_base, TerrainDeltaLimits limits) {
    const auto reject = [&](TerrainDeltaError error) {
        return TerrainDeltaStage{error, prior, {}, {}};
    };
    if (edits.size() > limits.max_edit_cells) return reject(TerrainDeltaError::tooManyCells);
    if (bounds.min.x >= bounds.max.x || bounds.min.y >= bounds.max.y || bounds.min.z >= bounds.max.z)
        return reject(TerrainDeltaError::outsideWorld);

    std::vector<VoxelEdit> ordered(edits.begin(), edits.end());
    std::sort(ordered.begin(), ordered.end(),
              [](const auto &a, const auto &b) { return a.cell < b.cell; });
    if (std::adjacent_find(ordered.begin(), ordered.end(),
            [](const auto &a, const auto &b) { return a.cell == b.cell; }) != ordered.end())
        return reject(TerrainDeltaError::duplicateCell);

    const auto minCol = columnOf(bounds.min);
    const auto maxCol = columnOf({bounds.max.x - 1, 0, bounds.max.z - 1});
    struct Replacement {
        CellCoord cell;
        std::optional<MaterialId> value; // null = return to immutable base; 0 = explicit air.
    };
    struct PageUpdate {
        std::vector<Replacement> writes;
        std::size_t added{}, removed{};
    };
    std::map<ColumnCoord, PageUpdate> replacements;
    std::set<ColumnCoord> affected;
    std::vector<VoxelEdit> changes;
    std::size_t added = 0, removed = 0;
    for (const auto &edit : ordered) {
        if (!bounds.contains(edit.cell)) return reject(TerrainDeltaError::outsideWorld);
        if (!materials.valid(edit.material) || (edit.expected && !materials.valid(*edit.expected)))
            return reject(TerrainDeltaError::unknownMaterial);
        const auto base = read_base(edit.cell);
        if (base.status == CellStatus::outsideWorld) return reject(TerrainDeltaError::outsideWorld);
        if (base.status != CellStatus::resident) return reject(TerrainDeltaError::unavailable);
        if (!materials.valid(base.material)) return reject(TerrainDeltaError::unknownMaterial);
        const auto previous = prior.override_at(edit.cell);
        const auto old = previous.value_or(base.material);
        if (edit.expected && *edit.expected != old) return reject(TerrainDeltaError::guardFailed);
        if (edit.material == old) continue;
        const bool back_to_base = edit.material == base.material;
        removed += static_cast<std::size_t>(back_to_base);
        added += static_cast<std::size_t>(!previous && !back_to_base);
        changes.push_back({edit.cell, edit.material, old});
        const auto owner = columnOf(edit.cell);
        auto &update = replacements[owner];
        update.added += static_cast<std::size_t>(!previous && !back_to_base);
        update.removed += static_cast<std::size_t>(back_to_base);
        update.writes.push_back({edit.cell,
            back_to_base ? std::nullopt : std::optional<MaterialId>{edit.material}});
        // Edit at x=63 affects both column 0 and column 1. At a corner, it
        // additionally feeds the diagonal halo. Clip only the build keys; the
        // asset may still have valid procedural neighbors beyond a playable clip.
        const auto lx = floorMod(edit.cell.x, kColumnWidth), lz = floorMod(edit.cell.z, kColumnWidth);
        for (auto z = std::max(minCol.z, owner.z - (lz == 0));
             z <= std::min(maxCol.z, owner.z + (lz == kColumnWidth - 1)); ++z) {
            for (auto x = std::max(minCol.x, owner.x - (lx == 0));
                 x <= std::min(maxCol.x, owner.x + (lx == kColumnWidth - 1)); ++x)
                affected.insert({x, z});
        }
        if (affected.size() > limits.max_affected_columns)
            return reject(TerrainDeltaError::tooManyColumns);
    }
    const auto remaining = prior.size() - removed;
    if (remaining > limits.max_overrides || added > limits.max_overrides - remaining)
        return reject(TerrainDeltaError::capacity);
    if (changes.empty()) return {TerrainDeltaError::none, prior, {}, {}};

    // Copy a bounded directory of references; clone only the touched buckets.
    // The sorted linear merge avoids quadratic middle inserts for dense edits.
    using Directory = TerrainDeltaSnapshot::Directory;
    auto next = prior.directory_ ? std::make_shared<Directory>(*prior.directory_)
                                 : std::make_shared<Directory>();
    for (const auto &[column, update] : replacements) {
        const auto *old_page = next->find(column);
        const std::span<const TerrainOverride> old = old_page ? std::span<const TerrainOverride>{*old_page}
                                                              : std::span<const TerrainOverride>{};
        auto page = std::make_shared<Page>();
        // Do not keep a formerly dense bucket's old capacity after erasures.
        // Otherwise repeated fill-and-erase across many buckets could retain
        // much more memory than the per-mount override count permits.
        page->reserve(old.size() - update.removed + update.added);
        std::size_t i = 0;
        for (const auto &write : update.writes) {
            while (i < old.size() && old[i].cell < write.cell) page->push_back(old[i++]);
            if (i < old.size() && old[i].cell == write.cell) ++i;
            if (write.value) page->push_back({write.cell, *write.value});
        }
        while (i < old.size()) page->push_back(old[i++]);
        if (page->empty())
            next->pages.erase(column);
        else
            next->pages.insert_or_assign(column, std::move(page));
    }
    next->cells = remaining + added;
    TerrainDeltaSnapshot candidate;
    if (next->cells) candidate.directory_ = std::move(next);
    return {TerrainDeltaError::none, std::move(candidate),
            {affected.begin(), affected.end()}, std::move(changes)};
}

} // namespace birch