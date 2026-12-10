#pragma once

#include "birch/entities.hpp"

#include <functional>
#include <span>

namespace birch {

enum class ThresholdCrossing { falling, rising };

// Configure rules before ticking. Handlers get read-only state and append actions.
// Run actions only after every handler has read the frozen batch.
class GameplayRules {
  public:
    using Command = std::function<void(EntityRegistry &)>;
    using Commands = std::vector<Command>;
    template <typename Fact>
    using Handler = std::function<void(const EntityRegistry &, const Fact &, Commands &)>;

    void onThreshold(Attribute attribute, float threshold, ThresholdCrossing crossing,
                     Handler<AttributeChanged> handler) {
        if (attribute >= Attribute::count || !std::isfinite(threshold) || !handler)
            throw std::invalid_argument("Invalid gameplay threshold rule");
        thresholds_.push_back({attribute, threshold, crossing, std::move(handler)});
    }
    void onEffect(EffectChange change, Handler<EffectChanged> handler) {
        if (!handler)
            throw std::invalid_argument("Missing gameplay effect handler");
        effects_.push_back({change, std::move(handler)});
    }
    void onInteraction(Handler<EntityInteracted> handler) {
        if (!handler)
            throw std::invalid_argument("Missing gameplay interaction handler");
        interactions_.push_back(std::move(handler));
    }

    void onHitConfirmed(Handler<EntityHitConfirmed> handler) {
        if (!handler)
            throw std::invalid_argument("Missing hit confirmation handler");
        hitConfirmed_.push_back(std::move(handler));
    }
    void onAbilityCommitted(Handler<AbilityCommitted> handler) {
        if (!handler)
            throw std::invalid_argument("Missing ability-committed handler");
        abilities_.push_back(std::move(handler));
    }
    void onHitAbsorbed(Handler<HitAbsorbed> handler) {
        if (!handler)
            throw std::invalid_argument("Missing hit-absorbed handler");
        hitAbsorbed_.push_back(std::move(handler));
    }
    void onItemUsed(Handler<ItemUsed> handler) {
        if (!handler)
            throw std::invalid_argument("Missing item-used handler");
        itemUsed_.push_back(std::move(handler));
    }
    void onObjectiveChanged(Handler<ObjectiveChanged> handler) {
        if (!handler)
            throw std::invalid_argument("Missing objective handler");
        objectiveChanged_.push_back(std::move(handler));
    }
    void onWorldItemPickedUp(Handler<WorldItemPickedUp> handler) {
        if (!handler)
            throw std::invalid_argument("Missing world-item pickup handler");
        worldItemPickedUp_.push_back(std::move(handler));
    }
    void onItemResourceDepleted(Handler<ItemResourceDepleted> handler) {
        if (!handler)
            throw std::invalid_argument("Missing item-resource handler");
        itemDepleted_.push_back(std::move(handler));
    }
    void onSolidMoved(Handler<SolidMoved> handler) {
        if (!handler)
            throw std::invalid_argument("Missing solid-moved handler");
        solidMoved_.push_back(std::move(handler));
    }

    void dispatch(const EntityRegistry &entities, std::span<const GameplayFact> facts, Commands &commands) const {
        for (const auto &fact : facts)
            std::visit([&](const auto &event) { collect(entities, event, commands); }, fact);
    }

  private:
    struct ThresholdRule {
        Attribute attribute;
        float threshold;
        ThresholdCrossing crossing;
        Handler<AttributeChanged> handler;
    };

    void collect(const EntityRegistry &entities, const AttributeChanged &event, Commands &commands) const {
        if (!entities.alive(event.entity))
            return;
        for (const auto &rule : thresholds_) {
            if (rule.attribute != event.attribute)
                continue;
            const bool crossed = rule.crossing == ThresholdCrossing::falling
                ? event.before > rule.threshold && event.after <= rule.threshold
                : event.before < rule.threshold && event.after >= rule.threshold;
            if (crossed)
                rule.handler(entities, event, commands);
        }
    }
    void collect(const EntityRegistry &entities, const EffectChanged &event, Commands &commands) const {
        if (!entities.alive(event.entity))
            return;
        for (const auto &[change, handler] : effects_)
            if (change == event.change)
                handler(entities, event, commands);
    }
    void collect(const EntityRegistry &entities, const EntityInteracted &event, Commands &commands) const {
        if (entities.alive(event.actor) && entities.alive(event.target))
            for (const auto &handler : interactions_)
                handler(entities, event, commands);
    }

    void collect(const EntityRegistry &entities, const EntityHitConfirmed &event, Commands &commands) const {
        // Historical fact: a game may despawn a target immediately after impact.
        for (const auto &handler : hitConfirmed_)
            handler(entities, event, commands);
    }
    void collect(const EntityRegistry &entities, const AbilityCommitted &event, Commands &commands) const {
        if (entities.alive(event.actor))
            for (const auto &handler : abilities_)
                handler(entities, event, commands);
    }
    void collect(const EntityRegistry &entities, const HitAbsorbed &event, Commands &commands) const {
        for (const auto &handler : hitAbsorbed_)
            handler(entities, event, commands);
    }
    void collect(const EntityRegistry &entities, const ItemUsed &event, Commands &commands) const {
        if (entities.alive(event.actor))
            for (const auto &handler : itemUsed_)
                handler(entities, event, commands);
    }
    void collect(const EntityRegistry &entities, const ObjectiveChanged &event, Commands &commands) const {
        for (const auto &handler : objectiveChanged_)
            handler(entities, event, commands);
    }
    void collect(const EntityRegistry &entities, const WorldItemPickedUp &event, Commands &commands) const {
        if (entities.alive(event.actor) && entities.alive(event.item))
            for (const auto &handler : worldItemPickedUp_)
                handler(entities, event, commands);
    }
    void collect(const EntityRegistry &entities, const ItemResourceDepleted &event, Commands &commands) const {
        if (entities.alive(event.actor) && entities.alive(event.item))
            for (const auto &handler : itemDepleted_)
                handler(entities, event, commands);
    }
    void collect(const EntityRegistry &entities, const SolidMoved &event, Commands &commands) const {
        if (entities.alive(event.entity))
            for (const auto &handler : solidMoved_)
                handler(entities, event, commands);
    }

    std::vector<ThresholdRule> thresholds_;
    std::vector<std::pair<EffectChange, Handler<EffectChanged>>> effects_;
    std::vector<Handler<EntityInteracted>> interactions_;
    std::vector<Handler<ItemUsed>> itemUsed_;
    std::vector<Handler<EntityHitConfirmed>> hitConfirmed_;
    std::vector<Handler<AbilityCommitted>> abilities_;
    std::vector<Handler<HitAbsorbed>> hitAbsorbed_;
    std::vector<Handler<ObjectiveChanged>> objectiveChanged_;
    std::vector<Handler<WorldItemPickedUp>> worldItemPickedUp_;
    std::vector<Handler<ItemResourceDepleted>> itemDepleted_;
    std::vector<Handler<SolidMoved>> solidMoved_;
};

} // namespace birch
