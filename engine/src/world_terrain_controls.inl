// Game-side binding: this control requests a guarded edit and observes the
// result. Only the World can publish new voxel data and matching collision.
void WorldPlay::install_terrain_control(const SceneTerrainControl &source) {
    const auto material = definition_.materials().find(source.material);
    if (!material || !definition_.materials()[*material].solid)
        throw std::invalid_argument("Unknown solid material in terrain control");
    const auto handle = entities_.spawn({source.controlFeet});
    terrainControl_.emplace(TerrainControlState{source, handle, *material});
    gameplayRules_.onInteraction([this, handle](const EntityRegistry &, const EntityInteracted &fact,
                                                GameplayRules::Commands &commands) {
        if (fact.target == handle)
            commands.emplace_back([this, actor = fact.actor](EntityRegistry &) { request_terrain_control(actor); });
    });
}

void WorldPlay::request_terrain_control(EntityHandle actor) {
    if (!terrainControl_ || !entities_.alive(actor) || entity_dead(actor)) return;
    auto &control = *terrainControl_;
    if (control.pending) return;
    const auto box = control.source.editBox;
    std::vector<VoxelEdit> batch;
    const MaterialId desired = control.raised ? MaterialId{} : control.material;
    const MaterialId prior = control.raised ? control.material : MaterialId{};
    for (auto z = box.min.z; z < box.max.z; ++z)
        for (auto y = box.min.y; y < box.max.y; ++y)
            for (auto x = box.min.x; x < box.max.x; ++x)
                batch.push_back({{x,y,z}, desired, prior});
    const auto result = terrain_.begin_receipted_terrain_edit(batch);
    control.last = result;
    control.pending = result == TerrainEditStatus::preparing || result == TerrainEditStatus::ready;
    if (control.pending) control.ticket = terrain_.terrain_edit_ticket();
}

void WorldPlay::commit_terrain_control() {
    if (!terrainControl_ || !terrainControl_->pending) return;
    auto &control = *terrainControl_;
    auto result = terrain_.terrain_edit_status(control.ticket);
    if (result == TerrainEditStatus::ready) {
        std::vector<Aabb> occupied;
        capture_terrain_occupancy(occupied);
        result = terrain_.commit_terrain_edit(control.ticket, occupied);
    }
    control.last = result;
    if (result == TerrainEditStatus::preparing || result == TerrainEditStatus::ready) return;
    control.pending = false;
    if (result != TerrainEditStatus::committed) return;
    control.raised = !control.raised; // Confirm only AFTER the atomic adoption.
    reconcile_edited_roots(terrain_.last_terrain_edit_columns());
    refresh_figures();
}

TerrainEditStatus WorldPlay::submit_terrain_edit(std::span<const VoxelEdit> edits,
    std::function<void(TerrainEditStatus)> terminal) {
    if (submittedTerrainEdit_) return TerrainEditStatus::busy;
    if (!terminal) return TerrainEditStatus::invalid;
    const auto result = terrain_.begin_receipted_terrain_edit(edits);
    if (result == TerrainEditStatus::preparing || result == TerrainEditStatus::ready)
        submittedTerrainEdit_.emplace(SubmittedTerrainEdit{terrain_.terrain_edit_ticket(), std::move(terminal)});
    return result;
}

void WorldPlay::advance_submitted_terrain_edit() {
    if (!submittedTerrainEdit_) return;
    const auto ticket = submittedTerrainEdit_->ticket;
    auto result = terrain_.terrain_edit_status(ticket);
    if (result == TerrainEditStatus::ready) {
        std::vector<Aabb> occupied;
        capture_terrain_occupancy(occupied);
        result = terrain_.commit_terrain_edit(ticket, occupied);
    }
    if (result == TerrainEditStatus::preparing || result == TerrainEditStatus::ready) return;
    auto terminal = std::move(submittedTerrainEdit_->terminal);
    submittedTerrainEdit_.reset();
    if (result == TerrainEditStatus::committed) {
        reconcile_edited_roots(terrain_.last_terrain_edit_columns());
        refresh_figures();
    }
    terminal(result);
}

void WorldPlay::capture_terrain_occupancy(std::vector<Aabb> &occupied) const {
    // Sample immediately before the fixed motor step. CharacterVirtual positions
    // and the separately mounted partition are not static terrain cells.
    const auto cfg = world_motor_config();
    occupied.reserve(figures_.size() + actorMotors_.size() + 3);
    occupied.push_back(at_feet(position(), cfg.radius, cfg.standing_height + .02F));
    if (labMotor_) occupied.push_back(at_feet(labMotor_->position(), cfg.radius, cfg.standing_height + .02F));
    for (const auto &[actor, motor] : actorMotors_)
        if (!entity_dead(actor))
            occupied.push_back(at_feet(motor->position(), cfg.radius, motor->height() + .02F));
    if (partition_) {
        // Keep the entire travel envelope clear of authored edits even
        // while the movable panel is raised and its doorway looks empty.
        const auto closed = partition_->placement.closed;
        const auto raisedMin = partition_->placement.raisedMinimum;
        const auto raisedMax = raisedMin + (closed.max - closed.min);
        occupied.push_back({{std::min(closed.min.x, raisedMin.x), std::min(closed.min.y, raisedMin.y),
                             std::min(closed.min.z, raisedMin.z)},
                            {std::max(closed.max.x, raisedMax.x), std::max(closed.max.y, raisedMax.y),
                             std::max(closed.max.z, raisedMax.z)}});
    }
    for (const auto &figure : figures_)
        if (figure.entity && figure.bounds.valid()) occupied.push_back(figure.bounds);
}

void WorldPlay::reconcile_edited_roots(std::span<const ColumnCoord> affected) {
    for (const auto key : affected) {
        auto bucket = wild_.find(key);
        if (bucket == wild_.end()) continue; // Normal residency will add any new bucket.
        const auto next = terrain_.column_plants(key);
        auto &old = bucket->second;
        if (old.size() == next.size() && std::equal(old.begin(), old.end(), next.begin(),
                [](const auto &p, const auto &d) { return p.definition == d; }))
            continue;
        std::map<CellCoord, ScenePlant> wanted;
        for (const auto &p : next) wanted.emplace(p.root, p);
        std::erase_if(old, [&](const WorldPlant &p) {
            auto target = wanted.find(p.definition.root);
            if (target != wanted.end() && target->second == p.definition) {
                wanted.erase(target);
                return false; // Unmodified rooted entities keep their live handle.
            }
            entities_.destroy(p.handle);
            return true;
        });
        for (const auto &[root, d] : wanted)
            old.push_back({d, entities_.spawn({plant_feet(root), kWorldPlantTag})});
        if (old.empty()) wild_.erase(bucket);
    }
}

std::string WorldPlay::terrain_control_hint() const {
    if (!terrainControl_) return {};
    const auto &control = *terrainControl_;
    if (control.pending) return "Preparing terrain";
    std::string hint = control.raised ? "Raised" : "Lowered";
    if (control.last == TerrainEditStatus::occupied) hint += "  |  Occupied";
    else if (control.last != TerrainEditStatus::idle && control.last != TerrainEditStatus::committed)
        hint += "  |  Edit not applied";
    if (!player_dead()) hint += control.raised ? "  |  F / X to lower" : "  |  F / X to raise";
    return hint;
}

