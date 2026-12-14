#pragma once

#include "dungeon_items.hpp"
#include "brook_skills.hpp"
#include "knockwater_props.hpp"
#include "knockwater_state.hpp"
#include "between_flecks.hpp"
#include <limits>
#include <random>

namespace dangerous_cavern::trail {
using namespace birch;
using birch_demo::DangerousItem;

constexpr Vec3 site(int x, int y, int z) {
    return {(static_cast<float>(x) + .5F) / 3, static_cast<float>(y) / 3,
            (static_cast<float>(z) + .5F) / 3};
}
struct Cache {
    Vec3 at;
    std::string_view name;
    unsigned coins;
    bool damage;
};
inline constexpr std::array caches{Cache{site(1049, 145, 778), "Forester's strongbox", 2, false},
                                   Cache{site(1516, 133, 1197), "River creel", 2, false},
                                   Cache{site(1144, 126, 839), "Prospector's chest", 3, true},
                                   Cache{site(1265, 134, 1128), "Stranded supplies", 3, true},
                                   Cache{knockwater::cacheSites[0], "Flutes coffer", 2, false},
                                   Cache{knockwater::cacheSites[1], "Drowned chest", 3, true},
                                   Cache{knockwater::cacheSites[2], "Whalebone chest", 3, false},
                                   Cache{knockwater::cacheSites[3], "Rootbound chest", 4, true}};
inline constexpr auto counter = site(1419, 116, 900);
inline constexpr std::array names{"Scimitar", "Longbow", "Ice Wand"};
inline constexpr std::array<std::string_view, 3> wares{
    "Nell the provisioner", "Healing Potion stall", "Damage Potion stall"};
inline constexpr auto counter_at(unsigned i) {
    return counter + (i == 0 ? Vec3{0, 0, 0} : Vec3{-.72F, 0, i == 1 ? -1.06F : 1.06F});
}
inline bool prop(std::string_view name) {
    return std::ranges::find(flecks::rails,name,&flecks::Rail::name) != flecks::rails.end() ||
           std::ranges::any_of(caches, [=](auto c) { return name == c.name; }) ||
           std::ranges::find(wares, name) != wares.end();
}
inline std::string_view potion(bool damage) {
    return birch_demo::dangerous_item_spec(damage ? DangerousItem::damagePotion
                                                  : DangerousItem::healingPotion)
        .id;
}

inline bool restore(WorldPlay &play, EntityHandle actor, Rewards rewards) {
    for (unsigned i = 0; i < 3; ++i) {
        const auto id = dungeonWeaponIds[1 + i];
        if ((rewards.unlocks & (1U << i)) && !play.world_item_request(actor, id) &&
            !play.grant_world_item(actor, id))
            return false;
    }
    return true;
}

inline int prize(std::uint8_t unlocked, Rolls::Draw roll) {
    if (roll.chance >= 15)
        return -1;
    std::array<int, 3> remaining{};
    unsigned count = 0;
    for (int i = 0; i < 3; ++i)
        if (!(unlocked & (1 << i)))
            remaining[count++] = i;
    return count ? remaining[roll.choice % count] : 3;
}
// Reserve capacity for unique progression items regardless of acquisition order.
inline bool room(const WorldPlay &world, EntityHandle actor, bool unique = false) {
    const auto held=world.owned_world_items(actor);
    const auto gear = std::ranges::count_if(held, [](const auto &item) { return !brook::supply_for_id(item.id); });
    if (unique) return gear < 32;
    std::size_t reserved=2; // off hand and Fishery supply
    for (unsigned i=1;i<4;++i)
        if (!world.world_item_request(actor,dungeonWeaponIds[i])) ++reserved;
    if (!world.world_item_request(actor,birch_demo::dangerous_item_spec(DangerousItem::torch).id)) ++reserved;
    return static_cast<std::size_t>(gear)+reserved<32;
}
inline bool drink(WorldPlay &world, EntityHandle actor, bool damage) {
    auto request=world.world_item_request(actor,potion(damage));
    if (!request || world.entity_dead(actor) || world.mounted_on(actor)) return false;
    const auto before=world.equipped_world_item(actor,EquipmentSlot::main_hand);
    if (!world.set_equipped_world_item(actor,EquipmentSlot::main_hand,request->item)) return false;
    const bool ok=world.use_world_item(actor,*request);
    if (before && *before!=request->item)
        (void)world.set_equipped_world_item(actor,EquipmentSlot::main_hand,*before);
    return ok;
}
static_assert(caches.size() == LootView::hart);
inline constexpr auto hartChest = *std::ranges::find(knockwater::stations, knockwater::Use::ice,
                                                     &knockwater::Station::use);

inline void open(WorldPlay &world, EntityHandle actor, Provisions &p, unsigned i,
                 const Rolls &rolls) {
    if (i >= caches.size() || world.entity_dead(actor) || world.mounted_on(actor))
        return;
    const auto &c = caches[i];
    const auto owned = static_cast<std::uint8_t>(p.saved.unlocks | p.reserved_unlocks());
    const auto reward = i < 4 ? -1 : prize(owned, rolls.draws[i - 4]);
    const auto gold = static_cast<std::uint8_t>(c.coins + (reward == 3 ? 5U : 0U));
    auto rows = loot_bit(LootItem::coins);
    rows |= loot_bit(c.damage ? LootItem::damage : LootItem::healing);
    if (i == 0 || i == 2) rows |= loot_bit(LootItem::clue);
    if (i == 3) rows |= loot_bit(LootItem::manifest);
    if (reward >= 0 && reward < 3)
        rows |= static_cast<std::uint8_t>(loot_bit(LootItem::scimitar) << reward);
    world.cancel_item_release(actor);
    p.begin_loot(actor, static_cast<std::uint8_t>(i), gold, rows);
}

inline bool take_loot(WorldPlay &world, EntityHandle actor, knockwater::ExpeditionState &state,
                      knockwater::PlayerId id, unsigned row, std::uint32_t serial) {
    const auto found = state.supplies.find(id);
    if (!id || found == state.supplies.end()) return false;
    auto &p = found->second;
    if (!p.looting(actor, serial)) return false;
    if (row == LootView::closed) {
        p.end_loot();
        return true;
    }
    const auto source = p.loot.source;
    if (source > LootView::hart || row > static_cast<unsigned>(LootItem::manifest)) return false;
    if (row && !(p.loot.remaining & loot_bit(static_cast<LootItem>(row)))) return false;
    const auto deny = [&](const char *reason) {
        p.end_loot();
        p.tell(reason);
        return false;
    };
    const auto eye = world.actor_eye(actor);
    if (!eye || world.entity_dead(actor) || world.mounted_on(actor) || p.work.lockout)
        return deny("You can't search right now.");
    const bool hart = source == LootView::hart;
    const auto name = hart ? hartChest.name : caches[source].name;
    const auto target = hart ? hartChest.feet + Vec3{0, .95F, 0} : caches[source].at + Vec3{0, .48F, 0};
    const auto hit = world.hover(*eye, target - *eye);
    if (!hit || !hit->interactable || hit->name != name)
        return deny("Step closer to the chest.");
    if (hart) {
        const auto player = state.players.find(id);
        if (player == state.players.end() || !player->second.eligible || player->second.wand ||
            (p.saved.unlocks & Rewards::ice))
            return deny("The Hart reward is unavailable.");
    }

    // Each row commits independently. A failed grant stays in the chest,
    // even if a different part of a Take All succeeded.
    std::string receipt;
    bool full = false, purseFull = false;
    for (unsigned n = 1; n <= static_cast<unsigned>(LootItem::manifest); ++n) {
        const auto item = static_cast<LootItem>(n);
        if ((row && row != n) || !(p.loot.remaining & loot_bit(item))) continue;
        std::string line;
        switch (item) {
        case LootItem::coins:
            if (p.saved.coins > std::numeric_limits<std::uint32_t>::max() - p.loot.coins) {
                purseFull = true;
                continue;
            }
            p.saved.coins += p.loot.coins;
            line = "+" + std::to_string(p.loot.coins) + " coins";
            break;
        case LootItem::healing:
        case LootItem::damage:
            if (!room(world, actor) || !world.grant_world_item(actor, potion(item == LootItem::damage))) {
                full = true;
                continue;
            }
            line = item == LootItem::damage ? "Damage Potion" : "Healing Potion";
            break;
        case LootItem::scimitar:
        case LootItem::longbow:
        case LootItem::ice: {
            const auto index = n - static_cast<unsigned>(LootItem::scimitar);
            const auto gear = dungeonWeaponIds[index + 1];
            if (!world.world_item_request(actor, gear) &&
                (!room(world, actor, true) || !world.grant_world_item(actor, gear))) {
                full = true;
                continue;
            }
            if (item == LootItem::ice)
                state.players[id].wand = true;
            else
                p.saved.unlocks |= static_cast<std::uint8_t>(1U << index);
            line = std::string(names[index]) + " unlocked";
            break;
        }
        case LootItem::clue:
            line = source == 0 ? "Follow the axe marks to the flooded cut" : "The crate washed behind the falls";
            break;
        case LootItem::manifest:
            line = "Return the manifest to Nell at the mill";
            break;
        }
        if (item == LootItem::ice) p.unlock_ice();
        else p.collected(item);
        if (!receipt.empty()) receipt += "  /  ";
        receipt += line;
    }
    const bool took = !receipt.empty();
    if (full) p.tell("Make room in your bag");
    else if (purseFull) p.tell("Your coin purse is full.");
    else if (took) p.tell(std::move(receipt));
    return took;
}
inline void visit(WorldPlay &world, EntityHandle actor, Provisions &p, unsigned index) {
    if (world.entity_dead(actor))
        return;
    if (index == 0)
        return p.begin_talk(actor, Talk::nell, p.nell_offer());
    const bool damage = index == 2;
    const auto price = p.saved.price(damage);
    if (p.saved.coins < price)
        return p.tell("Not enough coins");
    // Leave space for the torch, the Fishery potion and equipment.
    if (!room(world,actor) ||
        !world.grant_world_item(actor, potion(damage)))
        return p.tell("Make room in your bag");
    p.saved.coins -= price;
    p.tell(std::string(damage ? "Damage Potion" : "Healing Potion") + "  /  -" +
           std::to_string(price) + " coins");
}

inline bool buy(WorldPlay &world, EntityHandle actor, Provisions &p, bool damage) {
    const auto eye=world.actor_eye(actor);
    if (!eye || !p.stall || p.stall>2 || world.entity_dead(actor) || world.mounted_on(actor)) return false;
    const auto target=counter_at(p.stall)+Vec3{0,1.05F,0};
    const auto hit=world.hover(*eye,target-*eye);
    if (!hit || hit->name!=wares[p.stall]) {
        p.tell("Step closer to the counter");
        return false;
    }
    const auto coins=p.saved.coins;
    visit(world,actor,p,damage?2:1);
    return coins!=p.saved.coins;
}
inline constexpr Aabb prop_bounds(Vec3 at, bool shop) {
    const Vec3 center = at + Vec3{0, shop ? 1.05F : .48F, 0};
    const Vec3 half{.41F, shop ? .52F : .43F, .4F};
    return {center - half, center + half};
}

inline void install(WorldPlay &world, bool cave, knockwater::ExpeditionState &state,
                    knockwater::Identify identify) {
    brook::register_supplies(world);
    flecks::install(world, cave, state, identify);
    if (!cave) {
        for (unsigned i=0;i<brook::stations.size();++i) {
            const auto site=brook::stations[i];
            if (!world.add_interaction_prop({site.name,prop_bounds(site.feet,false),{.63F,.39F,.17F,1},
                    [site](){return std::string(site.action);}},
                    [&world,&state,identify,i](EntityHandle actor){
                        const auto id=identify(actor);
                        if(id && !world.entity_dead(actor) && !world.mounted_on(actor)) {
                            world.cancel_item_release(actor);
                            brook::station(world,actor,state.supplies.at(id),i);
                        }
                    })) throw std::logic_error("Brook work station unavailable");
        }
    }
    const auto add = [&](Vec3 at, std::string_view name, bool shop, unsigned i) {
        if (!world.add_interaction_prop(
                {name,
                 prop_bounds(at, shop),
                 {.42F, .28F, .13F, 1},
                 [shop, i]() -> std::string {
                     if (!shop)
                         return "Search";
                     if (!i)
                         return "Talk to Nell";
                     return "Browse supplies";
                 }},
                [&world, &state, identify, shop, i](EntityHandle actor) {
                    const auto id = identify(actor);
                    if (!id || world.mounted_on(actor) || world.entity_dead(actor))
                        return;
                    auto &bag = state.supplies[id];
                    if (shop && i) {
                        bag.stall=static_cast<std::uint8_t>(i);
                        ++bag.browseSerial;
                    } else if (shop)
                        visit(world, actor, bag, i);
                    else
                        open(world, actor, bag, i, state.rolls.try_emplace(id).first->second);
                }))
            throw std::logic_error("Could not install a trail interaction");
    };
    for (unsigned i = cave ? 4U : 0U; i < (cave ? 8U : 4U); ++i)
        add(caches[i].at, caches[i].name, false, i);
    if (!cave)
        for (unsigned i = 0; i < wares.size(); ++i)
            add(counter_at(i), wares[i], true, i);
}
} // namespace dangerous_cavern::trail
