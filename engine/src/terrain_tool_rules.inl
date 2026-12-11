// Private binding used only by World's game controls. Ordinary terrain recipes
// keep the 0.4.5 API; a transferred item uses an ownership-checked ticket.
namespace {
class BirchTerrainToolWorld final : public TerrainToolWorld {
  public:
    explicit BirchTerrainToolWorld(ColumnRuntime &runtime) : runtime_(runtime) {}
    const void *authority() const noexcept override { return &runtime_; }
    CellRead read(CellCoord c) const noexcept override { return runtime_.read_terrain(c); }
    TerrainToolEdit stage(VoxelEdit edit) override {
        const auto status = runtime_.begin_receipted_terrain_edit(std::span{&edit, 1});
        return {status, status == TerrainEditStatus::preparing ? runtime_.terrain_edit_ticket() : 0};
    }
    TerrainEditStatus status(std::uint64_t ticket) const noexcept override {
        return runtime_.terrain_edit_status(ticket);
    }
    TerrainEditStatus commit(std::uint64_t ticket, std::span<const Aabb> occupied) override {
        return runtime_.commit_terrain_edit(ticket, occupied);
    }
    void cancel(std::uint64_t ticket) noexcept override { runtime_.cancel_terrain_edit(ticket); }
  private:
    ColumnRuntime &runtime_;
};

bool solid_terrain_backing(const ColumnRuntime &terrain, const MaterialRegistry &materials,
                           CellCoord cell) {
    const auto backing = terrain.read_terrain(cell);
    return backing.status == CellStatus::resident && materials[backing.material].solid;
}

Vec3 tool_cell_corner(CellCoord c) {
    return {float(c.x) * kWorldVoxelSize, float(c.y) * kWorldVoxelSize,
            float(c.z) * kWorldVoxelSize};
}
} // namespace

std::optional<TerrainToolView> WorldPlay::equipped_terrain_tool() const noexcept {
    if (!terrainTool_) return std::nullopt;
    const auto &equipped = *terrainTool_;
    const auto &item = content_.items[equipped.definition];
    const auto condition = equipped.tool.attributes().scalar_range(birchItemDurability);
    if (!condition) return {};
    return TerrainToolView{equipped.handle, item.name,
        static_cast<unsigned>(condition->current), static_cast<unsigned>(condition->maximum),
        equipped.tool.carried(), equipped.feedback};
}

bool WorldPlay::equip_terrain_tool(const ItemPickup &item) {
    const auto &definition = content_.items[item.definition].terrainTool;
    if (terrainTool_ || !definition || !definition->durability)
        return false;
    if (std::ranges::any_of(definition->liftsMaterials, [&](const auto &name) {
            const auto id = definition_.materials().find(name);
            return !id || !definition_.materials()[*id].solid;
        }))
        throw std::invalid_argument("Terrain tool requires an authored solid material");
    const auto max = static_cast<std::int32_t>(definition->durability);
    const std::string &attrName = definition->durabilityAttribute.empty()
                                      ? std::string{"birch:durability"}
                                      : definition->durabilityAttribute;
    auto attributes = ItemInstanceAttributes(ItemAttributeSchema::create({
        ItemAttributeSpec::scalar(birchItemDurability, attrName, {0, max, max}, 0, true),
    }));
    // This is a holdable item with a live entity, not a destroyed food pickup
    // or an action-bar flag. Its transform follows the current character.
    terrainTool_.emplace(item.handle, item.definition, std::move(attributes));
    entities_.setPosition(item.handle, position());
    return true;
}

bool WorldPlay::terrain_tool_cell_reachable(CellCoord target, Vec3 witness, float maxDistance) const {
    const auto e = eye();
    const auto toward = witness - e;
    const auto distance = std::sqrt(lengthSquared(toward));
    // The anchor is nudged a few millimetres into the selected cell. Account
    // for that offset rather than reassigning the click to the cell center:
    // the top of a voxel can be visible while its center is occluded.
    if (!std::isfinite(distance) || distance <= .0001F || distance > maxDistance + .015F)
        return false;
    const auto direction = toward * (1.F / distance);
    if (partition_ && intersect(partition_->solid->bounds(), e, direction, distance)) return false;
    const auto route = terrain_.visible_ray(e, direction, distance);
    return route.status == QueryStatus::complete && (!route.hit || route.hit->cell == target);
}

void WorldPlay::request_terrain_tool(TerrainToolRequest request) {
    if (player_dead() || !terrainTool_ || terrainTool_->handle != request.item)
        return;
    auto &active = *terrainTool_;
    if (active.tool.target()) { active.feedback = TerrainToolStatus::busy; return; }
    const auto &rules = *content_.items[active.definition].terrainTool;
    const auto aim = normalized(request.direction);
    const auto hit = terrain_.visible_ray(eye(), aim, rules.reachMetres);
    if (hit.status != QueryStatus::complete || !hit.hit) {
        active.feedback = hit.status == QueryStatus::missingWorld ? TerrainToolStatus::unavailable
                                                                  : TerrainToolStatus::noTarget;
        return;
    }
    const auto &face = *hit.hit;
    if (partition_ && intersect(partition_->solid->bounds(), eye(), aim, face.distance)) {
        active.feedback = TerrainToolStatus::noTarget;
        return;
    }
    auto target = face.cell;
    std::optional<CellCoord> backing;
    if (request.action == TerrainToolAction::place) {
        // The general visibility ray still hits leaves, but a visible
        // non-solid cell is not a surface that can support placement.
        if (lengthSquared(face.normal) < .5F ||
            !solid_terrain_backing(terrain_, definition_.materials(), face.cell)) {
            active.feedback = TerrainToolStatus::noTarget;
            return;
        }
        backing = face.cell;
        // Horizontal/vertical cell normal from Birch's signed exact voxel ray.
        target = {target.x + static_cast<int>(face.normal.x), target.y + static_cast<int>(face.normal.y),
                  target.z + static_cast<int>(face.normal.z)};
    } else {
        const auto &material = definition_.materials()[face.material];
        if (!material.solid || std::ranges::find(rules.liftsMaterials, material.name) == rules.liftsMaterials.end()) {
            active.feedback = TerrainToolStatus::noTarget;
            return;
        }
    }
    const auto lower = tool_cell_corner(target);
    const auto upper = lower + Vec3{kWorldVoxelSize, kWorldVoxelSize, kWorldVoxelSize};
    constexpr float inset = .005F;
    const Vec3 witness{std::clamp(face.point.x, lower.x + inset, upper.x - inset),
                       std::clamp(face.point.y, lower.y + inset, upper.y - inset),
                       std::clamp(face.point.z, lower.z + inset, upper.z - inset)};
    if (!terrain_tool_cell_reachable(target, witness, rules.reachMetres)) {
        active.feedback = TerrainToolStatus::outOfReach;
        return;
    }
    BirchTerrainToolWorld world(terrain_);
    active.feedback = active.tool.start(world, request.action, target);
    if (active.feedback == TerrainToolStatus::preparing) {
        active.pendingWitness = witness;
        active.pendingBacking = backing;
    }
}

void WorldPlay::advance_terrain_tool() {
    if (!terrainTool_ || !terrainTool_->tool.target()) return;
    auto &active = *terrainTool_;
    BirchTerrainToolWorld world(terrain_);
    const auto &rules = *content_.items[active.definition].terrainTool;
    // An observer can cross a streaming boundary before this batch publishes.
    // Do not place using stale backing even when the destination remains loaded.
    const auto eligible = !player_dead() &&
        (!active.pendingBacking ||
         solid_terrain_backing(terrain_, definition_.materials(), *active.pendingBacking)) &&
        terrain_tool_cell_reachable(*active.tool.target(), active.pendingWitness, rules.reachMetres);
    std::vector<Aabb> occupied;
    if (eligible && terrain_.terrain_edit_status() == TerrainEditStatus::ready)
        capture_terrain_occupancy(occupied);
    active.feedback = active.tool.advance(world, eligible, occupied);
    if (!active.tool.target()) active.pendingBacking.reset();
    if (active.feedback == TerrainToolStatus::committed) {
        reconcile_edited_roots(terrain_.last_terrain_edit_columns());
        refresh_figures();
    }
}

