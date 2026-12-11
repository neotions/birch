#pragma once

#include "world.hpp"
#include "../shared/dangerous/dangerous_items.hpp"

namespace dangerous_cavern {

[[nodiscard]] inline constexpr birch::HitProcChance stamina_block_chance(unsigned stamina) noexcept {
    return {static_cast<std::uint16_t>(std::min(stamina, 100U) * 100U)};
}

// One Cavern stream per run, shared by both mounted instances. Folder/world
// changes cannot reset the next partial block roll. Unconditional endpoints
// consume no draws, and a timer tick never rerolls an already raised shield.
class ShieldRollStream {
  public:
    [[nodiscard]] bool attempt(unsigned stamina) noexcept {
        const auto chance = stamina_block_chance(stamina);
        if (chance.basisPoints == 0 || chance.basisPoints == birch::HitProcChance::certain)
            return chance.basisPoints != 0;
        auto x = (state_ += 0x9e3779b97f4a7c15ULL);
        x = (x ^ (x >> 30U)) * 0xbf58476d1ce4e5b9ULL;
        x = (x ^ (x >> 27U)) * 0x94d049bb133111ebULL;
        return chance.succeeds(static_cast<std::uint32_t>((x ^ (x >> 31U)) >> 32U));
    }
  private:
    std::uint64_t state_ = 0xcb7b3a2f821d5c4aULL;
};

// A Cavern item, not a special slot or combat rule in Birch.
class StarterShield {
    struct BlockWindow { birch::GrowthTick until{}; bool hasCharge{}; };
  public:
    static constexpr std::string_view id = "cavern:starter_shield";
    static constexpr std::string_view name = "Wooden Shield";
    static constexpr auto slot = birch::EquipmentSlot::off_hand;
    static constexpr birch::GrowthTick blockTicks = 84;
    static constexpr birch::ItemAttributeId recovery{0};

    [[nodiscard]] static birch::Vec3 pickup_position() noexcept {
        return starter_item_positions()[static_cast<std::size_t>(birch_demo::DangerousItem::sword)] +
               birch::Vec3{.44F,-.88F,.62F};
    }

    explicit StarterShield(birch::WorldPlay &play, bool placePickup = true,
                           std::optional<birch::AbilityResourceId> stamina = {},
                           std::shared_ptr<ShieldRollStream> rolls = {})
        : window_(std::make_shared<BlockWindow>()) {
        if (stamina && !rolls)
            throw std::invalid_argument("A Stamina shield requires the run's block stream");
        using namespace birch;
        auto schema = ItemAttributeSchema::create({ItemAttributeSpec::boolean(recovery, "cavern:shield_recovery",false)});
        if (!play.register_world_item({.id=std::string(id),.name=std::string(name),.schema=std::move(schema),
            .action=[](ItemInstanceAttributes &values, WorldItemAction action) noexcept {
                return action == WorldItemAction::secondary && !values.effective<bool>(recovery).value_or(true) &&
                       values.add_override(recovery,true,values.tick(),150).has_value();
            },.emitter={},.pickupHalf={.26F,.39F,.10F},.pickupColor={.42F,.29F,.19F,1.F},
            .equipmentSlots=equipment_slot_bit(slot)}))
            throw std::logic_error("Could not register Cavern shield");
        if (placePickup) {
            const auto dropped = play.spawn_world_item(id,pickup_position());
            if (!dropped)
                throw std::logic_error("Could not place Cavern shield");
            handle_ = *dropped;
        }
        play.on_world_item_picked_up([&play](const EntityRegistry &,
                const WorldItemPickedUp &event, GameplayRules::Commands &out) {
            if (event.actor == play.player_handle() && play.world_item_id(event.item) == id)
                out.emplace_back([&play,shield=event.item](EntityRegistry &) {
                    (void)play.set_equipped_world_item(slot,shield);
                });
        });
        const std::weak_ptr<BlockWindow> raised = window_;
        play.on_item_used([&play, raised, stamina, rolls = std::move(rolls)](const EntityRegistry &,
                const ItemUsed &event, GameplayRules::Commands &out) {
            if (play.world_item_id(event.item) != id || event.actor != play.player_handle() ||
                event.action != WorldItemAction::secondary)
                return;
            if (const auto state = raised.lock())
                out.emplace_back([&play, state, actor=event.actor, stamina, rolls](EntityRegistry &entities) {
                    if (entities.hit_absorb_remaining(actor))
                        return;
                    if (!stamina) {
                        if (entities.grant_hit_absorb(actor,static_cast<std::uint32_t>(blockTicks)))
                            *state = {play.time()+blockTicks,true};
                        return;
                    }
                    // A failed roll still raises the item. The next hit goes
                    // through instead of the visual trying to predict the roll.
                    const auto pool = play.ability_resource(actor,*stamina);
                    const bool charge = pool && rolls->attempt(pool->current) &&
                        entities.grant_hit_absorb(actor,static_cast<std::uint32_t>(blockTicks));
                    *state = {play.time()+blockTicks,charge};
                });
        });
        play.on_hit_absorbed([&play, raised](const EntityRegistry &,
                const HitAbsorbed &event, GameplayRules::Commands &out) {
            if (event.target == play.player_handle())
                if (const auto state = raised.lock())
                    out.emplace_back([state](EntityRegistry &) { *state = {}; });
        });
        if (stamina)
            play.on_hit_confirmed([&play, raised](const EntityRegistry &, const EntityHitConfirmed &event,
                                                GameplayRules::Commands &out) {
                if (event.target == play.player_handle() && event.attribute == Attribute::health &&
                    event.appliedDelta < 0.F)
                    if (const auto state = raised.lock())
                        out.emplace_back([state](EntityRegistry &) { *state = {}; });
            });
    }

    [[nodiscard]] bool equipped(const birch::WorldPlay &play) const noexcept {
        const auto equipped = play.equipped_world_item(slot);
        return equipped && play.world_item_id(*equipped) == id;
    }
    [[nodiscard]] bool raised(const birch::WorldPlay &play) const noexcept {
        return equipped(play) && play.time() < window_->until && (!window_->hasCharge ||
            play.entities().hit_absorb_remaining(play.player_handle()) != 0);
    }
    [[nodiscard]] bool toggle(birch::WorldPlay &play) const {
        const auto shield = play.world_item_request(id);
        return shield && !raised(play) &&
            play.set_equipped_world_item(slot,equipped(play) ? std::nullopt : std::optional{shield->item});
    }
    [[nodiscard]] birch::EntityHandle handle() const noexcept { return handle_; }
    [[nodiscard]] bool owned(const birch::WorldPlay &play) const noexcept {
        return play.world_item_request(id).has_value();
    }
    [[nodiscard]] std::optional<birch::ItemUseRequest> request(const birch::WorldPlay &play) const noexcept {
        const auto shield = play.world_item_request(id);
        if (!shield) return {};
        return birch::ItemUseRequest{shield->item, {}, birch::WorldItemAction::secondary,
                                     birch::ItemInputPhase::activate, slot};
    }
    [[nodiscard]] birch::ItemUseRequest request() const noexcept {
        return {handle_, {}, birch::WorldItemAction::secondary, birch::ItemInputPhase::activate, slot};
    }

  private:
    birch::EntityHandle handle_{};
    std::shared_ptr<BlockWindow> window_;
};

} // namespace dangerous_cavern
