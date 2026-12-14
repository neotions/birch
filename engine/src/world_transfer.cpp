#include "birch/world_play.hpp"

#include <algorithm>
#include <limits>

namespace birch {

PlayerTransferResult WorldPlay::transfer_player_to(WorldPlay &to) {
    return transfer_actor_to(player_, to, to.player_);
}

PlayerTransferResult WorldPlay::transfer_actor_to(EntityHandle actor, WorldPlay &to, EntityHandle targetActor) {
    using Result = PlayerTransferResult;
    if (this == &to)
        return Result::incompatible;
    if (!ready() || !to.ready())
        return Result::not_ready;
    const bool local = actor == player_;
    if (local != (targetActor == to.player_))
        return Result::incompatible;
    if (!local && (!gameActors_.contains(actor) || !to.gameActors_.contains(targetActor) ||
                   knownMounts_.contains(actor) || to.knownMounts_.contains(targetActor)))
        return Result::unsupported_state;
    // These carry scene-specific handles or definitions that cannot move between worlds.
    if (entity_dead(actor) || to.entity_dead(targetActor) || mounted_on(actor) || to.mounted_on(targetActor) ||
        !to.owned_world_items(targetActor).empty() ||
        (local && (playerTransferredOut_ || heldItem_ || to.heldItem_ || terrainTool_ || to.terrainTool_)))
        return Result::unsupported_state;
    const auto fromAttributes = entities_.attributes_.find(actor);
    const auto toAttributes = to.entities_.attributes_.find(targetActor);
    if (fromAttributes == entities_.attributes_.end() || toAttributes == to.entities_.attributes_.end())
        return Result::unsupported_state;
    const auto &source = fromAttributes->second;
    auto &target = toAttributes->second;
    const auto health = static_cast<std::size_t>(Attribute::health);
    if (!source.values[health] || !target.values[health] ||
        source.values[health]->base <= source.values[health]->range.minimum ||
        target.values[health]->base <= target.values[health]->range.minimum)
        return Result::unsupported_state;
    // The live cap is transferable state. A local shell must still use the
    // same authored baseline, even if its previous player gained levels.
    if (local && (content_.health.minimum != to.content_.health.minimum ||
                  content_.health.maximum != to.content_.health.maximum))
        return Result::incompatible;

    for (std::size_t i = 0; i < source.values.size(); ++i) {
        const auto &a = source.values[i], &b = target.values[i];
        if (a.has_value() != b.has_value() ||
            (a && (a->range.minimum != b->range.minimum || (i != health && a->range.maximum != b->range.maximum))))
            return Result::incompatible;
    }
    // Keep health, experience and other base values, and translate effects by
    // remaining time, including the phase of periodic effects. The inactive
    // session's tick does not advance independently.
    const auto rebase = [](std::uint64_t deadline, std::uint64_t from,
                           std::uint64_t targetTick) -> std::optional<std::uint64_t> {
        const auto remaining = deadline > from ? deadline - from : 0U;
        if (remaining > std::numeric_limits<std::uint64_t>::max() - targetTick)
            return {};
        return targetTick + remaining;
    };
    auto attributes = source;
    for (std::size_t i = 0; i < attributes.values.size(); ++i)
        if (attributes.values[i] && i != health)
            attributes.values[i]->range = target.values[i]->range;
    const auto absorb = rebase(source.hitAbsorbUntil, entities_.effectTick_, to.entities_.effectTick_);
    if (!absorb)
        return Result::incompatible;
    attributes.hitAbsorbUntil = *absorb;
    for (auto &effect : attributes.effects) {
        const auto deadline = rebase(effect.end, entities_.effectTick_, to.entities_.effectTick_);
        if (!deadline)
            return Result::incompatible;
        effect.end = *deadline;
        if (effect.nextPulse) {
            const auto nextPulse = rebase(effect.nextPulse, entities_.effectTick_, to.entities_.effectTick_);
            if (!nextPulse)
                return Result::incompatible;
            effect.nextPulse = *nextPulse;
        }
    }

    auto poolFrom = entities_.abilityResources_.find(actor);
    auto poolTo = to.entities_.abilityResources_.find(targetActor);
    if ((poolFrom == entities_.abilityResources_.end()) != (poolTo == to.entities_.abilityResources_.end()))
        return Result::incompatible;
    if (poolFrom != entities_.abilityResources_.end()) {
        if (poolFrom->second.size() != poolTo->second.size())
            return Result::incompatible;
        for (const auto &[id, state] : poolFrom->second) {
            const auto into = poolTo->second.find(id);
            if (into == poolTo->second.end() || state.maximum != into->second.maximum)
                return Result::incompatible;
        }
    }

    const auto grantFrom = entities_.abilityGrants_.find(actor);
    const auto grantTo = to.entities_.abilityGrants_.find(targetActor);
    const std::size_t grantCount = grantFrom == entities_.abilityGrants_.end() ? 0U : grantFrom->second.size();
    const std::size_t targetGrants = grantTo == to.entities_.abilityGrants_.end() ? 0U : grantTo->second.size();
    if (grantCount != targetGrants)
        return Result::incompatible;
    std::vector<std::pair<EntityRegistry::AbilityGrant *, std::uint64_t>> deadlines;
    deadlines.reserve(grantCount);
    if (grantCount)
        for (const auto &grant : grantFrom->second) {
            const auto into = std::ranges::find(grantTo->second, grant.id, &EntityRegistry::AbilityGrant::id);
            const auto deadline = rebase(grant.readyAt, tick_, to.tick_);
            if (into == grantTo->second.end() || !deadline)
                return Result::incompatible;
            deadlines.emplace_back(&*into, *deadline);
        }

    struct PortableItem {
        EntityHandle from;
        const LiveWorldItem *original;
        ItemInstanceAttributes values;
    };
    std::vector<PortableItem> items;
    for (const auto &[handle, item] : worldItems_) {
        if (item.owner != actor || !entities_.alive(handle))
            continue;
        const auto definition = to.worldItemDefinitions_.find(item.definition.id);
        if (definition == to.worldItemDefinitions_.end() ||
            definition->second.equipmentSlots != item.definition.equipmentSlots ||
            definition->second.stackLimit != item.definition.stackLimit ||
            definition->second.emitter.has_value() != item.definition.emitter.has_value())
            return Result::incompatible;
        auto values = item.values.copy_at(definition->second.schema, tick_, to.tick_);
        if (!values)
            return Result::incompatible;
        items.push_back({handle, &item, std::move(*values)});
    }
    const auto available = to.entities_.capacity_ - to.entities_.slots_.size() + to.entities_.free_.size();
    if (items.size() > available)
        return Result::capacity;

    // Prepare the set node before mutating any actor or source item, so the
    // final publish path needs no allocation even with an effect deadline.
    decltype(entities_.effectDeadlines_) preparedEffects;
    if (!attributes.effects.empty())
        preparedEffects.emplace(
            std::ranges::min_element(attributes.effects, {}, &EntityRegistry::TimedEffect::deadline)->deadline(),
            targetActor);
    std::vector<EntityHandle> staged;
    staged.reserve(items.size());
    const auto *fromControl = item_control(actor);
    auto &toControl = local ? to.playerItemControl_ : to.actorItemControls_.try_emplace(targetActor).first->second;
    const auto targetPosition = to.entities_.get(targetActor)->position;
    WorldEquipment equipment{};
    const auto rollback = [&] {
        for (const auto created : staged)
            (void)to.destroy_world_item(created);
    };
    try {
        for (auto &item : items) {
            // Staged entities are invisible to the simulation until this
            // synchronous call returns; none are published to game callbacks.
            const auto &definition = to.worldItemDefinitions_.at(item.original->definition.id);
            const auto created = to.create_world_item(definition, targetPosition);
            if (!created) {
                rollback();
                return Result::capacity;
            }
            staged.push_back(*created);
            auto &instance = to.worldItems_.at(*created);
            instance.values = std::move(item.values);
            instance.drain = item.original->drain;
            instance.quantity = item.original->quantity;
            instance.owner = targetActor;
            if (instance.values.has_overrides())
                to.worldItemOverrides_.insert(*created);
            if (fromControl)
                for (std::size_t slot = 0; slot < equipment.size(); ++slot)
                    if (fromControl->equipment[slot] == item.from)
                        equipment[slot] = *created;
        }
    } catch (...) {
        rollback();
        throw;
    }

    to.entities_.unscheduleEffects(targetActor, target);
    target = std::move(attributes);
    if (!preparedEffects.empty())
        to.entities_.effectDeadlines_.insert(preparedEffects.extract(preparedEffects.begin()));
    if (poolFrom != entities_.abilityResources_.end())
        for (const auto &[id, state] : poolFrom->second)
            poolTo->second.find(id)->second.current = state.current;
    for (const auto &[into, deadline] : deadlines)
        into->readyAt = deadline;
    toControl.cast.reset();
    toControl.equipment = equipment;
    for (const auto created : staged)
        to.sync_world_item_light(created, to.worldItems_.at(created));
    cancel_item_cast(actor);
    if (local) {
        for (const auto &item : items)
            (void)destroy_world_item(item.from);
        playerTransferredOut_ = true;
        to.playerTransferredOut_ = false;
    } else {
        (void)despawn_game_actor(actor);
    }
    return Result::success;
}

} // namespace birch
