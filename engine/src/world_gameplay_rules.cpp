#include "birch/world_gameplay_rules.hpp"

namespace birch {
namespace {
constexpr std::uint64_t deviceOnTag = 1U << 4U;
} // namespace

void register_world_death_rule(GameplayRules &rules) {
    rules.onThreshold(Attribute::health, 0.F, ThresholdCrossing::falling,
        [](const EntityRegistry &entities, const AttributeChanged &fact, GameplayRules::Commands &commands) {
            const auto *entity = entities.get(fact.entity);
            if (!(entity->tags & kWorldMortalTag) || (entity->tags & kWorldDeadTag))
                return;
            commands.emplace_back([actor = fact.entity](EntityRegistry &world) {
                if (const auto *current = world.get(actor);
                    current && (current->tags & kWorldMortalTag) && !(current->tags & kWorldDeadTag))
                    world.setTags(actor, current->tags | kWorldDeadTag);
            });
        });
}

void register_world_lever_rule(GameplayRules &rules, WorldLeverLink link) {
    rules.onInteraction([link](const EntityRegistry &,
        const EntityInteracted &fact, GameplayRules::Commands &commands) {
        if (fact.target != link.lever)
            return;
        commands.emplace_back([link](EntityRegistry &world) {
            const auto *lever = world.get(link.lever);
            const auto *lamp = world.get(link.lamp);
            if (!lever || !lamp)
                return;
            const auto tags = lever->tags ^ deviceOnTag;
            world.setTags(link.lever, tags);
            world.setTags(link.lamp, (lamp->tags & ~deviceOnTag) | (tags & deviceOnTag));
        });
    });
}

bool world_device_on(const Entity &entity) noexcept {
    return (entity.tags & deviceOnTag) != 0;
}

bool apply_world_item(EntityRegistry &entities, EntityHandle actor, const PlayerItem &item, std::uint64_t tick) {
    const auto *entity = entities.get(actor);
    if (!entity || item.terrainTool || (entity->tags & kWorldDeadTag) || !entities.health(actor) ||
        item.id.empty() || !std::isfinite(item.restoreHealth) || item.restoreHealth < 0.F)
        return false;
    if (item.durationTicks != 0 &&
        !entities.applyEffect(actor, {item.id, item.name, Attribute::move, item.moveMultiplier, item.durationTicks}, tick))
        return false;
    const bool cured = !item.cureEffect.empty() && entities.removeEffect(actor, item.cureEffect);
    entities.changeHealth(actor, item.restoreHealth);
    // Do not consume a cure-only item when its named effect is absent.
    return cured || item.cureEffect.empty() || item.restoreHealth > 0.F || item.durationTicks != 0;
}

} // namespace birch
