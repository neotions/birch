#pragma once

#include "birch/world_play.hpp"

namespace dangerous_cavern::brook {

enum class Supply : std::uint8_t { trout, silverfin, charFish, timber, kindling, stock, pan, smoked, count };

struct SupplySpec {
    std::string_view id, name, detail;
    birch::Color color;
};
inline constexpr std::array supplies{
    SupplySpec{"cavern:brook_trout", "Brook trout", "Cook at Mara's hearth.", {.42F, .70F, .56F, 1.F}},
    SupplySpec{"cavern:silverfin", "Silverfin", "Cook at Mara's hearth.", {.67F, .82F, .88F, 1.F}},
    SupplySpec{"cavern:deep_char", "Deep char", "Cook at Mara's hearth.", {.66F, .39F, .53F, 1.F}},
    SupplySpec{"cavern:cut_timber", "Cut timber", "Take it to Alden's splitting block.", {.57F, .35F, .20F, 1.F}},
    SupplySpec{"cavern:kindling", "Kindling", "Fuel for the smoking rack.", {.83F, .56F, .30F, 1.F}},
    SupplySpec{"cavern:straight_stock", "Straight stock", "Trade for a cork float or use as fuel.", {.76F, .62F, .42F, 1.F}},
    SupplySpec{"cavern:pan_fish", "Pan fish", "Eat to restore up to 19 health.", {.90F, .61F, .30F, 1.F}},
    SupplySpec{"cavern:smoked_fish", "Smoked fish", "Eat to restore up to 34 health.", {.64F, .32F, .23F, 1.F}},
};
inline constexpr auto supplyCount = static_cast<unsigned>(supplies.size());
inline constexpr unsigned fishCount = static_cast<unsigned>(Supply::timber);
inline constexpr std::uint8_t cap = 30;
using Stock = std::array<std::uint8_t, supplyCount>;
static_assert(supplyCount == static_cast<unsigned>(Supply::count));

[[nodiscard]] constexpr unsigned slot(Supply item) noexcept { return static_cast<unsigned>(item); }
[[nodiscard]] constexpr const SupplySpec &supply(Supply item) noexcept { return supplies[slot(item)]; }
[[nodiscard]] inline std::optional<Supply> supply_for_id(std::string_view id) noexcept {
    const auto found = std::ranges::find(supplies, id, &SupplySpec::id);
    if (found == supplies.end())
        return {};
    return static_cast<Supply>(found - supplies.begin());
}

inline void register_supplies(birch::WorldPlay &world) {
    static const auto schema = birch::ItemAttributeSchema::create({});
    for (const auto &entry : supplies) {
        birch::WorldItemDefinition item{
            .id = std::string(entry.id),
            .name = std::string(entry.name),
            .schema = schema,
            .action = [](birch::ItemInstanceAttributes &, birch::WorldItemAction) noexcept { return false; },
            .emitter = {},
            .pickupColor = entry.color,
            .equipmentSlots = 0,
            .stackLimit = cap,
        };
        if (!world.register_world_item(std::move(item)))
            throw std::logic_error("Could not register a Brook supply");
    }
}

[[nodiscard]] inline unsigned quantity(const birch::WorldPlay &world, birch::EntityHandle actor,
                                       Supply item) noexcept {
    return world.world_item_stack(actor, supply(item).id);
}

[[nodiscard]] constexpr birch::ItemStackChange change(Supply item, int delta) noexcept {
    return {supply(item).id, delta};
}

[[nodiscard]] inline bool adjust(birch::WorldPlay &world, birch::EntityHandle actor, Supply item, int delta) {
    const std::array changes{change(item, delta)};
    return world.change_world_item_stacks(actor, changes);
}

[[nodiscard]] inline bool restore_stock(birch::WorldPlay &world, birch::EntityHandle actor, const Stock &stock) {
    std::array<birch::ItemStackChange, supplyCount> changes{};
    std::size_t count{};
    for (unsigned i = 0; i < stock.size(); ++i)
        if (stock[i])
            changes[count++] = {supplies[i].id, stock[i]};
    return count == 0 || world.change_world_item_stacks(actor, std::span{changes}.first(count));
}
} // namespace dangerous_cavern::brook

namespace dangerous_cavern {
// Campaign discard indices append two potion types and spare torches after the supplies.
inline constexpr unsigned discardCount = brook::supplyCount + 3U;
} // namespace dangerous_cavern
