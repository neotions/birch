#include "preferences.hpp"
#include "birch/path.hpp"

#include <sqlite3.h>
#include <cmath>
#include <iostream>
#include <memory>
#include <stdexcept>

namespace birch::app {
namespace {
constexpr std::array<std::string_view, 4> hazeKeys{"normal", "light", "clear", "off"};
constexpr int schemaVersion = 1;
using Statement = std::unique_ptr<sqlite3_stmt, decltype(&sqlite3_finalize)>;

void require(sqlite3 *db, int result, int expected = SQLITE_OK) {
    if (result != expected)
        throw std::runtime_error(sqlite3_errmsg(db));
}

void exec(sqlite3 *db, const char *sql) { require(db, sqlite3_exec(db, sql, nullptr, nullptr, nullptr)); }

Statement prepare(sqlite3 *db, const char *sql) {
    sqlite3_stmt *raw{};
    const int result = sqlite3_prepare_v2(db, sql, -1, &raw, nullptr);
    Statement statement(raw, sqlite3_finalize);
    require(db, result);
    return statement;
}

int scalar(sqlite3 *db, const char *sql) {
    const auto statement = prepare(db, sql);
    require(db, sqlite3_step(statement.get()), SQLITE_ROW);
    return sqlite3_column_int(statement.get(), 0);
}

std::string_view column(sqlite3_stmt *statement, int index) {
    const auto *text = sqlite3_column_text(statement, index);
    return text ? std::string_view(reinterpret_cast<const char *>(text),
                                  static_cast<std::size_t>(sqlite3_column_bytes(statement, index)))
                : std::string_view{};
}

void decode(WorldPreferences &p, std::string_view key, std::string_view text) {
    const auto integer = WorldSettings::number(text);
    const auto asFlag = [integer](bool &value) { if (integer == 0 || integer == 1) value = integer != 0; };
    const auto percent = [integer](float &value) {
        if (integer >= 0 && integer <= 100)
            value = static_cast<float>(integer) / 100.F;
    };
    if (key == "graphics_v1") {
        GraphicValues values{};
        for (unsigned i = 0; i < controlCount; ++i) {
            // Earlier v1 profiles ended after adaptive quality.
            if (i == sceneScale && text.empty())
                break;
            const auto end = text.find(',');
            if (end == std::string_view::npos)
                return;
            const auto value = WorldSettings::number(text.substr(0, end));
            if (value < 0 || value >= static_cast<int>(graphicChoices[i].count))
                return;
            values[i] = static_cast<unsigned>(value);
            text.remove_prefix(end + 1);
        }
        if (text.empty())
            p.settings.graphics = values;
    } else if (key == "game_bindings" && text.size() <= 96)
        p.keyBindings = std::string(text);
    else if (key == "fps_display") asFlag(p.settings.showFps);
    else if (key == "enhanced_lighting") asFlag(p.settings.enhancedLighting);
    else if (key == "contact_override")
        asFlag(p.settings.contactOverride);
    else if (key == "contact_level" && integer >= 0 && integer < static_cast<int>(contactNames.size()))
        p.settings.contactLevel = static_cast<std::size_t>(integer);
    else if (key == "held_details") asFlag(p.settings.showHeldDetails);
    else if (key == "coordinates_display") asFlag(p.settings.showCoordinates);
    else if (key == "game_time_display") asFlag(p.settings.showGameTime);
    else if (key == "cavern_warrior_left_handed") asFlag(p.settings.cavernWarriorLeftHanded);
    else if (key == "walking_bob" && integer >= 0 && integer < static_cast<int>(walkingBobNames.size()))
        p.settings.walkingBob = static_cast<WalkingBob>(integer);
    else if (key == "anti_aliasing") {
        if (integer == 0) p.settings.antialiasing = Antialiasing::off;
        else if (integer == 2) p.settings.antialiasing = Antialiasing::msaa2;
        else if (integer == 4) p.settings.antialiasing = Antialiasing::msaa4;
        else if (integer == 8) p.settings.antialiasing = Antialiasing::msaa8;
    } else if (key == "day_night") asFlag(p.settings.dayNight);
    else if (key == "invert_y") asFlag(p.settings.invertY);
    else if (key == "mouse_sensitivity_percent") {
        if (const auto value = WorldSettings::parseSensitivity(text)) p.settings.mouseSensitivity = *value;
    } else if (key == "stick_sensitivity_percent") {
        if (const auto value = WorldSettings::parseSensitivity(text)) p.settings.stickSensitivity = *value;
    } else if (key == "mono") asFlag(p.settings.sound.mono);
    else if (key == "master_percent") percent(p.settings.sound.master);
    else if (key == "effects_percent") percent(p.settings.sound.effects);
    else if (key == "ambience_percent") percent(p.settings.sound.ambience);
    else if (key == "fov_degrees" && integer >= 55 && integer <= 100) p.fov = static_cast<float>(integer);
    else if (key == "render_metres") {
        if (const auto metres = WorldSettings::parseRenderDistance(text)) p.settings.renderDistance = *metres;
    } else if (key == "terrain_quality") {
        // Old databases store just the preset. Preserve the old Ultra footprint.
        if (text == "ultra") p.terrain = {12, 2, 64, 2560, 0, 8, 16, 0, 12, 2000};
        else if (const auto quality = parse_terrain_quality(text)) p.terrain = *quality;
    } else if (key == "haze") {
        const auto it = std::find(hazeKeys.begin(), hazeKeys.end(), text);
        if (it != hazeKeys.end()) p.settings.haze = static_cast<std::size_t>(it - hazeKeys.begin());
    } else if (key == "fps_cap") {
        const auto it = std::find(WorldSettings::targets.begin(), WorldSettings::targets.end(),
                                  text == "unlimited" ? 0 : integer);
        if (it != WorldSettings::targets.end()) p.settings.target = static_cast<std::size_t>(it - WorldSettings::targets.begin());
    } else if (key == "terrain_workers") {
        if (text == "auto") p.terrain.workers = 0;
        else if (integer > 0 && integer <= 16) p.terrain.workers = integer;
    } else if (key == "terrain_stream_v1") {
        auto settings = p.terrain;
        for (const auto &field : streamFields) {
            const auto end = text.find(',');
            if (end == text.npos) return;
            const auto value = stream_number(field, text.substr(0, end));
            if (!value) return;
            settings.*field.member = *value;
            text.remove_prefix(end + 1);
        }
        if (text.empty()) p.terrain = settings;
    } else if (key == "resolution") {
        if (const auto size = WorldSettings::parseSize(text)) p.settings.window = *size;
    }
}
} // namespace

PreferencesStore::Values PreferencesStore::encode(const WorldPreferences &p) {
    const auto &s = p.settings;
    std::string stream;
    for (const auto &field : streamFields)
        stream += std::to_string(p.terrain.*field.member) + ",";
    const auto number = [](auto value) { return std::to_string(value); };
    const auto percent = [](float value) { return std::to_string(std::lround(value * 100.F)); };
    const auto samples = s.antialiasing == Antialiasing::off ? 0
                       : s.antialiasing == Antialiasing::msaa2 ? 2
                       : s.antialiasing == Antialiasing::msaa4 ? 4 : 8;
    std::string graphics;
    for (const auto value : s.graphics)
        graphics += number(value) + ",";
    return {
        {"graphics_v1", graphics},
        {"game_bindings", p.keyBindings},
        {"anti_aliasing", number(samples)},
        {"fps_display", number(s.showFps)},
        {"held_details", number(s.showHeldDetails)},
        {"coordinates_display", number(s.showCoordinates)},
        {"game_time_display", number(s.showGameTime)},
        {"day_night", number(s.dayNight)},
        {"enhanced_lighting", number(s.enhancedLighting)},
        {"contact_level", number(s.contactLevel)},
        {"contact_override", number(s.contactOverride)},
        {"cavern_warrior_left_handed", number(s.cavernWarriorLeftHanded)},
        {"walking_bob", number(static_cast<std::size_t>(s.walkingBob))},
        {"invert_y", number(s.invertY)},
        {"mono", number(s.sound.mono)},
        {"mouse_sensitivity_percent", number(s.mouseSensitivity)},
        {"stick_sensitivity_percent", number(s.stickSensitivity)},
        {"master_percent", percent(s.sound.master)},
        {"effects_percent", percent(s.sound.effects)},
        {"ambience_percent", percent(s.sound.ambience)},
        {"fov_degrees", number(std::lround(p.fov))},
        {"render_metres", number(s.renderDistance)},
        {"terrain_stream_v1", stream},
        {"haze", std::string(hazeKeys.at(s.haze))},
        {"fps_cap", s.target ? number(WorldSettings::targets.at(s.target)) : "unlimited"},
        {"resolution", number(p.settings.window.width) + "x" + number(p.settings.window.height)}};
}

PreferencesStore::PreferencesStore(const std::filesystem::path &database, WorldPreferences defaults)
    : current(defaults), defaults_(defaults) {
    if (database.empty())
        return;
    try {
        if (database.has_parent_path())
            std::filesystem::create_directories(database.parent_path());
        const int open = sqlite3_open_v2(path_to_utf8(database).c_str(), &db_,
                                         SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, nullptr);
        if (!db_)
            throw std::runtime_error("unable to allocate a preferences database");
        require(db_, open);
        sqlite3_busy_timeout(db_, 50);
        exec(db_, "PRAGMA trusted_schema=OFF; PRAGMA temp_store=MEMORY");
        const int version = scalar(db_, "PRAGMA user_version");
        if (version == 0) {
            exec(db_, "BEGIN IMMEDIATE");
            // Another Birch process may have initialized the profile while opening this one.
            const int lockedVersion = scalar(db_, "PRAGMA user_version");
            if (lockedVersion == 0) {
                if (scalar(db_, "SELECT COUNT(*) FROM sqlite_schema WHERE name NOT GLOB 'sqlite_*'") != 0)
                    throw std::runtime_error("existing database has no Birch schema version");
                exec(db_, "CREATE TABLE preferences(key TEXT PRIMARY KEY, value TEXT NOT NULL) STRICT;"
                          "PRAGMA user_version=1");
            } else if (lockedVersion != schemaVersion) {
                throw std::runtime_error("unsupported preferences schema version " +
                                         std::to_string(lockedVersion));
            }
            exec(db_, "COMMIT");
        } else if (version != schemaVersion) {
            throw std::runtime_error("unsupported preferences schema version " + std::to_string(version));
        }
        auto candidate = current;
        const auto read = prepare(db_, "SELECT key,value FROM preferences "
            "ORDER BY CASE key WHEN 'terrain_quality' THEN 0 WHEN 'terrain_workers' THEN 1 ELSE 2 END");
        int result{};
        while ((result = sqlite3_step(read.get())) == SQLITE_ROW) {
            const auto key = column(read.get(), 0);
            savedLighting_ |=
                key == "graphics_v1" || key == "enhanced_lighting" || key == "contact_level";
            decode(candidate, key, column(read.get(), 1));
        }
        require(db_, result, SQLITE_DONE);
        current = candidate;
    } catch (const std::exception &e) {
        fail(e.what());
    }
}

PreferencesStore::~PreferencesStore() { if (db_) sqlite3_close(db_); }

void PreferencesStore::fail(std::string reason) {
    if (db_) {
        sqlite3_close(db_);
        db_ = nullptr;
    }
    error_ = std::move(reason);
    std::cerr << "Birch preferences: " << error_ << ". Using settings in memory.\n";
}

void PreferencesStore::write(const Values &values) {
    if (values.empty() || !db_)
        return;
    try {
        exec(db_, "BEGIN IMMEDIATE");
        auto statement = prepare(db_, "INSERT INTO preferences VALUES(?,?) ON CONFLICT(key) "
                                      "DO UPDATE SET value=excluded.value");
        for (const auto &[key, value] : values) {
            require(db_, sqlite3_bind_text(statement.get(), 1, key.c_str(), -1, SQLITE_TRANSIENT));
            require(db_, sqlite3_bind_text(statement.get(), 2, value.c_str(), -1, SQLITE_TRANSIENT));
            require(db_, sqlite3_step(statement.get()), SQLITE_DONE);
            require(db_, sqlite3_reset(statement.get()));
        }
        exec(db_, "COMMIT");
    } catch (const std::exception &e) {
        fail(e.what());
    }
}

void PreferencesStore::persist_changes(const WorldPreferences &before) {
    if (!db_)
        return;
    const auto previous = encode(before);
    auto changed = encode(current);
    std::erase_if(changed, [&](const auto &entry) { return previous.at(entry.first) == entry.second; });
    write(changed);
}

void PreferencesStore::initialize_lighting(unsigned preset) {
    if (!needs_lighting_defaults() || preset >= lightingPresets.size())
        return;
    current.settings.choose_lighting(preset);
    const auto encoded = encode(current);
    write({{"graphics_v1", encoded.at("graphics_v1")},
           {"enhanced_lighting", encoded.at("enhanced_lighting")},
           {"contact_level", encoded.at("contact_level")},
           {"contact_override", encoded.at("contact_override")}});
    savedLighting_ = true;
}

void PreferencesStore::reset() {
    savedLighting_ = true;
    current = defaults_;
    write(encode(current));
}
} // namespace birch::app
