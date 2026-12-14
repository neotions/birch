#include "birch/world_play.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace birch {
namespace {

constexpr auto allEquipmentSlots = (1U << static_cast<unsigned>(EquipmentSlot::count)) - 1U;

struct ActionTiming {
    std::string_view label;
    GrowthTick ticks;
    bool requiresAim;
};

ActionTiming action_timing(const WorldItemDefinition &definition, WorldItemAction action) noexcept {
    if (action == WorldItemAction::secondary && definition.secondaryAction) {
        const auto &alternate = *definition.secondaryAction;
        return {alternate.label.empty() ? definition.name : alternate.label,
                alternate.castTicks, alternate.requiresAim};
    }
    return {definition.castLabel.empty() ? definition.name : definition.castLabel,
            definition.castTicks, definition.requiresAim};
}

bool valid_action(WorldItemAction action) noexcept {
    return action == WorldItemAction::primary || action == WorldItemAction::secondary;
}

} // namespace

bool WorldPlay::use_ability(AbilityRequest request) {
    const auto actor = request.actor;
    if (!ready() || mounted_on(actor) || entity_health(actor).value_or(0.F) <= 0.F || entity_dead(actor) ||
        (actor == player_ ? playerTransferredOut_ : !gameActors_.contains(actor)) ||
        tick_ == std::numeric_limits<GrowthTick>::max())
        return false;
    return entities_.commitAbility(actor, request.id, tick_ + 1);
}

bool WorldPlay::set_actor_maximum_health(EntityHandle actor, float maximum) {
    if (actor == player_)
        return set_player_maximum_health(maximum);
    return gameActors_.contains(actor) && !entity_dead(actor) && entities_.setHealthMaximum(actor, maximum);
}


bool WorldPlay::register_world_item(WorldItemDefinition definition) {
    if (definition.id.empty() || definition.name.empty() || !definition.schema ||
        !definition.action || !finite(definition.heldOriginOffset) ||
        !finite(definition.pickupHalf) || definition.pickupHalf.x <= 0.F ||
        definition.pickupHalf.y <= 0.F || definition.pickupHalf.z <= 0.F ||
        (definition.light && !definition.emitter) ||
        (definition.releasePrimary && definition.repeatPrimary) ||
        !definition.stackLimit ||
        (definition.stackLimit > 1 && (definition.equipmentSlots || definition.emitter ||
                                       definition.tick || definition.stow || !definition.schema->entries().empty())) ||
        (definition.equipmentSlots & ~allEquipmentSlots) != 0U)
        return false;
    auto id = definition.id;
    return worldItemDefinitions_.try_emplace(std::move(id), std::move(definition)).second;
}

std::optional<EntityHandle> WorldPlay::spawn_world_item(std::string_view id, Vec3 position) {
    const auto definition = worldItemDefinitions_.find(id);
    return definition != worldItemDefinitions_.end() && definition->second.stackLimit == 1
        ? create_world_item(definition->second, position) : std::nullopt;
}

std::optional<EntityHandle> WorldPlay::create_world_item(const WorldItemDefinition &definition, Vec3 position) {
    if (!finite(position) || std::abs(position.x) > 100000.F || std::abs(position.y) > 100000.F ||
        std::abs(position.z) > 100000.F)
        return {};
    const auto bounds = definition_.bounds();
    const auto inside = [](float coordinate, std::int64_t lo, std::int64_t hi) {
        return coordinate >= static_cast<float>(lo) * kWorldVoxelSize &&
               coordinate < static_cast<float>(hi) * kWorldVoxelSize;
    };
    if (!inside(position.x, bounds.min.x, bounds.max.x) ||
        !inside(position.y, bounds.min.y, bounds.max.y) ||
        !inside(position.z, bounds.min.z, bounds.max.z))
        return {};
    const auto handle = entities_.spawn({position});
    try {
        auto &item = worldItems_.try_emplace(handle, definition).first->second;
        if (definition.emitter && !lightEmitters_.attach(handle, projected_item_light(item))) {
            worldItems_.erase(handle);
            entities_.destroy(handle);
            return {};
        }
    } catch (...) {
        worldItems_.erase(handle);
        (void)lightEmitters_.remove(handle);
        entities_.destroy(handle);
        throw;
    }
    return handle;
}

std::optional<EntityHandle> WorldPlay::grant_world_item(std::string_view id) {
    return grant_world_item(player_, id);
}

std::optional<EntityHandle> WorldPlay::grant_world_item(EntityHandle actor, std::string_view id) {
    if (const auto definition = worldItemDefinitions_.find(id);
        definition != worldItemDefinitions_.end() && definition->second.stackLimit > 1) {
        const std::array change{ItemStackChange{id, 1}};
        return change_world_item_stacks(actor, change)
            ? std::optional{world_item_request(actor, id)->item} : std::nullopt;
    }
    const auto *entity = entities_.get(actor);
    if (!ready() || !entity || entity_dead(actor) ||
        (actor == player_ ? playerTransferredOut_ : !gameActors_.contains(actor)) ||
        (entities_.free_.empty() && entities_.slots_.size() >= entities_.capacity_))
        return {};
    const auto handle = spawn_world_item(id, entity->position);
    if (handle) {
        auto &item = worldItems_.at(*handle);
        item.owner = actor;
        sync_world_item_light(*handle, item);
    }
    return handle;
}

std::string_view WorldPlay::world_item_id(EntityHandle handle) const noexcept {
    const auto item = worldItems_.find(handle);
    return item != worldItems_.end() && entities_.alive(handle) ? item->second.definition.id : std::string_view{};
}

std::vector<OwnedWorldItem> WorldPlay::owned_world_items(EntityHandle actor) const {
    std::vector<OwnedWorldItem> result;
    if (!entities_.alive(actor))
        return result;
    for (const auto &[handle, item] : worldItems_)
        if (item.owner == actor && entities_.alive(handle))
            result.push_back({handle, item.definition.id, item.quantity});
    return result;
}

std::vector<OwnedWorldItem> WorldPlay::owned_world_items() const {
    return owned_world_items(player_);
}

unsigned WorldPlay::world_item_stack(EntityHandle actor, std::string_view id) const noexcept {
    const auto definition = worldItemDefinitions_.find(id);
    if (definition == worldItemDefinitions_.end() || definition->second.stackLimit == 1)
        return 0;
    const auto stack = world_item_request(actor, id);
    return stack ? worldItems_.find(stack->item)->second.quantity : 0U;
}

bool WorldPlay::change_world_item_stacks(EntityHandle actor, std::span<const ItemStackChange> changes) {
    const auto *entity = entities_.get(actor);
    if (!ready() || !entity || entity_dead(actor) ||
        (actor == player_ ? playerTransferredOut_ : !gameActors_.contains(actor)) ||
        changes.empty() || changes.size() > 8)
        return false;
    const auto position = entity->position;
    struct Change {
        const WorldItemDefinition *definition{};
        std::optional<EntityHandle> handle;
        std::uint8_t quantity{};
        bool created{};
    };
    std::array<Change, 8> plan{};
    auto pending = std::span{plan}.first(changes.size());
    std::size_t slots{};
    for (std::size_t i = 0; i < changes.size(); ++i) {
        const auto [id, delta] = changes[i];
        const auto definition = worldItemDefinitions_.find(id);
        if (!delta || definition == worldItemDefinitions_.end() || definition->second.stackLimit <= 1 ||
            std::ranges::find(pending.first(i), &definition->second, &Change::definition) != pending.first(i).end())
            return false;
        const auto current = world_item_request(actor, id);
        const int quantity = current ? worldItems_.at(current->item).quantity : 0;
        if (delta < -quantity || delta > definition->second.stackLimit - quantity)
            return false;
        pending[i] = {&definition->second, current ? std::optional{current->item} : std::nullopt,
                      static_cast<std::uint8_t>(quantity + delta), false};
        if (!current)
            ++slots;
    }
    if (slots > entities_.capacity_ - entities_.slots_.size() + entities_.free_.size())
        return false;
    const auto rollback = [&] {
        for (const auto &entry : pending)
            if (entry.created)
                (void)destroy_world_item(*entry.handle);
    };
    try {
        for (auto &entry : pending) {
            if (entry.handle)
                continue;
            entry.handle = create_world_item(*entry.definition, position);
            if (!entry.handle) {
                rollback();
                return false;
            }
            entry.created = true;
        }
    } catch (...) {
        rollback();
        throw;
    }
    // Every required entity exists. Commit without invoking item actions.
    for (const auto &entry : pending) {
        if (!entry.quantity) {
            (void)destroy_world_item(*entry.handle);
            continue;
        }
        auto &item = worldItems_.at(*entry.handle);
        item.quantity = entry.quantity;
        item.owner = actor;
    }
    return true;
}

bool WorldPlay::transfer_world_item_stack(EntityHandle from, EntityHandle to,
                                          std::string_view id, unsigned quantity) {
    if (from == to || !quantity || quantity > world_item_stack(from, id))
        return false;
    const auto source = world_item_request(from, id)->item;
    const std::array grant{ItemStackChange{id, static_cast<int>(quantity)}};
    if (!change_world_item_stacks(to, grant))
        return false;
    auto &item = worldItems_.at(source);
    item.quantity -= static_cast<std::uint8_t>(quantity);
    if (!item.quantity)
        (void)destroy_world_item(source);
    return true;
}

std::vector<WorldItemPickupView> WorldPlay::world_item_pickups() const {
    std::vector<WorldItemPickupView> result;
    for (const auto &[handle, item] : worldItems_) {
        if (item.owner)
            continue;
        if (const auto *entity = entities_.get(handle))
            result.push_back({handle, item.definition.id, entity->position});
    }
    return result;
}

std::optional<EntityHandle> WorldPlay::world_item_owner(EntityHandle handle) const noexcept {
    const auto found = worldItems_.find(handle);
    if (found == worldItems_.end() || !entities_.alive(handle))
        return std::nullopt;
    return found->second.owner;
}

bool WorldPlay::destroy_world_item(EntityHandle handle) {
    const auto item = worldItems_.find(handle);
    if (item == worldItems_.end())
        return false;
    if (item->second.owner)
        if (auto *control = item_control(*item->second.owner)) {
            for (auto &slot : control->equipment)
                if (slot == handle)
                    slot.reset();
            if (control->cast && control->cast->request.item == handle)
                control->cast.reset();
        }
    worldItemOverrides_.erase(handle);
    (void)lightEmitters_.remove(handle);
    worldItems_.erase(item);
    std::erase_if(figures_, [handle](const auto &figure) { return figure.entity == handle; });
    return entities_.destroy(handle);
}

void WorldPlay::clear_actor_world_items(EntityHandle actor) {
    for (auto it = worldItems_.begin(); it != worldItems_.end();) {
        const auto item = it++;
        if (item->second.owner == actor)
            (void)destroy_world_item(item->first);
    }
    actorItemControls_.erase(actor);
}

std::optional<std::uint64_t> WorldPlay::override_world_item(EntityHandle handle, ItemAttributeId attribute,
                                                           ItemAttributeValue value, GrowthTick duration,
                                                           int priority) {
    const auto item = worldItems_.find(handle);
    if (item == worldItems_.end() || !entities_.alive(handle))
        return {};
    (void)item->second.values.advance(tick_);
    // Insert before committing the override so a failed allocation cannot
    // leave a live override without its expiry job.
    const auto [at, inserted] = worldItemOverrides_.insert(handle);
    const auto token = item->second.values.add_override(attribute, value, tick_, duration, priority);
    if (!token && inserted)
        worldItemOverrides_.erase(at);
    if (token)
        sync_world_item_light(handle, item->second);
    return token;
}

const ItemInstanceAttributes *WorldPlay::world_item_attributes(EntityHandle handle) const noexcept {
    if (terrainTool_ && terrainTool_->handle == handle && entities_.alive(handle))
        return &terrainTool_->tool.attributes();
    const auto item = worldItems_.find(handle);
    return item != worldItems_.end() && entities_.alive(handle) ? &item->second.values : nullptr;
}

std::optional<ItemUseRequest> WorldPlay::world_item_request(std::string_view id) const noexcept {
    return world_item_request(player_, id);
}

std::optional<ItemUseRequest> WorldPlay::world_item_request(EntityHandle actor, std::string_view id) const noexcept {
    if (!entities_.alive(actor) || entity_dead(actor) || (actor == player_ && playerTransferredOut_))
        return {};
    for (const auto &[handle, item] : worldItems_)
        if (item.definition.id == id && item.owner == actor && entities_.alive(handle))
            return ItemUseRequest{handle};
    return {};
}

bool WorldPlay::world_item_releases_primary(EntityHandle handle) const noexcept {
    const auto found = worldItems_.find(handle);
    return found != worldItems_.end() && found->second.definition.releasePrimary && owns_world_item(handle);
}

void WorldPlay::cancel_item_release() noexcept {
    cancel_item_release(player_);
}

void WorldPlay::cancel_item_release(EntityHandle actor) noexcept {
    if (auto *control = item_control(actor); control && control->cast && control->cast->timing.awaiting_release)
        control->cast.reset();
}

void WorldPlay::cancel_item_cast(EntityHandle actor) noexcept {
    if (auto *control = item_control(actor))
        control->cast.reset();
}

bool WorldPlay::world_item_repeats_primary(EntityHandle handle) const noexcept {
    const auto found = worldItems_.find(handle);
    return found != worldItems_.end() && found->second.definition.repeatPrimary &&
           found->second.owner == player_ && entities_.alive(handle) && !player_dead();
}

bool WorldPlay::owns_world_item(EntityHandle actor, EntityHandle handle) const noexcept {
    const auto found = worldItems_.find(handle);
    return found != worldItems_.end() && found->second.owner == actor &&
           entities_.alive(actor) && entities_.alive(handle);
}

bool WorldPlay::owns_world_item(EntityHandle handle) const noexcept {
    return owns_world_item(player_, handle);
}

bool WorldPlay::world_item_pickup(EntityHandle handle) const noexcept {
    const auto item = worldItems_.find(handle);
    return item != worldItems_.end() && !item->second.owner && entities_.alive(handle);
}

WorldItemPickupStatus WorldPlay::take_world_item(EntityHandle actor, EntityHandle handle, float maxReach) {
    if (!ready())
        return WorldItemPickupStatus::world_not_ready;
    if (!std::isfinite(maxReach) || maxReach < 0.F)
        return WorldItemPickupStatus::out_of_range;
    const auto *actorEntity = entities_.get(actor);
    if (!actorEntity)
        return WorldItemPickupStatus::actor_invalid;
    if (entity_dead(actor) || (actor == player_ && playerTransferredOut_))
        return WorldItemPickupStatus::actor_dead;
    const auto found = worldItems_.find(handle);
    const auto *targetEntity = found != worldItems_.end() ? entities_.get(handle) : nullptr;
    if (!targetEntity)
        return WorldItemPickupStatus::target_missing;
    auto &item = found->second;
    if (item.owner)
        return WorldItemPickupStatus::already_owned;
    const auto p = targetEntity->position;
    const CellCoord cell{static_cast<std::int64_t>(std::floor(p.x / kWorldVoxelSize)),
                         static_cast<std::int64_t>(std::floor(p.y / kWorldVoxelSize)),
                         static_cast<std::int64_t>(std::floor(p.z / kWorldVoxelSize))};
    if (!terrain_.resident(columnOf(cell)))
        return WorldItemPickupStatus::unloaded_target;
    const auto actorEye = actor_eye(actor);
    if (!actorEye)
        return WorldItemPickupStatus::actor_invalid;
    const auto half = item.definition.pickupHalf;
    const Vec3 clamped{std::clamp(actorEye->x, p.x - half.x, p.x + half.x),
                       std::clamp(actorEye->y, p.y - half.y, p.y + half.y),
                       std::clamp(actorEye->z, p.z - half.z, p.z + half.z)};
    // Small epsilon preserves exact parity with single-player ray intersection against the same bounds.
    const float limit = maxReach + 1.e-3F;
    if (lengthSquared(*actorEye - clamped) > limit * limit)
        return WorldItemPickupStatus::out_of_range;
    item.owner = actor;
    entities_.setPosition(handle, actorEntity->position);
    entities_.recordWorldItemPickedUp(actor, handle);
    sync_world_item_light(handle, item);
    std::erase_if(figures_, [handle](const auto &figure) { return figure.entity == handle; });
    return WorldItemPickupStatus::committed;
}

bool WorldPlay::take_world_item(EntityHandle handle) {
    return take_world_item(player_, handle) == WorldItemPickupStatus::committed;
}

std::optional<EntityHandle> WorldPlay::equipped_world_item(EquipmentSlot slot) const noexcept {
    return equipped_world_item(player_, slot);
}

const WorldPlay::ItemControl *WorldPlay::item_control(EntityHandle actor) const noexcept {
    if (actor == player_)
        return &playerItemControl_;
    const auto at = actorItemControls_.find(actor);
    return at == actorItemControls_.end() ? nullptr : &at->second;
}

WorldPlay::ItemControl *WorldPlay::item_control(EntityHandle actor) noexcept {
    return const_cast<ItemControl *>(std::as_const(*this).item_control(actor));
}

std::optional<EntityHandle> WorldPlay::equipped_world_item(EntityHandle actor, EquipmentSlot slot) const noexcept {
    const auto *control = item_control(actor);
    if (!control || !equipment_slot_bit(slot) || entity_dead(actor))
        return {};
    const auto handle = control->equipment[static_cast<std::size_t>(slot)];
    return handle && owns_world_item(actor, *handle) ? handle : std::nullopt;
}

bool WorldPlay::set_equipped_world_item(EquipmentSlot slot, std::optional<EntityHandle> handle) {
    return set_equipped_world_item(player_, slot, handle);
}

bool WorldPlay::set_equipped_world_item(EntityHandle actor, EquipmentSlot slot, std::optional<EntityHandle> handle) {
    const auto bit = equipment_slot_bit(slot);
    if (!bit || (actor != player_ && !gameActors_.contains(actor)))
        return false;
    auto *control = item_control(actor);
    const auto index = static_cast<std::size_t>(slot);
    if (handle) {
        const auto item = worldItems_.find(*handle);
        if (item == worldItems_.end() || !owns_world_item(actor, *handle) || entity_dead(actor) ||
            (actor == player_ && playerTransferredOut_) ||
            (item->second.definition.equipmentSlots & bit) == 0)
            return false;
        // The caller must explicitly stow before moving an instance between
        // slots. A failed request never changes equipment or a live cast.
        if (control && handle != control->equipment[index] &&
            std::ranges::find(control->equipment, handle) != control->equipment.end())
            return false;
        if (!control)
            control = &actorItemControls_.try_emplace(actor).first->second;
    }
    if (!control)
        return true;
    auto &current = control->equipment[index];
    if (handle == current)
        return true;
    if (control->cast && control->cast->request.slot == slot)
        control->cast.reset();
    const auto old = std::exchange(current, handle);
    if (old)
        if (auto at = worldItems_.find(*old); at != worldItems_.end()) {
            if (at->second.definition.stow)
                at->second.definition.stow(at->second.values);
            sync_world_item_light(*old, at->second);
        }
    if (handle)
        sync_world_item_light(*handle, worldItems_.at(*handle));
    return true;
}

std::optional<ItemCastSnapshot> WorldPlay::item_cast() const noexcept {
    return item_cast(player_);
}

std::optional<ItemCastSnapshot> WorldPlay::item_cast(EntityHandle actor) const noexcept {
    const auto *control = item_control(actor);
    return control && control->cast &&
            control->cast->request.item == equipped_world_item(actor, control->cast->request.slot)
        ? std::optional{control->cast->timing} : std::nullopt;
}

void WorldPlay::advance_item_cast() {
    advance_item_cast(player_, playerItemControl_);
    for (auto &[actor, control] : actorItemControls_)
        advance_item_cast(actor, control);
}

void WorldPlay::advance_item_cast(EntityHandle actor, ItemControl &control) {
    auto &pending = control.cast;
    if (!pending)
        return;
    if (pending->request.item != equipped_world_item(actor, pending->request.slot) || mounted_on(actor)) {
        pending.reset();
        return;
    }
    if (!pending->timing.awaiting_release && tick_ >= pending->timing.completes) {
        const auto request = pending->request;
        pending.reset();
        (void)commit_world_item(actor, request);
    }
}

bool WorldPlay::use_world_item(EntityHandle actor, ItemUseRequest request) {
    auto *control = item_control(actor);
    if (!ready() || !control || mounted_on(actor) ||
        (actor == player_ && playerTransferredOut_) || entity_dead(actor))
        return false;
    auto &pending = control->cast;
    if (request.phase == ItemInputPhase::release) {
        if (!pending || !pending->timing.awaiting_release ||
            pending->request.item != request.item ||
            pending->request.slot != request.slot ||
            request.action != WorldItemAction::primary)
            return false;
        const auto ready = tick_ >= pending->timing.completes;
        pending.reset();
        // A release uses the current aim, not the aim at the start of the draw.
        if (ready)
            (void)commit_world_item(actor, request);
        return true;
    }
    if (pending || !valid_action(request.action) ||
        request.item != equipped_world_item(actor, request.slot))
        return false;
    const auto &item = worldItems_.at(request.item);
    const auto timing = action_timing(item.definition, request.action);
    const bool waitForRelease = item.definition.releasePrimary && request.action == WorldItemAction::primary;
    if (waitForRelease && request.phase != ItemInputPhase::press)
        return false;
    if (!waitForRelease && timing.ticks == 0)
        return commit_world_item(actor, request);
    if (request.aim ? normalized(*request.aim) == Vec3{} : timing.requiresAim)
        return false;
    if (timing.ticks > std::numeric_limits<GrowthTick>::max() - tick_)
        return false;
    // Probe the rule on a disposable copy; no resource or cooldown is
    // committed until the cast completes. Recheck at commit.
    auto staged = item.values;
    (void)staged.advance(tick_);
    if (!item.definition.action(staged, request.action))
        return false;
    pending = PendingItemCast{{request.item, tick_, tick_ + timing.ticks,
        timing.label, waitForRelease, request.action, request.slot}, request};
    return true;
}

bool WorldPlay::commit_world_item(EntityHandle actor, ItemUseRequest request) {
    if (!valid_action(request.action) || request.item != equipped_world_item(actor, request.slot))
        return false;
    const auto origin = actor_eye(actor);
    if (!origin)
        return false;
    auto &item = worldItems_.at(request.item);
    std::optional<ItemAim> aim;
    if (request.aim) {
        const auto direction = normalized(*request.aim);
        if (direction == Vec3{})
            return false;
        aim = ItemAim{*origin, direction};
    } else if (action_timing(item.definition, request.action).requiresAim) {
        return false;
    }
    auto staged = item.values;
    (void)staged.advance(tick_);
    if (!item.definition.action(staged, request.action))
        return false;
    if (staged.has_overrides())
        worldItemOverrides_.insert(request.item);
    item.values = std::move(staged);
    sync_world_item_light(request.item, item);
    entities_.recordItemUsed(actor, request.item, item.definition.id, request.action, aim);
    if (sound_ && request.action == WorldItemAction::primary)
        sound_->item_action(tick_, *origin, item.definition.primaryUseSound);
    return true;
}

void WorldPlay::expire_world_item_overrides() {
    for (auto it = worldItemOverrides_.begin(); it != worldItemOverrides_.end();) {
        const auto handle = *it;
        auto &item = worldItems_.at(handle);
        if (const auto next = item.values.next_override_transition(); next && *next > tick_) {
            ++it;
            continue;
        }
        (void)item.values.advance(tick_);
        sync_world_item_light(handle, item);
        if (!item.values.has_overrides())
            it = worldItemOverrides_.erase(it);
        else
            ++it;
    }
}

void WorldPlay::advance_equipped_world_items() {
    advance_equipped_world_items(player_, playerItemControl_);
    for (auto &[actor, control] : actorItemControls_)
        advance_equipped_world_items(actor, control);
}

void WorldPlay::advance_equipped_world_items(EntityHandle actor, ItemControl &control) {
    for (std::size_t index = 0; index < control.equipment.size(); ++index) {
        if (!control.equipment[index])
            continue;
        const auto slot = static_cast<EquipmentSlot>(index);
        const auto handle = equipped_world_item(actor, slot);
        if (!handle) {
            // The raw slot can outlive an externally retired entity until
            // this tick, but read and activation paths reject it immediately.
            (void)set_equipped_world_item(actor, slot, {});
            continue;
        }
        auto &item = worldItems_.at(*handle);
        if (item.definition.tick) {
            (void)item.values.advance(tick_);
            if (const auto exhausted = item.definition.tick(item.values, item.drain))
                entities_.recordItemResourceDepleted(actor, *handle, *exhausted);
            sync_world_item_light(*handle, item);
        }
    }
}

SpotEmitter WorldPlay::projected_item_light(const LiveWorldItem &item) const noexcept {
    auto emitter = *item.definition.emitter;
    if (item.definition.light)
        emitter = item.definition.light(item.values, emitter);
    return emitter;
}

void WorldPlay::sync_world_item_light(EntityHandle handle, const LiveWorldItem &item) {
    if (!item.definition.emitter)
        return;
    auto emitter = projected_item_light(item);
    if (item.owner) {
        const auto *control = item_control(*item.owner);
        if (!control || std::ranges::find(control->equipment, std::optional{handle}) == control->equipment.end())
            emitter.enabled = false;
    }
    if (!lightEmitters_.update(handle, emitter))
        (void)lightEmitters_.set_enabled(handle, false);
}

std::optional<SpotLight> WorldPlay::world_spotlight(Vec3 eye, Vec3 forward,
    std::optional<LightAttachmentPose> presentation) const noexcept {
    std::array<LightAttachmentPose, equipmentSlotCount> poses{};
    std::size_t count = 0;
    for (std::size_t index = 0; index < playerItemControl_.equipment.size(); ++index) {
        const auto handle = playerItemControl_.equipment[index];
        if (!handle)
            continue;
        const auto item = worldItems_.find(*handle);
        if (item == worldItems_.end() || !item->second.definition.emitter)
            continue;
        if (equipped_world_item(static_cast<EquipmentSlot>(index)) != handle)
            poses[count++] = LightAttachmentPose{*handle, eye, forward, {0.F, 1.F, 0.F}, 0.F};
        else if (presentation && presentation->owner == *handle)
            poses[count++] = *presentation;
        else
            poses[count++] = LightAttachmentPose{*handle,
                eye + item->second.definition.heldOriginOffset, forward};
    }
    return lightEmitters_.select(std::span{poses}.first(count));
}

void WorldPlay::append_world_item_figures() {
    for (const auto &[handle, item] : worldItems_)
        if (!item.owner)
            if (const auto *entity = entities_.get(handle)) {
                const auto p = entity->position;
                const auto half = item.definition.pickupHalf;
                const CellCoord cell{static_cast<std::int64_t>(std::floor(p.x / kWorldVoxelSize)),
                                     static_cast<std::int64_t>(std::floor(p.y / kWorldVoxelSize)),
                                     static_cast<std::int64_t>(std::floor(p.z / kWorldVoxelSize))};
                if (terrain_.resident(columnOf(cell)))
                    figures_.push_back({{p - half, p + half}, item.definition.pickupColor, item.definition.name,
                                        0, {}, handle, {}, Animal::human, {}, 0.F, false, true});
            }
}

std::optional<EntityHandle> WorldPlay::launch_projectile(GameProjectile spec,
    ProjectileTargets targets, ProjectileImpact impact) {
    if (projectiles_.size() >= projectileCapacity || !entities_.alive(spec.actor) ||
        !finite(spec.position) || !finite(spec.velocity) || !finite(spec.acceleration) ||
        lengthSquared(spec.velocity) > 1.e6F || lengthSquared(spec.acceleration) > 1.e6F ||
        !std::isfinite(spec.lifetime) || spec.lifetime <= 0.F || spec.lifetime > 30.F)
        return {};
    if (const auto &light = spec.light;
        light && (!std::isnormal(light->radius * light->radius) || light->radius <= 0.F ||
                  !finite(light->color) || light->color.x < 0.F || light->color.y < 0.F || light->color.z < 0.F))
        return {};
    try {
        const auto handle = entities_.spawn({spec.position});
        try {
            projectiles_.emplace(handle, LiveProjectile{handle, spec, std::move(targets), std::move(impact)});
        } catch (...) {
            entities_.destroy(handle);
            throw;
        }
        return handle;
    } catch (const std::length_error &) {
        return {};
    }
}

bool WorldPlay::cancel_projectile(EntityHandle handle) {
    if (!projectiles_.erase(handle))
        return false;
    return entities_.destroy(handle);
}

std::vector<GameProjectileView> WorldPlay::game_projectiles() const {
    std::vector<GameProjectileView> result;
    result.reserve(projectiles_.size());
    for (const auto &[handle, shot] : projectiles_)
        if (const auto *entity = entities_.get(handle)) {
            auto light = shot.spec.light;
            if (light)
                light->position = entity->position;
            result.push_back({handle, entity->position, shot.spec.color, shot.spec.velocity,
                              shot.spec.visualTag, light, shot.spec.acceleration, shot.spec.actor});
        }
    return result;
}

std::optional<PointLight> WorldPlay::projectile_light(Vec3 observer) const noexcept {
    // Renderer has one dynamic point slot. Prefer the nearest live emitter;
    // the map orders full handles so equal-distance selection is stable.
    auto nearest = std::numeric_limits<float>::infinity();
    std::optional<PointLight> result;
    for (const auto &[handle, shot] : projectiles_)
        if (const auto *entity = entities_.get(handle); entity && shot.spec.light) {
            const auto distance = lengthSquared(observer - entity->position);
            if (distance < nearest) {
                nearest = distance;
                result = shot.spec.light;
                result->position = entity->position;
            }
        }
    return result;
}

void WorldPlay::step_game_projectiles() {
    // Apply effects only after sweeping the cohort. Effect code may launch
    // another projectile, which must begin moving on the next fixed tick.
    struct Finished { PointHit hit; ProjectileImpact impact; };
    std::array<std::optional<Finished>, projectileCapacity> finished{};
    std::size_t count = 0;
    for (auto it = projectiles_.begin(); it != projectiles_.end();) {
        auto &shot = it->second;
        if (!entities_.alive(shot.handle)) {
            it = projectiles_.erase(it);
            continue;
        }
        auto &spec = shot.spec;
        const auto dt = std::min(spec.lifetime, kWorldFixedStep);
        const auto delta = spec.velocity * dt + spec.acceleration * (.5F * dt * dt);
        const auto endpoint = spec.position + delta;
        PointHit hit{HitStatus::clear, 1.F, endpoint};
        if (lengthSquared(delta) > 1.e-12F) {
            const auto surface = terrain_.solid_ray(spec.position, delta, length(delta));
            const auto boxes = shot.targets ? shot.targets() : std::span<const HitBox>{};
            const std::array exclude{spec.actor, shot.handle};
            hit = cast_point(spec.position, endpoint, HitTime::interval, surface, boxes, exclude);
        }
        spec.lifetime -= dt;
        if (hit.status != HitStatus::clear || spec.lifetime <= 0.F) {
            if (shot.impact)
                finished[count++].emplace(Finished{hit, std::move(shot.impact)});
            entities_.destroy(shot.handle);
            it = projectiles_.erase(it);
        } else {
            spec.position = endpoint;
            spec.velocity = spec.velocity + spec.acceleration * dt;
            (void)entities_.setPosition(shot.handle, spec.position);
            ++it;
        }
    }
    for (std::size_t n = 0; n < count; ++n)
        finished[n]->impact(finished[n]->hit, entities_);
}

} // namespace birch
