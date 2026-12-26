#pragma once
#include <filesystem>
#include <string>

namespace birch {
class Renderer;
namespace app {
class PreferencesStore;
}
} // namespace birch
namespace bittitan {
class Arena;
class CourseRecord;
void play(birch::Renderer &renderer, Arena &arena, const std::filesystem::path &assets,
          birch::app::PreferencesStore &prefs, CourseRecord &record, std::string invite,
          bool olympusDemo);
} // namespace bittitan
