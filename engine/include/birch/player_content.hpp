#pragma once

#include "birch/terrain_tool_definition.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace birch {

struct AttributeRange {
    float minimum{};
    float maximum{100};
    float initial{100};
};

enum class Attribute : std::uint8_t { health, move, jump, breath, wet, experience, count };

struct EffectDefinition {
    std::string id, name;
    Attribute attribute{};
    float multiplier{1.F};
    std::uint32_t durationTicks{};
    // A nonzero period selects fixed-tick base-attribute deltas, not a replacement multiplier.
    float periodicDelta{};
    std::uint32_t periodTicks{};
};

struct EffectStatus {
    std::string_view name;
    Attribute attribute;
    std::uint64_t remaining, duration;
    bool active;
};

struct PlayerItem {
    std::string id, name;
    float restoreHealth{};
    float moveMultiplier{1};
    std::uint32_t durationTicks{};
    std::optional<TerrainToolDefinition> terrainTool{};
    std::string cureEffect{}; // Exact effect ID; empty means this item does not cancel an effect.
};

struct PlayerContent {
    AttributeRange health;
    std::vector<PlayerItem> items;
    std::vector<EffectDefinition> effects;
    // Optional game-defined range; games own rewards and level thresholds.
    std::optional<AttributeRange> experience{};
};

} // namespace birch
