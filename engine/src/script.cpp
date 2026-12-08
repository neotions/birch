#include "birch/script.hpp"
#include "birch/path.hpp"
#include "birch/weather.hpp"
#ifndef SOL_ALL_SAFETIES_ON
#define SOL_ALL_SAFETIES_ON 1
#endif
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <limits>
#include <sol/sol.hpp>

namespace birch {
namespace {
constexpr std::size_t memory_limit = 4 * 1024 * 1024;
constexpr int instruction_limit = 100000;
struct Limits {
    std::size_t bytes = 0;
    int instructions = instruction_limit;
};
void *allocate_lua(void *user, void *ptr, std::size_t old_size, std::size_t new_size) {
    auto &limits = *static_cast<Limits *>(user);
    if (!ptr)
        old_size = 0; // Lua passes a type tag, not an allocation size, for new objects.
    if (!new_size) {
        std::free(ptr);
        limits.bytes -= old_size;
        return nullptr;
    }
    if (new_size > memory_limit || limits.bytes - old_size > memory_limit - new_size)
        return nullptr;
    void *result = std::realloc(ptr, new_size);
    if (result)
        limits.bytes = limits.bytes - old_size + new_size;
    return result;
}
void instruction_hook(lua_State *state, lua_Debug *) {
    auto *limits = *static_cast<Limits **>(lua_getextraspace(state));
    limits->instructions -= 1000;
    if (limits->instructions <= 0)
        luaL_error(state, "E_SCRIPT_BUDGET: callback exceeded 100000 Lua instructions");
}
struct HookGuard {
    lua_State *state;
    HookGuard(lua_State *s, Limits &limits) : state(s) {
        limits.instructions = instruction_limit;
        lua_sethook(s, instruction_hook, LUA_MASKCOUNT, 1000);
    }
    ~HookGuard() {
        lua_sethook(state, nullptr, 0, 0);
    }
};
lua_State *make_state(Limits &limits) {
    auto *state = lua_newstate(allocate_lua, &limits);
    if (!state)
        throw ScriptError("E_SCRIPT_MEMORY: cannot initialize bounded Lua state");
    *static_cast<Limits **>(lua_getextraspace(state)) = &limits;
    return state;
}
void check(const sol::protected_function_result &result, const std::string &context) {
    if (!result.valid()) {
        const sol::error error = result;
        throw ScriptError("E_SCRIPT: " + context + ": " + error.what());
    }
}
double number(const sol::table &table, const char *field, double min, double max) {
    const sol::object value = table.raw_get<sol::object>(field);
    if (value.get_type() != sol::type::number)
        throw ScriptError(std::string("E_SCRIPT_RESULT: expected numeric ") + field);
    const double n = value.as<double>();
    if (!std::isfinite(n) || n < min || n > max)
        throw ScriptError(std::string("E_SCRIPT_RESULT: invalid range for ") + field);
    return n;
}
std::size_t integer(const sol::table &table, const char *field, std::size_t max) {
    const double value = number(table, field, 0, static_cast<double>(max));
    if (std::floor(value) != value)
        throw ScriptError(std::string("E_SCRIPT_RESULT: expected integer ") + field);
    return static_cast<std::size_t>(value);
}
bool boolean(const sol::table &table, const char *field) {
    const sol::object value = table.raw_get<sol::object>(field);
    if (value.get_type() != sol::type::boolean)
        throw ScriptError(std::string("E_SCRIPT_RESULT: expected boolean ") + field);
    return value.as<bool>();
}
std::string string(const sol::table &table, const char *field) {
    const sol::object value = table.raw_get<sol::object>(field);
    if (value.get_type() != sol::type::string)
        throw ScriptError(std::string("E_SCRIPT_RESULT: expected string ") + field);
    auto result = value.as<std::string>();
    if (result.size() > 256)
        throw ScriptError(std::string("E_SCRIPT_RESULT: string exceeds 256 bytes: ") + field);
    return result;
}
#include "shovel_content_parse.inl"
} // namespace

GazeBehaviorDefinition load_gaze_behavior(const std::filesystem::path &source) {
    std::ifstream input(source, std::ios::binary);
    if (!input)
        throw ScriptError("E_SCRIPT_IO: cannot open " + path_to_utf8(source));
    std::string text(4097, '\0');
    input.read(text.data(), static_cast<std::streamsize>(text.size()));
    if (input.gcount() >= static_cast<std::streamsize>(text.size()) || input.bad())
        throw ScriptError("E_SCRIPT_LIMIT: invalid or oversized gaze behavior");
    text.resize(static_cast<std::size_t>(input.gcount()));
    Limits limits;
    const std::unique_ptr<lua_State, decltype(&lua_close)> owner(make_state(limits), lua_close);
    sol::state_view lua(owner.get());
    auto loaded = lua.load(text, "@" + path_to_utf8(source), sol::load_mode::text);
    if (!loaded.valid()) {
        const sol::error error = loaded;
        throw ScriptError("E_SCRIPT_COMPILE: " + std::string(error.what()));
    }
    const auto entry = loaded.get<sol::protected_function>();
    HookGuard guard(owner.get(), limits);
    const auto result = entry();
    check(result, "gaze behavior");
    const auto root = result.get<sol::object>();
    if (root.get_type() != sol::type::table)
        throw ScriptError("E_SCRIPT_RESULT: expected gaze behavior table");
    const auto table = root.as<sol::table>();
    const GazeBehaviorDefinition config{
        static_cast<float>(number(table, "enter_range", .01, 128.0)),
        static_cast<float>(number(table, "exit_range", .01, 128.0)),
        static_cast<float>(number(table, "idle_yaw", -std::numbers::pi, std::numbers::pi)),
        static_cast<std::uint32_t>(integer(table, "decision_ticks", BehaviorRuntime::maxInterval)),
        static_cast<float>(number(table, "home_leash", .01, 256.0)),
        static_cast<std::uint32_t>(integer(table, "reacquire_ticks", AggroProfile::maxReacquireTicks))};
    if (!config.valid())
        throw ScriptError("E_SCRIPT_RESULT: invalid gaze behavior");
    return config;
}

PlayerContent load_player_content(const std::filesystem::path &source) {
    std::ifstream input(source, std::ios::binary);
    if (!input)
        throw ScriptError("E_SCRIPT_IO: cannot open " + path_to_utf8(source));
    std::string text(16385, '\0');
    input.read(text.data(), static_cast<std::streamsize>(text.size()));
    if (input.gcount() >= static_cast<std::streamsize>(text.size()) || input.bad())
        throw ScriptError("E_SCRIPT_LIMIT: invalid or oversized player definitions");
    text.resize(static_cast<std::size_t>(input.gcount()));

    Limits limits;
    const std::unique_ptr<lua_State, decltype(&lua_close)> owner(make_state(limits), lua_close);
    sol::state_view lua(owner.get()); // Data only. No standard libraries or engine callbacks.
    auto loaded = lua.load(text, "@" + path_to_utf8(source), sol::load_mode::text);
    if (!loaded.valid()) {
        const sol::error error = loaded;
        throw ScriptError("E_SCRIPT_COMPILE: " + std::string(error.what()));
    }
    const auto entry = loaded.get<sol::protected_function>();
    HookGuard guard(owner.get(), limits);
    const auto result = entry();
    check(result, "player definitions");
    const auto root = result.get<sol::object>();
    if (root.get_type() != sol::type::table)
        throw ScriptError("E_SCRIPT_RESULT: expected player definitions table");
    const auto readTable = [](const sol::object &value) {
        if (value.get_type() != sol::type::table)
            throw ScriptError("E_SCRIPT_RESULT: expected player definition table");
        return value.as<sol::table>();
    };
    const auto hasField = [](const sol::table &table, const char *field) {
        return table.raw_get<sol::object>(field).get_type() != sol::type::lua_nil;
    };
    const auto definitions = root.as<sol::table>();
    const auto health = readTable(definitions.raw_get<sol::object>("player_health"));
    PlayerContent content;
    content.health.minimum = static_cast<float>(number(health, "minimum", 0, 1000));
    content.health.maximum = static_cast<float>(number(health, "maximum", content.health.minimum + 1., 1000));
    content.health.initial = static_cast<float>(number(health, "initial", content.health.minimum,
                                                       content.health.maximum));
    const auto items = readTable(definitions.raw_get<sol::object>("items"));
    if (items.size() > 8)
        throw ScriptError("E_SCRIPT_LIMIT: more than eight Laboratory items");
    for (std::size_t i = 1; i <= items.size(); ++i) {
        const auto item = readTable(items.raw_get<sol::object>(i));
        auto id = string(item, "id");
        auto name = string(item, "name");
        if (id.empty() || name.empty() || name.size() > 36 ||
            std::ranges::any_of(content.items, [&](const auto &other) { return other.id == id; }))
            throw ScriptError("E_SCRIPT_RESULT: invalid or duplicate item identity");
        const bool hasCure = hasField(item, "cure_effect");
        auto cureEffect = hasCure ? string(item, "cure_effect") : std::string{};
        if (hasCure && cureEffect.empty())
            throw ScriptError("E_SCRIPT_RESULT: cure_effect must name an effect");
        if (auto tool = terrain_tool_definition(item)) {
            if (hasCure)
                throw ScriptError("E_SCRIPT_RESULT: a terrain tool cannot declare cure_effect");
            content.items.push_back({std::move(id), std::move(name), 0.F, 1.F, 0, std::move(tool)});
            continue;
        }
        const auto duration = !hasCure || hasField(item, "duration_seconds")
            ? integer(item, "duration_seconds", 120) : 0;
        const auto restore = !hasCure || hasField(item, "restore_health")
            ? number(item, "restore_health", 0, 1000) : 0.;
        const auto multiplier = !hasCure || hasField(item, "move_multiplier")
            ? number(item, "move_multiplier", .25, 2.0) : 1.;
        content.items.push_back({
            std::move(id), std::move(name), static_cast<float>(restore), static_cast<float>(multiplier),
            static_cast<std::uint32_t>(duration * kWorldTicksPerSecond), {}, std::move(cureEffect),
        });
    }
    const auto manifest = definitions.raw_get<sol::object>("effects");
    if (manifest.get_type() != sol::type::lua_nil) {
        const auto effects = readTable(manifest);
        if (effects.size() > 8)
            throw ScriptError("E_SCRIPT_LIMIT: more than eight authored buffs");
        for (std::size_t i = 1; i <= effects.size(); ++i) {
            const auto record = readTable(effects.raw_get<sol::object>(i));
            auto id = string(record, "id");
            auto name = string(record, "name");
            const auto key = string(record, "attribute");
            const auto duration = integer(record, "duration_seconds", 120) * kWorldTicksPerSecond;
            const bool periodic = hasField(record, "period_ticks") || hasField(record, "periodic_delta");
            const auto attribute = key == "move" ? Attribute::move : key == "jump" ? Attribute::jump :
                key == "breath" ? Attribute::breath : periodic && key == "health" ? Attribute::health :
                periodic && key == "wet" ? Attribute::wet : Attribute::count;
            if (id.empty() || name.empty() || name.size() > 24 || duration == 0 ||
                attribute == Attribute::count ||
                std::ranges::any_of(content.effects, [&](const auto &effect) { return effect.id == id; }) ||
                std::ranges::any_of(content.items, [&](const auto &item) { return item.id == id; }))
                throw ScriptError("E_SCRIPT_RESULT: invalid or duplicate effect definition");
            EffectDefinition definition{std::move(id), std::move(name), attribute, 1.F,
                                        static_cast<std::uint32_t>(duration)};
            if (periodic) {
                if (hasField(record, "multiplier"))
                    (void)number(record, "multiplier", 1., 1.);
                definition.periodicDelta = static_cast<float>(number(record, "periodic_delta", -1000, 1000));
                definition.periodTicks = static_cast<std::uint32_t>(integer(record, "period_ticks", duration));
                if (definition.periodicDelta == 0.F || definition.periodTicks == 0)
                    throw ScriptError("E_SCRIPT_RESULT: periodic effect needs nonzero delta and period");
            } else {
                definition.multiplier = static_cast<float>(number(record, "multiplier", 1.01, 4.0));
            }
            content.effects.push_back(std::move(definition));
        }
    }
    return content;
}

struct ScriptRuntime::Impl {
    Limits limits;
    std::unique_ptr<lua_State, decltype(&lua_close)> owner;
    sol::state_view lua;
    sol::table module;
    std::filesystem::path source;
    std::size_t checkpoint_count = 0, pickup_count = 0;
    RunState current;

    explicit Impl(const GameConfig &config)
        : owner(make_state(limits), lua_close), lua(owner.get()), source(config.entry_script),
          checkpoint_count(config.checkpoints.size()), pickup_count(config.pickups.size()) {
        lua.open_libraries(sol::lib::base, sol::lib::table, sol::lib::string, sol::lib::math,
                           sol::lib::utf8);
        // pcall/xpcall are omitted so an instruction-limit error cannot be swallowed by a script
        // loop.
        for (const char *name : {"dofile", "loadfile", "load", "require", "collectgarbage", "print",
                                 "warn", "pcall", "xpcall", "getmetatable", "setmetatable"})
            lua[name] = sol::lua_nil;
        lua["math"]["random"] = sol::lua_nil;
        lua["math"]["randomseed"] = sol::lua_nil;
        std::ifstream in(source, std::ios::binary);
        if (!in)
            throw ScriptError("E_SCRIPT_IO: cannot open " + path_to_utf8(source));
        const std::string text((std::istreambuf_iterator<char>(in)),
                               std::istreambuf_iterator<char>());
        if (text.size() > 128 * 1024)
            throw ScriptError("E_SCRIPT_LIMIT: source exceeds 128 KiB");
        auto data = lua.create_table();
        data["title"] = config.title;
        auto spawn = lua.create_table();
        spawn["x"] = config.spawn.x;
        spawn["y"] = config.spawn.y;
        spawn["z"] = config.spawn.z;
        data["spawn"] = spawn;
        auto checkpoints = lua.create_table();
        for (std::size_t i = 0; i < config.checkpoints.size(); ++i) {
            const auto &checkpoint = config.checkpoints[i];
            auto item = lua.create_table();
            item["id"] = checkpoint.id;
            item["x"] = checkpoint.position.x;
            item["y"] = checkpoint.position.y;
            item["z"] = checkpoint.position.z;
            checkpoints[i + 1] = item;
        }
        data["checkpoints"] = checkpoints;
        auto pickups = lua.create_table();
        for (std::size_t i = 0; i < config.pickups.size(); ++i) {
            auto item = lua.create_table();
            item["id"] = config.pickups[i].id;
            item["score"] = config.pickups[i].score;
            pickups[i + 1] = item;
        }
        data["pickups"] = pickups;
        auto loaded = lua.load(text, "@" + path_to_utf8(source), sol::load_mode::text);
        if (!loaded.valid()) {
            const sol::error error = loaded;
            throw ScriptError("E_SCRIPT_COMPILE: " + std::string(error.what()));
        }
        sol::protected_function entry = loaded.get<sol::protected_function>();
        {
            HookGuard guard(owner.get(), limits);
            auto result = entry();
            check(result, path_to_utf8(source));
            if (result.get_type() != sol::type::table)
                throw ScriptError("E_SCRIPT_MODULE: entry script must return a callback table");
            module = result.get<sol::table>();
        }
        for (const char *callback :
             {"on_start", "on_tick", "on_restart", "on_respawn", "on_invalidate", "snapshot"}) {
            if (module.raw_get<sol::object>(callback).get_type() != sol::type::function)
                throw ScriptError(std::string("E_SCRIPT_CALLBACK: missing callback ") + callback);
        }
        invoke("on_start", data);
        refresh();
    }
    template <class... Args> void invoke(const char *name, Args &&...args) {
        sol::protected_function fn = module.raw_get<sol::protected_function>(name);
        HookGuard guard(owner.get(), limits);
        const auto result = fn(std::forward<Args>(args)...);
        check(result, path_to_utf8(source) + " " + name);
    }
    void refresh() {
        sol::protected_function fn = module.raw_get<sol::protected_function>("snapshot");
        HookGuard guard(owner.get(), limits);
        auto result = fn();
        check(result, path_to_utf8(source) + " snapshot");
        if (result.get_type() != sol::type::table)
            throw ScriptError("E_SCRIPT_RESULT: snapshot must return a table");
        const sol::table table = result.get<sol::table>();
        RunState next;
        next.started = boolean(table, "started");
        next.finished = boolean(table, "finished");
        next.valid = boolean(table, "valid");
        next.elapsed = number(table, "elapsed", 0, 1e9);
        next.checkpoint = integer(table, "checkpoint", checkpoint_count);
        next.score = static_cast<int>(integer(table, "score", 1000000));
        next.respawns = static_cast<int>(integer(table, "respawns", 1000000));
        next.hud_title = string(table, "hud_title");
        next.hud_status = string(table, "hud_status");
        next.invalid_reason = string(table, "invalid_reason");
        const sol::object collected = table.raw_get<sol::object>("collected");
        if (collected.get_type() != sol::type::table)
            throw ScriptError("E_SCRIPT_RESULT: collected must be a boolean sequence");
        const sol::table values = collected.as<sol::table>();
        for (std::size_t i = 0; i < pickup_count; ++i) {
            const sol::object value = values.raw_get<sol::object>(i + 1);
            if (value.get_type() != sol::type::boolean)
                throw ScriptError("E_SCRIPT_RESULT: each pickup collected value must be boolean");
            next.collected.push_back(value.as<bool>());
        }
        current = std::move(next); // Publish only a complete, checked value snapshot.
    }
};
ScriptRuntime::ScriptRuntime(const GameConfig &config) : impl_(std::make_unique<Impl>(config)) {}
ScriptRuntime::~ScriptRuntime() = default;
ScriptRuntime::ScriptRuntime(ScriptRuntime &&) noexcept = default;
ScriptRuntime &ScriptRuntime::operator=(ScriptRuntime &&) noexcept = default;
void ScriptRuntime::tick(double dt, bool moving, std::size_t checkpoint_hit,
                         std::size_t pickup_hit) {
    if (!std::isfinite(dt) || dt < 0 || dt > 0.1 || checkpoint_hit > impl_->checkpoint_count ||
        pickup_hit > impl_->pickup_count)
        throw ScriptError("E_SCRIPT_ARGUMENT: invalid tick duration or trigger index");
    impl_->invoke("on_tick", dt, moving, checkpoint_hit, pickup_hit);
    impl_->refresh();
}
void ScriptRuntime::restart() {
    impl_->invoke("on_restart");
    impl_->refresh();
}
Vec3 ScriptRuntime::respawn() {
    sol::protected_function fn = impl_->module.raw_get<sol::protected_function>("on_respawn");
    Vec3 position;
    {
        HookGuard guard(impl_->owner.get(), impl_->limits);
        auto result = fn();
        check(result, path_to_utf8(impl_->source) + " on_respawn");
        if (result.get_type() != sol::type::table)
            throw ScriptError("E_SCRIPT_RESULT: on_respawn must return a position table");
        const sol::table table = result.get<sol::table>();
        position = {static_cast<float>(number(table, "x", -4096, 4096)),
                    static_cast<float>(number(table, "y", -4096, 4096)),
                    static_cast<float>(number(table, "z", -4096, 4096))};
    }
    impl_->refresh();
    return position;
}
void ScriptRuntime::invalidate(const std::string &reason) {
    if (reason.empty() || reason.size() > 160)
        throw ScriptError("E_SCRIPT_ARGUMENT: invalid training-mode reason");
    impl_->invoke("on_invalidate", reason);
    impl_->refresh();
}
const RunState &ScriptRuntime::snapshot() const noexcept {
    return impl_->current;
}
std::size_t ScriptRuntime::memory_bytes() const noexcept {
    return impl_->limits.bytes;
}
} // namespace birch
