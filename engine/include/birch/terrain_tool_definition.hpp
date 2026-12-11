#pragma once

#include "birch/item_attributes.hpp"
#include <cstdint>
#include <string>
#include <vector>

namespace birch {

// Birch gameplay definition, read from the authored item data. No ordinary
// player attribute or engine terrain registry has to know what a shovel is.
inline constexpr ItemAttributeId birchItemDurability{1};

struct TerrainToolDefinition {
    std::uint16_t durability{};
    float reachMetres{};
    std::vector<std::string> liftsMaterials;
    std::string durabilityAttribute{"birch:durability"};
};

} // namespace birch

