// Included inside ColumnRuntime::Impl. Every method here runs on its owner thread.
// Workers build immutable candidates. Only commit_edit(), invoked at the pre-motion
// boundary, may replace authoritative data, physics or the published draw buffers.
struct EditProduct {
    ColumnCoord key{};
    std::uint64_t oldTicket{}, ticket{};
    bool hadCollision{}, drawComplete{};
    std::optional<StagedColumn> built;
};
struct EditBatch {
    TerrainDeltaStage candidate;
    std::vector<EditProduct> products;
    std::vector<SectionCoord> dirty;
    std::unique_ptr<TerrainCollisionStage> collision;
    std::size_t sectionCursor{}, preparedShapes{};
    bool receiptRequired{};
};
TerrainDeltaSnapshot terrainHead;
std::optional<EditBatch> edit;
std::uint64_t terrainRevision{};
std::vector<ColumnCoord> lastEditedColumns;
TerrainEditStatus editStatus{TerrainEditStatus::idle};
std::uint64_t editTicket{}; // Current or most recent accepted batch.
TerrainEditStatus editOutcome{TerrainEditStatus::idle}; // Receipt unaffected by failed/no-op starts.

bool blocks_ordinary(ColumnCoord key) const {
    return edit && std::binary_search(edit->candidate.affected_columns.begin(),
                                      edit->candidate.affected_columns.end(), key);
}
std::size_t staged_shape_bytes() const {
    return edit && edit->collision ? edit->collision->staged_bytes() : 0;
}
std::size_t cpu_headroom() const {
    const auto free = config.resident_bytes - stats.resident_bytes;
    return free - std::min(free, staged_shape_bytes());
}
std::size_t edit_slots_held() const {
    return edit ? static_cast<std::size_t>(std::count_if(edit->products.begin(), edit->products.end(),
        [](const EditProduct &p) { return p.built.has_value(); })) : 0U;
}

void cancel_edit(TerrainEditStatus reason) noexcept {
    if (edit) {
        for (auto &p : edit->products) {
            if (p.built && p.built->has_visual) {
                visuals->cancel_terrain_replacement(p.key);
                stats.gpu_bytes -= p.built->result.vertices.size() * sizeof(DrawVertex);
            }
        }
        // Any workers still building this generation are unconditionally joined
        // by our owning pool on destruction or discarded by their unique tickets.
        edit.reset();
        editOutcome = reason;
    }
    editStatus = reason;
}

TerrainEditStatus begin_edit(std::span<const VoxelEdit> edits, bool receiptRequired) {
    if (edit) return TerrainEditStatus::busy;
    if (!observer) return editStatus = TerrainEditStatus::unavailable;
    if (edits.empty()) return editStatus = TerrainEditStatus::invalid;
    if (terrainRevision == std::numeric_limits<std::uint64_t>::max())
        return editStatus = TerrainEditStatus::capacity;
    const TerrainViews base(definition);
    auto next = stage_terrain_edits(terrainHead, bounds, definition.materials(), edits,
        [&base](CellCoord p) { return base.base_cell(p); });
    if (!next) {
        if (next.error == TerrainDeltaError::unavailable) return editStatus = TerrainEditStatus::unavailable;
        if (next.error == TerrainDeltaError::capacity || next.error == TerrainDeltaError::tooManyCells ||
            next.error == TerrainDeltaError::tooManyColumns) return editStatus = TerrainEditStatus::capacity;
        if (next.error == TerrainDeltaError::guardFailed) return editStatus = TerrainEditStatus::stale;
        return editStatus = TerrainEditStatus::invalid;
    }

    // An unchanged batch is a successful no-op but has no asynchronous
    // owner, revision or item-spending receipt.
    if (next.changes.empty()) return editStatus = TerrainEditStatus::committed;

    EditBatch batch;
    batch.receiptRequired = receiptRequired;
    batch.candidate = std::move(next);
    for (const auto &change : batch.candidate.changes) {
        // The existing finite flowing-liquid simulation owns this domain and
        // assumes an immutable bed. Do not silently give it two conflicting truths.
        if (definition.liquid_space(change.cell) != LiquidSpace::blocked ||
            definition.liquid_space({change.cell.x, change.cell.y + 1, change.cell.z}) != LiquidSpace::blocked)
            return editStatus = TerrainEditStatus::unavailable;
        // These are the collision mesher's exact axial face dependencies. A purely
        // cosmetic swap between two solid materials does not change static contact.
        if (definition.materials()[*change.expected].solid == definition.materials()[change.material].solid)
            continue;
        constexpr std::array<CellCoord, 7> offsets{{{}, {-1,0,0}, {1,0,0}, {0,-1,0},
                                                     {0,1,0}, {0,0,-1}, {0,0,1}}};
        for (const auto d : offsets) {
            const CellCoord cell{change.cell.x+d.x, change.cell.y+d.y, change.cell.z+d.z};
            if (bounds.contains(cell)) batch.dirty.push_back(sectionOf(cell));
        }
    }
    std::sort(batch.dirty.begin(), batch.dirty.end());
    batch.dirty.erase(std::unique(batch.dirty.begin(), batch.dirty.end()), batch.dirty.end());
    if (batch.dirty.size() > 128) return editStatus = TerrainEditStatus::capacity;

    for (const auto key : batch.candidate.affected_columns) {
        const auto it = columns.find(key);
        if (it == columns.end()) continue; // Procedural base is exact; unloaded contact remains closed.
        const auto &old = it->second;
        if (old.retiring || (!old.collision_ready && old.next_collider != 0))
            return editStatus = TerrainEditStatus::unavailable;
        if (old.has_visual && !visuals->supports_terrain_replacement())
            return editStatus = TerrainEditStatus::unavailable;
        batch.products.push_back({key, old.publishedTicket, 0, old.collision_ready, false, std::nullopt});
    }
    if (batch.products.size() > config.pending_columns)
        return editStatus = TerrainEditStatus::capacity;
    const auto token = issue_terrain_edit_ticket();
    if (!token) return editStatus = TerrainEditStatus::capacity;
    edit.emplace(std::move(batch));
    editTicket = token;
    return editStatus = TerrainEditStatus::preparing;
}

void dispatch_edit(std::size_t &count) {
    if (!edit) return;
    for (auto &p : edit->products) {
        if (count >= config.pending_columns) break;
        if (p.ticket) continue;
        p.ticket = policy.reserveTicket();
        workers.submit({p.key, p.ticket}, edit->candidate.snapshot, true);
        ++count;
    }
}

void receive_edit(ColumnResult result) {
    if (edit)
        for (auto &p : edit->products) {
            if (p.key != result.request.column || p.ticket != result.request.ticket || p.built) continue;
            if (result.error) {
                // Any allocation/geometry failure is local to this optional edit.
                // The old generation is still playable and drawable.
                try { std::rethrow_exception(result.error); }
                catch (const std::length_error &) { cancel_edit(TerrainEditStatus::capacity); }
                catch (const std::bad_alloc &) { cancel_edit(TerrainEditStatus::capacity); }
                catch (const std::exception &) { cancel_edit(TerrainEditStatus::failed); }
                return;
            }
            stats.sample_ms += result.column.sample_ms;
            stats.mesh_ms += result.column.mesh_ms;
            stats.packing_ms += result.packing_ms;
            stats.build_ms = stats.sample_ms + stats.mesh_ms + stats.packing_ms;
            p.built.emplace(StagedColumn{std::move(result)});
            return;
        }
    ++stats.stale_results;
}

bool old_products_match() const {
    for (const auto &p : edit->products) {
        const auto it = columns.find(p.key);
        if (it == columns.end() || it->second.retiring || it->second.publishedTicket != p.oldTicket ||
            it->second.collision_ready != p.hadCollision) return false;
    }
    return true;
}

static const SectionMesh *find_mesh(const BuiltColumn &col, SectionCoord key) {
    const auto it = std::find_if(col.sections.begin(), col.sections.end(),
        [&](const SectionMesh &s) { return s.section == key && !s.collisionIndices.empty(); });
    return it == col.sections.end() ? nullptr : &*it;
}
bool edit_fits_resident() const {
    std::size_t freed = 0, required = 0;
    for (const auto &p : edit->products) {
        freed += columns.at(p.key).bytes;
        required += p.built->result.column.storage_bytes();
    }
    // Products themselves occupy accounted worker reservations until adoption.
    // Detached Jolt shapes share the resident cap with ALL old live shapes.
    return staged_shape_bytes() <= config.resident_bytes - stats.resident_bytes &&
           required <= cpu_headroom() + freed;
}

void stage_edit(CommitBudget &budget) {
    if (!edit || editStatus == TerrainEditStatus::ready) return;
    if (!old_products_match()) { cancel_edit(TerrainEditStatus::stale); return; }
    if (std::any_of(edit->products.begin(), edit->products.end(),
                    [](const EditProduct &p) { return !p.built; })) return;
    try {
        if (!edit_fits_resident()) { cancel_edit(TerrainEditStatus::capacity); return; }
        for (auto &p : edit->products) {
            if (p.drawComplete) continue;
            if (!budget.has_time()) return;
            if (!upload(*p.built, budget, true)) return;
            p.drawComplete = true;
        }
        if (!edit->collision && !edit->dirty.empty() && !edit->products.empty())
            edit->collision = std::make_unique<TerrainCollisionStage>(physics, cpu_headroom());
        while (edit->sectionCursor < edit->dirty.size() && budget.has_time()) {
            if (!budget.collider_changes) return;
            const SectionCoord key = edit->dirty[edit->sectionCursor++];
            const auto col = columnOf({key.x*kSectionSize, key.y*kSectionSize, key.z*kSectionSize});
            const auto it = std::find_if(edit->products.begin(), edit->products.end(),
                [&](const EditProduct &p) { return p.key == col; });
            if (it == edit->products.end() || !it->hadCollision) continue;
            const auto *replacement = find_mesh(it->built->result.column, key);
            if (!replacement && !find_mesh(columns.at(col).data, key)) continue;
            const bool ok = replacement ? edit->collision->prepare(*replacement)
                                        : edit->collision->remove(key, it->ticket);
            if (!ok) { cancel_edit(TerrainEditStatus::stale); return; }
            ++edit->preparedShapes;
            --budget.collider_changes;
            budget.did_work = true;
            if (!edit_fits_resident()) { cancel_edit(TerrainEditStatus::capacity); return; }
        }
        if (edit->sectionCursor == edit->dirty.size()) editStatus = TerrainEditStatus::ready;
    } catch (const std::bad_alloc &) { cancel_edit(TerrainEditStatus::capacity); }
      catch (const std::length_error &) { cancel_edit(TerrainEditStatus::capacity); }
      catch (const std::exception &) { cancel_edit(TerrainEditStatus::failed); }
}

TerrainEditStatus commit_edit(std::span<const Aabb> protectedShapes, std::uint64_t ticket = 0) {
    // Optional legacy caller has no ownership over a gameplay batch. Do not
    // touch the active edit, receipt, visual or collider on a mismatch.
    if (edit && edit->receiptRequired && ticket != editTicket)
        return TerrainEditStatus::stale;
    if (!edit || editStatus != TerrainEditStatus::ready) return editStatus;
    if (!old_products_match()) { cancel_edit(TerrainEditStatus::stale); return editStatus; }
    if (!edit_fits_resident()) { cancel_edit(TerrainEditStatus::capacity); return editStatus; }
    for (const auto &box : protectedShapes)
        if (!box.valid()) { cancel_edit(TerrainEditStatus::invalid); return editStatus; }
    for (const auto &change : edit->candidate.changes) {
        if (!definition.materials()[change.material].solid || definition.materials()[*change.expected].solid)
            continue;
        const auto cell = change.cell;
        const Vec3 lo{static_cast<float>(cell.x)*kWorldVoxelSize, static_cast<float>(cell.y)*kWorldVoxelSize,
                      static_cast<float>(cell.z)*kWorldVoxelSize};
        const Vec3 hi{static_cast<float>(cell.x+1)*kWorldVoxelSize, static_cast<float>(cell.y+1)*kWorldVoxelSize,
                      static_cast<float>(cell.z+1)*kWorldVoxelSize};
        for (const auto &a : protectedShapes)
            if (lo.x < a.max.x && hi.x > a.min.x && lo.y < a.max.y && hi.y > a.min.y &&
                lo.z < a.max.z && hi.z > a.min.z) {
                cancel_edit(TerrainEditStatus::occupied);
                return editStatus;
            }
    }
    // No yield, draw, gameplay callback or simulation update in this section.
    // adopt validates every old body before the first swap. All allocations,
    // mesh construction, uploads and live gameplay checks are already complete.
    if (edit->preparedShapes) {
        try {
            if (!edit->collision->adopt()) { cancel_edit(TerrainEditStatus::stale); return editStatus; }
        } catch (const std::bad_alloc &) { cancel_edit(TerrainEditStatus::capacity); return editStatus; }
          catch (const std::length_error &) { cancel_edit(TerrainEditStatus::capacity); return editStatus; }
          catch (const std::exception &) { cancel_edit(TerrainEditStatus::failed); return editStatus; }
    }
    for (auto &p : edit->products) {
        auto &old = columns.at(p.key);
        auto &result = p.built->result;
        if (old.has_visual) {
            visuals->publish_terrain_replacement(p.key);
            stats.gpu_bytes -= old.gpu_bytes; // Candidate bytes were counted at begin.
        }
        stats.resident_bytes -= old.bytes;
        old.gpu_bytes = result.vertices.size() * sizeof(DrawVertex);
        old.data = std::move(result.column);
        old.bytes = old.data.storage_bytes();
        old.publishedTicket = p.ticket;
        old.next_collider = p.hadCollision ? old.data.sections.size() : 0;
        stats.resident_bytes += old.bytes;
    }
    update_collider_bytes();
    terrainHead = std::move(edit->candidate.snapshot);
    if (!edit->candidate.changes.empty()) {
        lastEditedColumns = std::move(edit->candidate.affected_columns);
        ++terrainRevision;
        ++plant_revision;
    }
    edit.reset();
    editOutcome = TerrainEditStatus::committed;
    return editStatus = editOutcome;
}
