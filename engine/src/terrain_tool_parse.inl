// Include inside script.cpp's existing anonymous namespace beside number,
// integer and string. One bounded declarative item field, not a script hook.
std::optional<TerrainToolDefinition> terrain_tool_definition(const sol::table &item) {
    const auto raw = item.raw_get<sol::object>("terrain_tool");
    if (raw.get_type() == sol::type::lua_nil) return std::nullopt;
    if (raw.get_type() != sol::type::table)
        throw ScriptError("E_SCRIPT_RESULT: expected terrain_tool table");
    const auto tool = raw.as<sol::table>();
    const auto durability = integer(tool, "durability", 4096);
    if (!durability) throw ScriptError("E_SCRIPT_RESULT: terrain tool needs positive durability");
    const auto reach = static_cast<float>(number(tool, "reach_metres", .5, 8.0));
    const auto key = tool.raw_get<sol::object>("lifts_materials");
    if (key.get_type() != sol::type::table)
        throw ScriptError("E_SCRIPT_RESULT: terrain tool needs a material list");
    const auto materials = key.as<sol::table>();
    if (materials.size() == 0 || materials.size() > 16)
        throw ScriptError("E_SCRIPT_LIMIT: terrain tool supports one to sixteen materials");
    TerrainToolDefinition out{static_cast<std::uint16_t>(durability), reach, {}};
    if (const auto attrObj = tool.raw_get<sol::object>("durability_attribute");
        attrObj.get_type() != sol::type::lua_nil) {
        if (attrObj.get_type() != sol::type::string)
            throw ScriptError("E_SCRIPT_RESULT: expected string durability_attribute");
        auto attrName = attrObj.as<std::string>();
        if (attrName.empty() || attrName.size() > 64)
            throw ScriptError("E_SCRIPT_RESULT: invalid durability_attribute name");
        out.durabilityAttribute = std::move(attrName);
    }
    out.liftsMaterials.reserve(materials.size());
    for (std::size_t i = 1; i <= materials.size(); ++i) {
        const auto cell = materials.raw_get<sol::object>(i);
        if (cell.get_type() != sol::type::string)
            throw ScriptError("E_SCRIPT_RESULT: expected a terrain material name");
        auto name = cell.as<std::string>();
        if (name.empty() || name.size() > 48 || std::ranges::find(out.liftsMaterials, name) != out.liftsMaterials.end())
            throw ScriptError("E_SCRIPT_RESULT: invalid or duplicate terrain material name");
        out.liftsMaterials.push_back(std::move(name));
    }
    return out;
}

