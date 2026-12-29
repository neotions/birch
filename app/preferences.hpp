#pragma once

#include "world_settings.hpp"

#include <filesystem>
#include <map>
#include <string>

struct sqlite3;

namespace birch::app {

struct WorldPreferences {
    WorldSettings settings;
    float fov{78.F};
    StreamSettings terrain = streamPresets[0].values;
    std::string keyBindings;
};

// Application owner. Sessions borrow the same values. Only fields changed by
// an accepted UI event are written, so command-line overrides stay transient.
class PreferencesStore {
  public:
    explicit PreferencesStore(const std::filesystem::path &database, WorldPreferences defaults = {});
    ~PreferencesStore();
    PreferencesStore(const PreferencesStore &) = delete;
    PreferencesStore &operator=(const PreferencesStore &) = delete;

    WorldPreferences current;
    void persist_changes(const WorldPreferences &before);
    void reset();
    void initialize_lighting(unsigned preset);
    [[nodiscard]] bool needs_lighting_defaults() const {
        return db_ && !savedLighting_;
    }
    [[nodiscard]] const std::string &error() const noexcept { return error_; }

  private:
    using Values = std::map<std::string, std::string, std::less<>>;
    static Values encode(const WorldPreferences &value);
    void write(const Values &values);
    void fail(std::string reason);
    const WorldPreferences defaults_;
    bool savedLighting_{};
    sqlite3 *db_{};
    std::string error_;
};

} // namespace birch::app
